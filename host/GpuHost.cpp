// A separate process owns exactly one ORT provider, session and model.
// This keeps the CUDA and DirectML versions of onnxruntime.dll apart.
#define ORT_API_MANUAL_INIT
#include <onnx/onnxruntime_cxx_api.h>
#include "InferenceChannel.h"
#include <windows.h>
#include <dxgi1_4.h>
#include <wrl/client.h>
#include <QtCore>
#include <thread>
#include <atomic>
#include <memory>
#include <cstring>

using namespace gpuwire;
namespace {
constexpr uint64_t MiB=1024ull*1024ull;
using Microsoft::WRL::ComPtr;
void check(bool valid,const char *reason) {
    if(!valid)throw std::runtime_error(reason);
}
bool transfer(void *data,size_t bytes,bool output) {
    auto handle=GetStdHandle(output?STD_OUTPUT_HANDLE:STD_INPUT_HANDLE);
    auto *p=static_cast<char*>(data);
    while(bytes) {
        DWORD n=0,wanted=DWORD(std::min<size_t>(bytes,1048576));
        if(!(output?WriteFile(handle,p,wanted,&n,nullptr):ReadFile(handle,p,wanted,&n,nullptr)) || !n)return false;
        bytes-=n;p+=n;
    }
    return true;
}
bool receive(void *data,size_t bytes){return transfer(data,bytes,false);}
bool send(const void *data,size_t bytes){return transfer(const_cast<void*>(data),bytes,true);}
void directory(const QString &path) {
    if(QFileInfo(path).isDir())AddDllDirectory(QDir::toNativeSeparators(QDir(path).absolutePath()).toStdWString().c_str());
}
struct Budget {
    ComPtr<IDXGIAdapter3> adapter;
    std::atomic_int peak=0;
    std::atomic_bool exceeded=false;
    const int limit;
    std::jthread monitor;
    explicit Budget(int index,int mib):limit(mib) {
        ComPtr<IDXGIFactory1> factory;
        ComPtr<IDXGIAdapter1> device;
        if(SUCCEEDED(CreateDXGIFactory1(IID_PPV_ARGS(&factory))) && SUCCEEDED(factory->EnumAdapters1(index,&device)))
            device.As(&adapter);
        if(adapter)monitor=std::jthread([this](std::stop_token stop){
            while(!stop.stop_requested()) {
                sample();
                Sleep(25);
            }
        });
    }
    void sample() {
        DXGI_QUERY_VIDEO_MEMORY_INFO info{};
        if(adapter && SUCCEEDED(adapter->QueryVideoMemoryInfo(0,DXGI_MEMORY_SEGMENT_GROUP_LOCAL,&info))) {
            int used=int((info.CurrentUsage+MiB-1)/MiB);
            auto before=peak.load();
            while(used>before && !peak.compare_exchange_weak(before,used)){}
            if(used>limit)exceeded=true;
        }
    }
    void require() {
        sample();
        if(exceeded)throw std::runtime_error("GPU memory budget exceeded ("+std::to_string(peak.load())+" MiB)");
    }
};
void attachCuda(Ort::SessionOptions &opts,int mib) {
    const auto &api=Ort::GetApi();
    OrtCUDAProviderOptionsV2 *raw=nullptr;
    Ort::ThrowOnError(api.CreateCUDAProviderOptions(&raw));
    std::unique_ptr<OrtCUDAProviderOptionsV2,decltype(api.ReleaseCUDAProviderOptions)> provider(raw,api.ReleaseCUDAProviderOptions);
    auto budget=std::to_string(uint64_t(std::max(128,mib-std::max(384,mib/8)))*MiB);
    const char *names[]={"device_id","gpu_mem_limit","arena_extend_strategy","cudnn_conv_algo_search","cudnn_conv_use_max_workspace","use_tf32","do_copy_in_default_stream"};
    const char *values[]={"0",budget.c_str(),"kSameAsRequested","HEURISTIC","0","0","1"};
    Ort::ThrowOnError(api.UpdateCUDAProviderOptions(raw,names,values,std::size(names)));
    Ort::ThrowOnError(api.SessionOptionsAppendExecutionProvider_CUDA_V2(opts,raw));
}
void addOverrides(Ort::SessionOptions &opts,QString file,int steps){
    opts.AddFreeDimensionOverrideByName("batch",1);
    if(file.startsWith("bs-roformer")) {
        check(steps==201 || steps==401 || steps==801,"Unsupported attention context");
        opts.AddFreeDimensionOverrideByName("frames",steps);
    }
    if(file.startsWith("mert"))opts.AddFreeDimensionOverrideByName("samples",120000);
    if(file.startsWith("rmvpe_cnn"))opts.AddFreeDimensionOverrideByName("samples",122880);
    if(file.startsWith("basic-pitch"))opts.AddFreeDimensionOverrideByName("unk__749",1);
    if(file.startsWith("clap-text"))opts.AddFreeDimensionOverrideByName("seq",77);
}
int serve(Ort::Session &session,Budget &budget) {
    Ort::AllocatorWithDefaultOptions allocator;
    QMap<QByteArray,ONNXTensorElementDataType> expected;
    for(size_t j=0;j<session.GetInputCount();++j)
        expected[session.GetInputNameAllocated(j,allocator).get()]=session.GetInputTypeInfo(j).GetTensorTypeAndShapeInfo().GetElementType();
    Result ready;
    budget.require();ready.peakMiB=budget.peak;
    if(!send(&ready,sizeof ready))return 0;
    Call request;
    while(receive(&request,sizeof request)) {
        if(request.protocol!=version || !request.inputs)break;
        check(request.inputs>0 && request.inputs<=countLimit && request.outputs>0 && request.outputs<=countLimit,"Invalid inference call");
        std::vector<Ort::Value> tensors;
        const char *keys[countLimit]{},*names[countLimit]{};
        int64_t totalBytes=0;
        for(int i=0;i<request.inputs;++i) {
            auto &t=request.in[i];
            t.name[sizeof(t.name)-1]=0;keys[i]=t.name;
            check(t.rank>=0 && t.rank<=rankLimit && t.bytes<=maxBytes && (totalBytes+=t.bytes)<=maxBytes && expected.contains(t.name),"Invalid input");
            const auto type=expected.value(t.name);
            auto v=Ort::Value::CreateTensor(allocator,t.shape,t.rank,type);
            auto bytes=v.GetTensorSizeInBytes();
            if(t.type==ONNX_TENSOR_ELEMENT_DATA_TYPE_FLOAT && type==ONNX_TENSOR_ELEMENT_DATA_TYPE_FLOAT16) {
                check(bytes*2==t.bytes,"FP16 input length");
                std::vector<float> fp(t.bytes/sizeof(float));
                if(!receive(fp.data(),t.bytes))return 0;
                auto p=v.GetTensorMutableData<Ort::Float16_t>();
                std::transform(fp.begin(),fp.end(),p,[](float x){return Ort::Float16_t(x);});
            } else {
                check(type==t.type && bytes==t.bytes,"Input tensor type/length");
                if(!receive(v.GetTensorMutableRawData(),bytes))return 0;
            }
            tensors.push_back(std::move(v));
        }
        for(int i=0;i<request.outputs;++i) {
            request.out[i].name[sizeof(request.out[i].name)-1]=0;names[i]=request.out[i].name;
        }
        budget.require();
        Ort::RunOptions run;
        std::jthread watcher([&](std::stop_token stop){
            while(!stop.stop_requested()) {
                if(budget.exceeded.load()) {
                    try {run.SetTerminate();}catch(...) {}
                    return;
                }
                Sleep(5);
            }
        });
        auto out=session.Run(run,keys,tensors.data(),request.inputs,names,request.outputs);
        watcher.request_stop();
        budget.require();
        check(int(out.size())==request.outputs,"Missing GPU output");
        Result response;response.outputs=request.outputs;response.peakMiB=budget.peak;
        totalBytes=0;
        for(int j=0;j<request.outputs;++j) {
            check(out[j].IsTensor(),"GPU output type");
            auto info=out[j].GetTensorTypeAndShapeInfo();
            auto type=info.GetElementType();
            auto shape=info.GetShape();
            auto &t=response.out[j];
            check(type==ONNX_TENSOR_ELEMENT_DATA_TYPE_FLOAT || type==ONNX_TENSOR_ELEMENT_DATA_TYPE_FLOAT16,"Expected floating output");
            check(shape.size()<=rankLimit && info.GetElementCount()<=maxBytes/4,"GPU output too large");
            t.rank=int(shape.size());t.type=ONNX_TENSOR_ELEMENT_DATA_TYPE_FLOAT;
            std::copy(shape.begin(),shape.end(),t.shape);t.bytes=uint32_t(info.GetElementCount()*sizeof(float));
            check((totalBytes+=t.bytes)<=maxBytes,"Combined GPU output too large");
        }
        if(!send(&response,sizeof response))break;
        for(int i=0;i<request.outputs;++i) {
            const auto &t=response.out[i];
            if(out[i].GetTensorTypeAndShapeInfo().GetElementType()==ONNX_TENSOR_ELEMENT_DATA_TYPE_FLOAT16) {
                std::vector<float> expanded(t.bytes/4);
                auto p=out[i].GetTensorData<Ort::Float16_t>();
                std::transform(p,p+expanded.size(),expanded.begin(),[](Ort::Float16_t x){return x.ToFloat();});
                if(!send(expanded.data(),t.bytes))return 0;
            } else if(!send(out[i].GetTensorRawData(),t.bytes))return 0;
        }
    }
    return 0;
}
}
int main(int argc,char **argv) {
    QCoreApplication app(argc,argv);
    const auto args=app.arguments();
    if(args.size()!=6 || (args[1]!="cuda" && args[1]!="dml"))return 2;
    const bool cuda=args[1]=="cuda";
    const auto model=QFileInfo(args[2]);
    const int adapter=args[3].toInt(),mib=std::clamp(args[4].toInt(),256,65536),steps=args[5].toInt();
    SetErrorMode(SEM_FAILCRITICALERRORS|SEM_NOGPFAULTERRORBOX);
    auto root=QCoreApplication::applicationDirPath();
    auto runtime=cuda?root+"/cuda":root;
#ifdef AURALIS_QA
    if(cuda && !QFileInfo(runtime+"/onnxruntime.dll").isFile())runtime=QDir::current().absoluteFilePath("Auralis/cuda");
#endif
    try {
        check(model.isFile() && model.suffix()=="onnx","Model file missing");
        SetDefaultDllDirectories(LOAD_LIBRARY_SEARCH_SYSTEM32|LOAD_LIBRARY_SEARCH_USER_DIRS);
        const auto toolkit=qEnvironmentVariable("CUDA_PATH");
        if(cuda && !QFileInfo(runtime+"/cudart64_13.dll").isFile() && !toolkit.isEmpty()) {
            directory(toolkit+"/bin/x64");directory(toolkit+"/bin");
        }
        directory(runtime);
        auto library=QDir::toNativeSeparators(runtime+"/onnxruntime.dll").toStdWString();
        HMODULE module=LoadLibraryExW(library.c_str(),nullptr,LOAD_LIBRARY_SEARCH_DLL_LOAD_DIR|LOAD_LIBRARY_SEARCH_DEFAULT_DIRS);
        check(module!=nullptr,"ONNX Runtime DLL unavailable");
        auto getter=reinterpret_cast<decltype(&OrtGetApiBase)>(GetProcAddress(module,"OrtGetApiBase"));
        check(getter!=nullptr,"ONNX Runtime entry point unavailable");
        auto api=getter()->GetApi(ORT_API_VERSION);
        check(api!=nullptr,"ONNX Runtime is too old");
        Ort::InitApi(api);
        Ort::Env env(ORT_LOGGING_LEVEL_ERROR,"AuralisGpu");
        env.DisableTelemetryEvents();
        Budget budget(adapter,mib);
        Ort::SessionOptions opts;
        opts.SetExecutionMode(ORT_SEQUENTIAL);
        opts.SetIntraOpNumThreads(3);opts.SetInterOpNumThreads(1);
        opts.AddConfigEntry("session.intra_op.allow_spinning","0");opts.DisableMemPattern();
        const bool demucs=model.fileName().startsWith("htdemucs");
        opts.SetGraphOptimizationLevel(!cuda && demucs?ORT_ENABLE_BASIC:ORT_ENABLE_ALL);
        addOverrides(opts,model.fileName(),steps);
        if(cuda)attachCuda(opts,mib);
        else {
            using Append=OrtStatus* (ORT_API_CALL *)(OrtSessionOptions*,int);
            auto append=reinterpret_cast<Append>(GetProcAddress(module,"OrtSessionOptionsAppendExecutionProvider_DML"));
            check(append!=nullptr,"DirectML is not installed");
            if(demucs)opts.AddConfigEntry("ep.dml.disable_graph_fusion","1");
            Ort::ThrowOnError(append(opts,adapter));
        }
        Ort::Session session(env,QDir::toNativeSeparators(model.absoluteFilePath()).toStdWString().c_str(),opts);
        return serve(session,budget);
    } catch(const std::exception &e) {
        Result failure;failure.outputs=-1;
        strncpy_s(failure.message,e.what(),_TRUNCATE);
        send(&failure,sizeof failure);return 1;
    }
}

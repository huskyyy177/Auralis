#define ORT_API_MANUAL_INIT
#include <onnx/onnxruntime_cxx_api.h>
#include <windows.h>
#include <dxgi1_4.h>
#include "GpuSession.h"
#include "Inference.h"
#include "Transcriber.h"
#include "Spectral.h"
#include <array>
#include <numeric>
#include <exception>
#include <spdlog/spdlog.h>
namespace audio {
namespace {
constexpr int segment=343980,demucsRate=44100,audioRate=48000,dimension=512,clipSize=480000;
enum Network {Audio,Text,Separation,Pitch,Vocal,BiGRU,BandSplit,Mert,NetworkCount};
const char *const fileNames[]={"clap-audio.onnx","clap-text.onnx","htdemucs-core.onnx","basic-pitch.onnx","rmvpe_cnn.onnx","rmvpe_gru.onnx","bs-roformer.onnx","mert.onnx"};
[[noreturn]] void fail(const QString &message){throw std::runtime_error(message.toStdString());}
struct Graphics {
    int index=-1,nvidia=-1,dedicated=0,cudaDedicated=0;
    QString name,cudaName;
    bool cuda=false;
    Graphics(){
        IDXGIFactory1 *list=nullptr;
        if(FAILED(CreateDXGIFactory1(IID_PPV_ARGS(&list))))return;
        SIZE_T best=0;
        for(UINT i=0;;++i){
            IDXGIAdapter1 *adapter=nullptr;
            if(list->EnumAdapters1(i,&adapter)!=S_OK)break;
            DXGI_ADAPTER_DESC1 info{};
            if(SUCCEEDED(adapter->GetDesc1(&info)) && !(info.Flags&DXGI_ADAPTER_FLAG_SOFTWARE) &&
                (index<0 || info.DedicatedVideoMemory>best)){
                index=int(i);name=QString::fromWCharArray(info.Description);best=info.DedicatedVideoMemory;
                dedicated=int(best/(1024*1024));
            }
            if(nvidia<0 && info.VendorId==0x10de && !(info.Flags&DXGI_ADAPTER_FLAG_SOFTWARE)) {
                nvidia=int(i);cudaName=QString::fromWCharArray(info.Description);
                cudaDedicated=int(info.DedicatedVideoMemory/(1024*1024));
            }
            adapter->Release();
        }
        list->Release();
        auto dir=QCoreApplication::applicationDirPath()+"/cuda/";
#ifdef AURALIS_QA
        if(!QFileInfo::exists(dir+"onnxruntime.dll"))dir=QDir::current().absoluteFilePath("Auralis/cuda/");
#endif
        cuda=nvidia>=0 && QFileInfo::exists(dir+"onnxruntime_providers_cuda.dll") && QFileInfo::exists(dir+"onnxruntime.dll");
        if(cuda) {
            HMODULE driver=LoadLibraryExW(L"nvcuda.dll",nullptr,LOAD_LIBRARY_SEARCH_SYSTEM32);
            using Version=int (WINAPI *)(int*);
            auto version=driver?reinterpret_cast<Version>(GetProcAddress(driver,"cuDriverGetVersion")):nullptr;
            int value=0;cuda=version && version(&value)==0 && value>=13000;
            if(driver)FreeLibrary(driver);
        }
    }
};
Graphics graphics(){static Graphics gpu;return gpu;}
int freeRam() {
    MEMORYSTATUSEX m{};m.dwLength=sizeof(m);
    return GlobalMemoryStatusEx(&m)?int(std::min(m.ullAvailPhys,m.ullAvailPageFile)/(1024*1024)):4096;
}
bool variableContext() {
    static const bool flexible=[]{
        QFile f(Inference::model(fileNames[BandSplit]));
        return f.open(QIODevice::ReadOnly) && f.seek(std::max<qint64>(0,f.size()-4096)) && f.readAll().contains("auralis.context");
    }();
    return flexible;
}
QString fp16Name(int net) {
    auto name=QString::fromLatin1(fileNames[net]);
    return name.left(name.size()-5)+".fp16.onnx";
}
int autoBudget(int dedicated) {
    return dedicated>=1024?std::clamp(int(dedicated*.72),768,24576):2048;
}
Ort::Env &environment(){
    static auto init=[](){
        Ort::InitApi();
        auto env=std::make_unique<Ort::Env>(ORT_LOGGING_LEVEL_ERROR,"Auralis");
        env->DisableTelemetryEvents();
        return env;
    }();
    return *init;
}
void normalize(Samples &e) {
    double s=0.;
    for(float x:e)s+=double(x)*x;
    if(s<1.e-18 || !std::isfinite(s))fail("CLAP · invalid embedding");
    const auto factor=float(1./std::sqrt(s));
    for(auto &x:e)x*=factor;
}
struct Roberta {
    QMap<QString,int> vocab,ranks;
    std::array<QChar,256> table;
    QRegularExpression pattern{R"('s|'t|'re|'ve|'m|'ll|'d| ?\p{L}+| ?\p{N}+| ?[^\s\p{L}\p{N}]+|\s+(?!\S)|\s+)",QRegularExpression::UseUnicodePropertiesOption};
    Roberta(){
        QFile f(Inference::model("tokenizer.json"));
        if(!f.open(QIODevice::ReadOnly))fail("CLAP · tokenizer.json");
        auto obj=QJsonDocument::fromJson(f.readAll()).object()["model"].toObject();
        const auto tokens=obj["vocab"].toObject();
        for(auto it=tokens.begin();it!=tokens.end();++it)vocab.insert(it.key(),it.value().toInt());
        int rank=0;
        auto list=obj["merges"].toArray();
        for(const auto &m:list) {
            const auto x=m.isArray()?m.toArray().toVariantList():List{};
            auto key=x.size()==2?x[0].toString()+" "+x[1].toString():m.toString();
            ranks.insert(key,rank++);
        }
        if(vocab.size()<50000 || ranks.size()<49000)fail("CLAP · incomplete tokenizer");
        int next=256;
        for(int i=0;i<256;i++)table[i]=QChar((i>=33 && i<=126) || (i>=161 && i<=172) || i>=174 ? i:next++);
    }
    std::vector<int64_t> encode(const QString &query) const {
        QString prompt=query.left(512).trimmed();
        auto iter=pattern.globalMatch(prompt);
        std::vector<int64_t> ids{0};ids.reserve(77);
        while(iter.hasNext() && ids.size()<76) {
            QStringList parts;
            const auto utf=iter.next().captured().toUtf8();
            for(unsigned char b:utf)parts.append(QString(table[b]));
            while(parts.size()>1) {
                int at=-1,best=INT_MAX;
                for(int i=0;i<parts.size()-1;++i) {
                    int rank=ranks.value(parts.at(i)+' '+parts.at(i+1),INT_MAX);
                    if(rank<best){at=i;best=rank;}
                }
                if(at<0)break;
                auto a=parts.at(at),b=parts.at(at+1);
                QStringList reduced;reduced.reserve(parts.size());
                for(int i=0;i<parts.size();++i) {
                    if(i+1<parts.size() && parts.at(i)==a && parts.at(i+1)==b){reduced.append(a+b);++i;}
                    else reduced.append(parts.at(i));
                }
                parts.swap(reduced);
            }
            for(auto &part:parts) {
                ids.push_back(vocab.value(part,3));
                if(ids.size()==76)break;
            }
        }
        ids.push_back(2);
        return ids;
    }
};

// HTSAT-fused short-clip input, matching ClapFeatureExtractor on a 10 s
// mono waveform. Periodic Hann, reflect padding, HTK mel scale and dB power.
class Features {
    Fourier fft{1024};
    Samples window=Samples(1024),input=Samples(1024);
    Bins output=Bins(513);
    struct Tap {int band;float weight;};
    std::array<std::vector<Tap>,513> matrix;
public:
    Features(){
        for(int i=0;i<1024;++i)window[i]=float(.5-.5*std::cos(tau*i/1024));
        auto mel=[](double x){return 2595.*std::log10(1.+x/700.);};
        std::array<double,66> edges{};
        for(int i=0;i<66;++i)
            edges[i]=700.*std::expm1(std::lerp(mel(50.),mel(14000.),i/65.)*std::log(10.)/2595.);
        for(int i=1;i<=512;++i){
            const double f=i*audioRate/1024.;
            for(int k=0;k<64;k++){
                const double x=(f-edges[k])/(edges[k+1]-edges[k]);
                const double y=(edges[k+2]-f)/(edges[k+2]-edges[k+1]);
                if(x>0. && y>0.)matrix[i].push_back({k,float(std::min(x,y))});
            }
        }
    }
    Samples operator()(const Clip &clip) {
        const int n=std::min(clip.frames(),clipSize);
        if(!n)fail("CLAP · empty excerpt");
        Samples mono(clipSize);
        for(int i=0;i<n;++i)mono[i]=(clip.pcm[2*i]+clip.pcm[2*i+1])*.5f;
        for(int j=n;j+n<=clipSize;j+=n)std::copy_n(mono.data(),n,mono.data()+j);
        constexpr int column=1001*64;
        Samples features(4*column);
        for(int t=0;t<=1000;++t) {
            int first=t*480-512;
            if(first>=0 && first+1024<=clipSize)windowSamples(mono.data()+first,window.data(),input.data(),1024);
            else for(int j=0;j<1024;++j) {
                int k=std::abs(first+j);
                if(k>=clipSize)k=2*clipSize-2-k;
                input[j]=mono[k]*window[j];
            }
            fft.forward(input.data(),output.data());
            float *m=features.data()+64*t;
            for(int k=1;k<=299;++k) {
                float energy=std::norm(output[k]);
                for(auto &tap:matrix[k])m[tap.band]+=energy*tap.weight;
            }
            for(int k=0;k<64;++k)m[k]=10.f*std::log10(std::max(1.e-10f,m[k]));
        }
        for(int c=1;c<4;++c)std::copy_n(features.data(),column,features.data()+c*column);
        return features;
    }
};
}
QString Inference::model(const QString &name) {
    QString base=QCoreApplication::applicationDirPath()+"/models/";
#ifdef AURALIS_QA
    const auto candidate=QDir::current().absoluteFilePath(".build/models/"+name);
    if(QFileInfo::exists(candidate))return candidate;
    if(!QFileInfo::exists(base+name))base=QDir::current().absoluteFilePath("Auralis/models/");
#endif
    return base+name;
}
Map Inference::availability() {
    auto present=[](QString file){return QFileInfo(model(file)).isFile();};
    auto gpu=graphics();
    QStringList half;
    for(int i=0;i<NetworkCount;++i)if(present(fp16Name(i)))half.append(fileNames[i]);
    return {{"cuda",gpu.cuda},{"cudaGpu",gpu.cudaName},{"vramMiB",gpu.cuda?gpu.cudaDedicated:gpu.dedicated},
            {"autoBudgetMiB",autoBudget(gpu.cuda?gpu.cudaDedicated:gpu.dedicated)},{"fp16",half},{"variableContext",variableContext()},{"mert",present(fileNames[Mert])},{"speech",present("whisper-encoder.onnx") && present("whisper-decoder.onnx") && present("whisper-tokenizer.json") && present("whisper-config.json")},
            {"gpu",gpu.name},{"search",present(fileNames[Audio]) && present(fileNames[Text]) && present("tokenizer.json")},
            {"voice",present(fileNames[Vocal]) && present(fileNames[BiGRU])},{"roformer",present(fileNames[BandSplit])},
            {"separation",present(fileNames[Separation])},{"notes",present(fileNames[Pitch])}};
}
struct Inference::Private {
    int preference;
    std::array<std::unique_ptr<Ort::Session>,NetworkCount> sessions;
    std::array<bool,NetworkCount> failed{};
    std::unique_ptr<GpuSession> device;
    Network active=NetworkCount;
    JobPtr current;
    bool useCuda=false,half=false,acceleratorAllowed=true;
    int budget=0,steps=801,overlap=25,peakMiB=0,chunks=0;
    QString precision="auto",executedPrecision;
    std::unique_ptr<Transcriber> transcriber;
    std::unique_ptr<Features> features;
    std::unique_ptr<Roberta> tokenizer;
    QMap<QString,Samples> descriptions;
    QString fallback,backend;
    Graphics graphicsInfo;
    Ort::MemoryInfo memory{nullptr};
    explicit Private(int pref):preference(pref),graphicsInfo(graphics()) {
        environment();
        memory=Ort::MemoryInfo::CreateCpu(OrtArenaAllocator,OrtMemTypeDefault);
    }
    bool canUseGpu(Network net) const {
        if(preference==1 || !acceleratorAllowed || failed[net])return false;
        if(net==BiGRU)return false;
        if(preference==0 && (net==Pitch || net==Text))return false;
        if(net==Text && useCuda)return false; // The text encoder uses CPU integer kernels.
        return useCuda || graphicsInfo.index>=0;
    }
    void configure(const Map &options,const JobPtr &job,bool bandSplit) {
        current=job;
        const auto requested=str(options,"precision","auto");
        const auto wantsCuda=(preference==0 || preference==3) && graphicsInfo.cuda;
        const int dedicated=wantsCuda?graphicsInfo.cudaDedicated:graphicsInfo.dedicated;
        int mib=integer(options,"vramMiB");
        if(mib<=0)mib=autoBudget(dedicated);
        if(dedicated>=1024)mib=std::min(mib,int(dedicated*.93));
        int seconds=integer(options,"chunkSeconds",0);
        const bool automatic=seconds!=2 && seconds!=4 && seconds!=8;
        if(automatic || !variableContext())seconds=8;
        const int ram=freeRam();
        auto gpuCost=[](int s){return 1152+320*s+24*s*s;};
        auto cpuCost=[](int s){return 512+350*s+16*s*s;};
        int previous=steps;
        acceleratorAllowed=preference!=1 && (wantsCuda || graphicsInfo.index>=0) && mib>=512;
        if(preference==3 && !wantsCuda) {
            acceleratorAllowed=false;fallback="CUDA 13 / NVIDIA driver unavailable";
        } else if(preference!=1 && mib<512)fallback="GPU budget under 512 MiB";
        if(bandSplit) {
            if(automatic && variableContext()) {
                while(seconds>2 && (acceleratorAllowed?gpuCost(seconds)>mib:cpuCost(seconds)>ram))seconds/=2;
            }
            if(acceleratorAllowed && gpuCost(seconds)>mib) {
                fallback="Insufficient GPU budget for this context";acceleratorAllowed=false;
            }
            if(acceleratorAllowed && requested=="fp32" && !wantsCuda) {
                fallback="Dynamic INT8 graph uses the CPU for FP32 activations";acceleratorAllowed=false;
            }
            if(!acceleratorAllowed && cpuCost(seconds)>ram) {
                if(variableContext())while(seconds>2 && cpuCost(seconds)>ram)seconds/=2;
                if(cpuCost(seconds)>ram)fail(QString("BS-RoFormer · %1 MiB available, estimated need %2 MiB").arg(ram).arg(cpuCost(seconds)));
            }
        }
        overlap=std::clamp(integer(options,"overlapPercent",25),5,75);
        steps=seconds*100+1;
        if(!acceleratorAllowed || requested!=precision || wantsCuda!=useCuda || budget!=mib || steps!=previous) {
            device.reset();active=NetworkCount;
        }
        if(steps!=previous)sessions[BandSplit].reset();
        precision=requested;useCuda=wantsCuda;budget=mib;peakMiB=chunks=0;
        executedPrecision.clear();failed.fill(false);
    }
    void loadCpu(Network net) {
        Ort::SessionOptions opts;
        opts.SetGraphOptimizationLevel(ORT_ENABLE_EXTENDED);
        opts.SetExecutionMode(ORT_SEQUENTIAL);
        opts.SetIntraOpNumThreads(std::clamp(QThread::idealThreadCount()/3,2,8));
        opts.SetInterOpNumThreads(1);
        opts.AddConfigEntry("session.intra_op.allow_spinning","0");
        opts.AddFreeDimensionOverrideByName("batch",1);
        if(net==BandSplit) {
            opts.AddFreeDimensionOverrideByName("frames",steps);
            opts.DisableCpuMemArena();opts.DisableMemPattern();
        }
        if(net==Mert)opts.AddFreeDimensionOverrideByName("samples",120000);
        if(net==Vocal)opts.AddFreeDimensionOverrideByName("samples",122880);
        if(net==Pitch)opts.AddFreeDimensionOverrideByName("unk__749",1);
        auto path=QDir::toNativeSeparators(Inference::model(fileNames[net])).toStdWString();
        sessions[net]=std::make_unique<Ort::Session>(environment(),path.c_str(),opts);
    }
    void fallbackCpu(Network net,const std::exception &error) {
        if(current && current->stop())fail("Cancelled");
        fallback=(useCuda?"CUDA · ":"DirectML · ")+QString::fromUtf8(error.what()).left(800);
        spdlog::warn("GPU fallback: {}",fallback.toStdString());
        device.reset();active=NetworkCount;failed[net]=true;
        if(net==BandSplit && freeRam()<512+350*((steps-1)/100)+16*((steps-1)/100)*((steps-1)/100))
            fail(fallback+" · CPU fallback exceeds available RAM");
    }
    std::vector<Ort::Value> evaluate(Network net,bool accelerated,const char *const *keys,Ort::Value *in,
                                     int count,const char *const *out,int total) {
        if(current && current->stop())fail("Cancelled");
        if(accelerated) {
            if(!device || active!=net) {
                device.reset();active=NetworkCount;
                sessions[net].reset();
                const auto alternate=Inference::model(fp16Name(net));
                half=precision!="fp32" && QFileInfo::exists(alternate);
                if(precision=="fp16" && !half)fallback="FP16 variant unavailable, using supplied model";
                const auto path=half?alternate:Inference::model(fileNames[net]);
                device=std::make_unique<GpuSession>(useCuda,path,useCuda?graphicsInfo.nvidia:graphicsInfo.index,budget,steps,current);
                active=net;
            }
            auto results=device->run(keys,in,count,out,total,current);
            peakMiB=std::max(peakMiB,device->peakMiB());
            executedPrecision=half?"FP16 mixed":net==BandSplit?"UINT8 / FP32":"FP32 I/O";
            backend=(useCuda?"CUDA · "+graphicsInfo.cudaName:"DirectML · "+graphicsInfo.name);
            if(half)backend+=" · FP16";
            return results;
        }
        if(!sessions[net])loadCpu(net);
        if(net!=BiGRU) {
            backend="CPU";executedPrecision=net==BandSplit?"UINT8 / FP32":"FP32 I/O";
            if(precision=="fp16" && fallback.isEmpty())fallback="FP16 GPU model unavailable on CPU";
        }
        return sessions[net]->Run(Ort::RunOptions{nullptr},keys,in,count,out,total);
    }

    std::unique_ptr<Fourier> demucsFft;
    template<class T> Ort::Value tensor(T *data,size_t n,std::initializer_list<int64_t> dims) {
        return Ort::Value::CreateTensor<T>(memory,data,n,dims.begin(),dims.size());
    }
    Samples demix(Samples &time) {
        constexpr int n=4096,bins=n/2,hop=1024,times=336,plane=times*bins,trim=1536;
        if(!demucsFft)demucsFft=std::make_unique<Fourier>(n);
        Samples spectrum(4*plane),block(n),window(n);
        Bins freq(bins+1);
        for(int i=0;i<n;++i)window[i]=float(.5-.5*std::cos(tau*i/n));
        for(int c=0;c<2;++c)for(int t=0;t<times;++t) {
            const int first=t*hop-trim;
            for(int j=0;j<n;++j) {
                int k=std::abs(first+j);
                if(k>=segment)k=2*segment-2-k;
                block[j]=time[c*segment+k]*window[j];
            }
            demucsFft->forward(block.data(),freq.data());
            for(int k=0;k<bins;k++) {
                const int pos=(c*2*bins+k)*times+t;
                spectrum[pos]=freq[k].real()/64.f;
                spectrum[pos+plane]=freq[k].imag()/64.f;
            }
        }
        auto input=tensor(time.data(),time.size(),{1,2,segment});
        auto spectra=tensor(spectrum.data(),spectrum.size(),{1,4,bins,times});
        const char *keys[]={"input","/model/Cast_3_output_0"};
        const char *outNames[]={"/model/Add_3_output_0","/model/Add_5_output_0"};
        Ort::Value inputs[]={std::move(input),std::move(spectra)};
        bool accelerated=canUseGpu(Separation);
        Samples predicted(8*segment);
        auto check=[](const char *branch,const float *a,size_t count,double limit) {
            double peak=0.,power=0.;
            for(size_t i=0;i<count;++i) {
                peak=std::max(peak,std::abs(double(a[i])));
                power+=double(a[i])*a[i];
            }

            const double rms=std::sqrt(power/count);
#ifdef AURALIS_QA
            qInfo()<<"HTDemucs"<<branch<<"rms"<<rms<<"peak"<<peak;
#endif
            if(!std::isfinite(rms) || rms>limit || peak>2048.)
                fail(QString("HTDemucs · %1 RMS %2 / peak %3").arg(branch).arg(rms).arg(peak));
        };
        check("input",time.data(),time.size(),8.);
        check("spectrum",spectrum.data(),spectrum.size(),4.);
        for(;;)try {
            auto outputs=evaluate(Separation,accelerated,keys,inputs,2,outNames,2);
            if(outputs.size()!=2 || outputs[0].GetTensorTypeAndShapeInfo().GetElementCount()!=16*plane ||
                outputs[1].GetTensorTypeAndShapeInfo().GetElementCount()!=8*segment)fail("HTDemucs · tensor shape");
            const auto *z=outputs[0].GetTensorData<float>();
            std::copy_n(outputs[1].GetTensorData<float>(),predicted.size(),predicted.data());
            check("wave decoder",predicted.data(),predicted.size(),4.);
            check("frequency decoder",z,16*plane,2.);
            // Normalized complex spectra, Hann synthesis with four-way overlap.
            // Two zero time frames at each end and zero Nyquist match HTDemucs.
            for(int c=0;c<8;++c)for(int t=0;t<times;++t) {
                for(int k=0;k<bins;++k) {
                    const int pos=(c*2*bins+k)*times+t;
                    freq[k]=Complex(z[pos],z[pos+plane]);
                }
                freq[bins]={};
                demucsFft->inverse(freq.data(),block.data());
                const int first=t*hop-trim;
                const int stop=std::min(n,segment-first);
                for(int j=std::max(0,-first);j<stop;++j)
                    predicted[c*segment+first+j]+=block[j]*(64.f/1.5f)*window[j];
            }
            check("synthesis",predicted.data(),predicted.size(),4.);
            break;
        } catch(const std::exception &e) {
            if(!accelerated)throw;
            fallbackCpu(Separation,e);accelerated=false;
        }
        return predicted;
    }
    Samples voice(Samples &wave) {
        bool accelerate=canUseGpu(Vocal);
        for(;;)try {
            const char *audio="audio",*features="feat",*out="salience";
            auto input=tensor(wave.data(),wave.size(),{1,int64_t(wave.size())});
            auto a=evaluate(Vocal,accelerate,&audio,&input,1,&features,1);
            if(a.size()!=1 || !a[0].IsTensor())fail("RMVPE · features");
            auto b=evaluate(BiGRU,false,&features,a.data(),1,&out,1);
            if(b.size()!=1 || !b[0].IsTensor())fail("RMVPE · salience");
            const auto n=b[0].GetTensorTypeAndShapeInfo().GetElementCount();
            if(n%360 || n/360<wave.size()/160 || n/360>wave.size()/160+32)fail("RMVPE · shape");
            const float *p=b[0].GetTensorData<float>();
            if(!std::all_of(p,p+n,[](float v){return v>=0 && v<=1.00001f;}))fail("RMVPE · invalid prediction");
            if(accelerate)backend+=" + CPU";
            return Samples(p,p+n);
        } catch(const std::exception &e) {
            if(!accelerate)throw;
            fallbackCpu(Vocal,e);accelerate=false;
        }
    }

    std::unique_ptr<Fourier> bandFft;
    Samples roformer(const Samples &pcm,int count,const JobPtr &job) {
        constexpr int n=2048,bins=1025,hop=441;
        const int times=steps,chunk=(times-1)*hop;
        if(!bandFft)bandFft=std::make_unique<Fourier>(n);
        // Complex LR pairs, frequency-major within each 10 ms frame.
        const int pad=(chunk-count)/2;
        Samples spectrum(times*bins*4),hann(n),time(n),vocal(2*count),weight(count);
        Bins freq(bins);
        for(int i=0;i<n;++i)hann[i]=float(.5-.5*std::cos(tau*i/n));
        for(int i=0;i<times;++i)for(int c=0;c<2;++c) {
            const int first=i*hop-n/2;
            for(int j=0;j<n;++j) {
                int k=std::abs(first+j);
                if(k>=chunk)k=2*chunk-2-k;
                k-=pad;
                time[j]=(k>=0 && k<count)?pcm[2*k+c]*hann[j]:0.f;
                if(!std::isfinite(time[j]))fail("BS-RoFormer · non-finite input");
            }
            bandFft->forward(time.data(),freq.data());
            for(int f=0;f<bins;++f) {
                const int pos=(i*bins+f)*4+2*c;
                spectrum[pos]=freq[f].real();spectrum[pos+1]=freq[f].imag();
            }
        }
        if(job->checkpoint())return {};
        auto x=tensor(spectrum.data(),spectrum.size(),{1,times,4*bins});
        const char *name="input";
        auto masks=run(BandSplit,&name,&x,1,"output",int(spectrum.size()));
        if(job->checkpoint())return {};
        for(int i=0;i<times;++i)for(int c=0;c<2;++c) {
            for(int f=0;f<bins;++f) {
                const int p=(i*bins+f)*4+2*c,m=((2*f+c)*times+i)*2;
                freq[f]=Complex(spectrum[p],spectrum[p+1])*Complex(masks[m],masks[m+1]);
            }
            bandFft->inverse(freq.data(),time.data());
            const int first=i*hop-n/2-pad;
            for(int j=std::max(0,-first);j<std::min(n,count-first);++j) {
                const int k=first+j;
                if(!c)weight[k]+=hann[j]*hann[j];
                vocal[2*k+c]+=time[j]*hann[j];
            }
        }
        for(int i=0;i<count;++i)for(int c=0;c<2;++c)vocal[2*i+c]/=std::max(1.e-8f,weight[i]);
        return vocal;
    }
    PitchActivations pitch(Samples &data) {
        // This small network is CPU-friendly. Explicit DirectML remains selectable.
        bool accelerate=canUseGpu(Pitch);
        for(;;)try {
            const char *in="serving_default_input_2:0";
            const char *out[]={"StatefulPartitionedCall:1","StatefulPartitionedCall:2","StatefulPartitionedCall:0"};
            auto input=tensor(data.data(),data.size(),{1,43844,1});
            auto v=evaluate(Pitch,accelerate,&in,&input,1,out,3);
            if(v.size()!=3)fail("Basic Pitch · outputs");
            PitchActivations p;
            Samples *to[]={&p.frames,&p.onsets,&p.contours};
            for(int i=0;i<3;++i){
                size_t count=172*(i==2?264:88);
                if(!v[i].IsTensor() || v[i].GetTensorTypeAndShapeInfo().GetElementCount()!=count)
                    fail("Basic Pitch · output shape");
                auto *base=v[i].GetTensorData<float>();
                if(!std::all_of(base,base+count,[](float a){return a>=0.f && a<=1.00001f;}))
                    fail("Basic Pitch · output range");
                to[i]->assign(base,base+count);
            }

            return p;
        } catch(const std::exception &e) {
            if(!accelerate)throw;
            fallbackCpu(Pitch,e);accelerate=false;
        }
    }
    Samples run(Network net,const char *const *keys,Ort::Value *tensors,int count,const char *output,int size) {
        bool accelerate=canUseGpu(net);
        for(;;)try {
            auto v=evaluate(net,accelerate,keys,tensors,count,&output,1);
            if(v.size()!=1 || !v[0].IsTensor() || v[0].GetTensorTypeAndShapeInfo().GetElementCount()!=size)
                fail(QString::fromLatin1(fileNames[net])+" · tensor shape");
            const auto *base=v[0].GetTensorData<float>();
            if(!std::all_of(base,base+size,[](float v){return std::isfinite(v);}))fail("ONNX · non-finite values");

            return Samples(base,base+size);
        } catch(const std::exception &e) {
            if(!accelerate)throw;
            fallbackCpu(net,e);accelerate=false;
        }
    }
};
Inference::Inference(int preference):d(std::make_unique<Private>(preference)){}
Inference::~Inference()=default;
QString Inference::backend() const {return d->backend;}
QString Inference::fallback() const {return d->fallback;}
Map Inference::resources() const {
    return {{"vramBudgetMiB",d->budget},{"vramPeakMiB",d->peakMiB},{"precision",d->executedPrecision},
            {"blocks",d->chunks},{"provider",d->backend.section(" · ",0,0)}};
}
void Inference::prepare(const QString &operation,bool alternate,const Map &options,const JobPtr &job) {
    d->fallback.clear();d->backend.clear();
    // Keep only the networks used together. The attention workspace for
    // separation need not coexist with a search indexer or an ASR decoder.
    const bool mert=alternate && (operation=="similar" || operation=="index");
    const bool cached=operation=="terms" || operation=="similar" || operation=="index" || operation=="tags";
    for(int i=0;i<NetworkCount;++i) {
        const bool keep=(cached && (mert?i==Mert:(i==Text || i==Audio))) ||
            (operation=="notes" && i==Pitch) ||
            (operation=="voice" && (i==Vocal || i==BiGRU)) ||
            (operation=="separate" && i==(alternate?BandSplit:Separation));
        if(!keep) {
            d->sessions[i].reset();
            if(i==d->active){d->device.reset();d->active=NetworkCount;}
        }
    }
    if(!cached){d->tokenizer.reset();d->features.reset();}
    if(operation!="speech")d->transcriber.reset();
    // Estimate the new context from RAM available after releasing unrelated models.
    d->configure(options,job,operation=="separate" && alternate);
}
Map Inference::speech(const Map &track,const Map &options,const JobPtr &job) {
    if(!d->transcriber)d->transcriber=std::make_unique<Transcriber>(environment());
    d->backend="CPU · INT8";d->executedPrecision="INT8";
    return d->transcriber->transcribe(track,options,job);
}
VocalPtr Inference::voice(const Map &track,const Map &options,const JobPtr &job) {
    return detectVoice(track,options,job,[this](Samples &x){return d->voice(x);});
}
NotePtr Inference::notes(const Map &track,const Map &options,const JobPtr &job) {
    return detectNotes(track,options,job,[this](Samples &x){return d->pitch(x);});
}
Samples Inference::text(const QString &query) {
    if(!d->tokenizer)d->tokenizer=std::make_unique<Roberta>();
    auto ids=d->tokenizer->encode(query);
    std::vector<int64_t> mask(ids.size(),1);
    if(d->preference==2){ids.resize(77,1);mask.resize(77,0);}
    int64_t n=int64_t(ids.size());
    const char *keys[]={"input_ids","attention_mask"};
    Ort::Value args[]={d->tensor(ids.data(),n,{1,n}),d->tensor(mask.data(),n,{1,n})};
    auto e=d->run(Text,keys,args,2,"text_embeds",dimension);
    normalize(e);
    return e;
}
Samples Inference::music(const Map &track,const JobPtr &job) {
    constexpr int sr=24000,length=sr*5,width=768,groups=3,features=width*groups;
    const auto duration=number(track,"duration");
    const int windows=duration>35?3:duration>12?2:1;
    Samples composite(features),wave(length),mask(length);
    for(int i=0;i<windows;++i) {
        if(job->checkpoint())return {};
        const auto center=duration*(i+.5)/windows;
        const auto begin=std::max(0.,center-length/(2.*sr));
        Reader reader;
        if(!reader.open(track,sr,begin,[job]{return job->stop();},1))fail(reader.error());
        int count=0;
        while(count<length && !job->checkpoint()) {
            const int n=reader.read(wave.data()+count,std::min(8192,length-count));
            if(n<=0)break;
            count+=n;
        }
        if(job->stop())return {};
        if(!reader.error().isEmpty())fail(reader.error());
        if(count<400)fail("MERT · insufficient input");
        double mean=std::accumulate(wave.begin(),wave.begin()+count,0.)/count,ss=0.;
        for(int j=0;j<count;++j)ss+=(wave[j]-mean)*(wave[j]-mean);
        const double inv=1./std::sqrt(ss/count+1.e-7);
        for(int j=0;j<count;++j)wave[j]=float((wave[j]-mean)*inv);
        std::fill(wave.begin()+count,wave.end(),0.f);
        std::fill_n(mask.begin(),count,1.f);std::fill(mask.begin()+count,mask.end(),0.f);
        const char *keys[]={"input_values","attention_mask"};
        Ort::Value args[]={d->tensor(wave.data(),length,{1,length}),d->tensor(mask.data(),length,{1,length})};
        auto layers=d->run(Mert,keys,args,2,"layer_embeddings",width*12);
        // Retain low, middle and high layer groups separately. Normalize
        // per layer first so a single large norm cannot dominate similarity.
        for(int l=0;l<12;++l) {
            auto *v=layers.data()+l*width;
            const auto factor=1.f/std::sqrt(std::max(1.e-20f,dotSamples(v,v,width)));
            auto *sum=composite.data()+(l/4)*width;
            for(int j=0;j<width;++j)sum[j]+=v[j]*factor;
        }
    }
    for(int group=0;group<groups;++group) {
        auto *v=composite.data()+group*width;
        const auto scale=1.f/std::sqrt(std::max(1.e-20f,dotSamples(v,v,width)));
        for(int j=0;j<width;++j)v[j]*=scale;
    }
    normalize(composite);
    return composite;
}
Map Inference::hints(const Map &track,const JobPtr &job) {
    const auto audio=embed(track,job);
    if(job->checkpoint())return {};
    const auto audioBackend=backend();
    struct Candidate {int group;const char *cn,*en,*caption;};
    static const Candidate words[]={
        {0,"器乐","Instrumental","instrumental music with no vocals"},
        {0,"演唱","Singing","a solo voice singing with musical accompaniment"},
        {0,"合唱","Choir","many voices singing together in a choir"},
        {0,"说话","Speech","a recording of a person speaking with no music"},
        {0,"环境声","Field recording","outdoor environmental sounds and natural ambience"},
        {0,"噪声","Noise","continuous static and white noise"},
        {1,"钢琴","Piano","music played on a grand piano"},
        {1,"吉他","Guitar","music with acoustic guitar strumming"},
        {1,"电吉他","Electric guitar","distorted electric guitar riffs and chords"},
        {1,"弦乐","Strings","string ensemble, bowed violins, violas and cellos"},
        {1,"铜管","Brass","brass section with horns and trumpets"},
        {1,"木管","Woodwinds","a woodwind melody played on flute or clarinet"},
        {1,"鼓","Drums","music with prominent drums and cymbals"},
        {1,"贝斯","Bass","music with a prominent plucked bass line"},
        {1,"合成器","Synth","electronic music played on synthesizers"},
        {1,"打击乐","Percussion","acoustic percussion instruments playing a rhythm"},
        {2,"管弦乐","Orchestral","an orchestral classical music performance"},
        {2,"爵士","Jazz","a live jazz ensemble improvisation"},
        {2,"电子","Electronic","electronic dance music with a steady beat"},
        {2,"摇滚","Rock","a rock band playing loud music"},
        {2,"民谣","Folk","traditional acoustic folk music"},
        {2,"流行","Pop","a modern pop song"},
        {2,"嘻哈","Hip-hop","a hip hop beat with rap vocals"},
        {2,"氛围","Ambient","ambient music with spacious sustained tones"},
        {3,"平静","Calm","gentle calm relaxing music"},
        {3,"欢快","Cheerful","cheerful upbeat happy music"},
        {3,"紧张","Tense","tense suspenseful music"},
        {3,"忧郁","Melancholy","slow melancholy and sad music"},
        {3,"激昂","Energetic","fast energetic powerful music"},
        {3,"庄严","Solemn","solemn majestic dramatic music"}
    };
    std::array<List,4> byType;
    int done=0;
    for(auto &w:words) {
        if(job->checkpoint())return {};
        const auto prompt=QString::fromUtf8(w.caption);
        auto it=d->descriptions.constFind(prompt);
        if(it==d->descriptions.cend()){auto e=text(prompt);it=d->descriptions.insert(prompt,std::move(e));}
        const auto score=dotSamples(it.value().data(),audio.data(),dimension);
        byType[w.group].append(Map{{"zh",w.cn},{"en",w.en},{"score",score},{"query",prompt}});
        job->percent=std::min(99,10+int(89.*(++done)/std::size(words)));
    }
    List rows;
    for(auto &group:byType) {
        std::stable_sort(group.begin(),group.end(),[](const QVariant &a,const QVariant &b){
            return number(a.toMap(),"score")>number(b.toMap(),"score");
        });
        rows.append(QVariant(group.mid(0,3)));
    }
    return {{"id",str(track,"id")},{"groups",rows},{"audioBackend",audioBackend}};
}
Samples Inference::embed(const Map &track,const JobPtr &job) {
    if(!d->features)d->features=std::make_unique<Features>();
    auto duration=number(track,"duration");
    const int count=duration>50?3:duration>22?2:1;
    Samples mixed(dimension);
    for(int i=0;i<count && !job->checkpoint();++i) {
        double start=std::max(0.,duration*(i+.5)/count-5.);
        auto clip=excerpt(track,audioRate,start,10.,[job]{return job->stop();});
        if(!clip.error.isEmpty())fail(clip.error);
        if(!clip.frames())fail("CLAP · no frames");
        auto features=(*d->features)(clip);
        bool longer=false;
        const char *keys[]={"input_features","is_longer"};
        Ort::Value args[]={d->tensor(features.data(),features.size(),{1,4,1001,64}),d->tensor(&longer,1,{1,1})};
        auto e=d->run(Audio,keys,args,2,"audio_embeds",dimension);
        normalize(e);
        for(int j=0;j<dimension;j++)mixed[j]+=e[j];
    }
    if(job->stop())return {};
    normalize(mixed);
    return mixed;
}

namespace {
class Stem {
    QSaveFile output;
    bool header() {
        QDataStream s(&output);s.setByteOrder(QDataStream::LittleEndian);
        const auto bytes=uint32_t(frames*8);
        s.writeRawData("RIFF",4);s<<quint32(bytes+36);
        s.writeRawData("WAVEfmt ",8);
        s<<quint32(16)<<quint16(3)<<quint16(2)<<quint32(demucsRate)<<quint32(8*demucsRate)<<quint16(8)<<quint16(32);
        s.writeRawData("data",4);s<<bytes;
        return s.status()==QDataStream::Ok;
    }
public:
    qint64 frames=0;
    explicit Stem(const QString &file):output(file) {
        if(!output.open(QIODevice::WriteOnly) || !header())fail(output.errorString());
    }
    void append(const float *p,int n) {
        if(8*(frames+n)>4294967259LL)fail("RIFF > 4 GiB");
        if(output.write(reinterpret_cast<const char*>(p),8*n)!=8*n)fail(output.errorString());
        frames+=n;
    }
    void finish() {
        if(!output.seek(0) || !header() || !output.commit())fail(output.errorString());
    }
};
}
// Overlap-add normalized stems directly to disk. Keep only one chunk and the
// previous overlap in memory, including when the input is a whole album.
Map Inference::separate(const Map &track,const QString &destination,bool four,bool roformer,double start,double length,const JobPtr &job) {
    if(roformer)four=false;
    const int chunk=roformer?441*(d->steps-1):segment;
    const int overlap=qRound(chunk*(d->overlap*.01)),stride=chunk-overlap;
    // Raised-cosine synthesis with a rolling weight sum. It also works when
    // windows overlap in three or four layers, and for partial final blocks.
    Samples fade(overlap),tailWeights(overlap),blend(overlap);
    for(int i=0;i<overlap;++i)fade[i]=float(.5-.5*std::cos(pi*(i+.5)/overlap));
    const QString modelName=roformer?"BS-RoFormer":"HTDemucs";
    Reader reader;
    if(!reader.open(track,demucsRate,start,[job]{return job->stop();}))fail(reader.error());
    const qint64 limit=length>0?qRound64(length*demucsRate):std::numeric_limits<qint64>::max();
    auto total=std::min<qint64>(limit,std::max<qint64>(1,qRound64((number(track,"duration")-start)*demucsRate)));
    if(!QFileInfo(destination).isDir())fail("Output folder");
    auto name=str(track,"title",QFileInfo(str(track,"path")).completeBaseName()).left(82);
    name.replace(QRegularExpression(R"([\\/:*?"<>|\x00-\x1F])"),"_");
    const int count=four?4:2;
    const QStringList keys=four?QStringList{"drums","bass","other","vocals"}:QStringList{"vocals","accompaniment"};
    QTemporaryDir temporary(QDir(destination).absoluteFilePath(".auralis-XXXXXX"));
    if(!temporary.isValid())fail(temporary.errorString());
    std::vector<std::unique_ptr<Stem>> writers;
    for(const auto &key:keys)writers.emplace_back(std::make_unique<Stem>(temporary.filePath(key+".wav")));
    Samples pcm(2*chunk),planar(2*chunk),result(count*2*chunk),tail(count*2*overlap);
    int carried=0;
    qint64 consumed=0,written=0;
    while(!job->checkpoint()) {
        auto wanted=int(std::min<qint64>(chunk-carried,limit-consumed));
        int got=0;
        while(got<wanted && !job->checkpoint()) {
            const auto n=reader.read(pcm.data()+2*(carried+got),std::min(16384,wanted-got));
            if(n<=0)break;
            got+=n;
        }
        if(job->stop())return {};
        if(!reader.error().isEmpty())fail(reader.error());
        const int available=got+carried;
        if(!available)break;
        consumed+=got;
        const bool last=got<wanted || consumed>=limit;
        const int toWrite=last?available:stride;
        if(!got && carried) {
            for(float x:tail)if(!(std::abs(x)<=2.f))fail(modelName+" · unsafe amplitude, export stopped");
            for(int c=0;c<count;c++)writers[c]->append(tail.data()+2*c*overlap,carried);
            written+=carried;break;
        }
        if(roformer) {
            auto vocal=d->roformer(pcm,available,job);
            if(job->checkpoint())return {};
            for(int k=0;k<2*available;++k) {
                result[k]=vocal[k];result[2*chunk+k]=pcm[k]-vocal[k];
            }
        } else {
            double mean=0,sq=0,stereoPower=0;
            for(int i=0;i<available;++i){
                const double m=(pcm[i*2]+pcm[i*2+1])*.5;
                mean+=m;sq+=m*m;
                stereoPower+=double(pcm[i*2])*pcm[i*2]+double(pcm[i*2+1])*pcm[i*2+1];
            }
            mean/=available;
            // Anti-phase stereo and very short ranges can have a near-silent mono sum.
            const double factor=std::sqrt(std::max({1.e-10,sq/available-mean*mean,stereoPower/(8.*available)}));
            // Center short chunks so that both ends have context.
            const int pad=(chunk-available)/2;
            std::fill(planar.begin(),planar.end(),0.f);
            for(int c=0;c<2;++c)for(int i=0;i<available;++i)
                planar[c*chunk+pad+i]=float((pcm[2*i+c]-mean)/factor);
            auto prediction=d->demix(planar);
            if(job->checkpoint())return {};
            auto sample=[&](int stem,int channel,int frame){
                return float(factor*prediction[(stem*2+channel)*chunk+frame+pad]+mean*.25);
            };
            for(int i=0;i<available;++i)for(int c=0;c<2;++c) {
                const int k=2*i+c;
                const float vocal=sample(3,c,i);
                if(four) {
                    const float drum=sample(0,c,i),bass=sample(1,c,i);
                    result[k]=drum;result[2*chunk+k]=bass;
                    result[4*chunk+k]=pcm[k]-vocal-drum-bass;
                    result[6*chunk+k]=vocal;
                } else {
                    result[k]=vocal;result[2*chunk+k]=pcm[k]-vocal;
                }
            }
        }
        ++d->chunks;
        for(int i=0;i<available;++i) {
            float prev=i<carried?tailWeights[i]:0.f;
            float weight=i<carried?fade[i]:1.f;
            if(!last && i>=stride)weight*=fade[chunk-1-i];
            const float norm=prev+weight;
            if(i<carried)blend[i]=weight/std::max(1.e-20f,norm);
            if(!last && i>=stride)tailWeights[i-stride]=norm;
        }
        for(int j=0;j<count;++j) {
            auto *out=result.data()+j*2*chunk;
            auto *prev=tail.data()+j*2*overlap;
            for(int i=0;i<carried;++i)for(int c=0;c<2;++c)
                out[2*i+c]=std::lerp(prev[2*i+c],out[2*i+c],blend[i]);
        }
        // Derive the complementary stem after blending to retain exact frame
        // correspondence and minimize the reconstruction residual at seams.
        for(int k=0;k<2*available;++k) {
            if(four)result[4*chunk+k]=float(double(pcm[k])-result[k]-result[2*chunk+k]-result[6*chunk+k]);
            else result[2*chunk+k]=pcm[k]-result[k];
        }
        for(int j=0;j<count;++j) {
            auto *out=result.data()+j*2*chunk;
            auto *prev=tail.data()+j*2*overlap;
            for(int k=0;k<2*toWrite;++k)
                if(!(std::abs(out[k])<=2.f))fail(modelName+" · unsafe amplitude, export stopped");
            writers[j]->append(out,toWrite);
            if(!last)std::copy_n(out+stride*2,overlap*2,prev);
        }
        written+=toWrite;
        job->percent=int(std::clamp(99.*written/total,0.,99.));
        if(last)break;
        std::memmove(pcm.data(),pcm.data()+2*stride,2*overlap*sizeof(float));carried=overlap;
    }
    if(job->stop())return {};
    if(!written)fail(modelName+" · empty input");
    for(auto &w:writers)w->finish();
    writers.clear();
    if(job->stop())return {};
    // Publish the complete set in one rename, without replacing existing files.
    QString folder;
    const QString base=QDir(destination).absoluteFilePath(name+(four?" - 4 stems":" - 2 stems"));
    for(int i=0;i<10000;++i) {
        auto path=i?base+QString(" (%1)").arg(i+1):base;
        if(QFileInfo::exists(path))continue;
        if(QDir().rename(temporary.path(),path)){folder=path;break;}
        if(!QFileInfo::exists(path))fail("Unable to publish stems");
    }
    if(folder.isEmpty())fail("Unable to create a distinct output folder");
    temporary.setAutoRemove(false);
    List stems;
    for(const auto &k:keys)stems.append(Map{{"key",k},{"path",QDir(folder).filePath(k+".wav")}});
    job->percent=100;
    return {{"model",modelName},{"blockFrames",chunk},{"overlapFrames",overlap},{"overlapPercent",d->overlap},{"folder",folder},{"stems",stems},{"frames",written},{"rate",demucsRate},{"source",str(track,"title")},{"start",start}};
}
}

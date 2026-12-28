#include "Channel.h"
#include <windows.h>
#include <objbase.h>
#include <avrt.h>
#include <xmmintrin.h>
#include <algorithm>
#include <array>
#include <cmath>
#include <cstring>
#include <string>
#include <memory>
#include "ClapEffect.h"
#include <pluginterfaces/base/ibstream.h>
#include <pluginterfaces/vst/ivstaudioprocessor.h>
#include <pluginterfaces/vst/ivsteditcontroller.h>
#include <pluginterfaces/vst/ivsthostapplication.h>
#include <pluginterfaces/vst/ivstprocesscontext.h>
#include <pluginterfaces/vst/ivstparameterchanges.h>

namespace {
using namespace Steinberg;
using namespace Steinberg::Vst;
using namespace bridge;

bool match(const TUID a,const TUID b) {return !std::memcmp(a,b,sizeof(TUID));}
// These callbacks have fixed lifetime and outlive the plugin.
#define Lifetime \
    uint32 PLUGIN_API addRef() override {return 2;} \
    uint32 PLUGIN_API release() override {return 1;}
struct Host final:IHostApplication,IComponentHandler {
    std::atomic_bool latencyChanged=false;
    Lifetime
    tresult PLUGIN_API queryInterface(const TUID id,void **obj) override {
        if(!obj)return kInvalidArgument;
        *obj=nullptr;
        if(match(id,FUnknown_iid)||match(id,IHostApplication_iid)) *obj=static_cast<IHostApplication*>(this);
        if(match(id,IComponentHandler_iid)) *obj=static_cast<IComponentHandler*>(this);
        if(!*obj)return kNoInterface;
        addRef(); return kResultOk;
    }
    tresult PLUGIN_API getName(String128 name) override {
        std::memcpy(name,u"Auralis",sizeof(u"Auralis"));return kResultOk;
    }
    tresult PLUGIN_API createInstance(TUID,TUID,void **obj) override {
        if(obj)*obj=nullptr;
        return kNoInterface;
    }
    tresult PLUGIN_API beginEdit(ParamID) override {return kResultOk;}
    tresult PLUGIN_API performEdit(ParamID,ParamValue) override {return kResultOk;}
    tresult PLUGIN_API endEdit(ParamID) override {return kResultOk;}
    tresult PLUGIN_API restartComponent(int32 flags) override {
        if(flags&kLatencyChanged) {latencyChanged=true;return kResultOk;}
        return kNotImplemented;
    }
};
struct Value final:IParamValueQueue {
    Lifetime
    tresult PLUGIN_API queryInterface(const TUID id,void **obj) override {
        if(!obj)return kInvalidArgument;
        *obj=match(id,IParamValueQueue_iid)||match(id,FUnknown_iid)?this:nullptr;
        return *obj?kResultOk:kNoInterface;
    }
    ParamID pid=0;
    double value=0;
    ParamID PLUGIN_API getParameterId() override {return pid;}
    int32 PLUGIN_API getPointCount() override {return 1;}
    tresult PLUGIN_API getPoint(int32 i,int32 &offset,ParamValue &val) override {
        if(i!=0)return kInvalidArgument;
        offset=0;val=value;return kResultOk;
    }
    tresult PLUGIN_API addPoint(int32,ParamValue,int32 &) override {return kNotImplemented;}
};
struct Changes final:IParameterChanges {
    Lifetime
    tresult PLUGIN_API queryInterface(const TUID id,void **obj) override {
        if(!obj)return kInvalidArgument;
        *obj=match(id,IParameterChanges_iid)||match(id,FUnknown_iid)?this:nullptr;
        return *obj?kResultOk:kNoInterface;
    }
    std::array<Value,maxControls> list{};
    int32 n=0;
    int32 PLUGIN_API getParameterCount() override {return n;}
    IParamValueQueue* PLUGIN_API getParameterData(int32 i) override {
        return i>=0 && i<n ? &list[i]:nullptr;
    }
    IParamValueQueue* PLUGIN_API addParameterData(const ParamID&,int32&) override {return nullptr;}
};
class StateIO final: public IBStream {
    Channel &m;
    int32 cursor=0;
    bool writable=false;
public:
    explicit StateIO(Channel &channel,bool write=false):m(channel),writable(write) {if(write)m.length=0;}
    Lifetime
    tresult PLUGIN_API queryInterface(const TUID id,void **obj) override {
        if(!obj)return kInvalidArgument;
        *obj=match(id,IBStream_iid)||match(id,FUnknown_iid)?static_cast<IBStream*>(this):nullptr;
        return *obj?kResultOk:kNoInterface;
    }
    tresult PLUGIN_API read(void *dst,int32 bytes,int32 *got) override {
        if(got)*got=0;
        if(!dst || bytes<0 || cursor>int32(m.length))return kInvalidArgument;
        auto n=std::min<int32>(bytes,int32(m.length)-cursor);
        std::memcpy(dst,m.state+cursor,n);cursor+=n;
        if(got)*got=n;
        return n==bytes?kResultOk:kResultFalse;
    }
    tresult PLUGIN_API write(void *src,int32 bytes,int32 *written) override {
        if(written)*written=0;
        if(!writable || !src || bytes<0 || bytes>maxState-cursor)return kInvalidArgument;
        std::memcpy(m.state+cursor,src,bytes);cursor+=bytes;
        m.length=std::max<uint32_t>(m.length,cursor);
        if(written)*written=bytes;
        return kResultOk;
    }
    tresult PLUGIN_API tell(int64 *pos) override {if(!pos)return kInvalidArgument;*pos=cursor;return kResultOk;}
    tresult PLUGIN_API seek(int64 offset,int32 mode,int64 *pos) override {
        if(offset< -maxState || offset>maxState || mode<0 || mode>2)return kInvalidArgument;
        auto to=offset+(mode==kIBSeekCur?cursor:mode==kIBSeekEnd?int32(m.length):0);
        if(to<0 || to>(writable?maxState:int(m.length)))return kInvalidArgument;
        if(to>m.length){std::fill(m.state+m.length,m.state+to,0);m.length=uint32_t(to);}
        cursor=int32(to);if(pos)*pos=to;return kResultOk;
    }
};
#undef Lifetime

template<typename T> void release(T *&p) {if(p)p->release();p=nullptr;}
class Effect {
    Host app;
    HMODULE dll=nullptr;
    bool initialized=false,componentReady=false,external=false,active=false,processing=false;
    IPluginFactory *factory=nullptr;
    IComponent *device=nullptr;
    IAudioProcessor *processor=nullptr;
    IEditController *controller=nullptr;
    IConnectionPoint *toProcessor=nullptr,*toController=nullptr;
    Changes changes;
    std::array<double,maxControls> prev{};
    ProcessContext ctx{};
    int count=0;
    int mode=kRealtime;
    using Entry=bool(PLUGIN_API*)();
    void controls(Channel &mem) {
        if(device->queryInterface(IEditController_iid,(void**)&controller)!=kResultOk || !controller) {
            TUID cid{};
            if(device->getControllerClassId(cid)!=kResultOk ||
               factory->createInstance(cid,IEditController_iid,(void**)&controller)!=kResultOk || !controller)return;
            if(controller->initialize(static_cast<IHostApplication*>(&app))!=kResultOk) {release(controller);return;}
            external=true;
        }
        controller->setComponentHandler(&app);
        if(external) {
            device->queryInterface(IConnectionPoint_iid,(void**)&toProcessor);
            controller->queryInterface(IConnectionPoint_iid,(void**)&toController);
            if(toProcessor && toController) {
                toProcessor->connect(toController);
                toController->connect(toProcessor);
            }
        }
        if(mem.length) {StateIO in(mem);controller->setComponentState(&in);}
        const auto size=std::clamp<int>(controller->getParameterCount(),0,65536);
        for(int i=0;i<size && count<maxControls;i++) {
            ParameterInfo info{};
            if(controller->getParameterInfo(i,info)!=kResultOk ||
               (info.flags&(ParameterInfo::kIsReadOnly|ParameterInfo::kIsHidden|ParameterInfo::kIsProgramChange|ParameterInfo::kIsBypass))) continue;
            auto &param=mem.params[count];
            param.id=info.id;param.steps=std::max(0,int(info.stepCount));
            std::memcpy(param.title,info.title,sizeof(param.title));
            param.title[127]=0;
            double x=controller->getParamNormalized(info.id);
            if(!std::isfinite(x) || x<0 || x>1)x=info.defaultNormalizedValue;
            param.initial=std::isfinite(x)?std::clamp(x,0.,1.):0.;
            prev[count]=mem.values[count]=param.initial;
            ++count;
        }
        mem.count=count;
    }
public:
    int load(Channel &mem) {
        if(mem.rate<8000 || mem.rate>768000 || mem.path[pathSize-1])return 1;
        auto len=wcslen(mem.path);
        if(len<=5 || _wcsicmp(mem.path+len-5,L".vst3")!=0)return 1;
        dll=LoadLibraryExW(mem.path,nullptr,LOAD_LIBRARY_SEARCH_DLL_LOAD_DIR|LOAD_LIBRARY_SEARCH_DEFAULT_DIRS);
        if(!dll)return 1;
        auto init=(Entry)GetProcAddress(dll,"InitDll");
        if(init && !init())return 2;
        initialized=true;
        auto getFactory=(GetFactoryProc)GetProcAddress(dll,"GetPluginFactory");
        if(!getFactory || !(factory=getFactory()))return 2;
        PFactoryInfo vendor{};
        if(factory->getFactoryInfo(&vendor)==kResultOk)
            std::memcpy(mem.vendor,vendor.vendor,std::min(sizeof(vendor.vendor),sizeof(mem.vendor)-1));
        const int n=std::clamp<int>(factory->countClasses(),0,4096);
        for(int i=0;i<n;i++) {
            PClassInfo entry{};
            if(factory->getClassInfo(i,&entry)!=kResultOk ||
                std::strncmp(entry.category,kVstAudioEffectClass,sizeof(entry.category))) continue;
            if(factory->createInstance(entry.cid,IComponent_iid,(void**)&device)==kResultOk && device) {
                std::memcpy(mem.name,entry.name,std::min(sizeof(entry.name),sizeof(mem.name)-1));
                break;
            }
        }
        if(!device || device->initialize(static_cast<IHostApplication*>(&app))!=kResultOk)return 3;
        componentReady=true;
        if(device->queryInterface(IAudioProcessor_iid,(void**)&processor)!=kResultOk || !processor ||
           processor->canProcessSampleSize(kSample32)!=kResultOk)return 4;
        if(mem.length) {
            if(mem.length>maxState)return 8;
            StateIO input(mem);
            if(device->setState(&input)!=kResultOk)return 8;
        }
        controls(mem);
        if(device->getBusCount(kAudio,kInput)<1 || device->getBusCount(kAudio,kOutput)<1)return 5;
        using namespace SpeakerArr;
        auto layout=[](int n){return n==8?k71Music:n==6?k51:n==5?k50:n==4?k40Music:kStereo;};
        int chosen=0;
        for(int n:{mem.channels,2,6,8,4,5}) {
            if(n!=2 && n!=4 && n!=5 && n!=6 && n!=8)continue;
            if(n>mem.channels && mem.offline!=2)continue;
            SpeakerArrangement in=layout(n),out=in;
            processor->setBusArrangements(&in,1,&out,1);
            bool supported=true;
            for(auto dir:{kInput,kOutput}) {
                SpeakerArrangement bus=0;
                if(processor->getBusArrangement(dir,0,bus)!=kResultOk || bus!=layout(n)){supported=false;break;}
            }
            if(supported){chosen=n;break;}
        }
        if(!chosen)return 5;
        mem.channels=chosen;
        for(auto dir:{kInput,kOutput}) {
            for(int i=0;i<std::clamp<int>(device->getBusCount(kAudio,dir),0,128);++i)
                device->activateBus(kAudio,dir,i,i==0);
        }
        mode=mem.offline==1?kOffline:kRealtime;
        ProcessSetup setup{mode,kSample32,blockSize,double(mem.rate)};
        if(processor->setupProcessing(setup)!=kResultOk) {
            if(mode==kRealtime) return 6;
            setup.processMode=mode=kRealtime;
            if(processor->setupProcessing(setup)!=kResultOk)return 6;
        }
        if(device->setActive(true)!=kResultOk)return 6;
        active=true;
        processor->setProcessing(true);
        processing=true;
        ctx.state=ProcessContext::kPlaying;
        ctx.sampleRate=mem.rate;
        mem.latency=processor->getLatencySamples();
        return 0;
    }
    bool save(Channel &m) {
        StateIO out(m,true);
        return device && device->getState(&out)==kResultOk;
    }
    bool run(Channel &mem,int n) {
        if(n<=0 || n>blockSize || !processor) return false;
        changes.n=0;
        for(int i=0;i<count;i++) {
            const double x=mem.values[i];
            if(x!=prev[i] && std::isfinite(x) && x>=0 && x<=1) {
                auto &p=changes.list[changes.n++];
                p.pid=mem.params[i].id; p.value=prev[i]=x;
                if(controller)controller->setParamNormalized(p.pid,x);
            }
        }
        if(mem.channels<2 || mem.channels>maxChannels)return false;
        float *ins[maxChannels]{},*outs[maxChannels]{};
        // WAVEFORMATEXTENSIBLE uses rear before side, VST3 uses side before rear.
        for(int c=0;c<mem.channels;c++) {
            int k=(mem.channels==8 && c>=4)?(c^2):c;
            ins[c]=mem.input[k];outs[c]=mem.output[k];std::fill_n(outs[c],n,0.f);
        }
        AudioBusBuffers input,output;
        input.channelBuffers32=ins; output.channelBuffers32=outs;
        input.numChannels=output.numChannels=mem.channels;
        ctx.projectTimeSamples=mem.projectFrame;
        ProcessData data;
        data.processMode=mode;
        data.numInputs=data.numOutputs=1;
        data.inputs=&input; data.outputs=&output;
        data.numSamples=n;
        data.inputParameterChanges=&changes;
        data.processContext=&ctx;
        auto ok=processor->process(data)==kResultOk;
        if(app.latencyChanged.exchange(false) || changes.n || ctx.projectTimeSamples==0)
            mem.latency=processor->getLatencySamples();
        ctx.projectTimeSamples+=n;
        return ok;
    }
    ~Effect() {
        if(processing)processor->setProcessing(false);
        if(active)device->setActive(false);
        if(toProcessor && toController) {
            toProcessor->disconnect(toController);
            toController->disconnect(toProcessor);
        }
        release(toProcessor);release(toController);
        if(controller)controller->setComponentHandler(nullptr);
        if(controller && external)controller->terminate();
        release(controller);release(processor);
        if(device && componentReady)device->terminate();
        release(device);release(factory);
        if(initialized)if(auto exit=(Entry)GetProcAddress(dll,"ExitDll"))exit();
        if(dll)FreeLibrary(dll);
    }
};

int runHost(const std::wstring &key) {
    if(key.size()!=36 || key.find_first_not_of(L"0123456789abcdef-")!=std::wstring::npos)return 1;
    auto label=L"Local\\Auralis-"+key;
    HANDLE mapping=OpenFileMappingW(FILE_MAP_ALL_ACCESS,FALSE,label.c_str());
    if(!mapping)return 1;
    auto mem=static_cast<Channel*>(MapViewOfFile(mapping,FILE_MAP_ALL_ACCESS,0,0,sizeof(Channel)));
    if(!mem)return 1;
    HANDLE ready=OpenEventW(EVENT_MODIFY_STATE,FALSE,(label+L"-done").c_str());
    HANDLE request=OpenEventW(SYNCHRONIZE,FALSE,(label+L"-go").c_str());
    HANDLE parent=OpenProcess(SYNCHRONIZE,FALSE,mem->parent);
    if(!ready || !request || !parent)return 1;
    {
        if(mem->path[pathSize-1])return 1;
        const auto path=std::wstring(mem->path);
        bool useClap=path.size()>=5 && _wcsicmp(path.c_str()+path.size()-5,L".clap")==0;
        Effect effect;ClapEffect clap;
        mem->status=useClap?clap.load(*mem):effect.load(*mem);
        SetEvent(ready);
        if(!mem->status) {
            DWORD idx=0;
            HANDLE priority=mem->offline?nullptr:AvSetMmThreadCharacteristicsW(L"Audio",&idx);
            HANDLE watch[]={parent,request};
            for(;;) {
                if(useClap)clap.idle();
                auto event=MsgWaitForMultipleObjects(2,watch,FALSE,useClap?30:INFINITE,QS_ALLINPUT);
                if(event==WAIT_TIMEOUT)continue;
                if(event==WAIT_OBJECT_0+2) {
                    MSG msg{};
                    while(PeekMessageW(&msg,nullptr,0,0,PM_REMOVE)) {
                        TranslateMessage(&msg);DispatchMessageW(&msg);
                    }
                    continue;
                }
                if(event!=WAIT_OBJECT_0+1 || mem->frames==0)break;
                if(mem->frames==-1) {
                    if(!(useClap?clap.save(*mem):effect.save(*mem)))mem->length=0;
                    SetEvent(ready);continue;
                }
                mem->status=(useClap?clap.run(*mem,mem->frames):effect.run(*mem,mem->frames))?0:7;
                SetEvent(ready);
                if(mem->status)break;
            }
            if(priority)AvRevertMmThreadCharacteristics(priority);
        }
    }
    UnmapViewOfFile(mem);
    for(auto h:{parent,request,ready,mapping})CloseHandle(h);
    return 0;
}
}
int WINAPI wWinMain(HINSTANCE,HINSTANCE,PWSTR arguments,int) {
    SetErrorMode(SEM_FAILCRITICALERRORS|SEM_NOGPFAULTERRORBOX|SEM_NOOPENFILEERRORBOX);
    _MM_SET_FLUSH_ZERO_MODE(_MM_FLUSH_ZERO_ON);
    if(FAILED(CoInitializeEx(nullptr,COINIT_APARTMENTTHREADED)))return 1;
    int status=1;
    try {status=runHost(arguments);}catch(...) {}
    CoUninitialize();
    return status;
}

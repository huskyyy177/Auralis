// A tiny VST3 with separate controller and processor values. Only the
// IParameterChanges delivered to process() can actually change the gain.
#include <pluginterfaces/vst/ivstaudioprocessor.h>
#include <pluginterfaces/vst/ivsteditcontroller.h>
#include <pluginterfaces/vst/ivstparameterchanges.h>
#include <cstring>
#include <cstdlib>
using namespace Steinberg;
using namespace Steinberg::Vst;
namespace {
const TUID classId=INLINE_UID(0xD01D41AC,0xBD8A4111,0xAA57DC38,0x00010041);
bool same(const TUID a,const TUID b) {return !std::memcmp(a,b,sizeof(TUID));}
#define R tresult PLUGIN_API
struct TestEffect final:IComponent,IAudioProcessor,IEditController {
    uint32 refs=1;
    double gain=0.5;
    uint32 PLUGIN_API addRef() override{return ++refs;}
    uint32 PLUGIN_API release() override{auto n=--refs;if(!n)delete this;return n;}
    R queryInterface(const TUID id,void **p) override {
        *p=nullptr;
        if(same(id,FUnknown_iid)||same(id,IComponent_iid)) *p=static_cast<IComponent*>(this);
        if(same(id,IAudioProcessor_iid)) *p=static_cast<IAudioProcessor*>(this);
        if(same(id,IEditController_iid)) *p=static_cast<IEditController*>(this);
        if(!*p)return kNoInterface;
        addRef();return kResultOk;
    }
    R initialize(FUnknown *h) override{return h?kResultOk:kResultFalse;}
    R terminate() override{return kResultOk;}
    R getControllerClassId(TUID) override{return kNotImplemented;}
    R setIoMode(IoMode) override{return kResultOk;}
    int32 PLUGIN_API getBusCount(MediaType t,BusDirection) override{return t==kAudio;}
    R getBusInfo(MediaType,BusDirection d,int32,BusInfo &b) override{
        b.mediaType=kAudio;b.direction=d;b.channelCount=2;b.busType=kMain;b.flags=BusInfo::kDefaultActive;
        return kResultOk;
    }
    R getRoutingInfo(RoutingInfo &,RoutingInfo &) override{return kNotImplemented;}
    R activateBus(MediaType,BusDirection,int32,TBool) override{return kResultOk;}
    R setActive(TBool) override{return kResultOk;}
    R setState(IBStream*) override{return kNotImplemented;}
    R getState(IBStream*) override{return kNotImplemented;}
    R setBusArrangements(SpeakerArrangement*,int32,SpeakerArrangement*,int32) override{return kResultOk;}
    R getBusArrangement(BusDirection,int32,SpeakerArrangement &a) override{a=SpeakerArr::kStereo;return kResultOk;}
    R canProcessSampleSize(int32 t) override{return t==kSample32?kResultOk:kResultFalse;}
    uint32 PLUGIN_API getLatencySamples() override{return 0;}
    R setupProcessing(ProcessSetup &p) override{return p.maxSamplesPerBlock>=1?kResultOk:kResultFalse;}
    R setProcessing(TBool) override{return kResultOk;}
    R process(ProcessData &p) override {
        if(auto c=p.inputParameterChanges)for(int i=0;i<c->getParameterCount();++i) {
            auto queue=c->getParameterData(i);
            int32 offset=0;
            if(queue && queue->getParameterId()==73)queue->getPoint(0,offset,gain);
        }
        // Deliberate child-process exit at the test-only sentinel.
        if(gain==.9375)std::_Exit(21);
        for(int ch=0;ch<2;++ch)for(int i=0;i<p.numSamples;++i)
            p.outputs[0].channelBuffers32[ch][i]=float(p.inputs[0].channelBuffers32[ch][i]*gain);
        return kResultOk;
    }
    uint32 PLUGIN_API getTailSamples() override{return 0;}
    R setComponentState(IBStream*) override{return kNotImplemented;}
    int32 PLUGIN_API getParameterCount() override{return 1;}
    R getParameterInfo(int32 i,ParameterInfo &p) override{
        if(i)return kInvalidArgument;
        p.id=73;p.flags=ParameterInfo::kCanAutomate;p.defaultNormalizedValue=.5;
        std::memcpy(p.title,u"Gain",sizeof(u"Gain"));return kResultOk;
    }
    R getParamStringByValue(ParamID,ParamValue,String128) override{return kNotImplemented;}
    R getParamValueByString(ParamID,TChar*,ParamValue&) override{return kNotImplemented;}
    ParamValue PLUGIN_API normalizedParamToPlain(ParamID,ParamValue x) override{return x;}
    ParamValue PLUGIN_API plainParamToNormalized(ParamID,ParamValue x) override{return x;}
    ParamValue PLUGIN_API getParamNormalized(ParamID) override{return .5;}
    R setParamNormalized(ParamID,ParamValue) override{return kResultOk;}
    R setComponentHandler(IComponentHandler*) override{return kResultOk;}
    IPlugView* PLUGIN_API createView(FIDString) override{return nullptr;}
};
struct Factory final:IPluginFactory {
    uint32 PLUGIN_API addRef() override{return 2;}
    uint32 PLUGIN_API release() override{return 1;}
    R queryInterface(const TUID id,void **obj) override{
        *obj=same(id,FUnknown_iid)||same(id,IPluginFactory_iid)?this:nullptr;
        return *obj?kResultOk:kNoInterface;
    }
    R getFactoryInfo(PFactoryInfo *v) override{std::memcpy(v->vendor,"Auralis",8);return kResultOk;}
    int32 PLUGIN_API countClasses() override{return 1;}
    R getClassInfo(int32,PClassInfo *info) override{
        *info=PClassInfo(classId,PClassInfo::kManyInstances,kVstAudioEffectClass,"Gain Fixture");return kResultOk;
    }
    R createInstance(FIDString cid,FIDString iid,void **obj) override{
        if(!same(cid,classId)||!same(iid,IComponent_iid))return kNoInterface;
        *obj=static_cast<IComponent*>(new TestEffect);return kResultOk;
    }
} factory;
}
extern "C" __declspec(dllexport) IPluginFactory* PLUGIN_API GetPluginFactory() {return &factory;}

#include "Performance.h"
#include <windows.h>

namespace audio {
namespace {
quint64 cycles() {
    ULONG64 n=0;
    return QueryThreadCycleTime(GetCurrentThread(),&n)?n:0;
}
quint64 cpuTicks() {
    FILETIME creation,exit,kernel,user;
    if(!GetThreadTimes(GetCurrentThread(),&creation,&exit,&kernel,&user))return 0;
    auto ticks=[](FILETIME t){return quint64(t.dwHighDateTime)<<32 | t.dwLowDateTime;};
    return ticks(kernel)+ticks(user);
}
}
void PerfTiming::add(qint64 ns,quint64 cpu) {
    const double us=std::max(0.,ns*.001);
    ++count;cycles+=cpu;maximumUs=std::max(maximumUs,us);totalUs+=us;
    const int bin=std::clamp(int(4.*std::log2(std::max(1.,us*64.))),0,bins-1);
    ++distribution[bin];
}
double PerfTiming::percentile(double p) const {
    int remain=int(std::ceil(count*p));
    for(int i=0;i<bins;++i) {
        remain-=int(distribution[i]);
        if(remain<=0)return std::min(maximumUs,std::exp2((i+1)*.25)/64.);
    }
    return maximumUs;
}
void PerfLevel::add(const float *pcm,int n) {
    for(int i=0;i<n;++i) {
        const double x=pcm[i];
        if(!std::isfinite(x)) {++invalid;continue;}
        ++samples;square+=x*x;peak=std::max(peak,std::abs(x));
        clips+=std::abs(x)>=.999999;
    }
}
Map PerfFrame::describe() const {
    const auto clock=1.e6*audioFrames/rate;
    const auto keys=[] {auto names=dspOrder();for(int i=0;i<8;++i)names.append("effect:"+QString::number(i));return names;}();
    auto timing=[&](const PerfTiming &tim) {
        Map row{{"blocks",tim.count},{"averageUs",tim.totalUs/std::max(tim.count,1)},{"p50Us",tim.percentile(.5)},
            {"p95Us",tim.percentile(.95)},{"maxUs",tim.maximumUs},{"budgetPercent",100.*tim.totalUs/clock}};
        if(tim.cycles && block.cycles) {
            row["cyclesPerFrame"]=double(tim.cycles)/audioFrames;
            row["cpuShare"]=100.*tim.cycles/block.cycles;
        }
        return row;
    };
    auto levels=[](Map &row,const PerfLevel &in,const PerfLevel &out) {
        auto rms=[](const PerfLevel &level){return db(std::sqrt(level.square/std::max<quint64>(1,level.samples)));};
        row["inPeak"]=db(in.peak);row["inRms"]=rms(in);row["peak"]=db(out.peak);row["rms"]=rms(out);
        row["clips"]=out.clips;row["nonFinite"]=out.invalid;
    };
    auto result=timing(block);
    levels(result,input,output);
    auto previous=&input;
    List stages;
    for(int i=0;i<count;++i) {
        const auto &item=nodes[i];
        auto row=timing(item.work);
        row["name"]=keys.value(item.code);row["latencySamples"]=item.delay;
        row["minLatency"]=item.minDelay;row["maxLatency"]=item.maxDelay;
        levels(row,*previous,item.output);previous=&item.output;
        stages.append(row);
    }
    result["stages"]=stages;result["rate"]=rate;result["channels"]=channels;
    result["seconds"]=elapsed;result["frames"]=audioFrames;
    result["blockMin"]=minFrames;result["blockMax"]=maxFrames;result["capture"]=capture;
    if(!capture){result["paddingMin"]=minPadding;result["paddingMax"]=maxPadding;}
    result["budgetMisses"]=misses;result["fullScaleTotal"]=clipEvents;result["invalidTotal"]=invalidSamples;
    if(threadCpu>=0)result["threadCpu"]=threadCpu;
    return result;
}
void PerfStream::publish(const PerfFrame &frame) {
    const unsigned w=written.load(std::memory_order_relaxed);
    if(w-read.load(std::memory_order_acquire)>=capacity)return;
    ring[w%capacity]=frame;written.store(w+1,std::memory_order_release);
}
bool PerfStream::latest(PerfFrame &frame) {
    const auto n=written.load(std::memory_order_acquire);
    if(n==read.load(std::memory_order_relaxed))return false;
    frame=ring[(n-1)%capacity];
    read.store(n,std::memory_order_release);return true;
}
PerfProbe::PerfProbe(PerfStream &target,int id,int hz,int ch,bool capture):stream(target) {
    frame.serial=id;frame.rate=hz;frame.channels=ch;frame.capture=capture;
    clock.start();
}
void PerfProbe::restart(bool reset) {
    PerfFrame next;
    next.serial=frame.serial;next.rate=frame.rate;next.channels=frame.channels;next.capture=frame.capture;
    next.revision=stream.revision.load(std::memory_order_relaxed);
    frame=next;
    if(reset)totalMisses=clips=invalid=0;
    cpu=cpuTicks();start=clock.nsecsElapsed();active=true;
}
bool PerfProbe::begin(int n,int padding) {
    if(!stream.enabled.load(std::memory_order_relaxed)) {active=false;return false;}
    if(!active || stream.revision.load(std::memory_order_relaxed)!=frame.revision)restart(true);
    frames=n;index=0;
    frame.minPadding=std::min(frame.minPadding,padding);frame.maxPadding=std::max(frame.maxPadding,padding);
    frame.minFrames=std::min(frame.minFrames,n);frame.maxFrames=std::max(frame.maxFrames,n);
    blockCycles=cycles();block=clock.nsecsElapsed();return true;
}
DspTap *PerfProbe::tap(const float *input,MeterTap &selected) {
    if(!active)return selected.wanted>=0?&selected:nullptr;
    meter=selected.wanted>=0?&selected:nullptr;
    frame.input.add(input,frames*frame.channels);
    return this;
}
void PerfProbe::before(int) {
    nodeCycles=cycles();node=clock.nsecsElapsed();
}
void PerfProbe::observe(int code,const float *pcm,int n,int channels,int latency) {
    const auto ns=clock.nsecsElapsed()-node;
    const auto ticks=cycles();
    if(meter)meter->observe(code,pcm,n,channels,latency);
    if(index>=int(frame.nodes.size()))return;
    if(index<frame.count && frame.nodes[index].code!=code) {active=false;return;}
    auto &item=frame.nodes[index++];
    item.code=code;item.delay=latency;
    item.minDelay=std::min(item.minDelay,latency);item.maxDelay=std::max(item.maxDelay,latency);
    item.work.add(ns,ticks>=nodeCycles?ticks-nodeCycles:0);
    const auto before=item.output.invalid;
    item.output.add(pcm,n*channels);
    invalid+=item.output.invalid-before;
}
void PerfProbe::finish(const float *out) {
    if(!active)return;
    if(frame.block.count && frame.count!=index) {active=false;return;}
    frame.count=index;
    const auto then=clock.nsecsElapsed(),ns=then-block;
    const auto ticks=cycles();
    frame.block.add(ns,ticks>=blockCycles?ticks-blockCycles:0);
    frame.audioFrames+=frames;
    if(double(ns)*frame.rate>1.e9*frames)++totalMisses;
    const auto before=frame.output.clips;
    frame.output.add(out,frames*frame.channels);
    clips+=frame.output.clips-before;
    if(then-start<450000000)return;
    const auto total=cpuTicks();
    frame.elapsed=(then-start)*1.e-9;
    if(total>=cpu && total>0)frame.threadCpu=(total-cpu)*1.e-5/frame.elapsed;
    frame.misses=totalMisses;frame.clipEvents=clips;frame.invalidSamples=invalid;
    stream.publish(frame);
    restart(false);
}
void DeviceClock::sample(Map &info,int rate) {
    info.remove("clockPpm");info.remove("clockFitSeconds");info.remove("clockJitterMs");
    if(!info.contains("clockFrames") || rate<=0)return;
    const double seconds=number(info,"clockTimestamp")*1.e-7;
    Point v{seconds,number(info,"clockFrames")};
    if(seconds<=0 || v.f<=0)return;
    if(count) {
        const auto &prev=rows[(next+int(rows.size())-1)%rows.size()];
        if(v.t<=prev.t || v.f<=prev.f)return;
        if(std::abs((v.f-prev.f)/rate-(v.t-prev.t))>.075)reset();
        else if(v.t-prev.t<.09)return;
    }
    rows[next]=v;next=(next+1)%int(rows.size());
    count=std::min(count+1,int(rows.size()));
    const auto &first=rows[count<int(rows.size())?0:next];
    if(count<20 || seconds-first.t<3.)return;
    double x=0,y=0,xx=0,xy=0,yy=0;
    for(int i=0;i<count;++i) {
        const auto a=rows[i].t-first.t,b=(rows[i].f-first.f)/rate-a;
        x+=a;y+=b;xx+=a*a;xy+=a*b;yy+=b*b;
    }
    xx-=x*x/count;xy-=x*y/count;yy-=y*y/count;
    if(xx<1.e-8)return;
    const auto slope=xy/xx;
    info["clockPpm"]=slope*1.e6;
    info["clockFitSeconds"]=seconds-first.t;
    info["clockJitterMs"]=1000.*std::sqrt(std::max(0.,(yy-xy*slope)/(count-2)));
}
}

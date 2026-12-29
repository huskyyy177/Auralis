#pragma once
#include "Dsp.h"
#include <array>

namespace audio {
// The render thread writes a bounded, single-producer / single-consumer
// stream. Names, percentiles and QVariant trees are built by the UI thread.
struct PerfTiming {
    static constexpr int bins=112;
    std::array<unsigned,bins> distribution{};
    double totalUs=0,maximumUs=0;
    quint64 cycles=0;
    int count=0;
    void add(qint64 ns,quint64 cpu);
    double percentile(double p) const;
};
struct PerfLevel {
    double square=0,peak=0;
    quint64 clips=0,invalid=0,samples=0;
    void add(const float *pcm,int count);
};
struct PerfNode {
    PerfTiming work;
    PerfLevel output;
    int code=-1,delay=0,minDelay=INT_MAX,maxDelay=0;
};
struct PerfFrame {
    std::array<PerfNode,24> nodes;
    PerfLevel input,output;
    PerfTiming block;
    int serial=0,revision=0,count=0,rate=0,channels=0;
    int minFrames=INT_MAX,maxFrames=0,minPadding=INT_MAX,maxPadding=0;
    qint64 audioFrames=0,misses=0,clipEvents=0,invalidSamples=0;
    double threadCpu=-1,elapsed=0;
    bool capture=false;
    Map describe() const;
};
class PerfStream {
    static constexpr unsigned capacity=4;
    std::array<PerfFrame,capacity> ring;
    alignas(64) std::atomic_uint written=0;
    alignas(64) std::atomic_uint read=0;
public:
    std::atomic_bool enabled=false;
    std::atomic_int revision=0;
    void publish(const PerfFrame &frame);
    bool latest(PerfFrame &frame);
};
class PerfProbe final:public DspTap {
    PerfStream &stream;
    PerfFrame frame;
    QElapsedTimer clock;
    qint64 start=0,block=0,node=0,totalMisses=0,clips=0,invalid=0;
    quint64 cpu=0,blockCycles=0,nodeCycles=0;
    int index=0,frames=0;
    bool active=false;
    MeterTap *meter=nullptr;
    void restart(bool reset);
public:
    PerfProbe(PerfStream &target,int serial,int rate,int channels,bool capture);
    void reset(){active=false;}
    bool begin(int count,int padding);
    DspTap *tap(const float *input,MeterTap &selected);
    void before(int code) override;
    void observe(int code,const float *pcm,int frames,int channels,int latency) override;
    void finish(const float *output);
};
class DeviceClock {
    struct Point {double t=0,f=0;};
    std::array<Point,160> rows{};
    int count=0,next=0;
public:
    void reset(){count=next=0;}
    void sample(Map &info,int rate);
};
}

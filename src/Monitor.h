#pragma once
#include "Dsp.h"
namespace audio {
struct TapSample {
    float inL,inR,fxL,fxR,outL,outR;
    int hz,epoch,node=-1;
};
class TapBus {
    static constexpr unsigned capacity=1u<<18;
    std::vector<TapSample> ring=std::vector<TapSample>(capacity);
    alignas(64) std::atomic_uint wr=0;
    alignas(64) std::atomic_uint rd=0;
public:
    std::atomic_int drops=0;
    void push(const float *raw,const float *fx,const float *out,int channels,int frames,int rate,int generation,int node=-1);
    void drain(std::vector<TapSample> &dst);
    void discard();
};
struct HistoryPoint {
    QVector<float> bands;
    float rms=-180,peak=-180,moment=-180,shortTerm=-180;
    double seconds=0;
};
struct LiveData {
    int rate=48000,n=4096;
    double seconds=0;
    quint64 stream=0,sequence=0;
    Map values,parameters;
    QString title;
    double position=0.;
    Samples spectrum,hold,right,before,wave,amplitude,octaves,centers,frequencies;
    std::vector<HistoryPoint> history;
    bool preview=true;
    bool valid() const {return !spectrum.empty();}
};
using LivePtr=std::shared_ptr<LiveData>;
bool writeMeterData(const QString &path,const QString &kind,const LivePtr &frame,
                    double historySeconds,bool json,const JobPtr &job);
struct Monitor {
    explicit Monitor(int rate,const Map &options);
    void feed(const TapSample *data,int n);
    void measure(bool full=true);
    void clearPeaks();
    void setOptions(const Map &params);
    LivePtr data;
    static LivePtr preview(const Map &t,double pos,const Map &settings,const Map &config,const JobPtr &job={});
private:
    Map opt;
    int hz=0,n=0,head=0,ringSize=0,totalInBlock=0,frame=0;
    qint64 received=0,clips=0;
    Samples ring,pre,buffer,raw,levels,avg;
    Samples mono,reference,binEdges;
    std::unique_ptr<Spectrum> fft;
    std::unique_ptr<Loudness> loud;
    double sxx=0,syy=0,sxy=0,sx=0,sy=0,peakL=0,peakR=0,peakEver=0,sumL=0,sumR=0;
    double lastPitch=0,lastLufs=-180,lastRange=0;
    void resetBlock();
};
}

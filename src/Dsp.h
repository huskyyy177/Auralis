#pragma once
#include "Spectral.h"
namespace audio {
Map defaultDsp();
Map normalizeDsp(const Map &config);
QStringList dspOrder();
QStringList orderedModules(const Map &config);
Samples eqFrequencies(int count);
double trackGain(const Map &t, const Map &settings, const Map &metrics);
QStringList activeNodes(const Map &config);
int nodeCode(const QString &key);
struct DspTap {
    virtual ~DspTap()=default;
    virtual void before(int) {}
    virtual void observe(int code,const float *pcm,int frames,int channels,int latency)=0;
};
struct MeterTap final:DspTap {
    int wanted=-1,found=-1;
    float *output;
    MeterTap(int code,float *out):wanted(code),output(out) {}
    void observe(int code,const float *pcm,int frames,int channels,int) override {
        if(wanted==code) {std::copy_n(pcm,frames*channels,output);found=code;}
    }
};
Map analyzeNodes(const Map &track,const Map &config,const Map &options,const JobPtr &job);
class Dsp {
public:
    Dsp(const Map &config,int rate,int channels=2,bool offline=false);
    ~Dsp();
    Dsp(const Dsp&)=delete;
    void process(float *buf,int frames,double seconds=-1.,double speed=1.,DspTap *tap=nullptr);
    QByteArray snapshot(const QString &key);
    QString error() const;
    int latency() const;
    Map effectsStatus() const;
    bool empty() const;
    bool updateVst(const Map &values,const Map &automation);
    double response(double frequency) const;
    double reduction() const;
private:
    struct State;
    std::unique_ptr<State> d;
};
struct RenderResult { QString error; qint64 frames=0; };
RenderResult renderComparison(const Map &a,const Map &b,const Map &result,const QString &branch,
                             const QString &path,const JobPtr &job);
RenderResult renderAudio(const Map &t, const QString &path, double begin,double end,const Map &config,int rate,int bits,bool dither,const JobPtr &job);
}

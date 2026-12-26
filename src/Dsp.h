#pragma once
#include "Spectral.h"
namespace audio {
Map defaultDsp();
Map normalizeDsp(const Map &config);
QStringList dspOrder();
QStringList orderedModules(const Map &config);
Samples eqFrequencies(int count);
double trackGain(const Map &t, const Map &settings, const Map &metrics);
class Dsp {
public:
    Dsp(const Map &config,int rate,int channels=2,bool offline=false);
    ~Dsp();
    Dsp(const Dsp&)=delete;
    void process(float *buf,int frames,double seconds=-1.,double speed=1.);
    QByteArray snapshot(const QString &key);
    QString error() const;
    int latency() const;
    bool empty() const;
    bool updateVst(const Map &values,const Map &automation);
    double response(double frequency) const;
    double reduction() const;
private:
    struct State;
    std::unique_ptr<State> d;
};
struct RenderResult { QString error; qint64 frames=0; };
RenderResult renderAudio(const Map &t, const QString &path, double begin,double end,const Map &config,int rate,int bits,bool dither,const JobPtr &job);
}

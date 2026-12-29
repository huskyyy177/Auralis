#pragma once
#include "Spectral.h"

namespace audio {
// The leading tap is held back by the difference in *reported* plugin
// latency. Intentional phase shifts, delays and tails remain in the null.
class NodePair {
public:
    NodePair(int rate,int channels,int channel,Spectrum &spectrum);
    void add(const float *first,int delayA,const float *second,int delayB,
             qint64 position,int count,qint64 end);
    Map finish(const QString &a,const QString &b,List &spectrum);
private:
    void transform();
    const int hz,ch,channel,n;
    Spectrum &fft;
    Samples history,left,right;
    Bins aBins,bBins;
    std::vector<std::complex<double>> xy;
    std::vector<double> xx,yy,residual;
    double sumA=0,sumB=0,cross=0,difference=0,peak=0,normal=0;
    int delay=0,offset=0,windows=0,filled=0;
    qint64 frames=0;
};
}

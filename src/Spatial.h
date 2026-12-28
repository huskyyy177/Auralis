#pragma once
#include "Spectral.h"

namespace audio {
// ACN/SN3D data uses W,Y,Z,X. For speaker channels the bearing is an
// energy centroid, not a reconstruction of individual sound objects.
class SpatialAnalysis {
    struct Placement {
        QString label;
        double az=0,el=0,x=0,y=0,z=0;
        bool lfe=false,known=false;
    };
    using Matrix=std::array<std::array<double,24>,24>;
    int channels,rate;
    bool ambix=false,assumed=false;
    std::array<Placement,24> speakers;
    Matrix total{},chunk{};
    std::array<double,24> sums{};
    std::array<std::array<double,10>,24> bands{};
    qint64 filled=0,count=0,step=0;
    List timeline;
    double start;
    std::unique_ptr<Spectrum> analyzer;
    Samples spectralWindow,mono;
    int spectrumCount=0;
    std::vector<int> band;
    Map direction(const Matrix &data) const;
    void addSpectrum();
    void finishChunk();
public:
    SpatialAnalysis(int ch,int rate,const Map &track,qint64 expected,double begin,bool forceAmbix);
    void feed(const float *pcm,int n);
    Map finish();
};
}

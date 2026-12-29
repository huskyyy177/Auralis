#pragma once
#include "Spectral.h"

namespace audio {
#ifndef AURALIS_LITE
class PerceptualGrade {
    struct Stream;
    std::unique_ptr<Stream> stream;
public:
    PerceptualGrade(const QString &mode,int rate,double spl,double seconds);
    ~PerceptualGrade();
    void add(const float *a,const float *b,int frames);
    Map finish();
};
#endif

// Full-reference, masked error in critical bands. Inputs are unnormalised
// Hann spectra of the two channels. All accumulation is in linear power.
class MaskingAnalysis {
    static constexpr int bands=25;
    using Powers=std::array<double,bands>;
    struct Pair {Powers ref{},test{},error{},previous{};};
    Pair channels[2];
    Powers ath{},sum{},peak{},center{},counts{};
    std::array<Powers,bands> spread{};
    double norm=0.,release=0.,lsd=0.,weight=0.,total=0.,maximum=-180.,worst=0.,calibration=0.;
    qint64 cells=0,above=0;
    struct Slice {
        double sum=0.,max=-180.,worst=0.,hz=0.,weight=0.,lsd=0.;
        int count=0,above=0;
    };
    double begin=0.,interval=.1;
    std::vector<Slice> slices;
    std::vector<int> band;
public:
    MaskingAnalysis(int rate,int n,int hop,double spl,double from=0.,double duration=0.);
    List timeline() const;
    void addChannel(int channel,const Bins &a,const Bins &b,const Bins &diff);
    void advance(double time);
    Map result() const;
};
}

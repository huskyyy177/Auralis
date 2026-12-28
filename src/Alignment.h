#pragma once
#include "Audio.h"

namespace audio {
// Times refer to A. Positive delay means read a later point of B.
// Store seconds, so the very same map works at a different device rate.
class TimeMap {
    double offset=0,skew=0;
    std::vector<std::pair<double,double>> knots;
public:
    TimeMap()=default;
    explicit TimeMap(const Map &result);
    double delay(double time) const;
    double source(double time) const {return time+delay(time);}
    double inverse(double sourceTime,double upper) const;
    bool integral(int rate) const;
};

// A sequential 96-tap polyphase interpolator. Runs on the decoder thread,
// never on the endpoint callback. The input Reader is opened at startTime().
class WarpedStereo {
    TimeMap map;
    int rate;
    qint64 cursor,base,end;
    Samples buffer;
    bool eof=false;
    double source(qint64 frame) const;
public:
    static constexpr int radius=48;
    WarpedStereo(TimeMap timeline,int hz,double start);
    double startTime() const {return double(base)/rate;}
    int read(Reader &reader,float *out,int frames);
};
// The comparison, PCM probe and unquantized WAV export all use this exact
// time map and single-precision gain convention. Frame zero is on A's grid.
class AlignedPair {
    Reader a,b;
    WarpedStereo warped;
    int rate;
    float gainA,gainB;
    double start;
public:
    AlignedPair(const Map &alignment,double first,double dbA,double dbB);
    bool open(const Map &first,const Map &second,const Interrupt &stop);
    int read(float *x,float *y,float *difference,int frames);
    QString error() const {return a.error()+b.error();}
};
Map estimateAlignment(const Map &a,const Map &b,const Map &options,int rate,const JobPtr &job);
// Read mono samples from a uniform fractional grid (synchronized sweeps).
Samples sampleGrid(const Samples &input,double first,double step,int count,const JobPtr &job);
}

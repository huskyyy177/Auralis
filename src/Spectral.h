#pragma once
#include "Audio.h"
#include <complex>
#include <array>
#include <mutex>
#ifdef AURALIS_FFTW
#include <fftw3.h>
#endif
extern "C" {
#include <libavutil/tx.h>
#include <ebur128.h>
}

namespace audio {
using Complex=std::complex<float>;
using Bins=std::vector<Complex>;
inline int fftSize(int n) {
    int k=256; while(k<65536 && k<n) k*=2; return k;
}
class Fourier {
public:
    friend class Spectrum;
    explicit Fourier(int n);
    ~Fourier();
    Fourier(const Fourier&)=delete;
    bool valid() const { return fwd && back; }
    void forward(float *src, Complex *dest) const;
    void inverse(Complex *src, float *dest) const;
    const int size;
private:
#ifdef AURALIS_FFTW
    float *time=nullptr;
    fftwf_complex *frequency=nullptr;
    fftwf_plan fwd=nullptr,back=nullptr;
#else
    AVTXContext *ctx=nullptr,*inv=nullptr;
    av_tx_fn fwd=nullptr,back=nullptr;
#endif
};
std::mutex &plannerLock();
const char *simdTarget();
void windowStereo(const float *p,const float *w,float *out,int n,int mode);
void magnitudeBins(const float *p,float *out,int n,float norm);
void windowSamples(const float *samples,const float *window,float *out,int count);
float dotSamples(const float *x,const float *h,int n);
double waveletPower(const float *left,const float *right,const float *re,const float *im,int radius);
void decimateHalf(const float *input,const float *coeff,float *dst,int count);
void accumulateBins(const float *x,const float *h,float *sum,int n);
void scaleOutput(const float *samples,float *out,float gain,int count);
class Spectrum {
public:
    Spectrum(int n,int window);
    void measure(const float *pcm,int stride=1,int count=-1);
    void measureStereo(const float *pcm,int mode);
    float peakHz(int rate,int start=1,int end=-1) const;
    float peakAmplitude(int start=1,int end=-1) const;
    int maxBin(int start=1,int end=-1) const;
    const int size;
    Fourier fft;
    Samples values,win;
#ifndef AURALIS_FFTW
    Samples temp;
    Bins bins;
#endif
    double norm=0,noiseBandwidth=0;
private:
    float *input() {
#ifdef AURALIS_FFTW
        return fft.time;
#else
        return temp.data();
#endif
    }
    void finish();
};
class Loudness {
public:
    Loudness(int rate,int channels=2,bool mono=false,bool fileBased=false,QString layout={});
    ~Loudness();
    Loudness(const Loudness&)=delete;
    void add(const float *p,int n);
    double integrated() const;
    double shortTerm() const;
    double momentary() const;
    double range() const;
    double truePeak(int channel=-1,bool recent=false) const;
    double maximumMomentary() const {return bestMoment;}
    double psr() const {return lastPsr;}
    void drainTruePeak();
private:
    ebur128_state *state=nullptr;
    int hz=0,count=0;
    qint64 frames=0;
    int part=0,block=0;
    bool fineMoments=false;
    qint64 slices=0;
    std::array<double,40> shortEnergies{};
    double bestMoment=-180.;
    std::array<double,30> peaks{};
    double lastPsr=-180.,partPeak=-180.;
};
double sampleChannel(float l,float r,int mode);
double interpolatePeak(const Samples &mag,int k);
QString noteLabel(double freq);
List arrayValues(const Samples &a,int maxCount=0);
Samples sampleValues(const QVariant &a);
double correlateLag(const Samples &a,const Samples &b,int limit,int &lag,int minLag=0);
double pitchOf(const float *samples,int n,int rate,float *confidence=nullptr);
}

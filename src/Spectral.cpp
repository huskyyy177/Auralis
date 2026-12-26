#include "Spectral.h"
#include <numeric>
#include <mutex>

namespace audio {
std::mutex &plannerLock() {static std::mutex m;return m;}
#ifdef AURALIS_FFTW
Fourier::Fourier(int n):size(n) {
    static_assert(sizeof(Complex)==sizeof(fftwf_complex));
    time=fftwf_alloc_real(n);
    frequency=fftwf_alloc_complex(n/2+1);
    if(time && frequency) {
        std::lock_guard guard(plannerLock());
        fwd=fftwf_plan_dft_r2c_1d(n,time,frequency,FFTW_ESTIMATE);
        back=fftwf_plan_dft_c2r_1d(n,frequency,time,FFTW_ESTIMATE);
    }
    if(!valid()) {
        std::lock_guard guard(plannerLock());
        if(fwd) fftwf_destroy_plan(fwd);
        if(back) fftwf_destroy_plan(back);
        fftwf_free(time);fftwf_free(frequency);
        throw std::runtime_error("FFTW allocation failed");
    }
}
Fourier::~Fourier() {
    std::lock_guard guard(plannerLock());
    fftwf_destroy_plan(fwd); fftwf_destroy_plan(back);
    fftwf_free(time); fftwf_free(frequency);
}
void Fourier::forward(float *src,Complex *dest) const {
    std::memcpy(time,src,sizeof(float)*size);
    fftwf_execute(fwd);
    std::memcpy(dest,frequency,sizeof(Complex)*(size/2+1));
}
void Fourier::inverse(Complex *src,float *dest) const {
    std::memcpy(frequency,src,sizeof(Complex)*(size/2+1));
    fftwf_execute(back);
    float scale=1.f/size;
    for(int i=0;i<size;++i) dest[i]=time[i]*scale;
}
#else
Fourier::Fourier(int n):size(n) {
    static_assert(sizeof(Complex)==sizeof(AVComplexFloat));
    float norm=1.f/size, unity=1.f;
    if(av_tx_init(&ctx,&fwd,AV_TX_FLOAT_RDFT,0,size,&unity,AV_TX_UNALIGNED)<0 ||
       av_tx_init(&inv,&back,AV_TX_FLOAT_RDFT,1,size,&norm,AV_TX_UNALIGNED)<0)
        throw std::runtime_error("Cannot initialise RDFT");
}
Fourier::~Fourier() { av_tx_uninit(&ctx); av_tx_uninit(&inv); }
void Fourier::forward(float *src,Complex *dest) const { fwd(ctx,dest,src,sizeof(float)); }
void Fourier::inverse(Complex *src,float *dest) const { back(inv,dest,src,sizeof(Complex)); }
#endif

Spectrum::Spectrum(int n,int window):size(n),fft(n),values(n/2+1),win(n)
#ifndef AURALIS_FFTW
    ,temp(n),bins(n/2+1)
#endif
{
    double sum=0,sq=0;
    for(int i=0;i<n;++i) {
        double t=tau*i/n, w=1;
        switch(window) {
        case 0: w=.5-.5*std::cos(t); break;
        case 1: w=.54-.46*std::cos(t); break;
        case 2: w=.35875-.48829*std::cos(t)+.14128*std::cos(2*t)-.01168*std::cos(3*t); break;
        case 3: w=.21557895-.41663158*std::cos(t)+.277263158*std::cos(2*t)-.083578947*std::cos(3*t)+.006947368*std::cos(4*t); break;
        case 4: w=1.; break;
        case 5: w=.42-.5*std::cos(t)+.08*std::cos(2*t); break;
        }
        win[i]=float(w); sum+=w; sq+=w*w;
    }
    norm=2./sum; noiseBandwidth=n*sq/(sum*sum);
}
void Spectrum::measure(const float *pcm,int stride,int count) {
    const int n=count<0?size:std::min(count,size);
    auto dst=input();
    if(stride==1) windowSamples(pcm,win.data(),dst,n);
    else if(stride==2) windowStereo(pcm,win.data(),dst,n,1);
    else for(int i=0;i<n;++i) dst[i]=pcm[i*stride]*win[i];
    std::fill(dst+n,dst+size,0.f);
    finish();
}
double sampleChannel(float l,float r,int mode) {
    if(mode==1) return l;
    if(mode==2) return r;
    if(mode==4) return .5*(l-r);
    return .5*(l+r);
}
void Spectrum::measureStereo(const float *pcm,int mode) {
    windowStereo(pcm,win.data(),input(),size,mode);
    finish();
}
void Spectrum::finish() {
    // Window into the FFTW plan's aligned input, then consume its complex
    // output directly. No temporary time or bin array on this path.
#ifdef AURALIS_FFTW
    fftwf_execute(fft.fwd);
    magnitudeBins(&fft.frequency[0][0],values.data(),int(values.size()),float(norm));
#else
    fft.forward(temp.data(),bins.data());
    magnitudeBins(reinterpret_cast<const float*>(bins.data()),values.data(),int(values.size()),float(norm));
#endif
    values.front()*=.5f; values.back()*=.5f;
}
double interpolatePeak(const Samples &mag,int k) {
    if(k<=0 || k+1>=int(mag.size())) return 0.;
    auto x=db(mag[k-1]),y=db(mag[k]),z=db(mag[k+1]);
    if(std::abs(x-2*y+z)<.0001f) return 0.;
    return std::clamp(.5*(x-z)/(x-2*y+z),-.5,.5);
}
int Spectrum::maxBin(int start,int end) const {
    start=std::clamp(start,0,size/2);
    if(end<0) end=int(values.size());
    end=std::clamp(end,start+1,int(values.size()));
    return int(std::max_element(values.begin()+start,values.begin()+end)-values.begin());
}
float Spectrum::peakHz(int rate,int start,int end) const {
    auto k=maxBin(start,end);
    return values[k]<1e-8f?0:float((k+interpolatePeak(values,k))*rate/size);
}
float Spectrum::peakAmplitude(int start,int end) const {
    auto k=maxBin(start,end); double offset=interpolatePeak(values,k);
    if(offset==0.) return values[k];
    return float(amp(db(values[k])-.25*(db(values[k-1])-db(values[k+1]))*offset));
}

Loudness::Loudness(int rate,int channels,bool mono,bool fileBased,QString layout):hz(rate),count(channels) {
    // Offline measurements retain the unquantized block energies. In a live
    // stream the fixed histogram bounds memory irrespective of session length.
    state=ebur128_init(channels,rate,EBUR128_MODE_I|EBUR128_MODE_LRA|EBUR128_MODE_TRUE_PEAK|
                       (fileBased?0:EBUR128_MODE_HISTOGRAM));
    if(!state)return;
    fineMoments=fileBased && hz%100==0;
    if(mono && channels==2) ebur128_set_channel(state,1,EBUR128_UNUSED);
    if(channels==4 && (layout=="4.0" || layout=="3.1")) {
        ebur128_set_channel(state,2,EBUR128_CENTER);
        ebur128_set_channel(state,3,layout=="3.1"?EBUR128_UNUSED:EBUR128_Mp180);
    }
    if(channels==7) {
        ebur128_set_channel(state,4,EBUR128_Mp180);
        ebur128_set_channel(state,5,EBUR128_Mp090);
        ebur128_set_channel(state,6,EBUR128_Mm090);
    }
    if(channels>=8) {
        // ITU-R BS.2217-2 channel ordering for unlabelled interleaved PCM.
        // 7.1 WAVE with an explicit speaker mask has BL/BR before SL/SR.
        const bool backFirst=layout=="7.1" || layout.startsWith("7.1.");
        for(int i=0;i<channels;++i) {
            bool lfe=i==3, weighted=i==4 || i==5;
            if(backFirst && (channels==8 || channels==12))weighted=(i==6 || i==7);
            if(channels==24) {lfe=i==3 || i==9;weighted=i<2 || i==10 || i==11;}
            ebur128_set_channel(state,i,lfe?EBUR128_UNUSED:weighted?EBUR128_Mp110:EBUR128_CENTER);
        }
    }
}
Loudness::~Loudness() { if(state) ebur128_destroy(&state); }
void Loudness::add(const float *p,int n) {
    if(!state)return;
    while(n>0) {
        // Round cumulative frame times, including rates such as 11025 Hz.
        const int span=int(((qint64(block)+1)*hz+5)/10-(qint64(block)*hz+5)/10);
        int take=std::min(n,span-part);
        if(fineMoments)take=std::min(take,hz/100-int(frames%(hz/100)));
        if(ebur128_add_frames_float(state,p,take)!=EBUR128_SUCCESS)return;
        frames+=take;part+=take;n-=take;p+=take*count;
        partPeak=std::max(partPeak,truePeak(-1,true));
        if(fineMoments && frames%(hz/100)==0) {
            // EBU 3341 case 13 moves a short burst relative to the meter.
            // Reduce the 400 ms maximum hop to 10 ms. Accumulate K-weighted
            // energies; the history curve and gated I still use 100 ms.
            double level=0;
            bool valid=ebur128_loudness_window(state,10,&level)==EBUR128_SUCCESS && std::isfinite(level);
            shortEnergies[slices%40]=valid?std::pow(10.,.1*level):0.;
            if(++slices>=40) {
                double sum=0.;for(double e:shortEnergies)sum+=e;
                if(sum>0.)bestMoment=std::max(bestMoment,10.*std::log10(sum/40.));
            }
        }
        if(part==span) {
            peaks[block%30]=partPeak;
            part=0;partPeak=-180.;++block;
            if(block>=30) {
                const auto peak=*std::max_element(peaks.begin(),peaks.end());
                const auto s=shortTerm();
                lastPsr=(s>-175 && peak>-175)?peak-s:-180.;
            }
        }
    }
}
void Loudness::drainTruePeak() {
    // Only call once the loudness results have been read. Flush the finite
    // interpolator delay without adding silence to any loudness measurement.
    if(state && hz<192000) {
        std::array<float,64*32> zeros{};
        ebur128_add_frames_float(state,zeros.data(),32);
    }
}
double Loudness::integrated() const {
    double x=0; return state && frames>=hz*.4 && ebur128_loudness_global(state,&x)==0 && std::isfinite(x) ? x : -180.;
}
double Loudness::shortTerm() const {
    double x=0; return state && frames>=hz*3 && !ebur128_loudness_shortterm(state,&x) && std::isfinite(x) ? x : -180.;
}
double Loudness::momentary() const {
    double x=0; return state && frames>=hz*.4 && !ebur128_loudness_momentary(state,&x) && std::isfinite(x) ? x : -180.;
}
double Loudness::range() const {
    double x=0; return state && frames>=hz*3 && !ebur128_loudness_range(state,&x) && std::isfinite(x) ? x : 0.;
}
double Loudness::truePeak(int channel,bool recent) const {
    double value=0.,peak=0.;
    if(state) for(int i=0;i<count;++i) {
        if(channel>=0 && i!=channel) continue;
        if(recent) ebur128_prev_true_peak(state,i,&value); else ebur128_true_peak(state,i,&value);
        peak=std::max(peak,value);
    }
    return db(peak);
}

QString noteLabel(double hz) {
    if(hz<12. || !std::isfinite(hz)) return "—";
    static const QStringList names={"C","C♯","D","D♯","E","F","F♯","G","G♯","A","A♯","B"};
    int midi=qRound(69.+12.*std::log2(hz/440.));
    return names[(midi%12+12)%12]+QString::number(midi/12-1);
}
List arrayValues(const Samples &a,int maxCount) {
    List out;
    const int n=maxCount>0?std::min(maxCount,int(a.size())):int(a.size());
    out.reserve(n);
    for(int i=0;i<n;++i) out.append(double(a[i*a.size()/n]));
    return out;
}
Samples sampleValues(const QVariant &a) {
    const auto list=a.toList();
    Samples out; out.reserve(list.size());
    for(const auto &v:list) out.push_back(v.toFloat());
    return out;
}

// A positive lag means B arrives after A. Normalize by the actual overlap.
double correlateLag(const Samples &a,const Samples &b,int limit,int &lag,int minLag) {
    int n=1,na=int(a.size()),nb=int(b.size());
    lag=0; if(std::min(na,nb)<4) return 0.;
    while(n<na+nb) n*=2;
    Fourier fft(n);
    Bins A(n/2+1),B(n/2+1);
    Samples time(n,0);
    std::vector<double> ea(na+1),eb(nb+1);
    double ma=std::accumulate(a.begin(),a.end(),0.)/na, mb=std::accumulate(b.begin(),b.end(),0.)/nb;
    for(int i=0;i<na;++i) { time[i]=float(a[i]-ma); ea[i+1]=ea[i]+double(time[i])*time[i]; }
    fft.forward(time.data(),A.data());
    std::fill(time.begin(),time.end(),0.f);
    for(int i=0;i<nb;++i) { time[i]=float(b[i]-mb); eb[i+1]=eb[i]+double(time[i])*time[i]; }
    fft.forward(time.data(),B.data());
    for(int i=0;i<=n/2;++i) A[i]=std::conj(A[i])*B[i];
    fft.inverse(A.data(),time.data());
    double best=0;
    limit=std::clamp(limit,0,std::min(na,nb)-2);
    for(int k=-limit;k<=limit;++k) {
        if(std::abs(k)<minLag) continue;
        const int i=std::max(-k,0), j=std::max(k,0), count=std::min(na-i,nb-j);
        double sum=(ea[i+count]-ea[i])*(eb[j+count]-eb[j]);
        double score=sum>1.e-18 ? time[(k+n)%n]/std::sqrt(sum) : 0.;
        if(std::abs(score)>std::abs(best)+1e-7 || (std::abs(std::abs(score)-std::abs(best))<1e-7 && std::abs(k)<std::abs(lag))) {
            best=std::clamp(score,-1.,1.); lag=k;
        }
    }
    return best;
}
double pitchOf(const float *samples,int n,int rate,float *confidence) {
    if(confidence) *confidence=0;
    const int step=std::max(1,rate/12000);
    const int m=std::min(n/step,2048);
    if(m<64) return 0.;
    const int lo=std::max(3,rate/step/1800), hi=std::min(m/2,rate/step/36);
    if(hi<=lo+2) return 0.;
    Samples s(m),difference(hi+1,1);
    double energy=0.;
    for(int i=0;i<m;++i) {
        double v=0.; for(int j=0;j<step;++j) v+=samples[i*step+j];
        s[i]=float(v/step); energy+=s[i]*s[i];
    }
    if(energy/m<1.e-10) return 0.;
    double running=0;
    int best=lo;
    for(int k=1;k<=hi;++k) {
        double diff=0.;
        for(int i=0;i<m-hi;++i) { double x=s[i]-s[i+k]; diff+=x*x; }
        running+=diff;
        difference[k]=running>1.e-20?float(diff*k/running):1.f;
        if(k>=lo && difference[k]<difference[best]) best=k;
        if(k>lo+1 && difference[k-1]<.15f && difference[k]>=difference[k-1]) { best=k-1; break; }
    }
    if(difference[best]>.48f || best==hi) return 0.;
    double x=difference[best-1],y=difference[best],z=difference[best+1];
    double delta=std::abs(x-2*y+z)>1e-10?.5*(x-z)/(x-2*y+z):0;
    if(confidence) *confidence=1-difference[best];
    return rate/(step*(best+std::clamp(delta,-.5,.5)));
}
}

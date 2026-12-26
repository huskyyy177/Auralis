#include "Analysis.h"
#include <numeric>
#include <mutex>

namespace audio {
namespace {
using DSignal=std::vector<double>;
using Phasor=std::complex<double>;
struct Tone {
    double f,amplitude=0,phase=0;
    void fit(DSignal &v,int hz) {
        // Least squares with an explicit sine/cosine Gram matrix. Arbitrary
        // non-integer cycles are valid. Subtract the fitted tone in-place.
        double cc=0,ss=0,cs=0,cx=0,sx=0;
        Phasor unit=std::polar(1.,tau*f/hz),z{1,0};
        for(double x:v) {
            double c=z.real(),s=z.imag();
            cc+=c*c;ss+=s*s;cs+=c*s;cx+=c*x;sx+=s*x;
            z*=unit;
        }
        const double det=cc*ss-cs*cs;
        if(std::abs(det)<1e-12) return;
        double a=(ss*cx-cs*sx)/det,b=(cc*sx-cs*cx)/det;
        amplitude=std::hypot(a,b);phase=std::atan2(a,b);
        z={1,0};
        for(double &x:v) {x-=a*z.real()+b*z.imag();z*=unit;}
    }
};
double energy(const DSignal &x) {return std::inner_product(x.begin(),x.end(),x.begin(),0.)/std::max<size_t>(1,x.size());}
void transfer(Map &result,const Samples &l,const Samples &r,int hz,bool impulse) {
    int n=1;while(n<int(l.size()) && n<262144) n*=2;
    if(n<64) return;
    std::vector<Phasor> L(n/2+1),R(n/2+1);
#ifdef AURALIS_FFTW
    double *time=fftw_alloc_real(n);
    fftw_complex *bins=fftw_alloc_complex(n/2+1);
    fftw_plan plan=nullptr;
    if(time && bins) {std::lock_guard guard(plannerLock());plan=fftw_plan_dft_r2c_1d(n,time,bins,FFTW_ESTIMATE);}
    if(!plan) {fftw_free(time);fftw_free(bins);result["error"]="FFTW allocation failed";return;}
    for(int c=0;c<2;++c) {
        const Samples &x=c?r:l;
        for(int i=0;i<n;++i) time[i]=i<int(x.size())?x[i]:0.;
        fftw_execute(plan);
        for(int i=0;i<=n/2;++i) (c?R:L)[i]=Phasor(bins[i][0],bins[i][1]);
    }
    {std::lock_guard guard(plannerLock());fftw_destroy_plan(plan);}
    fftw_free(time);fftw_free(bins);
#else
    Fourier transform(n);Samples block(n);Bins tmp(n/2+1);
    for(int c=0;c<2;++c) {
        const auto &x=c?r:l;
        std::copy_n(x.begin(),std::min(n,int(x.size())),block.begin());
        transform.forward(block.data(),tmp.data()); std::copy(tmp.begin(),tmp.end(),(c?R:L).begin());
    }
#endif
    List response;
    double maxValue=0;
    for(auto z:L) maxValue=std::max(maxValue,std::abs(z));
    auto H=[&](int k){return impulse?L[k]:(std::abs(L[k])>maxValue*1.e-6?R[k]/L[k]:Phasor{});};
    int prev=0;
    for(int j=0;j<480;++j) {
        int k=qRound(20.*std::pow((hz*.49)/20.,j/479.)*n/hz);
        if(k<=prev || k>=n/2) continue;
        prev=k;
        auto h=H(k);if(std::abs(h)<1.e-15) continue;
        double group=-1000.*std::arg(H(k+1)*std::conj(H(k-1)))*n/(2*tau*hz);
        response.append(Map{{"hz",double(k)*hz/n},{"db",db(std::abs(h))},{"phase",std::arg(h)*180./pi},{"delay",group}});
    }
    result["response"]=response;
}
}
Map testSignal(const Map &t,const Map &params,const JobPtr &job) {
    int kind=integer(params,"type");
    const int hz=safeRate(t);
    const double f=bounded(params,"freq",997,1,hz*.49),g=bounded(params,"end",18000,1,hz*.49);
    auto clip=excerpt(t,hz,number(params,"from"),bounded(params,"duration",3.,.05,15.),[job]{return job->stop();});
    if(clip.frames()<32) return {{"error",clip.error.isEmpty()?QString("Insufficient samples"):clip.error}};
    int count=clip.frames();
    Map result{{"type",kind},{"rate",hz},{"frames",count},{"frequency",f},{"frequency2",g}};
    Samples left(count),right(count);
    DSignal x(count);
    int channel=integer(params,"channel",1);
    double maxValue=0;int loc=0;
    for(int i=0;i<count;i++) {
        left[i]=clip.pcm[i*2]; right[i]=clip.pcm[i*2+1];
        x[i]=sampleChannel(left[i],right[i],channel);
        if(std::abs(x[i])>maxValue){maxValue=std::abs(x[i]);loc=i;}
    }
    result["peak"]=db(maxValue);
    result["rms"]=db(std::sqrt(energy(x)));
    result["channel"]=channel;
    result["from"]=number(params,"from");
    result["calibrated"]=flag(params,"calibrated") && maxValue>1.e-9;
    if(flag(result,"calibrated")) {
        result["splOffset"]=number(params,"splOffset");
        result["spl"]=number(result,"rms")+number(params,"splOffset");
    }
    job->percent=15;
    if(kind==0 || kind==1) {
        if(f*count/hz<5. || (kind==1 && std::abs(g-f)<3.*hz/count)) return {{"error","Frequency resolution"}};
        Tone fundamental{f};
        fundamental.fit(x,hz);
        double sig=fundamental.amplitude*fundamental.amplitude*.5;
        if(sig<1.e-14) return {{"error","No reference tone"}};
        if(kind==1) {
            Tone second{g};second.fit(x,hz);
            sig+=.5*second.amplitude*second.amplitude;
            result["level2"]=db(second.amplitude);
        }
        double dc=std::accumulate(x.begin(),x.end(),0.)/count;
        for(auto &v:x) v-=dc;
        double residual=energy(x);
        List components;
        double distortion=0;
        std::vector<double> frequencies;
        if(kind==0) {
            for(int i=2;i<=12 && i*f<.5*hz;++i) frequencies.push_back(i*f);
        } else {
            for(auto v:{std::abs(f-g),f+g,std::abs(2*f-g),std::abs(2*g-f),2*f+g,2*g+f}) {
                if(v<=0 || v>=.5*hz || std::abs(v-f)<1.e-6 || std::abs(v-g)<1.e-6) continue;
                if(std::none_of(frequencies.begin(),frequencies.end(),[v](double x){return std::abs(x-v)<1.e-6;})) frequencies.push_back(v);
            }
        }
        for(auto v:frequencies) {
            if(job->checkpoint()) return {};
            Tone h{v};h.fit(x,hz);
            distortion+=.5*h.amplitude*h.amplitude;
            components.append(Map{{"frequency",v},{"db",db(h.amplitude)},{"dbc",db(h.amplitude/fundamental.amplitude)}});
        }
        double noise=energy(x);
        result["measurementBandHz"]=List{0.,.5*hz};result["excludeDc"]=true;
        result["window"]="Rectangular";result["method"]="Least squares, fundamental RMS reference";
        result["level"]=db(fundamental.amplitude);
        result["phase"]=fundamental.phase*180./pi;result["dc"]=dc;
        result["distortion"]=100.*std::sqrt(distortion/sig);
        result["distortionDb"]=db(std::sqrt(distortion/sig));
        result["thdn"]=100.*std::sqrt(residual/sig);result["thdnDb"]=db(std::sqrt(residual/sig));
        result["sinad"]=-db(std::sqrt(residual/sig));result["snr"]=-db(std::sqrt(noise/sig));
        result["components"]=components;
        result["verifiedLevel"]=fundamental.amplitude>maxValue*.25;
    } else if(kind==2) {
        // Schroeder integration, regression on the -5 to -35 dB decay.
        DSignal edc(count);
        double integral=0;
        for(int j=count-1;j>=0;--j) {integral+=x[j]*x[j];edc[j]=integral;}
        if(integral<1e-16) return {{"error","No impulse"}};
        double st=0,sy=0,stt=0,sty=0; int used=0;double floor=0;
        List decay;
        int display=std::max(1,count/600);
        for(int j=loc;j<count;++j) {
            double y=db(std::sqrt(edc[j]/integral)),sec=(j-loc)/double(hz);
            if((j-loc)%display==0) decay.append(Map{{"time",sec},{"db",y},{"etc",db(std::abs(x[j])/maxValue)}});
            if(y<=-5 && y>=-35) {st+=sec;sy+=y;stt+=sec*sec;sty+=sec*y;++used;floor=y;}
        }
        double det=used*stt-st*st;
        double slope=det>1e-14?(used*sty-st*sy)/det:0.;
        result["rt60"]=slope<0 && floor<=-34. && used>20?-60./slope:0.;
        result["arrivalMs"]=1000.*loc/hz;result["arrivalSample"]=loc;result["decay"]=decay;
        Samples single(x.begin(),x.end());transfer(result,single,single,hz,true);
    } else {
        int n=std::min(count,512000),lag=0;
        left.resize(n);right.resize(n);
        double coefficient=correlateLag(left,right,std::min(hz/2,n/2),lag);
        result["samples"]=lag;result["delayMs"]=1000.*lag/hz;result["correlation"]=coefficient;
        auto rms=[](const Samples &v){return std::sqrt(std::inner_product(v.begin(),v.end(),v.begin(),0.)/v.size());};
        result["ratioDb"]=db(rms(right))-db(rms(left));
        transfer(result,left,right,hz,false);
    }
    job->percent=100;
    return result;
}
}


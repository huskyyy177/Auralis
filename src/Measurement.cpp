#include "Analysis.h"
#include "Acoustics.h"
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
void transfer(Map &result,const Samples &l,const Samples &r,int hz,bool impulse,int skipped=0) {
    int n=1;while(n<int(l.size()) && n<524288) n*=2;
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
    // Real cepstral factorization. Positive quefrencies are doubled,
    // preserving DC and Nyquist, to obtain the minimum-phase reference.
    if(maxValue<1.e-14){result["error"]="No reference spectrum";return;}
    Fourier cepstrum(n);Bins logH(n/2+1);Samples real(n);
    double top=1.e-12;
    for(int k=0;k<=n/2;++k)top=std::max(top,std::abs(H(k)));
    for(int k=0;k<=n/2;++k)logH[k]=float(std::log(std::max(std::abs(H(k)),top*1.e-7)));
    cepstrum.inverse(logH.data(),real.data());
    for(int i=1;i<n/2;++i)real[i]*=2.f;
    std::fill(real.begin()+n/2+1,real.end(),0.f);
    cepstrum.forward(real.data(),logH.data());
    result["responseFft"]=n;
    result["phaseReference"]="Minimum phase from real cepstrum; excess includes propagation delay";
    int prev=0;
    for(int j=0;j<1152;++j) {
        int k=qRound(10.*std::pow((hz*.49)/10.,j/1151.)*n/hz);
        if(k<=prev || k>=n/2) continue;
        prev=k;
        auto h=H(k);if(std::abs(h)<1.e-15) continue;
        const double phase=std::remainder(std::arg(h)-tau*skipped*k/n,tau);
        const double extra=std::remainder(phase-logH[k].imag(),tau);
        Map row{{"hz",double(k)*hz/n},{"db",db(std::abs(h))},{"phase",phase*180./pi},
            {"minimumPhase",std::remainder(double(logH[k].imag()),tau)*180./pi},{"excessPhase",extra*180./pi}};
        if(std::abs(H(k+1))>1.e-15 && std::abs(H(k-1))>1.e-15) {
            double group=-(std::arg(H(k+1)*std::conj(h))+std::arg(h*std::conj(H(k-1))))*n/(2*tau);
            row["delay"]=1000.*(group+skipped)/hz;
            row["excessDelay"]=1000.*(group+skipped+(logH[k+1].imag()-logH[k-1].imag())*n/(2*tau))/hz;
        }
        response.append(row);
    }
    result["response"]=response;
}
}
static void impulseMetrics(Map &result,Samples &single,int hz,const Map &params,const JobPtr &job,Samples *output) {
    roomAnalysis(result,single,hz,params,job);
    if(result.contains("error") || job->checkpoint())return;
    result["irFrames"]=int(single.size());
    const int skip=std::max(0,integer(result,"arrivalSample")-hz/100);
    const auto pre=integer(result.value("sweep").toMap(),"preRollFrames");
    if(skip) {
        Samples tail(single.begin()+skip,single.end());
        transfer(result,tail,tail,hz,true,skip-pre);
    } else transfer(result,single,single,hz,true,-pre);
    if(pre)result["phaseReference"]="Relative to the direct synchronization pilot. The 50 ms pre-roll is excluded.";
    if(output)*output=std::move(single);
}
static Map runMeasurement(const Map &t,const Map &params,const JobPtr &job,Samples *output) {
    int kind=integer(params,"type");
    QString micError;
    const auto mic=kind>=2?readMicrophone(params,micError):List{};
    if(!micError.isEmpty())return {{"error",micError}};
    if(job->checkpoint())return {};
    auto prepareResponse=[&](Map &result,int rate) {
        calibrateMicrophone(result,mic,params);
        if(result.contains("error"))return;
        resonanceAnalysis(result,params);
        result.insert(correction(result.value("response").toList(),{},params,rate));
        result["eqBandLimit"]=integer(params,"bands",8);
    };
    if(kind==6) {
        Samples single;
        auto result=acquireSweep(t,params,job,single);
        if(result.contains("error") || job->checkpoint())return result;
        const int rate=integer(result,"rate");
        impulseMetrics(result,single,rate,params,job,output);
        if(result.contains("error") || job->checkpoint())return result;
        job->percent=85;
        prepareResponse(result,rate);
        job->percent=100;
        return result;
    }
    const int hz=safeRate(t);
    const double f=bounded(params,"freq",997,1,hz*.49),g=bounded(params,"end",18000,1,hz*.49);
    auto clip=excerpt(t,hz,number(params,"from"),bounded(params,"duration",3.,.05,30.),[job]{return job->stop();});
    if(clip.frames()<32) return {{"error",clip.error.isEmpty()?QString("Insufficient samples"):clip.error}};
    int count=clip.frames();
    Map result{{"type",kind},{"rate",hz},{"frames",count},{"frequency",f},{"frequency2",g}};
    Samples left(count),right(count);
    DSignal x(count);
    int channel=integer(params,"channel",1);
    double maxValue=0;
    for(int i=0;i<count;i++) {
        left[i]=clip.pcm[i*2]; right[i]=clip.pcm[i*2+1];
        x[i]=sampleChannel(left[i],right[i],channel);
        maxValue=std::max(maxValue,std::abs(x[i]));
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
    } else if(kind==2 || kind==4) {
        auto single=kind==4?deconvolve(left,right,hz,job):Samples(x.begin(),x.end());
        if(job->checkpoint())return {};
        if(single.empty())return {{"error","Need a broadband stereo reference, at most 4,194,304 frames"}};
        if(kind==4) {
            result["deconvolution"]="R/L, regularization -90 dB";
            result["irFrames"]=int(single.size());
        }
        impulseMetrics(result,single,hz,params,job,output);
        if(result.contains("error") || job->checkpoint())return result;
    } else {
        int n=std::min(count,512000),lag=0;
        left.resize(n);right.resize(n);
        double coefficient=correlateLag(left,right,std::min(hz/2,n/2),lag);
        result["samples"]=lag;result["delayMs"]=1000.*lag/hz;result["correlation"]=coefficient;
        auto rms=[](const Samples &v){return std::sqrt(std::inner_product(v.begin(),v.end(),v.begin(),0.)/v.size());};
        result["ratioDb"]=db(rms(right))-db(rms(left));
        transfer(result,left,right,hz,false);
    }
    if(kind>=2 && result.contains("response") && !job->checkpoint()) {
        job->percent=82;
        prepareResponse(result,hz);
    }
    job->percent=100;
    return result;
}

Map testSignal(const Map &t,const Map &params,const JobPtr &job,Samples *impulse) {
    try{return runMeasurement(t,params,job,impulse);}
    catch(const std::exception &x){return {{"error",QString::fromUtf8(x.what())}};}
}
}

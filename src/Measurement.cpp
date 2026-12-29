#include "Analysis.h"
#include "ToneMetrics.h"
#include "Acoustics.h"
#include <numeric>

namespace audio {
namespace {
using DSignal=std::vector<double>;
using Phasor=std::complex<double>;
double energy(const DSignal &x) {return std::inner_product(x.begin(),x.end(),x.begin(),0.)/std::max<size_t>(1,x.size());}
void transfer(Map &result,const Samples &l,const Samples &r,int hz,bool impulse,int skipped=0) {
    int n=1;while(n<int(l.size()) && n<524288) n*=2;
    if(n<64) return;
    std::vector<Phasor> L(n/2+1),R(n/2+1);
    try {
        PrecisionFourier transform(n);
        for(int c=0;c<(impulse?1:2);++c) {
            const auto &x=c?r:l;
            const auto count=std::min(n,int(x.size()));
            auto *time=transform.input();
            std::copy_n(x.begin(),count,time);
            std::fill(time+count,time+n,0.);
            std::copy_n(transform.forwardBuffer(),n/2+1,(c?R:L).begin());
        }
    } catch(const std::exception &error) {
        result["error"]=QString::fromUtf8(error.what());return;
    }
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
    const auto mic=kind>=2?readCalibration(params,"mic",micError):List{};
    if(!micError.isEmpty())return {{"error",micError}};
    const auto device=kind>=2?readCalibration(params,"interface",micError):List{};
    if(!micError.isEmpty())return {{"error",micError}};
    if(job->checkpoint())return {};
    auto prepareResponse=[&](Map &result,int rate) {
        applyCalibration(result,mic,params,"mic");
        applyCalibration(result,device,params,"interface");
        if(result.contains("error"))return;
        if(kind==3)result["loopbackReady"]=!loopbackProfile(result).isEmpty();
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
        result.insert(toneMetrics(x,hz,f,kind==1?g:0.,params,job));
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
    try{
        auto result=runMeasurement(t,params,job,impulse);
        if(!job->stop() && !result.contains("error")) {
            result["acquisition"]=flag(params,"liveSweep")?"deviceCapture":str(t,"type")=="tone" || flag(params,"useGenerator")?"digitalGenerator":"recording";
            result["recordedUtc"]=QDateTime::currentDateTimeUtc().toString(Qt::ISODate);
            result["physicalAccuracyVerified"]=false;
            result["inputFormat"]=str(t,"codec");
            result["inputRate"]=integer(t,"rate");
        }
        return result;
    }
    catch(const std::exception &x){return {{"error",QString::fromUtf8(x.what())}};}
}
}

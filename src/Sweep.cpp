#include "Acoustics.h"
#include "Alignment.h"
#include "Wasapi.h"
#include <numeric>
#include <bit>
extern "C" {
#include <libavutil/opt.h>
#include <libswresample/swresample.h>
}

namespace audio {
namespace {
constexpr int rate=48000,pre=rate/20,probeStart=rate*3/10,bodyStart=rate,probeSize=rate/10;
struct Sweep {
    const int body,tail,second,count;
    const double level;
    const QString speaker;
    Samples pilot,signal;
    explicit Sweep(const Map &p,bool render):
        body(qRound(rate*bounded(p,"sweepSeconds",4.,2.,12.))),
        tail(qRound(rate*bounded(p,"tailSeconds",3.,.5,6.))),
        second(bodyStart+body+tail+rate/5),count(second+probeSize+rate/2),
        level(bounded(p,"level",-24.,-140.,-18.)),speaker(str(p,"speaker","left")) {
        if(!render)return;
        // Two identical lower-level pilots measure both timing offset and
        // relative clock rate. Their reflections are outside the ESS window.
        auto logSine=[](int n,double lo,double hi,int fade,double gain) {
            Samples x(n);
            const double scale=n/(rate*std::log(hi/lo));
            for(int i=0;i<n;++i) {
                double phase=tau*lo*scale*std::expm1(i/(rate*scale));
                double w=.5-.5*std::cos(pi*std::min({fade,i,n-1-i})/fade);
                x[i]=float(gain*w*std::sin(phase));
            }
            return x;
        };
        pilot=logSine(probeSize,650.,7800.,240,amp(level-6.));
        signal=logSine(body,20.,20000.,480,amp(level));
    }
    Samples mono() const {
        Samples x(count,0);
        std::copy(pilot.begin(),pilot.end(),x.begin()+probeStart);
        std::copy(signal.begin(),signal.end(),x.begin()+bodyStart);
        std::copy(pilot.begin(),pilot.end(),x.begin()+second);
        return x;
    }
    Map info() const {
        return {{"rate",rate},{"sweepSeconds",double(body)/rate},{"tailSeconds",double(tail)/rate},
            {"speaker",speaker},{"level",level},{"lowHz",20.},{"highHz",20000.},{"frames",count},
            {"duration",double(count)/rate},{"pilot1",double(probeStart)/rate},{"pilot2",double(second)/rate},
            {"preRollMs",1000.*pre/rate},{"format","Auralis ESS 1"}};
    }
};
Samples resample(const Samples &pcm,int from,int to) {
    if(from==to)return pcm;
    if(pcm.empty() || from<8000 || to<8000)return {};
    AVChannelLayout mono=AV_CHANNEL_LAYOUT_MONO;
    SwrContext *swr=nullptr;
    auto cleanup=qScopeGuard([&]{swr_free(&swr);});
    if(swr_alloc_set_opts2(&swr,&mono,AV_SAMPLE_FMT_FLT,to,&mono,AV_SAMPLE_FMT_FLT,from,0,nullptr)<0)return {};
    av_opt_set_int(swr,"resampler",SWR_ENGINE_SOXR,0);
    av_opt_set_double(swr,"precision",28.,0);
    if(swr_init(swr)<0)return {};
    int capacity=int(std::ceil(double(pcm.size())*to/from))+1024;
    Samples output(capacity);
    auto src=reinterpret_cast<const uint8_t*>(pcm.data());
    auto dst=reinterpret_cast<uint8_t*>(output.data());
    int n=swr_convert(swr,&dst,capacity,&src,int(pcm.size()));
    if(n<=0)return {};
    while(n<capacity) {
        dst=reinterpret_cast<uint8_t*>(output.data()+n);
        auto extra=swr_convert(swr,&dst,capacity-n,nullptr,0);
        if(extra<0)return {};
        if(!extra)break;
        n+=extra;
    }
    output.resize(n);
    return output;
}
struct Marker {double at=0,score=0;};
Marker locate(const Samples &recorded,const Samples &pilot,int start,int stop) {
    const int length=int(pilot.size());
    start=std::max(0,start);
    stop=std::min(stop,int(recorded.size())-length);
    if(stop<=start || stop-start>12*rate)return {};
    const int m=stop-start+length;
    const int n=int(std::bit_ceil(unsigned(m+length)));
    Fourier fft(n);
    Samples block(n);
    Bins a(n/2+1),b(n/2+1);
    std::copy(pilot.begin(),pilot.end(),block.begin());
    fft.forward(block.data(),a.data());
    std::copy_n(recorded.data()+start,m,block.data());
    std::fill(block.begin()+m,block.end(),0.f);
    fft.forward(block.data(),b.data());
    for(int k=0;k<=n/2;++k)a[k]=std::conj(a[k])*b[k];
    fft.inverse(a.data(),block.data());
    int peak=0;
    for(int i=1;i<=stop-start;++i)if(std::abs(block[i])>std::abs(block[peak]))peak=i;
    const double h=std::abs(block[peak]);
    double d=0;
    if(peak>0 && peak<stop-start) {
        const double left=std::abs(block[peak-1]),right=std::abs(block[peak+1]);
        if(2*h-left-right>1.e-20)d=std::clamp(.5*(right-left)/(2*h-left-right),-.5,.5);
    }
    auto y=recorded.data()+start+peak;
    const double denom=std::sqrt(std::inner_product(pilot.begin(),pilot.end(),pilot.begin(),0.)*
                                 std::inner_product(y,y+length,y,0.));
    return {start+peak+d,denom>1.e-12?std::clamp(block[peak]/denom,-1.,1.):0.};
}
QString captureRoom(const Sweep &plan,const Map &options,Samples &mic,Map &meta,const JobPtr &job) {
    ComThread com;
    Endpoint in,out;
    auto input=str(options,"inputDevice"),output=str(options,"outputDevice");
    if(input.isEmpty() || output.isEmpty())return "Missing WASAPI endpoint";
    if(input.startsWith("asio:") || output.startsWith("asio:"))return "Use WASAPI devices for synchronized recording";
    if(!in.open(input,0,2,false,80,true))return in.error();
    if(!out.open(output,0,2,false,80))return out.error();
    if(in.rate()<44100 || out.rate()<44100 || in.rate()>384000 || out.rate()>384000)
        return "Select shared WASAPI devices at 44.1–384 kHz";
    if(out.channels()<2 && plan.speaker!="both")return "Use both channels for a mono endpoint";
    const auto drive=resample(plan.mono(),rate,out.rate());
    if(drive.empty())return "Sweep sample rate conversion failed";
    const int total=int(drive.size()),recordFrames=qRound((double(total)/out.rate()+.85)*in.rate());
    const int channel=integer(options,"channel",1);
    const bool left=plan.speaker!="right",right=plan.speaker!="left";
    Samples captured,packet,play(out.capacity()*2);
    captured.reserve(recordFrames+in.capacity());
    packet.reserve(2*in.capacity());
    int sent=0;
    auto write=[&](int count) {
        count=std::min(total-sent,count);
        for(int i=0;i<count;++i) {
            float x=drive[sent+i];
            play[i*2]=left?x:0;
            play[i*2+1]=right?x:0;
        }
        sent+=count;
        return out.write(play.data(),count,2,false);
    };
    // Two seconds for the operator to stop. No monitored input is routed
    // to the speakers. Stop/mute/level changes cancel this non-pausable pass.
    for(int i=0;i<80;++i) {
        if(job->stop())return "Cancelled";
        job->percent=i*6/80;QThread::msleep(25);
    }
    if(!write(out.capacity()))return out.error();
    if(job->stop())return "Cancelled";
    if(!in.start())return in.error();
    if(job->stop())return "Cancelled";
    if(!out.start())return out.error();
    QElapsedTimer timer;timer.start();
    while(int(captured.size())<recordFrames || sent<total) {
        if(job->stop())return "Cancelled";
        if(timer.elapsed()>qRound64(1000.*recordFrames/in.rate())+3200)return "Audio device stopped delivering samples";
        if(sent<total) {
            int pending=out.pending();
            if(pending<0)return out.error();
            if(!pending)return "Sweep interrupted by an output underrun";
            if(pending<out.capacity() && !write(out.capacity()-pending))return out.error();
        }
        bool discontinuity=false;
        int n=in.capture(packet,&discontinuity);
        if(n<0)return in.error();
        if(!n){in.wait(4);continue;}
        if(discontinuity && !captured.empty())return "Capture dropped samples";
        for(int j=0;j<n && int(captured.size())<recordFrames;++j) {
            auto sample=sampleChannel(packet[j*2],packet[j*2+1],channel);
            if(std::abs(sample)>=.99999f)return "Microphone clipped. Lower the input gain and repeat the sweep.";
            captured.push_back(float(sample));
        }
        job->percent=6+int(50*captured.size()/recordFrames);
    }
    in.stop(true);out.stop(true);
    meta.insert(Map{{"input",in.name()},{"output",out.name()},{"inputRate",in.rate()},{"outputRate",out.rate()}});
    mic=resample(captured,in.rate(),rate);
    return mic.empty()?QString("Capture sample rate conversion failed"):QString{};
}
}
Map sweepPlan(const Map &params){return Sweep(params,false).info();}
Samples sweepSignal(const Map &params) {
    Sweep plan(params,true);
    auto signal=plan.mono();
    Samples stereo(signal.size()*2);
    for(size_t i=0;i<signal.size();++i) {
        stereo[2*i]=plan.speaker=="right"?0:signal[i];
        stereo[2*i+1]=plan.speaker=="left"?0:signal[i];
    }
    return stereo;
}
Map acquireSweep(const Map &track,const Map &params,const JobPtr &job,Samples &impulse) {
    const Sweep plan(params,true);
    const bool live=flag(params,"liveSweep");
    const int channel=integer(params,"channel",1);
    auto meta=plan.info();
    meta["acquisition"]=live?"wasapi":"recording";
    auto fail=[](const QString &why)->Map{return {{"error",why}};};
    Samples mic;
    if(live) {
        if(auto error=captureRoom(plan,params,mic,meta,job);!error.isEmpty())return fail(error);
    } else {
        const auto clip=excerpt(track,rate,number(params,"from"),double(plan.count)/rate+10.,[job]{return job->stop();});
        if(!clip.error.isEmpty())return fail(clip.error);
        mic.resize(clip.frames());
        for(int i=0;i<clip.frames();++i)mic[i]=float(sampleChannel(clip.pcm[2*i],clip.pcm[2*i+1],channel));
        meta["inputRate"]=safeRate(track);
    }
    if(job->checkpoint())return {};
    const int distance=plan.second-probeStart;
    const int window=std::min(10*rate,int(mic.size())-distance-probeSize+distance/100);
    if(window<0)return fail("Recording too short for both synchronization pilots");
    auto first=locate(mic,plan.pilot,0,window);
    if(std::abs(first.score)<.075)return fail("Start pilot not detected. Use the Auralis sweep and matching duration.");
    const int expected=qRound(first.at)+distance;
    auto last=locate(mic,plan.pilot,expected-distance/100,expected+distance/100);
    if(std::abs(last.score)<.075 || first.score*last.score<=0)
        return fail("End pilot not detected. Check sweep duration, tail and recording level.");
    double ratio=(last.at-first.at)/distance;
    if(std::abs(ratio-1.)>.005)return fail("Sweep clock offset exceeds 5000 ppm");
    auto recovered=sampleGrid(mic,first.at+(bodyStart-probeStart-pre)*ratio,ratio,plan.body+pre+plan.tail,job);
    if(recovered.empty())return fail("Incomplete sweep recording");
    double peak=0,energy=0,noise=0;
    for(int i=0;i<int(recovered.size());++i) {
        double x=recovered[i];peak=std::max(peak,std::abs(x));
        if(i>=pre && i<pre+plan.body)energy+=x*x;
        if(i<pre*3/4)noise+=x*x;
    }
    if(!std::isfinite(energy) || energy<1.e-16)return fail("No usable sweep");
    if(peak>=.99999)return fail("Sweep input clipped. Reduce the input gain.");
    const double rms=std::sqrt(energy/plan.body),background=std::sqrt(noise/(pre*3/4));
    const double snr=db(rms)-db(background);
    if(snr<12.)return fail("Sweep is less than 12 dB above the measured background");
    meta.insert(Map{{"pilot1Correlation",first.score},{"pilot2Correlation",last.score},{"clockPpm",(ratio-1.)*1.e6},
        {"pilot1Time",first.at/rate},{"pilot2Time",last.at/rate},{"inverted",first.score<0},{"backgroundDb",db(background)},
        {"snrDb",snr},{"preRollFrames",pre},{"timing","Relative to synchronization pilots. Includes 50 ms pre-roll."}});
    const int size=std::max(int(recovered.size()),2*(plan.tail+pre));
    Samples source=plan.signal;
    recovered.resize(size);source.resize(size);
    impulse=deconvolve(source,recovered,rate,job);
    if(impulse.empty())return fail("Sweep deconvolution failed");
    impulse.resize(std::min(int(impulse.size()),plan.tail+pre));
    return {{"type",6},{"rate",rate},{"frames",plan.body},{"channel",channel},{"from",number(params,"from")},
        {"peak",db(peak)},{"rms",db(rms)},{"irFrames",int(impulse.size())},{"sweep",meta},
        {"deconvolution","ESS 20 Hz – 20 kHz, clock corrected, regularization -90 dB"}};
}
}

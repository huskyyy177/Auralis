#include "Monitor.h"
#include <numeric>

namespace audio {
void TapBus::push(const float *a,const float *b,const float *c,int ch,int frames,int hz,int generation,int node) {
    const unsigned start=wr.load(std::memory_order_relaxed);
    if(start-rd.load(std::memory_order_acquire)+unsigned(frames)>capacity) { ++drops; return; }
    for(int i=0,j=0;i<frames;++i,j+=ch)
        ring[(start+i)&(capacity-1)]={a[j],a[j+1],b[j],b[j+1],c[j],c[j+1],hz,generation,node};
    wr.store(start+frames,std::memory_order_release);
}
void TapBus::drain(std::vector<TapSample> &dst) {
    const unsigned pos=rd.load(std::memory_order_relaxed);
    const unsigned count=wr.load(std::memory_order_acquire)-pos;
    dst.resize(count);
    auto n=std::min(count,capacity-(pos&(capacity-1)));
    std::copy_n(ring.data()+(pos&(capacity-1)),n,dst.data());
    if(count>n) std::copy_n(ring.data(),count-n,dst.data()+n);
    rd.store(pos+count,std::memory_order_release);
}
void TapBus::discard() {rd.store(wr.load(std::memory_order_acquire),std::memory_order_release);}

Monitor::Monitor(int rate,const Map &options):data(std::make_shared<LiveData>()),opt(options),hz(rate) {
    static std::atomic<quint64> next{0};
    data->stream=++next;
    data->history.reserve(2001);
    n=fftSize(integer(opt,"fft",8192));
    data->rate=hz; data->n=n;
    ringSize=std::max(n,int(.12*hz));
    ring.resize(2*ringSize); pre.resize(2*ringSize);
    buffer.resize(2*ringSize); raw.resize(2*n);
    mono.resize(ringSize);reference.resize(n/2+1);
    binEdges.resize(768);
    for(int j=0;j<768;++j)binEdges[j]=float(40.*std::expm1(std::log1p(hz/80.)*j/767.)*n/hz);
    levels.resize(n/2+1); avg.resize(n/2+1);
    fft=std::make_unique<Spectrum>(n,integer(opt,"window"));
    loud=std::make_unique<Loudness>(hz);
    data->hold.assign(n/2+1,-180.f);
}
void Monitor::setOptions(const Map &p) { opt=p; }
void Monitor::clearPeaks() {
    std::fill(data->hold.begin(),data->hold.end(),-180.f);
    clips=0; peakEver=0;
}
void Monitor::resetBlock() { totalInBlock=0; sxx=syy=sxy=sx=sy=peakL=peakR=0; }
void Monitor::feed(const TapSample *samples,int count) {
    if(count<=0) return;
    int tap=integer(opt,"tap",0),start=head,added=0;
    const int stage=tap>=3?nodeCode(str(opt,"tapNode")):-1;
    for(int i=0;i<count;++i) {
        auto &s=samples[i];
        if((tap==1 || tap>=3) && stage!=s.node)continue;
        ++added;
        double x=tap==0?s.inL:tap==2?s.outL:s.fxL;
        double y=tap==0?s.inR:tap==2?s.outR:s.fxR;
        pre[head*2]=s.inL; pre[head*2+1]=s.inR;
        ring[head*2]=float(x); ring[head*2+1]=float(y);
        sx+=x; sy+=y; sxx+=x*x; syy+=y*y; sxy+=x*y;
        peakL=std::max(peakL,std::abs(x)); peakR=std::max(peakR,std::abs(y));
        clips+=(std::abs(x)>=.999999)+(std::abs(y)>=.999999);
        if(++head==ringSize) {
            loud->add(ring.data()+2*start,ringSize-start);
            head=start=0;
        }
    }
    if(head>start) loud->add(ring.data()+2*start,head-start);
    totalInBlock+=added; received+=added;
}
void Monitor::measure(bool full) {
    if(!totalInBlock) return;
    auto &d=*data;
    const int mode=integer(opt,"channel");
    const int averaging=integer(opt,"average");
    const double dt=double(totalInBlock)/hz;
    const double smooth=bounded(opt,"smooth",90.,0.,4000.);
    const double mix=frame==0 || smooth<=0 ? 0 : std::exp(-1000*dt/smooth);
    auto copyTail=[&](const Samples &src,float *dst,int count) {
        int first=std::min(count,head);
        std::copy_n(src.end()-2*(count-first),2*(count-first),dst);
        std::copy_n(src.begin()+2*(head-first),first*2,dst+2*(count-first));
    };
    copyTail(ring,buffer.data(),ringSize);
    float *p=buffer.data()+2*(ringSize-n);
    if(mode==0) {
        fft->measure(p,2); levels=fft->values;
        fft->measure(p+1,2);
        for(size_t i=0;i<levels.size();++i)
            levels[i]=std::sqrt(.5f*(levels[i]*levels[i]+fft->values[i]*fft->values[i]));
    } else {
        fft->measureStereo(p,mode); levels=fft->values;
    }
    const int k=int(std::max_element(levels.begin()+1,levels.end())-levels.begin());
    const double peakHz=levels[k]>1.e-8?(k+interpolatePeak(levels,k))*hz/n:0.;
    const double decay=bounded(opt,"decay",2.,0.,60.)*dt;
    d.spectrum.resize(levels.size());
    for(size_t j=0;j<levels.size();++j) {
        const float mag=levels[j];
        double val=mag;
        if(averaging==1) val=mag*mag;
        if(averaging==2) val=db(mag);
        avg[j]=float(mix*avg[j]+(1-mix)*val);
        d.spectrum[j]=averaging==2 ? avg[j] : db(averaging==1?std::sqrt(std::max(0.f,avg[j])):avg[j]);
        d.hold[j]=std::max(db(mag),float(d.hold[j]-decay));
    }
    double rmsL=std::sqrt(sxx/totalInBlock),rmsR=std::sqrt(syy/totalInBlock),rms=std::sqrt(.5*(sxx+syy)/totalInBlock);
    double peak=std::max(peakL,peakR);
    peakEver=std::max(peakEver,peak);
    const double m=loud->momentary(),s=loud->shortTerm();
    d.seconds=double(received)/hz;
    HistoryPoint row;
    row.seconds=d.seconds; row.rms=db(rms); row.peak=db(peak); row.moment=float(m); row.shortTerm=float(s);
    // A log1p-spaced ring preserves bass detail without retaining full FFTs.
    constexpr int cols=768;
    row.bands.resize(cols);
    int previous=0;
    for(int j=0;j<cols;++j) {
        double bin=binEdges[j];
        int a=std::clamp(int(bin),0,n/2), b=std::min(n/2,a+1);
        float mag=float(levels[a]+(levels[b]-levels[a])*(bin-a));
        if(a>previous+1) mag=std::max(mag,*std::max_element(levels.begin()+previous+1,levels.begin()+a+1));
        row.bands[j]=db(mag); previous=a;
    }
    d.history.push_back(std::move(row));++d.sequence;
    // On MSVC a deque of HistoryPoint allocates a block per entry during a
    // frame snapshot. Use contiguous metadata and shared immutable band rows.
    size_t expired=d.history.size()>2000?d.history.size()-2000:0;
    while(expired+2<d.history.size() && d.history[expired].seconds<d.seconds-21.)++expired;
    if(expired)d.history.erase(d.history.begin(),d.history.begin()+expired);
    double vu=std::exp(-dt/.3);
    sumL=sumL*vu+(1-vu)*rmsL; sumR=sumR*vu+(1-vu)*rmsR;
    if(full) {
        d.right.resize(levels.size()); d.before.resize(levels.size());
        // The stereo FFT already has the right channel in the work buffer.
        if(mode!=0 && mode!=2)fft->measure(p+1,2);
        for(int i=0;i<=n/2;++i) d.right[i]=db(fft->values[i]);
        if(integer(opt,"tap")==0) d.before=d.spectrum;
        else {
            copyTail(pre,raw.data(),n);
            if(mode==0) {
                fft->measure(raw.data(),2);reference=fft->values;
                fft->measure(raw.data()+1,2);
                for(int i=0;i<=n/2;++i)d.before[i]=db(std::sqrt(.5f*(reference[i]*reference[i]+fft->values[i]*fft->values[i])));
            } else {
                fft->measureStereo(raw.data(),mode);
                for(int i=0;i<=n/2;++i)d.before[i]=db(fft->values[i]);
            }
        }
        int scopeLength=std::min(ringSize,int(.12*hz));
        d.wave.assign(buffer.end()-2*scopeLength,buffer.end());
        d.amplitude.assign(101,0);
        for(float x:d.wave) ++d.amplitude[std::clamp(qRound(x*50)+50,0,100)];
        const int step=std::clamp(integer(opt,"octaves",3),1,12);
        d.centers.clear(); d.octaves.clear(); d.frequencies.clear();
        for(int i=-6*step;i<=5*step;++i) {
            const double f=1000*std::exp2(double(i)/step),ratio=std::exp2(.5/step);
            if(f<16 || f>hz*.5 || f>24000) continue;
            double lo=f/ratio*n/hz,hi=f*ratio*n/hz;
            double e=0;
            for(int j=std::max(1,int(lo));j<=std::min(n/2,int(hi+1));++j) {
                double overlap=std::max(0.,std::min(hi,j+.5)-std::max(lo,j-.5));
                e+=overlap*levels[j]*levels[j];
            }
            d.centers.push_back(float(f)); d.octaves.push_back(db(std::sqrt(e/fft->noiseBandwidth)));
        }
        for(int i=0;i<72;++i) {
            int a=i*(n/2)/72,b=(i+1)*(n/2)/72;
            double e=0; for(int j=a;j<b;++j) e+=levels[j]*levels[j];
            d.frequencies.push_back(db(std::sqrt(e/fft->noiseBandwidth)));
        }
        if(frame%4==0 || d.preview) {
            for(int i=0;i<ringSize;i++) mono[i]=float(sampleChannel(buffer[2*i],buffer[2*i+1],mode));
            lastPitch=pitchOf(mono.data(),ringSize,hz);
            lastLufs=loud->integrated(); lastRange=received>=3LL*hz && lastLufs>-175.?loud->range():-180.;
        }
        double corr=sxx*syy>1.e-24?std::clamp(sxy/std::sqrt(sxx*syy),-1.,1.):0.;
        double side=std::max(0.,sxx+syy-2*sxy),mid=std::max(0.,sxx+syy+2*sxy);
        d.parameters={{"window",integer(opt,"window")},{"tap",integer(opt,"tap")},{"tapNode",str(opt,"tapNode")},{"channel",mode},
                      {"average",averaging},{"smoothMs",smooth},{"octaves",step},{"fft",n},{"rate",hz}};
        d.values={{"rate",hz},{"fft",n},{"peakL",db(peakL)},{"peakR",db(peakR)},{"peak",db(peak)},
            {"max",db(peakEver)},{"rmsL",db(rmsL)},{"rmsR",db(rmsR)},{"rms",db(rms)},{"vuL",db(sumL)},{"vuR",db(sumR)},
            {"dcL",sx/totalInBlock},{"dcR",sy/totalInBlock},{"balance",db(rmsR)-db(rmsL)},{"correlation",corr},
            {"width",200.*std::atan2(std::sqrt(side),std::sqrt(mid))/pi},{"clips",clips},{"crest",db(peak)-db(rms)},
            {"dominant",peakHz},{"dbAtPeak",db(levels[k])},{"pitch",lastPitch},{"note",noteLabel(lastPitch)},
            {"plr",lastLufs>-175.?loud->truePeak()-lastLufs:-180.},{"psr",loud->psr()},
            {"lufs",lastLufs},{"momentary",m},{"shortTerm",s},{"lra",lastRange},{"truePeak",loud->truePeak()},
            {"seconds",d.seconds},{"preview",d.preview},{"frames",received}};
    }
    ++frame; resetBlock();
}

LivePtr Monitor::preview(const Map &t,double pos,const Map &settings,const Map &config,const JobPtr &job) {
    if(isLive(t) || t.isEmpty()) return {};
    const int rate=safeRate(t);
    const double secs=std::min(8.,800000./rate);
    const double duration=number(t,"duration");
    const double end=pos>0?std::min(duration,std::max(pos,.12)):std::min(secs,duration>0?duration:secs);
    const double begin=std::max(0.,end-secs);
    auto clip=excerpt(t,rate,begin,end-begin,[job]{return job && job->stop();});
    if(clip.frames()<1) return {};
    Monitor m(rate,settings);
    auto previewConfig=config;
    // Scrubbing must not launch a plugin process for every cursor change.
    previewConfig["vst"]=false;
    Dsp chain(previewConfig,rate);
    const int hop=std::max(rate/48,std::max(1,clip.frames()/384));
    std::vector<TapSample> samples(hop);
    Samples processed(2*hop),tapped(2*hop);
    const auto requested=integer(settings,"tap")>=3?nodeCode(str(settings,"tapNode")):-1;
    if(requested>=0 && !activeNodes(previewConfig).contains(str(settings,"tapNode")))return {};
    const float gain=flag(settings,"mute")?0.f:float(amp(number(settings,"volume",-12.)));
    for(int i=0;i<clip.frames();i+=hop) {
        if(job && job->stop()) return {};
        int count=std::min(hop,clip.frames()-i);
        auto *p=clip.pcm.data()+2*i;
        std::copy_n(p,count*2,processed.data());
        MeterTap tap(requested,tapped.data());
        chain.process(processed.data(),count,-1.,1.,requested>=0?&tap:nullptr);
        const auto *selected=tap.found>=0?tapped.data():processed.data();
        for(int j=0;j<count;++j) samples[j]={p[j*2],p[j*2+1],selected[2*j],selected[2*j+1],processed[2*j]*gain,processed[2*j+1]*gain,rate,0,tap.found};
        m.feed(samples.data(),count);
        if(i+hop>=clip.frames() || i+2*hop<clip.frames()) m.measure(i+hop>=clip.frames());
    }
    m.data->values["vstExcluded"]=flag(config,"vst") && !flag(config,"bypass");
    m.data->values["previewStart"]=begin; m.data->values["previewEnd"]=end;
    return m.data;
}
}

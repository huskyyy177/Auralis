#include "Engine.h"
#include "Dsd.h"
#include "Audition.h"
#include "Alignment.h"
#include <windows.h>
#include <avrt.h>
#include <mmsystem.h>
#include <SoundTouch.h>
#include <bit>
#include <xmmintrin.h>

namespace audio {
namespace {
// One decoder feeds each PCM ring. Only the producer waits for space.
// A second feed can fill while the previous track is still playing.
class Feed {
    Map track,meta;
    const int rate,ch;
    const double start,finish,speed,pitch;
    const bool streaming,loop;
    const uint64_t capacity;
    const int wordDepth;
    std::unique_ptr<WarpedStereo> warp;
    Samples pcmRing;
    std::vector<int32_t> wordRing;
    std::atomic_bool words=false;
    template<class T> auto &storage() {
        if constexpr(std::is_same_v<T,int32_t>) return wordRing;
        else return pcmRing;
    }
    alignas(64) std::atomic<uint64_t> wr{0};
    alignas(64) std::atomic<uint64_t> rd{0};
    static constexpr uint64_t stopping=uint64_t(1)<<63;
    std::atomic<bool> cancel=false,complete=false,hasMeta=false;
    QString problem;
    std::atomic<qint64> bytes=0,packets=0,lost=0,late=0,bad=0;
    std::atomic<double> jitter=0.;
    std::atomic<bool> hasSequence=false;
    std::jthread thread;
    template<class T> void send(const T *p,int count) {
        auto &ring=storage<T>();
        while(count>0 && !cancel.load(std::memory_order_relaxed)) {
            const auto w=wr.load(std::memory_order_relaxed);
            const auto r=rd.load(std::memory_order_acquire);
            if(r&stopping) return;
            if(w-r>=capacity) {
                rd.wait(r,std::memory_order_acquire);
                continue;
            }
            const auto offset=w&(capacity-1);
            int n=int(std::min({capacity-(w-r),capacity-offset,uint64_t(count)}));
            std::copy_n(p,n*ch,ring.data()+offset*ch);
            wr.store(w+n,std::memory_order_release);
            p+=n*ch;count-=n;
        }
    }
    template<class T> void pump(Reader &src) {
            constexpr bool integerSamples=std::is_same_v<T,int32_t>;
            storage<T>().resize(capacity*ch);
            words.store(integerSamples,std::memory_order_release);
            const int chunk=streaming?1024:4096;
            std::vector<T> pcm(ch*chunk),cache;
            Samples y;
            auto publish=[&](const T *p,int n) {
                if(loop && n>0)cache.insert(cache.end(),p,p+n*ch);
                send(p,n);
            };
            if(start<0) {
                qint64 padding=qRound64(-start*rate/speed);
                for(qint64 i=0;i<padding && !cancel;i+=chunk) publish(pcm.data(),int(std::min<qint64>(padding-i,chunk)));
            }
            std::unique_ptr<soundtouch::SoundTouch> stretch;
            if constexpr(!integerSamples) if(!streaming && (speed!=1 || pitch!=0)) {
                y.resize(ch*chunk);
                stretch=std::make_unique<soundtouch::SoundTouch>();
                stretch->setSampleRate(rate);
                stretch->setChannels(ch);
                stretch->setTempo(speed); stretch->setPitchSemiTones(pitch);
            }
            qint64 remain=finish>0?qRound64(std::max(0.,finish-std::max(0.,start))*rate):std::numeric_limits<qint64>::max();
            while(!cancel) {
                int n=0;
                const auto requested=int(std::min<qint64>(chunk,remain));
                if(remain>0) {
                    if constexpr(integerSamples) n=src.readWords(pcm.data(),requested);
                    else n=warp?warp->read(src,pcm.data(),requested):src.read(pcm.data(),requested);
                }
                if(streaming) {
                    bytes=src.bytesRead();
                    const auto stats=src.streamStats();
                    if(stats.sequence) {
                        packets=stats.packets;lost=stats.lost;late=stats.late;
                        bad=stats.malformed;jitter=stats.jitterMs;hasSequence=true;
                    }
                }
                if constexpr(integerSamples) publish(pcm.data(),n);
                else if(stretch) {
                    if(n>0) stretch->putSamples(pcm.data(),n); else stretch->flush();
                    while(!cancel) {
                        int got=stretch->receiveSamples(y.data(),chunk);
                        if(!got) break;
                        publish(y.data(),got);
                    }
                } else publish(pcm.data(),n);
                remain-=n;
                if(!n) break;
            }
            // Short loops can be as small as a single output sample. Coalesce
            // repeated periods into one contiguous block for efficient copies.
            if(loop && !cache.empty() && src.error().isEmpty() && !cancel) {
                const size_t period=cache.size();
                if(period<size_t(chunk*ch)) {
                    const size_t reps=(chunk*ch+period-1)/period;
                    cache.resize(reps*period);
                    for(size_t i=1;i<reps;++i) std::copy_n(cache.data(),period,cache.data()+period*i);
                }
                while(!cancel) send(cache.data(),int(cache.size()/ch));
            }
    }
    void run() {
        Reader src;
        if(src.open(track,rate,warp?warp->startTime():std::max(0.,start),[this]{return cancel.load();},ch,wordDepth)) {
            if(streaming) {meta=src.info();hasMeta.store(true,std::memory_order_release);}
            if(src.hasWords()) pump<int32_t>(src);
            else pump<float>(src);
        }
        problem=src.error();
    }
public:
    Feed(const Map &source,int hz,int channels,double pos,double end,double tempo,double key,bool repeat,int requestedDepth,
         std::unique_ptr<WarpedStereo> mapping,int prebuffer):
        track(source),rate(hz),ch(channels),start(pos),finish(end),speed(tempo),pitch(key),
        streaming(isLive(source)),loop(repeat),capacity(std::bit_ceil(uint64_t(std::max(prebuffer,std::clamp(hz,16384,262144))))),
        wordDepth(requestedDepth),warp(std::move(mapping)),thread([this]{
            try {run();} catch(const std::exception &e) {problem=QString::fromUtf8(e.what());}
            complete.store(true,std::memory_order_release);
        }) {}
    ~Feed() {
        cancel=true;
        rd.fetch_or(stopping,std::memory_order_release);
        rd.notify_one();
        if(thread.joinable()) thread.join();
    }
    bool repeats() const {return loop;}
    int available() const {
        return int(wr.load(std::memory_order_acquire)-rd.load(std::memory_order_relaxed));
    }
    bool ending() const {return complete.load(std::memory_order_acquire);}
    bool done() const {return ending() && available()==0;}
    QString error() const {return complete.load(std::memory_order_acquire)?problem:QString{};}
    Map metadata() const {return hasMeta.load(std::memory_order_acquire)?meta:Map{};}
    qint64 bytesRead() const {return bytes.load();}
    void networkStats(Map &detail) const {
        if(!hasSequence)return;
        auto valid=packets.load(),missing=lost.load();
        detail["packets"]=valid;detail["lost"]=missing;
        detail["loss"]=100.*missing/std::max<qint64>(1,valid+missing);
        detail["late"]=late.load();detail["bad"]=bad.load();detail["jitter"]=jitter.load();
    }
    bool hasWords() const {return words.load(std::memory_order_acquire);}
    template<class T> void consume(T *dst,int n) {
        auto &ring=storage<T>();
        Q_ASSERT(available()>=n);
        const auto r=rd.load(std::memory_order_relaxed),offset=r&(capacity-1);
        const int first=std::min(n,int(capacity-offset));
        std::copy_n(ring.data()+offset*ch,first*ch,dst);
        if(first<n)std::copy_n(ring.data(),(n-first)*ch,dst+first*ch);
        rd.store(r+n,std::memory_order_release);
        rd.notify_one();
    }
};

// Rebuild filters and decode IRs on a separate worker. During a live update
// keep the previous processor operating until its replacement is ready.
class Processor {
    const int hz,channels,fade;
    int remaining=0,priming=0;
    Samples transition;
    std::unique_ptr<Dsp> current,previous,prepared,retired;
    std::mutex lock;
    std::condition_variable event;
    std::atomic_bool waiting=false;
    bool changed=false,stop=false;
    Map params,requested;
    bool isCurrent=true,reported=false;
    QString issue;
    std::jthread builder;
    void build() {
        for(;;) {
            std::unique_lock guard(lock);
            event.wait(guard,[this]{return stop || retired || changed;});
            if(stop) return;
            auto discard=std::move(retired);
            const bool need=std::exchange(changed,false);
            auto cfg=params;
            guard.unlock();
            discard.reset();
            if(!need)continue;
            QString error;
            std::unique_ptr<Dsp> next;
            try {
                next=std::make_unique<Dsp>(cfg,hz,channels);
                error=next->error();
            } catch(const std::exception &x){error=QString::fromUtf8(x.what());}
            guard.lock();
            if(!changed && !stop) {
                if(error.isEmpty())prepared.swap(next);
                issue=error;
                waiting=true;
            }
            guard.unlock();
        }
    }
public:
    Processor(const Map &initial,int rate,int ch,int capacity):
        hz(rate),channels(ch),fade(std::max(1,hz/100)),transition(capacity*ch),
        current(std::make_unique<Dsp>(initial,hz,ch)),requested(initial),builder([this]{build();}) {}
    ~Processor() {
        {std::lock_guard guard(lock);stop=true;}
        event.notify_one();
        builder.join();
    }
    void request(const Map &cfg) {
        if(isCurrent && flag(cfg,"vst") && !flag(cfg,"bypass")) {
            Map v=cfg;
            v["vstParams"]=requested.value("vstParams");
            v["automation"]=requested.value("automation");
            if(v==requested && current->updateVst(cfg.value("vstParams").toMap(),cfg.value("automation").toMap())) {
                requested=cfg;
                return;
            }
        }
        isCurrent=false;
        requested=cfg;
        {std::lock_guard guard(lock);params=cfg;changed=true;waiting=false;}
        event.notify_one();
    }
    QString initialError() const {return current->error();}
    double reduction() const {return current->reduction();}
    bool transparent() const {return isCurrent && remaining==0 && current->empty();}
    int latency() const {return current->latency();}
    Map effectsStatus() const {return current->effectsStatus();}
    QByteArray snapshot(const QString &key){return current->snapshot(key);}
    QString process(float *p,int count,double seconds=-1.,double speed=1.,DspTap *tap=nullptr) {
        QString failure;
        if(previous && remaining==0) {
            std::unique_lock guard(lock,std::try_to_lock);
            if(guard && !retired) {
                retired=std::move(previous);
                event.notify_one();
            }
        }
        if(waiting && !previous) {
            std::unique_lock guard(lock,std::try_to_lock);
            if(guard && waiting) {
                waiting=false;
                if(!issue.isEmpty())failure=std::move(issue);
                else if(prepared) {
                    previous=std::move(current);current=std::move(prepared);
                    priming=current->latency();remaining=fade;isCurrent=true;reported=false;
                }
            }
        }
        int length=std::min(count,remaining+priming);
        if(length>0) {
            if(int(transition.size())<channels*length) transition.resize(channels*length);
            std::copy_n(p,channels*length,transition.data());
            previous->process(transition.data(),length,seconds,speed);
        }
        current->process(p,count,seconds,speed,tap);
        if(!reported && !current->error().isEmpty()) {failure=current->error();reported=true;}
        for(int i=0;i<length;++i) {
            float weight=1.f;
            if(priming)--priming;else weight=float(--remaining)/fade;
            for(int c=0;c<channels;++c) {
                int j=i*channels+c;
                p[j]+=(transition[j]-p[j])*weight;
            }
        }
        return failure;
    }
};

struct Scheduling {
    HANDLE priority=nullptr;
    Scheduling() {
        DWORD index=0;
        priority=AvSetMmThreadCharacteristicsW(L"Audio",&index);
        timeBeginPeriod(1);
        _MM_SET_FLUSH_ZERO_MODE(_MM_FLUSH_ZERO_ON);
    }
    ~Scheduling(){if(priority) AvRevertMmThreadCharacteristics(priority); timeEndPeriod(1);}
};
Map deviceInfo(const Endpoint &out) {
    return {{"name",out.name()},{"rate",out.rate()},{"channels",out.channels()},{"bits",out.bits()},
            {"float",out.floating()},{"exclusive",out.exclusive()},{"bufferMs",1000.*out.capacity()/out.rate()}};
}
}

Engine::Engine(QObject *p):QObject(p),thread([this]{mainLoop();}) {}
Engine::~Engine() {
    {std::lock_guard guard(control);closing=true;}
    wake.notify_all(); if(thread.joinable()) thread.join();
}
int Engine::play(Playback spec) {
    std::lock_guard guard(control);
    pending=std::move(spec); paused=false;snapshotPending=false;
    int id=++generation; wake.notify_one();
    return id;
}
int Engine::stop() {
    std::lock_guard guard(control); pending={}; paused=false;
    int id=++generation; wake.notify_one(); return id;
}
void Engine::pause(bool on) {paused=on;wake.notify_one();}
void Engine::setLevel(double dbs,bool mute) {
    dsdMuted.store(mute,std::memory_order_relaxed);
    volume=mute || dbs<=-80?0.f:float(amp(std::clamp(dbs,-80.,0.)));
}
void Engine::select(int m) {mode=std::clamp(m,0,2);}
void Engine::setNext(const Map &t,double gain) {std::lock_guard guard(control); pending.next=t;pending.nextGain=gain;++nextChange;}
void Engine::snapshot(const QString &key) {
    std::lock_guard guard(control);
    snapshotKey=key;snapshotPending=true;wake.notify_one();
}
void Engine::setDsp(const Map &cfg) {std::lock_guard guard(control); pending.dsp=cfg;++dspChange;}

void Engine::mainLoop() {
    ComThread com;
    int handled=0;
    while(!closing) {
        Playback req;
        int serial=0,rev=0,nextRev=0;
        {
            std::unique_lock guard(control);
            wake.wait(guard,[&]{return closing || generation!=handled;});
            if(closing) break;
            serial=handled=generation.load();
            req=pending; rev=dspChange; nextRev=nextChange;
        }
        if(req.track.isEmpty()) continue;
        QString error;
        try {
            Scheduling mm;
            error=str(req.track,"type")=="capture"?capture(req,serial,rev):render(req,serial,rev,nextRev);
        } catch(const std::exception &e) {error=QString::fromUtf8(e.what());}
        if(alive(serial)) emit ended(serial,error);
    }
}

QString Engine::render(Playback &req,int serial,int dspRev,int nextRev) {
    if(req.dsdMode && !req.compare() && integer(req.track,"dsdRate"))return renderDsd(req,serial);
    Endpoint device;
    auto cfg=req.settings;
    setDsdOptions(req.track,cfg);
    setDsdOptions(req.next,cfg);
    const bool exclusive=flag(cfg,"exclusive") || str(cfg,"device").startsWith("asio:");
    const int desired=integer(cfg,"outRate")?integer(cfg,"outRate"):safeRate(req.track);
    bool multi=flag(cfg,"multichannel",true) && !req.compare() && (integer(req.track,"channels")==6 || integer(req.track,"channels")==8);
    int ch=multi?integer(req.track,"channels"):2;
    const bool preferWords=exclusive && !str(cfg,"device").startsWith("asio:") &&
        !req.compare() && ch==2 && flag(cfg,"exactPcm");
    if(!device.open(str(cfg,"device"),desired,ch,exclusive,integer(cfg,"buffer",50),false,false,integer(cfg,"outBits"),
                    integer(cfg,"asioOut"),integer(cfg,"asioFrames"),flag(cfg,"dither"),preferWords?std::max(16,integer(req.track,"bits")):0))
        return device.error();
    if(!multi || device.channels()<ch) ch=2;
    int hz=device.rate();
    double speed=isLive(req.track)?1.:bounded(cfg,"speed",1.,.5,2.);
    double pitch=isLive(req.track)?0.:bounded(cfg,"pitch",0.,-12.,12.);
    int cap=device.capacity(),limit=std::min(cap,4096);
    const int startupMs=std::clamp(integer(cfg,"streamBuffer",120),20,800);
    const bool shortLoop=req.loop() && (req.loopB-req.loopA)*hz*ch/speed<=2400000.;
    const int wordDepth=preferWords && !device.floating() && speed==1. && pitch==0. ? device.bits():0;
    // Gapless is the default. A blend is opt-in, stereo shared PCM only.
    // Wait for the decoder's actual EOF and a fully buffered overlap.
    const int fadeFrames=!exclusive && !req.loop() && !req.compare() && ch==2 && !wordDepth && speed==1. &&
        pitch==0. && hz<=192000 && isFile(req.track)?qRound(hz*bounded(cfg,"crossfade",0.,0.,8.)):0;
    int overlap=0,blended=0;
    // If the user changes the queue during an overlap, leave the old
    // incoming track smoothly before starting a different transition.
    const int releaseFrames=fadeFrames?std::max(1,hz/80):0;
    Samples releaseAudio(releaseFrames*ch);
    int releaseCount=0,releasePos=0;
    float releaseMix=0.f,releaseGain=1.f;
    auto smooth=[](double t){return float(t*t*(3.-2.*t));};
    auto makeFeed=[&](const Map &t,double begin,double end,bool repeat=false,bool second=false) {
        auto source=t;
        setDsdOptions(source,cfg);
        source["resampler"]=integer(cfg,"resampler",1);
        source["cutoff"]=number(cfg,"cutoff",.955);
        std::unique_ptr<WarpedStereo> warp;
        if(req.compare()) {
            if(end<=0)end=bounded(req.alignment,"end",0.,0.,number(req.track,"duration"));
            if(second) {
                if(!req.alignment.contains("offset"))req.alignment["offset"]=req.offsetB;
                warp=std::make_unique<WarpedStereo>(TimeMap(req.alignment),hz,begin);
            }
        }
        return std::make_unique<Feed>(source,hz,ch,begin,end,speed,pitch,repeat,wordDepth,std::move(warp),fadeFrames?fadeFrames+8192:0);
    };
    const bool fromStart=shortLoop && std::abs(req.position-req.loopA)<.5/hz;
    auto a=makeFeed(req.track,req.position,req.loop()?req.loopB:0.,fromStart);
    std::unique_ptr<Feed> b,upcoming,nextB;
    if(req.compare()) b=makeFeed(req.b,req.position,req.loop()?req.loopB:0.,fromStart,true);
    auto prepareNext=[&](){
        upcoming.reset(); nextB.reset();
        overlap=blended=0;
        if(req.loop()) {
            if(a->repeats())return;
            upcoming=makeFeed(req.track,req.loopA,req.loopB,shortLoop);
            if(req.compare()) nextB=makeFeed(req.b,req.loopA,req.loopB,shortLoop,true);
        } else if(!req.next.isEmpty() && !req.compare() && !isLive(req.next) && !isLive(req.track) &&
                  !(req.dsdMode && integer(req.next,"dsdRate")) &&
                  !(exclusive && !integer(cfg,"outRate") && safeRate(req.next)!=hz) &&
                  !(multi && integer(req.next,"channels")!=ch) &&
                  !(ch==2 && flag(cfg,"multichannel",true) && device.channels()>=6 && integer(req.next,"channels")>=6))
            upcoming=makeFeed(req.next,0.,0.);
    };
    prepareNext();
    Processor dsp(req.dsp,hz,ch,limit);
    PerfProbe probe(performance,serial,hz,ch,false);
    DeviceClock drift;
    if(!dsp.initialError().isEmpty() && !dsp.initialError().startsWith("Effect|")) return dsp.initialError();
    Samples raw(limit*ch),alt(limit*ch),wet(limit*ch),post(limit*ch),tapped(limit*ch);
    std::vector<int32_t> words(wordDepth?limit*ch:0);
    Audition audition(hz,mode.load());
    bool direct=false;
    double position=req.position;
    int epoch=serial;
    float level=volume.load();
    QElapsedTimer publish,kbpsClock,startup;
    publish.start(); kbpsClock.start();startup.start();
    bool started=false,suspended=false,hasSound=false,waiting=false;
    qint64 lastBytes=0;
    int underruns=0,tail=-1;
    double kbps=0;
    Map details=deviceInfo(device);
    details.insert(device.status());
    details["waiting"]=true; details["position"]=position;
    details["crossfadeSeconds"]=double(fadeFrames)/hz;
    details["speed"]=speed;details["pitch"]=pitch;details["compare"]=req.compare();
    details["processingChannels"]=ch;details["direct"]=false;details["pluginLatency"]=dsp.latency();
    emit state(serial,details);
    while(alive(serial)) {
        if(paused) {
            if(!suspended) { device.stop(false); suspended=true;probe.reset();drift.reset(); }
            if(snapshotPending.exchange(false)) {
                QString key;
                {std::lock_guard guard(control);key=snapshotKey;}
                emit pluginState(serial,key,dsp.snapshot(key));
            }
            std::unique_lock lock(control);
            wake.wait_for(lock,std::chrono::milliseconds(30));
            continue;
        }
        if(suspended) {
            if(started && !device.start()) return device.error();
            suspended=false;
        }
        if(dspChange!=dspRev) {
            {std::lock_guard guard(control);req.dsp=pending.dsp;dspRev=dspChange;}
            dsp.request(req.dsp);
        }
        if(nextChange!=nextRev && !req.loop()) {
            const auto priorId=str(req.next,"id");
            const float priorGain=float(req.nextGain);
            {std::lock_guard guard(control);req.next=pending.next;req.nextGain=pending.nextGain;nextRev=nextChange;}
            if(!upcoming || str(req.next,"id")!=priorId || priorId.isEmpty()) {
                if(overlap && blended && upcoming) {
                    releaseCount=std::min({releaseFrames,overlap-blended,upcoming->available()});
                    releasePos=0;releaseGain=priorGain;releaseMix=smooth(double(blended)/overlap);
                    if(releaseCount)upcoming->consume(releaseAudio.data(),releaseCount);
                }
                prepareNext();
            }
        }
        int padding=device.pending();
        if(padding<0) return device.error();
        if(publish.elapsed()>=45) {
            publish.restart();
            details.insert(device.status());
            drift.sample(details,hz);
            details["paddingFrames"]=padding;
            if(kbpsClock.elapsed()>=800) {
                kbps=std::max(0.,(a->bytesRead()-lastBytes)*8./kbpsClock.elapsed());
                lastBytes=a->bytesRead(); kbpsClock.restart();
            }
            details["pluginLatency"]=dsp.latency();
            details["effectStatus"]=dsp.effectsStatus();
            double heard=position-(padding+(tail>=0?tail:dsp.latency()))*speed/hz;
            if(req.loop() && a->repeats() && heard<req.loopA)
                heard+=std::ceil((req.loopA-heard)/(req.loopB-req.loopA))*(req.loopB-req.loopA);
            details["position"]=std::max(0.,heard);
            details["blendProgress"]=overlap?double(blended)/overlap:0.;
            details["gainDb"]=db(req.gain);details["levelDb"]=db(level);
            details["dspActive"]=!dsp.transparent();details["wordSource"]=a->hasWords();
            details["direct"]=direct;
            details["dither"]=!direct && !device.floating() && device.bits()<32 && flag(cfg,"dither",true);
            details["waiting"]=!started || waiting;
            details["buffered"]=1000.*a->available()/hz; details["underruns"]=underruns;
            details["kbps"]=kbps; details["reduction"]=dsp.reduction(); details["processingChannels"]=ch;
            if(isLive(req.track)) {
                details["source"]=a->metadata();
                details["localDelay"]=1000.*(a->available()+padding+dsp.latency())/hz;
                a->networkStats(details);
            }
            emit state(serial,details);
        }
        if(a->done() || (b && b->done())) {
            if(!a->error().isEmpty()) return a->error();
            if(b && !b->error().isEmpty()) return b->error();
            if(upcoming && hasSound) {
                a=std::move(upcoming); b=std::move(nextB);
                if(req.loop()) { position=req.loopA; prepareNext(); }
                else {
                    req.track=req.next; req.next.clear(); req.gain=req.nextGain; position=double(blended)/hz; ++epoch;
                    overlap=blended=0;
                    emit advanced(serial,str(req.track,"id"),std::max(0.,position-double(padding+dsp.latency())/hz));
                }
                hasSound=false;direct=false;
                continue;
            }
            if(!started && !hasSound) return "No decoded frames";
            if(tail<0)tail=dsp.latency();
            if(tail==0) {
                if(padding<=0)break;
                device.wait(15);continue;
            }
        }
        int n=std::min({cap-padding,limit,tail>=0?tail:a->available()});
        if(b && tail<0)n=std::min(n,b->available());
        if(!started && isLive(req.track) && a->available()<int(startupMs*.001*hz) && n>0 && a->bytesRead()>0) {
            if(startup.elapsed()<startupMs+600) n=0;
        }
        if(n<=0) {
            if(started && padding==0 && !waiting) {waiting=true;++underruns;}
            if(started && padding>=cap) device.wait(15); else QThread::msleep(2);
            continue;
        }
        if(releasePos<releaseCount)n=std::min(n,releaseCount-releasePos);
        else if(fadeFrames && !overlap && tail<0 && upcoming && a->ending() && isFile(req.track) && isFile(req.next) &&
           !integer(req.track,"dsdRate") && !integer(req.next,"dsdRate") && str(req.track,"id")!=str(req.next,"id")) {
            int target=qRound(std::min({double(fadeFrames),number(req.track,"duration")*hz/3.,number(req.next,"duration")*hz/3.}));
            const int remaining=a->available();
            if(remaining>target)n=std::min(n,remaining-target);
            else if(remaining>=hz/10 && upcoming->available()>=remaining && upcoming->error().isEmpty())overlap=remaining;
        }
        probe.begin(n,padding);
        const bool integerInput=tail<0 && a->hasWords();
        if(tail>=0) std::fill_n(raw.data(),n*ch,0.f);
        else if(integerInput) {
            a->consume(words.data(),n);
            for(int i=0;i<n*ch;++i) raw[i]=float(words[i])*(1.f/2147483648.f);
        } else a->consume(raw.data(),n);
        if(b && tail<0)b->consume(alt.data(),n);
        if(b && tail<0)audition.render(raw.data(),alt.data(),n,ch,mode.load(),float(req.gain),float(req.gainB));
        const bool clearBefore=dsp.transparent();
        std::copy_n(raw.data(),n*ch,wet.data());
        if(releasePos<releaseCount && tail<0) {
            for(int i=0;i<n;++i) {
                const float mix=releaseMix*(1.f-smooth(double(releasePos+i+1)/releaseCount));
                for(int c=0;c<ch;++c) {
                    const int k=i*ch+c;
                    const float prior=releaseAudio[releasePos*ch+k];
                    wet[k]=std::lerp(raw[k]*float(req.gain),prior*releaseGain,mix);
                    raw[k]=std::lerp(raw[k],prior,mix);
                }
            }
            releasePos+=n;
        } else if(overlap && upcoming && tail<0) {
            upcoming->consume(alt.data(),n);
            for(int i=0;i<n;++i) {
                const auto t=double(blended+i+1)/overlap;
                // Constant-sum smoothstep avoids an extra boost between
                // correlated, already mastered sources.
                const float mix=smooth(t);
                for(int c=0;c<ch;++c) {
                    const auto k=i*ch+c;
                    wet[k]=(1.f-mix)*raw[k]*float(req.gain)+mix*alt[k]*float(req.nextGain);
                    raw[k]=std::lerp(raw[k],alt[k],mix);
                }
            }
            blended+=n;
        } else if(!b && req.gain!=1.) for(int i=0;i<n*ch;++i) wet[i]*=float(req.gain);
        MeterTap tap(meterNode.load(std::memory_order_relaxed),tapped.data());
        if(auto problem=dsp.process(wet.data(),n,tail<0?position:-1.,speed,probe.tap(wet.data(),tap));!problem.isEmpty())emit dspFailed(serial,problem);
        const float target=volume.load();
        direct=integerInput && clearBefore && dsp.transparent() && req.gain==1. && target==1.f && level==1.f;
        const float ramp=1.f/std::max(1,hz/200);
        if(level==target) scaleOutput(wet.data(),post.data(),level,n*ch);
        else for(int i=0;i<n;++i) {
            level+=std::clamp(target-level,-ramp,ramp);
            for(int c=0;c<ch;++c) post[i*ch+c]=std::clamp(wet[i*ch+c]*level,-1.f,1.f);
        }
        if(!alive(serial)) break;
        if(direct) {
            if(!device.writeWords(words.data(),n)) return device.error();
        } else if(!device.write(post.data(),n,ch,flag(cfg,"dither",true))) return device.error();
        bus.push(raw.data(),tap.found>=0?tapped.data():wet.data(),post.data(),ch,n,hz,epoch,tap.found);
        probe.finish(post.data());
        if(tail>=0)tail-=n;else position+=double(n)*speed/hz;
        hasSound=true;waiting=false;
        if(a->repeats() && position>=req.loopB)position=req.loopA+std::fmod(position-req.loopA,req.loopB-req.loopA);
        if(!started) {
            if(!device.start()) return device.error();
            started=true;
        }
    }
    device.stop(true);
    return {};
}

QString Engine::capture(Playback &req,int serial,int dspRev) {
    Endpoint in;
    bool loopback=flag(req.track,"loopback");
    if(!in.open(str(req.track,"device"),0,2,false,integer(req.settings,"buffer",50),true,loopback,0,
        integer(req.settings,"asioIn"),integer(req.settings,"asioFrames"))) return in.error();
    Processor dsp(req.dsp,in.rate(),2,in.capacity());
    PerfProbe probe(performance,serial,in.rate(),2,true);
    DeviceClock drift;
    if(!dsp.initialError().isEmpty() && !dsp.initialError().startsWith("Effect|")) return dsp.initialError();
    Samples samples,wet,tapped;
    for(auto *data:{&samples,&wet,&tapped})data->reserve(in.capacity()*2);
    if(!in.start()) return in.error();
    auto details=deviceInfo(in); details["capture"]=true;
    details.insert(in.status());
    emit state(serial,details);
    QElapsedTimer publish; publish.start();
    qint64 total=0;
    int discontinuities=0;
    while(alive(serial)) {
        bool gap=false;
        int n=in.capture(samples,&gap);
        if(gap && total>0)++discontinuities;
        if(n<0) return in.error();
        if(!n) { in.wait(20); continue; }
        if(paused) {probe.reset();drift.reset();continue;}
        if(dspChange!=dspRev) {
            {std::lock_guard guard(control);req.dsp=pending.dsp;dspRev=dspChange;}
            dsp.request(req.dsp);
        }
        probe.begin(n,0);
        wet=samples;
        const int node=meterNode.load(std::memory_order_relaxed);
        if(node>=0)tapped.resize(2*n);
        MeterTap tap(node,tapped.data());
        if(auto problem=dsp.process(wet.data(),n,-1.,1.,probe.tap(wet.data(),tap));!problem.isEmpty())emit dspFailed(serial,problem);
        bus.push(samples.data(),tap.found>=0?tapped.data():wet.data(),wet.data(),2,n,in.rate(),serial,tap.found);
        probe.finish(wet.data());
        total+=n;
        if(publish.elapsed()>75) {
            publish.restart();
            details.insert(in.status());
            drift.sample(details,in.rate());
            details["discontinuities"]=discontinuities;
            details["pluginLatency"]=dsp.latency();
            details["effectStatus"]=dsp.effectsStatus();
            details["position"]=double(total)/in.rate();details["reduction"]=dsp.reduction();
            emit state(serial,details);
        }
    }
    return {};
}
}

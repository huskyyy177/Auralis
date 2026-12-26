#include "Dsd.h"
#include "Engine.h"
#include "AsioPort.h"
#include <bit>

namespace audio {
namespace {
// File access and DST decoding remain outside the render thread. In native
// ASIO mode even the format conversion is just a byte-order table lookup.
class DsdFeed {
    std::atomic_bool stop=false,finished=false;
    DsdStream source;
    QString issue;
    qint64 start=0,end=0,restart=-1;
    int channels=0;
    std::vector<uint8_t> storage;
    static constexpr uint64_t size=1<<19,mask=size-1;
    alignas(64) std::atomic<uint64_t> rd{0};
    alignas(64) std::atomic<uint64_t> wr{0};
    std::jthread producer;
    void produce() {
        qint64 frame=start;
        while(!stop) {
            if(frame>=end) {
                if(restart<0)break;
                frame=restart;
                if(!source.seek(frame))break;
            }
            auto r=rd.load(std::memory_order_acquire),w=wr.load(std::memory_order_relaxed);
            if(r&(uint64_t(1)<<63))break;
            if(w-r>=size){rd.wait(r,std::memory_order_acquire);continue;}
            const int n=int(std::min<qint64>({qint64(size-(w-r)),qint64(size-(w&mask)),end-frame,32768}));
            const int got=source.read(storage.data()+(w&mask)*channels,n);
            if(got!=n) {
                if(!stop && source.error().isEmpty())issue="DSD · unexpected end of stream";
                break;
            }
            wr.store(w+got,std::memory_order_release);
            frame+=got;
        }
        if(!source.error().isEmpty())issue=source.error();
    }
public:
    ~DsdFeed() {
        stop=true;
        rd.fetch_or(uint64_t(1)<<63,std::memory_order_release);rd.notify_one();
        if(producer.joinable())producer.join();
    }
    QString open(const Playback &req) {
        const auto &t=req.track;
        if(!isFile(t) || !source.open(t,[this]{return stop.load();}))return source.error().isEmpty()?"DSD · local file":source.error();
        channels=spec().channels;
        if(channels!=integer(t,"channels") || spec().bitRate!=integer(t,"dsdRate"))return "DSD · reimport modified file";
        auto frame=[&](double seconds){
            return std::clamp<qint64>(qRound64((seconds+number(t,"offset"))*spec().bitRate/8.),0,(spec().bitCount+7)/8);
        };
        start=frame(req.position);
        end=frame(req.loop()?req.loopB:number(t,"duration"));
        if(!req.loop() && !flag(t,"cue"))end=(spec().bitCount+7)/8;
        if(req.loop())restart=frame(req.loopA);
        if(start>=end || restart>=end)return "DSD · empty range";
        if(!source.seek(start))return source.error();
        storage.resize(size*channels);
        producer=std::jthread([this]{
            try {produce();}
            catch(const std::exception &e){issue=QString::fromUtf8(e.what());}
            finished.store(true,std::memory_order_release);
        });
        return {};
    }
    const DsdSpec &spec()const {return source.spec();}
    bool complete()const{return finished.load(std::memory_order_acquire);}
    QString error()const{return complete()?issue:QString{};}
    int available()const{return int(wr.load(std::memory_order_acquire)-rd.load(std::memory_order_relaxed));}
    void take(uint8_t *dst,int n) {
        uint64_t r=rd.load(std::memory_order_relaxed);
        auto first=std::min(n,int(size-(r&mask)));
        std::copy_n(storage.data()+(r&mask)*channels,first*channels,dst);
        if(first<n)std::copy_n(storage.data(),(n-first)*channels,dst+first*channels);
        rd.store(r+n,std::memory_order_release);
        rd.notify_one();
    }
};
}

QString Engine::renderDsd(Playback &req,int serial) {
    const auto &prefs=req.settings;
    if(!canPassDsd(prefs,req.dsdMode))return "DSD · choose an explicit exclusive DAC";
    const bool native=req.dsdMode==2;
    DsdFeed feed;
    if(auto error=feed.open(req);!error.isEmpty())return error;
    const int channels=feed.spec().channels,rate=feed.spec().bitRate;
    const int perFrame=native?1:2,clock=rate/(8*perFrame);
    const auto id=str(prefs,"device");
    if(!native && channels!=2)return "DoP · stereo only";
    if(!alive(serial))return {};
    AsioPort asio;
    Endpoint wasapi;
    if(native) {
        if(!asio.openDsd(id,rate,channels,integer(prefs,"asioOut")))return asio.error();
    } else {
        if(!wasapi.open(id,clock,channels,true,integer(prefs,"buffer",50),false,false,0,0,0,false,24))
            return wasapi.error();
        if(wasapi.rate()!=clock || wasapi.channels()!=channels || !wasapi.exclusive() ||
           wasapi.floating() || wasapi.bits()<24 || str(wasapi.status(),"id")!=id)
            return "DoP · exclusive 24/32-bit integer path required";
    }
    auto error=[&]{
        auto s=native?asio.error():wasapi.error();
        return s.isEmpty()?QString("DSD · device stopped"):s;
    };
    auto start=[&]{return native?asio.start():wasapi.start();};
    auto halt=[&](bool reset){if(native)asio.stop(reset);else wasapi.stop(reset);};
    auto wait=[&]{if(native)asio.wait(8);else wasapi.wait(8);};
    auto release=qScopeGuard([&]{halt(true);});
    const int cap=native?asio.capacity():wasapi.capacity();
    if(cap<1)return "DSD · empty driver buffer";
    const int block=std::min(cap,16384);
    std::vector<uint8_t> data(size_t(block)*channels*perFrame);
    std::vector<int32_t> pcm(native?0:block*channels);
    bool alternate=false,started=false,suspended=false;
    qint64 sent=0;
    int underruns=0;
    QElapsedTimer publish;publish.start();
    Map details{{"name",native?asio.name():wasapi.name()},{"id",id},{"channels",channels},
        {"exclusive",true},{"float",false},{"rate",native?rate:clock},{"bits",native?1:wasapi.bits()},
        {"dsdMode",req.dsdMode},{"dsdRate",rate},{"direct",true},{"waiting",true},
        {"bufferMs",1000.*cap/clock},{"position",req.position},{"processingChannels",channels}};
    details.insert(native?asio.status():wasapi.status());
    emit state(serial,details);
    bool starving=false;
    while(alive(serial)) {
        if(paused) {
            if(!suspended && started){halt(false);suspended=true;}
            std::unique_lock guard(control);wake.wait_for(guard,std::chrono::milliseconds(30));
            continue;
        }
        if(suspended) {if(!start())return error();suspended=false;}
        auto pad=native?asio.pending():wasapi.pending();
        if(pad<0 || pad>cap)return error();
        const bool complete=feed.complete();
        const int available=feed.available();
        if(complete && !feed.error().isEmpty())return feed.error();
        if(publish.elapsed()>=45) {
            publish.restart();
            details.insert(native?asio.status():wasapi.status());
            double seconds=req.position+std::max(0.,double(sent-pad)/clock);
            if(req.loop() && seconds>=req.loopB)seconds=req.loopA+std::fmod(seconds-req.loopA,req.loopB-req.loopA);
            details["position"]=seconds;details["waiting"]=!started || starving;
            details["buffered"]=1000.*available/(rate/8);details["underruns"]=underruns;
            emit state(serial,details);
        }
        if(complete && available==0) {
            if(!started && !sent)return "DSD · no data";
            if(!pad)break;
            if(!started){if(!start())return error();started=true;}
            wait();continue;
        }
        if(!started && !complete && !sent && available<std::min(262144,rate/80)) {QThread::msleep(1);continue;}
        const int n=std::min({cap-pad,block,(available+(complete?perFrame-1:0))/perFrame});
        if(!n) {
            if(started && !pad && !starving){starving=true;++underruns;}
            if(pad==cap)wait();else QThread::msleep(1);
            continue;
        }
        const int bytes=std::min(available,n*perFrame);
        feed.take(data.data(),bytes);
        if(bytes<n*perFrame)std::fill_n(data.data()+bytes*channels,channels,uint8_t(0x69));
        const bool mute=dsdMuted.load(std::memory_order_relaxed);
        if(!alive(serial))break;
        if(native) {
            if(!asio.writeDsd(data.data(),n,mute))return error();
        } else {
            packDop(pcm.data(),data.data(),n,channels,alternate,mute);
            if(!wasapi.writeWords(pcm.data(),n))return error();
        }
        sent+=n;starving=false;
        if(!started && (sent>=cap/2 || (complete && bytes==available))) {
            if(!start())return error();
            started=true;
        }
    }
    return {};
}
}

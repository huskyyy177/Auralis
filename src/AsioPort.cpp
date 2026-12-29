#include "AsioPort.h"
#include "Dsd.h"
#include <windows.h>
#include <objbase.h>
#include <wrl/client.h>
#include <asio/common/iasiodrv.h>
#include <array>
#include <bit>
#include <cmath>
#include <cstring>

namespace audio {
namespace {
std::atomic<void*> hostWindow=nullptr;
struct Format {
    int bytes=0,depth=0;
    bool floating=false,big=false;
    Format()=default;
    explicit Format(int t) {
        if(t<0 || t>=32) return;
        big=t<16;
        switch(t&15) {
            case 0:bytes=2;depth=16;break;
            case 1:bytes=3;depth=24;break;
            case 2:bytes=4;depth=32;break;
            case 3:bytes=4;depth=32;floating=true;break;
            case 4:bytes=8;depth=64;floating=true;break;
            case 8:bytes=4;depth=16;break;
            case 9:bytes=4;depth=18;break;
            case 10:bytes=4;depth=20;break;
            case 11:bytes=4;depth=24;break;
        }
    }
    float decode(const unsigned char *p) const {
        uint64_t data=0;
        if(big)for(int i=0;i<bytes;++i)data=(data<<8)|p[i];
        else std::memcpy(&data,p,bytes);
        if(floating) {
            auto v=bytes==4?std::bit_cast<float>(uint32_t(data)):float(std::bit_cast<double>(data));
            return std::isfinite(v)?v:0.f;
        }
        return float(int32_t(uint32_t(data)<<(32-depth))/2147483648.);
    }
    void encode(unsigned char *dst,float x,double dither) const {
        uint64_t bits=0;
        if(!std::isfinite(x))x=0;
        if(floating) bits=bytes==4?std::bit_cast<uint32_t>(x):std::bit_cast<uint64_t>(double(x));
        else {
            double scale=double(1LL<<(depth-1));
            bits=uint32_t(int32_t(std::llround(std::clamp(x*scale+dither,-scale,scale-1))));
        }
        if(big) for(int i=bytes-1;i>=0;--i){dst[i]=static_cast<unsigned char>(bits);bits>>=8;}
        else std::memcpy(dst,&bits,bytes);
    }
};
}
void AsioPort::setWindow(void *owner){hostWindow.store(owner);}
List AsioPort::devices() {
    List out;
    QSettings keys("HKEY_LOCAL_MACHINE\\SOFTWARE\\ASIO",QSettings::Registry64Format);
    for(const auto &key:keys.childGroups()) {
        auto id=QUuid::fromString(keys.value(key+"/CLSID").toString());
        if(id.isNull())continue;
        auto name=keys.value(key+"/Description",key).toString().trimmed();
        out.append(Map{{"id","asio:"+id.toString()},{"asio",true},{"default",false},
                       {"name","ASIO · "+(name.isEmpty()?key:name)}});
    }
    return out;
}

struct AsioPort::State {
    static inline std::atomic<State*> active=nullptr;
    Microsoft::WRL::ComPtr<IASIO> driver;
    ASIOCallbacks callbacks{};
    std::array<ASIOBufferInfo,8> buffers{};
    std::array<Format,8> formats{};
    QString name,problem;
    int sampleRate=0,count=0,block=0,queuedLimit=0,mask=0,first=0,latency=0;
    bool input=false,created=false,started=false,ready=false,dither=false;
    HANDLE event=nullptr;
    Samples ring;
    bool dsd=false,switchBack=false;
    ASIOSampleRate originalRate=0.;
    std::array<bool,8> lsb{};
    std::vector<uint8_t> packed;
    uint32_t seed=718232u;
    alignas(64) std::atomic_uint64_t writeIndex{0};
    alignas(64) std::atomic_uint64_t readIndex{0};
    std::atomic_int xruns{0},draining{0};
    std::atomic_int overflows{0},starved{0},resyncs{0};
    std::atomic_bool invalid{false};
    std::atomic_uint64_t hardwareFrames{0};
    double random() {seed=seed*1664525u+1013904223u;return seed/4294967296.;}
    bool fail(const QString &detail) {problem="ASIO · "+detail;return false;}
    bool check(ASIOError code,const QString &op) {
        if(code==ASE_OK)return true;
        char text[256]{};
        if(driver)driver->getErrorMessage(text);
        return fail(op+" ("+QString::number(code)+") "+QString::fromLocal8Bit(text));
    }
    void setup(int n,int numChannels) {
        count=numChannels;block=n;queuedLimit=block*(input?8:3);
        int cap=std::bit_ceil(unsigned(queuedLimit));
        mask=cap-1;
        if(dsd)packed.resize(size_t(cap)*count);
        else ring.resize(size_t(cap)*count);
        event=CreateEventW(nullptr,FALSE,FALSE,nullptr);
    }
    static void fill(ASIOInt32 idx,ASIOBool) {
        auto *p=active.load(std::memory_order_acquire);
        if(p && (idx==0 || idx==1))p->process(idx);
    }
    static ASIOTime *fillTime(ASIOTime *time,ASIOInt32 idx,ASIOBool now){fill(idx,now);return nullptr;}
    static ASIOInt32 message(ASIOInt32 selector,ASIOInt32 value,void*,double*) {
        if(selector==kAsioSelectorSupported) return value==kAsioResetRequest || value==kAsioEngineVersion ||
            value==kAsioResyncRequest || value==kAsioLatenciesChanged || value==kAsioBufferSizeChange;
        if(selector==kAsioEngineVersion) return 2;
        if(auto *p=active.load()) {
            if(selector==kAsioResyncRequest){++p->xruns;++p->resyncs;return 1;}
            if(selector==kAsioResetRequest || selector==kAsioLatenciesChanged || selector==kAsioBufferSizeChange) {
                p->invalid=true;SetEvent(p->event);return 1;
            }
        }
        return 0;
    }
    static void rateChanged(ASIOSampleRate r) {
        if(auto *p=active.load();p && std::abs(r-p->sampleRate)>.5){p->invalid=true;SetEvent(p->event);}
    }
    void process(int idx) {
        const uint64_t r=readIndex.load(std::memory_order_acquire),w=writeIndex.load(std::memory_order_acquire);
        if(input) {
            if(w-r+block<=uint64_t(queuedLimit)) {
                for(int c=0;c<count;++c) {
                    auto &fmt=formats[c];
                    auto *p=static_cast<unsigned char*>(buffers[c].buffers[idx]);
                    for(int i=0;i<block;++i,p+=fmt.bytes)
                        ring[((w+i)&mask)*count+c]=fmt.decode(p);
                }
                writeIndex.store(w+block,std::memory_order_release);
            } else {++xruns;++overflows;}
        } else {
            int read=std::min(int(w-r),block);
            for(int c=0;c<count;++c) {
                auto &fmt=formats[c];
                auto *p=static_cast<unsigned char*>(buffers[c].buffers[idx]);
                if(dsd) {
                    const bool reverse=lsb[c];
                    for(int i=0;i<read;++i) {
                        auto x=packed[((r+i)&mask)*count+c];
                        p[i]=reverse?reversedDsd[x]:x;
                    }
                    std::memset(p+read,reverse?reversedDsd[0x69]:0x69,block-read);
                    continue;
                }
                for(int i=0;i<read;++i,p+=fmt.bytes) {
                    float x=ring[((r+i)&mask)*count+c];
                    fmt.encode(p,x,dither && x!=0 && !fmt.floating && fmt.depth<32?random()-random():0.);
                }
                if(read<block)std::memset(p,0,(block-read)*fmt.bytes);
            }
            if(read>0)draining.store(2,std::memory_order_release);
            else if(draining>0)--draining;
            if(read<block && draining.load()==0){++xruns;++starved;}
            readIndex.store(r+read,std::memory_order_release);
            if(ready)driver->outputReady();
        }
        hardwareFrames.fetch_add(dsd?8*block:block,std::memory_order_relaxed);
        SetEvent(event);
    }
    void stop(bool reset) {
        if(started && driver) {driver->stop();started=false;}
        if(reset) {writeIndex=0;readIndex=0;draining=0;}
    }
    bool init(const QString &id,int desired,int channels,bool isCapture,int startChannel,int preferred,bool noise) {
        input=isCapture;first=std::clamp(startChannel,0,255);dither=noise;
        for(const auto &dev:AsioPort::devices()) if(str(dev.toMap(),"id")==id)name=str(dev.toMap(),"name");
        if(name.isEmpty())return fail("Driver not installed");
        CLSID clsid{};
        if(FAILED(CLSIDFromString(id.mid(5).toStdWString().c_str(),&clsid)))return fail("Driver ID");
        if(FAILED(CoCreateInstance(clsid,nullptr,CLSCTX_INPROC_SERVER,clsid,reinterpret_cast<void**>(driver.GetAddressOf()))))
            return fail("Cannot open driver");
        if(!driver->init(hostWindow.load()))return fail("Driver initialization");
        if(dsd) {
            if(input || channels<1 || channels>8)return fail("Native DSD channels");
            ASIOIoFormat current{kASIOFormatInvalid},wanted{kASIODSDFormat};
            if(driver->future(kAsioGetIoFormat,&current)!=ASE_SUCCESS ||
               (current.FormatType!=kASIOPCMFormat && current.FormatType!=kASIODSDFormat) ||
               driver->future(kAsioCanDoIoFormat,&wanted)!=ASE_SUCCESS || wanted.FormatType!=kASIODSDFormat)
                return fail("Native DSD unavailable");
            if(current.FormatType==kASIOPCMFormat) {
                driver->getSampleRate(&originalRate);
                if(driver->future(kAsioSetIoFormat,&wanted)!=ASE_SUCCESS)return fail("Cannot enable Native DSD");
                switchBack=true;
            }
            ASIOIoFormat verify{kASIOFormatInvalid};
            if(driver->future(kAsioGetIoFormat,&verify)!=ASE_SUCCESS || verify.FormatType!=kASIODSDFormat)
                return fail("Native DSD negotiation failed");
            if(!check(driver->canSampleRate(desired),"Unsupported DSD rate") ||
               !check(driver->setSampleRate(desired),"Set DSD rate"))return false;
        }
        ASIOInt32 ins=0,outs=0,minSize=0,maxSize=0,best=0,step=0;
        if(!check(driver->getChannels(&ins,&outs),"Channels") ||
           !check(driver->getBufferSize(&minSize,&maxSize,&best,&step),"Buffer size"))return false;
        int available=(isCapture?ins:outs)-first;
        if(available<1 || (dsd && channels>available))return fail("Channel not available");
        int used=channels<=available?channels:std::min(2,available);
        ASIOSampleRate rate=0;
        if(!check(driver->getSampleRate(&rate),"Sample rate"))return false;
        if(desired>0 && std::abs(desired-rate)>.5) {
            if(!check(driver->canSampleRate(desired),"Unsupported sample rate") ||
               !check(driver->setSampleRate(desired),"Set sample rate") ||
               !check(driver->getSampleRate(&rate),"Read clock"))return false;
        }
        if(!std::isfinite(rate) || (dsd?std::abs(rate-desired)>.5:rate<8000 || rate>768000))return fail("Invalid sample rate");
        sampleRate=qRound(rate);
        if(preferred && preferred!=best) {
            if(preferred<minSize || preferred>maxSize || (step==-1 && !std::has_single_bit(unsigned(preferred))) ||
               (step>0 && (preferred-minSize)%step) || step==0) return fail("Buffer not supported, use driver default");
            best=preferred;
        }
        if(best<1 || best>(dsd?524288:65536) || (dsd && (best&7)))return fail("Invalid buffer size");
        // For 1-bit ASIO sample types the driver requests samples (bits).
        // Keep the producer ring and callback copies measured in packed bytes.
        setup(dsd?best/8:best,std::clamp(used,1,8));
        if(!event)return fail("Cannot create event");
        for(int c=0;c<count;++c) {
            ASIOChannelInfo info{};
            info.channel=first+c;info.isInput=input?ASIOTrue:ASIOFalse;
            if(!check(driver->getChannelInfo(&info),"Channel format"))return false;
            if(dsd) {
                if(info.type!=ASIOSTDSDInt8LSB1 && info.type!=ASIOSTDSDInt8MSB1)return fail("Packed 1-bit ASIO channels required");
                lsb[c]=info.type==ASIOSTDSDInt8LSB1;
                formats[c].depth=1;formats[c].bytes=1;
            } else {
                formats[c]=Format(info.type);
                if(!formats[c].depth)return fail("PCM format required");
            }
            buffers[c].channelNum=info.channel;buffers[c].isInput=info.isInput;
        }
        callbacks={fill,rateChanged,message,fillTime};
        State *none=nullptr;
        if(!active.compare_exchange_strong(none,this))return fail("Driver busy");
        if(!check(driver->createBuffers(buffers.data(),count,best,&callbacks),"Create buffers"))return false;
        created=true;
        for(int c=0;c<count;++c)for(void *ptr:buffers[c].buffers) {
            if(!ptr)return fail("Missing channel buffer");
            if(!input)std::memset(ptr,dsd?(lsb[c]?reversedDsd[0x69]:0x69):0,formats[c].bytes*block);
        }
        ASIOInt32 inDelay=0,outDelay=0;
        if(driver->getLatencies(&inDelay,&outDelay)==ASE_OK)latency=input?inDelay:outDelay;
        ready=!input && driver->outputReady()==ASE_OK;
        return true;
    }
    ~State() {
        stop(true);
        if(created && driver)driver->disposeBuffers();
        State *me=this;active.compare_exchange_strong(me,nullptr);
        if(driver && switchBack) {
            ASIOIoFormat pcm{kASIOPCMFormat};
            if(driver->future(kAsioSetIoFormat,&pcm)==ASE_SUCCESS && originalRate>=8000 && originalRate<=768000)
                driver->setSampleRate(originalRate);
        }
        driver.Reset();
        if(event)CloseHandle(event);
    }
};
AsioPort::AsioPort():d(std::make_unique<State>()){}
AsioPort::~AsioPort()=default;
bool AsioPort::open(const QString &id,int rate,int channels,bool input,int first,int frames,bool dither) {
    return d->init(id,rate,channels,input,first,frames,dither);
}
bool AsioPort::openDsd(const QString &id,int rate,int channels,int first) {
    d->dsd=true;
    return d->init(id,rate,channels,false,first,0,false);
}
bool AsioPort::writeDsd(const uint8_t *data,int n,bool mute) {
    int used=pending();
    if(!d->dsd || used<0 || !data || n<0 || n>capacity()-used)return false;
    auto w=d->writeIndex.load(std::memory_order_relaxed);
    int start=int(w&d->mask),span=std::min(n,d->mask+1-start);
    auto copy=[&](uint8_t *p,const uint8_t *q,int count){
        if(mute)std::memset(p,0x69,count*d->count);
        else std::memcpy(p,q,count*d->count);
    };
    copy(d->packed.data()+start*d->count,data,span);
    if(n>span)copy(d->packed.data(),data+span*d->count,n-span);
    d->writeIndex.store(w+n,std::memory_order_release);
    return true;
}
int AsioPort::rate() const{return d->sampleRate;}
int AsioPort::channels() const{return d->count;}
int AsioPort::bits() const{return d->formats[0].depth;}
bool AsioPort::floating() const{return d->formats[0].floating;}
QString AsioPort::name() const{return d->name;}
QString AsioPort::error() const{return d->invalid?"ASIO · Device requested a reset. Restart playback.":d->problem;}
int AsioPort::capacity() const{return d->queuedLimit;}
int AsioPort::pending(){
    if(d->invalid)return -1;
    auto r=d->readIndex.load(std::memory_order_acquire);
    int n=int(d->writeIndex.load(std::memory_order_acquire)-r);
    if(!n && !d->input && d->draining.load()>0)return 1;
    return n;
}
void AsioPort::wait(int ms){WaitForSingleObject(d->event,DWORD(ms));}
bool AsioPort::start() {
    if(d->started)return true;
    return d->started=d->check(d->driver->start(),"Start");
}
void AsioPort::stop(bool reset) {d->stop(reset);}
bool AsioPort::write(const float *p,int n,int channels) {
    if(d->invalid || d->input || d->dsd || n>capacity()-pending())return false;
    auto w=d->writeIndex.load(std::memory_order_relaxed);
    for(int i=0;i<n;++i) {
        auto dst=d->ring.data()+((w+i)&d->mask)*d->count;
        if(d->count==1 && channels>=2)dst[0]=(p[i*channels]+p[i*channels+1])*.5f;
        else for(int c=0;c<d->count;++c)dst[c]=c<channels?p[i*channels+c]:0;
    }
    d->writeIndex.store(w+n,std::memory_order_release);
    return true;
}
int AsioPort::capture(Samples &dst) {
    if(!d->input || d->invalid)return -1;
    int n=pending();if(!n)return 0;
    auto r=d->readIndex.load(std::memory_order_relaxed);
    dst.resize(n*2);
    for(int i=0;i<n;++i) {
        auto *p=d->ring.data()+((r+i)&d->mask)*d->count;
        dst[i*2]=p[0];dst[i*2+1]=p[d->count>1?1:0];
    }
    d->readIndex.store(r+n,std::memory_order_release);return n;
}
Map AsioPort::status() const {
    LARGE_INTEGER tick,hz;QueryPerformanceCounter(&tick);QueryPerformanceFrequency(&hz);
    return {{"asio",true},{"driverFrames",d->dsd?8*d->block:d->block},{"clockFrames",qint64(d->hardwareFrames.load())},
        {"clockTimestamp",qRound64(double(tick.QuadPart)*1.e7/hz.QuadPart)},
        {"driverOverruns",d->overflows.load()},{"driverUnderruns",d->starved.load()},{"driverResyncs",d->resyncs.load()},
        {"driverLatency",1000.*d->latency/d->sampleRate},{"driverDrops",d->xruns.load()},{"firstChannel",d->first+1}};
}
#ifdef AURALIS_QA
bool AsioPort::inspectDsd() {
    AsioPort port;
    auto &host=*port.d;
    host.dsd=true;host.setup(64,2);
    std::array<std::array<uint8_t,64>,2> planes{};
    for(int c=0;c<2;++c){host.buffers[c].buffers[0]=planes[c].data();host.lsb[c]=bool(c);}
    uint8_t bytes[128]{};
    for(int k=0;k<9;++k) {
        for(int j=0;j<128;++j)bytes[j]=uint8_t(17*k+j*9);
        const int n=k==8?27:64;
        if(!port.writeDsd(bytes,n,k==7))return false;
        host.process(0);
        for(int i=0;i<64;++i)for(int c=0;c<2;++c) {
            auto v=k==7 || i>=n?0x69:bytes[2*i+c];
            if(planes[c][i]!=(c?reversedDsd[v]:v))return false;
        }
    }
    return host.hardwareFrames.load()==9*64*8;
}
bool AsioPort::inspectBuffers() {
    // Synthetic interleaved -> ASIO planar -> interleaved. Crosses ring wrap.
    for(int type:{0,1,2,3,4,8,9,10,11,16,17,18,19,20,24,25,26,27}) {
        AsioPort host,capture;
        host.d->setup(127,2);capture.d->input=true;capture.d->setup(127,2);
        std::array<std::array<unsigned char,127*8>,2> mem{};
        for(int c=0;c<2;++c) {
            host.d->buffers[c].buffers[0]=capture.d->buffers[c].buffers[0]=mem[c].data();
            host.d->formats[c]=capture.d->formats[c]=Format(type);
        }
        Samples data(254),received;
        for(int block=0;block<9;++block) {
            for(int i=0;i<254;++i)data[i]=float(.78*std::sin((i+block*254)*.025));
            if(!host.write(data.data(),127,2))return false;
            host.d->process(0);capture.d->process(0);
            if(capture.capture(received)!=127)return false;
            for(int i=0;i<254;++i)if(std::abs(data[i]-received[i])>1.6e-5)return false;
        }
    }
    return true;
}
#endif
}

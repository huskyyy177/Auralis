#include "Wasapi.h"
#include "AsioPort.h"
#include <windows.h>
#include <mmdeviceapi.h>
#include <audioclient.h>
#include <functiondiscoverykeys_devpkey.h>
#include <ks.h>
#include <ksmedia.h>
#include <wrl/client.h>
#include <wrl/implements.h>
#include <cstring>

namespace audio {
using Microsoft::WRL::ComPtr;
ComThread::ComThread() { success=SUCCEEDED(CoInitializeEx(nullptr,COINIT_MULTITHREADED)); }
ComThread::~ComThread() { if(success) CoUninitialize(); }

static QString deviceName(IMMDevice *device) {
    ComPtr<IPropertyStore> ps;
    QString result;
    PROPVARIANT v; PropVariantInit(&v);
    if(SUCCEEDED(device->OpenPropertyStore(STGM_READ,&ps)) && SUCCEEDED(ps->GetValue(PKEY_Device_FriendlyName,&v)) && v.vt==VT_LPWSTR)
        result=QString::fromWCharArray(v.pwszVal);
    PropVariantClear(&v);
    return result;
}
static QString deviceId(IMMDevice *d) {
    LPWSTR p=nullptr;
    if(FAILED(d->GetId(&p))) return {};
    QString result=QString::fromWCharArray(p);
    CoTaskMemFree(p); return result;
}
static ComPtr<IMMDeviceEnumerator> enumerator() {
    ComPtr<IMMDeviceEnumerator> e;
    CoCreateInstance(__uuidof(MMDeviceEnumerator),nullptr,CLSCTX_ALL,IID_PPV_ARGS(&e));
    return e;
}
namespace {
class DeviceNotice final:public Microsoft::WRL::RuntimeClass<
    Microsoft::WRL::RuntimeClassFlags<Microsoft::WRL::ClassicCom>,IMMNotificationClient> {
public:
    std::atomic<HWND> target=nullptr;
    HRESULT changed() {
        if(auto hwnd=target.load()) PostMessageW(hwnd,EndpointMonitor::message,0,0);
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE OnDeviceStateChanged(LPCWSTR,DWORD) override {return changed();}
    HRESULT STDMETHODCALLTYPE OnDeviceAdded(LPCWSTR) override {return changed();}
    HRESULT STDMETHODCALLTYPE OnDeviceRemoved(LPCWSTR) override {return changed();}
    HRESULT STDMETHODCALLTYPE OnDefaultDeviceChanged(EDataFlow,ERole role,LPCWSTR) override {return role==eMultimedia?changed():S_OK;}
    HRESULT STDMETHODCALLTYPE OnPropertyValueChanged(LPCWSTR,const PROPERTYKEY key) override {
        // MMDevice does not export a linkable PKEY_AudioEngine_DeviceFormat.
        static constexpr PROPERTYKEY format={{0xf19f064d,0x82c,0x4e27,{0xbc,0x73,0x68,0x82,0xa1,0xbb,0x8e,0x4c}},0};
        return IsEqualPropertyKey(key,PKEY_Device_FriendlyName) || IsEqualPropertyKey(key,format)?changed():S_OK;
    }
};
}
struct EndpointMonitor::State {
    ComThread com;
    ComPtr<IMMDeviceEnumerator> registry=enumerator();
    ComPtr<DeviceNotice> listener=Microsoft::WRL::Make<DeviceNotice>();
    bool registered=false;
};
EndpointMonitor::EndpointMonitor(void *hwnd):d(std::make_unique<State>()) {
    if(d->registry && d->listener) {
        d->listener->target=static_cast<HWND>(hwnd);
        d->registered=SUCCEEDED(d->registry->RegisterEndpointNotificationCallback(d->listener.Get()));
    }
}
EndpointMonitor::~EndpointMonitor() {
    if(d->registered) {
        d->listener->target=nullptr;
        d->registry->UnregisterEndpointNotificationCallback(d->listener.Get());
    }
}
static bool isFloat(const WAVEFORMATEX *f) {
    return f->wFormatTag==WAVE_FORMAT_IEEE_FLOAT || (f->wFormatTag==WAVE_FORMAT_EXTENSIBLE &&
        reinterpret_cast<const WAVEFORMATEXTENSIBLE*>(f)->SubFormat==KSDATAFORMAT_SUBTYPE_IEEE_FLOAT);
}
static int validBits(const WAVEFORMATEX *f) {
    if(f->wFormatTag==WAVE_FORMAT_EXTENSIBLE) {
        int v=reinterpret_cast<const WAVEFORMATEXTENSIBLE*>(f)->Samples.wValidBitsPerSample;
        if(v>0 && v<=f->wBitsPerSample) return v;
    }
    return f->wBitsPerSample;
}
List Endpoint::devices(bool capture) {
    ComThread com;
    List result;
    auto e=enumerator(); if(!e) return result;
    ComPtr<IMMDeviceCollection> items;
    ComPtr<IMMDevice> def;
    auto mode=capture?eCapture:eRender;
    e->GetDefaultAudioEndpoint(mode,eMultimedia,&def);
    auto defId=def?deviceId(def.Get()):QString();
    if(FAILED(e->EnumAudioEndpoints(mode,DEVICE_STATE_ACTIVE,&items))) return result;
    UINT n=0; items->GetCount(&n);
    for(UINT i=0;i<n;++i) {
        ComPtr<IMMDevice> device;
        if(FAILED(items->Item(i,&device))) continue;
        auto id=deviceId(device.Get());
        Map info{{"name",deviceName(device.Get())},{"id",id},{"default",id==defId}};
        ComPtr<IAudioClient> client;
        if(SUCCEEDED(device->Activate(__uuidof(IAudioClient),CLSCTX_ALL,nullptr,reinterpret_cast<void**>(client.GetAddressOf())))) {
            WAVEFORMATEX *fmt=nullptr;
            if(SUCCEEDED(client->GetMixFormat(&fmt))) {
                info["rate"]=int(fmt->nSamplesPerSec); info["bits"]=validBits(fmt);
                info["channels"]=fmt->nChannels; info["float"]=isFloat(fmt); CoTaskMemFree(fmt);
            }
        }
        if(id==defId) result.prepend(info); else result.append(info);
    }
    return result;
}

struct Endpoint::State {
    std::unique_ptr<AsioPort> asio;
    ComPtr<IAudioClock> clock;
    UINT64 clockRate=0;
    double latencyMs=0;
    ComPtr<IMMDevice> device;
    ComPtr<IAudioClient> client;
    ComPtr<IAudioRenderClient> render;
    ComPtr<IAudioCaptureClient> capture;
    QString name,problem,uid;
    WAVEFORMATEXTENSIBLE spec{};
    UINT32 capacity=0;
    HANDLE event=nullptr;
    bool exclusive=false,started=false,fp=true;
    int bytes=4,depth=32;
    uint32_t rng=96581;
    bool check(HRESULT hr) {
        if(SUCCEEDED(hr)) return true;
        problem=QString("WASAPI · 0x%1").arg(quint32(hr),8,16,QChar('0'));
        if(hr==AUDCLNT_E_UNSUPPORTED_FORMAT) problem+=" · Unsupported format";
        if(hr==AUDCLNT_E_DEVICE_IN_USE) problem+=" · Device in use";
        if(hr==AUDCLNT_E_DEVICE_INVALIDATED) problem+=" · Device removed";
        if(hr==AUDCLNT_E_EXCLUSIVE_MODE_NOT_ALLOWED) problem+=" · Exclusive mode disabled";
        return false;
    }
    bool activate() {
        client.Reset();
        return check(device->Activate(__uuidof(IAudioClient),CLSCTX_ALL,nullptr,reinterpret_cast<void**>(client.GetAddressOf())));
    }
    bool negotiate(int rate,int channels,int wantBits,int preferPcm) {
        struct Candidate { int container, bits; bool real; };
        Candidate choices[]={{32,32,true},{32,32,false},{32,24,false},{24,24,false},{16,16,false}};
        if(preferPcm>0) {
            // Prefer integers wide enough to retain every source bit.
            auto beforeFloat=std::find_if(std::begin(choices)+1,std::end(choices),[preferPcm](Candidate c){return c.bits<preferPcm;});
            std::rotate(std::begin(choices),std::begin(choices)+1,beforeFloat);
        }
        for(auto c:choices) {
            if(wantBits && c.bits!=wantBits) continue;
            auto &f=spec.Format;
            f.wFormatTag=WAVE_FORMAT_EXTENSIBLE; f.nChannels=WORD(channels); f.nSamplesPerSec=DWORD(rate);
            f.wBitsPerSample=WORD(c.container); f.nBlockAlign=f.wBitsPerSample/8*f.nChannels;
            f.nAvgBytesPerSec=f.nSamplesPerSec*f.nBlockAlign;
            f.cbSize=sizeof(spec)-sizeof(f);
            spec.Samples.wValidBitsPerSample=WORD(c.bits);
            spec.dwChannelMask=channels==8?KSAUDIO_SPEAKER_7POINT1_SURROUND:channels==6?KSAUDIO_SPEAKER_5POINT1_SURROUND:channels==1?KSAUDIO_SPEAKER_MONO:KSAUDIO_SPEAKER_STEREO;
            spec.SubFormat=c.real?KSDATAFORMAT_SUBTYPE_IEEE_FLOAT:KSDATAFORMAT_SUBTYPE_PCM;
            if(client->IsFormatSupported(AUDCLNT_SHAREMODE_EXCLUSIVE,&f,nullptr)==S_OK) return true;
            if(c.bits==c.container && channels<=2) {
                f.wFormatTag=c.real?WAVE_FORMAT_IEEE_FLOAT:WAVE_FORMAT_PCM; f.cbSize=0;
                if(client->IsFormatSupported(AUDCLNT_SHAREMODE_EXCLUSIVE,&f,nullptr)==S_OK) return true;
            }
        }
        return check(AUDCLNT_E_UNSUPPORTED_FORMAT);
    }
    bool initialize(const QString &id,int rate,int channels,bool excl,int ms,bool input,bool loopback,int bits,int preferPcm) {
        auto e=enumerator(); if(!e) return check(E_FAIL);
        if(id.isEmpty()) {
            if(!check(e->GetDefaultAudioEndpoint(input&&!loopback?eCapture:eRender,eMultimedia,&device))) return false;
        } else if(!check(e->GetDevice(id.toStdWString().c_str(),&device))) return false;
        name=deviceName(device.Get());uid=deviceId(device.Get());
        if(!activate()) return false;
        exclusive=excl && !input;
        auto &f=spec.Format;
        if(exclusive) {
            if(!negotiate(rate,channels,bits,preferPcm)) return false;
        } else {
            WAVEFORMATEX *fmt=nullptr;
            if(!check(client->GetMixFormat(&fmt))) return false;
            std::memcpy(&spec,fmt,std::min(sizeof(spec),sizeof(WAVEFORMATEX)+fmt->cbSize));
            CoTaskMemFree(fmt);
        }
        fp=isFloat(&f); bytes=f.wBitsPerSample/8; depth=validBits(&f);
        if((fp && bytes!=4) || (!fp && (bytes<2 || bytes>4 || depth<8)) || f.nChannels<1 || f.nChannels>32)
            return check(AUDCLNT_E_UNSUPPORTED_FORMAT);
        auto mode=exclusive?AUDCLNT_SHAREMODE_EXCLUSIVE:AUDCLNT_SHAREMODE_SHARED;
        DWORD flags=loopback?AUDCLNT_STREAMFLAGS_LOOPBACK:0;
        if(!exclusive) {
            event=CreateEventW(nullptr,FALSE,FALSE,nullptr);
            if(event) flags|=AUDCLNT_STREAMFLAGS_EVENTCALLBACK;
        }
        REFERENCE_TIME period=0,minPeriod=0;
        client->GetDevicePeriod(&period,&minPeriod);
        REFERENCE_TIME duration=std::max<REFERENCE_TIME>(10000LL*std::clamp(ms,10,300),2*minPeriod);
        HRESULT hr=client->Initialize(mode,flags,duration,exclusive?std::max(period,minPeriod):0,&f,nullptr);
        if(hr==AUDCLNT_E_BUFFER_SIZE_NOT_ALIGNED && exclusive) {
            if(!check(client->GetBufferSize(&capacity)) || !activate()) return false;
            duration=REFERENCE_TIME(.5+10000000.*capacity/f.nSamplesPerSec);
            hr=client->Initialize(mode,flags,duration,0,&f,nullptr);
        }
        if(!check(hr) || !check(client->GetBufferSize(&capacity))) return false;
        if(event && !check(client->SetEventHandle(event))) return false;
        REFERENCE_TIME streamLatency=0;
        if(SUCCEEDED(client->GetStreamLatency(&streamLatency)))latencyMs=streamLatency/10000.;
        if(SUCCEEDED(client->GetService(IID_PPV_ARGS(&clock))))clock->GetFrequency(&clockRate);
        if(input) return check(client->GetService(IID_PPV_ARGS(&capture)));
        return check(client->GetService(IID_PPV_ARGS(&render)));
    }
    double random() { rng=1664525u*rng+1013904223u; return rng/4294967296.; }
    void encode(BYTE *p,float value,bool dither) {
        if(!std::isfinite(value)) value=0;
        if(fp) { std::memcpy(p,&value,4); return; }
        double scale=double(1LL<<(depth-1));
        double noise=dither && value!=0 && depth<32 ? random()-random() : 0.;
        double y=std::clamp(value*scale+noise,-scale,scale-1.);
        uint32_t sample=uint32_t(int32_t(std::llround(y)))<<(bytes*8-depth);
        std::memcpy(p,&sample,bytes);
    }
    float decode(const BYTE *p) const {
        if(fp) { float v; std::memcpy(&v,p,4); return std::isfinite(v)?v:0; }
        uint32_t s=0; std::memcpy(&s,p,bytes);
        return float(int32_t(s<<(32-bytes*8))/2147483648.);
    }
    ~State() {
        if(client && started) client->Stop();
        capture.Reset();render.Reset();client.Reset();
        if(event) CloseHandle(event);
    }
};

Endpoint::Endpoint():d(std::make_unique<State>()) {}
Endpoint::~Endpoint()=default;
bool Endpoint::open(const QString &id,int rate,int channels,bool exclusive,int bufferMs,bool input,bool loopback,int bits,int firstChannel,int asioFrames,bool dither,int preferPcm) {
    d=std::make_unique<State>();
    if(id.startsWith("asio:") && !loopback){
        d->asio=std::make_unique<AsioPort>();
        bool ok=d->asio->open(id,rate,channels,input,firstChannel,asioFrames,dither);
        if(ok) {
            d->name=d->asio->name();d->depth=d->asio->bits();d->fp=d->asio->floating();d->exclusive=true;
            d->spec.Format.nSamplesPerSec=d->asio->rate();d->spec.Format.nChannels=WORD(d->asio->channels());
            d->capacity=d->asio->capacity();
        }
        return ok;
    }
    return d->initialize(id,rate,channels,exclusive,bufferMs,input,loopback,bits,preferPcm);
}
Map Endpoint::status() const {
    if(d->asio)return d->asio->status();
    Map info{{"driverLatency",d->latencyMs},{"asio",false},{"id",d->uid}};
    UINT64 position=0,stamp=0;
    if(d->clock && d->clockRate && SUCCEEDED(d->clock->GetPosition(&position,&stamp))) {
        info["clockFrames"]=qRound64(double(position)*rate()/d->clockRate);
        info["clockTimestamp"]=qint64(stamp);
    }
    return info;
}
int Endpoint::rate() const {return int(d->spec.Format.nSamplesPerSec);}
int Endpoint::channels() const {return d->spec.Format.nChannels;}
int Endpoint::bits() const {return d->depth;}
bool Endpoint::floating() const {return d->fp;}
bool Endpoint::exclusive() const {return d->exclusive;}
QString Endpoint::name() const {return d->name;}
QString Endpoint::error() const {return d->asio?d->asio->error():d->problem;}
int Endpoint::capacity() const {return int(d->capacity);}
int Endpoint::pending() {if(d->asio)return d->asio->pending(); UINT32 n=0; return d->check(d->client->GetCurrentPadding(&n))?int(n):-1; }
void Endpoint::wait(int timeoutMs) {
    if(d->asio){d->asio->wait(timeoutMs);return;}
    if(d->event) WaitForSingleObject(d->event,DWORD(timeoutMs));
    else QThread::msleep(2);
}
bool Endpoint::start() {
    if(d->asio)return d->asio->start();
    if(d->started) return true;
    return d->started=d->check(d->client->Start());
}
void Endpoint::stop(bool reset) {
    if(d->asio){d->asio->stop(reset);return;}
    if(!d->client) return;
    if(d->started) d->client->Stop();
    if(reset) d->client->Reset();
    d->started=false;
}
bool Endpoint::write(const float *pcm,int frames,int ch,bool dither) {
    if(d->asio)return d->asio->write(pcm,frames,ch);
    if(!frames) return true;
    BYTE *ptr=nullptr;
    if(!d->check(d->render->GetBuffer(frames,&ptr))) return false;
    auto count=channels();
    if(d->fp && count==ch) std::memcpy(ptr,pcm,size_t(ch)*frames*sizeof(float));
    else for(int i=0;i<frames;i++) {
        for(int c=0;c<count;++c) {
            float v=c<ch ? pcm[i*ch+c] : 0.f;
            if(count==1 && ch>1) v=.5f*(pcm[i*ch]+pcm[i*ch+1]);
            d->encode(ptr,v,dither);
            ptr+=d->bytes;
        }
    }
    return d->check(d->render->ReleaseBuffer(frames,0));
}
void packPcm(uint8_t *out,const int32_t *samples,int size,int bytes) {
    if(bytes==4) std::memcpy(out,samples,size_t(size)*4);
    else if(bytes==3) for(int i=0;i<size;++i)
        std::memcpy(out+3*i,reinterpret_cast<const uint8_t*>(samples+i)+1,3);
    else if(bytes==2) for(int i=0;i<size;++i)
        std::memcpy(out+2*i,reinterpret_cast<const uint8_t*>(samples+i)+2,2);
}
bool Endpoint::writeWords(const int32_t *pcm,int frames) {
    if(!d->exclusive || d->asio || d->fp || !d->render) return d->check(AUDCLNT_E_UNSUPPORTED_FORMAT);
    BYTE *ptr=nullptr;
    if(!d->check(d->render->GetBuffer(frames,&ptr))) return false;
    packPcm(ptr,pcm,frames*channels(),d->bytes);
    return d->check(d->render->ReleaseBuffer(frames,0));
}
int Endpoint::capture(Samples &block,bool *discontinuous) {
    if(discontinuous)*discontinuous=false;
    if(d->asio)return d->asio->capture(block);
    UINT32 n=0;
    if(!d->check(d->capture->GetNextPacketSize(&n))) return -1;
    if(!n) return 0;
    BYTE *src=nullptr; DWORD flags=0;
    if(!d->check(d->capture->GetBuffer(&src,&n,&flags,nullptr,nullptr))) return -1;
    if(discontinuous)*discontinuous=(flags&AUDCLNT_BUFFERFLAGS_DATA_DISCONTINUITY)!=0;
    block.resize(size_t(n)*2);
    if((flags&AUDCLNT_BUFFERFLAGS_SILENT) || !src) std::fill(block.begin(),block.end(),0.f);
    else for(UINT32 i=0;i<n;i++) {
        block[i*2]=d->decode(src);
        block[i*2+1]=channels()>1 ? d->decode(src+d->bytes) : block[i*2];
        src+=d->spec.Format.nBlockAlign;
    }
    return d->check(d->capture->ReleaseBuffer(n)) ? int(n) : -1;
}
}

#include "Dsd.h"
#include "Spectral.h"
#include <bit>

namespace audio {
namespace {
constexpr int stageRate=352800,half=128;
Samples lowpass(int taps,double cutoff) {
    Samples coefficients(taps);
    double sum=0.;
    for(int i=0;i<taps;++i) {
        double t=tau*i/(taps-1),x=tau*cutoff*(i-(taps-1)*.5);
        double window=.35875-.48829*std::cos(t)+.14128*std::cos(2*t)-.01168*std::cos(3*t);
        double value=window*(x==0.?1.:std::sin(x)/x);
        coefficients[i]=float(value);sum+=value;
    }
    for(float &v:coefficients)v=float(v/sum);
    return coefficients;
}
// Pre-sum a linear-phase FIR for every possible byte value. A DSD512 frame
// needs 128 table accesses instead of 1024 individual multiply-add operations.
struct Decimator {
    int stride;
    std::vector<std::array<float,256>> table;
    explicit Decimator(int bytes):stride(bytes),table(16*bytes) {
        const auto taps=lowpass(128*bytes,.5/(8*bytes));
        for(int j=0;j<16*stride;++j)for(int b=0;b<256;++b) {
            double x=0.;
            for(int k=0;k<8;++k)x+=((b&(128>>k))?1.:-1.)*taps[j*8+k];
            table[j][b]=float(x);
        }
    }
    template<int bytes> void unpack(const uint8_t *p,int ch,float *out,int n) const {
        for(int i=0;i<n;++i,p+=bytes*ch) {
            float a=0,b=0,c=0,d=0;
            for(int j=0;j<16*bytes;j+=4) {
                a+=table[j][p[j*ch]];
                b+=table[j+1][p[(j+1)*ch]];
                c+=table[j+2][p[(j+2)*ch]];
                d+=table[j+3][p[(j+3)*ch]];
            }
            out[i]=(a+b)+(c+d);
        }
    }
    void convert(const uint8_t *p,int ch,float *out,int n) const {
        switch(stride) {
        case 1:unpack<1>(p,ch,out,n);break;
        case 2:unpack<2>(p,ch,out,n);break;
        case 4:unpack<4>(p,ch,out,n);break;
        case 8:unpack<8>(p,ch,out,n);break;
        }
    }
};
const Decimator &kernel(int bytes) {
    static const std::array<Decimator,4> filters{Decimator(1),Decimator(2),Decimator(4),Decimator(8)};
    return filters[std::countr_zero(unsigned(bytes))];
}
}
struct DsdPcm::State {
    DsdStream stream;
    const Decimator *filter=nullptr;
    int pcm=0,ch=0,hop=0,factor=0,hist=0;
    qint64 pos=0,end=0;
    Samples lp,stage;
    std::vector<uint8_t> raw;
    QString problem;
    bool open(const Map &track,Interrupt stop) {
        if(!stream.open(track,std::move(stop)))return false;
        auto spec=stream.spec();
        ch=spec.channels;hop=spec.bitRate/(8*stageRate);
        filter=&kernel(hop);
        pcm=dsdPcmRate(track);factor=stageRate/pcm;
        end=qRound64(double(spec.bitCount)*pcm/spec.bitRate);
        auto hz=std::min(bounded(track,"dsdLowpass",40000.,30000.,70000.),pcm*.38);
        lp=lowpass(2*half+1,hz/stageRate);
        const float gain=float(amp(bounded(track,"dsdGain",0.,-6.,6.)));
        for(auto &v:lp)v*=gain;
        return seek(0);
    }
    bool seek(qint64 frame) {
        if(frame<0 || frame>end){problem="DSD · seek";return false;}
        problem.clear();
        pos=frame;
        // Include both halves of both FIR kernels at every random access.
        auto first=(frame*factor-half-8)*hop;
        hist=int(std::max<qint64>(0,-first));
        raw.assign(hist*ch,0x69);
        return stream.seek(std::max<qint64>(0,first));
    }
    int read(float *out,int count) {
        count=int(std::min<qint64>({count,end-pos,8192}));
        if(count<=0 || !filter || !problem.isEmpty())return 0;
        const int samples=count*factor+2*half;
        const int needed=(samples+15)*hop;
        raw.resize(size_t(needed)*ch);
        auto received=stream.read(raw.data()+hist*ch,needed-hist);
        if(received+hist<needed) {
            if(!stream.error().isEmpty())return 0;
            std::fill(raw.begin()+(hist+received)*ch,raw.end(),uint8_t(0x69));
        }
        stage.resize(samples);
        for(int c=0;c<ch;++c) {
            filter->convert(raw.data()+c,ch,stage.data(),samples);
            for(int j=0;j<count;++j)
                out[j*ch+c]=dotSamples(stage.data()+j*factor,lp.data(),2*half+1);
        }
        hist=needed-count*factor*hop;
        std::memmove(raw.data(),raw.data()+count*factor*hop*ch,hist*ch);
        pos+=count;
        return count;
    }
};
DsdPcm::DsdPcm():d(std::make_unique<State>()){}
DsdPcm::~DsdPcm()=default;
bool DsdPcm::open(const Map &t,Interrupt stop) {
    d=std::make_unique<State>();
    return d->open(t,std::move(stop));
}
int DsdPcm::rate()const{return d->pcm;}
int DsdPcm::channels()const{return d->ch;}
qint64 DsdPcm::frames()const{return d->end;}
bool DsdPcm::seek(qint64 frame){return d->seek(frame);}
int DsdPcm::read(float *dst,int n){return d->read(dst,n);}
QString DsdPcm::error()const{return d->problem.isEmpty()?d->stream.error():d->problem;}

bool canPassDsd(const Map &prefs,int mode) {
    const auto device=str(prefs,"device");
    if(device.isEmpty())return false;
    if(mode==1)return !device.startsWith("asio:") && flag(prefs,"exclusive");
    return mode==2 && device.startsWith("asio:");
}
// DoP standard 1.1. The first DSD bit goes in the high payload bit.
// Output is signed left-justified PCM for packPcm, never a float sample.
void packDop(int32_t *dst,const uint8_t *src,int frames,int ch,bool &alternate,bool mute) {
    for(int j=0;j<frames;++j,src+=2*ch) {
        uint32_t marker=alternate?0xFA000000u:0x05000000u;
        alternate=!alternate;
        for(int c=0;c<ch;++c) {
            const auto payload=mute?0x00696900u:(uint32_t(src[c])<<16)|(uint32_t(src[c+ch])<<8);
            *dst++=std::bit_cast<int32_t>(marker|payload);
        }
    }
}
}

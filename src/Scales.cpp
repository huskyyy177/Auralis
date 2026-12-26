#include "Analysis.h"
#include <array>
#include <complex>
#include <numeric>

namespace audio {
namespace {
// Each octave uses the highest decimation factor that keeps its center
// frequencies below 0.19 cycles/sample. A 47-tap symmetric half-band filter
// runs before every factor-of-two reduction. Buffer indices reference the
// center of each filter, so all levels share the source's time origin.
struct Pair {float l=0,r=0;};
constexpr int half=23;
using HalfWeights=std::array<float,12>;
HalfWeights halfWeights() {
    HalfWeights w{};
    double sum=0;
    for(int i=1;i<=half;i+=2) {
        double x=double(i)/(half+1);
        w[i/2]=float(std::sin(.5*pi*i)/(pi*i)*(.42+.5*std::cos(pi*x)+.08*std::cos(2*pi*x)));
        sum+=w[i/2];
    }
    for(float &x:w)x/=float(sum*4.);
    return w;
}
struct Atom {
    int row,radius;
    bool wavelet;
    std::vector<Complex> weights;
    Atom(int y,double cycles,bool morlet):row(y),wavelet(morlet) {
        const double q=1./std::expm1(std::log(2.)/ScaleImages::bins);
        const double sigma=6./(tau*cycles);
        radius=std::max(2,int(std::ceil(morlet?4.*sigma:q/(2.*cycles))));
        weights.resize(radius+1);
        double scale=0,correction=morlet?std::exp(-18.):0.;
        for(int i=0;i<=radius;++i) {
            double wx=morlet?std::exp(-.5*i*i/(sigma*sigma)):.5+.5*std::cos(pi*i/radius);
            double phase=tau*cycles*i;
            weights[i]=Complex(float(wx*(std::cos(phase)-correction)),float(-wx*std::sin(phase)));
            scale+=i?2*wx:wx;
        }
        for(auto &v:weights)v*=float(2./scale);
    }
    quint16 read(const Pair *p) const {
        float a=p->l*weights[0].real(),b=0,c=p->r*weights[0].real(),d=0;
        for(int k=1;k<=radius;++k) {
            auto re=weights[k].real(),im=weights[k].imag();
            a+=(p[k].l+p[-k].l)*re;
            b+=(p[k].l-p[-k].l)*im;
            c+=(p[k].r+p[-k].r)*re;
            d+=(p[k].r-p[-k].r)*im;
        }
        double power=.5*(double(a)*a+double(b)*b+double(c)*c+double(d)*d);
        return quint16(std::clamp(qRound((10*std::log10(std::max(power,1.e-15))+144.)*65535./144.),0,65535));
    }
};
struct Octave {
    std::vector<Atom> filters;
    std::vector<Pair> input;
    qint64 length=0,origin=0,next=0;
    int cursor=0,span=half;
    void prepare(qint64 count) {
        length=count;
        for(const auto &atom:filters)span=std::max(span,atom.radius);
        origin=-span;
        input.reserve(8192+2*span);
        input.resize(span);
    }
    void consume(const HalfWeights &coeff,ScaleImages &images,Octave *below,bool finish) {
        qint64 available=origin+qint64(input.size());
        if(finish) input.resize(input.size()+span+1);
        int cols=images.cqt.width();
        while(cursor<cols) {
            qint64 at=std::min(length-1,qint64((cursor+.5)*length/cols));
            if(at>=available || (!finish && at+span>=available))break;
            auto center=input.data()+at-origin;
            for(const auto &atom:filters) {
                auto &sheet=atom.wavelet?images.morlet:images.cqt;
                reinterpret_cast<quint16*>(sheet.scanLine(atom.row))[cursor]=atom.read(center);
            }
            ++cursor;
        }
        if(below) {
            qint64 stop=std::min(length,finish?available:available-half);
            while(next<stop) {
                const auto *p=input.data()+next-origin;
                Pair value{p->l*.5f,p->r*.5f};
                for(int k=1;k<=half;k+=2) {
                    value.l+=coeff[k/2]*(p[-k].l+p[k].l);
                    value.r+=coeff[k/2]*(p[-k].r+p[k].r);
                }
                below->input.push_back(value);
                next+=2;
            }
        }
        if(finish)return;
        // At most twice the longest kernel radius remains between chunks.
        auto retain=std::max<qint64>(origin,available-2*span-1);
        if(retain>origin) {
            input.erase(input.begin(),input.begin()+(retain-origin));
            origin=retain;
        }
    }
};
constexpr quint32 version=2;
QByteArray prefix(const Map &track,int rate,qint64 count,int channel) {
    QByteArray data;
    QDataStream out(&data,QIODevice::WriteOnly);
    out<<version<<str(track,"path")<<number(track,"offset")<<number(track,"stamp")
        <<number(track,"bytes")<<rate<<count<<channel;
    if(integer(track,"dsdRate"))out<<integer(track,"dsdLowpass")<<number(track,"dsdGain")<<integer(track,"sacdTrack")<<integer(track,"sacdArea");
    if(isTone(track))out<<serial(track.value("generator").toMap());
    return data;
}
}

ScalePtr makeScales(const Map &track,int rate,qint64 frames,int mode,const QString &cache,const JobPtr &job) {
    auto result=std::make_shared<ScaleImages>();
    if(frames<=0 || rate<8000) {result->error="Invalid sample count";return result;}
    double upper=std::min(20000.,rate*.43);
    int rows=1+int(std::floor(ScaleImages::bins*std::log2(upper/ScaleImages::base)));
    int cols=std::clamp(int(std::min(3072.,std::ceil(frames*50./rate))),1,3072);
    result->cqt=QImage(cols,rows,QImage::Format_Grayscale16);
    result->morlet=QImage(cols,rows,QImage::Format_Grayscale16);
    result->cqt.fill(0);result->morlet.fill(0);
    auto metadata=prefix(track,rate,frames,mode);
    if(!cache.isEmpty()) {
        QFile f(cache);
        if(f.open(QIODevice::ReadOnly) && f.size()<8388608) {
            auto block=unpack(f.readAll());
            if(block.startsWith(metadata) && block.size()==metadata.size()+cols*rows*4) {
                auto *p=block.constData()+metadata.size();
                for(auto *sheet:{&result->cqt,&result->morlet})for(int j=0;j<rows;j++,p+=2*cols)
                    std::memcpy(sheet->scanLine(j),p,2*cols);
                job->percent=100;
                return result;
            }
        }
    }
    Reader r;
    int channels=std::clamp(integer(track,"channels",2),2,8);
    if(!r.open(track,0,0.,[job]{return job->stop();},channels)){result->error=r.error();return result;}
    std::vector<Octave> levels;
    for(int y=0;y<rows;++y) {
        double f=ScaleImages::base*std::exp2(y/double(ScaleImages::bins));
        int level=0;
        while(f*(1<<(level+1))<=rate*.19 && level<15)++level;
        if(level>=int(levels.size()))levels.resize(level+1);
        double cycles=(1<<level)*f/rate;
        for(bool wavelet:{false,true})levels[level].filters.emplace_back(rows-1-y,cycles,wavelet);
    }
    qint64 count=frames;
    for(auto &bank:levels){bank.prepare(count);count=(count+1)/2;}
    const auto coeff=halfWeights();
    Samples samples(8192*channels);
    for(qint64 done=0;done<frames && !job->checkpoint();) {
        int n=r.read(samples.data(),int(std::min<qint64>(8192,frames-done)));
        if(!n){result->error=r.error().isEmpty()?"Unexpected end of stream":r.error();return result;}
        auto &buf=levels[0].input;
        for(int i=0;i<n;++i) {
            float l=samples[i*channels],right=samples[i*channels+1];
            if(mode)l=right=float(sampleChannel(l,right,mode));
            buf.push_back({l,right});
        }
        done+=n;
        for(size_t j=0;j<levels.size();++j)
            levels[j].consume(coeff,*result,j+1<levels.size()?&levels[j+1]:nullptr,done==frames);
        job->percent=int(done*99/frames);
    }
    if(!job->stop() && !cache.isEmpty()) {
        metadata.reserve(metadata.size()+cols*rows*4);
        for(auto *sheet:{&result->cqt,&result->morlet}) for(int j=0;j<rows;++j)
            metadata.append(reinterpret_cast<const char*>(sheet->constScanLine(j)),2*cols);
        auto zipped=compressCache(metadata);
        if(!zipped.isEmpty())writeBytes(cache,zipped);
    }
    job->percent=100;
    return result;
}
}

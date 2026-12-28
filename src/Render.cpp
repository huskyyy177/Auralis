#include "Dsp.h"
#include "Alignment.h"
#include "Acoustics.h"
#include "Encoder.h"
#include "Dsd.h"
#include <SoundTouch.h>

namespace audio {
namespace {
bool waveHeader(QSaveFile &out,int rate,int width,quint32 bytes,int ch=2) {
    QDataStream s(&out);
    s.setByteOrder(QDataStream::LittleEndian);
    s.writeRawData("RIFF",4);s<<quint32(36+bytes);
    s.writeRawData("WAVEfmt ",8);s<<quint32(16)<<quint16(width==4?3:1)<<quint16(ch)
        <<quint32(rate)<<quint32(rate*ch*width)<<quint16(ch*width)<<quint16(width*8);
    s.writeRawData("data",4);s<<bytes;
    return s.status()==QDataStream::Ok;
}
}
bool floatWave(const QString &path,int rate,int channels,const Samples &samples) {
    if(samples.empty() || (channels!=1 && channels!=2) || samples.size()%channels ||
       samples.size()>(4294967295ULL-36)/4 || rate<=0)return false;
    const auto bytes=quint32(samples.size()*sizeof(float));
    QSaveFile out(path);
    return out.open(QIODevice::WriteOnly) && waveHeader(out,rate,4,bytes,channels)
        && out.write(reinterpret_cast<const char*>(samples.data()),bytes)==bytes && out.commit();
}
RenderResult renderComparison(const Map &a,const Map &b,const Map &result,const QString &branch,
                             const QString &path,const JobPtr &job) {
    try {
        const auto frames=result.value("comparedFrames").toLongLong();
        const int rate=integer(result,"rate");
        if(frames<=0 || rate<8000 || rate>192000 || isLive(a) || isLive(b))return {"No measured overlap"};
        if(frames>(4294967295LL-36)/8)return {"RIFF > 4 GiB"};
        for(const auto &track:{a,b})if(isFile(track) && QFileInfo(str(track,"path"))==QFileInfo(path))
            return {"Choose a destination different from the comparison inputs"};
        AlignedPair pair(result,number(result,"begin"),number(result,"gainA"),number(result,"gainB"));
        if(!pair.open(a,b,[job]{return job->stop();}))return {pair.error().isEmpty()?QString("Cannot open A/B"):pair.error()};
        QSaveFile out(path);
        if(!out.open(QIODevice::WriteOnly) || !waveHeader(out,rate,4,quint32(frames*8)))return {out.errorString()};
        Samples x(8192),y(8192),delta(8192);
        const auto &pcm=branch=="alignedA"?x:branch=="alignedB"?y:delta;
        qint64 done=0;
        while(done<frames && !job->checkpoint()) {
            const auto need=int(std::min<qint64>(4096,frames-done));
            const auto got=pair.read(x.data(),y.data(),delta.data(),need);
            if(got!=need)return {"Input changed or ended before the measured overlap"};
            if(out.write(reinterpret_cast<const char*>(pcm.data()),8*got)!=8*got)return {out.errorString()};
            done+=got;job->percent=int(done*99/frames);
        }
        if(job->stop())return {"Cancelled"};
        if(!pair.error().isEmpty())return {pair.error()};
        if(!out.commit())return {out.errorString()};
        return {{},done};
    } catch(const std::exception &e) {return {QString::fromUtf8(e.what())};}
}

RenderResult renderAudio(const Map &t,const QString &path,double begin,double end,const Map &config,
                         int rate,int bits,bool dither,const JobPtr &job) {
    RenderResult result;
    Reader src;
    if(isLive(t) || (isFile(t) && QFileInfo(path)==QFileInfo(str(t,"path")))) return {"Choose another output file"};
    const auto name=str(config,"audioCodec","wav");
    if(Encoder::extension(name)!=QFileInfo(path).suffix().toLower())return {"Mismatched output extension"};
    Map track=t;
    if(config.contains("dsdPcmRate"))setDsdOptions(track,config);
    rate=Encoder::rateFor(name,rate?rate:safeRate(track));
    track["resampler"]=integer(config,"resampler",1);
    track["cutoff"]=number(config,"cutoff",.955);
    if(!src.open(track,rate,begin,[job]{return job->stop();})) return {src.error()};
    rate=src.rate();
    int width=bits==16?2:bits==24?3:4;
    bool fp=width==4;
    bool boundedEnd=end>begin && end<number(t,"duration")-1.e-6;
    qint64 maxFrames=boundedEnd?qRound64((end-begin)*rate):std::numeric_limits<qint64>::max();
    const double speed=bounded(config,"speed",1.,.5,2.),pitch=bounded(config,"pitch",0.,-12.,12.);
    Dsp dsp(config,rate,2,true);
    int toSkip=dsp.latency(),toFlush=toSkip;
    if(!dsp.error().isEmpty()) return {dsp.error()};
    std::unique_ptr<soundtouch::SoundTouch> stretch;
    if(speed!=1. || pitch!=0.) {
        stretch=std::make_unique<soundtouch::SoundTouch>();
        stretch->setChannels(2); stretch->setSampleRate(rate);
        stretch->setTempo(speed); stretch->setPitchSemiTones(pitch);
    }
    QSaveFile out(path);
    if(!out.open(QIODevice::WriteOnly)) return {out.errorString()};
    auto header=[&](quint32 bytes){return waveHeader(out,rate,width,bytes);};
    std::unique_ptr<Encoder> encoder;
    if(name=="wav") {
        if(!header(0)) return {out.errorString()};
    } else {
        encoder=std::make_unique<Encoder>();
        if(!encoder->open(out,name,t,rate,bits,integer(config,"audioKbps",192),dither))return {encoder->error()};
    }
    QByteArray bytes(8192*2*width,Qt::Uninitialized);
    Samples buffer(16384),processed(16384);
    uint32_t rng=621239;
    auto random=[&](){rng=rng*1664525u+1013904223u; return rng/4294967296.;};
    qint64 automationFrame=0;
    auto write=[&](float *pcm,int n) {
        if(!encoder && out.pos()+qint64(n)*2*width>4294967295LL) { result.error="RIFF > 4 GiB"; return false; }
        dsp.process(pcm,n,begin+automationFrame*speed/rate,speed);
        if(!automationFrame)toSkip=toFlush=dsp.latency();
        automationFrame+=n;
        if(!dsp.error().isEmpty()) {result.error=dsp.error();return false;}
        const int discard=std::min(toSkip,n);
        n-=discard;pcm+=discard*2;toSkip-=discard;
        if(!n)return true;
        if(encoder) {
            if(!encoder->append(pcm,n)) {result.error=encoder->error();return false;}
            result.frames+=n;
            return true;
        }
        bytes.resize(n*2*width);
        if(fp) std::memcpy(bytes.data(),pcm,bytes.size());
        else for(int i=0;i<2*n;++i) {
            double scale=double(1<<(8*width-1));
            double sample=pcm[i]*scale+(dither && pcm[i]!=0 ? random()-random() : 0.);
            int32_t value=int32_t(std::round(std::clamp(sample,-scale,scale-1.)));
            std::memcpy(bytes.data()+i*width,&value,width);
        }
        if(out.write(bytes)!=bytes.size()) { result.error=out.errorString(); return false; }
        result.frames+=n;
        return true;
    };
    qint64 done=0;
    while(!job->checkpoint()) {
        int n=src.read(buffer.data(),int(std::min<qint64>(8192,maxFrames-done)));
        if(stretch) {
            if(n) stretch->putSamples(buffer.data(),n); else stretch->flush();
            while(int got=stretch->receiveSamples(processed.data(),8192))
                if(!write(processed.data(),got)) return result;
        } else if(n && !write(buffer.data(),n)) return result;
        if(!n) break;
        done+=n;
        job->percent=int(std::clamp(99.*done/std::max(1.,rate*(end>begin?end-begin:number(t,"duration")-begin)),0.,99.));
    }
    while(toFlush>0 && !job->checkpoint()) {
        int n=std::min(8192,toFlush);
        std::fill_n(processed.data(),n*2,0.f);
        if(!write(processed.data(),n))return result;
        toFlush-=n;
    }
    if(job->stop()) return {"Cancelled"};
    if(!src.error().isEmpty()) return {src.error()};
    if(!result.frames) return {"No samples"};
    if(encoder) {
        if(!encoder->finish())return {encoder->error()};
        encoder.reset();
    } else if(!out.seek(0) || !header(quint32(result.frames*2*width)))return {out.errorString()};
    if(job->stop())return {"Cancelled"};
    if(!out.commit())return {out.errorString()};
    job->percent=100;
    return result;
}
}

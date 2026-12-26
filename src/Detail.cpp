#include "Studio.h"
#include <QtConcurrent>
namespace audio {
namespace {
constexpr int maxFrames=3*1024*1024;
constexpr int height=1200;
// More overlap makes short transients legible on a magnified timeline.
// The budget bounds work even when the user selects a 65536-point FFT.
double strideFor(int n,int hop,double frames) {
    const int budget=std::clamp(14000000/n,192,2000);
    return std::max({1.,std::min<double>(hop,n/32.),frames/budget});
}
}
DetailPtr resolveSpectrum(const Map &track,const Map &options,int rate,qint64 total,double begin,double length,const JobPtr &job) {
    const int n=fftSize(integer(options,"analysisFft",4096));
    const int hop=n/std::clamp(integer(options,"overlap",4),1,8);
    const int channel=integer(options,"channel");
    qint64 from=std::clamp<qint64>(qRound64(begin*rate),0,total);
    qint64 to=std::clamp<qint64>(qRound64((begin+length)*rate),from,total);
    if(to<=from || to-from>maxFrames || job->stop())return {};
    qint64 border=std::min<qint64>((maxFrames-(to-from))/2,(to-from)/6);
    from=std::max<qint64>(0,from-border);to=std::min(total,to+border);
    auto origin=std::max<qint64>(0,from-n/2);
    auto last=std::min(total,to+n/2);
    const int channels=std::clamp(integer(track,"channels",2),2,8);
    auto d=std::make_shared<SpectralDetail>();
    d->begin=double(from)/rate;d->end=double(to)/rate;
    d->sampleStart=double(origin)/rate;d->samples.rate=rate;
    auto &audio=d->samples.pcm;
    audio.resize(size_t(last-origin)*2);
    Reader reader;
    if(!reader.open(track,rate,d->sampleStart,[job]{return job->stop();},channels))return {};
    Samples scratch(8192*channels);
    auto available=int(last-origin);
    for(int pos=0;pos<available;) {
        if(job->stop())return {};
        int amount=std::min(8192,available-pos);
        auto *dst=audio.data()+pos*2;
        auto read=reader.read(channels==2?dst:scratch.data(),amount);
        if(channels>2)for(int k=0;k<read;++k) {
            dst[2*k]=scratch[k*channels];dst[2*k+1]=scratch[k*channels+1];
        }
        pos+=read;
        if(read<amount){available=pos;audio.resize(size_t(available)*2);break;}
    }
    if(job->stop() || !available || !reader.error().isEmpty())return {};
    const int cols=std::clamp(int(std::ceil((to-from)/strideFor(n,hop,double(to-from)))),2,2048);
    d->step=(d->end-d->begin)/cols;
    d->heat=QImage(cols,height,QImage::Format_Grayscale16);
    if(d->heat.isNull())return {};
    Spectrum fft(n,integer(options,"analysisWindow"));
    Samples window(2*n),mag(n/2+1),indices(height);
    for(int i=0;i<height;++i) indices[i]=float(40.*std::expm1(std::log1p(rate/80.)*i/(height-1))*n/rate);
    for(int x=0;x<cols;++x) {
        if(job->stop())return {};
        const int center=int(from-origin+qRound((x+.5)*(to-from)/cols));
        const int start=center-n/2;
        const auto first=std::max(start,0),end=std::min(available,start+n);
        if(end<=first)return {};
        auto *src=audio.data()+first*2;
        if(start<0 || start+n>available) {
            std::fill(window.begin(),window.end(),0.f);
            std::copy_n(src,(end-first)*2,window.data()+(first-start)*2);
            src=window.data();
        }
        if(channel==0) {
            fft.measure(src,2);mag=fft.values;fft.measure(src+1,2);
            for(size_t k=0;k<mag.size();++k)mag[k]=std::sqrt(.5f*(mag[k]*mag[k]+fft.values[k]*fft.values[k]));
        } else {
            fft.measureStereo(src,channel);mag=fft.values;
        }
        int previous=0;
        for(int y=0;y<height;++y) {
            const auto bin=std::clamp(indices[y],0.f,n*.5f);
            int a=int(bin),b=std::min(a+1,n/2);
            auto magnitude=std::lerp(mag[a],mag[b],bin-a);
            if(a>previous+1)magnitude=std::max(magnitude,*std::max_element(mag.begin()+previous+1,mag.begin()+a+1));
            auto *line=reinterpret_cast<quint16*>(d->heat.scanLine(height-1-y));
            line[x]=quint16(std::clamp(qRound((db(magnitude)+144.)*(65535./144.)),0,65535));
            previous=a;
        }
    }
    return d;
}
void Studio::refine(double from,double length) {
    if(detailJob)detailJob->cancelled=true;
    if(!full || !std::isfinite(from) || !std::isfinite(length) || length<=0 || length*full->rate>maxFrames) {
        if(detail){detail.reset();emit detailChanged();emit zoomChanged();}
        return;
    }
    if(detail && detail->covers(from,from+length) && detail->step*full->rate<=
         1.45*strideFor(full->n,full->hop,length*full->rate))return;
    if(zoomJob)zoomJob->cancelled=true;
    auto job=detailJob=std::make_shared<Job>();
    auto *future=new QFutureWatcher<DetailPtr>(this);
    auto report=full;
    connect(future,&QFutureWatcher<DetailPtr>::finished,this,[this,future,job,report]{
        future->deleteLater();
        if(job->stop() || report!=full || detailJob!=job)return;
        detail=future->result();
        emit detailChanged();emit zoomChanged();
    });
    future->setFuture(QtConcurrent::run(&workers,[t=m_current,options=report->options,rate=report->rate,total=report->frames,from,length,job]{
        try{return resolveSpectrum(t,options,rate,total,from,length,job);}
        catch(const std::exception &e){qWarning()<<"Spectrum detail:"<<e.what();return DetailPtr{};}
    }));
}
}
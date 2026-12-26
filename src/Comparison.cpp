#include "Analysis.h"
#include <numeric>

namespace audio {
double binomialTail(int correct,int total) {
    if(total<=0 || correct<=0) return 1.;
    if(correct>total) return 0.;
    // An exact one-sided binomial test, accumulated in the log domain.
    long double p=0;
    for(int k=correct;k<=total;++k)
        p+=std::exp(std::lgamma(total+1.)-std::lgamma(k+1.)-std::lgamma(total-k+1.)-total*std::log(2.));
    return std::clamp(double(p),0.,1.);
}
namespace {
Samples strongest(const Clip &c) {
    Samples mid(c.frames()),side(c.frames());
    double l=0,r=0;
    for(int i=0;i<c.frames();i++) {
        mid[i]=.5f*(c.pcm[2*i]+c.pcm[2*i+1]); side[i]=.5f*(c.pcm[2*i]-c.pcm[2*i+1]);
        l+=mid[i]*mid[i];r+=side[i]*side[i];
    }
    return r>l*4?std::move(side):std::move(mid);
}
double lufs(const Clip &c) {
    Loudness m(c.rate,2,false,true);
    m.add(c.pcm.data(),c.frames());
    return m.integrated();
}
}

DiffPtr compareTracks(const Map &a,const Map &b,const Map &opt,const JobPtr &job) {
    auto d=std::make_shared<Difference>();
    if(a.isEmpty() || b.isEmpty() || isLive(a) || isLive(b)) { d->error="Two seekable tracks required";return d; }
    int hz=std::min(192000,std::max(safeRate(a),safeRate(b)));
    const bool automatic=flag(opt,"auto",true),match=flag(opt,"match",true);
    auto cancelled=[job](){return job->stop();};
    double seconds=std::min({number(a,"duration"),number(b,"duration"),std::min(14.,1000000./hz)});
    double start=bounded(opt,"anchor",0.,0.,std::max(0.,std::min(number(a,"duration"),number(b,"duration"))-seconds));
    double delay=bounded(opt,"offset",0.,-20.,20.),score=0.;
    double loudA=number(opt,"lufsA",-180.),loudB=number(opt,"lufsB",-180.);
    bool regional=loudA<=-160 || loudB<=-160;
    if(automatic || (match && regional)) {
        auto x=excerpt(a,hz,start,seconds,cancelled),y=excerpt(b,hz,start,seconds,cancelled);
        if(cancelled()) {d->error="Cancelled";return d;}
        if(!x.frames() || !y.frames()) {d->error="No overlap"; return d;}
        if(automatic) {
            int lag=0;
            score=correlateLag(strongest(x),strongest(y),std::min({x.frames()/2,y.frames()/2,hz*3}),lag);
            delay=std::abs(score)>.1?double(lag)/hz:0;
        }
        if(match && regional) { loudA=lufs(x);loudB=lufs(y); }
    }
    const bool canMatch=match && loudA>-160 && loudB>-160;
    double gainA=canMatch?std::clamp(loudB-loudA,-48.,0.):0.;
    double gainB=canMatch?std::clamp(loudA-loudB,-48.,0.):0.;
    float leftGain=float(amp(gainA)),rightGain=float(amp(gainB));
    const double begin=std::max(0.,-delay),stop=std::min(number(a,"duration"),number(b,"duration")-delay);
    if(stop<=begin) {d->error="No overlap";return d;}
    Reader ra,rb;
    if(!ra.open(a,hz,begin,cancelled) || !rb.open(b,hz,begin+delay,cancelled)) {d->error=ra.error()+rb.error();return d;}
    job->percent=10;
    constexpr int n=4096,rows=320,width=1536;
    qint64 frames=0,target=std::max<qint64>(1,qRound64((stop-begin)*hz)),stride=std::max<qint64>(1,(target+16383)/16384);
    int cols=int(std::clamp<qint64>((target+n-1)/n,1,width));
    d->heat=QImage(cols,rows,QImage::Format_Grayscale8);d->heat.fill(0);
    Samples x(n*2),y(n*2),diff(n*2),temp(n/2+1);
    Spectrum fft(n,0);
    std::vector<double> va(n/2+1),vb(n/2+1);
    double xx=0,yy=0,xy=0,dd=0,peak=0,maxA=0,maxB=0;
    int blocks=0;
    std::vector<int> map(n/2+1);
    for(int k=0;k<=n/2;++k) map[k]=std::clamp(rows-1-qRound((rows-1)*std::log1p(double(k)*hz/(n*40.))/std::log1p(hz/80.)),0,rows-1);
    auto compute=[&](const Samples &v,std::vector<double> &sum){
        fft.measure(v.data(),2);
        temp=fft.values;
        fft.measure(v.data()+1,2);
        for(int k=0;k<=n/2;++k) {
            double e=.5*(temp[k]*temp[k]+fft.values[k]*fft.values[k]);
            if(!sum.empty()) sum[k]+=e;
            temp[k]=float(std::sqrt(e));
        }
    };
    while(frames<target && !job->checkpoint()) {
        int ask=int(std::min<qint64>(n,target-frames));
        int got=std::min(ra.read(x.data(),ask),rb.read(y.data(),ask));
        if(!got) break;
        std::fill(x.begin()+2*got,x.end(),0.f);std::fill(y.begin()+2*got,y.end(),0.f);
        for(int i=0;i<got*2;++i) {
            x[i]*=leftGain;y[i]*=rightGain;
            double X=x[i],Y=y[i],D=X-Y;
            xx+=X*X;yy+=Y*Y;xy+=X*Y;dd+=D*D;
            peak=std::max(peak,std::abs(D));maxA=std::max(maxA,std::abs(X));maxB=std::max(maxB,std::abs(Y));
            x[i]=float(X);y[i]=float(Y);diff[i]=float(D);
        }
        std::fill(diff.begin()+2*got,diff.end(),0.f);
        for(int i=0;i<got;++i) {
            if((frames+i)%stride==0) {d->a.emplace_back(); d->b.emplace_back();d->delta.emplace_back();}
            d->a.back().add(x[i*2],x[i*2+1]); d->b.back().add(y[i*2],y[i*2+1]); d->delta.back().add(diff[2*i],diff[2*i+1]);
        }
        compute(x,va);compute(y,vb);
        std::vector<double> empty;
        compute(diff,empty);
        int col=int(std::min<qint64>(cols-1,frames*cols/target));
        int prev=rows-1,prevVal=0;
        for(int k=0;k<=n/2;++k) {
            int row=map[k];
            auto value=std::clamp(qRound((db(temp[k])+144.)*255./144.),0,255);
            for(int j=row+1;j<prev;j++) {
                auto *r=d->heat.scanLine(j);
                r[col]=std::max(r[col],uchar(value+(prevVal-value)*double(j-row)/(prev-row)));
            }
            auto *r=d->heat.scanLine(row); r[col]=std::max(r[col],uchar(value));
            prev=row;prevVal=value;
        }
        frames+=got;++blocks;job->percent=10+int(89*frames/target);
    }
    if(cancelled()) {d->error="Cancelled";return d;}
    if(!frames || !ra.error().isEmpty() || !rb.error().isEmpty()) {d->error=frames?ra.error()+rb.error():"No data";return d;}
    for(int i=0;i<=n/2;++i) {
        d->freqA.push_back(db(std::sqrt(va[i]/blocks)));
        d->freqB.push_back(db(std::sqrt(vb[i]/blocks)));
    }
    d->begin=begin;d->duration=double(frames)/hz;
    d->results={{"rate",hz},{"duration",d->duration},{"begin",begin},{"offset",delay},{"offsetSamples",qRound64(delay*hz)},
        {"alignment",score},{"automatic",automatic},{"match",canMatch},{"regional",regional},{"gainA",gainA},{"gainB",gainB},
        {"lufsA",loudA},{"lufsB",loudB},{"rmsA",db(std::sqrt(xx/(2.*frames)))},{"rmsB",db(std::sqrt(yy/(2.*frames)))},
        {"peakA",db(maxA)},{"peakB",db(maxB)},{"residualPeak",db(peak)},{"residual",db(std::sqrt(dd/(2.*frames)))},
        {"residualPeakLinear",peak},{"residualRmsLinear",std::sqrt(dd/(2.*frames))},{"comparedFrames",frames},
        {"correlation",xx*yy>0?std::clamp(xy/std::sqrt(xx*yy),-1.,1.):0.},{"nullDepth",xx>0?-db(std::sqrt(dd/xx)):0.}};
    job->percent=100;
    return d;
}
}

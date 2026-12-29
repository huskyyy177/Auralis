#include "Analysis.h"
#include "Alignment.h"
#include "Perception.h"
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
Map abxStatistics(int correct,int total) {
    const double p=binomialTail(correct,total);
    Map out{{"correct",correct},{"trials",total},{"probability",p},{"significant05",total>0 && p<.05},
            {"test","P(X >= correct), X ~ Binomial(n, 0.5)"},{"alpha",.05}};
    if(total>0) {
        constexpr double z=1.959963984540054;
        double f=double(correct)/total,d=1.+z*z/total;
        double mid=(f+z*z/(2.*total))/d,half=z*std::sqrt((f*(1.-f)+z*z/(4.*total))/total)/d;
        out["wilsonLow"]=std::max(0.,mid-half);out["wilsonHigh"]=std::min(1.,mid+half);out["accuracy"]=f;
    }
    return out;
}
namespace {
using Phasor=std::complex<double>;
using Energy=std::vector<double>;
List transferCurve(const Energy &x,const Energy &y,const Energy &err,const std::vector<Phasor> &xy,
                   int hz,int n,double blocks) {
    const double floor=*std::max_element(x.begin(),x.end())*1.e-10;
    auto coherence=[&](int i){return x[i]*y[i]>1.e-30?std::clamp(std::norm(xy[i])/(x[i]*y[i]),0.,1.):0.;};
    auto valid=[&](int i){return x[i]>floor && coherence(i)>.25;};
    List rows;
    for(int k=1;k<n/2;++k) {
        Map row{{"hz",double(k)*hz/n},{"coherence",coherence(k)},{"residual",db(std::sqrt(err[k]/blocks))},
                {"a",db(std::sqrt(x[k]/blocks))},{"b",db(std::sqrt(y[k]/blocks))}};
        if(x[k]>floor)row["relativeDb"]=db(std::sqrt(err[k]/x[k]));
        if(valid(k)) {
            row["phase"]=std::arg(xy[k])*180./pi;
            row["gainDb"]=db(std::abs(xy[k])/x[k]);
            if(valid(k-1) && valid(k+1)) {
                double d=std::arg(xy[k]*std::conj(xy[k-1]))+std::arg(xy[k+1]*std::conj(xy[k]));
                row["groupMs"]=-1000.*n*d/(2.*tau*hz);
            }
        }
        rows.append(row);
    }
    return rows;
}
// The series is bounded for very long comparisons. Peaks use the absolute
// sample index on A, so a client can request the exact PCM neighborhood.
struct Interval {
    qint64 first=0,peakFrame=0;
    double aa=0,bb=0,ab=0,dd=0,peak=0;
    void add(qint64 frame,double x,double y,double delta) {
        aa+=x*x;bb+=y*y;ab+=x*y;dd+=delta*delta;
        if(std::abs(delta)>peak){peak=std::abs(delta);peakFrame=frame;}
    }
    Map finish(qint64 end,int hz) const {
        const double count=2.*(end-first);
        Map row{{"from",double(first)/hz},{"to",double(end)/hz},{"time",.5*(first+end)/hz},
            {"firstFrame",first},{"frames",end-first},{"residual",db(std::sqrt(dd/count))},
            {"peak",db(peak)},{"rmsA",db(std::sqrt(aa/count))},{"rmsB",db(std::sqrt(bb/count))}};
        if(peak>0)row["peakFrame"]=peakFrame;
        if(aa>0)row["nullDepth"]=-db(std::sqrt(dd/aa));
        if(aa*bb>0)row["correlation"]=std::clamp(ab/std::sqrt(aa*bb),-1.,1.);
        return row;
    }
};
// Integrate power over disjoint base-2 third octaves. Report the actual bin
// count so a narrow low band cannot be mistaken for a resolved measurement.
Map residualBands(const Energy &a,const Energy &b,const Energy &error,int hz,int n,double denominator) {
    const double bin=double(hz)/n;
    List bands;
    double energy=0;
    auto power=[&](const Energy &p,int k) {
        return p[k]/(denominator*((k==0 || k==n/2)?1.:2.));
    };
    for(int k=0;k<=n/2;++k)energy+=power(error,k);
    for(int j=-17;j<=13;++j) {
        const auto center=1000.*std::exp2(j/3.),lo=center*std::exp2(-1./6.),hi=center*std::exp2(1./6.);
        if(lo>=hz*.5)break;
        const int from=std::max(1,int(std::ceil(lo/bin))),end=std::min(n/2+1,int(std::ceil(hi/bin)));
        if(from>=end)continue;
        double x=0,y=0,d=0;
        for(int k=from;k<end;++k) {
            x+=power(a,k);y+=power(b,k);d+=power(error,k);
        }
        Map row{{"hz",center},{"lowHz",lo},{"highHz",std::min(hi,hz*.5)},{"bins",end-from},
            {"resolved",end-from>=3 && hi<=hz*.5},{"rmsA",db(std::sqrt(x))},{"rmsB",db(std::sqrt(y))},
            {"residual",db(std::sqrt(d))}};
        if(x>1.e-18)row["relativeDb"]=db(std::sqrt(d/x));
        if(energy>0)row["energyPercent"]=100.*d/energy;
        bands.append(row);
    }
    return {{"thirdOctaves",bands},{"spectralResidualRms",db(std::sqrt(energy))}};
}
double lufs(const Clip &c) {
    Loudness m(c.rate,2,false,true);
    m.add(c.pcm.data(),c.frames());
    return m.integrated();
}
}

static DiffPtr calculate(const Map &a,const Map &b,const Map &opt,const JobPtr &job) {
    auto d=std::make_shared<Difference>();
    if(a.isEmpty() || b.isEmpty() || isLive(a) || isLive(b)) { d->error="Two seekable tracks required";return d; }
    int hz=std::clamp(integer(opt,"referenceRate",std::max(safeRate(a),safeRate(b))),8000,192000);
    const bool match=flag(opt,"match",true);
    auto cancelled=[job](){return job->stop();};
    auto alignment=estimateAlignment(a,b,opt,hz,job);
    if(cancelled()){d->error="Cancelled";return d;}
    TimeMap timeline(alignment);
    const double margin=timeline.integral(hz)?0.:double(WarpedStereo::radius)/hz;
    const auto first=qint64(std::ceil(timeline.inverse(margin,number(a,"duration"))*hz-1.e-7));
    const auto last=qint64(std::floor(timeline.inverse(number(b,"duration")-margin,number(a,"duration"))*hz+1.e-7));
    if(last<=first){d->error="No overlap";return d;}
    const double begin=double(first)/hz,stop=double(last)/hz;
    double loudA=number(opt,"lufsA",-180.),loudB=number(opt,"lufsB",-180.);
    bool regional=loudA<=-160 || loudB<=-160;
    if(match && regional) {
        double seconds=std::min({stop-begin,14.,1000000./hz});
        double start=bounded(opt,"anchor",begin,begin,std::max(begin,stop-seconds));
        auto x=excerpt(a,hz,start,seconds,cancelled);
        Clip y;y.rate=hz;y.pcm.resize(x.pcm.size());
        Reader reader;
        WarpedStereo samples(timeline,hz,start);
        if(!reader.open(b,hz,samples.startTime(),cancelled)) {d->error=reader.error();return d;}
        int count=samples.read(reader,y.pcm.data(),x.frames());
        if(!count || cancelled()) {d->error=cancelled()?"Cancelled":"No overlap";return d;}
        y.pcm.resize(2*count);x.pcm.resize(2*count);
        loudA=lufs(x);loudB=lufs(y);
    }
    const bool canMatch=match && loudA>-160 && loudB>-160;
    double gainA=canMatch?std::clamp(loudB-loudA,-48.,0.):0.;
    double gainB=canMatch?std::clamp(loudA-loudB,-48.,0.):0.;
    AlignedPair pair(alignment,begin,gainA,gainB);
    if(!pair.open(a,b,cancelled)) {d->error=pair.error();return d;}
    job->percent=18;
    constexpr int rows=320,width=1536;
    const int n=std::clamp(fftSize(integer(opt,"fft",4096)),1024,32768),hop=n/4;
    // Periodic Hann at 75% overlap has constant squared window sum 3/2.
    // Include the leading and trailing partial windows as well as the full
    // windows. An impulse on a block boundary must not vanish from the FFT.
    qint64 frames=0,target=last-first,stride=std::max<qint64>(1,(target+16383)/16384);
    int cols=int(std::clamp<qint64>((target+hop-1)/hop,1,width));
    d->heat=QImage(cols,rows,QImage::Format_Grayscale8);d->heat.fill(0);
    Samples x(n*2),y(n*2),diff(n*2),temp(n/2+1);
    Spectrum fft(n,0);
    Energy va(n/2+1),vb(n/2+1),vd(n/2+1);
    std::vector<Phasor> cross(n/2+1);
    Samples window(n);
    Bins A(n/2+1),B(n/2+1),D(n/2+1);
    const auto calibration=bounded(opt,"fullScaleSpl",92.,60.,120.);
    MaskingAnalysis hearing(hz,n,hop,calibration,begin,stop-begin);
#ifndef AURALIS_LITE
    const auto mode=str(opt,"peaq","basic");
    PerceptualGrade grade(mode=="both"?"basic":mode,hz,calibration,stop-begin);
    std::unique_ptr<PerceptualGrade> advanced;
    if(mode=="both")advanced=std::make_unique<PerceptualGrade>("advanced",hz,calibration,stop-begin);
#endif
    double xx=0,yy=0,xy=0,dd=0,peak=0,maxA=0,maxB=0;
    int blocks=0;
    std::vector<int> map(n/2+1);
    for(int k=0;k<=n/2;++k) map[k]=std::clamp(rows-1-qRound((rows-1)*std::log1p(double(k)*hz/(n*40.))/std::log1p(hz/80.)),0,rows-1);
    auto transform=[&](const Samples &input,int channel,Bins &bins) {
        windowStereo(input.data(),fft.win.data(),window.data(),n,channel+1);
        fft.fft.forward(window.data(),bins.data());
    };
    const qint64 period=std::max<qint64>(hz/10,(target+4095)/4096);
    Interval segment{first};
    List intervals;
    qint64 atPeak=first;
    int peakChannel=0;
    const int retained=2*(n-hop);
    bool eof=false;
    for(qint64 pos=0;!job->checkpoint();pos+=hop) {
        auto ax=x.data()+retained,by=y.data()+retained,delta=diff.data()+retained;
        const int ask=int(std::min<qint64>(hop,target-frames));
        const int got=ask && !eof?pair.read(ax,by,delta,ask):0;
        if(got<ask)eof=true;
#ifndef AURALIS_LITE
        if(got>0){grade.add(ax,by,got);if(advanced)advanced->add(ax,by,got);}
#endif
        for(int i=0;i<got;++i) {
            const auto frame=first+frames+i;
            if((frames+i)%stride==0){d->a.emplace_back();d->b.emplace_back();d->delta.emplace_back();}
            d->a.back().add(ax[2*i],ax[2*i+1]);d->b.back().add(by[2*i],by[2*i+1]);d->delta.back().add(delta[2*i],delta[2*i+1]);
            for(int c=0;c<2;++c) {
                const double X=ax[i*2+c],Y=by[i*2+c],z=X-Y;
                xx+=X*X;yy+=Y*Y;xy+=X*Y;dd+=z*z;
                if(std::abs(z)>peak){peak=std::abs(z);atPeak=frame;peakChannel=c+1;}
                maxA=std::max(maxA,std::abs(X));maxB=std::max(maxB,std::abs(Y));
                segment.add(frame,X,Y,z);
            }
            if(frame+1-segment.first==period) {
                intervals.append(segment.finish(frame+1,hz));segment=Interval{frame+1};
            }
        }
        frames+=got;
        if(!frames || pos-(n-hop)>=frames)break;
        std::fill(ax+2*got,ax+2*hop,0.f);std::fill(by+2*got,by+2*hop,0.f);std::fill(delta+2*got,delta+2*hop,0.f);
        const auto center=pos-hop;
        std::fill(temp.begin(),temp.end(),0.f);
        for(int ch=0;ch<2;++ch) {
            transform(x,ch,A);transform(y,ch,B);transform(diff,ch,D);
            hearing.addChannel(ch,A,B,D);
            for(int k=0;k<=n/2;++k) {
                double scale=.5*fft.norm*fft.norm*(k==0 || k==n/2?.25:1.);
                va[k]+=scale*std::norm(A[k]);vb[k]+=scale*std::norm(B[k]);
                cross[k]+=scale*std::conj(Phasor(A[k]))*Phasor(B[k]);
                double residual=scale*std::norm(D[k]);
                vd[k]+=residual;temp[k]+=float(residual);
            }
        }
        if(center>=0 && center<frames)hearing.advance(begin+double(center)/hz);
        int col=int(std::clamp<qint64>(center*cols/target,0,cols-1));
        int prev=rows-1,prevVal=0;
        for(int k=0;k<=n/2;++k) {
            int row=map[k];
            auto value=std::clamp(qRound((db(std::sqrt(temp[k]))+144.)*255./144.),0,255);
            for(int j=row+1;j<prev;j++) {
                auto *r=d->heat.scanLine(j);
                r[col]=std::max(r[col],uchar(value+(prevVal-value)*double(j-row)/(prev-row)));
            }
            auto *r=d->heat.scanLine(row); r[col]=std::max(r[col],uchar(value));
            prev=row;prevVal=value;
        }
        for(auto *pcm:{x.data(),y.data(),diff.data()})
            std::memmove(pcm,pcm+2*hop,retained*sizeof(float));
        ++blocks;job->percent=18+int(81*frames/target);
    }
    if(cancelled()) {d->error="Cancelled";return d;}
    if(!frames || !pair.error().isEmpty()) {d->error=frames?pair.error():"No data";return d;}
    if(first+frames>segment.first)intervals.append(segment.finish(first+frames,hz));
    const double effective=double(frames)/hop;
    for(int i=0;i<=n/2;++i) {
        d->freqA.push_back(db(std::sqrt(va[i]/effective)));
        d->freqB.push_back(db(std::sqrt(vb[i]/effective)));
        d->freqDelta.push_back(db(std::sqrt(vd[i]/effective)));
    }
    d->begin=begin;d->duration=double(frames)/hz;
    d->results={{"rate",hz},{"duration",d->duration},{"begin",begin},{"end",begin+d->duration},
        {"response",transferCurve(va,vb,vd,cross,hz,n,effective)},{"fftSize",n},{"spectralBlocks",blocks},{"waveStride",stride},
        {"intervals",intervals},{"intervalFrames",period},{"spectralHop",hop},{"spectralWindow","Hann"},
        {"binHz",double(hz)/n},{"noiseBandwidthHz",fft.noiseBandwidth*hz/n},
        {"perception",hearing.result()},{"maskTimeline",hearing.timeline()},
#ifndef AURALIS_LITE
        {"peaq",grade.finish()},
#endif
        {"match",canMatch},{"regional",regional},{"gainA",gainA},{"gainB",gainB},
        {"lufsA",loudA},{"lufsB",loudB},{"rmsA",db(std::sqrt(xx/(2.*frames)))},{"rmsB",db(std::sqrt(yy/(2.*frames)))},
        {"peakA",db(maxA)},{"peakB",db(maxB)},{"residualPeak",db(peak)},{"residual",db(std::sqrt(dd/(2.*frames)))},
        {"residualPeakLinear",peak},{"residualRmsLinear",std::sqrt(dd/(2.*frames))},{"comparedFrames",frames},
        {"correlation",xx*yy>0?std::clamp(xy/std::sqrt(xx*yy),-1.,1.):0.},{"nullDepth",xx>0?-db(std::sqrt(dd/xx)):0.}};
#ifndef AURALIS_LITE
    if(advanced)d->results["peaqAdvanced"]=advanced->finish();
#endif
    if(peakChannel) {
        d->results["residualPeakFrame"]=atPeak;d->results["residualPeakTime"]=double(atPeak)/hz;
        d->results["residualPeakChannel"]=peakChannel;
    }
    d->results.insert(residualBands(va,vb,vd,hz,n,effective*fft.noiseBandwidth));
    d->results.insert(alignment);
    job->percent=100;
    return d;
}

DiffPtr compareTracks(const Map &a,const Map &b,const Map &options,const JobPtr &job) {
    try {return calculate(a,b,options,job);}
    catch(const std::exception &e) {
        auto result=std::make_shared<Difference>();result->error=QString::fromUtf8(e.what());return result;
    }
}
}

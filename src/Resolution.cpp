#include "Resolution.h"
#include <numeric>

namespace audio {
namespace {
constexpr int height=432,phaseSlots=72;
constexpr double splitLow=250.,splitHigh=2500.;
double axis(int hz,double row) {
    return 40.*std::expm1((height-1-row)*std::log1p(hz/80.)/(height-1.));
}
struct Bucket {
    std::array<double,3> energy{};
    double flatness=0;
    int count=0;
};
}
struct ResolutionBank::Plan {
    Analysis &data;
    const int level,n,hop,mode;
    const bool stereo;
    const qint64 expected;
    Spectrum spectrum;
    Samples l,r,window,mag;
    Bins a,b;
    std::array<double,phaseSlots> phase{};
    std::vector<Bucket> measurements;
    std::vector<std::pair<int,int>> span;
    int filled,firstRow=-1,lastRow=0,previous=-1;
    qint64 center=0;
    const double seconds;
    Plan(Analysis &d,int index,int size,int selected,bool pair,qint64 frames)
        :data(d),level(index),n(size),hop(size/2),mode(selected),stereo(pair),expected(frames),
         spectrum(size,0),l(n),r(n),window(n),mag(n/2+1),a(n/2+1),b(n/2+1),filled(n/2),
         seconds(std::max({.1,double(size/2)/d.rate,double(frames)/d.rate/24576.})) {
        for(int y=0;y<height;++y) {
            double hz=axis(d.rate,y);
            const int bank=hz<splitLow?0:hz<splitHigh?1:2;
            if(index!=bank)continue;
            if(firstRow<0)firstRow=y;
            lastRow=y;
            int k=std::clamp(qRound(hz*n/d.rate),0,n/2);
            int lo=std::clamp(int(std::ceil(axis(d.rate,y+.5)*n/d.rate)),0,k);
            int hi=std::clamp(int(std::ceil(axis(d.rate,y-.5)*n/d.rate)),k+1,n/2+1);
            span.emplace_back(lo,hi);
        }
    }
    void frame() {
        windowSamples(l.data(),spectrum.win.data(),window.data(),n);
        spectrum.fft.forward(window.data(),a.data());
        if((stereo && (mode==0 || level==1)) || mode==2 || mode==3 || mode==4) {
            windowSamples(r.data(),spectrum.win.data(),window.data(),n);
            spectrum.fft.forward(window.data(),b.data());
        }
        const int col=int(std::clamp<qint64>(qint64(double(center)/expected*data.multi.width()),0,data.multi.width()-1));
        const double scale=spectrum.norm*spectrum.norm;
        Bucket *bucket=nullptr;
        if(level==1) {
            const int index=std::clamp(int(center/(data.rate*seconds)),0,24575);
            if(int(measurements.size())<=index)measurements.resize(index+1);
            bucket=&measurements[index];++bucket->count;
        }
        double sum=0.,logs=0.;int bins=0;
        const int lo=bucket?0:span.back().first,hi=bucket?n/2+1:span.front().second;
        for(int k=lo;k<hi;++k) {
            const double x=std::norm(a[k]),y=std::norm(b[k]);
            const double e=mode==1?x:mode==2?y:mode==3?.25*std::norm(a[k]+b[k]):
                mode==4?.25*std::norm(a[k]-b[k]):stereo?.5*(x+y):x;
            const auto v=e*scale*(k==0 || k==n/2?.25:1.);
            mag[k]=float(v);
            if(!bucket)continue;
            const double hz=double(k)*data.rate/n;
            if(hz<20. || hz>20000. || k==n/2)continue;
            bucket->energy[hz<150.?0:hz<4000.?1:2]+=v/(2.*spectrum.noiseBandwidth);
            sum+=v;logs+=std::log(std::max(1.e-24,v));++bins;
            if(stereo && x*y>1.e-20) {
                const auto angle=std::arg(std::conj(a[k])*b[k]);
                int i=int(std::floor((angle+pi)*phaseSlots/tau));
                phase[(i+phaseSlots)%phaseSlots]+=std::sqrt(x*y);
            }
        }
        if(bucket && bins && sum>1.e-16)bucket->flatness+=std::exp(logs/bins)*bins/sum;
        for(int y=firstRow;y<=lastRow;++y) {
            const auto [low,high]=span[y-firstRow];
            const double p=*std::max_element(mag.begin()+low,mag.begin()+high);
            auto row=data.multi.scanLine(y);
            const int value=std::clamp(qRound((10.*std::log10(std::max(1.e-16,p))+144.)*255./144.),0,255);
            if(previous>=0 && col>previous+1)
                for(int i=previous+1;i<col;++i)row[i]=uchar(std::lerp(double(row[previous]),double(value),double(i-previous)/(col-previous)));
            row[col]=std::max(row[col],uchar(value));
        }
        previous=col;
        std::copy_n(l.begin()+hop,hop,l.begin());
        std::copy_n(r.begin()+hop,hop,r.begin());
        filled=hop;center+=hop;
    }
    void feed(const float *src,int count,int stride) {
        if(span.empty())return;
        while(count>0) {
            const auto part=std::min(n-filled,count);
            for(int i=0;i<part;++i) {l[filled+i]=src[stride*i];r[filled+i]=src[stride*i+1];}
            filled+=part;count-=part;src+=stride*part;
            if(filled==n)frame();
        }
    }
    void finish() {
        if(span.empty())return;
        if(filled>hop || previous<0 || (center<data.frames && center>0)) {
            std::fill(l.begin()+filled,l.end(),0.f);std::fill(r.begin()+filled,r.end(),0.f);frame();
        }
        for(int y=firstRow;y<=lastRow;++y) {
            auto row=data.multi.scanLine(y);
            std::fill(row+previous+1,row+data.multi.width(),row[previous]);
        }
        if(level!=1)return;
        if(stereo) {
            const double total=std::accumulate(phase.begin(),phase.end(),0.);
            if(total>1.e-20)for(auto value:phase)data.phaseBins.push_back(float(100.*value/total));
        }
        data.stats["activityHop"]=seconds;
        for(const auto &chunk:measurements) {
            int k=0;
            for(auto *samples:{&data.bass,&data.midrange,&data.treble}) {
                samples->push_back(db(std::sqrt(chunk.energy[k++]/std::max(1,chunk.count))));
            }
            data.flatnessHistory.push_back(float(chunk.flatness/std::max(1,chunk.count)));
        }
    }
};
ResolutionBank::ResolutionBank(Analysis &a,qint64 frames,int mode,bool stereo) {
    int middle=std::clamp(fftSize(qRound(a.rate*.075)),1024,16384);
    int width=int(std::clamp<qint64>((frames+middle/8-1)/(middle/8),4,3072));
    a.multi=QImage(width,height,QImage::Format_Grayscale8);a.multi.fill(0);
    for(int j=0;j<3;++j)plans[j]=std::make_unique<Plan>(a,j,j==0?4*middle:j==1?middle:middle/4,mode,stereo,frames);
}
ResolutionBank::~ResolutionBank()=default;
void ResolutionBank::feed(const float *pcm,int n,int stride) {
    for(auto &plan:plans)plan->feed(pcm,n,stride);
}
void ResolutionBank::finish() {
    for(auto &plan:plans)plan->finish();
    auto &data=plans[0]->data;
    if(data.frames+plans[2]->hop<plans[0]->expected)
        data.multi=data.multi.copy(0,0,std::max(1,plans[2]->previous+1),height);
    data.stats["multiWindows"]=List{plans[0]->n,plans[1]->n,plans[2]->n};
    data.stats["multiCrossoverHz"]=List{splitLow,splitHigh};
    data.stats["multiColumns"]=data.multi.width();
}
}

#include "NodePair.h"

namespace audio {
NodePair::NodePair(int rate,int channels,int channelIndex,Spectrum &spectrum):
    hz(rate),ch(channels),channel(channelIndex),n(spectrum.size),fft(spectrum),
    left(n),right(n),aBins(n/2+1),bBins(n/2+1),xy(n/2+1),xx(n/2+1),yy(n/2+1),residual(n/2+1) {}

void NodePair::transform() {
    if(!filled || (windows && filled<n))return;
    const auto pad=(n-filled)/2;
    double wsum=0;
    for(int i=filled-1;i>=0;--i) {
        const float w=fft.win[i+pad];
        left[i+pad]=left[i]*w;right[i+pad]=right[i]*w;wsum+=w;
    }
    for(auto *v:{&left,&right}) {
        std::fill_n(v->begin(),pad,0.f);
        std::fill(v->begin()+pad+filled,v->end(),0.f);
    }
    fft.fft.forward(left.data(),aBins.data());
    fft.fft.forward(right.data(),bBins.data());
    for(int k=1;k<=n/2;++k) {
        std::complex<double> a=aBins[k],b=bBins[k];
        xx[k]+=std::norm(a);yy[k]+=std::norm(b);
        xy[k]+=std::conj(a)*b;
        residual[k]+=std::norm(a-b);
    }
    normal+=wsum*wsum/4.;
    ++windows;filled=0;
}
void NodePair::add(const float *a,int da,const float *b,int db,qint64 position,int count,qint64 end) {
    if(position==0) {
        delay=db-da;
        history.resize(std::abs(delay));
    }
    const auto latency=std::max(da,db);
    for(int i=0;i<count;++i) {
        const auto frame=position+i-latency;
        if(frame>=end)break;
        float x=a[i*ch+channel],y=b[i*ch+channel];
        if(delay) {
            std::swap(history[offset],delay>0?x:y);
            if(++offset==int(history.size()))offset=0;
        }
        if(frame<0)continue;
        sumA+=double(x)*x;sumB+=double(y)*y;cross+=double(x)*y;
        const double diff=double(x)-y;
        difference+=diff*diff;peak=std::max(peak,std::abs(diff));
        left[filled]=x;right[filled]=y;++frames;
        if(++filled==n)transform();
    }
}
Map NodePair::finish(const QString &a,const QString &b,List &spectrum) {
    transform();
    Map pair{{"a",a},{"b",b},{"channel",channel+1},{"frames",frames},{"windows",windows},
        {"latencyDifferenceSamples",delay},{"latencyDifferenceMs",1000.*delay/hz},
        {"residualDbfs",db(std::sqrt(difference/std::max<qint64>(1,frames)))},{"peakDbfs",db(peak)},
        {"method","B / A, highest A power bin per group. Hann, non-overlapping windows. Coherence needs at least two windows."}};
    if(sumA>1.e-24) {
        pair["nullDb"]=db(std::sqrt(difference/sumA));
        pair["gainDb"]=db(std::sqrt(sumB/sumA));
        if(sumB>1.e-24)pair["similarity"]=std::clamp(cross/std::sqrt(sumA*sumB),-1.,1.);
    }
    const auto peakRef=*std::max_element(xx.begin(),xx.end());
    for(auto &entry:spectrum) {
        const auto row=entry.toMap();
        const int from=integer(row,"firstBin"),to=integer(row,"lastBin")+1;
        const int k=int(std::max_element(xx.begin()+from,xx.begin()+to)-xx.begin());
        const int r=int(std::max_element(residual.begin()+from,residual.begin()+to)-residual.begin());
        Map point{{"hz",double(k)*hz/n},{"residualHz",double(r)*hz/n},
            {"residualDbfs",db(std::sqrt(residual[r]/std::max(1.e-18,normal))*(r==n/2?.5:1.))}};
        if(xx[k]>std::max(peakRef*1.e-10,1.e-20) && yy[k]>1.e-20) {
            point["gainDb"]=db(std::sqrt(yy[k]/xx[k]));
            if(std::abs(xy[k])>1.e-16)point["phase"]=std::arg(xy[k])*180./pi;
            if(windows>=2)point["coherence"]=std::clamp(std::norm(xy[k])/(xx[k]*yy[k]),0.,1.);
        }
        entry=point;
    }
    return pair;
}
}

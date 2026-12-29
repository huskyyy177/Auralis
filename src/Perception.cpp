#include "Perception.h"
namespace audio {
namespace {
double bark(double f) {return 13.*std::atan(.00076*f)+3.5*std::atan(std::pow(f/7500.,2));}
}
MaskingAnalysis::MaskingAnalysis(int rate,int n,int hop,double spl,double from,double duration):calibration(spl),begin(from),interval(std::max(.1,duration/4096.)),band(n/2+1,-1) {
    // Reference is a full-scale sine, Hann energy = 3N/8.
    norm=4./(.375*n*n);
    release=std::exp(-double(hop)/rate/.05);
    peak.fill(-180.);
    for(int i=0;i<bands;++i) {
        double f=0,hi=24000.;
        for(int j=0;j<25;++j) {
            double mid=(f+hi)*.5;
            if(bark(mid)<i+.5)f=mid;else hi=mid;
        }
        center[i]=f;
        const double khz=f/1000.;
        const double threshold=3.64*std::pow(khz,-.8)-6.5*std::exp(-.6*std::pow(khz-3.3,2))+.001*std::pow(khz,4);
        ath[i]=std::pow(10.,(std::min(120.,threshold)-spl)/10.);
        for(int j=0;j<bands;++j) {
            const double z=(i-j)+.474;
            const double db=15.81+7.5*z-17.5*std::sqrt(1.+z*z);
            spread[i][j]=std::pow(10.,db*.1);
        }
    }
    for(int k=1;k<n/2;++k) {
        double hz=double(k)*rate/n;
        if(hz<20. || hz>20000.)continue;
        band[k]=std::min(bands-1,int(bark(hz)));
    }
}
void MaskingAnalysis::addChannel(int channel,const Bins &a,const Bins &b,const Bins &diff) {
    auto &c=channels[channel];
    c.ref.fill(0);c.test.fill(0);c.error.fill(0);
    for(int k=1;k<int(band.size());++k)if(band[k]>=0) {
        auto i=band[k];
        c.ref[i]+=std::norm(a[k])*norm;
        c.test[i]+=std::norm(b[k])*norm;
        c.error[i]+=std::norm(diff[k])*norm;
    }
}
void MaskingAnalysis::advance(double time) {
    const auto index=std::clamp(int((time-begin)/interval),0,4095);
    if(index>=int(slices.size()))slices.resize(index+1);
    auto &slice=slices[index];
    for(auto &c:channels)for(int i=0;i<bands;++i) {
        double excitation=0;
        for(int j=0;j<bands;++j)excitation+=spread[i][j]*c.ref[j];
        c.previous[i]=std::max(excitation,c.previous[i]*release);
        const double mask=ath[i]+.01*c.previous[i];
        if(std::max(c.ref[i],c.test[i])<ath[i])continue;
        const double ratio=c.error[i]/mask;
        const double w=std::pow(std::max(c.ref[i],c.test[i]),.23);
        const double delta=10.*std::log10((c.test[i]+ath[i])/(c.ref[i]+ath[i]));
        weight+=w;lsd+=w*delta*delta;
        sum[i]+=ratio;counts[i]+=1.;total+=ratio;++cells;
        if(ratio>1.)++above;
        const double level=db(std::sqrt(ratio));
        peak[i]=std::max(peak[i],level);
        slice.sum+=ratio;++slice.count;slice.above+=ratio>1.;
        slice.weight+=w;slice.lsd+=w*delta*delta;
        if(level>slice.max || slice.count==1) {slice.max=level;slice.worst=time;slice.hz=center[i];}
        if(level>maximum) {maximum=level;worst=time;}
    }
}
List MaskingAnalysis::timeline() const {
    List rows;
    for(int i=0;i<int(slices.size());++i) {
        const auto &s=slices[i];
        Map row{{"time",begin+(i+.5)*interval},{"from",begin+i*interval},{"cells",s.count}};
        if(s.count>0)row.insert(Map{{"nmr",db(std::sqrt(s.sum/s.count))},{"maxNmr",s.max},{"worstTime",s.worst},
            {"worstHz",s.hz},{"aboveMaskPercent",100.*s.above/s.count},{"weightedLsd",std::sqrt(s.lsd/s.weight)}});
        rows.append(row);
    }
    return rows;
}
Map MaskingAnalysis::result() const {
    Map out{{"method","Bark masked residual v1"},{"fullScaleSpl",calibration},{"activeCells",cells},
            {"intervalSeconds",interval},{"maskOffsetDb",-20.},{"postMaskMs",50.},{"available",cells>0}};
    if(!cells)return out;
    List values;
    for(int i=0;i<bands;++i)if(counts[i])values.append(Map{{"hz",center[i]},{"bark",i+.5},
        {"nmr",db(std::sqrt(sum[i]/counts[i]))},{"peak",peak[i]},{"cells",counts[i]}});
    out.insert(Map{{"nmr",db(std::sqrt(total/cells))},{"maxNmr",maximum},{"worstTime",worst},
        {"aboveMaskPercent",100.*above/cells},{"weightedLsd",std::sqrt(lsd/weight)},{"bands",values}});
    return out;
}
}

#include "Spatial.h"
extern "C" {
#include <libavutil/channel_layout.h>
}
namespace audio {
namespace {
constexpr std::array<double,10> centers{31.5,63,125,250,500,1000,2000,4000,8000,16000};
}
SpatialAnalysis::SpatialAnalysis(int ch,int hz,const Map &track,qint64 expected,double begin,bool force):
    channels(ch),rate(hz),start(begin) {
    step=std::max<qint64>(rate/10,(expected+479)/480);
    AVChannelLayout layout{};
    auto desc=str(track,"layout").toUtf8();
    if(av_channel_layout_from_string(&layout,desc.constData())<0 || layout.nb_channels!=ch || layout.order==AV_CHANNEL_ORDER_UNSPEC) {
        av_channel_layout_uninit(&layout);av_channel_layout_default(&layout,ch);assumed=true;
    }
    ambix=ch==4 && (force || layout.order==AV_CHANNEL_ORDER_AMBISONIC);
    static const QMap<QString,std::pair<double,double>> angles{
        {"FL",{30,0}},{"FR",{-30,0}},{"FC",{0,0}},{"SL",{100,0}},{"SR",{-100,0}},
        {"BL",{135,0}},{"BR",{-135,0}},{"BC",{180,0}},{"FLC",{15,0}},{"FRC",{-15,0}},
        {"WL",{60,0}},{"WR",{-60,0}},{"TC",{0,90}},{"TFL",{35,45}},{"TFR",{-35,45}},
        {"TFC",{0,45}},{"TBL",{135,45}},{"TBR",{-135,45}},{"TBC",{180,45}},
        {"TSL",{90,45}},{"TSR",{-90,45}},{"BFC",{0,-30}},{"BFL",{30,-30}},{"BFR",{-30,-30}}};
    for(int i=0;i<ch;++i) {
        auto &p=speakers[i];
        if(ambix){p.label=QString("WYZX").mid(i,1);continue;}
        auto id=av_channel_layout_channel_from_index(&layout,i);
        char name[48]{};
        if(av_channel_name(name,sizeof name,id)>=0 && id!=AV_CHAN_NONE)p.label=QString::fromLatin1(name);
        else p.label="Ch "+QString::number(i+1);
        p.lfe=p.label.startsWith("LFE");
        if(!angles.contains(p.label))continue;
        const auto angle=angles[p.label];
        p.known=true;p.az=angle.first;p.el=angle.second;
        const double az=p.az*pi/180.,el=p.el*pi/180.;
        p.x=std::cos(el)*std::cos(az);p.y=std::cos(el)*std::sin(az);p.z=std::sin(el);
    }
    av_channel_layout_uninit(&layout);
    const int size=fftSize(rate/15);
    analyzer=std::make_unique<Spectrum>(size,0);
    spectralWindow.resize(channels*size);
    mono.resize(size);
    band.resize(size/2+1,-1);
    for(int k=1;k<=size/2;++k) {
        int b=qRound(std::log2(double(k)*hz/size/31.25));
        if(b>=0 && b<int(centers.size()))band[k]=b;
    }
}
Map SpatialAnalysis::direction(const Matrix &data) const {
    double x=0,y=0,z=0,ref=0,all=0,lfe=0,surround=0,height=0;
    for(int j=0;j<channels;++j) {
        double e=data[j][j];all+=e;
        const auto &p=speakers[j];
        if(p.lfe)lfe+=e;
        if(!p.known)continue;
        x+=e*p.x;y+=e*p.y;z+=e*p.z;ref+=e;
        if(std::abs(p.az)>=80.)surround+=e;
        if(p.el>0)height+=e;
    }
    if(ambix) {
        x=2.*data[0][3];y=2.*data[0][1];z=2.*data[0][2];ref=all;
    }
    Map d;
    if(all>1.e-24 && !ambix) {
        d["lfePercent"]=100.*lfe/all;d["surroundPercent"]=100.*surround/all;d["heightPercent"]=100.*height/all;
    }
    if(ref<=1.e-24)return d;
    x/=ref;y/=ref;z/=ref;
    double radius=std::hypot(x,y,z);
    d.insert(Map{{"front",x},{"left",y},{"up",z},{"concentration",std::min(1.,radius)}});
    if(radius>1.e-6) {
        if(std::hypot(x,y)>1.e-6)d["azimuthDeg"]=std::atan2(y,x)*180./pi;
        d["elevationDeg"]=std::atan2(z,std::hypot(x,y))*180./pi;
    }
    if(ambix)d["diffuseness"]=std::clamp(1.-radius,0.,1.);
    return d;
}
void SpatialAnalysis::addSpectrum() {
    // Choose one window per time cell, independent of the decoder's block
    // boundaries. Short excerpts use a complete shorter Hann, zero padded.
    const int size=analyzer->size;
    const int n=int(std::min<qint64>(filled,size));
    if(n<8 || (spectrumCount && n<size/4))return;
    const double weight=double(size)/n;
    if(n<size) {
        for(int j=0;j<n;++j)analyzer->win[j]=float(.5-.5*std::cos(tau*j/n));
    }
    for(int i=0;i<channels;++i) {
        for(int j=0;j<n;++j)mono[j]=spectralWindow[j*channels+i];
        analyzer->measure(mono.data(),1,n);
        const auto &v=analyzer->values;
        for(int k=1;k<int(v.size());++k)if(band[k]>=0)bands[i][band[k]]+=weight*double(v[k])*v[k];
    }
    ++spectrumCount;
}
void SpatialAnalysis::finishChunk() {
    if(!filled)return;
    addSpectrum();
    for(int i=0;i<channels;++i)for(int j=i;j<channels;++j)total[i][j]+=chunk[i][j];
    if(timeline.size()<512) {
        auto point=direction(chunk);
        point["time"]=start+(count-.5*filled)/rate;
        timeline.append(point);
    }
    chunk={};filled=0;
}
void SpatialAnalysis::feed(const float *pcm,int n) {
    for(int j=0;j<n;++j) {
        auto p=pcm+j*channels;
        if(filled<analyzer->size)std::copy_n(p,channels,spectralWindow.data()+filled*channels);
        for(int a=0;a<channels;++a) {
            double x=p[a];
            sums[a]+=x;
            for(int b=a;b<channels;++b)chunk[a][b]+=x*p[b];
        }
        ++count;if(++filled==step)finishChunk();
    }
}
Map SpatialAnalysis::finish() {
    finishChunk();
    if(!count)return {};
    List pairs,layout,spectra;
    double trace=0,frobenius=0;
    auto covariance=[&](int a,int b){return total[a][b]-sums[a]*sums[b]/count;};
    for(int a=0;a<channels;++a)trace+=total[a][a];
    for(int a=0;a<channels;++a) {
        auto &p=speakers[a];
        Map pos{{"channel",a+1},{"name",p.label},{"lfe",p.lfe},{"located",p.known},
            {"energyPercent",trace>1.e-24?100.*total[a][a]/trace:0.},
            {"rms",db(std::sqrt(total[a][a]/count))}};
        if(p.known)pos.insert(Map{{"azimuth",p.az},{"elevation",p.el},{"front",p.x},{"left",p.y},{"up",p.z}});
        layout.append(pos);
        double sum=0;
        for(double e:bands[a])sum+=e;
        for(int i=0;i<centers.size() && centers[i]<rate*.5;++i)
            spectra.append(Map{{"channel",a+1},{"name",p.label},{"hz",centers[i]},{"bandPercent",sum>1.e-24?100.*bands[a][i]/sum:0.}});
        for(int b=a;b<channels;++b) {
            frobenius+=(a==b?1.:2.)*total[a][b]*total[a][b];
            if(b==a)continue;
            double norm=std::sqrt(std::max(0.,covariance(a,a))*std::max(0.,covariance(b,b)));
            Map row{{"a",a+1},{"b",b+1},{"pair",p.label+" / "+speakers[b].label}};
            if(norm>1.e-20)row["correlation"]=std::clamp(covariance(a,b)/norm,-1.,1.);
            if(total[a][a]>0 && total[b][b]>0)row["balanceDb"]=db(std::sqrt(total[b][b]/total[a][a]));
            pairs.append(row);
        }
    }
    auto summary=direction(total);
    summary["model"]=ambix?"AmbiX ACN/SN3D W-Y-Z-X":"speaker energy";
    summary["assumedLayout"]=!ambix && assumed;
    summary["channels"]=channels;
    summary["bandFft"]=analyzer->size;
    summary["bandWindows"]=spectrumCount;
    if(frobenius>1.e-30)summary["effectiveChannels"]=trace*trace/frobenius;
    return {{"spatial",summary},{"speakerChannels",layout},{"channelPairs",pairs},{"channelBands",spectra},{"energyPath",timeline}};
}
}

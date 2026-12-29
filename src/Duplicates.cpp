#include "Studio.h"
#include "Dsd.h"
#include <QtConcurrent>
#include <deque>
#include <numeric>

namespace audio {
namespace {
constexpr int rate=8000;
constexpr double tolerance=2.;
struct SamplePoint {
    double start=0.;
    std::array<double,24> bands{};
    Samples wave;
    bool read(const Map &t,double at,double duration,Spectrum &fft,const JobPtr &job) {
        start=at;
        auto audio=excerpt(t,rate,at,duration,[job]{return job->stop();});
        if(audio.frames()<rate/4 || !audio.error.isEmpty())return false;
        double mid=0.,side=0.;
        for(int i=0;i<audio.frames();++i) {
            double l=audio.pcm[2*i],r=audio.pcm[2*i+1];
            mid+=(l+r)*(l+r);side+=(l-r)*(l-r);
        }
        if(std::max(mid,side)/audio.frames()<1.e-11)return false;
        // Avoid destructive downmix for anti-phase material.
        const bool useSide=mid<.05*side;
        wave.resize(audio.frames());
        for(int i=0;i<audio.frames();++i)wave[i]=.5f*(audio.pcm[i*2]+(useSide?-1.f:1.f)*audio.pcm[i*2+1]);
        for(int i=0;i+fft.size<=audio.frames();i+=fft.size/2) {
            fft.measure(wave.data()+i);
            for(int j=1;j<=fft.size/2;++j) {
                const int band=std::min(23,int(std::log1p(double(j)*rate/(fft.size*60.))*24./std::log1p(rate/120.)));
                bands[band]+=double(fft.values[j])*fft.values[j];
            }
        }
        const auto scale=std::accumulate(bands.begin(),bands.end(),0.);
        if(scale<1.e-12){wave.clear();return false;}
        for(auto &value:bands)value=std::sqrt(value/scale);
        return true;
    }
};
struct Print {
    Map track;
    std::array<SamplePoint,3> samples;
    bool read(Spectrum &fft,const JobPtr &job) {
        const double duration=number(track,"duration"),size=std::min(2.4,duration*.3);
        int valid=0;
        for(int i=0;i<3 && !job->checkpoint();++i) {
            auto start=(duration-size)*(.06+i*.44);
            valid+=samples[i].read(track,start,size,fft,job);
        }
        return valid>=2;
    }
};
Map candidate(const Print &a,const Print &b,double minimum,const JobPtr &job) {
    std::vector<double> scores,offsets;
    double similarity=0.;
    int shared=0;
    for(int i=0;i<3;++i) {
        auto &x=a.samples[i],&y=b.samples[i];
        if(x.wave.empty() || y.wave.empty())continue;
        ++shared;
        similarity+=std::inner_product(x.bands.begin(),x.bands.end(),y.bands.begin(),0.);
    }
    if(shared<2 || similarity/shared<.83)return {};
    int sign=0;
    for(int i=0;i<3;++i) {
        if(job->checkpoint())return {};
        auto &x=a.samples[i],&y=b.samples[i];
        if(x.wave.empty() || y.wave.empty())continue;
        int lag=0;
        const int limit=int(std::min(x.wave.size(),y.wave.size())*.48);
        const double score=correlateLag(x.wave,y.wave,limit,lag);
        if(std::abs(score)<minimum)continue;
        sign+=score<0?-1:1;
        scores.push_back(std::abs(score));
        offsets.push_back(double(lag)/rate+y.start-x.start);
    }
    if(scores.size()<2 || std::abs(sign)!=int(scores.size()))return {};
    std::sort(offsets.begin(),offsets.end());
    if(offsets.back()-offsets.front()>.035)return {};
    const double avg=std::accumulate(scores.begin(),scores.end(),0.)/scores.size();
    return {{"a",str(a.track,"id")},{"b",str(b.track,"id")},{"titleA",displayName(a.track,false)},{"titleB",displayName(b.track,false)},
        {"correlation",avg},{"matchingWindows",int(scores.size())},{"spectralSimilarity",similarity/shared},
        {"offsetMs",1000.*offsets[offsets.size()/2]},{"inverted",sign<0},{"durationA",number(a.track,"duration")},{"durationB",number(b.track,"duration")}};
}
}
Map findRecordings(List items,const Map &opt,const JobPtr &job) {
    const double threshold=bounded(opt,"minimum",.84,.70,.99);
    std::stable_sort(items.begin(),items.end(),[](const auto &x,const auto &y){return number(x.toMap(),"duration")<number(y.toMap(),"duration");});
    Spectrum fft(512,0);
    List matches;
    std::deque<Print> recent;
    int analyzed=0,skipped=0,checked=0;
    bool truncated=false;
    for(int i=0;i<items.size() && !job->checkpoint();++i) {
        job->percent=100*i/std::max(1,int(items.size()));
        const auto track=items[i].toMap();
        const double length=number(track,"duration");
        while(!recent.empty() && length-number(recent.front().track,"duration")>tolerance)recent.pop_front();
        if(!isFile(track) || flag(track,"missing") || length<1.){++skipped;continue;}
        if(recent.empty() && (i+1==items.size() || number(items[i+1].toMap(),"duration")-length>tolerance))continue;
        Print next;next.track=track;
        if(!next.read(fft,job)){++skipped;continue;}
        ++analyzed;
        for(auto &prior:recent) {
            if(job->checkpoint())return {};
            if(checked>=100000 || matches.size()>=2048){truncated=true;break;}
            ++checked;
            auto row=candidate(prior,next,threshold,job);
            if(!row.isEmpty())matches.append(row);
        }
        if(truncated)break;
        recent.emplace_back(std::move(next));
    }
    std::stable_sort(matches.begin(),matches.end(),[](const auto &x,const auto &y){return number(x.toMap(),"correlation")>number(y.toMap(),"correlation");});
    return {{"pairs",matches},{"tracks",int(items.size())},{"analyzed",analyzed},{"compared",checked},{"skipped",skipped},{"truncated",truncated},
        {"minimum",threshold},{"durationTolerance",tolerance},{"method","Two or three matching waveform windows at 8 kHz, stable polarity and lag within 35 ms. Candidates only."}};
}
void Studio::runDuplicates(QStringList ids,const Map &options) {
    ids.removeDuplicates();
    if(ids.size()<2 || ids.size()>4096 || blind()){notifyError(trText("请筛选或选中 2 至 4096 首本地曲目","Filter or select 2 to 4096 local tracks"));return;}
    List tracks;
    for(const auto &id:ids) {
        auto entry=m_library.entry(id);
        if(!entry.isEmpty())setDsdOptions(entry,m_prefs);
        tracks.append(entry);
    }
    if(!beginJob("duplicates"))return;
    const auto job=task;
    auto future=new QFutureWatcher<Map>(this);
    connect(future,&QFutureWatcher<Map>::finished,this,[this,future,job]{
        auto result=future->result();future->deleteLater();
        if(!job->stop() && !result.contains("error")) {
            result["ticket"]=m_task.value("ticket");
            m_duplicates=result;emit duplicatesChanged();
        }
        finishJob(str(result,"error"));
    });
    future->setFuture(QtConcurrent::run(&workers,[tracks,options,job]{
        try{return findRecordings(tracks,options,job);}
        catch(const std::exception &e){return Map{{"error",QString::fromUtf8(e.what())}};}
    }));
}
}

#include "Studio.h"
#include "NodePair.h"
#include "ToneMetrics.h"
#include <QtConcurrent>

namespace audio {
namespace {
constexpr int block=4096;

// Each requested stage gets the same content interval. Only host-reported
// processing latency is removed. Delay, convolution and filter phase are sound.
struct Stage {
    QString key;
    int delay=-1,channels,fft,filled=0,windows=0;
    qint64 count=0,slice=0,interval=0,clipped=0;
    double peak=0,energy=0,partial=0,delta=0,cross=0,ref=0;
    Samples pcm,window;
    const float *current=nullptr;
    std::vector<double> tone;
    int channel=0,maxSamples=0;
    std::vector<double> power,levels;
    Loudness loud;
    Stage(QString name,int hz,int ch,int n,qint64 step,const QString &layout):
        key(name),channels(ch),fft(n),interval(step),pcm(block*ch),window(n*ch),power(n/2+1),loud(hz,ch,false,true,layout) {}
    void spectrum(Spectrum &f) {
        if(!filled)return;
        // A short final window is used only when there was no full window.
        if(filled==fft || !windows) {
            double gain=1.;
            if(filled<fft) {
                int offset=(fft-filled)/2;
                double weights=0.,full=0.;
                for(int k=0;k<fft;++k) {
                    full+=f.win[k];
                    if(k>=offset && k<offset+filled)weights+=f.win[k];
                }
                gain=full/std::max(1.e-12,weights);
                for(int c=0;c<channels;++c) {
                    auto p=window.data()+c*fft;
                    std::move_backward(p,p+filled,p+offset+filled);
                    std::fill_n(p,offset,0.f);std::fill(p+offset+filled,p+fft,0.f);
                }
            }
            for(int c=0;c<channels;++c) {
                f.measure(window.data()+c*fft);
                for(size_t k=0;k<power.size();++k)power[k]+=double(f.values[k])*f.values[k]*gain*gain;
            }
            ++windows;
        }
        filled=0;
    }
    void closeInterval() {
        if(!slice)return;
        levels.push_back(db(std::sqrt(partial/(slice*channels))));
        partial=0;slice=0;
    }
    bool process(const float *p,const float *original,int length,Spectrum &f) {
        for(int i=0;i<length;++i) {
            if(int(tone.size())<maxSamples)tone.push_back(p[i*channels+channel]);
            double frame=0.;
            for(int c=0;c<channels;++c) {
                double x=p[i*channels+c],r=original[i*channels+c];
                if(!std::isfinite(x))return false;
                window[c*fft+filled]=float(x);
                peak=std::max(peak,std::abs(x));
                clipped+=std::abs(x)>=.999999;
                frame+=x*x;
                cross+=r*x;ref+=r*r;delta+=(r-x)*(r-x);
            }
            energy+=frame;partial+=frame;
            if(++slice==interval)closeInterval();
            if(++filled==fft)spectrum(f);
        }
        loud.add(p,length);
        count+=length;
        return true;
    }
    Map finish(Spectrum &f,int hz) {
        closeInterval();spectrum(f);
        loud.drainTruePeak();
        const double scale=double(count)*channels;
        Map row{{"name",key},{"latencySamples",delay},{"latencyMs",1000.*delay/hz},{"frames",count},
            {"rms",db(std::sqrt(energy/scale))},{"peak",db(peak)},{"truePeak",loud.truePeak()},
            {"residualDbfs",db(std::sqrt(delta/scale))},{"clips",clipped},{"windows",windows}};
        if(count>=.4*hz && loud.integrated()>-175.)row["lufs"]=loud.integrated();
        if(ref>1.e-24 && energy>1.e-24) {
            row["similarity"]=std::clamp(cross/std::sqrt(ref*energy),-1.,1.);
            row["gainDb"]=10.*std::log10(energy/ref);
        }
        for(auto &value:power)value/=std::max(1,windows*channels);
        auto k=std::max_element(power.begin()+1,power.end());
        if(*k>1.e-18)row["peakHz"]=double(k-power.begin())*hz/fft;
        return row;
    }
};
struct Capture final:DspTap {
    std::array<Stage*,24> stages{};
    bool changed=false;
    void observe(int code,const float *p,int n,int ch,int delay) override {
        if(code<0 || code>=int(stages.size()))return;
        if(auto stage=stages[code]) {
            if(stage->delay>=0 && stage->delay!=delay)changed=true;
            stage->delay=delay;
            std::copy_n(p,n*ch,stage->pcm.data());
        }
    }
};
}
Map analyzeNodes(const Map &track,const Map &config,const Map &options,const JobPtr &job) {
    auto error=[](QString reason){return Map{{"error",reason}};};
    const auto enabled=activeNodes(config);
    const auto order=QStringList{"source"}+enabled+QStringList{"output"};
    auto wanted=options.value("nodes").toStringList();
    if(wanted.isEmpty())wanted=order;
    for(const auto &item:wanted)if(!order.contains(item))return error("Inactive DSP node: "+item);
    const double from=std::max(0.,number(options,"from")),seconds=bounded(options,"duration",30.,.01,600.);
    int channels=flag(options,"multichannel")?std::clamp(integer(track,"channels",2),2,8):2;
    if(flag(options,"multichannel") && integer(track,"channels")>8)return error("DSP supports up to 8 channels");
    Map t=track;
    t["preserveChannels"]=true;
    Reader reader;
    if(!reader.open(t,0,from,[job]{return job->stop();},channels))return error(reader.error());
    const int hz=reader.rate(),n=fftSize(integer(options,"fft",4096));
    const qint64 frames=qRound64(seconds*hz),interval=std::max<qint64>(hz/10,(frames+599)/600);
    Dsp chain(config,hz,channels,true);
    if(!chain.error().isEmpty())return error(chain.error());
    Spectrum fft(n,0);
    Capture capture;
    std::vector<std::unique_ptr<Stage>> stages;
    for(auto &id:order)if(wanted.contains(id)) {
        auto slot=std::make_unique<Stage>(id,hz,channels,n,interval,channels>2?str(t,"layout"):QString{});
        const int code=nodeCode(id);
        if(code>=0)capture.stages[code]=slot.get();
        stages.emplace_back(std::move(slot));
    }
    if(stages.empty())return error("No active node");
    auto find=[&](const QString &key)->Stage*{
        for(auto &s:stages)if(s->key==key)return s.get();
        return nullptr;
    };
    auto a=find(str(options,"pairA",stages.front()->key)),b=find(str(options,"pairB",stages.back()->key));
    if(!a || !b)return error("Both comparison nodes must be in the requested chain");
    const int channel=integer(options,"pairChannel",1)-1;
    if(channel<0 || channel>=channels)return error("Channel not available");
    NodePair pair(hz,channels,channel,fft);
    const auto toneHz=number(options,"toneHz");
    if(toneHz>0)for(auto &s:stages) {
        s->channel=channel;
        s->maxSamples=std::min({hz*3,384000,int(frames)});
        s->tone.reserve(s->maxSamples);
    }
    Samples input(channels*block),output(channels*block),history;
    qint64 position=0,end=frames;
    int latency=-1,capacity=0;
    while(!job->checkpoint()) {
        int got=0;
        if(position<end) {
            got=reader.read(input.data(),int(std::min<qint64>(end-position,block)));
            if(got<=0) {
                if(!reader.error().isEmpty())return error(reader.error());
                end=position;got=0;
            }
        }
        int count=got;
        if(!got) {
            count=int(std::min<qint64>(block,end+latency-position));
            if(count<=0)break;
            std::fill_n(input.data(),count*channels,0.f);
        }
        std::copy_n(input.data(),count*channels,output.data());
        chain.process(output.data(),count,from+double(position)/hz,1.,&capture);
        if(!chain.error().isEmpty())return error(chain.error());
        if(latency<0) {
            latency=chain.latency();
            capacity=latency+block;
            history.resize(size_t(channels)*capacity);
        }
        if(latency!=chain.latency() || capture.changed)return error("Plugin latency changed during node analysis");
        const int at=int(position%capacity),first=std::min(count,capacity-at);
        std::copy_n(input.data(),first*channels,history.data()+at*channels);
        std::copy_n(input.data()+first*channels,(count-first)*channels,history.data());
        for(auto &node:stages) {
            const float *pcm=node->pcm.data();
            if(node->key=="source"){node->delay=0;pcm=input.data();}
            else if(node->key=="output"){node->delay=latency;pcm=output.data();}
            if(node->delay<0)return error("Missing node: "+node->key);
            node->current=pcm;
            const qint64 zero=position-node->delay;
            for(int skip=int(std::max<qint64>(0,-zero));skip<count && zero+skip<end;) {
                const int ref=int((zero+skip)%capacity);
                int run=int(std::min<qint64>({capacity-ref,count-skip,end-zero-skip}));
                if(!node->process(pcm+skip*channels,history.data()+ref*channels,run,fft))return error("Non-finite samples at "+node->key);
                skip+=run;
            }
        }
        pair.add(a->current,a->delay,b->current,b->delay,position,count,end);
        position+=count;
        job->percent=std::min(99,int(99.*position/(end+latency)));
    }
    if(job->stop())return error("Cancelled");
    if(!end || !position || stages.empty())return error("No frames in range");
    List summary,frequency,timeline;
    for(auto &node:stages) {
        if(node->count!=end)return error("Incomplete latency compensation");
        auto row=node->finish(fft,hz);
        if(toneHz>0) {
            const auto stats=toneMetrics(node->tone,hz,toneHz,0.,options,job);
            if(job->stop())return error("Cancelled");
            row["tone"]=stats;
            if(flag(stats,"verifiedLevel"))for(auto key:{"thdnDb","sinad","distortionDb","snr"})row[key]=stats.value(key);
        }
        summary.append(row);
    }
    for(int k=1;k<=n/2;) {
        const int stop=std::min(n/2+1,std::max(k+1,qRound(k*std::exp2(1./48.))));
        Map row{{"hz",.5*(k+stop-1)*hz/n},{"firstBin",k},{"lastBin",stop-1}};
        for(auto &node:stages)row[node->key]=db(std::sqrt(*std::max_element(node->power.begin()+k,node->power.begin()+stop)));
        frequency.append(row);k=stop;
    }
    for(qint64 j=0;j<qint64(stages.front()->levels.size());++j) {
        Map row{{"time",from+.5*(j*interval+std::min(end,(j+1)*interval))/hz}};
        for(auto &node:stages)row[node->key]=node->levels[j];
        timeline.append(row);
    }
    auto transfer=frequency;
    const auto comparison=pair.finish(a->key,b->key,transfer);
    if(comparison.value("frames").toLongLong()!=end)return error("Incomplete pair alignment");
    return {{"pair",comparison},{"transfer",transfer},{"toneHz",toneHz},{"trackId",str(t,"id")},{"from",from},{"to",from+double(end)/hz},{"frames",end},{"rate",hz},{"channels",channels},
        {"fft",n},{"stepHz",double(hz)/n},{"intervalSeconds",double(interval)/hz},{"latencySamples",latency},{"bypass",flag(config,"bypass")},
        {"stages",summary},{"spectrum",frequency},{"timeline",timeline},{"spectrumUnit","dBFS, max bin of channel-averaged power"},
        {"reference","source, plugin latency compensated"}};
}

void Studio::runNodes(const Map &options) {
    if(isLive(m_current) || m_current.isEmpty() || blind()) {
        emit message(trText("请先选择本地音频或测试信号","Select a local source or test signal"));return;
    }
    if(!beginJob("nodes"))return;
    const auto source=m_current,config=m_dsp;
    const auto job=task;
    auto *future=new QFutureWatcher<Map>(this);
    connect(future,&QFutureWatcher<Map>::finished,this,[this,future,job,source,config]{
        auto result=future->result();future->deleteLater();
        if(!job->stop() && !result.contains("error")) {
            if(id()!=str(source,"id") || blind())result["error"]="Active source changed";
            else {
                result["ticket"]=m_task.value("ticket");
                m_nodes=result;nodeSettings=config;emit nodesChanged();
            }
        }
        finishJob(str(result,"error"));
    });
    future->setFuture(QtConcurrent::run(&workers,[source,config,options,job]{
        try{return analyzeNodes(source,config,options,job);}
        catch(const std::exception &e){return Map{{"error",QString::fromUtf8(e.what())}};}
    }));
}
}

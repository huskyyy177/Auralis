#include "Control.h"
#include "Alignment.h"
#include <QtConcurrent>

namespace audio {
Map Control::sampleJob(const Map &p) {
    auto fail=[](const QString &text)->Map{return {{"error",text}};};
    if(p.contains("from") && p.contains("frame"))return fail("Use seconds or frame, not both");
    const auto source=str(p,"source","track");
    const bool paired=source=="compare";
    const auto comparison=paired?s.lastCompare:Map{};
    auto a=source=="track"?s.current():source=="B"?s.slotB:s.slotA;
    auto b=paired?s.slotB:Map{};
    if(paired && (!s.diff || !comparison.contains("comparedFrames")))return fail("Run auralis_compare first");
    if(p.contains("ticket") && (!paired || str(p,"ticket")!=str(comparison,"ticket")))return fail("Incorrect comparison ticket");
    if(a.isEmpty() || isLive(a) || (paired && (b.isEmpty() || isLive(b))))return fail("Choose a seekable source");
    if(!paired && integer(a,"channels")>24)return fail("Maximum 24 channels");
    const int rate=paired?integer(comparison,"rate"):safeRate(a);
    const int channels=paired?6:std::clamp(integer(a,"channels",2),1,24);
    const qint64 first=paired?qRound64(number(comparison,"begin")*rate):0;
    const qint64 end=paired?first+comparison.value("comparedFrames").toLongLong():qRound64(number(a,"duration")*rate);
    const qint64 frame=p.contains("frame")?p.value("frame").toLongLong():p.contains("from")?qRound64(number(p,"from")*rate):first;
    if(frame<first || frame>=end)return fail("Requested frame outside the source or measured overlap");
    const int requested=int(std::min<qint64>(end-frame,integer(p,"frames",1024)));
    if(!s.beginJob("samples"))return fail("Wait for the current analysis job");
    auto job=s.task;
    const auto ticket=str(s.m_task,"ticket");
    auto window=std::make_shared<PcmWindow>();
    window->meta=Map{{"ticket",ticket},{"source",source},{"id",a["id"]},{"rate",rate},{"format","float32"},
        {"firstFrame",frame},{"from",double(frame)/rate},{"endFrameExclusive",end},{"channels",channels}};
    if(paired) {
        window->meta["columns"]=QStringList{"aL","aR","bL","bR","deltaL","deltaR"};
        window->meta["comparisonTicket"]=comparison.value("ticket");
        window->meta["idB"]=b.value("id");
    } else {
        window->meta["layout"]=a["layout"];
        a["preserveChannels"]=true;
    }
    auto *future=new QFutureWatcher<QString>(this);
    connect(future,&QFutureWatcherBase::finished,this,[this,future,window,job]{
        const auto error=future->result();future->deleteLater();
        if(error.isEmpty() && !job->stop()) {
            windows.prepend(window);
            while(windows.size()>4)windows.removeLast();
            s.m_task["frames"]=window->meta.value("frames");
        }
        s.finishJob(error);
    });
    future->setFuture(QtConcurrent::run(&s.workers,[=]() -> QString {
        try {
            auto stop=[job]{return job->stop();};
            const double start=double(frame)/rate;
            auto &pcm=window->pcm;
            pcm.resize(requested*channels);
            int done=0;
            if(paired) {
                AlignedPair pair(comparison,start,number(comparison,"gainA"),number(comparison,"gainB"));
                if(!pair.open(a,b,stop))return pair.error().isEmpty()?QString("Cannot open A/B"):pair.error();
                Samples x(8192),y(8192),d(8192);
                while(done<requested && !job->checkpoint()) {
                    int need=std::min(requested-done,4096);
                    int got=pair.read(x.data(),y.data(),d.data(),need);
                    if(got<need)return "Input ended before the measured overlap";
                    for(int i=0;i<got;++i) {
                        auto out=pcm.data()+(done+i)*6;
                        std::copy_n(x.data()+2*i,2,out);
                        std::copy_n(y.data()+2*i,2,out+2);
                        std::copy_n(d.data()+2*i,2,out+4);
                    }
                    done+=got;job->percent=done*99/requested;
                }
                if(!pair.error().isEmpty())return pair.error();
            } else {
                Reader reader;
                if(!reader.open(a,rate,start,stop,channels))return reader.error().isEmpty()?QString("Cannot open source"):reader.error();
                while(done<requested && !job->checkpoint()) {
                    int got=reader.read(pcm.data()+done*channels,std::min(requested-done,4096));
                    if(!got)break;
                    done+=got;job->percent=done*99/requested;
                }
                if(!reader.error().isEmpty())return reader.error();
            }
            if(!done)return "No samples at requested position";
            pcm.resize(done*channels);
            window->meta["frames"]=done;
            window->meta["to"]=double(frame+done)/rate;
            return {};
        } catch(const std::exception &e) {return QString::fromUtf8(e.what());}
    }));
    return s.job();
}
}

#include "Studio.h"
#include "Dsd.h"
#include "Acoustics.h"
#include <QtConcurrent>

namespace audio {
QString Studio::cachePath(const Map &t) const {
    auto uid=str(t,"id");
    static const QRegularExpression safe("^[a-zA-Z0-9_-]{1,64}$");
    if(!safe.match(uid).hasMatch()) return {};
    return directory+"/cache/"+uid+".az";
}
void Studio::clearCache() {
    QDir cache(directory+"/cache");
    const auto names=cache.entryList({"*.az"},QDir::Files|QDir::NoSymLinks);
    int removed=0;
    for(auto &name:names) if(cache.remove(name)) ++removed;
    emit message(trText("已清除分析缓存","Analysis cache cleared")+QString(" · %1").arg(removed));
}
void Studio::queueAnalysis() {
    if(!compareOn && !isLive(m_current) && !m_current.isEmpty() && flag(m_prefs,"autoAnalyze",true)) analysisTimer.start(320);
}
void Studio::requestScales() {
    if(!full || full->scales || task || !beginJob("scales")) return;
    auto job=task;
    auto source=full;
    auto path=flag(m_prefs,"cache",true)?cachePath(source->track):QString{};
    if(!path.isEmpty())path.insert(path.size()-3,"_scales");
    auto future=new QFutureWatcher<ScalePtr>(this);
    connect(future,&QFutureWatcher<ScalePtr>::finished,this,[this,future,job,source]{
        auto result=future->result();
        future->deleteLater();
        if(!job->stop() && source==full && result->error.isEmpty()) {
            result->ticket=str(m_task,"ticket");
            source->scales=result;
            emit reportChanged();
        }
        finishJob(result->error);
    });
    future->setFuture(QtConcurrent::run(&workers,[source,path,job]{
        return makeScales(source->track,source->rate,source->frames,integer(source->options,"channel"),path,job);
    }));
}
bool Studio::beginJob(const QString &type) {
    if(task) {emit message(trText("请等待当前任务完成或取消任务","Finish or cancel the active task first"));return false;}
    task=std::make_shared<Job>();taskType=type;
    m_task={{"ticket",newId()},{"type",type},{"trackId",id()},{"progress",0},{"paused",false},{"active",true}};
    jobTimer.start(95);emit jobChanged();return true;
}
void Studio::updateJob() {
    if(!task) return;
    int progress=task->percent.load();
    if(taskType=="batch" && batchCount) {
        progress=100*completed;
        for(const auto &job:std::as_const(batchJobs))progress+=job->percent.load();
        progress/=batchCount;
        m_task["number"]=std::min(completed+1,batchCount);
        m_task["workers"]=batchJobs.size();
        if(!batchStats.isEmpty() && batchCommit.elapsed()>=450)flushBatch();
    }
    if(taskType=="markers" && batchCount) progress=(100*task->finishedItems+progress)/batchCount;
    if(taskType=="benchmark") {
        int n=std::max(1,integer(m_task,"total"));
        int i=task->finishedItems.load();
        progress=std::min(100,(100*i+progress)/n);
        m_task["number"]=std::min(i+1,n);
    }
    if(taskType=="sweep")progress=std::max(progress,integer(m_task,"progress"));
    m_task["progress"]=progress;m_task["paused"]=task->paused.load();emit jobChanged();
}
void Studio::measureMarkers() {
    auto source=m_current;
    auto regions=markers();
    regions.removeIf([](const QVariant &v){auto r=v.toMap();return number(r,"to")<=number(r,"from");});
    if(isLive(source) || source.isEmpty() || regions.isEmpty()) {
        emit message(trText("先选取时间范围，再保存为标记","Save one or more selected ranges as markers first"));
        return;
    }
    if(!beginJob("markers"))return;
    auto job=task;
    auto options=analysisOptions();
    batchCount=int(regions.size());
    auto future=new QFutureWatcher<List>(this);
    connect(future,&QFutureWatcher<List>::finished,this,[this,future,job,source]{
        auto results=future->result();future->deleteLater();
        if(!job->stop() && id()==str(source,"id")) {
            auto marks=markers();
            int count=0;
            for(auto &item:marks) {
                auto original=item.toMap();
                if(number(original,"to")<=number(original,"from"))continue;
                for(const auto &record:std::as_const(results)) {
                    auto row=record.toMap();
                    if(number(row,"from")==number(original,"from") && number(row,"to")==number(original,"to")
                        && str(row,"label")==str(original,"label")) {
                        item=record;
                        count+=row.contains("metrics");break;
                    }
                }
            }
            annotations[id()]=marks;
            emit markersChanged();scheduleSave();
            emit message(trText("已测量标记区域","Marked ranges measured")+QString(" · %1 / %2").arg(count).arg(batchCount));
        }
        finishJob();
    });
    future->setFuture(QtConcurrent::run(&workers,[source,options,regions,job]()mutable{
        List result;
        for(const auto &v:std::as_const(regions)) {
            if(job->checkpoint()) break;
            auto r=v.toMap();
            options["begin"]=r["from"];options["end"]=r["to"];
            auto report=analyze(source,options,job);
            r.remove("metrics");r.remove("error");r["options"]=options;
            if(report && report->valid())r["metrics"]=report->stats;
            else r["error"]=report?report->error:QString("No data");
            result.append(r);
            job->percent=0;++job->finishedItems;
        }
        return result;
    }));
}
void Studio::finishJob(const QString &error) {
    const bool cancelled=task && task->stop();
    auto done=m_task;
    done["active"]=false;done["paused"]=false;done["cancelled"]=cancelled;
    if(!cancelled && error.isEmpty())done["progress"]=100;
    if(!cancelled && !error.isEmpty())done["error"]=error;
    jobTimer.stop();task.reset();taskType.clear();
    m_task.clear();emit jobChanged();
    emit jobFinished(done);
    if(!error.isEmpty() && !cancelled) notifyError(trText("任务失败","Task failed")+" · "+error);
    backlog.clear();batchCount=completed=0;
    batchJobs.clear();batchStats.clear();batchOptions.clear();
}
void Studio::cancelJob() {
    if(!task) return;
    for(auto &job:batchJobs){job->cancelled=true;job->paused=false;}
    task->cancelled=true;task->paused=false;m_task["cancelling"]=true;emit jobChanged();
}
void Studio::pauseJob(){
    if(taskType=="sweep"){emit message(trText("扫频采集必须连续进行，可取消","Cancel a sweep to stop acquisition"));return;}
    if(!task || task->stop())return;
    task->paused=!task->paused;
    for(auto &job:batchJobs)job->paused=task->paused.load();
    updateJob();
}
void Studio::analyzeNow(bool selection,bool force) {
    if(isLive(m_current) || m_current.isEmpty()) {emit message(trText("请选择本地文件或测试信号","Choose a local file or test signal"));return;}
    if(selection && m_to<=m_from) {emit message(trText("在波形上拖动选取一段音频","Drag on the waveform to select audio"));return;}
    if(!beginJob(selection?"region":"full")) return;
    analysisTimer.stop();
    auto t=m_current,opt=analysisOptions();
    if(selection){opt["begin"]=m_from;opt["end"]=m_to;}
    const QString cache=selection || !flag(m_prefs,"cache") ? QString{} : cachePath(t);
    auto job=task;
    auto future=new QFutureWatcher<Report>(this);
    connect(future,&QFutureWatcher<Report>::finished,this,[this,future,job,selection,opt,t]{
        future->deleteLater();
        auto r=future->result();
        bool valid=job==task && !job->stop() && id()==str(t,"id");
        if(selection && (number(opt,"begin")!=m_from || number(opt,"end")!=m_to)) valid=false;
        if(valid && r && r->valid()) applyReport(r,selection);
        finishJob(valid && r?r->error:QString());
        if(!valid && !full && (id()!=str(t,"id") || opt!=analysisOptions())) queueAnalysis();
    });
    future->setFuture(QtConcurrent::run(&workers,[job,t,opt,cache,force]{
        if(!force && !cache.isEmpty()) {
            if(auto stored=Analysis::load(cache,t,opt)) {job->percent=100;return stored;}
        }
        auto result=analyze(t,opt,job);
        if(result && result->valid() && !cache.isEmpty() && !job->stop()) result->store(cache);
        return result;
    }));
}
void Studio::applyReport(const Report &r,bool selection) {
    r->ticket=str(m_task,"ticket");
    r->selectBand(number(m_prefs,"low"),number(m_prefs,"high"));
    if(selection) {
        selected=r;emit regionChanged();emit message(trText("选区测量已完成","Selection measured"));return;
    }
    full=r;emit reportChanged();
    if(integer(r->options,"channel")==0 && number(r->options,"high")==0 && number(r->options,"low")==0) {
        m_library.updateStats(str(r->track,"id"),r->stats);
        m_current["metrics"]=r->stats;
        emit currentChanged();
    }
}
void Studio::analyzeBatch(bool filtered) {
    QStringList ids;
    if(filtered) ids=m_library.visibleIds();
    else for(const auto &v:m_queue) if(isFile(v.toMap())) ids<<str(v.toMap(),"id");
    batchTracks(std::move(ids));
}
void Studio::analyzeTrack(const QString &uid) {
    batchTracks({uid});
}
void Studio::batchTracks(QStringList ids) {
    ids.removeDuplicates();
    ids.removeIf([this](const QString &id){const auto t=m_library.entry(id);return !isFile(t) || flag(t,"missing");});
    if(ids.isEmpty()) {emit message(trText("没有可分析的本地文件","No local files to analyze"));return;}
    if(!beginJob("batch")) return;
    backlog=ids;batchCount=int(backlog.size());completed=0;
    m_task["failed"]=0;m_task["total"]=batchCount;
    batchOptions=analysisOptions();
    batchOptions["channel"]=0;batchOptions["low"]=0.;batchOptions["high"]=0.;
    int automatic=std::clamp(QThread::idealThreadCount()/4,1,3);
    auto count=integer(m_prefs,"batchWorkers");
    batchParallel=std::clamp(count?count:automatic,1,std::min(4,workers.maxThreadCount()-1));
    batchCommit.start();
    launchBatchItem();
}
void Studio::flushBatch() {
    if(batchStats.isEmpty())return;
    m_library.storeBatchStats(batchStats);
    bool modified=false;
    for(auto &row:m_queue) {
        auto uid=str(row.toMap(),"id");
        if(batchStats.contains(uid)) {row=m_library.entry(uid);modified=true;}
    }
    if(modified) {syncList();emit queueChanged();}
    if(batchStats.contains(id())) {
        m_current["metrics"]=batchStats.value(id());setDsdOptions(m_current,m_prefs);emit currentChanged();
    }
    bool changed=false;
    for(auto *slot:{&slotA,&slotB})if(batchStats.contains(str(*slot,"id"))) {
        *slot=m_library.entry(str(*slot,"id"));setDsdOptions(*slot,m_prefs);changed=true;
    }
    if(changed)emit compareChanged();
    batchStats.clear();batchCommit.restart();
}
void Studio::launchBatchItem() {
    if(!task || taskType!="batch")return;
    while(!task->stop() && !backlog.isEmpty() && batchJobs.size()<batchParallel) {
        auto t=m_library.entry(backlog.takeFirst());
        setDsdOptions(t,batchOptions);
        if(t.isEmpty()) {++completed;m_task["failed"]=integer(m_task,"failed")+1;continue;}
        m_task["item"]=displayName(t,english());
        auto job=std::make_shared<Job>();
        job->paused=task->paused.load();
        batchJobs.append(job);
        auto path=flag(m_prefs,"cache")?cachePath(t):QString{};
        auto future=new QFutureWatcher<Report>(this);
        connect(future,&QFutureWatcher<Report>::finished,this,[this,future,job,t]{
            auto r=future->result();future->deleteLater();
            batchJobs.removeOne(job);++completed;
            const auto uid=str(t,"id");
            const auto now=m_library.entry(uid);
            if(!job->stop() && r && r->valid() && !now.isEmpty() && now.value("stamp")==t.value("stamp")) {
                batchStats[uid]=r->stats;
                emit batchItemReady(uid,r->stats);
                if(uid==id() && batchOptions==analysisOptions()) {
                    r->ticket=str(m_task,"ticket");full=r;emit reportChanged();
                }
                if(batchStats.size()>=24)flushBatch();
            } else if(!job->stop())m_task["failed"]=integer(m_task,"failed")+1;
            launchBatchItem();
        });
        auto priority=integer(m_prefs,"batchPriority")?QThread::NormalPriority:QThread::LowPriority;
        future->setFuture(QtConcurrent::run(&workers,[job,t,opt=batchOptions,path,priority]()->Report {
            QThread *worker=QThread::currentThread();
            auto previous=worker->priority();
            worker->setPriority(priority);
            auto reset=qScopeGuard([worker,previous]{
                worker->setPriority(previous==QThread::InheritPriority?QThread::NormalPriority:previous);
            });
            try {
                if(job->checkpoint())return {};
                if(!path.isEmpty())if(auto cached=Analysis::load(path,t,opt))return cached;
                auto r=analyze(t,opt,job);
                if(!job->stop() && !path.isEmpty() && r && r->valid())r->store(path);
                return r;
            } catch(const std::exception &x) {qWarning()<<"Batch:"<<x.what();return {};}
        }));
    }
    if(!batchJobs.isEmpty()) {updateJob();return;}
    flushBatch();
    m_library.commitChanges();
    if(!task->stop() && batchCount==1)emit message(integer(m_task,"failed")?trText("分析未完成","Analysis failed"):trText("歌曲分析完成","Track analysis complete"));
    else if(!task->stop())emit message(trText("批量分析完成","Batch complete")+QString(" · %1 / %2").arg(completed-integer(m_task,"failed")).arg(batchCount));
    finishJob();
}
void Studio::zoom(double at,double length) {
    if(!full || length<=0 || length*full->rate>262144 || !full->exact.empty()) return;
    if(zoomJob) zoomJob->cancelled=true;
    auto job=zoomJob=std::make_shared<Job>();
    auto future=new QFutureWatcher<Clip>(this);
    connect(future,&QFutureWatcher<Clip>::finished,this,[this,future,job,at]{
        future->deleteLater(); if(job->stop() || job!=zoomJob) return;
        zoomSamples=future->result();zoomBegin=at;emit zoomChanged();
    });
    future->setFuture(QtConcurrent::run(&workers,[t=m_current,at,length,job]{
        return excerpt(t,0,at,length,[job]{return job->stop();});
    }));
}
Map Studio::inspect(double time,double freq,bool useDetail) const {
    if(!full) return {};
    int rate=full->rate;
    qint64 frame=qRound64(time*rate);
    const auto &samples=full->exact.empty()?zoomData().pcm:full->exact;
    qint64 index=frame-qRound64((full->exact.empty()?zoomTime():0)*rate);
    Map out{{"sample",frame},{"time",time},{"hz",freq}};
    if(index>=0 && index*2+1<qint64(samples.size())) {
        out["l"]=samples[index*2];out["r"]=samples[index*2+1];
    }
    bool detailed=useDetail && detail && detail->covers(time,time);
    const auto &img=detailed?detail->heat:full->heat;
    if(!img.isNull() && freq>=0) {
        auto position=detailed?(time-detail->begin)/(detail->end-detail->begin):time/std::max(1.e-9,full->end);
        int x=std::clamp(int(position*img.width()),0,img.width()-1);
        int y=std::clamp(img.height()-1-qRound((img.height()-1)*std::log1p(freq/40.)/std::log1p(rate/80.)),0,img.height()-1);
        out["db"]=detailed?reinterpret_cast<const quint16*>(img.constScanLine(y))[x]*144./65535.-144.:img.constScanLine(y)[x]*144./255.-144.;
    }
    return out;
}
Map Studio::compare() const {
    return {{"a",slotA},{"b",slotB},{"result",lastCompare},{"listening",compareOn},{"branch",audible},
        {"round",roundActive},{"correct",correct},{"trials",trials},{"probability",binomialTail(correct,trials)},{"statistics",abxStatistics(correct,trials)},{"log",trialLog}};
}
void Studio::slotTrack(int which,int row) {
    if(row>=0 && row<m_queue.size()) setSlot(which,m_queue.at(row).toMap());
}
void Studio::slotCurrent(int which) {setSlot(which,m_current);}
void Studio::setSlot(int which,const Map &t) {
    if(isLive(t) || t.isEmpty()) {emit message(trText("请选择可定位的音频","Select a seekable source"));return;}
    if(taskType=="compare") cancelJob();
    leaveCompare();
    auto &slot=which?slotB:slotA;
    slot=t;setDsdOptions(slot,m_prefs);
    resetCompare();scheduleSave();
}
void Studio::resetTrial() {
    roundActive=false;hidden=0;correct=trials=0;trialLog.clear();audible="A";engine.select(0);
    emit compareChanged();emit currentChanged();
}
void Studio::resetCompare() {diff.reset();lastCompare.clear();resetTrial();emit compareChanged();}
void Studio::runCompare(const Map &options) {
    if(slotA.isEmpty() || slotB.isEmpty()) {emit message(trText("先指定 A 和 B","Assign A and B first"));return;}
    if(!beginJob("compare")) return;
    leaveCompare();resetCompare();
    auto job=task;
    auto opts=options;
    setDsdOptions(slotA,m_prefs);setDsdOptions(slotB,m_prefs);
    opts["lufsA"]=number(slotA.value("metrics").toMap(),"lufs",-180);
    opts["lufsB"]=number(slotB.value("metrics").toMap(),"lufs",-180);
    auto future=new QFutureWatcher<DiffPtr>(this);
    connect(future,&QFutureWatcher<DiffPtr>::finished,this,[this,job,future,options]{
        future->deleteLater();auto data=future->result();
        if(!job->stop() && data->error.isEmpty()) {
            diff=data;lastCompare=diff->results;lastCompare["settings"]=options;
            lastCompare["ticket"]=m_task.value("ticket");emit compareChanged();
            emit message(trText("对比计算完成","Comparison complete"));
        }
        finishJob(data->error);
    });
    future->setFuture(QtConcurrent::run(&workers,[a=slotA,b=slotB,opts,job]{return compareTracks(a,b,opts,job);}));
}
void Studio::listen(const QString &branch) {
    if(slotA.isEmpty() || slotB.isEmpty() || (branch=="X" && !roundActive) || (roundActive && branch=="Δ")) return;
    const bool first=!compareOn;
    if(first) {
        savedTransport={{"position",m_position},{"loop",m_loop},{"a",m_a},{"b",m_b},{"from",m_from},{"to",m_to}};
        stop();compareOn=true;
        m_current=slotA;m_position=number(lastCompare,"begin",std::max(0.,-number(lastCompare,"offset")));
        m_loop=false; m_a=m_b=-1; m_from=m_to=0;
        refreshCurrent();
    }
    audible=branch;
    engine.select(branch=="X"?hidden:branch=="B"?1:branch=="Δ"?2:0);
    if(m_status!=1) play();
    emit currentChanged();emit compareChanged();emit metersChanged();emit deviceChanged();
}
void Studio::blindAction(const QString &action) {
    if(action=="reset") {resetTrial();scheduleSave();return;}
    if(action=="start") {
        if(roundActive || slotA.isEmpty() || slotB.isEmpty()) return;
        hidden=chooseBlindSource(*QRandomGenerator::global());
        roundActive=true;listen("X");
    } else if((action=="A" || action=="B") && roundActive) {
        bool hit=(action=="B")==bool(hidden);
        ++trials;if(hit)++correct;
        trialLog.prepend(Map{{"trial",trials},{"answer",action},{"actual",hidden?"B":"A"},{"correct",hit},
            {"date",QDateTime::currentDateTime().toString(Qt::ISODate)}});
        roundActive=false;audible="A";engine.select(0);
        emit message(hit?trText("判断正确","Correct"):trText("判断错误","Incorrect"));
        emit currentChanged();scheduleSave();
    } else if(action=="abort") {roundActive=false;audible="A";engine.select(0);emit currentChanged();}
    emit compareChanged();emit metersChanged();emit deviceChanged();
}
void Studio::leaveCompare() {
    if(!compareOn) return;
    stop();compareOn=false;roundActive=false;audible="A";engine.select(0);
    m_current=m_index>=0&&m_index<m_queue.size()?m_queue.at(m_index).toMap():Map{};
    m_position=number(savedTransport,"position");m_loop=flag(savedTransport,"loop");
    m_a=number(savedTransport,"a",-1);m_b=number(savedTransport,"b",-1);
    m_from=number(savedTransport,"from");m_to=number(savedTransport,"to");savedTransport.clear();
    refreshCurrent();emit compareChanged();
}
Map Studio::sweepInfo(const Map &options) const {
    auto plan=sweepPlan(options);
    // Resolve the default endpoints once. Do not silently switch to a new
    // output during the countdown if the system default or a cable changes.
    auto endpoint=[](const List &devices,const QString &selected) {
        for(const auto &v:devices) {
            const auto m=v.toMap();
            if(str(m,"id").startsWith("asio:"))continue;
            if(selected.isEmpty()?flag(m,"default"):str(m,"id")==selected)return str(m,"id");
        }
        return QString{};
    };
    const auto input=endpoint(m_inputs,str(options,"inputDevice")),output=endpoint(m_outputs,str(options,"outputDevice"));
    plan["inputDevice"]=input;plan["outputDevice"]=output;
    plan["effectiveLevel"]=number(plan,"level")+bounded(m_prefs,"volume",-12.,-80.,0.);
    plan["countdownSeconds"]=2;
    QString blocked;
    if(blind() || compareOn || m_status || m_dsdMode)
        blocked=trText("请停止播放、退出对比并选择 PCM","Stop playback, leave comparison and select PCM");
    else if(flag(m_prefs,"mute") || number(m_prefs,"volume")<=-80.)
        blocked=trText("当前为静音，请手动检查音量","Muted. Check the volume manually");
    else if(input.isEmpty() || output.isEmpty())
        blocked=trText("请选择可用的 WASAPI 输入与输出","Choose active WASAPI input and output devices");
    plan["blocked"]=blocked;
    return plan;
}
void Studio::measure(const Map &opt) {
    const bool liveSweep=integer(opt,"type")==6 && flag(opt,"liveSweep");
    auto options=opt;
    if(liveSweep) {
        const auto plan=sweepInfo(opt);
        if(!str(plan,"blocked").isEmpty()){notifyError(str(plan,"blocked"));return;}
        options["level"]=plan["effectiveLevel"];
        options["inputDevice"]=plan["inputDevice"];
        options["outputDevice"]=plan["outputDevice"];
        options["from"]=0.;
    }
    if(!beginJob(liveSweep?"sweep":"measure")) return;
    auto job=task;
    Map t=flag(opt,"useGenerator")?toneTrack(m_generator):m_current;
    if(!liveSweep && (isLive(t) || t.isEmpty())) {finishJob(trText("请先加载测量文件","Load a measurement file"));return;}
    auto ir=std::make_shared<Samples>();
    auto future=new QFutureWatcher<Map>(this);
    connect(future,&QFutureWatcher<Map>::finished,this,[this,future,job,t,liveSweep,ir,opt]{
        auto result=future->result();future->deleteLater();
        if(!job->stop() && !result.contains("error")) {
            measuredImpulse=ir->empty()?nullptr:ir;
            m_measurement=result;
            m_measurement["impulseReady"]=bool(measuredImpulse);
            m_measurement["settings"]=opt;
            m_measurement["title"]=liveSweep?str(result.value("sweep").toMap(),"input"):displayName(t,english());
            m_measurement["ticket"]=m_task.value("ticket");
            emit measurementChanged();scheduleSave();
        }
        finishJob(str(result,"error"));
    });
    future->setFuture(QtConcurrent::run(&workers,[t,options,job,ir]{return testSignal(t,options,job,ir.get());}));
}
}

#include "Studio.h"
#include "DspAutomation.h"
#include "Dsd.h"
#include "Vst.h"
#include "Encoder.h"
#include "AsioPort.h"
#include <QtConcurrent>
#include <QDesktopServices>
#include <QGuiApplication>
#include <windows.h>
#include <psapi.h>
#include <QQuickWindow>
extern "C" {
#include <libavutil/avutil.h>
}
#include <shlobj.h>
#include <spdlog/spdlog.h>

namespace audio {
namespace {
Map defaults() {
    return {{"language","zh"},
#ifndef AURALIS_LITE
        {"aiBackend",0},{"aiVram",0},{"aiOverlap",25},{"aiChunk",0},{"aiPrecision",0},
#endif
        {"theme",0},{"highContrast",false},{"accent","#62c9d4"},{"space",2},{"volume",-12.},{"mute",false},
        {"mode",0},{"restore",true},{"watch",true},{"autoplay",false},{"hotkeys",false},{"mediaKeys",true},
        {"openPlayer",true},{"spinCover",true},{"artBackdrop",true},{"lyricSize",26},{"lyricTranslation",true},
        {"lyricCenter",false},{"crossfade",0.},{"miniTop",true},{"playerArt",0},
        {"miniFrame",""},{"captionsFrame",""},{"captionSize",30},{"captionColor",0},{"captionShade",1},
        {"device",""},{"exclusive",false},{"exactPcm",false},{"outRate",0},{"outBits",0},{"buffer",50},{"streamBuffer",120},{"multichannel",true},
        {"dsdPcmRate",176400},{"dsdGain",0.},{"dsdLowpass",40000},
        {"asioOut",0},{"asioIn",0},{"asioFrames",0},
        {"resampler",1},{"cutoff",.955},{"dither",true},{"speed",1.},{"pitch",0.},{"normalization",0},
        {"target",-16.},{"avoidClip",true},{"fft",8192},{"window",0},{"fps",30},{"channel",0},{"tap",0},{"tapNode",""},
        {"log",true},{"hold",true},{"decay",1.5},{"smooth",80.},{"average",1},{"floor",-108.},{"top",0.},
        {"minHz",20.},{"maxHz",20000.},{"octaves",3},{"palette",0},{"overlay",0},{"scopeMs",22.},{"trigger",false},
        {"refLine",-18.},{"showRef",false},{"crosshair",true},{"historySec",8.},{"autoScale",true},
        {"analysisFft",4096},{"analysisWindow",0},{"overlap",4},{"silentDb",-60.},{"autoAnalyze",true},{"ambix",false},
        {"cache",true},{"batchWorkers",0},{"batchPriority",0},{"analysisChannel",0},{"low",0.},{"high",0.},{"audioBits",24},{"audioRate",0},{"audioCodec","wav"},{"audioKbps",192},
        {"deviceFollow",true},{"resumeEndpoint",false},{"showTips",true},{"languageVersion",1},{"meterZoom",1.},{"textScale",1.}};
}
Map defaultGenerator() {
    return {{"kind",1},{"freq",997.},{"end",18000.},{"level",-18.},{"seconds",30.},{"rate",48000},
            {"phase",0.},{"period",1.},{"route",0}};
}
// Persistent preferences are a versioned schema. Unknown fields and invalid
// types never become live bindings, even for projects saved on another PC.
Map preferences(const Map &stored,const Map &current,bool project) {
    auto p=defaults();
    for(auto it=p.begin();it!=p.end();++it) {
        auto x=stored.value(it.key(),current.value(it.key()));
        if(!x.isValid() || x.isNull())continue;
        switch(it.value().typeId()) {
            case QMetaType::Bool:if(x.typeId()==QMetaType::Bool)it.value()=x.toBool();break;
            case QMetaType::Int:it.value()=integer(stored,it.key(),current.value(it.key(),it.value()).toInt());break;
            case QMetaType::Double:it.value()=number(stored,it.key(),current.value(it.key(),it.value()).toDouble());break;
            case QMetaType::QString:if(x.typeId()==QMetaType::QString)it.value()=x.toString();break;
        }
    }
    if(project)for(auto key:{"language",
#ifndef AURALIS_LITE
        "aiBackend","aiVram","aiOverlap","aiChunk","aiPrecision",
#endif
        "theme","highContrast","accent","textScale","openPlayer","spinCover","artBackdrop","lyricSize","lyricTranslation",
        "lyricCenter","crossfade","miniTop","playerArt","miniFrame","captionsFrame","captionSize","captionColor","captionShade","device","exclusive","exactPcm","outRate","outBits","buffer",
        "multichannel","deviceFollow","resumeEndpoint","asioIn","asioOut","asioFrames","streamBuffer","mediaKeys","hotkeys","volume","mute","watch",
        "restore","autoAnalyze","autoplay","cache","batchWorkers","batchPriority","showTips"})p[key]=current.value(key);
    if(str(p,"language")!="en")p["language"]="zh";
    if(!QRegularExpression("^#[0-9a-fA-F]{6}$").match(str(p,"accent")).hasMatch())p["accent"]="#62c9d4";
    if(Encoder::extension(str(p,"audioCodec")).isEmpty())p["audioCodec"]="wav";
    auto clamp=[&](const char *name,double low,double high) {
        double v=std::clamp(number(p,name),low,high);
        p[name]=p.value(name).typeId()==QMetaType::Int?QVariant(int(v)):QVariant(v);
    };
    auto choice=[&](const char *name,std::initializer_list<int> options){
        if(std::find(options.begin(),options.end(),integer(p,name))==options.end())p[name]=defaults().value(name);
    };
#ifndef AURALIS_LITE
    clamp("aiBackend",0,3);clamp("aiVram",0,65536);clamp("aiOverlap",5,75);choice("aiChunk",{0,2,4,8});clamp("aiPrecision",0,2);
#endif
    clamp("theme",0,2);clamp("space",0,7);clamp("mode",0,3);clamp("volume",-80,0);
    clamp("captionSize",18,46);clamp("captionColor",0,4);clamp("captionShade",0,3);
    for(auto key:{"miniFrame","captionsFrame"})if(str(p,key).size()>512)p[key]="";
    clamp("crossfade",0,8);clamp("lyricSize",16,42);clamp("playerArt",0,1);
    clamp("asioIn",0,255);clamp("asioOut",0,255);clamp("textScale",.92,1.16);
    clamp("streamBuffer",20,800);clamp("buffer",10,300);clamp("resampler",0,2);clamp("cutoff",.8,.995);
    clamp("speed",.5,2);clamp("pitch",-12,12);clamp("normalization",0,3);clamp("target",-30,-8);
    clamp("minHz",1,191999);clamp("maxHz",number(p,"minHz")+1,192000);
    clamp("low",0,383999);clamp("high",0,384000);
    if(number(p,"high")<=number(p,"low"))p["high"]=0.;
    clamp("fft",512,65536);clamp("analysisFft",512,65536);
    p["fft"]=fftSize(integer(p,"fft"));p["analysisFft"]=fftSize(integer(p,"analysisFft"));
    for(auto name:{"window","analysisWindow"})clamp(name,0,5);
    for(auto name:{"channel","analysisChannel","palette","batchWorkers"})clamp(name,0,4);
    for(auto name:{"overlay","average"})clamp(name,0,2);
    clamp("tap",0,26);
    clamp("batchPriority",0,1);clamp("silentDb",-100,-20);clamp("fps",10,90);clamp("decay",0,60);
    clamp("smooth",0,600);clamp("refLine",-150,6);clamp("historySec",2,20);clamp("scopeMs",1,100);
    clamp("top",-36,24);clamp("floor",-180,-60);clamp("meterZoom",.5,16);
    choice("dsdPcmRate",{88200,176400,352800});choice("dsdLowpass",{30000,40000,50000,70000});clamp("dsdGain",-6,6);
    choice("outRate",{0,44100,48000,88200,96000,176400,192000,352800,384000});
    choice("audioRate",{0,32000,44100,48000,88200,96000,176400,192000,352800,384000});
    choice("audioKbps",{96,128,160,192,224,256,320});choice("audioBits",{16,24,32});
    choice("outBits",{0,16,24,32});choice("octaves",{1,3,6,12});choice("overlap",{1,2,4,8});
    choice("asioFrames",{0,32,64,128,256,512,1024,2048,4096});
    return p;
}
Map generatorOptions(const Map &input) {
    auto p=defaultGenerator();
    auto fix=[&](const char *key,double lo,double hi) {
        auto x=bounded(input,key,number(p,key),lo,hi);
        p[key]=p.value(key).typeId()==QMetaType::Int?QVariant(int(x)):QVariant(x);
    };
    fix("kind",0,14);fix("route",0,4);fix("level",-120,0);fix("rate",8000,384000);
    fix("freq",.01,192000);fix("end",.01,192000);fix("seconds",.1,3600);fix("period",.001,3600);fix("phase",-180,180);
    return p;
}
bool keyIn(const QString &key,const char *keys) {return QString::fromLatin1(keys).split(' ').contains(key);}
}
Studio::Studio(QString dir,QObject *p):QObject(p),directory(std::move(dir)),m_library(directory,this) {
    // Keep an active line mounted when artwork, play counts or lyric offset change.
    connect(this,&Studio::currentChanged,this,[this,previous=List{}]() mutable {
        const auto next=lyrics();
        if(previous==next)return;
        previous=next;emit lyricsChanged();
    });
    sleepTimer.setInterval(500);
    connect(&sleepTimer,&QTimer::timeout,this,[this]{
        if(!sleepDeadline.hasExpired()) {emit sleepChanged();return;}
        sleepTimer.stop();emit sleepChanged();
        reconnectDevice.clear();
        if(m_status==1)pause();
        emit message(trText("定时播放已结束","Sleep timer finished"));
    });
    workers.setMaxThreadCount(std::clamp(QThread::idealThreadCount()/3,2,6));
    workers.setExpiryTimeout(10000);
    meterPool.setMaxThreadCount(1);
    meterPool.setExpiryTimeout(30000);
    connect(&meterJob,&QFutureWatcher<LivePtr>::finished,this,[this]{
        meterBusy=false;
        if(meterRevision!=submittedRevision || !m_status)return;
        live=meterJob.result();
        if(!live)return;
        live->title=displayName(m_current,english());live->position=m_position;
        if(lastTick.isValid())live->values["refreshMs"]=lastTick.restart();
        emit metersChanged();
    });
    QDir(directory).mkpath("cache");
    m_prefs=defaults();m_dsp=defaultDsp();m_generator=defaultGenerator();
    m_testSignals={toneTrack(),toneTrack(Map{{"kind",1},{"freq",997.},{"level",-18.},{"seconds",30.}}),
        toneTrack(Map{{"kind",9},{"freq",20.},{"end",20000.},{"level",-18.},{"seconds",20.}}),
        toneTrack(Map{{"kind",6},{"route",4},{"level",-12.},{"seconds",30.}}),
        toneTrack(Map{{"kind",10},{"freq",18000.},{"end",19000.},{"level",-18.},{"seconds",15.}})};
    for(int i=1;i<m_testSignals.size();++i) {auto v=m_testSignals[i].toMap();v["id"]=QString("test%1").arg(i);m_testSignals[i]=v;}
    auto stored=m_library.session();
    restore(stored,false);
    readAnalyzers();
    connect(this,&Studio::dspChanged,this,[this]{
        if(!m_nodes.isEmpty())emit nodesChanged();
        if(profiling())profile(true,true);
    });
    connect(&m_library,&Catalog::imported,this,[this](const QStringList &ids,int action) {
        receiveTracks(ids,action);
        if(action==4 && !ids.isEmpty()) {
            auto text=ids.size()==1?trText("已打开","Opened")+" · "+displayName(m_current,english()):
                trText("已打开 %1 首","Opened %1 tracks").arg(ids.size());
            if(integer(m_prefs,"space")==0 && m_library.indexOf(ids.first())<0)
                text+=trText("。曲目已在队列中，当前筛选条件将其隐藏。"," · In the queue, hidden by the current library filter.");
            emit message(text);
        }
    });
    connect(&m_library,&Catalog::warning,this,&Studio::notifyError);
    connect(&engine,&Engine::dspFailed,this,[this](int serial,const QString &error){
        if(serial!=sessionId)return;
        if(error.startsWith("Effect|"))pluginIssue(error);
        else notifyError(trText("DSP 更新失败，继续使用上一次设置","DSP update failed, keeping previous settings")+" · "+error);
    });
    connect(&engine,&Engine::pluginState,this,[this](int serial,const QString &key,const QByteArray &state){
        if(serial==sessionId)saveEffectState(key,state);
    });
    connect(&m_library,&Catalog::updated,this,[this](const QString &uid) {
        const auto entry=m_library.entry(uid);
        if(entry.isEmpty()) {cachedLists.clear();scheduleSave();return;}
        bool updated=false;
        for(auto &item:m_queue) if(str(item.toMap(),"id")==uid) {item=entry;updated=true;}
        if(updated) {syncList();emit queueChanged();}
        if(id()==uid) {
            bool modified=entry.value("stamp")!=m_current.value("stamp");
            if(entry.value("lyricRev")!=m_current.value("lyricRev"))m_lyrics=m_library.lyricsFor(entry,&m_lyricSource);
            m_current=entry;setDsdOptions(m_current,m_prefs);emit currentChanged();
            if(modified) refreshCurrent();
        }
        bool slotChanged=false;
        for(auto *slot:{&slotA,&slotB})if(str(*slot,"id")==uid) {
            *slot=entry;setDsdOptions(*slot,m_prefs);slotChanged=true;
        }
        if(slotChanged)emit compareChanged();
    });
    connect(&m_library,&Catalog::reloaded,this,[this]{
        // One pass for the entire batch, including inactive playlists.
        auto refresh=[this](Map &value) {
            if(!isFile(value))return false;
            auto newer=m_library.entry(str(value,"id"));
            if(newer.isEmpty() || newer==value)return false;
            value=std::move(newer);return true;
        };
        syncList();
        bool changed=false;
        for(int n=0;n<lists.size();++n) {
            auto list=lists.at(n).toMap();
            auto tracks=list.value("tracks").toList();
            bool dirty=false;
            for(int i=0;i<tracks.size();++i) {
                auto t=tracks.at(i).toMap();
                if(refresh(t)) {tracks[i]=t;dirty=true;}
            }
            if(!dirty)continue;
            list["tracks"]=tracks;lists[n]=list;
            if(n==m_listIndex) {m_queue=tracks;changed=true;}
        }
        if(changed) {emit queueChanged();planNext();}
        if(refresh(slotA) | refresh(slotB)) {
            setDsdOptions(slotA,m_prefs);setDsdOptions(slotB,m_prefs);emit compareChanged();
        }
        const auto old=m_current;
        if(refresh(m_current)) {
            setDsdOptions(m_current,m_prefs);
            if(old.value("stamp")!=m_current.value("stamp") || old.value("bytes")!=m_current.value("bytes")
                || number(old,"duration")!=duration() || flag(old,"missing")!=flag(m_current,"missing"))refreshCurrent();
            else {
                if(old.value("lyrics")!=m_current.value("lyrics") || old.value("lyricRev")!=m_current.value("lyricRev") ||
                   old.value("sidecar")!=m_current.value("sidecar") || old.value("sidecarVersion")!=m_current.value("sidecarVersion"))
                    m_lyrics=m_library.lyricsFor(m_current,&m_lyricSource);
                emit currentChanged();
            }
        }
        scheduleSave();
    });
    connect(&engine,&Engine::state,this,[this](int serial,const Map &info){
        if(serial!=sessionId || !m_status) return;
        if(profiling() && !blind()) {
            PerfFrame stats;
            if(engine.performance.latest(stats) && stats.serial==serial && stats.revision==engine.performance.revision.load()) {
                auto result=stats.describe();
                for(auto key:{"underruns","driverUnderruns","driverOverruns","driverResyncs","discontinuities","clockPpm",
                              "clockJitterMs","clockFitSeconds","asio","bufferMs","pluginLatency","buffered"})
                    if(info.contains(key))result[key]=info.value(key);
                result["meterDrops"]=engine.bus.drops.load()-meterDropBase;
                result["position"]=info.value("position");
                result["device"]=info.value("name");
                result["session"]=serial;
                auto point=result;point.remove("stages");point.remove("device");
                point["time"]=number(perfHistory.value(perfHistory.size()-1).toMap(),"time")+stats.elapsed;
                perfHistory.append(point);
                if(perfHistory.size()>150)perfHistory.removeFirst();
                result["timeline"]=perfHistory;
                m_performance=std::move(result);emit performanceChanged();
            }
        }
        const auto previous=m_device.value("effectStatus").toMap(),current=info.value("effectStatus").toMap();
        for(auto it=current.cbegin();it!=current.cend();++it) {
            auto now=it.value().toMap(),old=previous.value(it.key()).toMap();
            if(flag(now,"recovering") && !flag(old,"recovering"))emit issueRecorded("Effect host","Restart after failure",integer(now,"recoveries")+1);
        }
        m_device=info;emit deviceChanged();
        if(m_status==1) {
            m_position=std::max(0.,number(info,"position"));
            if(duration()>0) m_position=std::min(duration(),m_position);
            emit positionChanged();
            if(!started && !flag(info,"waiting") && !compareOn) {
                started=true;listenTime.restart();
                auto item=m_current;
                item["playedAt"]=QDateTime::currentDateTime().toString("yyyy-MM-dd HH:mm");
                m_history.prepend(item);if(m_history.size()>200)m_history.removeLast();
                emit historyChanged();
                m_library.registerPlay(id(),0,true);
                scheduleSave();
            }
        }
    });
    connect(&engine,&Engine::advanced,this,[this](int serial,const QString &uid,double position){
        if(serial!=sessionId) return;
        int index=nextIndex;
        if(index<0 || index>=m_queue.size() || str(m_queue.at(index).toMap(),"id")!=uid) {
            index=-1;
            for(int i=0;i<m_queue.size();i++) if(str(m_queue.at(i).toMap(),"id")==uid){index=i;break;}
        }
        if(index>=0) selectTrack(index,true,true,position); else stop();
    });
    connect(&engine,&Engine::ended,this,[this](int serial,const QString &error){
        if(serial!=sessionId) return;
        const bool invalid=error.contains("88890004",Qt::CaseInsensitive) || error.contains("88890026",Qt::CaseInsensitive);
        const auto output=str(m_prefs,"device");
        if(invalid && !output.isEmpty() && !output.startsWith("asio:") && !compareOn &&
           !m_dsdMode && isFile(m_current) && !flag(m_prefs,"exclusive")) {
            holdForOutput();
            QTimer::singleShot(500,this,&Studio::refreshDevices);
            return;
        }
        if(invalid && m_status==2 && !compareOn && !m_dsdMode && isFile(m_current)) {
            resumeByRestart=true;
            refreshDevices();
            return;
        }
        finishListening();
        setStatus(0);
        if(integer(m_device,"dsdMode"))updateDevices();
        else {m_device["waiting"]=false;emit deviceChanged();}
        if(!error.isEmpty()) {
            if(m_dsdMode && integer(m_current,"dsdRate") && !compareOn) {
                m_dsdMode=0;emit prefsChanged();updateDevices();
                notifyError(trText("DSD 直通已停止，未切换设备","DSD passthrough stopped, no device switch")+" · "+error);
                return;
            }
            if(invalid && flag(m_prefs,"deviceFollow",true) && str(m_prefs,"device").isEmpty() && !flag(m_prefs,"exclusive")
                 && str(m_current,"type")!="capture" && (!lastRecovery.isValid() || lastRecovery.elapsed()>4000)) {
                lastRecovery.restart();
                emit message(trText("正在重新连接系统默认输出","Reconnecting to the default output"));
                QTimer::singleShot(550,this,[this,serial]{
                    if(sessionId!=serial || m_status)return;
                    refreshDevices();
                    if(!str(m_device,"id").isEmpty())startEngine();
                    else notifyError(trText("未找到可用的音频输出","No audio output is available"));
                });
            } else notifyError(trText("音频引擎","Audio engine")+" · "+error);
        } else if(sleepAtEnd && !compareOn && !isLive(m_current)) {
            sleepAfter(0);m_position=0;emit positionChanged();
            emit message(trText("已在曲末停止","Stopped at the end of the track"));
        } else if(!compareOn && !isLive(m_current) && nextIndex>=0) choose(nextIndex,true);
        else {m_position=0;emit positionChanged();}
    });
    clock.setTimerType(Qt::PreciseTimer);
    connect(&clock,&QTimer::timeout,this,&Studio::onTick);
    for(auto *timer:{&saveTimer,&previewTimer,&analysisTimer,&dspTimer}) timer->setSingleShot(true);
    connect(&saveTimer,&QTimer::timeout,this,&Studio::persist);
    connect(&previewTimer,&QTimer::timeout,this,&Studio::openPreview);
    connect(&analysisTimer,&QTimer::timeout,this,[this]{
        if(!compareOn && !full && !task && !m_current.isEmpty() && !isLive(m_current) && flag(m_prefs,"autoAnalyze",true)) analyzeNow(false,false);
    });
    connect(&dspTimer,&QTimer::timeout,this,&Studio::rebuildDsp);
    connect(&jobTimer,&QTimer::timeout,this,&Studio::updateJob);
    m_library.setWatching(flag(m_prefs,"watch",true));
    refreshLevel(); refreshDevices();rebuildDsp();
}
Studio::~Studio() {
    engine.stop(); finishListening();
    if(planning)planning->cancelled=true;
    if(scanJob)scanJob->cancelled=true;
    if(task) task->cancelled=true;
    for(auto &job:batchJobs)job->cancelled=true;
    if(!batchStats.isEmpty())m_library.storeBatchStats(batchStats);
    if(previewJob) previewJob->cancelled=true;
    if(zoomJob) zoomJob->cancelled=true;
    if(detailJob)detailJob->cancelled=true;
    m_library.cancelScan();
    meterPool.waitForDone();
    workers.waitForDone();
    if(fileWorker)commitFiles();
    persist();
}
Map Studio::accuracyResults() const {
    Map results;
    for(const QString &key:{"itu","ebu","bench"}) {
        QFile archive(":/docs/accuracy/"+key+".json");
        if(archive.open(QIODevice::ReadOnly))results[key]=QJsonDocument::fromJson(archive.readAll()).toVariant();
    }
    return results;
}
void Studio::openAccuracyReport() {
    QString path=QCoreApplication::applicationDirPath()+"/docs/Accuracy.html";
#ifdef AURALIS_QA
    if(!QFileInfo::exists(path))path=QDir::current().absoluteFilePath("docs/Accuracy.html");
#endif
    auto url=QUrl::fromLocalFile(path);
    if(english())url.setFragment("en");
    if(!QFileInfo(path).isFile() || !QDesktopServices::openUrl(url))
        emit message(trText("请在运行目录打开 docs/Accuracy.html","Open docs/Accuracy.html in the application folder"));
}
QString Studio::guide(bool english) const {
    QFile file(english?":/docs/Guide.en.md":":/docs/Guide.zh.md");
    if(!file.open(QIODevice::ReadOnly))return {};
    return QString::fromUtf8(file.readAll());
}
void Studio::ready() {
    if(!m_library.error().isEmpty()) notifyError(m_library.error());
    if(!m_current.isEmpty()) refreshCurrent();
    m_library.upgradeMetadata();
}
void Studio::notifyError(const QString &v) {
    spdlog::warn("{}",v.toStdString());
    emit message(v);
}
void Studio::holdForOutput() {
    // A named shared endpoint is never replaced with a different endpoint.
    // Only opt-in, previously playing local PCM may resume when it returns.
    const auto output=str(m_prefs,"device");
    const bool automatic=m_status==1 && flag(m_prefs,"resumeEndpoint") && !integer(m_current,"dsdRate") &&
        (!lastRecovery.isValid() || lastRecovery.elapsed()>4000);
    sessionId=engine.stop();engine.bus.discard();resumeByRestart=true;setStatus(2);
    reconnectSession=sessionId;
    reconnectDevice=automatic?output:QString{};
    updateDevices();scheduleSave();
    emit message(automatic?trText("输出断开，90 秒内重连同一设备可自动继续","Output lost. Waiting up to 90 s for this device."):
        trText("输出已断开，已保留暂停位置","Output disconnected. Playback paused at the saved position."));
    if(automatic)QTimer::singleShot(90000,this,[this,generation=sessionId]{
        if(reconnectSession==generation)reconnectDevice.clear();
    });
}
void Studio::recoverOutput() {
    if(reconnectDevice.isEmpty() || reconnectSession!=sessionId || m_status!=2 || !resumeByRestart ||
       !flag(m_prefs,"resumeEndpoint") || str(m_prefs,"device")!=reconnectDevice || compareOn || m_dsdMode ||
       flag(m_prefs,"exclusive") || !isFile(m_current) || taskType=="sweep" || integer(m_current,"dsdRate"))return;
    if(str(m_device,"id")!=reconnectDevice)return;
    reconnectDevice.clear();lastRecovery.restart();
    emit message(trText("原输出已重连，继续播放","Output reconnected. Resuming playback.")+" · "+str(m_device,"name"));
    startEngine();
}
void Studio::refreshDevices() {
    m_outputs=Endpoint::devices(false); m_inputs=Endpoint::devices(true);
    auto asio=AsioPort::devices();m_outputs+=asio;m_inputs+=asio;
    if(m_dsdMode && std::none_of(m_outputs.cbegin(),m_outputs.cend(),[this](const QVariant &item){
        return str(item.toMap(),"id")==str(m_prefs,"device");
    })) {
        if(m_status)stop();
        m_dsdMode=0;emit prefsChanged();
        emit message(trText("所选设备已断开，DSD 直通已关闭","Device disconnected. DSD passthrough disabled."));
    }
    const auto output=str(m_prefs,"device");
    if(m_status && !resumeByRestart && !output.isEmpty() && !output.startsWith("asio:") &&
       !compareOn && !m_dsdMode && !flag(m_prefs,"exclusive") && isFile(m_current) &&
       str(m_device,"id")==output &&
       std::none_of(m_outputs.cbegin(),m_outputs.cend(),[&](const QVariant &entry){return str(entry.toMap(),"id")==output;}))
        holdForOutput();
    updateDevices();emit devicesChanged();recoverOutput();
    if(m_status && flag(m_prefs,"deviceFollow",true) && str(m_prefs,"device").isEmpty() && !flag(m_prefs,"exclusive")
       && str(m_current,"type")!="capture" && !str(m_device,"id").isEmpty()) {
        for(const auto &v:std::as_const(m_outputs)) {
            auto endpoint=v.toMap();
            if(flag(endpoint,"default") && str(endpoint,"id")!=str(m_device,"id")) {
                if(m_status==1)startEngine();
                else {sessionId=engine.stop();resumeByRestart=true;updateDevices();}
                emit message(trText("系统默认输出已切换","Default output changed")+" · "+str(endpoint,"name"));
                break;
            }
        }
    }
}
void Studio::updateDevices() {
    if(m_status!=0 && !(m_status==2 && resumeByRestart)) return;
    QString requested=str(m_prefs,"device");
    m_device={};
    for(const auto &v:m_outputs) {
        auto dev=v.toMap();
        if((requested.isEmpty() && flag(dev,"default")) || requested==str(dev,"id")) {m_device=dev;break;}
    }
    if(m_status==2 && resumeByRestart)m_device["pendingRestart"]=true;
    m_device["exclusive"]=flag(m_prefs,"exclusive") || requested.startsWith("asio:");
    if(flag(m_device,"exclusive")) m_device["rate"]=integer(m_prefs,"outRate")?integer(m_prefs,"outRate"):safeRate(m_current);
    emit deviceChanged();
}
void Studio::scheduleSave() {saveTimer.start(650);}
void Studio::persist() {
    syncList();
    m_library.setSession(stateForSaving(false));
}
Map Studio::stateForSaving(bool project) {
    List compact;
    if(!project)cachedLists.resize(lists.size());
    for(int i=0;i<lists.size();++i) {
        auto one=lists.at(i).toMap();
        const auto tracks=one.value("tracks").toList();
        List items;
        // A local queue references the indexed rows in the same database.
        // Portable projects still carry paths, segment boundaries and titles.
        if(!project && cachedLists[i].tracks.isSharedWith(tracks))items=cachedLists[i].refs;
        else {
            items.reserve(tracks.size());
            for(const auto &q:tracks) {
                auto t=q.toMap();
                auto uid=str(t,"id");
                if(!project && !m_library.entry(uid).isEmpty())items.append(uid);
                else if(isFile(t)) {
                    items.append(Map{{"type","file"},{"id",uid},{"path",str(t,"path")},{"offset",number(t,"offset")},{"duration",number(t,"duration")},{"title",str(t,"title")},{"cue",flag(t,"cue")},
                        {"cuePath",str(t,"cuePath")},{"sacdArea",integer(t,"sacdArea")},{"sacdTrack",integer(t,"sacdTrack")}});
                } else if(str(t,"type")!="capture")items.append(t);
            }
            if(!project)cachedLists[i]={tracks,items};
        }
        one["tracks"]=items;compact.append(one);
    }
    List logged;
    for(const auto &v:m_history) {
        auto t=v.toMap(); t.remove("lyrics");t.remove("metrics");
        if(str(t,"type")!="capture") logged.append(t);
    }
    Map state{{"schema",1},{"settings",m_prefs},{"generator",m_generator},{"dsp",m_dsp},{"presets",dspPresets},
      {"layouts",m_layouts},{"lists",compact},{"history",logged},{"listIndex",m_listIndex},{"index",m_index},
      {"position",m_position},{"a",m_a},{"b",m_b},{"loop",m_loop},{"from",m_from},{"to",m_to},
      {"annotations",annotations},{"baseline",m_baseline},{"slotA",slotA},{"slotB",slotB},{"trials",trialLog},{"measure",m_measurement}};
    if(compareOn)state.insert(savedTransport);
    return state;
}
Map Studio::cleanLayouts(const Map &input) {
    Map result;
    for(int i=0;i<=7;++i) {
        auto key=QString::number(i);
        auto raw=input.value(key).toMap();
        if(raw.isEmpty())continue;
        Map page;
        for(auto k:{"leftOpen","rightOpen","autoHide","calibrated"}) if(raw.contains(k))page[k]=flag(raw,k);
        if(raw.contains("left"))page["left"]=bounded(raw,"left",236,178,370);
        if(raw.contains("right"))page["right"]=bounded(raw,"right",264,215,410);
        auto limit=[&](const char *name,int upper,int fallback=0){page[name]=std::clamp(integer(raw,name,fallback),0,upper);};
        if(i==0) {
            limit("view",2);
            const auto p=raw.value("filter").toMap();
            if(!p.isEmpty())page["filter"]=Map{{"query",str(p,"query").left(1024)},{"value",str(p,"value").left(32768)},
                {"group",std::clamp(integer(p,"group"),0,8)},{"smart",std::clamp(integer(p,"smart"),0,15)},
                {"sort",std::clamp(integer(p,"sort"),0,16)},{"reverse",flag(p,"reverse",true)}};
        }
        if(i==2) {
            limit("layout",4,2);
            auto kinds=raw.value("kinds").toList();
            if(kinds.size()==6)page["kinds"]=kinds;
            page["dock"]=raw.value("dock").toMap();
            page["floating"]=raw.value("floating").toList().mid(0,8);
        }
        if(i==3){limit("kind",24);page["split"]=bounded(raw,"split",.38,.22,.72);}
        if(i==4)limit("tab",8);
        if(i>=5) {
            if(raw.contains("screen"))page["screen"]=str(raw,"screen").left(256);
            for(auto k:{"width","height","x","y"})if(raw.contains(k))
                page[k]=std::clamp(integer(raw,k),-65536,65536);
        }
        if(i==5)limit("mode",15,1);
        if(i==6 && dspOrder().contains(str(raw,"module")))page["module"]=str(raw,"module");
        if(i==7){limit("method",6);page["calibration"]=bounded(raw,"calibration",94,-200,200);}
        result[key]=page;
    }
    return result;
}
void Studio::restore(const Map &state,bool project) {
    priorEq.clear();
    if(project) {m_duplicates.clear();emit duplicatesChanged();m_benchmark.clear();emit benchmarkChanged();m_dsdMode=0;stop();leaveCompare();cancelJob();diff.reset();lastCompare.clear();m_library.cancelScan();}
    priorityRows.clear();clearShuffle();
    if(project)sleepAfter(0);
    m_prefs=preferences(state.value("settings").toMap(),m_prefs,project);
    m_generator=generatorOptions(state.value("generator").toMap());
    m_snapshots.clear();m_dsp=normalizeDsp(state.value("dsp").toMap());
    ++m_pluginRequest;m_pluginBusy=false;
    dspPresets=state.value("presets").toMap();m_layouts=cleanLayouts(state.value("layouts").toMap());
    annotations=state.value("annotations").toMap();m_history=state.value("history").toList().mid(0,200);
    for(auto it=annotations.begin();it!=annotations.end();++it) {
        auto rows=it.value().toList();
        bool changed=false;
        for(auto &v:rows){auto row=v.toMap();if(upgradeMetrics(row)){v=row;changed=true;}}
        if(changed)it.value()=rows;
    }
    if(project) {
        // A project contains a human-readable measurement snapshot. Never use
        // it as live display data or a substitute for a validated cache.
        m_baseline.clear();
        for(auto name:{"analysis","selectionReport"}) {
            auto saved=state.value(name).toMap();
            auto metrics=saved.value("metrics").toMap();
            if(number(metrics,"frames")<=0)continue;
            m_baseline[name]=Map{{"title",str(saved,"title")},{"path",str(saved,"path")},
                {"options",saved.value("options").toMap()},{"metrics",metrics}};
        }
        if(!m_baseline.isEmpty())m_baseline["date"]=str(state,"savedAt");
    }
    if(m_baseline.isEmpty() || !project)m_baseline=state.value("baseline").toMap();
    for(auto name:{"analysis","selectionReport"}) {
        auto saved=m_baseline.value(name).toMap();
        if(upgradeMetrics(saved))m_baseline[name]=saved;
    }
    if(!m_baseline.contains("analysis") && !m_baseline.contains("selectionReport"))m_baseline.clear();
    int missing=0;
    QMap<QString,QString> remap;
    auto resolve=[&](const Map &item)->Map {
        auto previousId=str(item,"id");
        auto existing=m_library.entry(previousId);
        if(!existing.isEmpty()) {
            if(!project)return existing;
            auto reference=item;
            // Legacy queue references omitted type, but still carried path and segment.
            if(!reference.contains("type") && !str(reference,"path").isEmpty())reference["type"]="file";
            if(isFile(reference) && Catalog::identity(existing)==Catalog::identity(reference))return existing;
        }
        if(isTone(item)) {
            if(!project)return item;
            auto p=generatorOptions(item.value("generator").toMap());
            auto tone=toneTrack(p);
            if(previousId=="ref" && integer(p,"kind")==0)tone["id"]="ref";
            else if(!previousId.isEmpty() && previousId.size()<=64 && existing.isEmpty())tone["id"]=previousId;
            return tone;
        }
        if(isLive(item)) {
            if(str(item,"type")!="stream")return {};
            auto stream=streamTrack(str(item,"path"),integer(item,"rawRate"),integer(item,"rawChannels",2),integer(item,"rawBits",16));
            if(!stream.isEmpty() && !previousId.isEmpty())stream["id"]=previousId;
            return stream;
        }
        const auto url=str(item,"path");
        if(url.isEmpty() || !QFileInfo(url).isFile())return {};
        auto media=integer(item,"sacdTrack")?dsdTrack(url,integer(item,"sacdArea"),integer(item,"sacdTrack")):probeFile(url);
        if(media.isEmpty())return {};
        if(flag(item,"cue")) {
            double length=number(media,"duration");
            auto offset=bounded(item,"offset",0,0,std::max(0.,length));
            if(length<=offset)return {};
            media["offset"]=offset;media["duration"]=bounded(item,"duration",length-offset,0.,length-offset);
            if(number(media,"duration")<=0)return {};
            media["cue"]=true;
            for(auto k:{"title","artist","album","track","cuePath"})if(item.contains(k))media[k]=str(item,k);
        }
        auto actual=m_library.insertOrUpdate(media);
        if(!previousId.isEmpty() && actual!=previousId)remap.insert(previousId,actual);
        return m_library.entry(actual);
    };
    lists=state.value("lists").toList();
    for(auto &v:lists) {
        Map one=v.toMap();List items;
        for(const auto &i:one.value("tracks").toList()) {
            auto t=!project && i.typeId()==QMetaType::QString ? m_library.entry(i.toString()) : resolve(i.toMap());
            if(t.isEmpty()){++missing;continue;}
            items.append(t);
        }
        one["tracks"]=items;v=one;
    }
    if(lists.isEmpty()) lists.append(Map{{"name",""},{"tracks",List{m_testSignals.first()}}});
    m_listIndex=std::clamp(integer(state,"listIndex"),0,int(lists.size())-1);
    m_queue=lists.at(m_listIndex).toMap().value("tracks").toList();
    bool resume=project || flag(m_prefs,"restore",true);
    m_index=m_queue.isEmpty()?-1:std::clamp(resume?integer(state,"index"):0,0,int(m_queue.size())-1);
    m_current=m_index>=0?m_queue.at(m_index).toMap():Map{};
    m_position=resume?std::clamp(number(state,"position"),0.,duration()):0.;
    m_a=resume?bounded(state,"a",-1,-1.,duration()):-1;m_b=resume?bounded(state,"b",-1,-1.,duration()):-1;
    m_loop=resume && flag(state,"loop") && m_a>=0 && m_b>m_a && m_b<=duration();
    m_from=resume?std::clamp(number(state,"from"),0.,duration()):0.;
    m_to=resume?std::clamp(number(state,"to"),m_from,duration()):0.;
    slotA=resolve(state.value("slotA").toMap());slotB=resolve(state.value("slotB").toMap());
    setDsdOptions(m_current,m_prefs);
    setDsdOptions(slotA,m_prefs);setDsdOptions(slotB,m_prefs);
    if(isLive(slotA))slotA.clear();if(isLive(slotB))slotB.clear();
    for(auto it=remap.cbegin();it!=remap.cend();++it)
        if(annotations.contains(it.key()))annotations[it.value()]=annotations.take(it.key());
    trialLog=state.value("trials").toList().mid(0,10000);
    if(project)for(auto &entry:m_history) {
        auto old=entry.toMap();
        auto uid=str(old,"id");
        if(remap.contains(uid))old["id"]=remap.value(uid);
        if(isFile(old)) {
            auto local=m_library.entry(str(old,"id"));
            if(!local.isEmpty() && Catalog::identity(local)==Catalog::identity(old)) {local["playedAt"]=str(old,"playedAt");old=local;}
            else {old["duration"]=bounded(old,"duration",0,0,864000);old["offset"]=bounded(old,"offset",0,0,864000);}
        } else {
            auto updated=resolve(old);
            if(updated.isEmpty()){entry=Map{};continue;}
            updated["playedAt"]=str(old,"playedAt");old=updated;
        }
        entry=old;
    }
    m_history.removeIf([](const QVariant &v){return v.toMap().isEmpty();});
    if(slotA.isEmpty() && !m_current.isEmpty() && !isLive(m_current)) slotA=m_current;
    if(slotB.isEmpty()) slotB=m_testSignals.at(1).toMap();
    correct=0;trials=int(trialLog.size());
    for(const auto &v:trialLog) if(flag(v.toMap(),"correct")) ++correct;
    m_measurement=state.value("measure").toMap();
    measuredImpulse.reset();m_measurement.remove("impulseReady");
    if(project) {
        m_library.commitChanges();refreshLevel();updateDevices();rebuildDsp();refreshCurrent();
        emit prefsChanged();emit generatorChanged();emit dspChanged();emit presetsChanged();emit layoutChanged();
        emit historyChanged();emit queueChanged();emit compareChanged();emit measurementChanged();emit baselineChanged();emit projectLoaded();
        if(missing)QTimer::singleShot(120,this,[this,missing]{
            emit message(trText("工程中有 %1 个无法载入的音源，已跳过","Skipped %1 unavailable project sources").arg(missing));
        });
    }
}
Map Studio::current() const {
    if(!blind()) return m_current;
    return {{"title",trText("盲听试验","Blind trial")+" · "+audible},{"type","blind"},{"format","ABX"},{"duration",duration()},{"rate",safeRate(m_current)}};
}
QStringList Studio::playlists() const {
    QStringList names;
    for(const auto &v:lists) {
        auto s=str(v.toMap(),"name");
        names.append(s.isEmpty()?trText("播放队列","Play queue"):s);
    }
    return names;
}
Map Studio::analysisOptions() const {
    Map args;
    for(const auto &k:{"analysisFft","analysisWindow","overlap","silentDb","low","high","dsdPcmRate","dsdLowpass","dsdGain","ambix"}) args[k]=m_prefs.value(k);
    args["channel"]=integer(m_prefs,"analysisChannel");
    return args;
}
Map Studio::details() const {
    if(!full) return {};
    return {{"diagnostics",full->diagnostics},{"silence",full->silence},{"clips",full->clips},{"chords",full->chords},{"beats",full->beats},
        {"sections",full->sections},{"onsets",full->onsets},{"options",full->options},{"rate",full->rate},{"seconds",full->end-full->begin}};
}
void Studio::selectBand(double low,double high) {
    if(!std::isfinite(low) || !std::isfinite(high))return;
    const double nyquist=full?full->rate*.5:safeRate(m_current)*.5;
    low=std::clamp(low,0.,nyquist-1.);
    high=std::clamp(high,0.,nyquist);
    if(high>0. && high<=low)high=std::min(nyquist,low+1.);
    if(high>=nyquist)high=0.;
    m_prefs["low"]=low;m_prefs["high"]=high;
    if(full) {full->selectBand(low,high);emit reportChanged();}
    if(selected){selected->selectBand(low,high);emit regionChanged();}
    emit prefsChanged();scheduleSave();
}
void Studio::armDsd(int mode,const QString &device) {
    if(mode==m_dsdMode)return;
    if(mode && (mode<1 || mode>2 || device!=str(m_prefs,"device") || !canPassDsd(m_prefs,mode) ||
       std::none_of(m_outputs.cbegin(),m_outputs.cend(),[&](const QVariant &item){return str(item.toMap(),"id")==device;}))) {
        emit message(trText("请选择支持对应 DSD 模式的独占输出设备","Select a compatible exclusive DSD output first"));
        emit prefsChanged();return;
    }
    // A mode change must never start a carrier, including on paused playback.
    if(m_status && integer(m_current,"dsdRate") && !compareOn){sessionId=engine.stop();setStatus(0);finishListening();}
    // Preserve a silent PCM slider as an explicit mute. During passthrough
    // the slider is hidden and only the mute control can silence/unmute DSD.
    if(mode && number(m_prefs,"volume")<=-80.) {
        m_prefs["mute"]=true;refreshLevel();scheduleSave();
    }
    m_dsdMode=mode;emit prefsChanged();updateDevices();
}
void Studio::setting(const QString &key,const QVariant &value) {
    if(key=="space" && value.toInt()>=5 && value.toInt()<=7) {emit requestPage(value.toInt());return;}
    if(!m_prefs.contains(key) || value==m_prefs.value(key)) return;
    if(taskType=="sweep" && keyIn(key,"volume mute device exclusive"))cancelJob();
    if(key=="low" || key=="high") {
        selectBand(key=="low"?value.toDouble():number(m_prefs,"low"),key=="high"?value.toDouble():number(m_prefs,"high"));return;
    }
    if(m_dsdMode && keyIn(key,"device exclusive asioOut"))armDsd(0,{});
    if(key=="tap") {
        int index=value.toInt();
        const auto stages=nodeKeys();
        if(index<0 || index>=stages.size()+3)return;
        auto name=stages.value(index-3);
        m_prefs["tapNode"]=name;
        engine.meterNode=nodeCode(name);
        live.reset();emit metersChanged();
    }
    m_prefs[key]=value;
    if(key=="volume" && m_dsdMode && value.toDouble()<=-80.)m_prefs["mute"]=true;
    if(keyIn(key,"dsdPcmRate dsdGain dsdLowpass")) {
        if(integer(slotA,"dsdRate") || integer(slotB,"dsdRate")) {
            if(compareOn)leaveCompare();
            if(taskType=="compare")cancelJob();
            setDsdOptions(slotA,m_prefs);setDsdOptions(slotB,m_prefs);resetCompare();
        }
        if(integer(m_current,"dsdRate"))refreshCurrent();
    }
    if(key=="volume" || key=="mute") {refreshLevel(); if(integer(m_prefs,"tap")==2 && !m_status) previewSoon();}
    if(key=="language") {emit queueChanged(); emit currentChanged(); emit compareChanged();emit jobChanged();}
    if(key=="watch") m_library.setWatching(value.toBool());
    if(key=="mode") {clearShuffle();planNext();}
    if(key=="deviceFollow" && value.toBool())refreshDevices();
    if(key=="resumeEndpoint" || key=="device" || key=="exclusive")reconnectDevice.clear();
    if(key=="fps") scheduleMeter();
    if(keyIn(key,"tap fft window channel average")) {
        ++meterRevision;previewSoon();
    } else if(keyIn(key,"octaves smooth decay")) {
        previewSoon();
    }
    if(keyIn(key,"device exclusive exactPcm dsdPcmRate dsdLowpass dsdGain outRate outBits buffer streamBuffer asioOut asioIn asioFrames multichannel resampler cutoff dither normalization target avoidClip speed pitch crossfade")) {
        if(m_status==1) startEngine();
        else if(m_status==2) {sessionId=engine.stop();resumeByRestart=true;}
        updateDevices();
    }
    if(keyIn(key,"analysisFft analysisWindow overlap silentDb analysisChannel ambix")) {
        refine(0.,0.);
        if(taskType=="full" || taskType=="region" || taskType=="scales") cancelJob();
        full.reset();selected.reset(); emit reportChanged();emit regionChanged();queueAnalysis();
    }
    emit prefsChanged();scheduleSave();
}
void Studio::resetSettings(const QString &area) {
    auto def=defaults();
    if(area=="analysis") {
        for(const auto &k:{"tap","tapNode","fft","fps","channel","window","log","hold","smooth","decay","average","minHz","maxHz","floor","top",
                           "octaves","palette","overlay","scopeMs","trigger","refLine","showRef","autoScale","historySec","crosshair"}) m_prefs[k]=def[k];
        engine.meterNode=-1;resetMeters();
    } else if(area=="audio") {
        armDsd(0,{});
        const bool changedDsd=integer(m_prefs,"dsdPcmRate")!=integer(def,"dsdPcmRate") ||
            integer(m_prefs,"dsdLowpass")!=integer(def,"dsdLowpass") || number(m_prefs,"dsdGain")!=number(def,"dsdGain");
        for(const auto &k:{"device","exclusive","exactPcm","dsdPcmRate","dsdLowpass","dsdGain","outRate","outBits","buffer","asioOut","asioIn","asioFrames","streamBuffer","dither","resampler","cutoff","normalization","multichannel","speed","pitch","crossfade"}) m_prefs[k]=def[k];
        if(changedDsd && (integer(slotA,"dsdRate") || integer(slotB,"dsdRate"))) {
            if(compareOn)leaveCompare();
            if(taskType=="compare")cancelJob();
            setDsdOptions(slotA,m_prefs);setDsdOptions(slotB,m_prefs);resetCompare();
        }
        if(changedDsd && integer(m_current,"dsdRate"))refreshCurrent();
        if(m_status==1)startEngine();else {if(m_status==2){sessionId=engine.stop();resumeByRestart=true;}updateDevices();}
    } else if(area=="generator") { m_generator=defaultGenerator();emit generatorChanged(); }
    emit prefsChanged();scheduleSave();
}
void Studio::refreshLevel(){engine.setLevel(number(m_prefs,"volume",-12.),flag(m_prefs,"mute"));}
List Studio::envelopeParams() const {
    List out;
    for(const auto &p:automation::parameters)out.append(Map{{"key",p.key},{"module",p.module},{"cn",p.cn},{"en",p.en},{"unit",p.unit},{"lo",p.lo},{"hi",p.hi}});
    return out;
}
bool Studio::setEnvelope(const QString &key,const List &points) {
    List clean;
    if(!automation::canonical(key,points,clean))return false;
    auto lanes=m_dsp.value("envelopes").toMap();
    if(clean.isEmpty())lanes.remove(key);else lanes[key]=clean;
    if(lanes!=m_dsp.value("envelopes").toMap()) {
        m_dsp["envelopes"]=lanes;
        emit dspChanged();dspTimer.start(45);scheduleSave();
    }
    return true;
}
void Studio::changeDsp(const QString &key,const QVariant &value) {
    if(!m_dsp.contains(key) || key=="effects" || key=="automation" || key=="envelopes") return;
    if(key=="vst" && value.toBool() && !vstReady()) {
        emit message(trText("请先添加并启用插件","Add and enable a plugin first"));emit dspChanged();return;
    }
    m_dsp[key]=value;
    if(key=="bands") m_dsp["gains"]=arrayValues(Samples(eqFrequencies(value.toInt()).size()));
    emit dspChanged();
    if(key=="vstParams")engine.setDsp(m_dsp);
    else dspTimer.start(45);
    scheduleSave();
}
void Studio::resetDsp() {++m_pluginRequest;m_pluginBusy=false;priorEq.clear();m_dsp=defaultDsp();rebuildDsp();emit dspChanged();scheduleSave();}
int Studio::dspRate() const {
    if(integer(m_device,"dsdMode"))return dsdPcmRate(m_prefs);
    return std::clamp(integer(m_device,"rate",safeRate(m_current)),8000,768000);
}
void Studio::rebuildDsp() {
    const auto name=str(m_prefs,"tapNode");
    const int stage=int(nodeKeys().indexOf(name));
    const int tap=integer(m_prefs,"tap");
    if(tap>=3 && (stage<0 || tap!=stage+3)) {
        m_prefs["tap"]=stage<0?1:stage+3;
        if(stage<0)m_prefs["tapNode"]="";
        live.reset();resetMeters();emit metersChanged();emit prefsChanged();
    }
    engine.meterNode=tap>=3 && stage>=0?nodeCode(name):-1;
    engine.setDsp(m_dsp);
    auto cfg=m_dsp;cfg["bypass"]=false;cfg["ir"]=false;cfg["vst"]=false;
    int hz=dspRate();
    Dsp responseChain(cfg,hz);
    response.resize(640);
    for(int i=0;i<int(response.size());++i)
        response[i]=float(responseChain.response(20*std::pow(std::min(20000.,hz*.49)/20.,i/(response.size()-1.))));
    emit dspChanged();if(integer(m_prefs,"tap") || integer(m_prefs,"overlay")==2) previewSoon();
}
List Studio::frequencies(int bands) const {return arrayValues(eqFrequencies(bands));}
void Studio::preset(const QString &action,const QString &name) {
    if(name.trimmed().isEmpty()) return;
    if(action=="store" || action=="recall") {
        if(name!="A" && name!="B")return;
        if(action=="store")m_snapshots[name]=m_dsp;
        else if(m_snapshots.contains(name)) {
            ++m_pluginRequest;m_pluginBusy=false;priorEq.clear();dspTimer.stop();
            m_dsp=normalizeDsp(m_snapshots.value(name).toMap());
            rebuildDsp();scheduleSave();
        }
        emit presetsChanged();return;
    }
    if(action=="save") dspPresets[name]=m_dsp;
    else if(action=="remove") dspPresets.remove(name);
    else if(dspPresets.contains(name)) {++m_pluginRequest;m_pluginBusy=false;priorEq.clear();m_dsp=normalizeDsp(dspPresets[name].toMap());rebuildDsp();}
    emit presetsChanged();scheduleSave();
}
void Studio::setLayout(int space,const Map &layout) {
    if(space<0 || space>7) return;
    auto key=QString::number(space);
    if(layout.isEmpty()) m_layouts.remove(key);else m_layouts[key]=layout;
    emit layoutChanged();scheduleSave();
}
void Studio::setGenerator(const QString &key,const QVariant &value) {
    if(m_generator.contains(key)) {m_generator[key]=value;emit generatorChanged();scheduleSave();}
}
QString Studio::artUrl(const Map &t) const {
    QString file=str(t,"customArt");
    if(file.isEmpty() && integer(t,"pictures")>0 && integer(t,"artIndex")>=0) file=str(t,"path");
    if(file.isEmpty()) file=str(t,"art");
    if(file.isEmpty()) return {};
    return "image://cover/"+QString::number(std::max(0,integer(t,"artIndex")))+"/"+
        QString::fromLatin1(file.toUtf8().toBase64(QByteArray::Base64UrlEncoding|QByteArray::OmitTrailingEquals))+"?"+str(t,"stamp")+"."+str(t,"artRev")+"."+str(t,"artVersion");
}
void Studio::reveal(const QString &file) {
    auto path=asPath(file);
    QFileInfo info(path);
    if(info.isDir()) QDesktopServices::openUrl(QUrl::fromLocalFile(path));
    else if(info.exists()) {
        auto native=QDir::toNativeSeparators(info.absoluteFilePath()).toStdWString();
        PIDLIST_ABSOLUTE item=ILCreateFromPathW(native.c_str());
        if(item) {SHOpenFolderAndSelectItems(item,0,nullptr,0);ILFree(item);}
    }
}
Map Studio::diagnostics() const {
    // This is queried by several bindings. Sample the OS counters once per
    // second and keep the static runtime information out of the paint loop.
    static Map runtime=[](){
        QString api;
        switch(QQuickWindow::graphicsApi()) {
            case QSGRendererInterface::Direct3D11:api="Direct3D 11";break;
            case QSGRendererInterface::Direct3D12:api="Direct3D 12";break;
            case QSGRendererInterface::Vulkan:api="Vulkan";break;
            case QSGRendererInterface::OpenGL:api="OpenGL";break;
            case QSGRendererInterface::Software:api="Software";break;
            default:api="Qt Quick";
        }
        auto fft=QString::fromLatin1(Fourier::backendName());
        return Map{{"qt",QString::fromLatin1(qVersion())},{"cpu",QSysInfo::currentCpuArchitecture()},{"os",QSysInfo::prettyProductName()},
            {"graphics",api},{"fft",fft},{"av",QString::fromLatin1(av_version_info()).section('-',0,0)},{"simd",QString::fromLatin1(simdTarget())},
            {"threads",QThread::idealThreadCount()}};
    }();
    static QElapsedTimer clock;
    static quint64 last=0;
    if(!clock.isValid() || clock.elapsed()>=1000) {
        auto elapsed=clock.isValid()?clock.elapsed():0;
        clock.restart();
        PROCESS_MEMORY_COUNTERS pm{};
        auto process=GetCurrentProcess();
        if(GetProcessMemoryInfo(process,&pm,sizeof(pm)))runtime["memory"]=double(pm.WorkingSetSize)/(1024*1024);
        FILETIME creation,exit,kernel,user;
        if(GetProcessTimes(process,&creation,&exit,&kernel,&user)) {
            auto time=[](FILETIME t){return (quint64(t.dwHighDateTime)<<32)|t.dwLowDateTime;};
            auto total=time(kernel)+time(user);
            if(elapsed>0 && total>=last)runtime["processCpu"]=double(total-last)/elapsed/100./std::max(1,QThread::idealThreadCount());
            last=total;
        }
    }
    auto values=runtime;
    values["workers"]=workers.activeThreadCount();values["drops"]=engine.bus.drops.load();
    values["fts"]=m_library.fullText();values["library"]=m_library.total();values["fps"]=integer(m_prefs,"fps");
    return values;
}
void Studio::profile(bool enabled,bool reset) {
    if(enabled && blind())return;
    if(!reset && enabled==profiling())return;
    if(reset || enabled) {
        ++engine.performance.revision;
        meterDropBase=engine.bus.drops.load();
        m_performance.clear();perfHistory.clear();
    }
    engine.performance.enabled.store(enabled);
    emit performanceChanged();
}
}

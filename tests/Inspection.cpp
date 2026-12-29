#include "Inspection.h"
#include "Plot.h"
#include "AsioPort.h"
#include "Audition.h"
#include "Encoder.h"
#include "Vst.h"
#include "LocalAI.h"
#include "Dsd.h"
#include <QtConcurrent>
#include <QKeyEvent>
#include <QJSValue>
#include <QImageReader>
#include <QUdpSocket>
#include <QtEndian>
#include <windows.h>
#include <QQuickItemGrabResult>

using namespace audio;
namespace audio { void inspectListening(const QString &key,Studio &desk,QQuickWindow *window); }
void inspectDsd(const QString &dir,const QString &only);
int verifyCore(const QString &dir) {
    QFile log(dir+"/checks.txt");
    if(!log.open(QIODevice::WriteOnly))return 3;
    QTextStream out(&log);
    int failed=0;
    auto check=[&](bool ok,QString name,const QString &diagnostic=QString{}){
        out<<(ok?"PASS  ":"FAIL  ")<<name<<"   "<<diagnostic<<Qt::endl;
        if(!ok) ++failed;
    };
    auto job=std::make_shared<Job>();
    auto t=toneTrack(Map{{"kind",1},{"freq",997.},{"seconds",5.},{"level",-18.}});
    QString path=dir+"/测试 997 Hz.wav";
    auto saved=renderAudio(t,path,0,0,defaultDsp(),48000,24,false,job);
    check(saved.frames==240000 && saved.error.isEmpty(),"24-bit WAV writer",saved.error);
    QString error;
    auto tagged=writeTags(path,{{"title","校准 Test"},{"artist","Auralis Lab"}},error);
    auto track=probeFile(path,&error);
    check(tagged && str(track,"title")=="校准 Test","Unicode TagLib / FFmpeg",error+" "+str(track,"title"));
    Reader reader; bool opened=reader.open(track,0,1.2345);
    float sample[2]{};
    int n=opened?reader.read(sample,1):0;
    check(n==1 && std::abs(sample[0]-std::sin(tau*997*1.2345)*amp(-18))<2e-6,"Native seek to frame 59256",QString::number(sample[0])+reader.error());
    QElapsedTimer clock;clock.start();
    Map parameters{{"analysisFft",4096},{"overlap",4},{"channel",0},{"silentDb",-60}};
    auto data=analyze(track,parameters,job);
    auto s=data->stats;
    out<<"Offline elapsed "<<clock.elapsed()<<" ms for 5 s"<<Qt::endl;
    check(data->valid() && data->frames==240000,"Analysis extent",QString::number(data->frames)+" "+data->error);
    check(std::abs(number(s,"rms")+21.0103)<.002 && std::abs(number(s,"truePeak")+18)<.04 &&
        std::abs(number(s,"lufs")+18)<.16 && number(s,"clips")==0,"997 Hz stereo RMS / true peak / LUFS-I",
        QString("%1, %2, %3").arg(number(s,"rms")).arg(number(s,"truePeak")).arg(number(s,"lufs")));
    auto preview=Monitor::preview(t,2.,{{"fft",8192}},defaultDsp());
    check(preview && std::abs(number(preview->values,"dominant")-997)<.4,"Live FFT peak interpolation",preview?str(preview->values,"dominant"):"—");
    auto test=testSignal(track,{{"freq",997.},{"type",0},{"duration",1.}},job);
    check(number(test,"sinad")>110.,"24-bit reference sine SINAD",str(test,"sinad"));
    auto store=dir+"/analysis.az";
    bool packed=data->store(store);
    auto loaded=Analysis::load(store,track,parameters);
    check(packed && loaded && loaded->wave.size()==data->wave.size() && loaded->heat.width()==data->heat.width(),"Zstandard cache load");
    auto cfg=defaultDsp();cfg["bypass"]=false;cfg["eq"]=false;cfg["delay"]=true;cfg["rightMs"]=5.;
    auto pulse=toneTrack(Map{{"kind",12},{"period",.2},{"seconds",1.}});
    QString delayed=dir+"/delay.wav";
    auto rendered=renderAudio(pulse,delayed,0.,0.,cfg,48000,32,false,job);
    auto lag=testSignal(probeFile(delayed),{{"type",3},{"duration",.19}},job);
    check(rendered.frames==48000 && integer(lag,"samples")==240,"DSP channel delay / cross-correlation",str(lag,"samples"));
    auto ref=toneTrack(Map{{"kind",6},{"seconds",1.5}});
    auto ref1=ref;auto params=ref1["generator"].toMap();params["level"]=-24.;ref1["generator"]=params;
    auto diff=compareTracks(ref,ref1,{{"auto",true},{"match",true},{"lufsA",-20.},{"lufsB",-26.}},job);
    check(diff->error.isEmpty() && integer(diff->results,"offsetSamples")==0 && number(diff->results,"residual")< -125.,
        "Loudness-matched null test",str(diff->results,"residual")+" "+diff->error);
    check(std::abs(binomialTail(8,10)-.0546875)<1.e-12,"ABX binomial tail (8/10)");
    auto sheet=dir+"/index.cue";
    writeBytes(sheet,QString("FILE \"测试 997 Hz.wav\" WAVE\n TRACK 01 AUDIO\n INDEX 01 00:00:00\n TRACK 02 AUDIO\n INDEX 01 00:02:15\n").toUtf8());
    QStringList errors;
    auto cues=expandSource(sheet,errors);
    check(cues.size()==2 && std::abs(number(cues.first().toMap(),"duration")-2.2)<1.e-5,"CUE INDEX 01",errors.join(","));
    auto speed=defaultDsp();speed["speed"]=1.25;speed["pitch"]=2.;
    auto processed=renderAudio(track,dir+"/stretched.wav",1.,3.,speed,44100,16,true,job);
    check(std::abs(processed.frames-70560)<100,"SoXR resample, region, SoundTouch and dither",QString::number(processed.frames)+" "+processed.error);
    {
        Catalog library(dir);
        auto id=library.insertOrUpdate(track,true);
        library.updateStats(id,s);library.filter("auralis rate>=48000 clips=0","","",0,"title",false);
        check(library.fullText() && library.count()==1,"SQLite FTS5 and numeric filter",library.error()+" count="+QString::number(library.count()));
    }
    auto devices=Endpoint::devices(false);
    if(!devices.isEmpty()) {
        Engine engine;
        QEventLoop wait;
        bool transitioned=false,finished=false;QString issue;
        QObject::connect(&engine,&Engine::advanced,&wait,[&](int,const QString &){transitioned=true;});
        QObject::connect(&engine,&Engine::ended,&wait,[&](int,const QString &reason){finished=true;issue=reason;wait.quit();});
        Playback p; p.track=toneTrack(Map{{"kind",1},{"seconds",.31}});
        p.next=toneTrack(Map{{"kind",3},{"seconds",.22}});p.dsp=defaultDsp();
        engine.setLevel(-80,true);engine.play(p);QTimer::singleShot(4500,&wait,&QEventLoop::quit);wait.exec();
        std::vector<TapSample> block;engine.bus.drain(block);
        check(finished && transitioned && !block.empty() && issue.isEmpty() &&
            std::all_of(block.begin(),block.end(),[](auto &s){return s.outL==0 && s.outR==0;}),
            "WASAPI shared muted two-item handover",issue+" "+QString::number(block.size())+" frames");
    } else out<<"SKIP  No active render endpoint"<<Qt::endl;
    out<<"Failures: "<<failed<<Qt::endl;
    return failed?1:0;
}
void inspectUi(QGuiApplication &app,Studio &studio,QQuickWindow *window,const QStringList &args) {
    // Native scene-graph captures, driven by explicit page names in developer builds.
    auto todo=std::make_shared<QStringList>(args.mid(args.indexOf("--inspect")+1));
    auto *tick=new QTimer(window);
    tick->setInterval(560);
    auto last=std::make_shared<QString>();
    auto attempts=std::make_shared<int>();
    auto *workspace=window->findChild<QObject*>("workspace");
    qInfo()<<"Windows surface"<<window->size()<<window->devicePixelRatio()<<"visible"<<window->isVisible()<<window->isExposed();
    QObject::connect(tick,&QTimer::timeout,window,[&,window,tick,todo,last,attempts,workspace]{
        auto *ai=studio.findChild<LocalAI*>();
        if(!last->isEmpty()) {
            if(ai && flag(ai->state(),"busy"))return;
            if(*last=="recordShowcase" && window->property("recordingShowcase").toBool())return;
            if((*last=="recordVisuals" || *last=="recordShort") && studio.status()==1 && ++*attempts<9 &&
               (flag(studio.device(),"waiting") || !studio.liveData() || !studio.liveData()->valid()))return;
            if((*last=="recordMotion" || *last=="recordSpin" || *last=="recordStart") && studio.status()==1 &&
               ++*attempts<13 && (flag(studio.device(),"waiting") || *attempts<4))return;
            if((*last=="recordBlend" || *last=="recordPauseOptions") && studio.status()==1 && number(studio.device(),"blendProgress")<=0. && ++*attempts<6)return;
            if((*last=="recordMix" || *last=="recordChangePlan") && studio.status()==1 && studio.index()==0 && ++*attempts<9)return;
            if(*last=="recordProfile" && studio.status()==1 && studio.position()<16.65 && ++*attempts<15)return;
            if(*last=="tool6-profile" && studio.status()==1 && !studio.performance().contains("clockPpm") && ++*attempts<8)return;
            if((flag(studio.job(),"active") || studio.library()->importing() || studio.vstLoading()) && ++*attempts<16) return;
            *attempts=0;
            auto *capture=window;
            if(last->startsWith("recordMini") || last->startsWith("recordDesktop"))
                if(auto *mini=window->findChild<QQuickWindow*>("miniPlayer"))capture=mini;
            if(last->size()>4 && last->startsWith("tool") && last->at(4).isDigit()) {
                const QString n=last->section('-',0,0);
                if(auto *w=window->findChild<QQuickWindow*>(n))capture=w;
                else qWarning()<<"FAIL missing tool"<<n;
            }
            auto img=capture->grabWindow();
            img.save(".build/"+*last+".png");
        }
        if(todo->isEmpty()){tick->stop();app.quit();return;}
        *last=todo->takeFirst();
        auto key=last->section('-',0,0);
        qInfo()<<"Inspect"<<*last;
        if(key.startsWith("record"))inspectListening(key,studio,window);
        if(key=="dsd")inspectDsd(studio.dataDir(),last->section('-',1,1));
        if(key=="armPreview") {
            studio.setting("language","zh");studio.setting("theme",0);studio.setting("highContrast",true);
            QMetaObject::invokeMethod(window,"openSettings",Q_ARG(QVariant,7));
            QTimer::singleShot(140,window,[window]{
                auto *dialog=window->findChild<QObject*>("armDsdPopup");
                if(!dialog || !QMetaObject::invokeMethod(dialog,"open"))qWarning()<<"FAIL confirmation dialog";
            });
        }
        if(key=="decline") {
            auto *dialog=window->findChild<QObject*>("armDsdPopup");
            const bool visible=dialog && dialog->property("visible").toBool();
            if(dialog)QMetaObject::invokeMethod(dialog,"close");
            qInfo()<<(visible && !studio.dsdMode() && !dialog->property("visible").toBool()?"PASS DAC confirmation cancel":"FAIL DAC prompt");
        }
        if(key=="dsdconfig")QMetaObject::invokeMethod(window,"openSettings",Q_ARG(QVariant,7));
        if(key=="maxtext") {
            studio.setting("language","en");studio.setting("textScale",1.16);studio.setting("space",1);
            window->setWindowState(Qt::WindowNoState);window->resize(window->minimumSize());
        }
        if(key=="contrast") {
            studio.setting("theme",0);studio.setting("highContrast",true);
            studio.setting("language","zh");
            QMetaObject::invokeMethod(window,"openSettings",Q_ARG(QVariant,0));
        }
        if(key=="precision") {
            auto records=studio.accuracyResults();
            int delivered=0;
            for(auto it=records.cbegin();it!=records.cend();++it)delivered+=it.value().toMap().value("results").toList().size();
            qInfo()<<(delivered==108?"PASS embedded accuracy records":"FAIL embedded records")<<delivered;
            QMetaObject::invokeMethod(window,"openAccuracy");
        }
        if(key=="toolscheck") {
            int count=0;
            const int original=integer(studio.prefs(),"space");
            for(int i=5;i<=7;++i) {
                auto *w=window->findChild<QQuickWindow*>("tool"+QString::number(i));
                if(!w)continue;
                auto *body=w->findChild<QObject*>("toolBody");
                if(w->isVisible() && !w->transientParent() && body && body->property("item").value<QObject*>())++count;
                w->close();
            }
            qInfo()<<(count==3 && original==4 && integer(studio.prefs(),"space")==4?"PASS simultaneous tool windows":"FAIL tool windows")<<count<<original;
        }
        if(key=="mertLookup" && ai) {
            auto dir=studio.dataDir();
            if(!dir.endsWith("voicecheck")){qWarning()<<"Use the dedicated QA library";return;}
            auto m=studio.library()->insertOrUpdate(probeFile(dir+"/Quieter.wav"));
            auto s=studio.library()->insertOrUpdate(probeFile(dir+"/Detuned.wav"));
            studio.library()->commitChanges();
            studio.setting("language","en");studio.setting("textScale",1.16);
            studio.setting("autoplay",false);studio.setting("mute",true);studio.enqueue(s,4);
            window->setProperty("softer",m);
            QMetaObject::invokeMethod(window,"openAi",Q_ARG(QVariant,studio.current()),Q_ARG(QVariant,1));
            if(auto *ui=window->findChild<QObject*>("aiSheet"))ui->setProperty("chooseMert",true);
            ai->run("similar",{{"mert",true},{"id",s}});
        }
        if(key=="mertRank" && ai) {
            auto matches=ai->results();
            bool ok=matches.size()==2 && str(matches.at(0).toMap(),"id")==window->property("softer").toString() &&
                number(matches.at(0).toMap(),"score")>number(matches.at(1).toMap(),"score");
            qInfo()<<(ok?"PASS MERT gain-invariant ranking":"FAIL MERT ranking")<<ai->state()<<matches;
        }
        if(key=="tagSpeech" && ai) {
            auto uid=studio.library()->insertOrUpdate(probeFile(studio.dataDir()+"/Speech.wav"));studio.library()->commitChanges();
            studio.setting("language","zh");studio.setting("autoplay",false);studio.enqueue(uid,4);
            QMetaObject::invokeMethod(window,"openAi",Q_ARG(QVariant,studio.current()),Q_ARG(QVariant,6));
            ai->run("tags",{{"id",uid}});
        }
        if(key=="checkHints" && ai) {
            const auto groups=ai->hints().value("groups").toList();
            const auto top=groups.value(0).toList().value(0).toMap();
            qInfo()<<(groups.size()==4 && str(top,"en")=="Speech"?"PASS speech classification":"FAIL speech hints")<<top<<ai->state();
        }
        if(key=="pruneMert" && ai && studio.dataDir().endsWith("voicecheck"))
            ai->run("clearIndex",{{"mert",true}});
        if(key=="pruneResult" && ai)qInfo()<<(integer(ai->state(),"mertCount",-1)==0 && studio.library()->count()==3 &&
            ai->results().isEmpty() && !ai->state().contains("error")?"PASS independent music index cleanup":"FAIL index")<<ai->state();
        if(key=="spoken" && ai) {
            const auto t=probeFile(studio.dataDir()+"/Speech.wav");
            if(t.isEmpty()){qWarning()<<"FAIL speech source";return;}
            auto uid=studio.library()->insertOrUpdate(t);
            studio.library()->commitChanges();studio.setting("language","zh");studio.setting("autoplay",false);studio.setting("mute",true);
            studio.enqueue(uid,4);
            QMetaObject::invokeMethod(window,"openAi",Q_ARG(QVariant,studio.current()),Q_ARG(QVariant,5));
            ai->run("speech",{{"id",uid},{"compute",0},{"language",""}});
        }
        if(key=="checkText" && ai) {
            const auto draft=ai->draft();const auto lines=draft.value("segments").toList();
            qInfo()<<"Speech draft"<<draft<<ai->state();
            QString text;double prev=0;
            bool ok=str(draft,"language")=="en" && !lines.isEmpty();
            for(auto &v:lines){
                auto row=v.toMap();
                ok=ok && number(row,"time")>=prev && number(row,"end")>number(row,"time");
                prev=number(row,"end");text+=" "+str(row,"text").toLower();
            }
            qInfo()<<(ok && text.contains("audio") && text.contains("window") && text.contains("microphone")?"PASS Whisper speech and timing":"FAIL speech");
        }
        if(key=="applyDraft" && ai) {
            auto lines=ai->draft().value("segments").toList();
            auto dir=studio.dataDir();
            if(lines.isEmpty() || !dir.endsWith("voicecheck")){qWarning()<<"FAIL no QA draft";return;}
            auto first=lines.first().toMap();
            ai->editCaption(0,"Verified speech.",.09,number(first,"end"));
            bool ok=true;
            for(QString format:{"txt","lrc","vtt","srt"})
                ok&=ai->saveCaptions(dir+"/caption."+format,format);
            ok=ok && ai->useCaptions() && studio.lyrics().size()==lines.size();
            auto cue=studio.lyrics().value(0).toMap();
            qInfo()<<(ok && str(cue,"text")=="Verified speech." && std::abs(number(cue,"time")-.09)<.001?"PASS edit, export and bind":"FAIL captions")<<studio.lyrics().size();
        }
        if(key=="fineTune" && ai) {
            auto t=probeFile(studio.dataDir()+"/Detuned.wav");
            if(t.isEmpty()){qWarning()<<"FAIL no tuning stimulus";return;}
            auto uid=studio.library()->insertOrUpdate(t);studio.library()->commitChanges();
            studio.setting("language","zh");studio.setting("autoplay",false);studio.setting("mute",true);
            studio.enqueue(uid,4);
            ai->run("notes",{{"id",uid},{"compute",0}});
        }
        if(key=="tuningResult" && ai) {
            auto n=ai->note(0);
            qInfo()<<(std::abs(number(n,"hz")-442.4)<.1?"PASS spectral detuning":"FAIL tuning")<<n<<ai->notes();
        }
        if(key=="vocal" && ai) {
            QMetaObject::invokeMethod(window,"openAi",Q_ARG(QVariant,studio.current()),Q_ARG(QVariant,4));
            ai->run("voice",{{"id",studio.id()},{"compute",0}});
        }
        if(key=="voiceStats" && ai) {
            auto s=ai->voice();
            bool muted=number(ai->voiceAt(.26),"hz")==0 && number(ai->voiceAt(7.93),"hz")==0;
            const bool valid=muted && integer(s,"count")==800 && integer(s,"voiced")>600 &&
                std::abs(number(s,"median")-442.4)<5 && std::abs(number(ai->voiceAt(6.4),"hz")-442.4)<5;
            qInfo()<<(valid && ai->exportVoice(studio.dataDir()+"/contour.csv")?"PASS F0 tracking and silence":"FAIL pitch")<<muted<<s<<ai->state();
        }
        if(key=="bandSplit" && ai) {
            auto t=probeFile(studio.dataDir()+"/Speech.wav");
            if(t.isEmpty()){qWarning()<<"FAIL no speech stimulus";return;}
            auto uid=studio.library()->insertOrUpdate(t);studio.library()->commitChanges();
            studio.setting("autoplay",false);studio.setting("mute",true);studio.enqueue(uid,4);
            ai->run("separate",{{"id",uid},{"compute",0},{"roformer",true},{"folder",studio.dataDir()}});
        }
        if(key=="vocalMix" && ai) {
            auto x=ai->exports();
            auto parts=x["stems"].toList();
            qInfo()<<"BS-RoFormer"<<ai->state();
            if(parts.size()!=2 || str(x,"model")!="BS-RoFormer"){qWarning()<<"FAIL band split";return;}
            auto a=excerpt(studio.current(),44100,0.,9.);
            auto v=excerpt(probeFile(str(parts[0].toMap(),"path")),44100,0.,9.);
            auto b=excerpt(probeFile(str(parts[1].toMap(),"path")),44100,0.,9.);
            if(a.frames()!=v.frames() || v.frames()!=b.frames() || a.frames()<200000){qWarning()<<"FAIL shape";return;}
            double sq=0,voice=0,back=0,peak=0;
            for(int i=0;i<2*a.frames();++i) {
                sq+=a.pcm[i]*a.pcm[i];voice+=v.pcm[i]*v.pcm[i];back+=b.pcm[i]*b.pcm[i];
                peak=std::max(peak,std::abs(double(v.pcm[i])+b.pcm[i]-a.pcm[i]));
            }
            qInfo()<<(peak<1.e-6 && voice>sq*.45 && back<sq*.4?"PASS BS-RoFormer speech":"FAIL BS-RoFormer speech")<<a.frames()<<peak<<voice/sq<<back/sq;
        }
        if(key=="noteProbe" && ai) {
            auto file=studio.dataDir()+"/Gated tones.wav";
            auto t=probeFile(file);
            if(t.isEmpty()){qWarning()<<"FAIL no stimulus";return;}
            auto uid=studio.library()->insertOrUpdate(t);studio.library()->commitChanges();
            studio.setting("language","en");studio.setting("textScale",1.16);
            studio.setting("autoplay",false);studio.setting("mute",true);
            studio.enqueue(uid,4);studio.selectRange(.16,3.5);
            QMetaObject::invokeMethod(window,"openAi",Q_ARG(QVariant,studio.current()),Q_ARG(QVariant,3));
            ai->run("notes",{{"id",uid},{"compute",0},{"from",.16},{"length",3.34}});
        }
        if(key=="noteSave" && ai) {
            qInfo()<<"Notes"<<ai->state()<<ai->notes();
            int hits=0,other=0;
            for(int i=0;i<integer(ai->notes(),"count");++i) {
                auto t=ai->note(i);
                auto k=integer(t,"midi");
                auto onset=number(t,"start"),end=number(t,"end");
                qInfo()<<"Probe"<<k<<onset<<end<<number(t,"hz")<<number(t,"score");
                if(k==69 && std::abs(onset-.41)<.10 && std::abs(end-3.19)<.13)++hits;
                if(k==76 && std::abs(onset-2.22)<.10 && std::abs(end-2.94)<.13)++other;
            }
            auto base=studio.dataDir()+"/detected";
            auto ok=ai->exportNotes(base+".mid",true) && ai->exportNotes(base+".csv",false);
            qInfo()<<(hits==1 && other==1 && ok?"PASS Basic Pitch overlap and export":"FAIL Basic Pitch")<<ok;
        }
        if(key=="aicases") {
            for(auto kind:{1,5}) {
                auto t=toneTrack({{"kind",kind},{"level",-20.},{"freq",866.},{"seconds",4.},{"rate",48000}});
                auto path=studio.dataDir()+QString("/AI stimulus %1.wav").arg(kind);
                if(!QFileInfo::exists(path)) {
                    auto test=renderAudio(t,path,0.,4.,defaultDsp(),48000,32,false,std::make_shared<Job>());
                    if(!test.error.isEmpty())qWarning()<<"FAIL signal creation"<<test.error;
                }
                studio.library()->insertOrUpdate(probeFile(path));
            }
            studio.library()->commitChanges();
        }
        if(key=="aiterms" && ai) {
            auto words=last->contains("en")?"white noise and static":"纯音乐，管弦乐，鼓和弦乐";
            ai->run("terms",{{"query",words},{"compute",0}});
            QMetaObject::invokeMethod(window,"openAi",Q_ARG(QVariant,studio.current()),Q_ARG(QVariant,0));
        }
        if(key=="aienreport" && ai)qInfo()<<"English query"<<ai->state()<<ai->results();
        if(key=="aisimilar" && ai) {
            qInfo()<<"Terms"<<ai->state()<<ai->results();
            ai->run("similar",{{"id",studio.id()},{"compute",0}});
        }
        if(key=="aiduo" && ai) {
            ai->run("separate",{{"id",studio.id()},{"folder",studio.dataDir()},{"four",false},{"from",71.3},{"length",12.5},{"compute",2}});
            QMetaObject::invokeMethod(window,"openAi",Q_ARG(QVariant,studio.current()),Q_ARG(QVariant,2));
        }
        if(key=="aiduoreport" && ai) {
            const auto exports=ai->exports();
            auto parts=exports.value("stems").toList();
            qInfo()<<"Two stem provider"<<ai->state();
            if(parts.size()!=2){qWarning()<<"FAIL two stems";return;}
            auto input=excerpt(studio.current(),44100,71.3,12.5);
            auto voices=excerpt(probeFile(str(parts.at(0).toMap(),"path")),44100,0.,12.5);
            auto band=excerpt(probeFile(str(parts.at(1).toMap(),"path")),44100,0.,12.5);
            if(input.frames()!=551250 || input.frames()!=voices.frames() || input.frames()!=band.frames()) {qWarning()<<"FAIL two-stem length";return;}
            double peak=0.,err=0.;
            for(size_t i=0;i<input.pcm.size();++i) {
                peak=std::max({peak,std::abs(double(voices.pcm[i])),std::abs(double(band.pcm[i]))});
                err=std::max(err,std::abs(double(voices.pcm[i])+band.pcm[i]-input.pcm[i]));
            }
            qInfo()<<(peak<=2 && err<1.e-6 && !ai->state().contains("fallback")?"PASS two-stem DirectML":"FAIL two-stem DirectML")<<input.frames()<<peak<<err;
        }
        if(key=="aiseparate" && ai) {
            auto state=ai->state();auto ranked=ai->results();
            if(str(state,"operation")=="similar")
                qInfo()<<(ranked.size()==2 && integer(state,"processed")==0?"PASS indexed neighbor search":"FAIL neighbor search")<<state;
            ai->run("separate",{{"id",studio.id()},{"folder",studio.dataDir()},{"four",true},{"from",35.6},{"length",9.12},{"compute",0}});
            QMetaObject::invokeMethod(window,"openAi",Q_ARG(QVariant,studio.current()),Q_ARG(QVariant,2));
        }
        if(key=="aireport" && ai) {
            qInfo()<<"Inference status"<<ai->state();
            auto result=ai->exports();
            const int n=integer(result,"frames");
            if(n<=0 || n>44100*15 || result.value("stems").toList().size()!=4) {qWarning()<<"FAIL separation";return;}
            auto input=excerpt(studio.current(),44100,35.6,9.12);
            Samples sum(2*n);
            bool valid=n==input.frames();
            for(auto item:result.value("stems").toList()) {
                auto part=excerpt(probeFile(str(item.toMap(),"path")),44100,0.,9.12);
                if(part.frames()!=n){valid=false;break;}
                double sq=0.;
                for(int i=0;i<2*n;++i) {sum[i]+=part.pcm[i];sq+=part.pcm[i]*double(part.pcm[i]);}
                auto level=db(std::sqrt(sq/(2*n)));
                qInfo()<<str(item.toMap(),"key")<<level;
                if(level< -120 || level>0 || !std::isfinite(level))valid=false;
            }
            double peak=0;
            for(int k=0;valid && k<2*n;++k)peak=std::max(peak,std::abs(double(sum[k])-input.pcm[k]));
            qInfo()<<(valid && peak<.000001?"PASS four-stem overlap, frame count and recombination":"FAIL stems")<<n<<peak;
        }
        if(key=="picker") {
            studio.setting("autoplay",false);
            studio.setting("mute",true);
            auto *picker=window->findChild<QObject*>("audioPicker");
            const auto file=qEnvironmentVariable("AURALIS_TEST_MP3");
            if(!picker || !QFileInfo(file).isFile()){qWarning()<<"Missing test source or picker";return;}
            picker->setProperty("currentFolder",QUrl::fromLocalFile(QFileInfo(file).absolutePath()));
            qInfo()<<"Native audio picker"<<file;
            QObject::connect(&studio,&Studio::message,window,[](const QString &s){qInfo()<<"Notice"<<s;});
            QMetaObject::invokeMethod(window,"openFiles",Q_ARG(QVariant,4));
        }
        if(key=="mediaaudit") {
            const auto t=studio.current();
            auto pic=studio.pictureInfo(t);
            auto file=studio.dataDir()+"/embedded."+str(pic,"ext");
            auto match=QFileInfo(str(t,"path"))==QFileInfo(qEnvironmentVariable("AURALIS_TEST_MP3"));
            bool ok=match && str(t,"codec")=="MP3" && integer(t,"rate")==44100 && number(t,"duration")>0
                && !str(t,"disc").isEmpty() && !str(t,"track").isEmpty() && number(pic,"bytes")>0 && !studio.lyrics().isEmpty();
            qInfo()<<(ok?"PASS native file selection":"FAIL native file selection")<<str(t,"codec")<<str(t,"tagFormat")
                <<number(t,"duration")<<integer(t,"rate")<<integer(t,"kbps")<<str(t,"disc")<<str(t,"track")<<str(t,"encoder")
                <<pic<<"tag names"<<t.value("tags").toMap().keys()<<"auto lyrics"<<studio.lyrics().size()<<str(t,"sidecar");
            if(ok) {
                studio.exportFile(file,"cover",{{"id",studio.id()}});
                studio.exportFile(studio.dataDir()+"/song.json","metadata",{{"id",studio.id()}});
            }
        }
        if(key=="pictureaudit") {
            auto t=studio.current();auto pic=studio.pictureInfo(t);
            auto file=studio.dataDir()+"/embedded."+str(pic,"ext");
            QImageReader reader(file);
            auto size=reader.size();
            auto ok=size.isValid() && size.width()==integer(pic,"width") && size.height()==integer(pic,"height") &&
                QFileInfo(file).size()==pic.value("bytes").toLongLong() && QFileInfo(studio.dataDir()+"/song.json").size()>0;
            qInfo()<<(ok?"PASS exported original artwork & metadata":"FAIL artwork export")<<size<<QFileInfo(file).size()
                <<"analysis"<<number(studio.report(),"frames")<<number(studio.report(),"lufs");
            QMetaObject::invokeMethod(window,"openDetails",Q_ARG(QVariant,t));
        }
        if(key=="lyricbind") {
            const auto path=studio.dataDir()+"/手动导入.vtt";
            writeBytes(path,"WEBVTT\n\n00:00.120 --> 00:01.300\nLine 1\n\n00:01.310 --> 00:02.300\nLine 2\n");
            studio.importLyrics(studio.id(),QUrl::fromLocalFile(path));studio.setLyricOffset(studio.id(),.35);
            auto l=studio.lyrics();
            bool ok=l.size()==2 && number(l[0].toMap(),"time")==.12 && number(l[1].toMap(),"end")==2.3;
            qInfo()<<(ok?"PASS manual lyric binding":"FAIL lyric binding")<<str(studio.current(),"lyricName");
        }
        if(key=="lyricrestore") {
            auto t=studio.current();
            auto passed=studio.lyrics().size()==2 && number(t,"lyricOffset")==.35 && str(t,"lyricName")=="手动导入.vtt";
            studio.clearLyrics(studio.id());
            qInfo()<<(passed && studio.lyrics().size()==1 && str(studio.current(),"lyricName").isEmpty()?
                "PASS persisted lyrics, sync offset and restored sidecar":"FAIL persisted lyrics");
        }
        if(key=="selected") {
            auto t=studio.current();
            qInfo()<<"Selected"<<str(t,"path")<<str(t,"codec")<<number(t,"duration")<<studio.library()->total();
        }
        if(key=="ingest") {
            // Each line is metadata only. No sockets or media files are opened.
            auto *c=studio.library();
            auto path=studio.dataDir()+"/ingest.m3u8";
            QByteArray playlist="#EXTM3U\n";
            int count=5000;
            auto seed=newId().left(8).toLatin1();
            for(int i=0;i<count;++i)
                playlist+="https://"+seed+".invalid/archive/"+QByteArray::number(i)+"\n";
            if(!writeBytes(path,playlist))qWarning()<<"FAIL to create import metadata";
            struct Probe {QElapsedTimer clock;int batches=0,pulses=0;bool active=false;};
            auto probe=std::make_shared<Probe>();
            auto *pulse=new QTimer(window);
            pulse->setTimerType(Qt::PreciseTimer);
            pulse->setInterval(2);
            QObject::connect(pulse,&QTimer::timeout,window,[probe]{
                if(probe->active)++probe->pulses;
            });
            QObject::connect(c,&Catalog::importProgress,pulse,[c,probe]{
                if(c->importPercent()>=0) {probe->active=true;++probe->batches;}
            });
            QObject::connect(c,&Catalog::importingChanged,pulse,[c,pulse,probe,count,prior=c->total()]{
                if(c->importing())return;
                bool ok=c->total()==prior+count && probe->batches>=20 && probe->pulses>=4 && c->error().isEmpty();
                qInfo()<<(ok?"PASS sliced import":"FAIL sliced import")<<c->total()-prior<<"rows in"<<probe->batches
                       <<"batches,"<<probe->pulses<<"event loop pulses,"<<probe->clock.elapsed()<<"ms"<<c->error();
                pulse->stop();pulse->deleteLater();
            });
            probe->clock.start();pulse->start();
            studio.openPath(path,0);
            Analysis a;
            a.track=toneTrack({{"kind",1},{"freq",613.},{"seconds",1.}});
            a.n=256;a.hop=64;a.rate=48000;a.frames=48000;a.end=1.;a.stride=100;
            a.wave.resize(480);a.spectrum.resize(129);a.bandIntegral.resize(130);
            auto changed=a.track;changed["generator"]=Map{{"kind",1},{"freq",631.},{"seconds",1.}};
            auto shorter=a.track;shorter["duration"]=.98;
            auto file=studio.dataDir()+"/cache/parameters.az";
            bool cache=a.store(file) && Analysis::load(file,a.track,{}) && !Analysis::load(file,changed,{}) && !Analysis::load(file,shorter,{});
            qInfo()<<(cache?"PASS generator and segment cache identity":"FAIL cache identity");
        }
        if(key=="collision") {
            auto q=studio.queue();
            if(q.size()>=4) {
                auto src=q[1].toMap();
                QString base=QDir(studio.dataDir()).absoluteFilePath("organize/");
                auto folder=QFileInfo(str(src,"path")).absolutePath();
                if(folder.startsWith(base+"/") || (base.endsWith('/') && folder.startsWith(base))) {
                    if(last->contains("-plan-"))studio.previewFiles({str(src,"id"),str(q[2].toMap(),"id")},{{"mode",0},{"pattern","{index} - {original}"}});
                    if(last->contains("-run-") && integer(studio.filePlan(),"ready")==1)studio.applyFiles(integer(studio.filePlan(),"revision"));
                    if(last->contains("-read-")) {
                        bool ok=integer(studio.filePlan(),"done")==1 && QFileInfo(folder+"/02 - B.flac").size()==8 &&
                            str(src,"path")==folder+"/01 - A.flac" && QFileInfo::exists(folder+"/01 - A.flac");
                        qInfo()<<(ok?"PASS collision and queue update":"FAIL collision")<<studio.filePage(0);
                    }
                }
            }
        }
        if(key=="historycursor") {
            Plot plot;plot.setKind("spectrogram");plot.setWidth(960);plot.setHeight(360);
            plot.setBegin(.94);plot.setEnd(1.);plot.setFrozen(true);
            auto r=plot.area();
            double hz=571,logPos=std::log(hz/20.)/std::log(20000./20.);
            auto reading=plot.cursor(r.center().x(),r.bottom()-logPos*r.height());
            auto age=number(studio.prefs(),"historySec")*.03;
            bool ok=std::abs(number(reading,"time")+age)<.0001 && std::abs(number(reading,"frequency")-hz)<.005 &&
                number(reading,"db",-180)>-32.;
            qInfo()<<(ok?"PASS zoomed live signal cursor":"FAIL signal cursor")<<reading;
        }
        if(key=="org") {
            static QStringList ids;
            static QString root;
            auto work=studio.dataDir()+"/organize";
            if(last->contains("-start-")) {
                root=work+"/"+newId();
                QDir().mkpath(root+"/target");
                for(auto name:{"A","B","C"}) {
                    QString file=root+"/"+name+".flac";
                    if(!QFile::copy(studio.dataDir()+"/render-flac.flac",file))continue;
                    auto t=probeFile(file);t["title"]=name;
                    ids.append(studio.library()->insertOrUpdate(t));
                }
                studio.library()->commitChanges();
                studio.queueSelection(ids,1);
                writeBytes(root+"/02 - B.flac","existing");
                QMetaObject::invokeMethod(window,"organize",Q_ARG(QVariant,QVariant(ids)));
            } else if(last->contains("-rename-")) {
                auto p=studio.filePlan();
                qInfo()<<"File preview"<<p;
                if(integer(p,"ready")==2)studio.applyFiles(integer(p,"revision"));
            } else if(last->contains("-copy-")) {
                auto rename=studio.filePlan();
                bool ok=integer(rename,"done")==2 && QFileInfo(root+"/02 - B.flac").size()==8 && studio.queue().last().toMap()["path"]==root+"/03 - C.flac";
                qInfo()<<(ok?"PASS rename conflict and references":"FAIL rename")<<rename;
                studio.previewFiles({ids.first()},{{"mode",1},{"folder",root+"/target"},{"pattern","{artist} - {original}"},{"folders",2}});
            } else if(last->contains("-move-")) {
                auto old=studio.filePlan();
                bool ok=integer(old,"done")==1 && QFileInfo::exists(root+"/01 - A.flac");
                qInfo()<<(ok?"PASS copy":"FAIL copy")<<old;
                studio.previewFiles({ids.last()},{{"mode",2},{"folder",root+"/target"},{"pattern","{original}"}});
            } else if(last->contains("-apply"))studio.applyFiles(integer(studio.filePlan(),"revision"));
            else if(last->contains("-end-")) {
                QString target=root+"/target/03 - C.flac";
                auto entry=studio.library()->entry(ids.last());
                bool ok=integer(studio.filePlan(),"done")==1 && QFileInfo::exists(target) && !QFileInfo::exists(root+"/03 - C.flac") &&
                    str(entry,"path")==target && str(studio.queue().last().toMap(),"path")==target;
                qInfo()<<(ok?"PASS move retained ID":"FAIL move")<<studio.filePlan();
            }
        }
        if(key=="restore") {
            QFile f(studio.dataDir()+"/workstation.auralis");f.open(QIODevice::ReadOnly);
            auto state=fromJson(f.readAll());
            auto opts=state["settings"].toMap();
            opts["minHz"]=100.;opts["maxHz"]=-4;opts["textScale"]=1000;
            opts["language"]="en";opts["device"]="invalid endpoint";opts["volume"]=0;
            opts["hotkeys"]=true;opts["fft"]=9012;opts["audioRate"]=1.e20;opts["extra"]=1;opts["analysisFft"]=2048;
            state["settings"]=opts;
            auto layouts=state["layouts"].toMap();layouts["4"]=Map{{"tab",-55}};state["layouts"]=layouts;
            auto tone=toneTrack({{"kind",10},{"freq",571.},{"end",913.},{"seconds",.734},{"level",-16.}});
            state["lists"]=List{Map{{"name","Snapshot"},{"tracks",List{tone}}}};
            auto path=studio.dataDir()+"/import.auralis";writeBytes(path,serial(state).toUtf8());
            studio.setting("volume",-19.);studio.setting("language","zh");
            studio.importFile(path,"project");
            auto p=studio.prefs();
            bool ok=number(p,"minHz")<number(p,"maxHz") && str(p,"device").isEmpty() && !flag(p,"hotkeys") &&
                integer(p,"volume")==-19 && str(p,"language")=="zh" && !p.contains("extra") && integer(p,"fft")==16384 &&
                integer(p,"audioRate")==0 && integer(studio.layouts()["4"].toMap(),"tab")==0 && !studio.baseline().isEmpty();
            qInfo()<<(ok?"PASS project bounds and snapshot":"FAIL project")<<studio.reportRows(false).size()<<studio.duration();
            studio.setting("textScale",1.);
        }
        if(key=="trim" || key=="seekogg") {
            for(auto file:{"render-aac.m4a","render-vorbis.ogg"}) {
                if(key=="seekogg" && !QString(file).endsWith(".ogg"))continue;
                Reader input;
                auto track=probeFile(studio.dataDir()+"/"+file);
                int hz=integer(track,"rate"),count=qRound(number(track,"duration")*hz);
                Samples pcm(2*(count+4096));
                bool ok=count>0 && input.open(track,hz);
                int got=ok?input.read(pcm.data(),count+4096):0;
                Samples tail(1034);
                bool cut=ok && input.seek((count-517.)/hz);
                int end=cut?input.read(tail.data(),517):0;
                float delta=0;
                if(count==got && end==517)for(int j=0;j<1034;++j)delta=std::max(delta,std::abs(pcm[(count-517)*2+j]-tail[j]));
                bool pass=cut && end==517 && count==got && delta<.0001f;
                qInfo()<<(pass?"PASS presentation end":"FAIL presentation end")<<file<<count<<got<<end<<delta<<input.error();
            }
        }
        if(key=="encoders") {
            int i=0;
            for(QString codec:{"flac","alac","aac","mp3","opus","vorbis"}) {
                Map settings=defaultDsp();
                settings["audioCodec"]=codec;
                settings["audioKbps"]=192;
                int frequency=313+89*i;
                auto signal=toneTrack(Map{{"kind",1},{"seconds",1.158},{"level",-16.},{"freq",frequency},{"rate",96000}});
                signal["artist"]="Auralis 检查";
                auto destination=studio.dataDir()+"/render-"+codec+"."+Encoder::extension(codec);
                int rate=std::array{96000,44100,48000,44100,48000,48000}[i];
                auto saved=renderAudio(signal,destination,.117,1.072,settings,rate,i?16:24,false,std::make_shared<Job>());
                QString error;
                auto track=probeFile(destination,&error);
                auto result=excerpt(track,rate,0,1.2);
                double sum=0;
                for(auto v:result.pcm)sum+=v*v;
                double rms=db(std::sqrt(sum/std::max<size_t>(1,result.pcm.size())));
                bool pass=saved.error.isEmpty() && result.error.isEmpty() && std::abs(result.frames()-.955*rate)<(i<2?1.1:1200) &&
                    std::abs(rms+19.01)<1.2 && integer(track,"rate")==rate && str(track,"artist")=="Auralis 检查";
                qInfo()<<(pass?"PASS encoding":"FAIL encoding")<<codec<<str(track,"codec")<<str(track,"artist")<<rate<<integer(track,"bits")<<saved.frames<<result.frames()<<rms<<saved.error<<result.error<<error;
                ++i;
            }
        }
        if(key=="convolution") {
            constexpr int length=65536,frames=length+1553;
            Samples ir(2*length);
            for(int i=0;i<length;++i) {
                ir[2*i]=float(.002*std::cos(i*.3456));
                ir[2*i+1]=float(.003*std::sin(i*.715));
            }
            for(int k:{0,1,254,255,256,257,65535}) {ir[k*2]=.17f;ir[k*2+1]=-.09f;}
            QByteArray data;
            QDataStream w(&data,QIODevice::WriteOnly);w.setByteOrder(QDataStream::LittleEndian);
            w.writeRawData("RIFF",4);w<<quint32(36+length*8);
            w.writeRawData("WAVEfmt ",8);w<<quint32(16)<<quint16(3)<<quint16(2)<<quint32(48000)<<quint32(384000)<<quint16(8)<<quint16(32);
            w.writeRawData("data",4);w<<quint32(length*8);
            data.append(reinterpret_cast<const char*>(ir.data()),length*8);
            auto path=studio.dataDir()+"/reference-ir.wav";writeBytes(path,data);
            auto cfg=defaultDsp();cfg["bypass"]=false;cfg["ir"]=true;cfg["impulse"]=path;
            Dsp chain(cfg,48000);
            Samples x(frames*2),reference(frames*2);
            for(auto [offset,v]:{std::pair{0,1.f},std::pair{193,.28f},std::pair{533,-.19f}}) {
                x[2*offset]=x[2*offset+1]=v;
                for(int k=0;k<length*2;++k) reference[offset*2+k]+=ir[k]*v;
            }
            QElapsedTimer clock;clock.start();
            for(int i=0;i<frames;i+=271)chain.process(x.data()+2*i,std::min(271,frames-i));
            auto elapsed=clock.nsecsElapsed()/1.e6;
            float peak=0;
            for(int i=0;i<frames*2;++i)peak=std::max(peak,std::abs(reference[i]-x[i]));
            qInfo()<<(peak<1.e-6 && chain.error().isEmpty()?"PASS convolution":"FAIL convolution")<<frames<<peak<<elapsed<<"ms"<<chain.error();
        }
        if(key=="pcm") {
            QByteArray raw;
            QDataStream w(&raw,QIODevice::WriteOnly);w.setByteOrder(QDataStream::LittleEndian);
            constexpr int frames=91347,bytes=frames*8;
            w.writeRawData("RIFF",4);w<<quint32(bytes+36);
            w.writeRawData("WAVEfmt ",8);w<<quint32(16)<<quint16(1)<<quint16(2)<<quint32(44100)<<quint32(352800)<<quint16(8)<<quint16(32);
            w.writeRawData("data",4);w<<quint32(bytes);
            for(int i=0;i<frames;++i)w<<quint32(0x7fffffffu-uint32_t(i)*335833u)<<quint32(0x80000000u+uint32_t(i)*3371u);
            auto path=studio.dataDir()+"/Int32.wav";
            writeBytes(path,raw);
            auto t=probeFile(path);
            Reader src;
            bool valid=src.open(t,44100,0,{},2,32) && src.hasWords();
            std::vector<int32_t> samples(frames*2);
            valid=valid && src.readWords(samples.data(),frames)==frames;
            for(int width:{2,3,4}) {
                QByteArray result(frames*2*width,Qt::Uninitialized);
                packPcm(reinterpret_cast<uint8_t*>(result.data()),samples.data(),frames*2,width);
                for(int i=0;i<frames*2 && valid;++i)
                    valid=std::memcmp(result.constData()+i*width,raw.constData()+44+i*4+4-width,width)==0;
            }
            Reader converted;
            valid=valid && converted.open(t,48000,0,{},2,32) && !converted.hasWords();
            qInfo()<<(valid?"PASS PCM words":"FAIL PCM words")<<frames<<t<<src.error();
            studio.setting("mute",true);
            studio.setting("exclusive",false);
            studio.setting("device","");
            studio.setting("mode",0);
            studio.openFiles({path},2);
        }
        if(key=="asio")qInfo()<<(AsioPort::inspectBuffers()?"ASIO planar PCM 18 formats":"FAIL ASIO buffers");
        auto action=last->section('-',1,1);
        auto view=[&]()->QObject*{return workspace?workspace->property("item").value<QObject*>():nullptr;};
        auto property=[&](const char *name,const QVariant &v){if(auto *w=view()) w->setProperty(name,v);};
        if(key=="companions" && studio.dataDir().endsWith("companions")) {
            const auto root=studio.dataDir()+"/album";
            const auto path=root+"/Disk.01.wav";
            const auto caption=root+"/Disk.01.LRC",cover=root+"/Folder.PNG";
            auto *c=studio.library();
            auto filter=[&](int n){c->filter("","","",n,"title",false);return c->count();};
            if(action=="folder") {
                studio.setting("autoAnalyze",false);studio.setting("mute",true);studio.setting("autoplay",false);
                studio.setting("watch",false);studio.setting("space",0);
                QDir().mkpath(root);
                renderAudio(toneTrack({{"kind",1},{"seconds",2.25},{"level",-40.}}),path,0,0,defaultDsp(),48000,16,false,std::make_shared<Job>());
                c->importPaths({root},4,false);
            } else if(action=="add") {
                auto id=studio.id();auto ok=filter(11)==1 && filter(12)==1 && filter(14)==0 && filter(0)==1;
                c->rate(id,5);
                QImage art(51,45,QImage::Format_RGB32);art.fill(Qt::darkCyan);
                if(!ok || !art.save(cover) || !writeBytes(caption,"[00:01.00]Fixture A"))qWarning()<<"FAIL missing panel or fixture creation";
                c->importPaths({root},0,false);
            } else if(action=="edit") {
                auto t=studio.current();
                auto ok=filter(11)==0 && filter(12)==0 && filter(0)==1 && integer(t,"rating")==5 &&
                    str(studio.lyrics().value(0).toMap(),"text")=="Fixture A" && integer(describePicture(t),"height")==45;
                qInfo()<<(ok?"PASS incremental detection, mixed-case siblings and retained rating":"FAIL sibling detection")<<str(t,"sidecar");
                window->setProperty("coverBefore",studio.artUrl(t));
                QImage art(74,46,QImage::Format_RGB32);art.fill(Qt::darkGreen);
                if(!art.save(cover) || !writeBytes(caption,"[00:00.25]Changed fixture\n[00:01.75]Second line"))qWarning()<<"FAIL sibling write";
                c->importPaths({path},0,false);
            } else if(action=="manual") {
                const auto t=studio.current();
                auto ok=studio.lyrics().size()==2 && integer(describePicture(t),"height")==46 &&
                    studio.artUrl(t)!=window->property("coverBefore").toString();
                qInfo()<<(ok?"PASS replacement updates lyrics and image revision":"FAIL sibling content change");
                ok=filter(13)==0 && c->storeLyrics(studio.id(),"Manual.txt","Private fixture") && c->count()==1;
                const auto target=studio.dataDir()+"/New file.wav";
                if(!ok || !QFile::copy(path,target)){qWarning()<<"FAIL secondary fixture";return;}
                QFileInfo dst(target);
                c->acceptFiles({Map{{"id",studio.id()},{"target",target},{"stamp",dst.lastModified().toMSecsSinceEpoch()},
                                   {"bytes",dst.size()},{"companions",companionInfo(dst)}}},true);
                const auto other=c->get(1);
                ok=c->count()==2 && !other.contains("art") && !other.contains("sidecar") && str(other,"path")==target &&
                    str(c->lyricsFor(other).value(0).toMap(),"text")=="Private fixture";
                if(!QFile::remove(caption) || !QFile::remove(cover))qWarning()<<"FAIL fixture removal";
                qInfo()<<(ok?"PASS manual binding follows copy independently":"FAIL manual copy");
                c->importPaths({root},0,false);
            } else if(action=="removed") {
                const auto t=studio.current();
                bool ok=studio.artUrl(t).isEmpty() && !t.contains("sidecar") &&
                    str(studio.lyrics().value(0).toMap(),"text")=="Private fixture" && filter(11)==2 &&
                    filter(12)==0 && c->storeLyrics(studio.id(),{},{}) && c->count()==1 && filter(13)==1 && studio.lyrics().isEmpty();
                qInfo()<<(ok?"PASS external removal, manual precedence and live filters":"FAIL cleanup state");
                if(view())QMetaObject::invokeMethod(view(),"applySearch",Q_ARG(QVariant,QVariant(Map{{"smart",13}})),Q_ARG(QVariant,true));
            }
        }
        if(key=="metadata" && studio.dataDir().endsWith("catalogexport")) {
            auto *catalog=studio.library();
            const auto plain=[](const QVariant &value){
                return value.typeId()==qMetaTypeId<QJSValue>()?value.value<QJSValue>().toVariant():value;
            };
            if(action=="prepare") {
                studio.setting("autoAnalyze",false);studio.setting("mute",true);studio.setting("autoplay",false);
                studio.setting("language","zh");
                for(int i=0;i<4;++i) {
                    const auto path=studio.dataDir()+QString("/table%1.wav").arg(i);
                    if(i<2)renderAudio(toneTrack({{"kind",0},{"freq",350.+100*i},{"seconds",3.2+i*.25},{"level",-23.}}),
                        path,0,0,defaultDsp(),48000,24,false,std::make_shared<Job>());
                    Map track=i<2?probeFile(path):Map{{"path",path},{"type","file"},{"format","WAV"},{"rate",96000},{"channels",6},
                        {"metrics",Map{{"rate",48000},{"channels",2},{"lufs",-12.25}}}};
                    track["title"]=QString("Test %1").arg(i);
                    track["artist"]=i==3?"Outside":"Inside";
                    track["composer"]=QStringLiteral("测试, \"Composer\"");
                    track["lyricist"]="Author";track["track"]=QString("0%1").arg(i+1);
                    track["tagBpm"]="137";track["comment"]="=test";track["lyrics"]="EXCLUDE_BODY";
                    track["rating"]=4;track["plays"]=7;
                    track["artwork"]=List{Map{{"width",200},{"height",300},{"ext","png"},{"bytes",1000}}};
                    const auto id=catalog->insertOrUpdate(track);
                    if(i==1)catalog->storeLyrics(id,"EXCLUDE_NAME.txt","EXCLUDE_TEXT");
                }
                catalog->commitChanges();studio.setting("space",0);
            } else if(action=="all" && view()) {
                const Map p{{"query","rating>=4"},{"sort",1},{"reverse",false}};
                studio.setting("textScale",1.16);studio.setting("language","en");
                window->setWindowState(Qt::WindowNoState);window->resize(window->minimumSize());
                bool ok=QMetaObject::invokeMethod(view(),"applySearch",Q_ARG(QVariant,p),Q_ARG(QVariant,true)) &&
                    QMetaObject::invokeMethod(view(),"selectVisible");
                auto before=plain(view()->property("selected")).toStringList();
                if(!before.isEmpty())catalog->rate(before.front(),1);
                auto after=plain(view()->property("selected")).toStringList();
                ok=ok && before.size()==4 && after==before.mid(1) &&
                    str(plain(view()->property("focused")).toMap(),"id")==after.front();
                qInfo()<<(ok?"PASS all rows + filter changed under selection":"FAIL selection lifecycle")<<before.size()<<after.size();
                studio.showMessage("Selected tracks updated");
            } else if(action=="clear" && view()) {
                bool ok=QMetaObject::invokeMethod(view(),"setRows",Q_ARG(QVariant,List{})) &&
                    plain(view()->property("selected")).toStringList().isEmpty() && view()->property("cursorId").toString().isEmpty() &&
                    str(plain(window->property("selectedTrack")).toMap(),"id")==studio.id();
                qInfo()<<(ok?"PASS clear and restore current track":"FAIL clear selection");
            } else if(action=="select" && view()) {
                const Map p{{"query","artist:Inside"},{"sort",1},{"reverse",false}};
                bool ok=QMetaObject::invokeMethod(view(),"applySearch",Q_ARG(QVariant,p),Q_ARG(QVariant,true));
                for(int i=0;i<2;++i)ok=ok && QMetaObject::invokeMethod(view(),"chooseEntry",
                    Q_ARG(QVariant,catalog->get(i)),Q_ARG(QVariant,i?int(Qt::ControlModifier):0));
                auto selected=window->property("selectedTrack");
                ok=ok && catalog->count()==3 && QMetaObject::invokeMethod(window,"openDetails",Q_ARG(QVariant,selected));
                auto *info=window->findChild<QObject*>("trackInfoSheet");
                const auto t=info?plain(info->property("track")).toMap():Map{};
                qInfo()<<(ok && str(t,"title")=="Test 1" && str(t,"id")!=studio.id()?"PASS selection drives track information":"FAIL selected target")<<str(t,"title");
            } else if(action=="analyze" && view()) {
                if(auto *info=window->findChild<QObject*>("trackInfoSheet"))QMetaObject::invokeMethod(info,"close");
                const auto ids=plain(view()->property("selected")).toStringList();
                if(ids.size()!=2)qWarning()<<"FAIL selected count"<<ids.size();
                else studio.batchTracks(ids);
            } else if((action=="selected" || action=="filtered") && view()) {
                if(action=="filtered") {
                    property("selected",List{});studio.setting("language","en");
                    window->setWindowState(Qt::WindowNoState);window->resize(window->minimumSize());
                }
                QMetaObject::invokeMethod(view(),"exportTracks",Q_ARG(QVariant,view()->property("selected")));
            } else if(action=="csv" || action=="json") {
                auto *picker=window->findChild<QObject*>("formatPicker");
                if(!picker || !picker->property("visible").toBool())qWarning()<<"FAIL metadata format picker";
                else {
                    qInfo()<<"Metadata dialog"<<picker->property("heading");
                    QMetaObject::invokeMethod(picker,"close");
                    auto dest=QUrl::fromLocalFile(studio.dataDir()+"/tracks."+action).toString();
                    if(!QMetaObject::invokeMethod(window,"saveResult",Q_ARG(QVariant,dest)))qWarning()<<"FAIL saving metadata";
                }
            }
        }
        if(key=="playerImport" && studio.dataDir().endsWith("sampleflow")) {
            studio.setting("autoplay",false);studio.setting("mute",true);studio.setting("autoAnalyze",false);
            studio.setting("language","en");studio.setting("textScale",1.16);studio.setting("space",1);
            window->setWindowState(Qt::WindowNoState);window->resize(window->minimumSize());
            const auto path=studio.dataDir()+"/Test sweep.wav";
            renderAudio(toneTrack({{"kind",3},{"seconds",3.625},{"level",-24.}}),path,0,0,defaultDsp(),48000,24,false,std::make_shared<Job>());
            const auto id=studio.library()->insertOrUpdate(probeFile(path));studio.library()->commitChanges();
            studio.enqueue(id,4);
        }
        if(key=="retainSignal") {
            const auto current=studio.current();
            auto id=str(current,"id");
            if(!isFile(current) || !view()) {qWarning()<<"FAIL player missing";return;}
            studio.library()->storeLyrics(id,"Test.txt","Synthetic fixture");
            property("tab",1);
            QTimer::singleShot(110,window,[workspace,&studio,id]{
                auto *pane=workspace?workspace->property("item").value<QObject*>():nullptr;
                if(!pane)return;
                pane->setProperty("tab",1);studio.setLyricOffset(id,1.);
                qInfo()<<(pane->property("tab").toInt()==1?"PASS signal tab survives lyric offset":"FAIL tab changed");
            });
            Map before{{"dsdRate",2822400},{"metrics",Map{{"rate",352800},{"dsdGain",-3.},{"dsdLowpass",50000}}}};
            Map options{{"dsdGain",-3.},{"dsdPcmRate",352800},{"dsdLowpass",50000}};
            setDsdOptions(before,options);
            const bool valid=before.contains("metrics");
            options["dsdGain"]=0.;
            setDsdOptions(before,options);
            qInfo()<<(valid && !before.contains("metrics")?"PASS invalidate DSD gain measurements":"FAIL DSD measurement lifecycle");
        }
        if(key=="trackFooter")QMetaObject::invokeMethod(window,"openDetails",Q_ARG(QVariant,studio.current()));
        if(key=="aiSwitch" && ai) {
            auto *ui=window->findChild<QObject*>("trackInfoSheet");if(ui)QMetaObject::invokeMethod(ui,"close");
            QMetaObject::invokeMethod(window,"openAi",Q_ARG(QVariant,studio.current()),Q_ARG(QVariant,0));
            const QString query="A recording of a test tone";
            if(auto *w=window->findChild<QObject*>("aiWords"))w->setProperty("text",query);
            ai->run("terms",{{"query",query}});
        }
        if(key=="aiCompute" && ai) {
            auto *w=window->findChild<QObject*>("aiSheet");
            if(w)w->setProperty("page",4);
            ai->run("voice",{{"id",str(studio.current(),"id")},{"from",.125},{"length",2.5}});
        }
        if(key=="aiBack" && ai) {
            auto *w=window->findChild<QObject*>("aiSheet");
            if(w)w->setProperty("page",0);
            qInfo()<<(w && w->property("showResults").toBool()?"PASS retained text search after page changes":"FAIL cached results");
            QObject::connect(ai,&LocalAI::exportFinished,window,[](const QString &path,bool saved){
                QFile f(path);
                auto ok=saved && f.open(QIODevice::ReadOnly) && f.readAll().count('\n')==251;
                qInfo()<<(ok?"PASS async pitch CSV completion during navigation":"FAIL async CSV");
            });
            ai->saveAnalysis(studio.dataDir()+"/pitch.csv","voice");
        }
        if(key=="aiMemory") {
            if(auto *w=window->findChild<QObject*>("aiSheet")){
                w->setProperty("page",2);w->setProperty("roformer",true);
                qInfo()<<(w->property("cpuOnly").toBool()?"PASS CPU-only separation selection":"FAIL compute setting");
            }
        }
        if(key=="dynamicview") {
            property("tab",5);
            auto result=studio.report();
            bool ok=result.contains("rmsPercentileRange") && result.contains("drMeter") && result.contains("plr") && result.contains("psr") && !result.contains("dr");
            qInfo()<<(ok?"PASS distinct dynamics metrics":"FAIL dynamics metrics")<<number(result,"rmsPercentileRange")<<number(result,"drMeter")<<number(result,"plr")<<number(result,"psr");
        }
        if(key=="tool6" && action=="6")studio.setting("language","en");
        if(key=="rackscan") {
            studio.resetDsp();
            studio.scanEffects(QDir::current().absoluteFilePath(".build/out"));
        }
        if(key=="rackbuild") {
            bool ok=studio.plugins().size()==2;
            for(auto p:studio.plugins())ok=ok&&!p.toMap().contains("error");
            qInfo()<<(ok?"PASS isolated format discovery":"FAIL effect scan")<<studio.plugins();
            studio.pickEffect(QDir::current().absoluteFilePath(".build/out/GainFixture.vst3"));
        }
        if(key=="rackadd") {
            studio.pickEffect(QDir::current().absoluteFilePath(".build/out/ClapFixture.clap"));
            studio.setLayout(6,{{"module","vst"}});
        }
        if(*last=="tool6-rack-6") {
            studio.pluginValue(0,"73",.25);
            studio.pluginValue(1,"18",.75);
            studio.effect("save",1,{});
        }
        if(*last=="tool6-chain") {
            auto cfg=studio.dsp();
            auto list=Vst::rack(cfg);
            if(list.size()==2) {
                auto slot=list[1].toMap();
                auto key=str(slot,"key"),vkey=str(list[0].toMap(),"key");
                qInfo()<<(str(slot,"state").isEmpty()?"FAIL plugin state":"PASS CLAP state saved");
                list.append(Map{{"meta",slot["meta"]},{"key","second"},{"on",true}});
                cfg["effects"]=list;
                cfg["bypass"]=false;cfg["limit"]=false;
                cfg["vstParams"]=Map{{vkey,Map{{"73",.25}}},{"second",Map{{"18",.5}}}};
                Vst::normalize(cfg);
                Dsp chain(cfg,48000,6);
                Samples buffer(6*400,.5f);
                chain.process(buffer.data(),400);
                bool ok=chain.error().isEmpty() && chain.latency()==74 && buffer[0]==0.f && buffer[6*73+5]==0.f &&
                    buffer[6*74]==.046875f && buffer[6*74+5]==.1875f;
                qInfo()<<(ok?"PASS VST3 + two CLAP processors, state restore, 5.1 and summed PDC":"FAIL rack render")<<chain.error()<<chain.latency()<<buffer[6*74]<<buffer[6*74+5];
                auto source=toneTrack({{"kind",1},{"freq",800.},{"seconds",.5},{"rate",48000},{"level",-12.}});
                auto job=std::make_shared<Job>();
                auto dest=studio.dataDir()+"/pdc.wav";
                auto res=renderAudio(source,dest,0.,.5,cfg,48000,32,false,job);
                Reader reader;Samples probe(24000*2);
                bool read=reader.open(probeFile(dest),48000) && reader.read(probe.data(),24000)==24000;
                auto level=amp(-12)*.25*.75*.5;
                qInfo()<<(read && res.frames==24000 && std::abs(probe[30]-level)<1e-6 && std::abs(probe[23985*2]+level)<1e-6?
                    "PASS latency-trimmed file and flushed tail":"FAIL export PDC")<<res.error<<res.frames<<level<<probe[30]<<probe[23985*2];
                studio.effect("curve",0,{{"id","73"},{"points",List{Map{{"time",.0},{"value",.25}},Map{{"time",.5},{"value",.75}}}}});
                cfg=studio.dsp();chain.updateVst(cfg.value("vstParams").toMap(),cfg.value("automation").toMap());
                buffer.assign(6*400,.5f);chain.process(buffer.data(),400,.5);
                qInfo()<<(buffer[6*99]==.140625f?"PASS automation seek":"FAIL timeline")<<buffer[6*99];
                chain.updateVst(Map{{vkey,Map{{"73",.9375}}}},{});
                buffer.assign(6*400,.5f);chain.process(buffer.data(),400);
                auto error=chain.error();

                qInfo()<<(error.startsWith("Effect|"+vkey+"|") && buffer[6*99]==.1875f?"PASS failed stage isolated and later stages still active":"FAIL bypass")<<error<<buffer[6*99];
            } else qInfo()<<"FAIL rack count"<<list.size();
        }
        if(key=="rackend") {
            if(auto *w=window->findChild<QQuickWindow*>("tool6"))w->close();
            studio.resetDsp();
            studio.setLayout(6,{});
        }
        if(key=="tool7"){studio.setting("highContrast",false);studio.setting("theme",1);}
        if(key=="toolscheck"){studio.setting("theme",0);studio.setting("language","zh");}
        if(key=="manual") {
            auto *book=window->findChild<QObject*>("guideBook");
            if(action=="show") {
                QMetaObject::invokeMethod(window,"openHandbook");
            } else if(action=="search" && book) {
                auto *query=book->findChild<QObject*>("guideQuery");
                if(query)query->setProperty("text","Welch");
                if(query)QMetaObject::invokeMethod(query,"accepted");
                qInfo()<<(query && book->property("current").toInt()==5?"PASS manual search":"FAIL guide search")<<book->property("current");
            } else if(action=="translation" && book) {
                studio.setting("language","en");
                bool good=studio.guide(true).count("\n## ")==14 && studio.guide(false).count("\n## ")==14 &&
                    book->property("current").toInt()==5 && book->property("heading").toString().startsWith("User guide");
                qInfo()<<(good?"PASS guide 14 paired chapters":"FAIL guide")<<book->property("heading");
            } else qWarning()<<"FAIL guide access";
        }
        if(key=="vector") {
            constexpr int n=512;
            Spectrum spec(n,0);
            Samples signal(n*2);
            double maxError=0;
            for(int i=0;i<n;++i) {
                signal[2*i]=.67f*std::sin(tau*17.41*i/n)+.05f;
                signal[2*i+1]=.32f*std::cos(tau*58.13*i/n)-.015f;
            }
            for(int mode=1;mode<=4;++mode) {
                const int count=mode==1?461:n;
                if(mode<=2)spec.measure(signal.data()+mode-1,2,count);
                else spec.measureStereo(signal.data(),mode);
                for(int k=0;k<=n/2;++k) {
                    std::complex<double> sum{};
                    for(int i=0;i<count;++i) {
                        double l=signal[2*i],r=signal[2*i+1];
                        auto v=mode==1?l:mode==2?r:mode==3?.5*(l+r):.5*(l-r);
                        sum+=v*(.5-.5*std::cos(tau*i/n))*std::polar(1.,-tau*i*k/n);
                    }
                    double value=std::abs(sum)*(k==0 || k==n/2?2.:4.)/n;
                    maxError=std::max(maxError,std::abs(value-spec.values[k]));
                }
            }
            auto img=coverImage(studio.dataDir()+"/cover-probe.webp",160,0);
            bool art=img.size()==QSize(256,160) && img.pixelColor(25,25)==QColor(32,124,190) &&
                    std::abs(img.pixelColor(190,70).alpha()-128)<=1;
            qInfo()<<(art?"PASS WebP thumbnail and alpha":"FAIL WebP")<<img.size();
            qInfo()<<(maxError<2.e-7?"PASS SIMD vs DFT":"FAIL FFT SIMD")<<maxError<<studio.diagnostics();
            QMetaObject::invokeMethod(window,"openSettings",Q_ARG(QVariant,5));
        }
        if(key=="metergrab") {
            if(action=="freeze") {
                Audition fade(48000,0);
                Samples left(2*482,.75f),right(2*482,-.25f);
                fade.render(left.data(),right.data(),73,2,1,1,1);
                fade.render(left.data()+146,right.data()+146,169,2,1,1,1);
                fade.render(left.data()+484,right.data()+484,240,2,2,1,1);
                float maxStep=0;
                for(int i=1;i<482;++i)maxStep=std::max(maxStep,std::abs(left[i*2]-left[i*2-2]));
                bool ramp=maxStep<.008 && left[0]>.749 && left[478]==-.25f && left.back()==1.f;
                qInfo()<<(ramp?"PASS sample ramp across uneven blocks":"FAIL audition ramp")<<maxStep;
                auto frame=studio.liveData();
                if(frame && frame->valid() && !frame->history.empty()) {
                    Plot plot;plot.setKind("spectrogram");plot.setFrozen(true);
                    window->setProperty("heldTitle",frame->title);
                    window->setProperty("heldCell",frame->history.back().bands.at(294));
                    studio.setting("autoAnalyze",false);
                    studio.loadSignal(0,false);
                    int id=plot.stageMeter();
                    if(!id)qWarning()<<"FAIL staging frozen plot";
                    else studio.exportFile(studio.dataDir()+"/held.json","meter",{{"kind","spectrogram"},{"frame",id}});
                } else qWarning()<<"FAIL missing preview";
            } else if(action=="read") {
                QFile f(studio.dataDir()+"/held.json");f.open(QIODevice::ReadOnly);
                auto obj=QJsonDocument::fromJson(f.readAll()).object();
                auto rows=obj["rows"].toArray();
                auto line=rows.isEmpty()?QJsonArray{}:rows.last().toArray();
                bool ok=line.size()==769 && line.first().toDouble()==0 && obj["track"].toString()==window->property("heldTitle").toString() &&
                    obj["track"].toString()!=displayName(studio.current(),studio.english()) &&
                    std::abs(line.at(295).toDouble()-window->property("heldCell").toDouble())<.00001;
                qInfo()<<(ok?"PASS pinned history data":"FAIL frozen matrix")<<obj["track"]<<rows.size()<<line.size();
                auto path=studio.dataDir()+"/scope.csv";
                auto live=studio.liveData();
                bool wrote=writeMeterData(path,"scope",live,2,false,std::make_shared<Job>());
                QFile csv(path);csv.open(QIODevice::ReadOnly);
                auto lines=csv.readAll().trimmed().split('\n');
                auto last=lines.last().split(',');
                bool pairs=wrote && live && lines.size()==live->wave.size()/2+1 && last.size()==5 &&
                    std::abs(last.at(3).toDouble()-.5*(last.at(1).toDouble()+last.at(2).toDouble()))<1.e-7;
                qInfo()<<(pairs?"PASS waveform rows and Mid/Side":"FAIL scope")<<lines.size()-1;
            }
        }
        if(key=="shelf") {
            auto *catalog=studio.library();
            const auto name=QStringLiteral("远程流 · 归档");
            if(action=="save") {
                const Map p{{"query","format:https"},{"sort",1},{"group",0},{"smart",0},{"reverse",false}};
                const bool stored=catalog->saveSearch(name,p);
                bool ok=view() && QMetaObject::invokeMethod(view(),"applySearch",Q_ARG(QVariant,p),Q_ARG(QVariant,true));
                auto prior=studio.queueCount();
                studio.addFiltered(1);
                const auto visible=catalog->count();
                auto before=str(studio.queueItem(prior),"path");
                if(visible>2)studio.move(prior,prior+2);
                ok=ok && stored && visible>2000 && studio.queueCount()==prior+visible &&
                     before==str(studio.queueItem(prior+2),"path");
                qInfo()<<(ok?"PASS virtual queue and saved filters":"FAIL queue")<<visible<<prior<<before<<studio.layouts()["0"];
                studio.persist();
                QMetaObject::invokeMethod(view(),"searches");
            } else if(action=="restore") {
                auto fields=catalog->searchFields(name);
                auto state=catalog->session().value("lists").toList();
                int shortIds=0;
                for(const auto &v:state)
                    for(const auto &media:v.toMap().value("tracks").toList())if(media.typeId()==QMetaType::QString)++shortIds;
                bool ok=!fields.isEmpty() && shortIds>2000 && catalog->count()>2000 && studio.queueCount()>=catalog->count() &&
                    studio.layouts()["0"].toMap()["filter"].toMap()["query"]==fields["query"];
                qInfo()<<(ok?"PASS smart list and compact session restore":"FAIL smart list restore")<<fields<<shortIds<<studio.queueCount()<<catalog->count();
            } else if(action=="player")property("tab",3);
        }
        if(key=="refine") {
            if(action=="area") {
                property("kindIndex",0);property("boxSelect",true);
                studio.selectRange(.193,.491);studio.selectBand(450,700);
                QMetaObject::invokeMethod(view(),"view",Q_ARG(QVariant,.18),Q_ARG(QVariant,.74));
                property("bandZoom",true);
            } else if(action=="cursor") {
                auto detail=studio.detailData();
                Plot chart;chart.setKind("heat");chart.setBegin(.18);chart.setEnd(.74);
                chart.setWidth(820);chart.setHeight(350);chart.setFocusBand(true);
                auto y=chart.frequencyY(571.);
                auto value=chart.cursor(chart.area().center().x(),y);
                double share=number(studio.report(),"bandShare");
                bool ok=detail && detail->heat.depth()==16 && detail->heat.height()==1200 && std::abs(chart.frequencyAt(y)-571.)<.0001 &&
                    std::abs(number(value,"db")+22)<2. && share>49. && share<51.;
                qInfo()<<(ok?"PASS detailed STFT and integrated band":"FAIL detailed STFT")<<value<<share<<studio.detailStep();
                studio.analyzeNow(true,true);
            } else if(action=="shift") {
                auto original=studio.offlineData();
                auto selected=studio.regionData();
                auto before=number(studio.region(),"bandShare");
                studio.selectBand(450,0);
                auto after=number(studio.region(),"bandShare");
                bool ok=studio.offlineData()==original && studio.regionData()==selected && before>49 && before<51 && after>99.5 &&
                   number(studio.report(),"low")==450 && !studio.job().contains("active");
                qInfo()<<(ok?"PASS adjust band in place":"FAIL adjust band")<<before<<after;
            }
        }
        if(key=="en")studio.setting("language","en");
        if(key=="zh")studio.setting("language","zh");
        if(key=="light")studio.setting("theme",1);
        if(key=="dark")studio.setting("theme",0);
        if(key=="small")window->resize(1160,730);
        if(key=="wide")window->resize(1580,960);
        if(key=="settings")emit studio.requestSettings();
        if(key=="tab")property("tab",action.toInt());
        if(key=="module")property("key",action);
        if(key=="plot")property("kindIndex",action.toInt());
        if(key=="diff")property("mode",action.toInt());
        if(key=="graph")property("graph",action.toInt());
        if(key=="scaleread"){
            auto result=studio.offlineData();
            if(result && result->scales) {
                for(const QImage *img:{&result->scales->cqt,&result->scales->morlet}) {
                    int y=0,v=0;
                    for(int row=0;row<img->height();++row) {
                        auto value=reinterpret_cast<const quint16*>(img->constScanLine(row))[img->width()/2];
                        if(value>v){v=value;y=row;}
                    }
                    double freq=ScaleImages::base*std::exp2((img->height()-1-y)/double(ScaleImages::bins));
                    qInfo()<<(std::abs(freq-997)<15?"Scale ridge":"FAIL")<<freq<<v*144./65535.-144.;
                }
            } else qInfo()<<"FAIL missing scale maps";
            property("kindIndex",18);
        }
        if(key=="gpu") {
            if(action=="new") {
                studio.setting("language","zh");studio.setting("theme",0);
                studio.setting("mute",true);studio.setting("historySec",2.);
                studio.setting("mode",2);
                studio.choose(0,false);studio.playNext(3);studio.move(1,2);
                bool valid=studio.queuedNext()==2;
                studio.setting("mode",3);
                studio.next(1);
                qInfo()<<(valid && studio.id()==str(studio.queue().at(2).toMap(),"id") && studio.queuedNext()==-1?"Queue override PASS":"FAIL queue")
                   <<studio.index();
                studio.choose(0,false);studio.setting("mode",0);
                studio.setting("palette",2);
                studio.play();
            } else if(action=="seek") {
                property("solo",1);
                // Application's window message used by SMTC.
                PostMessageW(HWND(window->winId()),WM_APP+0x23a,0,40000000);
            } else if(action=="diff") {
                qInfo()<<(studio.position()>4?"PASS system seek":"FAIL seek")<<studio.position()<<studio.device().value("id");
                studio.stop();
                studio.setting("historySec",8.);studio.setting("palette",1);
            } else if(action=="zoom"){
                property("kindIndex",0);property("startPos",.21);property("endPos",.67);
            } else if(action=="tidy")studio.setting("palette",0);
        }
        if(key=="rtp24") {
            QUdpSocket sender,reservation;
            const QHostAddress local(QHostAddress::LocalHost);
            reservation.bind(local,0);const auto port=reservation.localPort();reservation.close();
            QElapsedTimer clock;clock.start();
            Reader decoder;
            const auto track=streamTrack(QString("rtp://127.0.0.1:%1").arg(port),96000,2,24);
            bool ok=decoder.open(track,96000,0,[&]{return clock.elapsed()>1200;});
            const int levels[]{-8388608,-8388607,-65537,-1,0,1,65537,8388607};
            for(int i:{-1,0,2,1}) {
                QByteArray packet(12+72*6,0);
                packet[0]=char(0x80);packet[1]=i<0?10:98;
                qToBigEndian<quint16>(quint16(65535+i),packet.data()+2);
                qToBigEndian<quint32>(quint32(i*72),packet.data()+4);
                qToBigEndian<quint32>(77,packet.data()+8);
                for(int j=0;j<144;++j) {
                    const auto value=quint32(levels[(j+std::max(i,0))%8]);
                    for(int k=0;k<3;++k)packet[12+3*j+k]=char(value>>(16-8*k));
                }
                sender.writeDatagram(packet,local,port);
            }
            Samples pcm(3*144);
            const auto got=ok?decoder.read(pcm.data(),216):0;
            for(int i=0;i<3;++i)for(int j=0;j<144;++j)if(pcm[i*144+j]!=float(levels[(j+i)%8])/8388608.f)ok=false;
            const auto stats=decoder.streamStats();
            qInfo()<<(ok && got==216 && stats.malformed==1 && stats.packets==3 && !stats.lost?"PASS 96 kHz RTP L24 wrap, reorder, PT and signed word boundaries":"FAIL RTP L24")
                <<got<<stats.packets<<stats.malformed<<decoder.error();
            QMetaObject::invokeMethod(window,"openDialog",Q_ARG(QVariant,"stream"),Q_ARG(QVariant,Map{}));
        }
        if(key=="rtp") {
            QUdpSocket socket,binding;
            const QHostAddress local(QHostAddress::LocalHost);
            binding.bind(local,0);quint16 port=binding.localPort();binding.close();
            QElapsedTimer stop;stop.start();
            Reader r;
            const auto track=streamTrack(QString("rtp://127.0.0.1:%1").arg(port),48000,2);
            bool ok=r.open(track,48000,0,[&]{return stop.elapsed()>850;});
            socket.writeDatagram(QByteArray("bad"),local,port);
            for(int i:{0,2,1,1,4,6,5}) {
                QByteArray p(12+64*4,0);
                p[0]=char(0x80);p[1]=char(97);
                qToBigEndian<quint16>(quint16(65534+i),p.data()+2);
                qToBigEndian<quint32>(quint32(i*64),p.data()+4);
                qToBigEndian<quint32>(23,p.data()+8);
                for(int j=0;j<128;++j)qToBigEndian<qint16>((j%2?-1:1)*(i+1)*1000,p.data()+12+2*j);
                socket.writeDatagram(p,local,port);
            }
            Samples y(448*2);
            int got=ok?r.read(y.data(),448):0;
            auto s=r.streamStats();
            for(int i=0;i<7;++i) {
                float exp=(i==3?0.f:(i+1)*1000.f/32768.f);
                if(y[128*i]!=exp || y[128*i+1]!=-exp)ok=false;
            }
            qInfo()<<(ok && got==448 && s.packets==6 && s.lost==1 && s.late==1 && s.malformed==1?"PASS RTP L16":"FAIL RTP")
                <<got<<s.packets<<s.lost<<s.late<<s.malformed<<r.error();
            QMetaObject::invokeMethod(window,"openDialog",Q_ARG(QVariant,"stream"),Q_ARG(QVariant,Map{}));
        }
        if(key=="dock") {
            if(action=="start")studio.setLayout(2,{});
            else if(action=="stack") {
                QMetaObject::invokeMethod(view(),"addPanel",Q_ARG(QVariant,1),Q_ARG(QVariant,"tab"),Q_ARG(QVariant,"waterfall"));
                QMetaObject::invokeMethod(view(),"addPanel",Q_ARG(QVariant,0),Q_ARG(QVariant,"right"),Q_ARG(QVariant,"loudness"));
                QMetaObject::invokeMethod(view(),"addPanel",Q_ARG(QVariant,3),Q_ARG(QVariant,"bottom"),Q_ARG(QVariant,"rms"));
                qInfo()<<(view()->property("count").toInt()==5?"PASS split panels":"FAIL split")<<studio.layouts().value("2");
            } else if(action=="return") {
                QMetaObject::invokeMethod(view(),"returnWindow",Q_ARG(QVariant,"vu"));
                QMetaObject::invokeMethod(view(),"closeTab",Q_ARG(QVariant,4),Q_ARG(QVariant,-1));
                QMetaObject::invokeMethod(view(),"activate",Q_ARG(QVariant,2),Q_ARG(QVariant,0));
                qInfo()<<(view()->property("count").toInt()==4?"PASS restored + return":"FAIL docking");
            } else if(action=="exit") QMetaObject::invokeMethod(window,"resetLayout");
        }
        if(key=="loadbatch") {
            QString root=studio.dataDir()+"/sets";
            studio.openPath(root,0);
        }
        if(key=="multijob") {
            auto *c=studio.library();
            property("view",2);property("groupIndex",7);
            auto root=studio.dataDir()+"/sets";
            c->filter("tonegroup","folder",root,0,"title",false);
            auto branches=c->tree({});
            property("groupValue",root);
            studio.analyzeBatch(true);
            qInfo()<<(c->count()==4 && integer(studio.job(),"workers")==3 && branches.size()>=4?"Parallel start":"FAIL")
                <<c->count()<<studio.job()<<branches.size();
        }
        if(key=="indexed") {
            auto *c=studio.library();
            auto root=studio.dataDir()+"/sets";
            c->filter("tonegroup lufs>-60","folder",root,8,"lufs",true);
            bool ok=c->count()==4;
            double prior=1.;
            for(int i=0;i<c->count();++i) {
                double lufs=number(c->get(i).value("metrics").toMap(),"lufs");
                ok=ok && lufs<prior;prior=lufs;
            }
            auto row=c->get(0);
            if(!row.isEmpty()) {
                row["title"]="CleanCal";
                c->insertOrUpdate(row,true);
                c->filter("CleanCal","folder",root,8,"lufs",true);
                ok=ok && c->count()==1;
            }
            qInfo()<<(ok?"PASS concurrent metrics + FTS replacement":"FAIL")<<c->count()<<prior<<c->error();
            QMetaObject::invokeMethod(window,"openDialog",Q_ARG(QVariant,"artwork"),
                Q_ARG(QVariant,(Map{{"entry",row},{"ids",QStringList{str(row,"id")}}})));
        }
        if(key=="regions"){
            studio.mark(.1,.7,"Region A");
            studio.mark(1.5,3.1,"Region B");
            studio.measureMarkers();
            QMetaObject::invokeMethod(window,"markedRanges");
        }
        if(key=="saveareas"){
            studio.exportFile(studio.dataDir()+"/ranges.json","markers",{});
            studio.exportFile(studio.dataDir()+"/regions.pdf","markers",{});
        }
        if(key=="dialog")QMetaObject::invokeMethod(window,"openDialog",Q_ARG(QVariant,action),Q_ARG(QVariant,Map{}));
        if(key=="options")QMetaObject::invokeMethod(window,"openSettings",Q_ARG(QVariant,action.toInt()));
        if(key=="close" && (action=="prefs" || action=="results")) {
            if(auto *popup=window->findChild<QObject*>(action=="prefs"?"generalSettings":"accuracy"))QMetaObject::invokeMethod(popup,"close");
        } else if(key=="close") {
            QKeyEvent press(QEvent::KeyPress,Qt::Key_Escape,Qt::NoModifier);
            QKeyEvent release(QEvent::KeyRelease,Qt::Key_Escape,Qt::NoModifier);
            QGuiApplication::sendEvent(window,&press);
            QGuiApplication::sendEvent(window,&release);
        }
        if(key=="files") {
            auto base=studio.dataDir()+"/workstation.";
            for(QString type:{"json","csv","pdf","html","svg"})studio.exportFile(base+type,"report",{});
            studio.exportFile(base+"auralis","project",{});
            studio.exportFile(base+"m3u8","playlist",{});
            studio.exportFile(studio.dataDir()+"/dsp.json","dsp",{});
            studio.exportFile(studio.dataDir()+"/layout.json","layout",{});
        }
        if(key=="abx") {
            if(action=="start")studio.setting("mute",true);
            if(action=="end"){studio.exportFile(studio.dataDir()+"/abx.json","compare",{});studio.leaveCompare();}
            else if(action=="reference")studio.listen("B");
            else if(action=="guess")studio.blindAction("B");
            else studio.blindAction(action);
        }
        if(key=="transfer") {
            studio.setGenerator("kind",11);property("method",2);property("graph",3);
            studio.measure({{"useGenerator",true},{"type",2},{"duration",1.}});
        }
        if(key=="overlap") {
            studio.slotTrack(0,1);studio.slotTrack(1,2);
            studio.runCompare({{"auto",true},{"match",true}});
        }
        if(key=="formats") {
            QDir d(studio.dataDir()+"/formats");
            for(auto file:d.entryList(QDir::Files)) {
                QString issue;
                auto track=probeFile(d.absoluteFilePath(file),&issue);
                Reader src;
                bool ok=!track.isEmpty() && src.open(track,0,0,{},integer(track,"channels"));
                Samples buf(8*4096);int frames=0,got=0;double peak=0;
                while(ok && (got=src.read(buf.data(),4096))>0){
                    frames+=got;
                    for(int i=0;i<src.channels()*got;++i)peak=std::max(peak,std::abs(double(buf[i])));
                }
                bool valid=ok && frames>src.rate()*.92 && peak>.04 && peak<.3 && src.error().isEmpty();
                qInfo()<<(valid?"Decoded":"FAIL")<<file<<src.rate()<<src.channels()<<frames<<peak<<issue<<src.error();
            }
        }
        if(key=="realtime"){
            if(action=="loop"){
                studio.setting("mute",true);
                studio.setting("fft",65536);
                studio.setting("fps",60);
                studio.choose(1,false);
                studio.setLoop(.23,.24,true);
                studio.play();
            } else if(action=="dsp"){
                property("layoutIndex",4);
                studio.changeDsp("bypass",false);
                studio.changeDsp("ir",true);
                studio.changeDsp("impulse",studio.dataDir()+"/delay.wav");
                studio.setting("tap",1);
                studio.setting("overlay",2);
            } else if(action=="end") {
                auto m=studio.meters();auto d=studio.device();
                bool good=studio.status()==1 && integer(m,"frames")>=12000 && integer(m,"fft")==65536 &&
                    integer(d,"underruns")==0 && number(m,"peak")>-90 && studio.position()>=.23 && studio.position()<.24;
                qInfo()<<(good?"Loop + DSP":"FAIL")<<m<<d<<studio.diagnostics();
                studio.stop();studio.setLoop(-1,-1,false);studio.resetDsp();
                studio.setting("fft",8192);studio.setting("fps",30);
                studio.setting("tap",0);studio.setting("overlay",0);
            }
        }
        if(key=="compare")studio.runCompare({{"auto",false},{"match",true}});
        if(key=="measure")studio.measure({{"useGenerator",true},{"type",0},{"freq",997.}});
        if(key=="range"){studio.selectRange(.5,2.5);studio.analyzeNow(true,false);}
        if(key=="library")studio.openFiles(List{studio.dataDir()+"/测试 997 Hz.wav",studio.dataDir()+"/stretched.wav",studio.dataDir()+"/delay.wav"},1);
        bool valid=false;int page=last->section('-',-1).toInt(&valid);
        if(valid && page>=0 && page<8)studio.setting("space",page);
        if(key=="invoke")QMetaObject::invokeMethod(window,"inspect",Q_ARG(QVariant,last->section('-',1,1)));
    });
    QTimer::singleShot(550,window,[tick]{tick->start();});
    QTimer::singleShot(args.join(" ").contains("ai")?120000:45000,&app,&QCoreApplication::quit);
}

#include "Studio.h"
#include <QQuickWindow>
#include <QJSValue>
#include <QQuickItem>

namespace audio {
// Run with a dedicated *listening-lab data directory. These are engineering
// probes with original display text. No recorded music or live input is used.
void inspectListening(const QString &key,Studio &desk,QQuickWindow *window) {
    auto pass=[](bool ok,const char *label){qInfo()<<(ok?"PASS":"FAIL")<<label;};
    if(!desk.dataDir().endsWith("listening-lab")){qWarning()<<"FAIL dedicated listening-lab directory required";return;}
    if(key=="recordSleeve") {
        window->resize(1372,860);
        const auto album=desk.library()->album(desk.id());
        pass(desk.playlists().size()==3 && desk.queueCount()==6 && album.value("ids").toStringList().size()==6,
             "saved playlists and album restored from the private library");
        QMetaObject::invokeMethod(window,"openListening");
        QMetaObject::invokeMethod(window,"openAlbum",Q_ARG(QVariant,desk.current()));
    }
    if(key=="recordAlbumRows") {
        auto *view=window->findChild<QObject*>("albumSongs");
        pass(view && view->property("height").toDouble()>=340 && view->property("contentHeight").toDouble()>=338 &&
             view->property("contentHeight").toDouble()<=view->property("height").toDouble(),"six album rows fit below the header");
        if(auto *sheet=window->findChild<QObject*>("albumSheet"))QMetaObject::invokeMethod(sheet,"close");
        QMetaObject::invokeMethod(window,"collect",Q_ARG(QVariant,QStringList{desk.id()}));
    }
    if(key=="recordDiscs") {
        desk.stop();desk.setting("mute",true);desk.setting("volume",-80.);desk.setting("autoAnalyze",false);
        desk.setting("language","zh");desk.setting("theme",0);desk.setting("mode",0);
        window->resize(1372,860);
        const auto track=probeFile(QDir::current().absoluteFilePath(".build/listening-lab/record.wav"));
        if(track.isEmpty()){qWarning()<<"FAIL missing album fixture";return;}
        QStringList ids;
        const QStringList names{"夜航","第二次落潮","只听见风","潮汐来信","灯塔","小岛以北","远岸"};
        const QStringList tracks{"1/3","10/10","2/10","1/10","2/3","3/3","1/1"};
        for(int i=0;i<names.size();++i) {
            auto t=track;
            t["id"]=newId();t["cue"]=true;t["offset"]=i*5.;t["duration"]=5.;
            t["title"]=names[i];t["album"]="海岸手记";t["track"]=tracks[i];
            t["disc"]=(i==0 || i==4 || i==5)?"2/2":"1/2";t["date"]="2026";
            t["artist"]=i==4?"Auralis & Echo":i==6?"North":"Auralis";
            t["album_artist"]=i==6?"North":"Auralis";
            ids.append(desk.library()->insertOrUpdate(t,true));
        }
        desk.library()->commitChanges();
        const QStringList order{ids[3],ids[2],ids[1],ids[0],ids[4],ids[5]};
        const auto release=desk.library()->album(ids[3]);
        pass(release.value("ids").toStringList()==order && integer(release,"discs")==2 && number(release,"duration")==30.,
             "numeric disc and track tags, album artist and same-title releases");
        window->setProperty("albumOrder",order);
        desk.library()->like(ids[3],true);
        desk.enqueue(ids[3],4);desk.seek(1.6);
        QMetaObject::invokeMethod(window,"openListening");
        QMetaObject::invokeMethod(window,"openAlbum",Q_ARG(QVariant,desk.current()));
    }
    if(key=="recordPlayAlbum") {
        auto *sheet=window->findChild<QObject*>("albumSheet");
        auto *songs=sheet?sheet->findChild<QObject*>("albumSongs"):nullptr;
        const auto ids=window->property("albumOrder").toStringList();
        pass(songs && songs->property("count").toInt()==6 && sheet->property("visible").toBool(),"album sheet lists six ordered tracks");
        if(sheet && ids.size()>1 && flag(desk.prefs(),"mute"))
            QMetaObject::invokeMethod(sheet,"play",Q_ARG(QVariant,ids[1]));
    }
    if(key=="recordCollect") {
        const auto ids=window->property("albumOrder").toStringList();
        pass(desk.queueCount()==6 && desk.index()==1 && desk.status()==1 && desk.playlists().size()==2 &&
             desk.lists.first().toMap().value("tracks").toList().size()==1,"play album from selected row and keep previous queue");
        if(ids.size()<2)return;
        window->setProperty("beforeCollect",desk.sessionId);
        pass(desk.saveToList({ids[1],ids[4],ids[1]},-1,"晚风") && desk.playlists().size()==3 &&
             !desk.saveToList({ids[4]},2,"") && desk.lists.last().toMap().value("tracks").toList().size()==2,
             "create inactive playlist without duplicates");
        QMetaObject::invokeMethod(window,"collect",Q_ARG(QVariant,ids));
    }
    if(key=="recordSaveList") {
        auto *sheet=window->findChild<QObject*>("playlistSheet");
        const auto ids=window->property("albumOrder").toStringList();
        if(sheet)QMetaObject::invokeMethod(sheet,"add",Q_ARG(QVariant,2));
        pass(sheet && !sheet->property("visible").toBool() && desk.lists.last().toMap().value("tracks").toList().size()==6 &&
             desk.sessionId==window->property("beforeCollect").toInt() && desk.status()==1 && desk.index()==1,
             "add only new songs without interrupting playback");
        if(ids.isEmpty())return;
        pass(desk.playAlbum(ids.first(),"") && desk.playlists().size()==3 && desk.index()==0,"reuse ordered album without queue proliferation");
        if(auto *page=window->findChild<QObject*>("listeningPage"))page->setProperty("queueOpen",true);
    }
    if(key=="recordShowcase") {
        int index=-1;
        for(int i=0;i<desk.queueCount();++i) {
            const auto path=str(desk.queueItem(i),"path");
            if(path.endsWith("listening-lab/record.wav")){index=i;break;}
        }
        if(index<0){qWarning()<<"FAIL missing local showcase fixture";return;}
        desk.stop();desk.setting("language","zh");desk.setting("theme",0);
        desk.setting("mute",true);desk.setting("volume",-80.);desk.setting("autoAnalyze",false);
        desk.setting("speed",1.);desk.setting("pitch",0.);desk.setting("highContrast",false);
        desk.setting("playerArt",0);desk.setting("spinCover",true);desk.setting("lyricSize",26);
        desk.setting("lyricTranslation",true);desk.setting("lyricCenter",false);
        desk.setting("mode",0);desk.setting("artBackdrop",true);desk.setting("textScale",1.);
        window->resize(1280,800);desk.choose(index,false);
        desk.setLyricOffset(desk.id(),0.);
        desk.library()->like(desk.id(),true);
        desk.seek(11.9);
        QMetaObject::invokeMethod(window,"openListening");
        if(!flag(desk.prefs(),"mute") || desk.outputs().isEmpty())return;
        auto output=std::make_shared<QFile>(".build/player.bgra");
        if(!output->open(QIODevice::NewOnly|QIODevice::WriteOnly))return;
        auto *timer=new QTimer(window);
        timer->setTimerType(Qt::PreciseTimer);timer->setInterval(10);
        window->setProperty("recordingShowcase",true);
        desk.play();
        QObject::connect(timer,&QTimer::timeout,window,[timer,window,output,&desk,frame=0,calls=0,start=QElapsedTimer{}]() mutable {
            if(++calls<2200 && desk.status()==1 && frame<300) {
                if(desk.position()<12.6 || flag(desk.device(),"waiting"))return;
                if(!frame)start.start();
                const int target=std::min(299,int(start.elapsed()*30/1000));
                if(frame>target)return;
                auto image=window->grabWindow().convertToFormat(QImage::Format_ARGB32);
                if(image.size()!=QSize(1280,800))image=image.scaled(1280,800,Qt::IgnoreAspectRatio,Qt::SmoothTransformation);
                if(!image.isNull()) {
                    if(frame<=116 && target>=116)image.save(".build/playing-still.png");
                    while(frame<=target) {
                        if(output->write(reinterpret_cast<const char*>(image.constBits()),image.sizeInBytes())!=image.sizeInBytes()){
                            calls=2200;break;
                        }
                        ++frame;
                    }
                    return;
                }
            }
            timer->stop();timer->deleteLater();output->close();
            qInfo()<<"Showcase frames"<<frame<<"duration ms"<<start.elapsed()<<"underruns"<<desk.device().value("underruns");
            window->setProperty("recordingShowcase",false);
            desk.stop();
        });
        timer->start();
    }
    if(key=="recordVisuals") {
        QTemporaryDir originals(desk.dataDir()+"/alternate-XXXXXX");
        if(originals.isValid()) {
            const auto part=originals.path()+"/light";
            writeBytes(part+".ttml","<tt><body><p>Unfinished");
            writeBytes(part+".yrc","not a timed file");
            writeBytes(part+".lrc","[00:02.30]June light");
            QString name;
            const auto lines=readLyrics({{"path",part+".wav"},{"lyrics","embedded"}},{},&name);
            pass(name=="light.lrc" && lines.size()==1 && str(lines.first().toMap(),"text")=="June light",
                 "skip malformed TTML and YRC and identify the matched LRC");
        }
        desk.setting("language","zh");desk.setting("mute",true);desk.setting("volume",-80.);
        desk.setting("autoAnalyze",false);desk.setting("theme",0);desk.setting("mode",0);
        desk.setting("crossfade",0.);desk.setting("highContrast",false);
        desk.stop();window->resize(1372,860);
        for(int i=0;i<desk.queueCount();++i)if(str(desk.queueItem(i),"path").endsWith("reference.wav")){
            desk.choose(i,false);break;
        }
        QMetaObject::invokeMethod(window,"openListening");
        if(flag(desk.prefs(),"mute") && !desk.outputs().isEmpty())desk.play();
    }
    if(key=="recordShort") {
        desk.setting("language","en");desk.setting("mute",true);desk.setting("volume",-80.);
        desk.setting("theme",1);desk.setting("mode",0);desk.setting("autoAnalyze",false);
        desk.stop();window->resize(1110,690);
        for(int i=0;i<desk.queueCount();++i)if(str(desk.queueItem(i),"path").endsWith("reference.wav")){
            desk.choose(i,false);break;
        }
        desk.seek(desk.duration()-3.);
        QMetaObject::invokeMethod(window,"openListening");
        if(flag(desk.prefs(),"mute") && !desk.outputs().isEmpty())desk.play();
    }
    if(key=="recordPreview") {
        auto *next=window->findChild<QObject*>("songUpNext");
        pass(next && next->property("visible").toBool() && str(next->property("entry").toMap(),"id")==str(desk.queueItem(desk.plannedNext()),"id"),
             "next track preview matches the planned item near end");
        auto *page=window->findChild<QObject*>("listeningPage");
        if(page)QMetaObject::invokeMethod(page,"toggleVisuals");
    }
    if(key=="recordGap") {
        auto *bars=window->findChild<QObject*>("songVisualizer");
        pass(bars && bars->property("kind").toString()=="tiny","waveform alternative on small viewport");
        desk.stop();desk.setting("language","zh");desk.setting("theme",0);
        desk.choose(0,false);
        const auto original=desk.m_lyrics;
        const auto savedOffset=desk.m_current.value("lyricOffset");
        desk.m_current["lyricOffset"]=0.;
        desk.m_lyrics=desk.parseDraft("[00:01.00]First\n[00:02.30]\n[00:11.00]Last");
        pass(desk.lyricAt(0.,true)==0 && desk.lyricAt(3.)==-1 && desk.lyricAt(3.,true)==1 && desk.lyricAt(12.)==1,
             "seek across an instrumental gap without false highlighting");
        desk.m_lyrics=original;desk.m_current["lyricOffset"]=savedOffset;
    }
    if(key=="recordBars") {
        auto *bars=window->findChild<QObject*>("songVisualizer");
        pass(bars && bars->property("visible").toBool() && bars->property("hasData").toBool()
             && bars->property("kind").toString()=="musicBars","instrumental view uses live FFT");
        pass(desk.plannedNext()==desk.index()+1 && desk.status()==1,"engine plan exposed for next track");
        desk.sleepAfter(-1);
        pass(desk.plannedNext()==-1,"end-of-track stop clears the preview");
        desk.sleepAfter(0);
    }
    if(key=="recordSwitch") {
        auto *page=window->findChild<QObject*>("listeningPage");
        desk.stop();desk.choose(0,false);desk.seek(16.25);
        if(page)QMetaObject::invokeMethod(page,"toggleVisuals");
    }
    if(key=="recordSpectrum") {
        auto *page=window->findChild<QObject*>("listeningPage");
        auto *bars=window->findChild<QObject*>("songVisualizer");
        pass(page && bars && bars->property("visible").toBool() && !desk.lyrics().isEmpty(),"switch lyrics to visualizer");
        if(page)QMetaObject::invokeMethod(page,"toggleVisuals");
    }
    if(key=="recordAlbum") {
        auto *roll=window->findChild<QObject*>("immersiveLyrics");
        pass(roll && roll->property("visible").toBool(),"return to synchronized lyrics");
        QMetaObject::invokeMethod(window,"browseCollection",Q_ARG(QVariant,2),Q_ARG(QVariant,str(desk.current(),"album")));
    }
    if(key=="recordFiltered") {
        auto *loader=window->findChild<QObject*>("workspace");
        auto *pane=loader?loader->property("item").value<QObject*>():nullptr;
        pass(pane && pane->property("groupIndex").toInt()==2 && !str(desk.current(),"album").isEmpty() &&
             pane->property("groupValue").toString()==str(desk.current(),"album"),"browse the current album in the library");
    }
    if(key=="recordOutput") {
        desk.setting("mute",true);desk.setting("volume",-80.);desk.setting("mode",0);desk.setting("speed",1.);
        desk.setting("exclusive",false);desk.setting("autoAnalyze",false);desk.setting("theme",0);
        desk.stop();desk.choose(0,false);desk.seek(12.5);
        for(const auto &item:desk.outputs())if(flag(item.toMap(),"default")){
            const auto output=str(item.toMap(),"id");
            if(output.isEmpty() || output.startsWith("asio:"))continue;
            desk.setting("device",output);
            desk.setting("resumeEndpoint",true);
            desk.play();break;
        }
    }
    if(key=="recordMissing") {
        const auto output=str(desk.prefs(),"device");
        pass(!output.isEmpty() && desk.status()==1 && flag(desk.prefs(),"mute"),"muted named WASAPI shared stream");
        desk.m_outputs.clear();
        // Simulate the removal notification in the controller without
        // disabling or changing any device on the host computer.
        desk.holdForOutput();
        pass(desk.status()==2 && desk.position()>=12.5 && desk.reconnectDevice==output &&
             str(desk.device(),"id").isEmpty() && flag(desk.device(),"pendingRestart"),"simulated loss holds paused position");
        desk.refreshDevices();
        QMetaObject::invokeMethod(window,"openDialog",Q_ARG(QVariant,"route"),Q_ARG(QVariant,Map{}));
    }
    if(key=="recordReturn") {
        pass(desk.reconnectDevice.isEmpty() && desk.status()==1 && desk.position()>12.5 && str(desk.device(),"id")==str(desk.prefs(),"device"),
             "resume only after original endpoint is enumerated");
        desk.pause();desk.holdForOutput();desk.refreshDevices();
        pass(desk.status()==2 && desk.reconnectDevice.isEmpty(),"manual pause prevents automatic resume");
        desk.stop();desk.setting("device","");desk.setting("resumeEndpoint",false);
    }
    if(key=="recordCandidates") {
        desk.setting("language","zh");desk.setting("mute",true);desk.setting("autoAnalyze",false);
        desk.setting("theme",0);desk.setting("highContrast",false);
        desk.stop();
        int markers=-1;
        for(int i=0;i<desk.queueCount();++i)if(str(desk.queueItem(i),"path").endsWith("markers.wav")){markers=i;break;}
        if(markers<0){qWarning()<<"FAIL markers.wav not in lab";return;}
        desk.choose(markers,false);window->resize(1510,904);
        desk.setLayout(4,{{"tab",8}});emit desk.requestPage(4);desk.analyzeNow(false,true);
    }
    if(key=="recordBass") {
        auto rise=desk.diagnoseAudio("所有鼓点增强位置",{}).value("events").toList();
        const auto first=rise.value(0).toMap();
        pass(rise.size()==1 && number(first,"from")>=.95 && number(first,"to")<=1.15 && number(first,"riseDb")>12.,
             "one bass attack, no duplicate adjacent buckets or broadband click");
        qInfo()<<"bass"<<first;
    }
    if(key=="recordBandView") {
        auto *bar=window->findChild<QObject*>("diagnosisSearch");
        if(bar){bar->setProperty("text","2–4 秒 900–1100 Hz > -12 dBFS");QMetaObject::invokeMethod(bar,"accepted");}
    }
    if(key=="recordNav") {
        auto *pane=window->findChild<QObject*>("diagnosisPane");
        auto raw=pane?pane->property("result"):QVariant{};
        auto result=raw.typeId()==qMetaTypeId<QJSValue>()?raw.value<QJSValue>().toVariant().toMap():raw.toMap();
        auto row=result.value("events").toList().value(0).toMap();
        pass(str(row,"kind")=="band","diagnostics pane exposes the band query");
        if(!row.isEmpty())QMetaObject::invokeMethod(window,"reviewFinding",Q_ARG(QVariant,row));
    }
    if(key=="recordNavProof") {
        pass(integer(desk.prefs(),"space")==3 && desk.from()>2.35 && desk.to()<3.9 && desk.to()-desk.from()>1.25,"jump from natural query to offline range");
    }
    if(key=="recordFormats") {
        desk.setting("language","zh");desk.setting("mute",true);desk.setting("volume",-80.);desk.setting("autoAnalyze",false);
        desk.setting("theme",0);desk.setting("highContrast",false);desk.setting("crossfade",2.);
        desk.setting("captionSize",34);desk.setting("captionColor",2);desk.setting("captionShade",1);
        desk.setting("miniFrame","");desk.setting("captionsFrame","");desk.setting("mode",0);
        desk.stop();desk.choose(0,false);desk.seek(16.24);
        window->resize(1372,860);
        auto parsed=desk.parseDraft(QStringLiteral(R"(<tt xmlns="http://www.w3.org/ns/ttml" xmlns:ttm="http://www.w3.org/ns/ttml#metadata">
              <body><div><p begin="00:00:01.40" end="4.25s"><span begin="1.5s" end="1750ms">Blue</span> <span begin="2s" dur="0.8s">hour</span><span ttm:role="x-translation">蓝色时刻</span></p>
              <p begin="0:06.1" dur="1.3s">静静地</p></div></body></tt>)"));
        auto first=parsed.value(0).toMap(),last=parsed.value(1).toMap();
        pass(parsed.size()==2 && str(first,"translation")=="蓝色时刻" && str(first,"text")=="Blue hour" &&
            first.value("words").toList().size()==2 && std::abs(number(first.value("words").toList().value(0).toMap(),"end")-1.75)<.00001 &&
            std::abs(number(last,"end")-7.4)<.00001,"timed TTML spans, language, whitespace and duration");
        auto yrc=desk.parseDraft("[1400,2400](1500,250,0)蓝(2000,1100,0)色");
        pass(yrc.size()==1 && str(yrc.value(0).toMap(),"text")=="蓝色" &&
             number(yrc.value(0).toMap().value("words").toList().value(1).toMap(),"time")==2.,"YRC absolute milliseconds");
        pass(desk.lyricMatches("morning 清晨").size()==1,"bilingual lyric phrase search");
        QMetaObject::invokeMethod(window,"openListening");
        QMetaObject::invokeMethod(window,"editLyrics");
    }
    if(key=="recordReedit") {
        auto *edit=window->findChild<QObject*>("lyricEditor"),*text=window->findChild<QObject*>("draftText");
        if(!edit || !text){qWarning()<<"FAIL lyric editor not created";return;}
        const QString copy="[00:12.000]<00:12.100>一<00:12.400>行\n[00:20.000]下行";
        text->setProperty("text",copy);text->setProperty("cursorPosition",4);
        QMetaObject::invokeMethod(edit,"stamp",Q_ARG(QVariant,false));
        const auto timed=text->property("text").toString();
        QMetaObject::invokeMethod(text,"undo");
        pass(timed.startsWith("[00:16.240]<00:16.340>一<00:16.640>行") && text->property("text").toString()==copy,"one undo restores retimed words");
        text->setProperty("text",edit->property("original"));
        QMetaObject::invokeMethod(edit,"close");
        if(auto *p=window->findChild<QObject*>("listeningPage"))QMetaObject::invokeMethod(p,"searchLyrics");
    }
    if(key=="recordMatch") {
        if(auto *search=window->findChild<QObject*>("lyricSearch"))search->setProperty("text","清晨");
        QMetaObject::invokeMethod(window,"openMini",Q_ARG(QVariant,true));
    }
    if(key=="recordDesktopWords") {
        auto *mini=window->findChild<QQuickWindow*>("miniPlayer");
        if(mini)mini->setWidth(934);
        if(auto *p=window->findChild<QObject*>("listeningPage"))pass(p->property("lyricResults").toList().size()==1,"player highlights phrase without seeking");
    }
    if(key=="recordMiniReturn")QMetaObject::invokeMethod(window,"openMini",Q_ARG(QVariant,false));
    if(key=="recordDesktopReturn")QMetaObject::invokeMethod(window,"openMini",Q_ARG(QVariant,true));
    if(key=="recordDesktopLock") {
        auto *mini=window->findChild<QQuickWindow*>("miniPlayer");
        pass(mini && std::abs(mini->width()-934)<2,"independent saved desktop lyrics width");
        if(mini)QMetaObject::invokeMethod(mini,"lockPosition");
    }
    if(key=="recordUnpin") {
        auto *mini=window->findChild<QQuickWindow*>("miniPlayer");
        pass(mini && mini->isVisible() && mini->flags().testFlag(Qt::WindowTransparentForInput),"desktop lyrics click-through");
        QMetaObject::invokeMethod(window,"openMini",Q_ARG(QVariant,true));
        if(mini)mini->hide();
        pass(mini && !mini->flags().testFlag(Qt::WindowTransparentForInput),"desktop lyrics unlocked");
        if(auto *p=window->findChild<QObject*>("listeningPage"))QMetaObject::invokeMethod(p,"jumpToMatch");
        if(flag(desk.prefs(),"mute") && !desk.outputs().isEmpty())desk.play();
    }
    if(key=="recordPauseOptions") {
        desk.pause();double before=desk.position();
        desk.setting("speed",1.25);
        pass(desk.status()==2 && before==desk.position(),"paused speed change preserves position");
        desk.setting("speed",1.);desk.seek(desk.duration()-2.35);
        if(flag(desk.prefs(),"mute"))desk.play();
    }
    if(key=="recordChangePlan") {
        pass(desk.status()==1 && number(desk.device(),"blendProgress")>0. && desk.index()==0,"fade underway when next track changed");
        desk.playNext(3);
    }
    if(key=="recordSubstitute") {
        pass(desk.status()==1 && str(desk.current(),"path").endsWith("recorder_a.wav") && integer(desk.device(),"underruns")==0,"queue substitution during overlap");
        desk.stop();desk.sleepAfter(0);
    }
    if(key=="recordEnvelope") {
        desk.setting("mute",true);desk.setting("volume",-80.);desk.setting("language","zh");desk.setting("theme",0);
        desk.stop();desk.resetDsp();desk.changeDsp("bypass",false);desk.changeDsp("limit",false);
        desk.changeDsp("stereo",true);
        const auto knots=[](double a,double b) {
            return List{Map{{"time",.012},{"value",b}},Map{{"time",.002},{"value",a}},Map{{"time",.002},{"value",a}}};
        };
        bool valid=desk.setEnvelope("preamp",knots(-12.,0.)) && desk.setEnvelope("balance",knots(0.,-50.)) &&
            desk.setEnvelope("width",knots(100.,50.)) && !desk.setEnvelope("preamp",knots(40.,0.)) && !desk.setEnvelope("impulse",knots(0.,1.));
        pass(valid && desk.dsp().value("envelopes").toMap().value("preamp").toList().size()==2,"built-in automation normalization and rejection");
        const auto ref=desk.dsp();
        desk.preset("store","A");
        Dsp chain(ref,48000);
        double maximum=0.;
        auto block=[&](int count,double position,double speed) {
            Samples pcm(count*2,0.f);
            for(int i=0;i<count;++i)pcm[i*2]=1.f;
            chain.process(pcm.data(),count,position,speed);
            for(int i=0;i<count;++i) {
                const double t=std::clamp((position+speed*i/48000.-.002)/.01,0.,1.);
                const double g=amp(-12.+t*12.);
                maximum=std::max({maximum,std::abs(pcm[i*2]-g*(1.-.25*t)),std::abs(pcm[i*2+1]-g*.25*t*(1.-.5*t))});
            }
        };
        block(487,0.,1.5);block(173,.006,.75);block(163,0.,1.);
        qInfo()<<"envelope maximum error"<<maximum;
        pass(maximum<1.e-6,"source-time envelopes across a seek and speed change");
        desk.resetDsp();desk.preset("store","B");desk.preset("recall","A");
        pass(ref==desk.dsp() && desk.dspSnapshots()==QStringList{"A","B"},"two temporary DSP snapshots recall lane state");
        desk.choose(0,false);desk.seek(16.24);
        desk.setEnvelope("width",{});desk.setEnvelope("balance",{});
        desk.setEnvelope("preamp",{Map{{"time",0.},{"value",-30.}},Map{{"time",4.},{"value",-3.}},Map{{"time",13.},{"value",-3.}},
            Map{{"time",17.},{"value",-12.}},Map{{"time",22.},{"value",-12.}},Map{{"time",28.},{"value",0.}},
            Map{{"time",42.},{"value",0.}},Map{{"time",48.},{"value",-36.}}});
        emit desk.requestPage(6);
        if(auto *tool=window->findChild<QQuickWindow*>("tool6"))
            QMetaObject::invokeMethod(tool,"showPanel",Q_ARG(QVariant,"envelopes"));
    }
    if(key=="recordKnot") {
        auto *e=window->findChild<QObject*>("envelopes");
        if(e)QMetaObject::invokeMethod(e,"place",Q_ARG(QVariant,16.24),Q_ARG(QVariant,-6.),Q_ARG(QVariant,-1));
        pass(e && e->property("selected").toInt()==3 && desk.dsp().value("envelopes").toMap().value("preamp").toList().size()==9,"insert from QML in source seconds");
    }
    if(key=="recordRecall") {
        desk.preset("recall","B");
        pass(flag(desk.dsp(),"bypass") && desk.dsp()["envelopes"].toMap().isEmpty(),"second snapshot restores bypass and removes curves");
        if(auto *tool=window->findChild<QQuickWindow*>("tool6"))tool->close();
    }
    if(key=="recordSources") {
        desk.setting("language","zh");desk.setting("mode",0);desk.setting("autoAnalyze",false);
        desk.setting("theme",0);desk.setting("textScale",1.);desk.setting("autoplay",false);
        desk.setting("mute",true);desk.setting("volume",-80.);desk.setting("exclusive",false);
        desk.setting("device","");desk.setting("crossfade",1.);desk.clearQueue();
        window->resize(1440,900);
        List files;
        for(const auto &file:{"listening-lab/record.wav","insights/markers.wav","bench/reference.wav","bench/recorder_a.wav",
                             "bench/recorder_b.wav","bench/unrelated.wav","bench/louder.wav"})
            files.append(QDir::current().absoluteFilePath(".build/"+QString(file)));
        desk.openFiles(files,1);
    }
    if(key=="recordEditor") {
        pass(desk.queueCount()==7 && desk.queueMatches("潮汐 海岸").size()==1,"queue artist and title filter preserves indices");
        desk.choose(0,false);desk.seek(16.24);
        QMetaObject::invokeMethod(window,"openListening");
        QMetaObject::invokeMethod(window,"editLyrics");
        const auto lines=desk.parseDraft(desk.lyricDraft());
        pass(lines.size()==8 && lines[3].toMap().value("words").toList().size()==5 && number(lines[7].toMap(),"end")==40.,
             "editable lyrics retain enhanced timestamps and breaks");
    }
    if(key=="recordMark") {
        auto *edit=window->findChild<QObject*>("lyricEditor"),*text=window->findChild<QObject*>("draftText");
        if(!edit || !text){qWarning()<<"FAIL lyric editor not created";return;}
        text->setProperty("text",QString("光沿着潮水走来\n再回到夜色里"));
        text->setProperty("cursorPosition",0);
        desk.seek(.625);
        QMetaObject::invokeMethod(edit,"stamp",Q_ARG(QVariant,false));
        desk.seek(4.5);
        QMetaObject::invokeMethod(edit,"stamp",Q_ARG(QVariant,false));
        const auto body=text->property("text").toString();
        pass(body.startsWith("[00:00.625]") && body.contains("\n[00:04.500]"),"two interactive line stamps");
        desk.exportFile(desk.dataDir()+"/test-export.lrc","lyricDraft",{{"body",body}});
        QMetaObject::invokeMethod(edit,"apply");
        pass(desk.lyricAt(3.2)==0 && desk.lyricAt(4.5)==1 && QFileInfo(desk.dataDir()+"/test-export.lrc").size()>22,
             "lyric draft export and library commit");
        desk.clearLyrics(desk.id());
        if(auto *p=window->findChild<QObject*>("listeningPage"))p->setProperty("queueOpen",true);
        if(auto *search=window->findChild<QObject*>("queueSearch"))search->setProperty("text","recorder");
    }
    if(key=="recordBlend") {
        if(auto *p=window->findChild<QObject*>("listeningPage"))p->setProperty("queueOpen",false);
        desk.seek(desk.duration()-1.6);
        if(flag(desk.prefs(),"mute") && !desk.outputs().isEmpty())desk.play();
    }
    if(key=="recordMix") {
        pass(desk.status()==1 && number(desk.device(),"blendProgress")>0. && desk.index()==0,"overlap activated before end of source");
        qInfo()<<"blend"<<desk.device().value("blendProgress")<<desk.position();
    }
    if(key=="recordArrival") {
        pass(desk.status()==1 && desk.index()==1 && desk.position()>=.9 && integer(desk.device(),"underruns")==0,"incoming song resumes past consumed frames without underruns");
        qInfo()<<"arrival"<<desk.index()<<desk.position()<<desk.device().value("underruns");
        desk.stop();desk.setting("crossfade",0.);
        QMetaObject::invokeMethod(window,"closeListening");
        desk.setLayout(4,{{"tab",8}});emit desk.requestPage(4);desk.analyzeNow(false,true);
    }
    if(key=="recordResolution") {
        pass(desk.report().contains("multiWindows") && desk.diagnoseAudio("检查削波和噪声",{}).value("events").toList().size()>=2,"diagnostics in desktop analysis");
        desk.setLayout(3,{{"kind",20}});emit desk.requestPage(3);
    }
    if(key=="recordCompareMany") {
        QStringList ids;
        for(int i=2;i<=5;++i)ids.append(str(desk.queueItem(i),"id"));
        QMetaObject::invokeMethod(window,"compareVersions",Q_ARG(QVariant,ids));
        desk.runBenchmark(ids,{{"metric","nmr"},{"peaq","both"}});
    }
    if(key=="recordCompareExport") {
        auto stats=desk.benchmark();
        pass(integer(stats,"ranked")==2 && integer(stats,"excluded")==1,"desktop Bark ranking");
        desk.exportFile(desk.dataDir()+"/versions.csv","benchmark",{{"ticket",stats["ticket"]}});
        if(auto *tool=window->findChild<QQuickWindow*>("tool5"))tool->close();
        desk.changeDsp("bypass",false);desk.changeDsp("preamp",-3.);
        desk.changeDsp("polarity",true);desk.changeDsp("flipR",true);
        desk.runNodes({{"pairA","gain"},{"pairB","polarity"},{"pairChannel",2},{"toneHz",1000.},{"from",2.5},{"duration",.8}});
        emit desk.requestPage(6);
        if(auto *tool=window->findChild<QQuickWindow*>("tool6"))
            QMetaObject::invokeMethod(tool,"showPanel",Q_ARG(QVariant,"nodes"));
    }
    if(key=="recordMeasure") {
        if(auto *tool=window->findChild<QQuickWindow*>("tool6"))tool->close();
        desk.resetDsp();
        desk.measure({{"type",0},{"freq",1000.},{"from",2.5},{"duration",.85},{"channel",1},{"bandLowHz",20.},{"bandHighHz",20000.}});
        emit desk.requestPage(7);
    }
    if(key=="recordSetup") {
        desk.setting("mute",true);desk.setting("volume",-80.);desk.setting("device","");
        desk.setting("exclusive",false);desk.setting("autoplay",false);desk.setting("autoAnalyze",false);
        desk.setting("openPlayer",true);desk.setting("language","zh");desk.setting("space",0);
        desk.setting("mode",0);desk.setting("theme",0);desk.setting("highContrast",false);
        desk.setting("textScale",1.);desk.setting("playerArt",0);desk.clearQueue();
        window->resize(1440,900);
        const auto mixed=readLyrics({},QStringLiteral("[offset:+200]\n[00:02.30][00:12.30]a<00:02.80>b<00:03.70>\n[00:02.30]翻译\n[00:04.00]\n[00:09.10]c"));
        const auto last=mixed.value(2).toMap(),first=mixed.value(0).toMap();
        pass(mixed.size()==3 && str(first,"translation")=="翻译" && str(first,"text")=="ab" &&
             std::abs(number(first,"end")-3.90)<.00001 && std::abs(number(last.value("words").toList().value(1).toMap(),"time")-13.)<.00001,
             "bilingual LRC, leading text, end tag and repeated word stamps");
        const auto t=toneTrack({{"kind",6},{"seconds",48.},{"level",-46.}});
        auto job=std::make_shared<Job>();
        const auto path=desk.dataDir()+"/record.wav";
        if(renderAudio(t,path,0,0,defaultDsp(),48000,16,false,job).error.size()){qWarning()<<"FAIL reference";return;}
        QString err;
        writeTags(path,{{"title","潮汐来信"},{"artist","Auralis"},{"album","海岸手记"}},err);
        const auto text=QStringLiteral(
            "[00:00.50]第一班渡轮还没有靠岸\n[00:00.50]The first ferry is still out at sea\n"
            "[00:05.00]栈桥的灯一盏一盏熄灭\n[00:05.00]The pier lights go out one by one\n"
            "[00:10.00]你说要等天边泛起橘色\n[00:10.00]You wait for the horizon to turn amber\n"
            "[00:15.00]<00:15.00>就<00:15.50>把<00:16.00>清晨<00:17.40>寄给<00:18.80>我<00:19.90>\n[00:15.00]Then send me the morning\n"
            "[00:20.00]信纸是风折起的海浪\n[00:20.00]The wind folds waves into paper\n"
            "[00:25.00]字迹被一群白鸟带走\n[00:25.00]White birds carry the ink away\n"
            "[00:30.00]还剩一枚蓝色的邮戳\n[00:30.00]Only a blue postmark remains\n"
            "[00:35.00]落在窗台的玻璃杯上\n[00:35.00]On a glass by the window\n[00:40.00]\n");
        writeBytes(desk.dataDir()+"/record.lrc",text.toUtf8());
        desk.openPath(path,4);
    }
    if(key=="recordOpen"){
        desk.setting("language","zh");desk.setting("theme",0);desk.setting("highContrast",false);
        desk.setting("textScale",1.);desk.setting("lyricSize",26);desk.setting("playerArt",0);desk.setting("mode",0);
        window->resize(1440,900);
        desk.openPath(desk.dataDir()+"/record.wav",4);
    }
    if(key=="recordStart") {
        desk.setting("language","zh");desk.setting("theme",0);desk.setting("highContrast",false);
        desk.setting("textScale",1.);desk.setting("lyricSize",26);desk.setting("playerArt",0);desk.setting("mode",0);
        window->resize(1440,900);
        for(int i=0;i<desk.queueCount();++i)if(isFile(desk.queueItem(i))){desk.choose(i,false);break;}
        desk.setLyricOffset(desk.id(),0.);
        desk.seek(15.1);
        QMetaObject::invokeMethod(window,"openListening");
        if(flag(desk.prefs(),"mute") && !desk.outputs().isEmpty())desk.play();
    }
    if(key=="recordMini" || key=="recordDesktop")
        QMetaObject::invokeMethod(window,"openMini",Q_ARG(QVariant,key=="recordDesktop"));
    if(key=="recordSlide") {
        auto *disc=window->findChild<QObject*>("turntable");
        if(disc)window->setProperty("initialAngle",disc->property("angle"));
        desk.seek(19.62);
    }
    if(key=="recordFollow") {
        auto *disc=window->findChild<QObject*>("turntable");
        pass(disc && disc->property("angle").toDouble()!=window->property("initialAngle").toDouble(),"angle advances with playback");
        qInfo()<<"clock"<<desk.position()<<desk.lyricAt(desk.position())<<desk.device().value("underruns");
    }
    if(key=="recordMotion") {
        qInfo()<<"Player loaded"<<window->property("listening")<<desk.status()<<desk.lyricAt(.2)<<desk.lyricAt(44);
        desk.setLyricOffset(desk.id(),0.);
        desk.seek(16.6);
        if(flag(desk.prefs(),"mute") && !desk.outputs().isEmpty())desk.play();
    }
    if(key=="recordHold") {
        auto *disc=window->findChild<QObject*>("turntable");
        qInfo()<<"Turntable"<<disc<<desk.position()<<desk.status()<<flag(desk.device(),"waiting");
        pass(disc && !flag(desk.device(),"waiting") && disc->property("rotating").toBool() && desk.position()>16.6,"muted PCM drives the vinyl");
        desk.pause();
        if(disc)QTimer::singleShot(45,window,[window,disc]{window->setProperty("pausedAt",disc->property("angle"));});
    }
    if(key=="recordFreeze"){
        auto *disc=window->findChild<QObject*>("turntable");
        pass(disc && !disc->property("rotating").toBool() && std::abs(disc->property("angle").toDouble()-window->property("pausedAt").toDouble())<.005,"rotation paused at actual angle");
    }
    if(key=="recordProfile") {
        desk.setting("language","zh");desk.setting("highContrast",false);desk.setting("textScale",1.);
        desk.setting("theme",0);desk.setting("playerArt",0);desk.setting("lyricSize",26);
        window->resize(1440,900);
        for(int i=0;i<desk.queueCount();++i)if(isFile(desk.queueItem(i))){desk.choose(i,false);break;}
        desk.seek(13.45);
        desk.changeDsp("bypass",false);desk.changeDsp("preamp",-3.);
        desk.changeDsp("dc",true);desk.changeDsp("compress",true);
        desk.profile(true,true);
        QMetaObject::invokeMethod(window,"openListening");
        if(flag(desk.prefs(),"mute") && !desk.outputs().isEmpty())desk.play();
    }
    if(key=="recordCenter") {
        auto *roll=window->findChild<QObject*>("immersiveLyrics");
        QVariant error;
        if(roll)QMetaObject::invokeMethod(roll,"centerError",Q_RETURN_ARG(QVariant,error));
        pass(error.isValid() && std::abs(error.toDouble())<2,"visible active lyric at center after player open");
        qInfo()<<"focus"<<error<<desk.position()<<desk.lyricAt(desk.position())<<(roll?roll->property("browsing"):QVariant{});
        emit desk.requestPage(6);
        if(auto *tool=window->findChild<QQuickWindow*>("tool6"))
            QMetaObject::invokeMethod(tool,"showPanel",Q_ARG(QVariant,"performance"));
    }
    if(key=="recordRead") {
        auto stats=desk.performance();
        auto nodes=stats.value("stages").toList();
        auto gain=nodes.value(0).toMap();
        pass(nodes.size()==5 && str(gain,"name")=="gain" && std::abs(number(gain,"rms")-number(gain,"inRms")+3.)<.003 &&
             number(stats,"p95Us")>=number(stats,"p50Us") && number(stats,"threadCpu",-1)>=0 &&
             number(stats,"invalidTotal")==0 && number(stats,"peak")==-180,"thread metrics, gain node, distribution, post-mute output");
        qInfo()<<"timing"<<stats.value("p95Us")<<"clock"<<stats.value("clockPpm")<<"ppm span"<<stats.value("clockFitSeconds");
        desk.exportFile(desk.dataDir()+"/performance.json","performance",{});
        desk.stop();desk.profile(false);desk.resetDsp();
    }
    if(key=="recordSpin") {
        pass(window->property("listening").toBool() && desk.status()==0 && desk.lyricAt(.2)==-1 && desk.lyricAt(44)==-1,"open player silently and respect empty cues");
        desk.seek(16.65);desk.library()->like(desk.id(),true);
        pass(desk.lyricAt(desk.position())==3 && flag(desk.current(),"liked"),"lyric lookup and like without rating");
        desk.sleepAfter(-1);
        pass(desk.sleepSeconds()==-1,"end-of-track stop armed");
        desk.sleepAfter(0);
        if(!desk.outputs().isEmpty())desk.play();
    }
    if(key=="recordPause") {
        if(desk.status()==1){
            auto *disc=window->findChild<QObject*>("turntable");
            pass(disc && !flag(desk.device(),"waiting") && disc->property("rotating").toBool() && desk.position()>16.65,"muted PCM runs disc and playback clock");
            desk.pause();desk.seek(17.3);
            pass(desk.status()==2 && desk.lyricAt(desk.position())==3 && disc && !disc->property("rotating").toBool(),"pause and seek retain pause");
        }
        desk.setLyricOffset(desk.id(),.4);
        pass(desk.lyricAt(19.7)==4,"per-track lyric shift");
    }
    if(key=="recordList") {
        desk.stop();
        desk.setting("language","en");desk.setting("textScale",1.16);
        desk.setting("theme",1);window->resize(window->minimumSize());
        if(auto *p=window->findChild<QObject*>("listeningPage"))p->setProperty("queueOpen",true);
    }
    if(key=="recordQueue") {
        desk.stop();
        for(int i=1;i<=4;++i)desk.loadSignal(i,false);
        desk.choose(0,false);desk.setting("mode",3);
        QSet<int> seen;seen.insert(desk.index());
        for(int i=1;i<5;++i){desk.next(1);seen.insert(desk.index());}
        const auto anchor=desk.index();desk.next(-1);desk.next(1);
        pass(seen.size()==5 && desk.index()==anchor,"shuffle cycle and navigation history");
        desk.playNext((anchor+1)%5);
        auto uid=str(desk.queueItem(desk.queuedNext()),"id");desk.next(1);
        pass(desk.id()==uid,"play-next priority while shuffling");
        desk.setting("language","en");desk.setting("textScale",1.16);
        desk.setting("theme",1);window->resize(window->minimumSize());
        if(auto *p=window->findChild<QObject*>("listeningPage"))p->setProperty("queueOpen",true);
    }
    if(key=="recordFocus") {
        auto *p=window->findChild<QObject*>("listeningPage");
        if(p){p->setProperty("queueOpen",false);p->setProperty("lyricsOnly",true);}
        desk.setting("highContrast",true);desk.setting("lyricSize",40);
        for(int i=0;i<desk.queueCount();++i)if(isFile(desk.queueItem(i))){desk.choose(i,false);break;}
        desk.seek(26.);
    }
    if(key=="recordEmpty") {
        if(auto *p=window->findChild<QObject*>("listeningPage"))p->setProperty("lyricsOnly",false);
        desk.setting("highContrast",false);desk.setting("playerArt",1);desk.loadSignal(1,false);
    }
    if(key=="recordBack") {
        QKeyEvent esc(QEvent::KeyPress,Qt::Key_Escape,Qt::NoModifier);
        QCoreApplication::sendEvent(window,&esc);
        pass(!window->property("listening").toBool() && integer(desk.prefs(),"space")==0,"escape restores library");
    }
}
}

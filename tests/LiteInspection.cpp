// Optional model-free integration harness. Only linked by -Lite -Inspect.
// No player or capture device is started. Use an empty AURALIS_DATA_DIR in .build.
#include "Inspection.h"
#include "Dsp.h"
#include "Encoder.h"
#include <QJSValue>
#include <QQuickItem>

namespace {
using namespace audio;

bool prepare(const QString &dir,List &comparison) {
    auto signal=toneTrack({{"kind",0},{"seconds",4.875},{"rate",96000},{"level",-7.}});
    auto base=defaultDsp();
    const auto path=dir+"/宽带参考.wav";
    auto file=renderAudio(signal,path,0,0,base,96000,24,false,std::make_shared<Job>());
    auto track=probeFile(path);
    if(!file.error.isEmpty() || file.frames!=468000 || integer(track,"rate")!=96000)return false;
    bool ok=true;
    qInfo()<<"Lite WAV"<<file.frames<<"at"<<integer(track,"rate");
    for(const QString type:{"flac","alac","aac","mp3","opus","vorbis"}) {
        auto cfg=base;
        cfg["audioCodec"]=type;
        cfg["audioKbps"]=160;
        cfg["resampler"]=2; // Disk source, trimming and high precision SoXR.
        const int sr=type=="alac" || type=="mp3"?44100:48000;
        const auto dest=dir+"/编码-"+type+"."+Encoder::extension(type);
        auto saved=renderAudio(track,dest,.25,4.75,cfg,sr,24,false,std::make_shared<Job>());
        QString why;
        auto meta=probeFile(dest,&why);
        auto decoded=excerpt(meta,sr,0,4.8);
        double energy=0.;
        for(auto sample:decoded.pcm)energy+=sample*sample;
        const auto rms=db(std::sqrt(energy/std::max<size_t>(1,decoded.pcm.size())));
        const auto error=std::abs(decoded.frames()-sr*9/2);
        const bool lossless=type=="flac" || type=="alac";
        const bool pass=why.isEmpty() && saved.error.isEmpty() && decoded.error.isEmpty()
            && integer(meta,"rate")==sr && error<=(lossless?1:1152) && rms>-36 && rms<-8;
        qInfo().noquote()<<type<<(pass?"OK":"FAILED")<<sr<<saved.frames<<decoded.frames()<<rms<<saved.error<<why<<decoded.error;
        ok=ok && pass;
        if(type=="flac" || type=="opus")comparison.append(dest);
    }
    const auto art=dir+"/封面.webp";
    const auto imageData=QByteArray::fromBase64("UklGRi4AAABXRUJQVlA4TCEAAAAvv8AXEA/wA7irqB8o6oH/sQQxDaF/aZ8IFtH/CTCTPwcA");
    if(!writeBytes(art,imageData))return false;
    const auto pic=coverImage(art,64);
    const bool artwork=pic.size()==QSize(128,64) && pic.pixelColor(2,2).alpha()==128
        && pic.pixelColor(124,48).red()==234;
    qInfo()<<"Lite WebP"<<pic.size()<<artwork;
    return ok && artwork;
}

struct Case {
    int step=0;
    int attempts=0;
    bool ok=true;
};
}

void inspectUi(QGuiApplication &app,Studio &studio,QQuickWindow *window,const QStringList &args) {
    const auto dir=QDir::fromNativeSeparators(studio.dataDir());
    if(!args.contains("lite") || !dir.contains("/.build/") || QFileInfo::exists(dir+"/宽带参考.wav")) {
        QTimer::singleShot(0,&app,[&app]{app.exit(3);});return;
    }
    studio.setting("autoAnalyze",false);
    studio.setting("autoplay",false);
    studio.setting("watch",false);
    studio.setting("language","zh");
    auto step=std::make_shared<Case>();
    window->resize(1310,796);
    auto tick=new QTimer(window);
    tick->setInterval(500);
    QObject::connect(tick,&QTimer::timeout,window,[&,tick,step,window,dir]{
        auto complete=[&](bool ok){tick->stop();qInfo()<<"Lite inspection"<<ok;app.exit(ok?0:1);};
        if(++step->attempts>100 || studio.status()!=0){complete(false);return;}
        if(flag(studio.job(),"active") || studio.library()->importing())return;
        auto capture=[&](QQuickWindow *w,QString name) {
            const bool ok=w && w->isVisible() && w->grabWindow().save(dir+"/"+name+".png");
            if(!ok)step->ok=false;
        };
        auto settings=window->findChild<QObject*>("generalSettings");
        auto guide=window->findChild<QObject*>("guideBook");
        auto tool=window->findChild<QQuickWindow*>("tool5");
        auto loader=tool?tool->findChild<QObject*>("toolBody"):nullptr;
        auto body=loader?loader->property("item").value<QObject*>():nullptr;
        auto go=[&](int page){return QMetaObject::invokeMethod(window,"gotoPage",Q_ARG(QVariant,page));};
        if(!settings || !guide){complete(false);return;}
        switch(step->step++) {
        case 0: {
            List files;
            step->ok=prepare(dir,files);
            if(files.size()!=2){complete(false);return;}
            studio.openFiles(files,8);
            break;
        }
        case 1: {
            int a=-1,b=-1;
            for(int i=0;i<studio.queueCount();i++) {
                const auto path=str(studio.queueItem(i),"path");
                if(path.endsWith(".flac"))a=i;
                if(path.endsWith(".opus"))b=i;
            }
            if(a<0 || b<0){qWarning()<<"FLAC or Opus import unavailable";complete(false);return;}
            studio.slotTrack(0,a);studio.slotTrack(1,b);
            studio.runCompare({{"auto",true},{"match",false},{"drift","fixed"},{"fft",8192},{"fullScaleSpl",96}});
            break;
        }
        case 2: {
            auto result=studio.compare().value("result").toMap();
            auto psycho=result.value("perception").toMap();
            const auto corr=number(result,"correlation");
            qInfo()<<"Lite A/B"<<integer(result,"comparedFrames")<<corr<<number(psycho,"nmr")<<psycho["bands"].toList().size();
            step->ok=step->ok && !result.contains("peaq") && integer(result,"comparedFrames")>210000
                && flag(psycho,"available") && number(psycho,"fullScaleSpl")==96
                && corr>.9 && !result.value("thirdOctaves").toList().isEmpty();
            auto names=settings->property("names").value<QJSValue>();
            qInfo()<<"Lite settings"<<names.property("length").toInt()<<"chapters"<<studio.guide(false).count("\n## ");
            if(names.property("length").toInt()!=8 || studio.guide(false).count("\n## ")!=18
               || studio.guide(true).count("\n## ")!=18 || studio.prefs().contains("aiBackend"))step->ok=false;
            go(0);
            break;
        }
        case 3:
            capture(window,"library");
            go(1);break;
        case 4:
            go(3);break;
        case 5:
            go(4);break;
        case 6:
            settings->setProperty("section",6);
            QMetaObject::invokeMethod(settings,"open");break;
        case 7:
            capture(window,"about");
            QMetaObject::invokeMethod(settings,"close");studio.setting("language","en");break;
        case 8:
            QMetaObject::invokeMethod(guide,"open");break;
        case 9:
            QMetaObject::invokeMethod(guide,"choose",Q_ARG(QVariant,8));break;
        case 10:
            capture(window,"guide");QMetaObject::invokeMethod(guide,"close");
            studio.setting("language","zh");go(5);break;
        case 11:
            if(!body){complete(false);return;}
            qInfo()<<"Lite plots"<<body->property("names").value<QJSValue>().property("length").toInt();
            if(body->property("names").value<QJSValue>().property("length").toInt()!=13)step->ok=false;
            body->setProperty("mode",9);break;
        case 12:
            capture(tool,"masking");
            if(body)body->setProperty("mode",13);break;
        case 13:
            capture(tool,"bands");
            go(6);break;
        case 14:
            go(7);break;
        case 15:
            for(int i:{6,7}) {
                auto w=window->findChild<QQuickWindow*>("tool"+QString::number(i));
                auto l=w?w->findChild<QObject*>("toolBody"):nullptr;
                if(!l || !l->property("item").value<QObject*>())step->ok=false;
            }
            complete(step->ok);break;
        }
    });
    tick->start();
}

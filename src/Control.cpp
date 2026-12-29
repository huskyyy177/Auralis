#include "Control.h"
#include "DspAutomation.h"
#include "../mcp/Tools.h"
#include "Vst.h"
#include "Encoder.h"
#include <QtConcurrent>
#include <windows.h>
#include <cmath>

namespace audio {
namespace {
Map fail(const QString &why){return {{"error",why}};}
Map done(){return {{"ok",true}};}
Map started(const Map &job) {return flag(job,"active")?job:fail("The operation did not start. Check the source, selection and active jobs.");}
Map takeKeys(const Map &m,const QStringList &keys) {
    Map out;
    for(const auto &key:keys)if(m.contains(key))out[key]=m[key];
    return out;
}
Map trackInfo(const Map &track,bool metrics=false) {
    static const auto keys=QString("id type title artist album genre date duration channels layout rate format codec bits kbps missing track generator").split(' ');
    auto t=takeKeys(track,keys);
    if(isFile(track))t["path"]=str(track,"path");
    if(metrics)t["metrics"]=track.value("metrics").toMap();
    return t;
}
Map page(const Map &p,qsizetype total,const std::function<QVariant(int)> &row,Map extra={}) {
    int begin=std::min(integer(p,"offset"),int(total)),end=std::min(int(total),begin+integer(p,"limit",64));
    List items;
    items.reserve(end-begin);
    for(int i=begin;i<end;++i)items.append(row(i));
    extra["total"]=total;extra["offset"]=begin;extra["rows"]=items;
    if(end<total)extra["nextOffset"]=end;
    return extra;
}
Map page(const Map &p,const List &rows,Map extra={}) {
    return page(p,rows.size(),[&](int i){return rows[i];},std::move(extra));
}
Map compactReport(const Map &p,Map result) {
    const auto key=str(p,"table");
    if(!key.isEmpty()) {
        auto it=result.constFind(key);
        if(it==result.cend() || it.value().typeId()!=QMetaType::QVariantList)return fail("No such table. Request the summary without table first.");
        return page(p,it.value().toList(),{{"table",key},{"ticket",result.value("ticket")}});
    }
    Map tables;
    for(auto it=result.begin();it!=result.end();) {
        if(it.value().typeId()==QMetaType::QVariantList) {
            tables[it.key()]=it.value().toList().size();it=result.erase(it);
        } else ++it;
    }
    if(!tables.isEmpty())result["tables"]=tables;
    return result;
}
bool localCurve(const QString &path) {
    static const QRegularExpression allowed("^[a-zA-Z]:/[^:]+\\.(csv|txt|tsv|frd|cal)$",QRegularExpression::CaseInsensitiveOption);
    auto local=[](const QString &file) {
        if(!allowed.match(file).hasMatch())return false;
        auto type=GetDriveTypeW((file.left(2)+"\\").toStdWString().c_str());
        return type==DRIVE_FIXED || type==DRIVE_REMOVABLE || type==DRIVE_CDROM;
    };
    if(!local(QDir::fromNativeSeparators(path)))return false;
    QFileInfo file(path);
    return file.isFile() && local(file.canonicalFilePath());
}
bool localAudio(const QString &path) {
    auto absolute=QDir::fromNativeSeparators(path);
    if(!QRegularExpression("^[a-zA-Z]:/[^:]*$").match(absolute).hasMatch())return false;
    QFileInfo file(absolute);
    const auto suffix=file.suffix().toLower();
    if(!extensions().contains(suffix) || QStringList{"cue","m3u","m3u8","pls"}.contains(suffix))return false;
    auto local=[](const QString &f){
        if(f.size()<4 || f[1]!=':')return false;
        auto type=GetDriveTypeW((f.left(2)+"\\").toStdWString().c_str());
        return type==DRIVE_FIXED || type==DRIVE_REMOVABLE || type==DRIVE_CDROM;
    };
    return local(absolute) && file.isFile() && local(file.canonicalFilePath());
}
}

Control::Control(Studio &studio,LocalAI &models,const QString &privateSession):
    s(studio),ai(models),session(privateSession) {
    const bool independent=!session.isEmpty();
    access={{"import",independent},{"export",independent},{"dsp",independent},{"playback",false},{"capture",false},{"extensions",false}};
    server.setSocketOptions(QLocalServer::UserAccessOption);
    server.setMaxPendingConnections(8);
    connect(&server,&QLocalServer::newConnection,this,[this]{
        while(auto *client=server.nextPendingConnection()) {
            if(!enabled() || peers.size()>=(session.isEmpty()?8:1)) {client->abort();client->deleteLater();continue;}
            client->setReadBufferSize(auralis_mcp::requestLimit+1);
            peers.insert(client);emit changed();
            connect(client,&QLocalSocket::readyRead,this,[this,client]{receive(client);});
            connect(client,&QLocalSocket::disconnected,this,[this,client]{
                if(sweepOwner==client && s.taskType=="sweep")s.cancelJob();
                if(captureOwner==client)releaseCapture();
                peers.remove(client);client->deleteLater();emit changed();
                if(!session.isEmpty())QCoreApplication::quit();
            });
            if(client->bytesAvailable())receive(client);
        }
    });
    connect(&s,&Studio::statusChanged,this,[this]{
        if(!s.status()){captureOwner.clear();captureId.clear();}
    });
    connect(&s,&Studio::markersChanged,this,[this]{lastTicket.remove("markers");});
    connect(&s,&Studio::batchItemReady,this,[this](const QString &id,const Map &metrics){
        if(!batchIds.isEmpty())batchValues[id]=takeKeys(metrics,{"begin","end","length","frames","rate","channels","lufs",
            "maxShort","maxMoment","lra","truePeak","peak","rms","crest","plr","psr","psrMax","psrMinEnd","drMeter",
            "rmsPercentileRange","noiseFloor","clips","longestClip","dcL","dcR","balance","correlation","width","delayMs",
            "mid","side","leading","trailing","silentRegions","decodeErrors","quantBits","fft","binHz","hopMs","centroid",
            "bandwidth","rolloff","roll95","flatness","spectralFlux","highEdge","bandDb","bandShare","onsetsPerSec","bpm","key","chordCount"});
    });
    connect(&s,&Studio::jobFinished,this,&Control::record);
    connect(s.library(),&Catalog::importFinished,this,[this](int action,const QStringList &ids,const QString &error,bool cancelled){
        if(action!=90 || importing.isEmpty())return;
        auto job=std::exchange(importing,Map{});
        job["active"]=false;job["cancelled"]=cancelled;job["ids"]=ids;job["progress"]=cancelled?0:100;
        if(!cancelled && ids.isEmpty())job["error"]=error.isEmpty()?"No readable audio files":error;
        else if(!error.isEmpty())job["warning"]=error;
        if(!cancelled && !ids.isEmpty() && enabled() && flag(access,"import")) {
            List tracks;for(const auto &id:ids)tracks.append(s.library()->entry(id));
            if(!s.blind())assign(tracks,target);
            else job["warning"]="Imported to library only during a blind trial";
        }
        record(job);
    });
    connect(&ai,&LocalAI::completed,this,&Control::record);
    if(independent) {
        enable(true);
        QTimer::singleShot(20000,this,[this]{if(peers.isEmpty())QCoreApplication::quit();});
    } else if(QFileInfo::exists(s.dataDir()+"/mcp.enabled"))enable(true);
}
Control::~Control(){
    server.close();
    const auto copy=peers;
    for(auto *client:copy){client->disconnect(this);client->abort();}
}
void Control::releaseCapture() {
    // A disconnected bridge must not leave the microphone or loopback open.
    // Avoid interrupting a different source subsequently started in the UI.
    const bool stop=captureOwner && captureId==s.id() && str(s.current(),"type")=="capture" && s.status();
    captureOwner.clear();captureId.clear();
    if(stop)s.stop();
}
void Control::enable(bool on) {
    if(on && !enabled()) {
        if(!server.listen(auralis_mcp::pipeName(session))) {
            lastTool=server.errorString();emit changed();return;
        }
    } else if(!on) {
        if(sweepOwner && s.taskType=="sweep")s.cancelJob();
        releaseCapture();
        server.close();
        const auto copy=peers;
        for(auto *client:copy)client->abort();
        for(auto &value:access)value=false;
    }
    if(session.isEmpty()) {
        auto path=s.dataDir()+"/mcp.enabled";
        if(on)writeBytes(path,"1");else QFile::remove(path);
    }
    emit changed();
}
void Control::grant(const QString &key,bool allow) {
    if(!enabled() || !access.contains(key) || !session.isEmpty())return;
    if(!allow && (key=="playback" || key=="capture") && sweepOwner && s.taskType=="sweep")s.cancelJob();
    if(!allow && key=="capture")releaseCapture();
    access[key]=allow;emit changed();
}
QString Control::configuration(bool toml,bool standalone) const {
    return auralis_mcp::configuration(program(),toml,standalone);
}
void Control::receive(QLocalSocket *socket) {
    if(!enabled() || !peers.contains(socket))return;
    if(socket->bytesAvailable()>auralis_mcp::requestLimit || socket->bytesToWrite()>auralis_mcp::replyLimit) {socket->abort();return;}
    if(!socket->canReadLine())return;
    auto input=QJsonDocument::fromJson(socket->readLine()).object();
    const auto name=input["name"].toString();
    const auto args=input["arguments"].toObject();
    auto error=auralis_mcp::validate(name,args);
    Map output;
    try {
        if(!error.isEmpty() || !input["arguments"].isObject())output=fail(error.isEmpty()?"Expected arguments":error);
        else {
            lastTool=QTime::currentTime().toString("HH:mm:ss")+"   "+name;
            emit changed();
            output=execute(name.mid(8),args.toVariantMap());
            if(name=="auralis_sweep" && str(output,"type")=="sweep" && flag(output,"active"))sweepOwner=socket;
            if(!output.contains("error") && s.status()==1 && str(s.current(),"type")=="capture" &&
                ((name=="auralis_capture" && args["action"].toString()!="devices") ||
                 (name=="auralis_transport" && args["action"].toString()=="play"))) {
                captureOwner=socket;captureId=s.id();
            }
        }
    } catch(const std::exception &e){output=fail(QString::fromUtf8(e.what()).left(512));}
    catch(...){output=fail("Operation failed");}
    auto bytes=QJsonDocument::fromVariant(output).toJson(QJsonDocument::Compact);
    if(bytes.size()+1>auralis_mcp::replyLimit)bytes=R"({"error":"Result exceeds the response limit. Use a smaller page."})";
    socket->write(bytes+'\n');
    if(socket->canReadLine())QTimer::singleShot(0,socket,[this,socket]{receive(socket);});
}
void Control::assign(const List &tracks,const QString &destination) {
    if(tracks.isEmpty())return;
    s.insertQueue(tracks,destination=="A"?5:destination=="B"?6:destination=="queue"?1:8);
    if(destination=="current")s.analysisTimer.stop();
}
void Control::record(Map item) {
    if(str(item,"type")=="sweep")sweepOwner.clear();
    if(str(item,"type")=="batch" && !batchIds.isEmpty()) {
        if(!flag(item,"cancelled") && !item.contains("error")) {
            List rows;
            for(const auto &id:std::as_const(batchIds)) {
                auto row=takeKeys(s.library()->entry(id),{"title","artist","album"});
                row["id"]=id;
                if(batchValues.contains(id))row["metrics"]=batchValues.value(id);
                else row["error"]="Analysis failed or source changed";
                rows.append(row);
            }
            latestBatch={{"ticket",item.value("ticket")},{"options",s.batchOptions},{"entries",rows},
                {"total",int(rows.size())},{"failed",int(rows.size()-batchValues.size())}};
        }
        batchIds.clear();batchValues.clear();
    }
    if(!flag(item,"cancelled") && !item.contains("error"))lastTicket[str(item,"type")]=str(item,"ticket");
    if(item.contains("path") && !flag(item,"cancelled") && !item.contains("error")) {
        const auto size=QFileInfo(str(item,"path")).size();
        if(size>0)item["bytes"]=size;
        else item["error"]="No data written to the export file";
    }
    history.prepend(item);while(history.size()>32)history.removeLast();
}
Map Control::jobs(const Map &p) {
    const auto action=str(p,"action","status"),ticket=str(p,"ticket");
    auto model=ai.state();
    const auto waiting=ai.queued();
    if(!importing.isEmpty())importing["progress"]=s.library()->importPercent();
    if(action!="status") {
        if(ticket.isEmpty())return fail("A running ticket is required");
        if(ticket==str(s.job(),"ticket")) {
            if(action=="cancel")s.cancelJob();
            else if(s.taskType=="sweep")return fail("A synchronized sweep cannot be paused. Cancel to stop.");
            else if(action=="prioritize")return fail("Only queued AI tasks can be promoted");
            else if(flag(s.job(),"paused")!=(action=="pause"))s.pauseJob();
        } else if(ticket==str(importing,"ticket") && action=="cancel")s.library()->cancelScan();
        else if(!ai.manage(ticket,action))return fail("Ticket is not running or action unsupported");
        return {{"ticket",ticket},{"requested",action}};
    }
    if(!ticket.isEmpty()) {
        for(const auto &entry:{s.job(),model,importing})if(str(entry,"ticket")==ticket)return entry;
        for(const auto &entry:waiting)if(str(entry.toMap(),"ticket")==ticket)return entry.toMap();
        for(const auto &entry:history)if(str(entry.toMap(),"ticket")==ticket)return entry.toMap();
        return fail("Unknown or expired ticket");
    }
    return {{"analysis",s.job()},{"ai",model},{"queued",waiting},{"import",importing},{"recent",history.mid(0,8)}};
}
Map Control::status() const {
    auto ab=s.compare();
    Map result{{"version",s.version()},{"standalone",!session.isEmpty()},{"permissions",access},{"current",trackInfo(s.current())},
        {"queueCount",s.queueCount()},{"queueIndex",s.index()},{"libraryCount",s.library()->total()},{"importing",s.library()->importing()},
        {"transport",s.status()==1?"playing":s.status()==2?"paused":"stopped"},{"position",s.position()},
        {"selection",Map{{"from",s.from()},{"to",s.to()},{"low",s.prefs()["low"]},{"high",s.prefs()["high"]}}},
        {"blind",s.blind()},{"job",s.job()},{"aiBusy",flag(ai.state(),"busy")},{"loop",s.looping()},
        {"hasReport",bool(s.offlineData())},{"hasSelection",bool(s.regionData())}};
    if(!s.blind()) {
        result["a"]=trackInfo(ab["a"].toMap());result["b"]=trackInfo(ab["b"].toMap());
        result["device"]=takeKeys(s.device(),{"name","rate","channels","pluginLatency","buffered","underruns","effectStatus"});
        result["analysis"]=s.analysisOptions();
    }
    return result;
}
Map Control::report(const Map &p) const {
    const auto source=str(p,"source","track"),ticket=str(p,"ticket");
    if(source=="samples")return samplePage(p);
    Map result;
    if(source=="track" || source=="selection") {
        auto data=source=="selection"?s.regionData():s.offlineData();
        if(!data)return fail("Run auralis_analyze for this source first");
        result=data->stats;
        result["clipSamples"]=result.value("clips");
        result.insert(data->spatial);
        result["ticket"]=data->ticket;
        if(data->scales)result["scalesTicket"]=data->scales->ticket;
        result["id"]=str(data->track,"id");result["options"]=data->options;
        result.insert(Map{{"diagnostics",data->diagnostics},{"silence",data->silence},{"clips",data->clips},{"chords",data->chords},
            {"beats",data->beats},{"sections",data->sections},{"onsets",data->onsets},{"scales",bool(data->scales)}});
    } else if(source=="batch")result=latestBatch;
    else if(source=="duplicates")result=s.duplicates();
    else if(source=="benchmark")result=s.benchmark();
    else if(source=="measure")result=s.measurement();
    else if(source=="compare") {
        result=s.lastCompare;
        if(result.contains("perception")) {
            auto metrics=result["perception"].toMap();
            result["masking"]=metrics.take("bands");
            result["perception"]=metrics;
        }
        if(result.contains("peaqAdvanced")) {
            auto advanced=result["peaqAdvanced"].toMap();
            result["peaqAdvancedMovs"]=advanced.take("movs");
            result["peaqAdvanced"]=advanced;
        }
        if(result.contains("peaq")) {
            auto metrics=result["peaq"].toMap();
            if(metrics.contains("movs"))result["peaqMovs"]=metrics.take("movs");
            result["peaq"]=metrics;
        }
    }
    else if(source=="abx") {result=s.compare().value("statistics").toMap();result["trialsLog"]=s.compare().value("log");}
    else if(source=="markers")result={{"markers",s.markers()},{"ticket",lastTicket.value("markers")}};
    else if(source=="live")result=s.meters();
    else if(source=="nodes")result=s.nodes();
    else if(source=="performance")result=s.performance();
    else if(source=="extension")result=s.extension();
    if(result.isEmpty())return fail("No result for this source yet");
    if(!ticket.isEmpty() && ticket!=str(result,"ticket") && !(source=="track" && ticket==str(result,"scalesTicket")))return fail("This ticket does not match the current result");
    return compactReport(p,result);
}
Map Control::samplePage(const Map &p) const {
    const auto ticket=str(p,"ticket"),table=str(p,"table");
    for(const auto &item:windows) {
        auto meta=item->meta;
        if(!ticket.isEmpty() && ticket!=str(meta,"ticket"))continue;
        const auto n=integer(meta,"frames"),ch=integer(meta,"channels");
        if(table.isEmpty()) {
            meta["tables"]=Map{{"pcm",n}};
            return meta;
        }
        if(table!="pcm")return fail("Use table=pcm for sample frames");
        return page(p,n,[&](int i) {
            List row;row.reserve(ch);
            for(int j=0;j<ch;++j)row.append(item->pcm[i*ch+j]);
            return QVariant(row);
        },meta);
    }
    return fail("No matching PCM window. Use one of the last four completed samples tickets.");
}
Map Control::series(const Map &p) const {
    const auto src=str(p,"source","track"),key=str(p,"name");
    const Samples *samples=nullptr;
    Map meta{{"name",key}};
    auto matches=[&](const QString &ticket){meta["ticket"]=ticket;return !p.contains("ticket") || str(p,"ticket")==ticket;};
    if(src=="measure") {
        if(!matches(str(s.m_measurement,"ticket")))return fail("Measurement ticket mismatch");
        if(key!="impulse" || !s.measuredImpulse)return fail("Measure an impulse, sweep or stereo deconvolution first");
        meta.insert(Map{{"rate",s.m_measurement.value("rate")},{"arrivalSample",s.m_measurement.value("arrivalSample")},
            {"channels",1},{"unit","float32"}});
        return page(p,s.measuredImpulse->size(),[&](int i){return s.measuredImpulse->at(i);},meta);
    }
    if(src=="compare") {
        auto d=s.diffData();
        if(!d)return fail("Run auralis_compare first");
        if(!matches(str(s.lastCompare,"ticket")))return fail("Comparison ticket mismatch");
        const int rate=integer(d->results,"rate"),n=integer(d->results,"fftSize");
        meta.insert(Map{{"from",d->begin},{"to",d->begin+d->duration},{"rate",rate},{"fft",n}});
        if(key=="wave") {
            meta["strideFrames"]=d->results.value("waveStride");
            meta["columns"]=QStringList{"aMinL","aMaxL","aMinR","aMaxR","bMinL","bMaxL","bMinR","bMaxR","deltaMinL","deltaMaxL","deltaMinR","deltaMaxR"};
            return page(p,d->a.size(),[&](int i) {
                List row;
                for(const auto *v:{&d->a[i],&d->b[i],&d->delta[i]})row.append(List{v->loL,v->hiL,v->loR,v->hiR});
                return QVariant(row);
            },meta);
        }
        if(key=="spectrum") {
            meta["stepHz"]=double(rate)/n;meta["unit"]="dBFS";
            return page(p,d->freqA.size(),[&](int i){
                return Map{{"hz",double(i)*rate/n},{"a",d->freqA[i]},{"b",d->freqB[i]},{"residual",d->freqDelta[i]}};
            },meta);
        }
        if(key!="heat")return fail("Available comparison series: wave, spectrum, heat");
        const auto &image=d->heat;
        int col=integer(p,"column");
        if(image.isNull() || col>=image.width())return fail("No such residual column");
        meta.insert(Map{{"column",col},{"columns",image.width()},{"unit","dBFS"},{"resolutionDb",144./255.},
            {"floorDb",-144.},{"ceilingDb",0.},{"timeCenter",d->begin+(col+.5)*d->duration/image.width()},{"order","low to high"}});
        return page(p,image.height(),[&](int i){
            const auto v=image.constScanLine(image.height()-1-i)[col];
            return Map{{"hz",40.*std::expm1(std::log1p(rate/80.)*i/(image.height()-1))},{"db",v*144./255.-144.}};
        },meta);
    } else if(src=="live") {
        if(p.contains("ticket"))return fail("A live stream has no analysis ticket");
        auto data=s.liveData();
        if(!data || !data->valid())return fail("No live or preview data");
        const QMap<QString,const Samples*> arrays{{"spectrum",&data->spectrum},{"right",&data->right},{"hold",&data->hold},
            {"before",&data->before},{"wave",&data->wave},{"octaves",&data->octaves},{"centers",&data->centers},{"frequencies",&data->frequencies}};
        samples=arrays.value(key);
        meta["rate"]=data->rate;meta["fft"]=data->n;meta["preview"]=data->preview;
        if(key=="wave")meta["layout"]="interleaved stereo";
    } else {
        auto r=src=="selection"?s.regionData():s.offlineData();
        if(!r)return fail("Analyze the requested source first");
        const bool scale=(key=="cqt" || key=="morlet") && r->scales;
        if(!matches(r->ticket) && !(scale && str(p,"ticket")==r->scales->ticket))return fail("Analysis ticket mismatch");
        if(scale)meta["scalesTicket"]=r->scales->ticket;
        meta["rate"]=r->rate;meta["fft"]=r->n;meta["from"]=r->begin;meta["to"]=r->end;
        const QMap<QString,const Samples*> arrays{{"spectrum",&r->spectrum},{"psd",&r->psd},{"left",&r->left},{"right",&r->right},
            {"histogram",&r->histogram},{"cepstrum",&r->cepstrum},{"autocorr",&r->autocorr},{"crosscorr",&r->crosscorr},
            {"bands",&r->bands},{"rms",&r->rms},{"peak",&r->peak},{"moment",&r->moment},{"shortTerm",&r->shortTerm},
            {"stereoCorr",&r->stereoCorr},{"stereoWidth",&r->stereoWidth},{"phaseBins",&r->phaseBins},
            {"bass",&r->bass},{"midrange",&r->midrange},{"treble",&r->treble},{"flatnessHistory",&r->flatnessHistory},
            {"psr",&r->psr},{"centroid",&r->centroid},{"flux",&r->flux},{"pitch",&r->pitch},{"chroma",&r->chroma},{"mfcc",&r->mfcc}};
        samples=arrays.value(key);
        if(key=="wave") {
            meta["strideFrames"]=r->stride;meta["columns"]=QStringList{"minL","maxL","minR","maxR"};
            return page(p,r->wave.size(),[&](int i){auto &v=r->wave[i];return QVariant(List{v.loL,v.hiL,v.loR,v.hiR});},meta);
        }
        if(key=="heat" || key=="multi" || key=="mel" || key=="cqt" || key=="morlet") {
            if((key=="cqt" || key=="morlet") && !r->scales)return fail("Run analyze(scope=scales) first");
            if(key=="multi"){meta.remove("fft");meta["windows"]=r->stats.value("multiWindows");meta["crossoversHz"]=r->stats.value("multiCrossoverHz");}
            const auto &image=key=="multi"?r->multi:key=="heat"?r->heat:key=="mel"?r->mel:key=="cqt"?r->scales->cqt:r->scales->morlet;
            int column=integer(p,"column");
            if(image.isNull() || column>=image.width())return fail("No such time column");
            meta["columns"]=image.width();meta["column"]=column;meta["order"]="low to high";
            meta["unit"]="dBFS";meta["floorDb"]=-144.;meta["ceilingDb"]=0.;
            meta["timeCenter"]=r->begin+(column+.5)*(r->end-r->begin)/image.width();
            meta["resolutionDb"]=144./(image.depth()==16?65535.:255.);
            return page(p,image.height(),[&](int i){
                auto row=image.constScanLine(image.height()-1-i);
                const double level=image.depth()==16?reinterpret_cast<const quint16*>(row)[column]/65535.:row[column]/255.;
                const double f=(key=="heat" || key=="multi")?40.*std::expm1(std::log1p(r->rate/80.)*i/(image.height()-1)):
                    key=="mel"?700.*std::expm1(std::log1p(r->rate/1400.)*(i+1)/(image.height()+1)):
                    ScaleImages::base*std::exp2(double(i)/ScaleImages::bins);
                return Map{{"hz",f},{"db",144.*(level-1.)}};
            },meta);
        }
    }
    if(!samples)return fail("Series unavailable for this source");
    const auto hz=number(meta,"rate");
    if(QStringList{"spectrum","psd","left","right","before","hold"}.contains(key)) {
        meta["stepHz"]=hz/std::max(1.,number(meta,"fft"));meta["unit"]=key=="psd"?"dBFS/Hz":"dBFS";
    } else if(src=="live") {
        meta["unit"]=key=="wave"?"FS":key=="octaves"?"dBFS":"Hz";
    } else if(key=="phaseBins") {
        meta["stepDegrees"]=5.;meta["firstDegrees"]=-177.5;meta["unit"]="percent of cross-spectrum magnitude, R minus L";
    } else if(QStringList{"bass","midrange","treble","flatnessHistory","stereoWidth","stereoCorr"}.contains(key)) {
        auto r=src=="selection"?s.regionData():s.offlineData();
        meta["stepSeconds"]=r->stats.value(key.startsWith("stereo")?"rmsHop":"activityHop");
        meta["unit"]=key=="stereoWidth"?"percent":key=="stereoCorr" || key=="flatnessHistory"?"ratio":"dBFS";
        if(key=="bass")meta["bandHz"]=List{20,150};
        if(key=="midrange")meta["bandHz"]=List{150,4000};
        if(key=="treble")meta["bandHz"]=List{4000,std::min(20000.,hz*.5)};
    } else if(QStringList{"rms","peak","moment","shortTerm","psr","pitch"}.contains(key)) {
        auto r=src=="selection"?s.regionData():s.offlineData();
        meta["stepSeconds"]=r->stats.value("rmsHop");
        meta["firstEnd"]=std::min(r->end,r->begin+.1);
        meta["windowSeconds"]=key=="moment"?.4:key=="shortTerm" || key=="psr"?3.:.1;
        meta["unit"]=key=="pitch"?"Hz":key=="moment" || key=="shortTerm"?"LUFS":key=="psr"?"dB":"dBFS";
    } else if(key=="centroid" || key=="flux") {
        auto r=src=="selection"?s.regionData():s.offlineData();
        meta["stepSeconds"]=double(r->hop)/hz;meta["windowSeconds"]=double(r->n)/hz;
        meta["unit"]=key=="centroid"?"Hz":"positive spectral change";
        meta["truncated"]=integer(r->stats,"windows")>qsizetype(samples->size());
    } else if(key=="cepstrum" || key=="autocorr" || key=="crosscorr") {
        meta["stepSeconds"]=1./hz;meta["zeroIndex"]=key=="crosscorr"?int(samples->size()/2):0;
    } else if(key=="histogram") {
        meta["firstAmplitude"]=-1.;meta["stepAmplitude"]=1./128.;meta["unit"]="samples";
    } else if(key=="chroma") {
        meta["classes"]=QString("C C# D D# E F F# G G# A A# B").split(' ');meta["unit"]="relative";
    } else if(key=="bands") {
        List edges{0.};for(int i=1;i<10;++i)edges.append(std::min(hz*.5,22.27*(1<<i)));
        edges.append(hz*.5);meta["edgesHz"]=edges;meta["unit"]="dBFS";
    }
    return page(p,samples->size(),[&](int i){return (*samples)[i];},meta);
}

Map Control::aiResult(const Map &p) const {
    const auto operation=str(p,"operation");
    if(operation=="models")return ai.models();
    const auto completed=ai.result(str(p,"ticket"),operation);
    if(completed.isEmpty())return fail("No matching completed AI result. Check the ticket and operation.");
    const auto summary=completed["summary"].toMap(),raw=completed["data"].toMap();
    auto withTicket=[&](Map data) {
        data["ticket"]=summary.value("ticket");data["operation"]=operation;
        if(!data.contains("id"))data["id"]=summary.value("id");
        return data;
    };
    if(operation=="separate")return withTicket(raw);
    if(operation=="tags")return withTicket(raw.value("hints").toMap());
    if(operation=="index")return summary;
    if(operation=="speech") {
        auto draft=withTicket(raw.value("speech").toMap());
        auto segments=draft.take("segments").toList();
        return page(p,segments,draft);
    }
    if(operation=="voice" || operation=="notes") {
        auto voice=raw.value("voice").value<VocalPtr>();
        auto notes=raw.value("notes").value<NotePtr>();
        if(!voice && !notes)return fail("No feature data");
        auto data=withTicket(voice?voice->summary():notes->summary());
        return page(p,integer(data,"count"),[&](int row){
            return voice?voice->at(number(data,"from")+row*.01):notes->at(row);
        },data);
    }
    auto data=withTicket(Map{{"query",summary.value("query")},{"mert",summary.value("mert")},{"hits",raw.value("results")}});
    auto hits=data.take("hits").toList();
    return page(p,hits.size(),[&](int row){
        auto hit=hits[row].toMap();hit["track"]=trackInfo(s.library()->entry(str(hit,"id")));return hit;
    },data);
}
Map Control::exportData(const Map &p) {
    if(!flag(access,"export"))return fail("Enable exports in MCP settings");
    if(flag(s.job(),"active"))return fail("Wait for the current job before exporting");
    auto src=str(p,"source"),ticket=str(p,"ticket");
    const bool paired=src=="residual" || src=="alignedA" || src=="alignedB";
    const bool aiSource=src=="voice" || src=="notes" || src=="speech";
    auto format=str(p,"format",src=="audio" || paired || src=="impulse" || src=="sweep"?"wav":src=="loopback" || src=="notes" || src=="voice"?"csv":src=="speech"?"srt":"json");
    auto ext=src=="audio"?Encoder::extension(format):format;
    const QMap<QString,QStringList> allowed{
        {"track",{"csv","json","pdf","html","svg"}},{"selection",{"csv","json","pdf","html","svg"}},
        {"audio",{"wav","flac","alac","aac","mp3","opus","vorbis"}},{"speech",{"txt","srt","lrc","vtt"}},
        {"voice",{"csv"}},{"notes",{"mid","csv"}},{"compare",{"json"}},{"measure",{"json"}},{"live",{"json","csv"}},
        {"duplicates",{"json"}},{"benchmark",{"json","csv"}},{"markers",{"json","csv","html","pdf"}},{"batch",{"json","csv","html","pdf"}},{"nodes",{"json"}},{"performance",{"json"}},{"loopback",{"csv"}},{"extension",{"json"}},
        {"alignedA",{"wav"}},{"alignedB",{"wav"}},{"residual",{"wav"}},{"impulse",{"wav"}},{"sweep",{"wav"}}};
    if(ext.isEmpty() || !allowed.value(src).contains(format))return fail("Format unavailable for that source");
    if(src=="audio" && (isLive(s.current()) || s.current().isEmpty()))return fail("Select a local track first");
    if(src=="duplicates" && s.duplicates().isEmpty())return fail("Run auralis_duplicates first");
    if(src=="benchmark" && s.benchmark().isEmpty())return fail("Run auralis_benchmark first");
    if(src=="batch" && latestBatch.isEmpty())return fail("Use auralis_analyze(scope=batch) first");
    if(src=="loopback" && !flag(s.measurement(),"loopbackReady"))return fail("Measure a broadband stereo loopback first");
    if(src=="performance" && s.performance().isEmpty())return fail("Enable profiling while playing audio");
    if(src=="measure" && s.measurement().isEmpty())return fail("No measurement yet");
    if(src=="compare" && s.compare().value("result").toMap().isEmpty())return fail("No comparison yet");
    if(paired && !s.diff)return fail("Run auralis_compare to export aligned audio");
    if(src=="impulse" && !s.measuredImpulse)return fail("No impulse available. Run a room measurement first.");
    if(src!="audio" && (p.contains("selection") || p.contains("dsp") || p.contains("rate")))return fail("selection, dsp and rate apply only to source=audio");
    if(!aiSource && p.contains("ticket")) {
        if(src=="audio" || src=="live" || ticket.isEmpty())return fail("This export requires no ticket");
        auto check=report({{"source",paired?QString("compare"):(src=="loopback" || src=="impulse")?QString("measure"):src},{"ticket",ticket}});
        if(check.contains("error"))return check;
    }
    if(!QDir().mkpath(exportRoot()))return fail("Cannot create the export folder");
    auto path=exportRoot()+"/"+src+"-"+newId()+"."+ext;
    if(QFileInfo::exists(path))return fail("File already exists");
    bool ok=false;
    if(aiSource) {
        auto completed=ai.result(ticket,src);
        auto data=completed.value("data").toMap();
        if(data.isEmpty())return fail("No matching AI result. Check operation and ticket.");
        if(!s.beginJob("aiExport"))return fail("Wait for the current job");
        s.m_task["sourceTicket"]=completed.value("summary").toMap().value("ticket");
        s.m_task["path"]=path;
        auto *future=new QFutureWatcher<bool>(this);
        auto job=s.task;
        connect(future,&QFutureWatcherBase::finished,this,[this,future]{
            auto saved=future->result();future->deleteLater();
            s.finishJob(saved?QString():QStringLiteral("Could not export AI result. Check for empty data."));
        });
        future->setFuture(QtConcurrent::run(&s.workers,[job,data,path,format]{
            if(job->checkpoint())return false;
            bool saved=LocalAI::saveResult(data,path,format);
            if(saved && job->stop()){QFile::remove(path);return false;}
            return saved;
        }));
        return s.job();
    }
    else if((src=="nodes" && s.nodes().isEmpty()) || (src=="extension" && s.extension().isEmpty()))return fail("No analysis to export");
    else {
        auto opts=p;opts["codec"]=format;
        if(src=="batch")opts["batchSnapshot"]=latestBatch;
        s.exportFile(path,src=="selection"?"region":src=="track"?"report":src,opts);
        if(flag(s.job(),"active")) {
            s.m_task["path"]=path;
            if(!ticket.isEmpty())s.m_task["sourceTicket"]=ticket;
            return s.job();
        }
        ok=QFileInfo(path).size()>0;
    }
    if(!ok)return fail("Export failed. Check source, format and available results.");
    return {{"path",path},{"bytes",QFileInfo(path).size()}};
}
Map Control::execute(const QString &op,const Map &p) {
    const auto action=str(p,"action"),destination=str(p,"destination","current");
    const bool playback=flag(access,"playback") && !s.dsdMode();
    const auto denied=fail("Requires playback permission and PCM output");
    const auto busy=fail("Analysis busy. Use auralis_jobs for the active ticket.");
    if(op=="status")return status();
    if(op=="jobs")return jobs(p);
    if(s.taskType=="sweep" && (op=="abx" || (op=="transport" && action!="stop" && action!="pause") ||
        (op=="capture" && action!="devices")))return fail("Stop the active sweep before changing transport");
    if(op=="abx") {
        if(action=="stats")return s.compare().value("statistics").toMap();
        if(action=="leave")s.leaveCompare();
        else if(action=="abort" || action=="reset")s.blindAction(action);
        else if(action.startsWith("answer")) {
            if(!s.blind())return fail("Start a trial first");
            s.blindAction(action.right(1));
        } else {
            if(!playback)return denied;
            if(str(s.job(),"type")=="compare" || s.slotA.isEmpty() || s.slotB.isEmpty())return fail("Assign A and B and wait for alignment");
            if(action=="start") {
                if(s.blind())return fail("Trial already active");s.blindAction("start");
            } else {
                if((action=="listenX" && !s.blind()) || (action=="null" && s.blind()))return fail("Branch unavailable in this trial state");
                s.listen(action=="null"?QString("Δ"):action.right(1));
            }
        }
        return {{"round",s.blind()},{"statistics",s.compare().value("statistics")}};
    }
    if(op=="transport" && (action=="stop" || action=="pause")) {
        if(action=="stop" || s.taskType=="sweep")s.stop();else if(s.status()==1)s.pause();
        return done();
    }
    if(s.blind())return fail("Analysis and visual readouts are hidden during an ABX trial");
    if(op=="report")return report(p);
    if(op=="series")return series(p);
    if(op=="samples") {
        if(flag(s.job(),"active"))return busy;
        if(!importing.isEmpty())return fail("Wait for import completion first");
        return sampleJob(p);
    }
    if(op=="export")return exportData(p);
    if(op=="ai_result")return aiResult(p);
    if(op=="view") {
        if(!session.isEmpty())return fail("No UI in standalone mode");
        auto view=str(p,"page");
        const auto detail=str(p,"detail");
        static const QMap<QString,QStringList> choices{
            {"quality",QString("overview signal channels music events dynamics spatial matrix extensions diagnostics").split(' ')},
            {"offline",QString("heat mel long psd loudnessTimeline energy autocorr crosscorr cepstrum distribution bands flux contour pitchTrack chroma mfcc similarity cqt morlet psrTimeline multi stereoCorr stereoWidth phaseBins activity").split(' ')},
            {"ai",QString("terms similar separate notes voice speech tags queue").split(' ')},
            {"dsp",dspOrder()+QStringList{"nodes","performance","envelopes"}},
            {"compare",QString("wave spectrum heat null drift phase groupDelay residual coherence masking gain peaq timeline thirdOctaves clockIntervals maskTimeline benchmark").split(' ')},
            {"measurement",QString("db phase delay excessPhase excessDelay decay metrics octaves waterfall resonances modes eqPreview eqBands").split(' ')}};
        if(!detail.isEmpty() && !choices.value(view).contains(detail))return fail("Unknown panel. Available choices: "+choices.value(view).join(", "));
        emit showView(view,detail);
        return done();
    }
    if(op=="library") {
        auto id=str(p,"id");
        bool metrics=flag(p,"metrics");
        if(!id.isEmpty()) {
            auto song=s.library()->entry(id);
            if(song.isEmpty())return fail("Unknown library ID");
            return trackInfo(song,metrics);
        }
        const bool queue=str(p,"source")=="queue";
        auto ids=queue?QStringList{}:s.library()->allIds();
        auto get=[&](int row){return queue?s.queueItem(row):s.library()->entry(ids.at(row));};
        const int n=queue?s.queueCount():int(ids.size());
        const auto pattern=str(p,"query").trimmed();
        QList<int> rows;
        if(!pattern.isEmpty())for(int i=0;i<n;++i) {
            auto item=get(i);
            for(auto key:{"title","artist","album","genre","path"})
                if(str(item,key).contains(pattern,Qt::CaseInsensitive)){rows.append(i);break;}
        }
        return page(p,pattern.isEmpty()?n:rows.size(),[&](int i){
            int index=pattern.isEmpty()?i:rows[i];
            auto entry=trackInfo(get(index),metrics);if(queue)entry["row"]=index;return entry;
        });
    }
    if(op=="open" || op=="generate" || op=="select") {
        if(!importing.isEmpty() || s.library()->importing())return fail("A library import is active");
        if(flag(s.job(),"active") && destination!="queue")return busy;
        if(op=="open") {
            if(!flag(access,"import"))return fail("Enable local audio import in MCP settings");
            auto paths=p["paths"].toStringList();
            if(paths.isEmpty() || ((destination=="A" || destination=="B") && paths.size()!=1))return fail("One file per comparison slot");
            for(const auto &path:paths)if(!localAudio(path))return fail("Expected an existing, absolute local audio path. Playlists, directories and network URLs are unavailable.");
            target=destination;
            importing={{"ticket",newId()},{"type","import"},{"active",true},{"destination",target}};
            s.library()->importPaths(paths,90,false);
            if(!s.library()->importing()){importing.clear();return fail("Library unavailable");}
            return importing;
        }
        Map track;
        if(op=="select") {
            if(p.contains("id") && p.contains("row"))return fail("Supply one of id or row");
            track=p.contains("id")?s.library()->entry(str(p,"id")):p.contains("row")?s.queueItem(integer(p,"row")):s.current();
            if(track.isEmpty() || flag(track,"missing") || isLive(track))return fail("Select a seekable source");
        } else {
            Map params=s.generator();
            for(auto it=p.begin();it!=p.end();++it)if(params.contains(it.key()))params[it.key()]=it.value();
            const auto kind=integer(params,"kind");
            if((kind==1 || kind==2 || kind==3 || kind==4 || kind==8 || kind==9 || kind==10) &&
               (number(params,"freq")<=0 || number(params,"freq")>=number(params,"rate")*.5))return fail("Frequency must be below Nyquist");
            if(kind>=8 && kind<=10 && (number(params,"end")<=0 || number(params,"end")>=number(params,"rate")*.5))return fail("Second frequency must be below Nyquist");
            s.m_generator=params;emit s.generatorChanged();s.scheduleSave();track=toneTrack(params);
        }
        assign({track},destination);
        return {{"destination",destination},{"track",trackInfo(track)}};
    }
    if(op=="range") {
        if(flag(s.job(),"active"))return busy;
        if(p.contains("from")!=p.contains("to") || p.contains("low")!=p.contains("high"))return fail("Supply both endpoints");
        const auto a=number(p,"from",s.from()),b=number(p,"to",s.to()),lo=number(p,"low"),hi=number(p,"high");
        if(b<a || b>s.duration() || (flag(p,"loop") && b<=a))return fail("Invalid selection times");
        if(lo>=safeRate(s.current())*.5 || (hi>0 && hi<=lo) || hi>safeRate(s.current())*.5)return fail("Invalid band or above Nyquist");
        if(p.contains("loop") && s.status() && !playback)return denied;
        if(p.contains("from"))s.selectRange(a,b);
        if(p.contains("low"))s.selectBand(lo,hi);
        if(p.contains("loop"))s.setLoop(a,b,flag(p,"loop"));
        if(p.contains("label"))s.mark(a,b,str(p,"label"));
        return status().value("selection").toMap();
    }
    if(op=="probe") {
        if(!s.offlineData())return fail("Analyze the full track first");
        const double time=number(p,"time"),f=number(p,"hz");
        if(time>s.duration() || f>s.offlineData()->rate*.5)return fail("Outside analyzed data");
        if(p.contains("refineLength"))s.refine(time,number(p,"refineLength"));
        auto info=s.inspect(time,f);info["detailStep"]=s.detailStep();return info;
    }
    if(op=="sweep" || op=="measure")for(const auto &prefix:QStringList{"mic","interface"}) {
        if(!p.contains(prefix+"Path") && !p.contains(prefix+"Curve"))continue;
        if(!flag(access,"import"))return fail("Enable local import before using calibration files");
        if(!localCurve(str(p,prefix+"Path")))return fail("Expected a local calibration path in Hz and dB");
        if(op=="measure" && (str(p,"method")=="tone" || str(p,"method")=="dual"))
            return fail("Magnitude calibration applies only to frequency responses");
    }
    if(op=="sweep") {
        auto plan=s.sweepInfo(p);
        if(action=="plan") {
            plan["hardwareAllowed"]=playback && flag(access,"capture") && str(plan,"blocked").isEmpty() && !flag(s.job(),"active");
            return plan;
        }
        if(flag(s.job(),"active"))return busy;
        auto options=p;
        if(action=="render"){options["source"]="sweep";return exportData(options);}
        if(!importing.isEmpty())return fail("Wait for import completion first");
        if(action=="start") {
            if(!playback || !flag(access,"capture"))return fail("Desktop playback and capture permissions are both required");
            if(!str(plan,"blocked").isEmpty())return fail(str(plan,"blocked"));
            options["liveSweep"]=true;
        }
        options["type"]=6;
        s.measure(options);
        return started(s.job());
    }
    if(op=="diagnose") {
        if(!s.offlineData())return fail("Analyze the current track first");
        const auto ticket=str(p,"ticket");
        if(!ticket.isEmpty() && ticket!=s.offlineData()->ticket)return fail("Analysis ticket mismatch");
        auto result=s.diagnoseAudio(str(p,"query"),flag(p,"models",true)?ai.evidence(s.id()):Map{});
        if(result.isEmpty())return fail("No matching current analysis");
        return compactReport(p,result);
    }
    if(op=="duplicates") {
        if(flag(s.job(),"active"))return busy;
        if(!importing.isEmpty())return fail("Wait for import completion first");
        auto ids=p.value("ids").toStringList();ids.removeDuplicates();
        if(ids.size()<2)return fail("Choose distinct library IDs");
        for(const auto &id:ids)if(!isFile(s.library()->entry(id)))return fail("Unknown local track");
        s.runDuplicates(ids,{{"minimum",p.value("minimum",.84)}});
        return started(s.job());
    }
    if(op=="benchmark") {
        if(flag(s.job(),"active"))return busy;
        if(!importing.isEmpty())return fail("Wait for import completion first");
        auto ids=p.value("ids").toStringList();ids.removeDuplicates();
        if(ids.size()<2)return fail("Choose a reference followed by at least one distinct version");
        for(const auto &id:ids) {
            const auto v=s.library()->entry(id);
            if(!isFile(v) || flag(v,"missing"))return fail("Expected available library IDs");
        }
        auto opts=p;opts.remove("ids");
        s.runBenchmark(ids,opts);
        return started(s.job());
    }
    if(op=="analyze" || op=="measure" || op=="compare") {
        if(flag(s.job(),"active"))return busy;
        if(!importing.isEmpty())return fail("Wait for import completion first");
        if(op=="compare")s.runCompare(p);
        else if(op=="measure") {
            Map options=p;
            options["type"]=QString("tone dual impulse transfer deconvolve").split(' ').indexOf(str(p,"method"));
            s.measure(options);
        } else {
            const auto scope=str(p,"scope","track");
            for(auto key:{"analysisFft","analysisWindow","overlap","analysisChannel","silentDb","ambix"})
                if(p.contains(key))s.setting(key,p[key]);
            if(scope=="scales") {
                if(!s.offlineData())return fail("Analyze the track first");
                if(s.offlineData()->scales)return {{"active",false},{"ready",true},{"ticket",s.offlineData()->scales->ticket}};
                s.requestScales();
            } else if(scope=="markers")s.measureMarkers();
            else if(scope=="batch") {
                if(!p.contains("ids"))return fail("Specify library IDs for the batch");
                auto ids=p["ids"].toStringList();ids.removeDuplicates();
                for(const auto &id:std::as_const(ids)) {
                    const auto track=s.library()->entry(id);
                    if(!isFile(track) || flag(track,"missing"))return fail("Unknown or unavailable library track: "+id);
                }
                batchIds=ids;s.batchTracks(ids);
                if(!flag(s.job(),"active"))batchIds.clear();
            } else s.analyzeNow(scope=="selection",flag(p,"force"));
        }
        return started(s.job());
    }
    if(op=="transport") {
        if(action=="seek") {
            if(s.status() && !playback)return denied;
            if(!p.contains("time") || number(p,"time")>s.duration() || isLive(s.current()))return fail("Seek requires a valid time and local track");
            s.seek(number(p,"time"));
        } else {
            if(!playback)return denied;
            if(isLive(s.current()) && !flag(access,"capture"))return fail("Live sources require capture permission");
            if(action=="play")s.play();
            else {
                int row=s.index()+(action=="next"?1:-1);
                if(row<0 || row>=s.queueCount() || isLive(s.queueItem(row)))return fail("No adjacent local track");
                s.choose(row,true);
            }
        }
        return {{"status",s.status()},{"position",s.position()}};
    }
    if(op=="live") {
        if(p.contains("node")) {
            int index=int(s.nodeKeys().indexOf(str(p,"node")));
            if(index<0 || p.contains("tap"))return fail("Specify one enabled node from dsp.get, without tap");
            s.setting("tap",3+index);
        }
        for(auto key:{"tap","fft","window","channel","average","smooth"})if(p.contains(key))s.setting(key,p[key]);
        if(p.contains("profile") || flag(p,"resetProfile"))s.profile(flag(p,"profile",s.profiling()),flag(p,"resetProfile"));
        if(flag(p,"reset"))s.resetMeters();
        return {{"profiling",s.profiling()},{"settings",takeKeys(s.prefs(),{"tap","tapNode","fft","window","channel","average","smooth"})},{"meters",s.meters()}};
    }
    if(op=="capture") {
        if(action=="devices")return {{"inputs",s.inputs()},{"outputs",s.outputs()}};
        if(!flag(access,"capture"))return fail("Enable capture in MCP settings");
        auto id=str(p,"device");
        const bool loopback=action=="loopback";
        auto devices=loopback?s.outputs():s.inputs();
        if(!id.isEmpty() && std::none_of(devices.begin(),devices.end(),[&](auto &v){return str(v.toMap(),"id")==id;}))return fail("Unknown device");
        s.capture(loopback,id);return done();
    }
    if(op=="extension") {
        List rows;
        for(const auto &item:s.analyzers()) {
            auto entry=takeKeys(item.toMap(),{"id","name","zhName","version","protocol","parameters","bundled"});
            entry["allowed"]=flag(entry,"bundled") || flag(access,"extensions");
            if(action=="run" && str(p,"id")==str(entry,"id")) {
                if(!flag(entry,"allowed"))return fail("Enable registered external analyzers in MCP settings");
                if(!importing.isEmpty())return fail("Wait for import completion first");
                return s.runAnalyzer(str(p,"id"),p);
            }
            rows.append(entry);
        }
        if(action=="run")return fail("No registered analyzer with this id");
        return {{"analyzers",rows}};
    }
    if(op=="nodes") {
        if(flag(s.job(),"active"))return busy;
        if(!importing.isEmpty())return fail("Wait for import completion first");
        const auto available=QStringList{"source","output"}+s.nodeKeys();
        for(const auto &key:p.value("nodes").toStringList())if(!available.contains(key))return fail("Inactive node: "+key);
        for(const auto &key:{"pairA","pairB"})if(p.contains(key) && !available.contains(str(p,key)))return fail("Inactive comparison node");
        s.runNodes(p);
        return started(s.job());
    }
    if(op=="dsp") {
        auto config=s.dsp();
        if(action!="get") {
            if(!flag(access,"dsp"))return fail("Enable DSP editing in MCP settings");
            if(action=="applyEq" || action=="undoEq")
                return s.applyCorrection(action=="undoEq")?Map{{"ok",true},{"bypass",s.dsp()["bypass"]},{"peaks",s.dsp()["peaks"]}}:
                    fail("No EQ suggestions or undo state available");
            auto patch=p.value("parameters").toMap();
            if(p.contains("peaks"))patch["peaks"]=p["peaks"];
            if(patch.isEmpty())return fail("No DSP parameters supplied");
            auto defaults=defaultDsp();
            for(auto it=patch.begin();it!=patch.end();++it) {
                const auto k=it.key();const auto &v=it.value();
                if(!config.contains(k) || QStringList{"effects","automation","vstParams","impulse"}.contains(k))return fail("Not an editable field: "+k);
                if(k=="vst" && v.toBool() && !s.vstReady())return fail("Enable a trusted effect locally first");
                if(k=="envelopes") {
                    const auto change=v.toMap();
                    if(change.isEmpty())return fail("Specify lanes as {parameter: [{time,value}, ...]}, or [] to clear a lane");
                    auto curves=config.value(k).toMap();
                    for(auto it=change.cbegin();it!=change.cend();++it) {
                        List clean;
                        if(!automation::canonical(it.key(),it.value(),clean))return fail("Unknown lane, invalid point or out of range: "+it.key());
                        if(clean.isEmpty())curves.remove(it.key());else curves[it.key()]=clean;
                    }
                    config[k]=curves;continue;
                }
                if(k=="gains" || k=="peaks" || k=="order") {
                    if(v.typeId()!=QMetaType::QVariantList || v.toList().size()>32)return fail("Invalid DSP array");
                    if(k=="order")for(auto entry:v.toList())if(!dspOrder().contains(entry.toString()))return fail("Unknown DSP module");
                } else if(defaults[k].typeId()==QMetaType::Bool) {
                    if(v.typeId()!=QMetaType::Bool)return fail(k+" expects true or false");
                } else if(v.typeId()!=QMetaType::Double && v.typeId()!=QMetaType::LongLong && v.typeId()!=QMetaType::Int)return fail(k+" expects a number");
                config[k]=v;
            }
            s.m_dsp=normalizeDsp(config);s.rebuildDsp();s.scheduleSave();
        }
        auto result=s.dsp();
        for(auto k:{"effects","impulse","vstParams","automation"})result.remove(k);
        result["envelopeParams"]=s.envelopeParams();
        result["latencySamples"]=s.device().value("pluginLatency");result["activeNodes"]=s.nodeKeys();return result;
    }
    if(op=="correction") {
        if(flag(s.job(),"active"))return busy;
        auto source=str(p,"responsePath"),targetPath=str(p,"targetPath");
        for(auto path:{source,targetPath})if(!path.isEmpty()) {
            if(!flag(access,"import"))return fail("Enable local import first");
            if(!localCurve(path))
                return fail("Expected a local Hz/dB response file");
        }
        s.fitResponse(source,targetPath,p);
        return started(s.job());
    }
    if(op=="effect") {
        auto rack=Vst::rack(s.dsp());List entries;
        for(int i=0;i<rack.size();++i) {
            auto item=rack[i].toMap(),meta=item["meta"].toMap();
            auto out=takeKeys(meta,{"name","vendor","latency","channels","format"});
            out["on"]=item["on"];out["index"]=i;out["trusted"]=s.trustedEffect(str(meta,"path"));
            out["runtime"]=s.device()["effectStatus"].toMap().value(str(item,"key"));
            if(integer(p,"index",-1)==i) {
                auto controls=meta.value("controls").toList();const auto id=str(p,"id");
                if(p.contains("value") || p.contains("points")) {
                    if(!flag(access,"dsp") || !flag(out,"trusted"))return fail("Requires trusted effect and DSP editing permission");
                    if(std::none_of(controls.begin(),controls.end(),[&](auto &v){return str(v.toMap(),"id")==id;}))return fail("Unknown parameter ID");
                    if(p.contains("value"))s.pluginValue(i,id,number(p,"value"));
                    if(p.contains("points"))s.effect("curve",i,p);
                }
                out["values"]=s.dsp()["vstParams"].toMap().value(str(item,"key"));
                if(!id.isEmpty())out["points"]=s.dsp()["automation"].toMap().value(str(item,"key")).toMap().value(id);
                return page(p,controls,out);
            }
            entries.append(out);
        }
        if(p.contains("index") || p.contains("value") || p.contains("points"))return fail("Supply a valid effect index");
        return {{"effects",entries}};
    }
    if(op=="ai") {
        if(flag(ai.state(),"busy") && !flag(p,"queue",true))return fail("AI worker busy. Use queue=true to enqueue.");
        auto options=p;const auto operation=str(p,"operation");
        if(!options.contains("id"))options["id"]=s.id();
        if(operation=="terms" && str(options,"query").trimmed().isEmpty())return fail("A text query is required");
        if(operation=="separate") {
            if(!flag(access,"export"))return fail("Stem separation needs export permission");
            auto dir=exportRoot()+"/stems-"+newId();
            if(!QDir().mkpath(dir))return fail("Cannot create stem folder");options["folder"]=dir;
        }
        if(!p.contains("compute"))options["compute"]=s.prefs()["aiBackend"];
        if(!p.contains("vramMiB"))options["vramMiB"]=s.prefs()["aiVram"];
        if(!p.contains("chunkSeconds"))options["chunkSeconds"]=s.prefs()["aiChunk"];
        if(!p.contains("overlapPercent"))options["overlapPercent"]=s.prefs()["aiOverlap"];
        if(!p.contains("precision"))options["precision"]=QStringList{"auto","fp32","fp16"}.value(integer(s.prefs(),"aiPrecision"));
        for(auto key:{"dsdPcmRate","dsdLowpass","dsdGain"})options[key]=s.prefs()[key];
        return ai.run(operation,options);
    }
    return fail("Operation unavailable");
}
}

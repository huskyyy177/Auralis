#include "LocalAI.h"
#include "Spectral.h"
#include "Dsd.h"
#include "Transcriber.h"
#include <QtConcurrent>
#include <QSqlError>

namespace audio {
namespace {
constexpr int clapSize=512,musicSize=3*768;
struct Song {
    QString id,stamp;
    Map track;
};
using Library=std::vector<Song>;
Library snapshot(const QMap<QString,Map> &catalog) {
    Library items;items.reserve(catalog.size());
    for(auto it=catalog.cbegin();it!=catalog.cend();++it) {
        const auto &id=it.key();const auto &t=it.value();
        if(!isFile(t) || flag(t,"missing") || number(t,"duration")<=0)continue;
        auto stamp=QString("northlight-1/%1/%2/%3/%4").arg(t.value("stamp").toLongLong()).arg(t.value("bytes").toLongLong())
            .arg(number(t,"offset"),0,'f',6).arg(number(t,"duration"),0,'f',6);
        items.push_back({id,stamp,t});
    }
    return items;
}
// Keep the AI cache independent of playlists and the main library transaction.
// A single background thread owns each short-lived SQLite connection.
struct Index {
    QString name;
    QSqlDatabase db;
    const QString table;
    const int featureCount;
    explicit Index(const QString &file,bool music=false):name(newId()),db(QSqlDatabase::addDatabase("QSQLITE",name)),
        table(music?"mert":"clap"),featureCount(music?musicSize:clapSize) {
        db.setDatabaseName(file);
        if(!db.open())return;
        QSqlQuery query(db);
        query.exec("PRAGMA journal_mode=WAL");query.exec("PRAGMA synchronous=NORMAL");
        if(!query.exec("CREATE TABLE IF NOT EXISTS "+table+"(id TEXT PRIMARY KEY, stamp TEXT NOT NULL, vector BLOB NOT NULL)"))db.close();
    }
    ~Index(){db.close();db={};QSqlDatabase::removeDatabase(name);}
    QMap<QString,QString> keys() {
        if(!db.isOpen())throw std::runtime_error("AI · SQLite");
        QMap<QString,QString> ready;
        QSqlQuery q(db);q.setForwardOnly(true);
        if(!q.exec("SELECT id,stamp FROM "+table+" WHERE length(vector)="+QString::number(featureCount*4)))throw std::runtime_error(q.lastError().text().toStdString());
        while(q.next())ready.insert(q.value(0).toString(),q.value(1).toString());
        return ready;
    }
    void clear() {
        QSqlQuery query(db);
        if(!db.isOpen() || !query.exec("DELETE FROM "+table))throw std::runtime_error("AI · SQLite");
        query.exec("PRAGMA wal_checkpoint(TRUNCATE)");
        query.exec("VACUUM");
    }
    void put(const Song &song,const Samples &v) {
        if(v.size()!=featureCount)return;
        QSqlQuery q(db);q.prepare("INSERT OR REPLACE INTO "+table+"(id,stamp,vector) VALUES(?,?,?)");
        q.addBindValue(song.id);q.addBindValue(song.stamp);q.addBindValue(QByteArray(reinterpret_cast<const char*>(v.data()),featureCount*4));
        if(!q.exec())throw std::runtime_error(q.lastError().text().toStdString());
    }
    Samples get(const QString &id) {
        QSqlQuery q(db);q.prepare("SELECT vector FROM "+table+" WHERE id=?");q.addBindValue(id);
        if(!q.exec() || !q.next())return {};
        auto v=q.value(0).toByteArray();
        if(v.size()!=featureCount*4)return {};
        Samples e(featureCount);std::memcpy(e.data(),v.constData(),v.size());return e;
    }
    List search(const Samples &e,const QString &omit,const QSet<QString> &valid,const JobPtr &job) {
        if(e.size()!=featureCount)return {};
        std::vector<std::pair<float,QString>> rank;
        QSqlQuery q(db);q.setForwardOnly(true);
        if(!q.exec("SELECT id,vector FROM "+table))throw std::runtime_error(q.lastError().text().toStdString());
        alignas(64) std::array<float,musicSize> block;
        while(q.next() && !job->checkpoint()) {
            const auto id=q.value(0).toString();
            if(id==omit || !valid.contains(id))continue;
            const auto v=q.value(1).toByteArray();
            if(v.size()!=featureCount*4)continue;
            std::memcpy(block.data(),v.constData(),v.size());
            float score=dotSamples(block.data(),e.data(),featureCount);
            if(std::isfinite(score))rank.emplace_back(std::clamp(score,-1.f,1.f),id);
        }
        int end=std::min(200,int(rank.size()));
        std::partial_sort(rank.begin(),rank.begin()+end,rank.end(),[](const auto &a,const auto &b){return a.first>b.first;});
        List result;result.reserve(end);
        for(int i=0;i<end;++i)result.append(Map{{"id",rank[i].second},{"score",rank[i].first}});
        return result;
    }
};
}
LocalAI::LocalAI(Catalog &catalog,const QString &directory):library(catalog),root(directory+"/ai.sqlite3") {
    worker.setMaxThreadCount(1);
    worker.setExpiryTimeout(120000);
    idle.setSingleShot(true);idle.setInterval(90000);
    connect(&idle,&QTimer::timeout,this,[this]{
        if(!job)worker.start([this]{runner.reset();});
    });
    timer.setInterval(135);
    connect(&timer,&QTimer::timeout,this,[this]{
        if(!job)return;
        status["progress"]=job->percent.load();status["completed"]=job->finishedItems.load();
        status["paused"]=job->paused.load();emit changed();
    });
    connect(&watcher,&QFutureWatcher<Map>::finished,this,[this]{
        auto data=watcher.result();
        const bool cancelled=job && job->stop() && !data.contains("stems");
        timer.stop();job.reset();idle.start();
        status["busy"]=false;status["paused"]=false;
        status["progress"]=cancelled || data.contains("error")?0:100;
        status["cancelled"]=cancelled;
        for(auto k:{"error","backend","fallback","ms","indexed","mertCount","total","skipped","detail","processed","audioBackend","textBackend","resources"})
            if(data.contains(k))status[k]=data[k];
        status["active"]=false;
        if(!cancelled && !data.contains("error"))publish(data);
        remember(status,cancelled?Map{}:data);
        QTimer::singleShot(0,this,&LocalAI::dispatch);
        if(cancelled || data.contains("error"))refreshCount();
        emit changed();emit resultsChanged();
    });
}
LocalAI::~LocalAI() {
    if(job){job->cancelled=true;job->paused=false;}
    worker.start([this]{runner.reset();});
    worker.waitForDone();
}
void LocalAI::cancel(){if(job){job->cancelled=true;job->paused=false;}}
void LocalAI::pause(){if(job && !job->stop())job->paused=!job->paused.load();}
void LocalAI::editCaption(int i,const QString &text,double start,double end) {
    auto lines=transcript.value("segments").toList();
    if(i<0 || i>=lines.size() || !std::isfinite(start) || !std::isfinite(end))return;
    const double a=i?number(lines.at(i-1).toMap(),"end"):number(transcript,"from");
    const double b=i+1<lines.size()?number(lines.at(i+1).toMap(),"time"):number(transcript,"from")+number(transcript,"length");
    if(text.trimmed().isEmpty())lines.removeAt(i);
    else {
        start=std::clamp(start,a,std::max(a,b-.01));end=std::clamp(end,std::min(b,start+.01),b);
        lines[i]=Map{{"time",start},{"end",end},{"text",text.simplified().left(4096)}};
    }
    transcript["segments"]=lines;emit draftChanged();
}
bool LocalAI::saveCaptions(const QString &url,const QString &format) const {
    if(url.isEmpty())return false;
    auto path=asPath(url);
    auto text=captionText(transcript.value("segments").toList(),format);
    if(text.isEmpty())return false;
    if(QFileInfo(path).suffix().isEmpty())path+="."+format;
    return QFileInfo(path).suffix().compare(format,Qt::CaseInsensitive)==0 && writeBytes(path,text.toUtf8());
}
bool LocalAI::useCaptions() {
    const auto uid=str(transcript,"id");
    auto t=library.entry(uid);
    if(!isFile(t))return false;
    const auto body=captionText(transcript.value("segments").toList(),"vtt");
    if(body.isEmpty() || body.toUtf8().size()>2*1024*1024 || readLyrics(t,body).isEmpty())return false;
    return library.storeLyrics(uid,"Whisper.vtt",body);
}
namespace {
bool saveFeatures(const QString &url,const VocalPtr &voice,const NotePtr &notes,bool midi) {
    if(url.isEmpty() || (!voice && !notes))return false;
    auto path=asPath(url);
    const QString ext=notes && midi?"mid":"csv";
    if(QFileInfo(path).suffix().isEmpty())path+="."+ext;
    if(QFileInfo(path).suffix().compare(ext,Qt::CaseInsensitive)!=0)return false;
    return voice?voice->save(path):notes->save(path,midi);
}
}
bool LocalAI::exportVoice(const QString &url) const {return saveFeatures(url,f0,{},false);}
bool LocalAI::exportNotes(const QString &url,bool midi) const {return saveFeatures(url,{},noteEvents,midi);}
bool LocalAI::saveResult(const Map &data,const QString &path,const QString &format) {
    try {
        if(data.contains("speech")) {
            const auto body=captionText(data.value("speech").toMap().value("segments").toList(),format);
            return !body.isEmpty() && writeBytes(path,body.toUtf8());
        }
        return saveFeatures(path,data.value("voice").value<VocalPtr>(),data.value("notes").value<NotePtr>(),format=="mid");
    } catch(...) {return false;}
}
void LocalAI::saveAnalysis(const QString &url,const QString &kind,bool midi) {
    // Keep immutable references alive when the user starts another inference.
    const auto voice=kind=="voice"?f0:VocalPtr{};
    const auto notes=kind=="notes"?noteEvents:NotePtr{};
    auto *w=new QFutureWatcher<bool>(this);
    connect(w,&QFutureWatcherBase::finished,this,[this,w,url]{
        w->deleteLater();emit exportFinished(url,w->result());
    });
    w->setFuture(QtConcurrent::run([url,voice,notes,midi]{
        try {return saveFeatures(url,voice,notes,midi);}
        catch(...) {return false;}
    }));
}
void LocalAI::refreshCount() {
    if(job)return;
    const auto token=++countVersion;
    auto *w=new QFutureWatcher<std::array<int,3>>(this);
    connect(w,&QFutureWatcherBase::finished,this,[this,w,token]{
        w->deleteLater();
        if(token!=countVersion || job)return;
        const auto [total,indexed,mert]=w->result();
        status["mertCount"]=mert;status["indexed"]=indexed;status["total"]=total;emit changed();
    });
    w->setFuture(QtConcurrent::run(&worker,[catalog=library.snapshot(),file=root]() -> std::array<int,3> {
        const auto items=snapshot(catalog);
        std::array<int,3> counts{int(items.size()),0,0};
        if(QFileInfo::exists(file))for(bool music:{false,true})try {
            Index index(file,music);auto keys=index.keys();
            for(auto &song:items)if(keys.value(song.id)==song.stamp)++counts[music?2:1];
        } catch(...) {}
        return counts;
    }));
}
void LocalAI::publish(const Map &data) {
    {
        const bool music=flag(status,"mert");
        const auto operation=str(status,"operation");
        if(data.contains("results")) {
            ranked=data.value("results").toList();
            auto key=operation=="terms"?"terms":music?"mert":"clap";
            lastSearch[key]=Map{{"id",str(status,"id")},{"query",str(status,"query")},{"hits",ranked}};
        } else if(operation=="clearIndex" || operation=="index") {
            lastSearch.remove(music?"mert":"clap");
            if(!music)lastSearch.remove("terms");
        }
    }
    if(data.contains("stems"))stems=data;
    if(data.contains("hints"))labels=data["hints"].toMap();
    if(data.contains("speech")){transcript=data["speech"].toMap();emit draftChanged();}
    if(data.contains("voice"))f0=data.value("voice").value<VocalPtr>();
    if(data.contains("notes"))noteEvents=data.value("notes").value<NotePtr>();
}
List LocalAI::queued() const {
    List rows;
    for(const auto &item:waiting)rows.append(item.summary);
    return rows;
}
List LocalAI::recent() const {
    List rows;
    for(const auto &item:history)rows.append(item.summary);
    return rows;
}
Map LocalAI::evidence(const QString &id) const {
    if(id.isEmpty())return {};
    Map context{{"id",id}};
    List sources,events;
    if(str(labels,"id")==id && labels.contains("groups")) {
        List tags;
        int groupIndex=0;
        const QStringList names{"source","instrument","style","mood"};
        for(const auto &group:labels.value("groups").toList()) {
            const auto choices=group.toList();
            if(groupIndex==1)context["instruments"]=choices.mid(0,5);
            if(!choices.isEmpty()) {
                auto tag=choices.first().toMap();tag["group"]=names.value(groupIndex++);tags.append(tag);
            } else ++groupIndex;
        }
        context["tags"]=tags;sources.append("CLAP");
    }
    if(f0 && f0->id==id && !f0->points.empty()) {
        sources.append("RMVPE");
        // Up to 96 time slices. Preserve the highest-salience voiced point
        // inside each slice so a short vocal event is not averaged away.
        const int stride=std::max(10,int((f0->points.size()+95)/96));
        for(int i=0;i<int(f0->points.size());i+=stride) {
            const int end=std::min(i+stride,int(f0->points.size()));
            int best=-1;
            for(int j=i;j<end;++j)if(f0->points[j].hz>0 && (best<0 || f0->points[j].score>f0->points[best].score))best=j;
            if(best<0)continue;
            const auto p=f0->points[best];
            const auto at=f0->origin+best*.01;
            events.append(Map{{"kind","voice"},{"source","RMVPE"},{"from",std::max(at-.05,f0->origin)},
                {"to",std::min(at+.05,f0->origin+f0->length)},{"value",p.hz},{"score",p.score}});
        }
    }
    if(noteEvents && noteEvents->id==id && !noteEvents->events.empty()) {
        sources.append("Basic Pitch");
        const int stride=std::max(1,int((noteEvents->events.size()+95)/96));
        for(int i=0;i<int(noteEvents->events.size());i+=stride) {
            auto note=noteEvents->at(i);
            events.append(Map{{"kind","notes"},{"source","Basic Pitch"},{"from",note["start"]},{"to",note["end"]},
                {"value",note["hz"]},{"score",note["score"]}});
        }
    }
    if(str(transcript,"id")==id) {
        sources.append("Whisper");
        auto segments=transcript.value("segments").toList();
        const int stride=std::max(1,int((segments.size()+95)/96));
        for(int i=0;i<int(segments.size());i+=stride) {
            const auto row=segments[i].toMap();
            events.append(Map{{"kind","speech"},{"source","Whisper"},{"from",row.value("time")},{"to",row.value("end")},
                {"value",number(row,"end")-number(row,"time")}});
        }
    }
    context["events"]=events;context["sources"]=sources;
    return context;
}
Map LocalAI::result(const QString &ticket,const QString &operation) const {
    for(const auto &item:history) {
        if(str(item.summary,"operation")!=operation || (!ticket.isEmpty() && str(item.summary,"ticket")!=ticket))continue;
        if(!flag(item.summary,"cancelled") && !item.summary.contains("error"))
            return {{"summary",item.summary},{"data",item.parameters}};
        if(!ticket.isEmpty())return {};
    }
    return {};
}
void LocalAI::remember(Map summary,Map data) {
    summary["active"]=false;summary["busy"]=false;summary["queued"]=false;summary["paused"]=false;
    summary["type"]="ai";
    history.prepend(Request{summary,std::move(data)});
    while(history.size()>10)history.removeLast();
    emit completed(summary);emit queueChanged();
}
bool LocalAI::recall(const QString &ticket) {
    if(job)return false;
    for(const auto &item:std::as_const(history))if(str(item.summary,"ticket")==ticket) {
        if(flag(item.summary,"cancelled") || item.summary.contains("error"))return false;
        auto current=status;
        status=item.summary;
        for(auto key:{"total","indexed","mertCount"})status[key]=current.value(key);
        publish(item.parameters);emit changed();emit resultsChanged();return true;
    }
    return false;
}
bool LocalAI::manage(const QString &ticket,const QString &action) {
    if(ticket.isEmpty())return false;
    if(job && str(status,"ticket")==ticket) {
        if(action=="cancel")cancel();
        else if(action=="pause" || action=="resume") {
            if(job->stop())return false;
            job->paused=action=="pause";status["paused"]=job->paused.load();emit changed();
        } else return false;
        return true;
    }
    for(int i=0;i<waiting.size();++i)if(str(waiting.at(i).summary,"ticket")==ticket) {
        if(action=="cancel") {
            auto summary=waiting.takeAt(i).summary;
            summary["cancelled"]=true;remember(summary,{});
        } else if(action=="pause" || action=="resume")waiting[i].summary["paused"]=action=="pause";
        else if(action=="prioritize") {
            auto item=waiting.takeAt(i);item.summary["priority"]=2;waiting.prepend(item);
        } else return false;
        emit queueChanged();dispatch();return true;
    }
    return false;
}
Map LocalAI::run(const QString &operation,const Map &options) {
    auto reject=[&](QString reason){emit rejected(reason);return Map{{"error",reason}};};
    if(!QStringList{"terms","similar","index","separate","notes","voice","speech","tags","clearIndex"}.contains(operation))return reject("AI · unknown operation");
    if(waiting.size()>=24)return reject("AI · queue full (24)");
    if((job || !waiting.isEmpty()) && !flag(options,"queue",true))return reject("AI · worker busy");
    const auto target=str(options,"id"),query=str(options,"query").trimmed();
    auto track=library.entry(target);
    if(operation=="terms" && query.isEmpty())return reject("AI · missing text query");
    if(operation!="terms" && operation!="index" && operation!="clearIndex" && (!isFile(track) || flag(track,"missing")))
        return reject("AI · missing local track");
    if(operation=="separate" && !QFileInfo(asPath(str(options,"folder"))).isDir())return reject("AI · choose an output folder");
    const auto ticket=newId();
    Map overview{{"type","ai"},{"ticket",ticket},{"operation",operation},{"id",target},{"title",str(track,"title")},
        {"query",query},{"priority",std::clamp(integer(options,"priority",operation=="index"?0:1),0,2)},
        {"queued",true},{"paused",false},{"progress",0},{"active",true},{"compute",integer(options,"compute")},
        {"roformer",flag(options,"roformer")},{"mert",flag(options,"mert")}};
    int at=0;
    while(at<waiting.size() && integer(waiting.at(at).summary,"priority")>=integer(overview,"priority"))++at;
    waiting.insert(at,Request{overview,options});
    emit queueChanged();
    dispatch();
    if(str(status,"ticket")==ticket)return status;
    return overview;
}
void LocalAI::dispatch() {
    if(job)return;
    qsizetype next=0;
    while(next<waiting.size() && flag(waiting.at(next).summary,"paused"))++next;
    if(next==waiting.size())return;
    auto request=waiting.takeAt(next);
    const auto operation=str(request.summary,"operation");
    const auto options=request.parameters;
    const auto query=str(options,"query").trimmed();
    auto target=str(options,"id");
    auto track=library.entry(target);
    const bool single=operation=="separate" || operation=="notes" || operation=="voice" || operation=="speech" || operation=="tags";
    const bool music=!single && operation!="terms" && flag(options,"mert");
    if(single)setDsdOptions(track,options);
    if((single || operation=="similar") && (!isFile(track) || flag(track,"missing"))) {
        request.summary["error"]="AI · source no longer available";
        remember(request.summary,{});
        QTimer::singleShot(0,this,&LocalAI::dispatch);
        return;
    }

    ++countVersion;
    auto catalog=single?QMap<QString,Map>{}:library.snapshot();
    const int compute=std::clamp(integer(options,"compute"),0,3);
    if(operation=="tags")labels.clear();
    if(operation=="voice")f0.reset();
    if(operation=="notes")noteEvents.reset();
    if(operation=="separate")stems.clear();
    if(operation=="terms" || operation=="similar" || operation=="clearIndex")ranked.clear();
    emit resultsChanged();
    job=std::make_shared<Job>();timer.start();idle.stop();
    const auto saved=status;
    status=request.summary;
    status["busy"]=true;status["active"]=true;status["queued"]=false;status["mert"]=music;
    for(auto key:{"total","indexed","mertCount"})status[key]=saved.value(key,0);
    if(!single)status["total"]=int(catalog.size());
    emit queueChanged();
    emit changed();
    watcher.setFuture(QtConcurrent::run(&worker,[this,work=job,operation,catalog=std::move(catalog),options,target,track,compute,query,music]() {
        QElapsedTimer clock;clock.start();
        Map result;
        try {
            if(operation=="clearIndex") {
                Index index(root,music);index.clear();
                return Map{{music?"mertCount":"indexed",0},{"total",int(snapshot(catalog).size())},{"ms",clock.elapsed()}};
            }
            if(!runner || compute!=pref) {
                runner.reset();runner=std::make_unique<Inference>(compute);pref=compute;
            }
            runner->prepare(operation,operation=="separate"?flag(options,"roformer"):music,options,work);
            if(operation=="tags") {
                auto hints=runner->hints(track,work);
                if(!hints.isEmpty()){result["audioBackend"]=hints.take("audioBackend");result["hints"]=hints;}
            } else if(operation=="speech") {
                auto transcript=runner->speech(track,options,work);
                if(!transcript.isEmpty())result["speech"]=transcript;
            } else if(operation=="voice") {
                if(auto pitch=runner->voice(track,options,work))result["voice"]=QVariant::fromValue(pitch);
            } else if(operation=="notes") {
                if(auto events=runner->notes(track,options,work))result["notes"]=QVariant::fromValue(events);
            } else if(operation=="separate") {
                const auto dest=asPath(str(options,"folder"));
                result=runner->separate(track,dest,flag(options,"four"),flag(options,"roformer"),bounded(options,"from",0.,0.,number(track,"duration")),
                                        bounded(options,"length",0.,0.,number(track,"duration")),work);
                result["id"]=target;
            } else {
                auto items=snapshot(catalog);
                const bool cachedOnly=flag(options,"indexedOnly") && operation!="index";
                Index index(root,music);
                auto known=index.keys();QSet<QString> valid;
                int errors=0,processed=0;QString first;
                for(const auto &song:items) {
                    if(work->checkpoint())break;
                    if(known.value(song.id)==song.stamp)valid.insert(song.id);
                    else if(!cachedOnly || (operation=="similar" && song.id==target)) {
                        Samples audio;
                        try {audio=music?runner->music(song.track,work):runner->embed(song.track,work);}
                        catch(const std::exception &error) {
                            if(first.isEmpty())first=QString::fromUtf8(error.what()).left(320);
                            ++errors;
                            if(errors>=3 && !processed && first.contains(".onnx",Qt::CaseInsensitive))throw;
                        }
                        if(work->stop())break;
                        if(!audio.empty()) {
                            index.put(song,audio);
                            valid.insert(song.id);++processed;
                            result["audioBackend"]=runner->backend();
                        }
                    }
                    work->percent=int(96.*(++work->finishedItems)/std::max<size_t>(1,items.size()));
                }
                result[music?"mertCount":"indexed"]=valid.size();result["skipped"]=errors;result["processed"]=processed;result["total"]=int(items.size());
                if(errors)result["detail"]=first;
                if(!work->stop() && valid.isEmpty() && errors)throw std::runtime_error(first.toStdString());
                if(!work->stop() && !valid.isEmpty() && operation!="index") {
                    Samples e;
                    if(operation=="terms") {
                        e=runner->text(query);
                        result["textBackend"]=runner->backend();
                    } else if(valid.contains(target))e=index.get(target);
                    else throw std::runtime_error("AI · source unavailable");
                    result["results"]=index.search(e,operation=="similar"?target:QString{},valid,work);
                }
            }
            if(!runner->fallback().isEmpty())result["fallback"]=runner->fallback();
            result["backend"]=runner->backend();
            result["resources"]=runner->resources();
        } catch(const std::exception &e) {result["error"]=QString::fromUtf8(e.what()).left(700);}
        catch(...) {result["error"]="ONNX Runtime";}
        result["ms"]=clock.elapsed();
        return result;
    }));
}
}

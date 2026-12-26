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
        for(auto k:{"error","backend","fallback","ms","indexed","mertCount","total","skipped","detail","processed","audioBackend","textBackend"})
            if(data.contains(k))status[k]=data[k];
        if(!cancelled && !data.contains("error")) {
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
        if(!cancelled && data.contains("hints"))labels=data["hints"].toMap();
        if(!cancelled && data.contains("speech")){transcript=data["speech"].toMap();emit draftChanged();}
        if(!cancelled && data.contains("voice"))f0=data.value("voice").value<VocalPtr>();
        if(!cancelled && data.contains("notes"))noteEvents=data.value("notes").value<NotePtr>();
        if(cancelled || data.contains("error"))refreshCount();
        emit changed();emit resultsChanged();
    });
}
LocalAI::~LocalAI() {
    if(job)job->cancelled=true;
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
void LocalAI::run(const QString &operation,const Map &options) {
    if(job || !QStringList{"terms","similar","index","separate","notes","voice","speech","tags","clearIndex"}.contains(operation))return;
    const auto query=str(options,"query").trimmed();
    auto target=str(options,"id");
    auto track=library.entry(target);
    const bool single=operation=="separate" || operation=="notes" || operation=="voice" || operation=="speech" || operation=="tags";
    const bool music=!single && operation!="terms" && flag(options,"mert");
    if(single)setDsdOptions(track,options);
    if(operation=="terms" && query.isEmpty())return;
    if((single || operation=="similar") && (!isFile(track) || flag(track,"missing"))) {
        status["error"]="AI · missing local track";emit changed();return;
    }
    ++countVersion;
    auto catalog=single?QMap<QString,Map>{}:library.snapshot();
    const int compute=std::clamp(integer(options,"compute"),0,2);
    if(operation=="tags")labels.clear();
    if(operation=="voice")f0.reset();
    if(operation=="notes")noteEvents.reset();
    if(operation=="separate")stems.clear();
    if(operation=="terms" || operation=="similar" || operation=="clearIndex")ranked.clear();
    emit resultsChanged();
    job=std::make_shared<Job>();timer.start();idle.stop();
    auto saved=status;status={{"busy",true},{"operation",operation},{"progress",0},{"indexed",saved.value("indexed",0)},
        {"mert",music},{"mertCount",saved.value("mertCount",0)},{"total",saved.value("total",int(catalog.size()))},{"id",target},{"title",str(track,"title")},{"query",query}};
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
            runner->prepare(operation,operation=="separate"?flag(options,"roformer"):music);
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
        } catch(const std::exception &e) {result["error"]=QString::fromUtf8(e.what()).left(700);}
        catch(...) {result["error"]="ONNX Runtime";}
        result["ms"]=clock.elapsed();
        return result;
    }));
}
}

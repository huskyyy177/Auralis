#include "Catalog.h"
#include <QtConcurrent>
#include <QSqlQuery>
#include <QSqlError>
#include <numeric>

namespace audio {
namespace {
int tagNumber(const Map &track,const char *field,int fallback) {
    bool ok=false;
    const auto part=str(track,field).section('/',0,0).trimmed().toInt(&ok);
    return ok && part>0 && part<1000000?part:fallback;
}
qint64 albumPosition(const Map &track) {
    return qint64(tagNumber(track,"disc",1))*1000000+tagNumber(track,"track",999999);
}
QString albumArtist(const Map &track) {
    auto name=str(track,"album_artist").trimmed();
    return name.isEmpty()?str(track,"artist").trimmed():name;
}
bool sameRelease(const Map &track,const Map &anchor) {
    if(!isFile(track) || str(track,"album").trimmed().compare(str(anchor,"album").trimmed(),Qt::CaseInsensitive))return false;
    const auto release=str(anchor,"mbAlbum"),other=str(track,"mbAlbum");
    if(!release.isEmpty() && !other.isEmpty())return release.compare(other,Qt::CaseInsensitive)==0;
    const auto artist=albumArtist(anchor),candidate=albumArtist(track);
    if(!artist.isEmpty() && !candidate.isEmpty())return artist.compare(candidate,Qt::CaseInsensitive)==0;
    return str(track,"folder").compare(str(anchor,"folder"),Qt::CaseInsensitive)==0;
}
QString prettyKey(const Map &t) {
    static const QRegularExpression punct(R"([^\p{L}\p{N}]+)");
    return str(t,"title").toCaseFolded().remove(punct)+"|"+QString::number(qRound(number(t,"duration")));
}
double featureDistance(const Map &a,const Map &b) {
    if(a.isEmpty() || b.isEmpty()) return 1.e9;
    const auto x=a.value("mfcc").toList(),y=b.value("mfcc").toList();
    if(x.size()!=y.size() || x.isEmpty()) return 1.e9;
    double sum=0.;
    for(int i=1;i<x.size();++i) sum+=std::pow(x[i].toDouble()-y[i].toDouble(),2)/x.size();
    return std::sqrt(sum)+std::abs(number(a,"bpm")-number(b,"bpm"))*.04+
        std::abs(number(a,"crest")-number(b,"crest"))*.12;
}
void mergeCompanions(Map &track,const Map &companions) {
    for(auto k:{"sidecar","sidecarVersion","art","artVersion"})track.remove(k);
    track.insert(companions);
    if(!track.contains("art") && integer(track,"artIndex")<0)track["artIndex"]=0;
}
bool sameCompanions(const Map &a,const Map &b) {
    return a.value("sidecar")==b.value("sidecar") && a.value("sidecarVersion")==b.value("sidecarVersion") &&
           a.value("art")==b.value("art") && a.value("artVersion")==b.value("artVersion");
}
struct Batch {List items;QStringList roots,dirs,errors,missing;};
struct QueryToken {QString key,op,raw;double value;};
}
Catalog::Catalog(const QString &directory,QObject *parent):QAbstractListModel(parent) {
    db=QSqlDatabase::addDatabase("QSQLITE","AuralisCatalog");
    db.setDatabaseName(directory+"/library.sqlite3");
    if(!db.open()) {dbError=db.lastError().text();return;}
    QSqlQuery s(db);
    s.exec("PRAGMA journal_mode=WAL");s.exec("PRAGMA synchronous=NORMAL");s.exec("PRAGMA busy_timeout=4000");
    s.exec("CREATE TABLE IF NOT EXISTS media(id TEXT PRIMARY KEY, source TEXT UNIQUE, data BLOB NOT NULL)");
    s.exec("CREATE TABLE IF NOT EXISTS appstate(id INTEGER PRIMARY KEY, data BLOB NOT NULL)");
    s.exec("CREATE TABLE IF NOT EXISTS song_lyrics(id TEXT PRIMARY KEY, body TEXT NOT NULL)");
    s.exec("CREATE TABLE IF NOT EXISTS watched(path TEXT PRIMARY KEY)");
    s.exec("CREATE TABLE IF NOT EXISTS searches(name TEXT PRIMARY KEY, data BLOB NOT NULL)");
    if(s.exec("SELECT name,data FROM searches"))while(s.next())savedSearches.insert(s.value(0).toString(),fromJson(s.value(1).toByteArray()));
    fts=s.exec("CREATE VIRTUAL TABLE IF NOT EXISTS search USING fts5(uid UNINDEXED, body, tokenize='trigram')");
    QStringList migrate;
    if(s.exec("SELECT id,source,data FROM media ORDER BY rowid")) while(s.next()) {
        auto id=s.value(0).toString();
        auto t=fromJson(s.value(2).toByteArray());
        if(t.isEmpty()) continue;
        if(upgradeMetrics(t))migrate.append(id);
        records[id]=t;sourceIndex[s.value(1).toString()]=id;ids.append(id);
    }
    // FTS uses media.rowid, including for replacement. Updating one song
    // should never require a scan of all unindexed uid values in the FTS table.
    bool firstSchema=fts && s.exec("PRAGMA user_version") && s.next() && s.value(0).toInt()==0;
    s.finish();
    if(firstSchema && db.transaction()) {
        bool ok=s.exec("DELETE FROM search");
        s.prepare("INSERT INTO search(rowid,uid,body) SELECT rowid,id,? FROM media WHERE id=?");
        for(const auto &id:std::as_const(ids)) {
            if(!ok)break;
            s.bindValue(0,searchable(records.value(id)));s.bindValue(1,id);
            ok=s.exec();
        }
        if(ok && s.exec("PRAGMA user_version=1"))db.commit();
        else {db.rollback();fts=false;}
    }
    writeTrack=std::make_unique<QSqlQuery>(db);
    if(!writeTrack->prepare("INSERT INTO media(id,source,data) VALUES(?,?,?) ON CONFLICT(id) DO UPDATE SET source=excluded.source,data=excluded.data"))
        dbError=writeTrack->lastError().text();
    if(fts) {
        writeSearch=std::make_unique<QSqlQuery>(db);
        if(!writeSearch->prepare("INSERT OR REPLACE INTO search(rowid,uid,body) SELECT rowid,id,? FROM media WHERE id=?"))
            fts=false;
    }
    if(!migrate.isEmpty() && db.transaction()) {
        bool ok=true;
        for(const auto &uid:migrate)if(!save(uid)){ok=false;break;}
        if(!ok || !db.commit())db.rollback();
    }
    if(s.exec("SELECT path FROM watched")) while(s.next()) folders.append(s.value(0).toString());
    sortTimer.setSingleShot(true);sortTimer.setInterval(300);
    connect(&sortTimer,&QTimer::timeout,this,&Catalog::rebuild);
    refresh.setSingleShot(true);refresh.setInterval(1250);
    connect(&watcher,&QFileSystemWatcher::directoryChanged,this,[this]{if(watching)refresh.start();});
    connect(&watcher,&QFileSystemWatcher::fileChanged,this,[this]{if(watching)refresh.start();});
    connect(&refresh,&QTimer::timeout,this,&Catalog::rescans);
    rebuild();
}
Catalog::~Catalog() {
    cancelScan();
    writeSearch.reset();writeTrack.reset();
    auto name=db.connectionName(); db.close(); db=QSqlDatabase();QSqlDatabase::removeDatabase(name);
}
QString Catalog::identity(const Map &t) {
    if(isTone(t) || str(t,"type")=="capture") return str(t,"id");
    QString p=str(t,"path");
    if(isFile(t)) p=QDir::cleanPath(p).toCaseFolded();
    if(integer(t,"sacdTrack"))p+=QString("|SACD%1/%2").arg(integer(t,"sacdArea")).arg(integer(t,"sacdTrack"));
    if(flag(t,"cue")) p+="|"+QString::number(number(t,"offset"),'f',6);
    return p;
}
QVariant Catalog::data(const QModelIndex &idx,int role) const {
    if(!idx.isValid() || idx.row()<0 || idx.row()>=filtered.size()) return {};
    const auto &id=filtered.at(idx.row());
    if(role==Qt::UserRole+1) return records.value(id);
    if(role==Qt::DisplayRole) return str(records.value(id),"title");
    return {};
}
QHash<int,QByteArray> Catalog::roleNames() const {return {{Qt::UserRole+1,"entry"}};}
Map Catalog::get(int row) const {return row<0 || row>=filtered.size()?Map{}:records.value(filtered.at(row));}
Map Catalog::entry(const QString &id) const {return records.value(id);}
int Catalog::indexOf(const QString &id) const {return int(filtered.indexOf(id));}
QStringList Catalog::inView(QStringList selection) const {
    if(selection.size()<=4) {
        selection.removeIf([this](const QString &id){return !filtered.contains(id);});
    } else {
        const QSet<QString> shown(filtered.cbegin(),filtered.cend());
        selection.removeIf([&](const QString &id){return !shown.contains(id);});
    }
    return selection;
}
QStringList Catalog::range(const QString &first,const QString &last) const {
    int a=indexOf(first),b=indexOf(last);
    if(a<0 || b<0)return {last};
    if(a>b)std::swap(a,b);
    return filtered.mid(a,b-a+1);
}
List Catalog::tree(const QStringList &folded) const {
    // A compressed directory trie keeps e.g. C:/Users/.../Music on one
    // row when the parent folders have no media or other children.
    struct Branch {QString name,path;QMap<QString,int> children;bool media=false;};
    QVector<Branch> nodes(1);
    for(const QString &path:groups) {
        if(path.isEmpty())continue;
        QString full=path.startsWith("//")?"//":"";
        int root=0;
        for(const auto &part:path.split('/',Qt::SkipEmptyParts)) {
            if(!full.isEmpty() && !full.endsWith('/'))full+='/';
            full+=part;
            auto key=part.toCaseFolded();
            int parent=root;
            root=nodes.at(parent).children.value(key,-1);
            if(root<0) {
                root=int(nodes.size());
                nodes[parent].children.insert(key,root);
                nodes.append(Branch{part,full});
            }
        }
        nodes[root].media=true;
    }
    List out;
    QSet<QString> closed(folded.cbegin(),folded.cend());
    std::function<void(int,int)> add=[&](int i,int depth) {
        for(auto child:nodes.at(i).children) {
            int current=child;
            while(!nodes.at(current).media && nodes.at(current).children.size()==1)
                current=nodes.at(current).children.first();
            const auto &entry=nodes.at(current);
            bool open=!closed.contains(entry.path);
            out.append(Map{{"name",entry.name},{"path",entry.path},{"depth",depth},{"open",open},{"children",!entry.children.isEmpty()}});
            if(open && !entry.children.isEmpty() && depth<192)add(current,depth+1);
        }
    };
    add(0,0);
    return out;
}
void Catalog::setArtwork(const QStringList &selection,int index,const QString &external) {
    auto path=external.isEmpty()?QString():QFileInfo(asPath(external)).canonicalFilePath();
    if(!external.isEmpty() && (!QFileInfo(path).isFile() ||
        !QStringList{"jpg","jpeg","png","bmp","webp"}.contains(QFileInfo(path).suffix().toLower()))) {
        emit warning("JPEG / PNG / BMP / WebP");return;
    }
    db.transaction();
    QStringList changed;
    for(const auto &uid:selection) {
        auto i=records.find(uid);
        if(i==records.end() || !isFile(i.value()))continue;
        auto &track=i.value();
        track["artIndex"]=std::clamp(index,-1,std::max(0,integer(track,"pictures")-1));
        track["customArt"]=path;
        track["artRev"]=QDateTime::currentMSecsSinceEpoch();
        save(uid);changed.append(uid);
    }
    db.commit();
    if(smart==11 && !changed.isEmpty())rebuild();
    else if(!filtered.isEmpty())emit dataChanged(this->index(0),this->index(count()-1));
    if(!changed.isEmpty())emit reloaded();
}
QString Catalog::searchable(const Map &t) const {
    QStringList parts;
    for(auto key:{"title","artist","album","album_artist","date","composer","publisher","genre","format","codec","path","comment","conductor","lyricist","arranger","performer","encoder","tagKey","mood","isrc","catalogNumber","grouping","work","language","producer"})
        parts.append(str(t,key));
    return parts.join(' ').toCaseFolded();
}
bool Catalog::save(const QString &id,bool text) {
    const auto t=records.value(id);
    if(t.isEmpty() || !writeTrack)return false;
    // These are bound to the catalog's SQLite connection and run on its
    // owner thread. Reuse the statements across import slices and stats.
    auto &s=*writeTrack;
    s.bindValue(0,id);s.bindValue(1,identity(t));s.bindValue(2,serial(t).toUtf8());
    if(!s.exec()) {dbError=s.lastError().text();return false;}
    s.finish();
    if(fts && text) {
        auto &index=*writeSearch;
        index.bindValue(0,searchable(t));index.bindValue(1,id);
        if(!index.exec()) {dbError=index.lastError().text();fts=false;}
        index.finish();
    }
    return true;
}
QString Catalog::insertOrUpdate(Map t,bool overwrite) {
    auto key=identity(t);
    QString id=sourceIndex.value(key);
    const auto old=records.value(id);
    if(id.isEmpty()) {
        id=str(t,"id"); if(id.isEmpty() || records.contains(id)) id=newId();
        sourceIndex[key]=id; t["id"]=id;
        t["added"]=QDateTime::currentMSecsSinceEpoch()+ids.size()%1000;
        ids.append(id);
    } else {
        const bool sameFile=old.value("stamp")==t.value("stamp") && old.value("bytes")==t.value("bytes");
        if(!overwrite && sameFile && !flag(old,"missing") && integer(old,"metadataSchema")>=integer(t,"metadataSchema")
           && sameCompanions(old,t))return id;
        t["id"]=id;
        for(auto key:{"added","rating","liked","plays","listened","lastPlay","markers","artIndex","customArt","artRev","lyricName","lyricRev","lyricOffset"})
            if(old.contains(key)) t[key]=old.value(key);
        if(sameFile && number(old,"duration")==number(t,"duration") && old.contains("metrics")) t["metrics"]=old.value("metrics");
    }
    records[id]=t;
    if(save(id,true))return id;
    if(old.isEmpty()) {ids.removeLast();sourceIndex.remove(key);records.remove(id);}
    else records[id]=old;
    return {};
}
bool Catalog::referencedByCue(const QString &path) const {
    auto prefix=QDir::cleanPath(path).toCaseFolded()+"|";
    auto it=sourceIndex.lowerBound(prefix);
    return it!=sourceIndex.cend() && it.key().startsWith(prefix);
}
void Catalog::acceptFiles(const List &rows,bool copying) {
    if(rows.isEmpty())return;
    db.transaction();
    for(const auto &entry:rows) {
        auto row=entry.toMap();
        auto uid=str(row,"id"),path=str(row,"target");
        auto t=records.value(uid);
        if(t.isEmpty())continue;
        const auto old=identity(t);
        if(str(t,"title")==QFileInfo(str(t,"path")).completeBaseName())t["title"]=QFileInfo(path).completeBaseName();
        t["path"]=path;t["folder"]=QFileInfo(path).absolutePath();
        t["stamp"]=row["stamp"];t["bytes"]=row["bytes"];t.remove("missing");
        mergeCompanions(t,row.value("companions").toMap());
        if(copying) {
            t["id"]=newId();
            for(auto k:{"lastPlay","plays","listened","added"})t.remove(k);
            const auto copy=insertOrUpdate(t);
            if(!copy.isEmpty() && !str(t,"lyricName").isEmpty()) {
                QSqlQuery q(db);
                q.prepare("INSERT INTO song_lyrics(id,body) SELECT ?,body FROM song_lyrics WHERE id=?");
                q.addBindValue(copy);q.addBindValue(uid);
                if(!q.exec() || q.numRowsAffected()!=1) {
                    for(auto k:{"lyricName","lyricRev","lyricOffset"})records[copy].remove(k);
                    save(copy);
                }
            }
        } else {
            sourceIndex.remove(old);sourceIndex.insert(identity(t),uid);
            records[uid]=t;
            save(uid,true);
        }
    }
    if(!db.commit())dbError=db.lastError().text();
    if(!dbError.isEmpty())emit warning(dbError);
    rebuild();
    if(watching)watch();
    emit metricsStored();
}
void Catalog::commitChanges(){rebuild();}
Map Catalog::album(const QString &id) const {
    const auto anchor=records.value(id);
    if(str(anchor,"album").trimmed().isEmpty())return {};
    struct Row {QString id,file; qint64 position;};
    std::vector<Row> rows;
    double duration=0;
    QSet<int> discs;
    for(auto it=records.cbegin();it!=records.cend();++it) {
        const auto &track=it.value();
        if(!sameRelease(track,anchor))continue;
        rows.push_back({it.key(),str(track,"path"),albumPosition(track)});
        duration+=std::max(0.,number(track,"duration"));
        discs.insert(tagNumber(track,"disc",1));
    }
    QCollator collator;collator.setNumericMode(true);collator.setCaseSensitivity(Qt::CaseInsensitive);
    std::stable_sort(rows.begin(),rows.end(),[&](const auto &a,const auto &b) {
        return a.position!=b.position?a.position<b.position:collator.compare(a.file,b.file)<0;
    });
    QStringList songs;songs.reserve(rows.size());
    for(auto &row:rows)songs.append(std::move(row.id));
    return {{"ids",songs},{"name",str(anchor,"album")},{"artist",albumArtist(anchor)},
            {"duration",duration},{"discs",discs.size()},{"year",str(anchor,"date").left(4)}};
}
void Catalog::filter(const QString &text,const QString &field,const QString &value,int smartIndex,const QString &sort,bool desc) {
    if(search==text.trimmed() && groupKey==field && groupValue==value && smart==smartIndex &&
       sortBy==sort && descending==desc && similarId.isEmpty())return;
    search=text.trimmed();groupKey=field;groupValue=value;smart=smartIndex;sortBy=sort;descending=desc;similarId.clear();
    rebuild();
}
bool Catalog::saveSearch(const QString &label,const Map &filters) {
    auto name=label.trimmed().left(120);
    if(name.isEmpty() || filters.isEmpty())return false;
    QSqlQuery q(db);
    q.prepare("INSERT INTO searches(name,data) VALUES(?,?) ON CONFLICT(name) DO UPDATE SET data=excluded.data");
    q.addBindValue(name);q.addBindValue(serial(filters).toUtf8());
    if(!q.exec()) {emit warning(q.lastError().text());return false;}
    savedSearches.insert(name,filters);emit searchesChanged();return true;
}
void Catalog::removeSearch(const QString &label) {
    QSqlQuery q(db);
    q.prepare("DELETE FROM searches WHERE name=?");q.addBindValue(label);
    if(!q.exec()) {emit warning(q.lastError().text());return;}
    savedSearches.remove(label);emit searchesChanged();
}
void Catalog::findSimilar(const QString &id) {similarId=id;rebuild();}
void Catalog::rebuild() {
    sortTimer.stop();
    beginResetModel(); filtered.clear();groups.clear();
    QSet<QString> unique,hit;
    QMap<QString,int> repeated;
    if(smart==7) for(const auto &id:ids) ++repeated[prettyKey(records.value(id))];
    const auto parts=search.toCaseFolded().split(' ',Qt::SkipEmptyParts);
    static const QRegularExpression spec(R"(^(bpm|dr|drmeter|rpr|rmspercentilerange|plr|psr|lufs|peak|truepeak|rating|hz|rate|kbps|channels|bits|clips|plays|year|duration|crest|lra)(>=|<=|=|>|<)(-?\d+(?:\.\d+)?)$)");
    QVector<QueryToken> checks;
    QStringList words;
    for(const auto &part:parts) {
        const auto m=spec.match(part);
        if(m.hasMatch()) checks.append({m.captured(1),m.captured(2),part,m.captured(3).toDouble()});
        else words.append(part);
    }
    bool narrowed=false;
    if(fts && !words.isEmpty() && words.first().size()>=3 && !words.first().contains(':') && !words.first().startsWith('~')) {
        QSqlQuery query(db);
        query.prepare("SELECT uid FROM search WHERE search MATCH ?");
        query.addBindValue("\""+QString(words.first()).replace("\"","\"\"")+"\"");
        if(query.exec()) {narrowed=true;while(query.next()) hit.insert(query.value(0).toString());}
    }
    const auto anchor=records.value(similarId).value("metrics").toMap();
    struct SortEntry {QString id,label;double value;};
    std::vector<SortEntry> sorted;sorted.reserve(narrowed?hit.size():ids.size());
    const bool discOrder=similarId.isEmpty() && sortBy=="discOrder";
    const bool asText=similarId.isEmpty() && QStringList{"title","artist","album","date","format","folder","genre","composer","path"}.contains(sortBy);
    const bool reverse=similarId.isEmpty() && descending;
    const bool needsBody=std::any_of(words.cbegin(),words.cend(),[](const auto &w){return !w.contains(':');});
    static const QStringList lossless{"FLAC","ALAC","WAV","AIF","APE","AIFF","WV","DSF","DFF"};
    for(const auto &id:ids) {
        const auto &t=records.constFind(id).value();
        const auto metrics=t.value("metrics").toMap();
        if(!groupKey.isEmpty()) {
            auto label=str(t,groupKey);
            if(groupKey=="date") label=label.left(4);
            if(!label.isEmpty()) unique.insert(label);
            if(!groupValue.isEmpty() && label!=groupValue &&
               !(groupKey=="folder" && (label.compare(groupValue,Qt::CaseInsensitive)==0 || label.startsWith(groupValue+"/",Qt::CaseInsensitive)))) continue;
        }
        if(narrowed && !hit.contains(id)) continue;
        if(smart==1 && integer(t,"rating")<4) continue;
        if(smart==2 && !lossless.contains(str(t,"format")) && str(t,"codec")!="ALAC") continue;
        if(smart==3 && integer(t,"rate")<=48000 && integer(t,"bits")<=16) continue;
        if(smart==4 && number(metrics,"rmsPercentileRange")<=12) continue;
        if(smart==5 && !number(metrics,"clips")) continue;
        if(smart==6 && !flag(metrics,"suspectLossy") && !flag(metrics,"suspectUpsample")) continue;
        if(smart==7 && repeated.value(prettyKey(t))<2) continue;
        if(smart==8 && metrics.isEmpty()) continue;
        if(smart==9 && !flag(t,"missing")) continue;
        if(smart==10 && integer(t,"plays")==0) continue;
        if(smart>=11 && !isFile(t))continue;
        if(smart==11 && (integer(t,"pictures")>0 || !str(t,"art").isEmpty() || !str(t,"customArt").isEmpty()))continue;
        if(smart==12 && (!str(t,"lyricName").isEmpty() || !str(t,"sidecar").isEmpty() || !str(t,"lyrics").isEmpty()))continue;
        if(smart==13 && str(t,"lyricName").isEmpty())continue;
        if(smart==14 && integer(t,"pictures")==0)continue;
        if(smart==15 && !flag(t,"liked"))continue;
        bool ok=true;
        for(const auto &check:checks) {
            auto k=check.key;
            if(k=="hz") k="rate";else if(k=="truepeak") k="truePeak";
            else if(k=="rpr" || k=="dr" || k=="rmspercentilerange")k="rmsPercentileRange";
            else if(k=="drmeter")k="drMeter";
            if(k!="year" && !t.contains(k) && !metrics.contains(k)) {ok=false;break;}
            double x=k=="year"?str(t,"date").left(4).toInt():number(t,k,number(metrics,k));
            auto op=check.op;double v=check.value;
            if(!(op=="<"?x<v:op==">"?x>v:op=="<="?x<=v:op==">="?x>=v:std::abs(x-v)<.0005)) {ok=false;break;}
        }
        if(!ok) continue;
        const auto text=needsBody?searchable(t):QString();
        for(const auto &w:words) {
            if(w.startsWith('~')) {
                int p=0;
                for(auto c:w.mid(1)) {p=int(text.indexOf(c,p));if(p<0){ok=false;break;}++p;}
            } else if(w.contains(':')) {
                QString key=w.section(':',0,0),v=w.section(':',1);
                ok=str(t,key,str(metrics,key)).contains(v,Qt::CaseInsensitive);
            } else ok=text.contains(w);
            if(!ok) break;
        }
        if(!ok) continue;
        if(!similarId.isEmpty()) {
            if(id==similarId || metrics.isEmpty() || anchor.isEmpty()) continue;
            sorted.push_back({id,{},featureDistance(anchor,metrics)});
        } else if(discOrder)sorted.push_back({id,str(t,"path"),double(albumPosition(t))});
        else if(asText)sorted.push_back({id,str(t,sortBy),0.});
        else sorted.push_back({id,{},t.contains(sortBy)?number(t,sortBy):number(metrics,sortBy,-1.e8)});
    }
    groups=unique.values(); groups.sort(Qt::CaseInsensitive);
    QCollator order;order.setNumericMode(true);order.setCaseSensitivity(Qt::CaseInsensitive);
    // Extracting QVariant fields during a comparison multiplied lookup costs
    // by log2(N) for every filter and sort. Decorate each accepted row once.
    std::stable_sort(sorted.begin(),sorted.end(),[&](const SortEntry &left,const SortEntry &right){
        const auto &a=reverse?right:left,&b=reverse?left:right;
        if(asText || (discOrder && a.value==b.value))return order.compare(a.label,b.label)<0;
        return a.value<b.value;
    });
    filtered.reserve(sorted.size());
    for(auto &row:sorted)filtered.append(std::move(row.id));
    endResetModel();emit changed();
}
void Catalog::upgradeMetadata() {
    // Watched roots are rescanned by the normal watcher on startup. Pick up
    // older individually imported files too, without a full synchronous rescan.
    QStringList sources;
    for(const auto &t:std::as_const(records)) {
        if(!isFile(t) || flag(t,"missing") || integer(t,"metadataSchema")>=metadataSchema)continue;
        const QString path=flag(t,"cue")?str(t,"cuePath"):str(t,"path");
        if(path.isEmpty())continue;
        if(watching && std::any_of(folders.cbegin(),folders.cend(),[&](const QString &root){
            return path.startsWith(root+"/",Qt::CaseInsensitive);
        }))continue;
        sources.append(path);
    }
    if(!sources.isEmpty()){sources.removeDuplicates();importPaths(sources,0,false);}
}
List Catalog::lyricsFor(const Map &t,QString *source) const {
    if(!str(t,"lyricName").isEmpty()) {
        QSqlQuery q(db);
        q.prepare("SELECT body FROM song_lyrics WHERE id=?");
        q.addBindValue(str(t,"id"));
        if(q.exec() && q.next())return readLyrics(t,q.value(0).toString(),source);
    }
    return readLyrics(t,{},source);
}
bool Catalog::storeLyrics(const QString &uid,const QString &name,const QString &text) {
    if(!isFile(records.value(uid)) || !db.transaction())return false;
    auto before=records.value(uid);
    QSqlQuery q(db);
    if(text.isEmpty()) {
        q.prepare("DELETE FROM song_lyrics WHERE id=?");q.addBindValue(uid);
        records[uid].remove("lyricName");
    } else {
        q.prepare("INSERT OR REPLACE INTO song_lyrics(id,body) VALUES(?,?)");q.addBindValue(uid);q.addBindValue(text);
        records[uid]["lyricName"]=name;
    }
    records[uid]["lyricRev"]=integer(before,"lyricRev")+1;
    records[uid].remove("lyricOffset");
    if(!q.exec() || !save(uid) || !db.commit()) {
        db.rollback();records[uid]=before;return false;
    }
    if(smart==12 || smart==13)rebuild();
    else {int row=indexOf(uid);if(row>=0)emit dataChanged(index(row),index(row));}
    emit reloaded();
    return true;
}
void Catalog::lyricOffset(const QString &uid,double seconds) {
    if(!isFile(records.value(uid)) || !std::isfinite(seconds))return;
    records[uid]["lyricOffset"]=std::clamp(seconds,-30.,30.);
    if(save(uid))emit updated(uid);
}
void Catalog::rate(const QString &id,int value) {
    if(!records.contains(id)) return;
    records[id]["rating"]=std::clamp(value,0,5);save(id);rebuild();emit updated(id);
}
void Catalog::like(const QString &id,bool liked) {
    if(!isFile(records.value(id)) || flag(records.value(id),"liked")==liked)return;
    records[id]["liked"]=liked;
    if(!save(id)) {records[id]["liked"]=!liked;return;}
    if(smart==15)rebuild();
    else if(int row=indexOf(id);row>=0)emit dataChanged(index(row),index(row));
    emit updated(id);
}
void Catalog::forget(const QString &id) {
    if(fileOperation || !records.contains(id)) return;
    QSqlQuery q(db);db.transaction();
    if(fts) {q.prepare("DELETE FROM search WHERE rowid=(SELECT rowid FROM media WHERE id=?)");q.addBindValue(id);q.exec();}
    q.prepare("DELETE FROM song_lyrics WHERE id=?");q.addBindValue(id);q.exec();
    q.prepare("DELETE FROM media WHERE id=?");q.addBindValue(id);q.exec();db.commit();
    sourceIndex.remove(identity(records.value(id)));records.remove(id);ids.removeAll(id);rebuild();emit updated(id);
}
void Catalog::registerPlay(const QString &id,double elapsed,bool newPlay) {
    if(!records.contains(id)) return;
    auto &t=records[id];
    t["listened"]=number(t,"listened")+elapsed;
    if(newPlay) {t["plays"]=integer(t,"plays")+1;t["lastPlay"]=QDateTime::currentMSecsSinceEpoch();}
    save(id);
    if(newPlay && (smart==10 || sortBy=="plays" || search.contains("plays",Qt::CaseInsensitive)))sortTimer.start();
    int row=indexOf(id);if(row>=0) emit dataChanged(index(row),index(row));emit updated(id);
}
void Catalog::updateStats(const QString &id,const Map &stats) {
    if(!records.contains(id)) return;
    records[id]["metrics"]=stats;save(id);emit updated(id);
    if(smart>=4 || !search.isEmpty() || !similarId.isEmpty() || sortBy=="lufs" || sortBy=="rmsPercentileRange" || sortBy=="drMeter" || sortBy=="lra" || sortBy=="plr" || sortBy=="psr" || sortBy=="bpm") rebuild();
    else {int row=indexOf(id);if(row>=0) emit dataChanged(index(row),index(row));}
}
void Catalog::storeBatchStats(const QMap<QString,Map> &items) {
    if(items.isEmpty())return;
    db.transaction();
    for(auto i=items.cbegin();i!=items.cend();++i) {
        auto it=records.find(i.key());
        if(it==records.end())continue;
        it.value()["metrics"]=i.value();
        save(i.key());
    }
    db.commit();
    if(smart>=4 || !search.isEmpty() || !similarId.isEmpty() || sortBy=="lufs" || sortBy=="rmsPercentileRange" || sortBy=="drMeter" || sortBy=="lra" || sortBy=="plr" || sortBy=="psr" || sortBy=="bpm") {
        if(!sortTimer.isActive())sortTimer.start();
    } else if(!filtered.isEmpty())emit dataChanged(index(0),index(count()-1));
    emit metricsStored();
}
Map Catalog::session() const {
    QSqlQuery q(db);
    if(q.exec("SELECT data FROM appstate WHERE id=1") && q.next()) return fromJson(q.value(0).toByteArray());
    return {};
}
void Catalog::setSession(const Map &m) {
    QSqlQuery q(db);q.prepare("INSERT OR REPLACE INTO appstate(id,data) VALUES(1,?)");q.addBindValue(serial(m).toUtf8());q.exec();
}

void Catalog::watch() {
    QStringList present=watcher.directories()+watcher.files();
    if(!present.isEmpty()) watcher.removePaths(present);
    if(!watching || folders.isEmpty()) return;
    QStringList dirs=folders+watchedDirs;dirs.removeDuplicates();
    if(!dirs.isEmpty()) watcher.addPaths(dirs);
    QStringList files;
    for(const auto &id:std::as_const(ids)) {
        if(files.size()>=2048)break;
        const auto &t=records.constFind(id).value();
        if(!isFile(t) || flag(t,"missing")) continue;
        for(const auto &root:folders) if(str(t,"path").startsWith(root+"/",Qt::CaseInsensitive)) {
            if(files.size()<2048)files.append(str(t,"path"));
            if(files.size()<2048 && !str(t,"sidecar").isEmpty())files.append(str(t,"folder")+"/"+str(t,"sidecar"));
            if(files.size()<2048 && !str(t,"art").isEmpty())files.append(str(t,"art"));
            break;
        }
    }
    files.removeDuplicates(); if(!files.isEmpty()) watcher.addPaths(files);
}
void Catalog::setWatching(bool on){watching=on;watch();if(watching && !folders.isEmpty()) refresh.start();}
void Catalog::stopWatching(const QString &path) {
    folders.removeAll(path);
    watchedDirs.removeIf([&](const QString &d){return d.startsWith(path+"/",Qt::CaseInsensitive) || d==path;});
    QSqlQuery q(db);q.prepare("DELETE FROM watched WHERE path=?");q.addBindValue(path);q.exec();
    watch();emit rootsChanged();
}
void Catalog::rescans() {
    if(folders.isEmpty()) return;
    if(fileOperation || importing()) {if(watching)refresh.start();return;}
    importPaths(folders,0,true);
}
void Catalog::cancelScan() {if(scan) scan->cancelled=true;}
void Catalog::importPaths(const QStringList &paths,int action,bool monitor) {
    if(fileOperation) {emit warning("Auralis · File operation in progress");return;}
    if(paths.isEmpty()) return;
    if(!scanCount || !scan || scan->stop()) scan=std::make_shared<Job>();
    auto job=scan;
    ++scanCount; emit importingChanged();
    auto before=records;
    auto lookup=sourceIndex;
    auto future=new QFutureWatcher<Batch>(this);
    connect(future,&QFutureWatcher<Batch>::finished,this,[this,future,action,job,monitor]{
        auto batch=future->future().takeResult();
        future->deleteLater();
        if(job->stop()) {--scanCount;emit importingChanged();emit importFinished(action,{},{},true);return;}
        // Bound each write burst, then yield to playback, user input and paint
        // events. Keep the original playlist order across transaction boundaries.
        auto *timer=new QTimer(this);
        timer->setTimerType(Qt::PreciseTimer);
        timer->setInterval(1);
        const qsizetype total=batch.items.size()+batch.missing.size();
        workTotal+=total;emit importProgress();
        QStringList added;
        if(action)added.reserve(batch.items.size());
        connect(timer,&QTimer::timeout,this,[this,timer,action,job,monitor,total,batch=std::move(batch),
                added=std::move(added),at=qsizetype{},changed=false,modified=false]() mutable {
            const auto first=at;
            QString failure;
            QElapsedTimer elapsed;elapsed.start();
            bool writing=false;
            auto transaction=[&]() {
                if(writing)return true;
                writing=db.transaction();
                if(!writing)failure=db.lastError().text();
                return writing;
            };
            // Keep a small undo log only until the current transaction commits.
            QMap<QString,Map> previous;
            const auto originalSize=ids.size();
            while(at<total && !job->stop() && failure.isEmpty()) {
                auto i=at++;
                if(i<batch.items.size()) {
                    auto t=std::exchange(batch.items[i],QVariant{}).toMap();
                    auto id=str(t,"existing");
                    if(!id.isEmpty()) {
                        if(action && records.contains(id))added.append(id);
                        if(t.contains("companions") && records.contains(id)) {
                            // Merge only the discovered siblings, keeping concurrent edits, ratings
                            // and analysis results. An empty map means the siblings disappeared.
                            const auto info=t.value("companions").toMap();
                            auto current=records.value(id);
                            if(str(current,"path")==str(t,"path") && !sameCompanions(current,info)) {
                                if(!transaction())break;
                                if(!previous.contains(id))previous.insert(id,current);
                                mergeCompanions(current,info);
                                records[id]=current;
                                if(!save(id)){failure=dbError;break;}
                                modified=changed=true;
                            }
                        }
                    } else {
                        if(!transaction())break;
                        auto prev=sourceIndex.value(identity(t));
                        if(!prev.isEmpty() && !previous.contains(prev))previous.insert(prev,records.value(prev));
                        id=insertOrUpdate(t,flag(t,"cue"));
                        if(id.isEmpty()) {failure=dbError;break;}
                        if(action)added.append(id);
                        if(!prev.isEmpty())modified=true;
                        changed=true;
                    }
                } else {
                    const auto &id=batch.missing.at(i-batch.items.size());
                    if(records.contains(id) && !flag(records.value(id),"missing")) {
                        if(!transaction())break;
                        if(!previous.contains(id))previous.insert(id,records.value(id));
                        records[id]["missing"]=true;
                        if(!save(id)) {failure=dbError;break;}
                        modified=changed=true;
                    }
                }
                if(at-first>=256 || elapsed.nsecsElapsed()>=5000000)break;
            }
            if(writing && (!failure.isEmpty() || !db.commit())) {
                if(failure.isEmpty())failure=db.lastError().text();
                db.rollback();
                for(auto i=previous.cbegin();i!=previous.cend();++i)records[i.key()]=i.value();
                while(ids.size()>originalSize){
                    auto id=ids.takeLast();sourceIndex.remove(identity(records.take(id)));
                }
            }
            workDone+=at-first;
            if(at<total && !job->stop() && failure.isEmpty()) {emit importProgress();return;}
            timer->stop();timer->deleteLater();
            workDone-=at;workTotal-=total;emit importProgress();
            bool completed=!job->stop() && failure.isEmpty();
            if(completed && monitor && !batch.roots.isEmpty()) {
                QSqlQuery s(db);
                s.prepare("INSERT OR IGNORE INTO watched(path) VALUES(?)");
                for(const auto &path:std::as_const(batch.roots)) if(!folders.contains(path)) {
                    s.bindValue(0,path);
                    if(s.exec())folders.append(path);
                    else failure=s.lastError().text();
                }
                watchedDirs+=batch.dirs;watchedDirs.removeDuplicates();
                watch();emit rootsChanged();
            }
            if(changed)rebuild();
            if(modified)emit reloaded();
            --scanCount;emit importingChanged();
            if(completed && !added.isEmpty()) emit imported(added,action);
            emit importFinished(action,completed?added:QStringList{},failure.isEmpty()?batch.errors.mid(0,3).join("\n"):failure,job->stop());
            if(!failure.isEmpty()) emit warning(failure);
            else if(completed && !batch.errors.isEmpty() && (action || !changed)) emit warning(batch.errors.mid(0,3).join("\n"));
        });
        timer->start();
    });
    future->setFuture(QtConcurrent::run([paths,before=std::move(before),lookup=std::move(lookup),job]{
        Batch batch;
        auto stop=[job](){return job->stop();};
        auto add=[&](const QString &p,const CompanionIndex *files=nullptr){
            QFileInfo fi(p);
            auto id=lookup.value(QDir::cleanPath(fi.absoluteFilePath()).toCaseFolded());
            auto t=before.value(id);
            if(!t.isEmpty() && integer(t,"metadataSchema")>=metadataSchema && !flag(t,"missing") && fi.lastModified().toMSecsSinceEpoch()==t.value("stamp").toLongLong() && fi.size()==t.value("bytes").toLongLong()) {
                Map row{{"existing",id}};
                const auto info=companionInfo(fi,files);
                if(!sameCompanions(t,info)) {
                    row["companions"]=info;
                    row["path"]=str(t,"path");
                }
                batch.items.append(row);
            } else batch.items+=expandSource(p,batch.errors,stop,0,files);
        };
        for(auto raw:paths) {
            if(stop()) break;
            QString p=asPath(raw);
            QFileInfo fi(p);
            if(!fi.isDir()) {add(p);continue;}
            auto root=fi.absoluteFilePath();batch.roots.append(root);
            QDirIterator it(root,QDir::AllDirs|QDir::NoDotAndDotDot|QDir::Files|QDir::Readable,QDirIterator::Subdirectories);
            QStringList names,cues;
            CompanionIndex siblings;
            static const QStringList types{"lrc","srt","vtt","ttml","yrc","jpg","png","jpeg","webp","bmp"};
            while(it.hasNext() && !stop()) {
                auto f=it.next();
                if(it.fileInfo().isDir()) {batch.dirs.append(f);continue;}
                auto ext=it.fileInfo().suffix().toLower();
                if(ext=="cue") cues<<f;
                else if(types.contains(ext))siblings.insert(it.fileInfo().absoluteFilePath().toCaseFolded(),it.fileInfo());
                else if(extensions().contains(ext) && ext!="pls" && !ext.startsWith("m3u")) names<<f;
            }
            names.sort(Qt::CaseInsensitive);cues.sort(Qt::CaseInsensitive);
            QSet<QString> splitMedia;
            for(const auto &c:cues) {
                if(stop())break;
                auto list=expandSource(c,batch.errors,stop);
                for(const auto &v:list) splitMedia.insert(str(v.toMap(),"path").toCaseFolded());
                batch.items+=list;
            }
            for(const auto &f:names) {if(stop()) break;if(!splitMedia.contains(f.toCaseFolded()))add(f,&siblings);}
            for(auto i=before.cbegin();i!=before.cend();++i) {
                if(stop()) break;
                const auto &t=i.value();auto path=str(t,"path");
                if(!flag(t,"missing") && path.startsWith(root+"/",Qt::CaseInsensitive) && !QFileInfo::exists(path))
                    batch.missing<<i.key();
            }
        }
        return batch;
    }));
}
void Catalog::edit(const QStringList &selection,const Map &fields) {
    if(fileOperation) {emit warning("Auralis · File operation in progress");return;}
    if(fields.isEmpty() || selection.isEmpty()) return;
    List targets;
    for(auto &id:selection) {
        auto t=records.value(id);if(isFile(t) && !flag(t,"cue") && !integer(t,"sacdTrack")) targets.append(t);
    }
    if(targets.isEmpty()) {emit warning("TagLib · No writable tracks");return;}
    ++scanCount;emit importingChanged();
    auto future=new QFutureWatcher<Batch>(this);
    connect(future,&QFutureWatcher<Batch>::finished,this,[this,future]{
        auto result=future->result();future->deleteLater();
        db.transaction();
        QStringList changed;
        for(const auto &v:result.items) changed.append(insertOrUpdate(v.toMap(),true));
        db.commit();rebuild();
        if(!changed.isEmpty())emit reloaded();
        --scanCount;emit importingChanged();
        if(!result.errors.isEmpty()) emit warning(result.errors.mid(0,3).join("\n"));
    });
    future->setFuture(QtConcurrent::run([targets,fields]{
        Batch result;
        for(const auto &v:targets) {
            auto t=v.toMap();QString error,path=str(t,"path");
            if(writeTags(path,fields,error)) {
                auto updated=probeFile(path,&error);
                if(!updated.isEmpty()) result.items.append(updated);
            }
            if(!error.isEmpty()) result.errors<<str(t,"title")+" · "+error;
        }
        return result;
    }));
}
}

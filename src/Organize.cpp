#include "Studio.h"
#include <QtConcurrent>
#include <windows.h>

namespace audio {
namespace {
QString component(QString s) {
    static const QRegularExpression illegal(R"rx([\\/:*?"<>|\x00-\x1f])rx");
    static const QRegularExpression trailing(R"([. ]+$)");
    static const QRegularExpression reserved(R"(^(CON|PRN|AUX|NUL|COM[0-9]|LPT[0-9])(\.|$))",QRegularExpression::CaseInsensitiveOption);
    s=s.trimmed().replace(illegal,"_").remove(trailing);
    if(reserved.match(s).hasMatch())s.prepend('_');
    if(s.size()>165) {s.truncate(165);if(s.back().isHighSurrogate())s.chop(1);s.remove(trailing);}
    return s;
}
QString expanded(const Map &t,int index,const QString &pattern) {
    static const QRegularExpression token(R"(\{(index|original|title|album|artist|album_artist|track|year|genre)\})");
    QString stem;
    auto it=token.globalMatch(pattern);
    qsizetype pos=0;
    while(it.hasNext()) {
        auto m=it.next();
        auto key=m.captured(1);
        stem+=pattern.mid(pos,m.capturedStart()-pos);
        if(key=="original")stem+=QFileInfo(str(t,"path")).completeBaseName();
        else if(key=="index")stem+=QString::number(index+1).rightJustified(2,'0');
        else if(key=="track") {
            bool ok=false;
            int value=str(t,"track").section('/',0,0).toInt(&ok);
            if(ok)stem+=QString::number(value).rightJustified(2,'0');
        } else if(key=="year") stem+=str(t,"date").left(4);
        else stem+=str(t,key);
        pos=m.capturedEnd();
    }
    return component(stem+pattern.mid(pos));
}
QStringList blockedSources(const Map &t,const Map &a,const Map &b,bool compare,bool playing) {
    QStringList paths;
    if(!playing)return paths;
    for(const auto &v:compare?List{a,b}:List{t}) if(isFile(v.toMap()))paths<<str(v.toMap(),"path").toCaseFolded();
    return paths;
}
List planPaths(const List &tracks,const Map &opts,const QStringList &locked,const JobPtr &job) {
    const QString pattern=str(opts,"pattern").trimmed();
    const int mode=integer(opts,"mode"),folders=integer(opts,"folders");
    const QString folder=asPath(str(opts,"folder"));
    const bool validFolder=QDir::isAbsolutePath(folder) && QFileInfo(folder).isDir();
    List rows;
    QMap<QString,int> counts;
    for(const auto &v:tracks) {
        if(job->stop())return {};
        auto t=v.toMap();
        const auto path=str(t,"path");
        const QFileInfo file(path);
        QString target,issue;
        if(!isFile(t))issue="local";
        else if(flag(t,"cue") || flag(t,"hasCue") || integer(t,"sacdTrack"))issue="cue";
        else if(mode!=1 && locked.contains(path.toCaseFolded()))issue="playing";
        else if(!file.isFile() || file.isSymLink() || file.suffix().isEmpty())issue="missing";
        else if(file.size()!=t.value("bytes").toLongLong() || file.lastModified().toMSecsSinceEpoch()!=t.value("stamp").toLongLong())issue="changed";
        else if(mode && !validFolder)issue="folder";
        else {
            auto dir=mode?folder:file.absolutePath();
            auto artist=component(str(t,"artist"));
            auto album=component(str(t,"album"));
            if(mode && folders>=2) dir+="/"+(artist.isEmpty()?QString("_"):artist);
            if(mode && (folders==1 || folders==3))dir+="/"+(album.isEmpty()?QString("_"):album);
            auto name=expanded(t,int(rows.size()),pattern);
            target=QDir::cleanPath(dir+"/"+name+"."+file.suffix());
            if(name.isEmpty() || name.contains('{') || name.contains('}'))issue="pattern";
            else if(path.compare(target,Qt::CaseInsensitive)==0)issue="same";
            else if(QFileInfo::exists(target))issue="exists";
            else ++counts[target.toCaseFolded()];
        }
        rows.append(Map{{"id",str(t,"id")},{"source",path},{"target",target},{"issue",issue},
            {"stamp",t.value("stamp")},{"bytes",t.value("bytes")}});
    }
    for(auto &item:rows) {
        auto row=item.toMap();
        if(str(row,"issue").isEmpty() && counts.value(str(row,"target").toCaseFolded())>1) {
            row["issue"]="conflict";item=row;
        }
    }
    return rows;
}
DWORD CALLBACK onProgress(LARGE_INTEGER,LARGE_INTEGER,LARGE_INTEGER,LARGE_INTEGER,DWORD,DWORD,HANDLE,HANDLE,LPVOID state) {
    return static_cast<Job*>(state)->checkpoint()?PROGRESS_CANCEL:PROGRESS_CONTINUE;
}
List execute(List rows,bool copying,const JobPtr &job) {
    int index=0;
    for(auto &v:rows) {
        auto row=v.toMap();
        if(!str(row,"issue").isEmpty())continue;
        if(job->checkpoint())break;
        auto before=str(row,"source"),after=str(row,"target");
        QFileInfo src(before),dst(after);
        if(!src.isFile() || src.isSymLink() || src.size()!=row.value("bytes").toLongLong() ||
            src.lastModified().toMSecsSinceEpoch()!=row.value("stamp").toLongLong())row["issue"]="changed";
        else if(dst.exists())row["issue"]="exists";
        else if(!QDir().mkpath(dst.absolutePath()))row["issue"]="folder";
        else {
            const auto from=QDir::toNativeSeparators(before).toStdWString();
            const auto to=QDir::toNativeSeparators(after).toStdWString();
            // Windows refuses races with an existing destination. Neither
            // operation passes a flag that allows replacing another file.
            BOOL ok=copying?CopyFileExW(from.c_str(),to.c_str(),onProgress,job.get(),nullptr,COPY_FILE_FAIL_IF_EXISTS):
                MoveFileWithProgressW(from.c_str(),to.c_str(),onProgress,job.get(),MOVEFILE_COPY_ALLOWED|MOVEFILE_WRITE_THROUGH);
            if(!ok) {
                auto code=GetLastError();row["issue"]="win";row["code"]=int(code);
            } else {
                dst.refresh();
                row["done"]=true;
                row["stamp"]=dst.lastModified().toMSecsSinceEpoch();
                row["bytes"]=dst.size();
                row["companions"]=companionInfo(dst);
            }
        }
        v=std::move(row);
        job->percent=100*++index/std::max(1,job->finishedItems.load());
    }
    return rows;
}
}
void Studio::previewFiles(const QStringList &ids,const Map &options) {
    if(fileWorker)return;
    if(planning)planning->cancelled=true;
    auto job=planning=std::make_shared<Job>();
    const auto revision=++planRevision;
    const int mode=std::clamp(integer(options,"mode"),0,2);
    m_plan={{"busy",true},{"revision",revision},{"mode",mode}};
    planned.clear();emit filePlanChanged();
    auto future=new QFutureWatcher<List>(this);
    connect(future,&QFutureWatcher<List>::finished,this,[this,job,future,revision]{
        future->deleteLater();
        if(job->stop() || revision!=planRevision)return;
        planned=future->result();
        int ready=0;
        for(auto &v:planned) {
            auto row=v.toMap();
            if(!str(row,"issue").isEmpty())continue;
            if(m_library.indexed(str(row,"target"))) {row["issue"]="exists";v=row;}
            else ++ready;
        }
        m_plan["total"]=int(planned.size());m_plan["ready"]=ready;m_plan["busy"]=false;
        emit filePlanChanged();
    });
    auto sources=blockedSources(m_current,slotA,slotB,compareOn,m_status!=0);
    auto unique=ids;unique.removeDuplicates();
    List tracks;tracks.reserve(unique.size());
    for(const auto &uid:unique) {
        auto t=m_library.entry(uid);
        if(m_library.referencedByCue(str(t,"path")))t["hasCue"]=true;
        tracks.append(t);
    }
    Map opts=options;opts["mode"]=mode;
    future->setFuture(QtConcurrent::run(&workers,[tracks=std::move(tracks),opts,sources,job]{
        return planPaths(tracks,opts,sources,job);
    }));
}
List Studio::filePage(int page) const {return planned.mid(std::max(0,page)*qsizetype(100),100);}
void Studio::dismissPlan() {
    if(fileWorker)return;
    if(planning)planning->cancelled=true;
    ++planRevision;planned.clear();m_plan.clear();emit filePlanChanged();
}
void Studio::applyFiles(int revision) {
    if(fileWorker || revision!=planRevision || !integer(m_plan,"ready") || flag(m_plan,"busy") || flag(m_plan,"complete"))return;
    if(m_library.importing()){emit message(trText("请先等待曲库更新完成","Wait for the library to finish updating"));return;}
    const bool copy=integer(m_plan,"mode")==1;
    auto blocked=blockedSources(m_current,slotA,slotB,compareOn,m_status!=0);
    for(const auto &v:std::as_const(planned)) {
        auto row=v.toMap();
        if(!str(row,"issue").isEmpty())continue;
        auto entry=m_library.entry(str(row,"id"));
        auto src=str(row,"source");
        if(str(entry,"path")!=src || m_library.indexed(str(row,"target")) ||
           (!copy && blocked.contains(src.toCaseFolded())) || m_library.referencedByCue(src)) {
            m_plan["stale"]=true;m_plan["ready"]=0;emit filePlanChanged();return;
        }
    }
    if(!beginJob("organize"))return;
    auto job=task;
    m_library.lockFiles(true);
    m_plan["running"]=true;emit filePlanChanged();
    job->finishedItems=integer(m_plan,"ready");
    fileWorker=new QFutureWatcher<List>(this);
    connect(fileWorker,&QFutureWatcher<List>::finished,this,&Studio::commitFiles);
    fileWorker->setFuture(QtConcurrent::run(&workers,[rows=planned,copy,job]() mutable {
        return execute(std::move(rows),copy,job);
    }));
}
void Studio::commitFiles() {
    if(!fileWorker)return;
    planned=fileWorker->result();fileWorker->deleteLater();fileWorker=nullptr;
    List complete;
    for(const auto &v:std::as_const(planned))if(flag(v.toMap(),"done"))complete.append(v);
    const bool copy=integer(m_plan,"mode")==1;
    m_library.lockFiles(false);
    m_library.acceptFiles(complete,copy);
    if(!copy && !complete.isEmpty()) {
        QSet<QString> changes;
        for(const auto &entry:std::as_const(complete))changes.insert(str(entry.toMap(),"id"));
        auto update=[&](Map &item) {
            QString uid=str(item,"id");
            if(!changes.contains(uid))return;
            auto when=str(item,"playedAt");
            item=m_library.entry(uid);
            if(!when.isEmpty())item["playedAt"]=when;
        };
        auto replace=[&](List &items){
            for(auto &v:items) {
                auto item=v.toMap();
                if(changes.contains(str(item,"id"))){update(item);v=item;}
            }
        };
        replace(m_queue);replace(m_history);syncList();
        for(auto &v:lists) {
            auto list=v.toMap();auto songs=list["tracks"].toList();
            replace(songs);list["tracks"]=songs;v=list;
        }
        update(slotA);update(slotB);
        if(changes.contains(id())) {
            update(m_current);
            m_lyrics=m_library.lyricsFor(m_current,&m_lyricSource);
            if(full)full->track=m_current;
            if(selected)selected->track=m_current;
            emit currentChanged();
        }
        planNext();scheduleSave();
        emit queueChanged();emit historyChanged();emit compareChanged();
    }
    m_plan["running"]=false;m_plan["complete"]=true;m_plan["done"]=int(complete.size());
    m_plan["cancelled"]=task && task->stop();
    emit filePlanChanged();
    finishJob();
    emit message(trText("文件整理结束","File operation finished")+QString(" · %1 / %2").arg(complete.size()).arg(planned.size()));
}
}
#include "Studio.h"
#include "Dsd.h"
#include <QtConcurrent>
namespace audio {
List Studio::queueMatches(const QString &query) const {
    List rows;
    if(blind())return rows;
    const auto terms=query.simplified().split(' ',Qt::SkipEmptyParts);
    for(int i=0;i<int(m_queue.size());++i) {
        const auto row=m_queue[i].toMap();
        const auto text=displayName(row,english())+" "+str(row,"artist")+" "+str(row,"album")+" "+
                        str(row,"album_artist")+" "+str(row,"format")+" "+str(row,"path");
        if(std::all_of(terms.cbegin(),terms.cend(),[&](const auto &s){return text.contains(s,Qt::CaseInsensitive);}))rows.append(i);
    }
    return rows;
}
List Studio::lyricMatches(const QString &query) const {
    List results;
    const auto search=query.simplified().left(160);
    if(blind() || search.isEmpty())return results;
    const auto terms=search.split(' ',Qt::SkipEmptyParts);
    for(int i=0;i<m_lyrics.size();++i) {
        const auto row=m_lyrics.at(i).toMap();
        const auto body=str(row,"text")+" "+str(row,"translation");
        if(std::all_of(terms.cbegin(),terms.cend(),[&](const QString &one){return body.contains(one,Qt::CaseInsensitive);}))results.append(i);
    }
    return results;
}
int Studio::lyricAt(double seconds,bool nearest) const {
    if(blind() || !std::isfinite(seconds) || m_lyrics.isEmpty())return -1;
    seconds+=number(m_current,"lyricOffset");
    const auto it=std::upper_bound(m_lyrics.cbegin(),m_lyrics.cend(),seconds+1.e-7,
        [](double at,const QVariant &item){return at<number(item.toMap(),"time");});
    const int next=int(it-m_lyrics.cbegin());
    if(next>0) {
        const auto line=(it-1)->toMap();
        if(number(line,"time")>=0 && (!line.contains("end") || seconds<number(line,"end")))return next-1;
    }
    // A seek can land in an instrumental break, even if the previous cursor
    // was also inactive. Position the list at the next cue without lighting it.
    if(!nearest || number(m_lyrics.last().toMap(),"time")<0)return -1;
    return std::min(next,int(m_lyrics.size())-1);
}
int Studio::sleepSeconds() const {
    return sleepAtEnd?-1:sleepTimer.isActive()?int((sleepDeadline.remainingTime()+999)/1000):0;
}
void Studio::sleepAfter(int minutes) {
    if(minutes<0 && (m_current.isEmpty() || isLive(m_current) || compareOn))return;
    sleepTimer.stop();
    const bool was=sleepAtEnd;
    sleepAtEnd=minutes<0;
    if(sleepAtEnd && m_loop)setLoop(m_a,m_b,false);
    if(was!=sleepAtEnd)planNext();
    if(minutes>0) {
        sleepDeadline=QDeadlineTimer(std::min(minutes,1440)*60000);
        sleepTimer.start();
    }
    emit sleepChanged();
}
void Studio::clearShuffle() {
    shuffleBag.clear();shufflePast.clear();shuffleFuture.clear();
}
void Studio::remapRows(int row,int dest) {
    // Queue rows, not file ids: multiple copies of a song can be scheduled.
    for(auto list:{&priorityRows,&shuffleBag,&shufflePast,&shuffleFuture}) {
        if(dest<0)list->removeAll(row);
        for(int &i:*list) {
            if(i==row)i=dest;
            else if(row<i && (dest<0 || dest>=i))--i;
            else if(row>i && dest<=i)++i;
        }
    }
}
void Studio::openUrls(const QList<QUrl> &urls,int action) {
    // FileDialog.selectedFiles and DropEvent.urls are QList<QUrl> in Qt Quick.
    // Preserve the URL type until the Windows path has been decoded exactly once.
    List files;
    files.reserve(urls.size());
    for(const auto &url:urls) {
        if(!url.isValid())continue;
        if(url.isLocalFile())files.append(url.toLocalFile());
        else if(!url.isEmpty())files.append(url.toString(QUrl::FullyEncoded));
    }
    openFiles(files,action);
}
void Studio::openFiles(const List &urls,int action) {
    QStringList paths;
    for(const auto &v:urls) {auto p=asPath(v.toString());if(!p.isEmpty()) paths<<p;}
    if(paths.isEmpty()) {notifyError(trText("未收到有效的音频路径","No valid audio paths were received"));return;}
    if(paths.size()==1 && QStringList{"lrc","srt","vtt","txt","ttml","yrc"}.contains(QFileInfo(paths.first()).suffix().toLower())) {
        importLyrics(id(),QUrl::fromLocalFile(paths.first()));return;
    }
    if(paths.size()==1 && paths.first().endsWith(".auralis",Qt::CaseInsensitive)) {importFile(paths.first(),"project");return;}
    m_library.importPaths(paths,action,flag(m_prefs,"watch",true));
}
void Studio::openPath(const QString &file,int action) {openFiles(List{file},action);}
void Studio::receiveTracks(const QStringList &ids,int action) {
    if(action==0 || action==90) return;
    List q; q.reserve(ids.size());
    for(const auto &uid:ids) {auto t=m_library.entry(uid);if(!t.isEmpty())q.append(t);}
    insertQueue(q,action);
}
void Studio::enqueue(const QString &uid,int action) {receiveTracks({uid},action);}
void Studio::addFiltered(int action) {receiveTracks(m_library.visibleIds(),action);}
void Studio::playHistory(int row) {
    if(row<0 || row>=m_history.size()) return;
    auto item=m_history.at(row).toMap();
    auto entry=m_library.entry(str(item,"id"));
    insertQueue({entry.isEmpty()?item:entry},2);
}
void Studio::clearHistory() {m_history.clear();emit historyChanged();scheduleSave();}
void Studio::openStream(const QString &address,int rawRate,int channels,int rawBits) {
    auto t=streamTrack(address.trimmed(),rawRate,channels,rawBits);
    if(t.isEmpty()) {notifyError(trText("不支持的网络地址","Unsupported stream address"));return;}
    insertQueue({t},2);
}
void Studio::capture(bool loopback,const QString &deviceId) {
    QString name=trText(loopback?"系统回环":"音频输入",loopback?"System loopback":"Audio input");
    for(const auto &v:loopback?m_outputs:m_inputs) {
        const auto t=v.toMap();
        if(str(t,"id")==deviceId || (deviceId.isEmpty() && flag(t,"default"))) {name=str(t,"name");break;}
    }
    insertQueue({captureTrack(deviceId,loopback,name)},2);
}
void Studio::loadSignal(int idx,bool start) {
    auto t=idx>=0 && idx<m_testSignals.size()?m_testSignals.at(idx).toMap():toneTrack(m_generator);
    insertQueue({t},start?2:4);
}
void Studio::insertQueue(const List &items,int action) {
    if(items.isEmpty()) return;
    if(action==5 || action==6) {setSlot(action-5,items.first().toMap());return;}
    if(action==7) {clearQueue();action=4;}
    int row=int(m_queue.size());
    if(action==2 || action==4 || action==8) {
        if(items.size()==1) {
            auto uid=str(items.first().toMap(),"id");
            for(int i=0;i<m_queue.size();++i) if(str(m_queue.at(i).toMap(),"id")==uid) {choose(i,action==2 || (action==4 && flag(m_prefs,"autoplay")));return;}
        }
        if(m_queue.size()==1 && str(m_queue.first().toMap(),"id")=="ref" && !m_status && !isTone(items.first().toMap())) {
            m_queue.clear();m_index=-1;row=0;clearShuffle();priorityRows.clear();
        }
    }
    if(action==3) {
        row=m_index+1;
        for(auto list:{&priorityRows,&shuffleBag,&shufflePast,&shuffleFuture})
            for(int &i:*list)if(i>=row)i+=int(items.size());
        for(int i=int(items.size())-1;i>=0;--i)priorityRows.prepend(row+i);
        if(items.size()==1)m_queue.insert(row,items.first());
        else {
            List combined;
            combined.reserve(m_queue.size()+items.size());
            for(int i=0;i<row;++i)combined.append(m_queue.at(i));
            combined.append(items);
            for(auto i=qsizetype(row);i<m_queue.size();++i)combined.append(m_queue.at(i));
            m_queue=std::move(combined);
        }
    } else {
        m_queue+=items;
        if(!shuffleBag.isEmpty())for(int i=row;i<m_queue.size();++i)
            shuffleBag.insert(QRandomGenerator::global()->bounded(int(shuffleBag.size())+1),i);
    }
    syncList();emit queueChanged();scheduleSave();
    if(action==2 || action==4 || action==8 || m_index<0) choose(row,action==2 || (action==4 && flag(m_prefs,"autoplay")));
    else {
        planNext();
        emit message(action==3 ? trText("已插到下一首","Queued next") : trText("已加入队列","Added to queue")+QString(" · %1").arg(items.size()));
    }
}
void Studio::syncList() {
    if(m_listIndex<0 || m_listIndex>=lists.size()) return;
    auto l=lists.at(m_listIndex).toMap();l["tracks"]=m_queue;lists[m_listIndex]=l;
}
void Studio::playNext(int row) {
    if(row<0 || row>=m_queue.size() || row==m_index)return;
    auto dest=row<m_index?m_index:m_index+1;
    if(dest!=row)move(row,dest);
    priorityRows.removeAll(dest);
    priorityRows.prepend(dest);
    planNext();emit queueChanged();
    emit message(trText("已设为下一首","Will play next"));
}
void Studio::move(int row,int dest) {
    if(row<0 || dest<0 || row>=m_queue.size() || dest>=m_queue.size() || row==dest) return;
    remapRows(row,dest);
    if(m_index==row) m_index=dest;
    else if(row<m_index && dest>=m_index) --m_index;
    else if(row>m_index && dest<=m_index) ++m_index;
    m_queue.move(row,dest);
    syncList();planNext();emit queueChanged();scheduleSave();
}
void Studio::remove(int row) {
    if(row<0 || row>=m_queue.size()) return;
    const bool selectedRow=row==m_index,playing=m_status==1;
    if(selectedRow) {stop();leaveCompare();}
    remapRows(row,-1);
    m_queue.removeAt(row);
    if(m_queue.isEmpty()) {clearQueue();return;}
    if(selectedRow) {m_index=-1;choose(std::min(row,int(m_queue.size()-1)),playing);}
    else if(row<m_index) --m_index;
    syncList();planNext();emit queueChanged();scheduleSave();
}
void Studio::clearQueue() {
    stop();leaveCompare();priorityRows.clear();clearShuffle();m_queue.clear();m_index=-1;m_current.clear();
    if(sleepAtEnd)sleepAfter(0);
    m_a=m_b=-1;m_loop=false;m_from=m_to=0;
    syncList();refreshCurrent();emit queueChanged();scheduleSave();
}
List Studio::listContents(const QStringList &ids) const {
    if(blind())return {};
    const auto names=playlists();
    const QSet<QString> wanted(ids.cbegin(),ids.cend());
    List output;
    for(int i=0;i<lists.size();++i) {
        const auto tracks=i==m_listIndex?m_queue:lists.at(i).toMap().value("tracks").toList();
        QSet<QString> found;
        for(const auto &item:tracks) {
            const auto uid=str(item.toMap(),"id");
            if(wanted.contains(uid))found.insert(uid);
            if(found.size()==wanted.size())break;
        }
        output.append(Map{{"name",names.value(i)},{"count",tracks.size()},{"present",found.size()},
                          {"full",found.size()==wanted.size()},{"active",i==m_listIndex}});
    }
    return output;
}
bool Studio::saveToList(const QStringList &ids,int row,const QString &name) {
    if(blind() || row< -1 || row>=lists.size() || ids.isEmpty())return false;
    const auto label=name.trimmed().left(120);
    if(row<0 && (label.isEmpty() || playlists().contains(label,Qt::CaseInsensitive))) {
        notifyError(trText("请使用其他歌单名称","Choose a different playlist name"));return false;
    }
    auto list=row<0?Map{{"name",label}}:lists.at(row).toMap();
    auto tracks=row==m_listIndex?m_queue:list.value("tracks").toList();
    QSet<QString> seen;
    for(const auto &item:std::as_const(tracks))seen.insert(str(item.toMap(),"id"));
    List added;
    for(const auto &uid:ids) {
        if(seen.contains(uid))continue;
        auto item=m_library.entry(uid);
        if(!isFile(item))continue;
        seen.insert(uid);added.append(item);
    }
    if(added.isEmpty())return false;
    if(row==m_listIndex)insertQueue(added,1);
    else {
        tracks+=added;list["tracks"]=tracks;
        if(row<0)lists.append(list);else lists[row]=list;
        emit queueChanged();scheduleSave();
        emit message(trText("已加入歌单","Added to playlist")+" · "+str(list,"name")+" · "+QString::number(added.size()));
    }
    return true;
}
bool Studio::playAlbum(const QString &uid,const QString &start) {
    if(blind() || taskType=="sweep")return false;
    const auto release=m_library.album(uid);
    const auto ids=release.value("ids").toStringList();
    List songs;
    int first=start.isEmpty()?0:-1;
    for(const auto &id:ids) {
        const auto song=m_library.entry(id);
        if(!isFile(song) || flag(song,"missing"))continue;
        if(id==start)first=int(songs.size());
        songs.append(song);
    }
    if(songs.isEmpty() || first<0)return false;
    syncList();
    // Reuse an identical list. Named queues with other tracks stay intact.
    int target=-1;
    for(int i=0;i<lists.size();++i) {
        const auto tracks=lists.at(i).toMap().value("tracks").toList();
        if(tracks.size()!=songs.size())continue;
        if(std::equal(songs.cbegin(),songs.cend(),tracks.cbegin(),[](const auto &a,const auto &b){
            return str(a.toMap(),"id")==str(b.toMap(),"id");
        })) {target=i;if(i==m_listIndex)break;}
    }
    if(target<0) {
        const auto names=playlists();
        const auto base=str(release,"name").trimmed().left(110);
        auto name=base;
        for(int i=2;names.contains(name,Qt::CaseInsensitive);++i)name=base+" · "+QString::number(i);
        target=int(lists.size());
        lists.append(Map{{"name",name},{"tracks",songs}});
    }
    if(compareOn)leaveCompare();
    finishListening();
    priorityRows.clear();clearShuffle();m_listIndex=target;m_queue=std::move(songs);m_index=-1;
    syncList();
    selectTrack(first,true,false);
    scheduleSave();
    return true;
}
void Studio::listAction(const QString &verb,int row,const QString &name) {
    if(verb=="add" && !name.trimmed().isEmpty()) {
        syncList();lists.append(Map{{"name",name.trimmed()},{"tracks",List{}}});row=int(lists.size())-1;
    }
    if(row<0 || row>=lists.size()) return;
    if(verb=="rename") {
        auto t=lists.at(row).toMap();
        if(!name.trimmed().isEmpty()) {t["name"]=name.trimmed();lists[row]=t;}
    } else if(verb=="copy") {
        auto t=lists.at(row).toMap();auto items=t["tracks"].toList();
        if(!m_current.isEmpty()) {items.append(m_current);t["tracks"]=items;lists[row]=t;if(row==m_listIndex){
            m_queue=items;if(!shuffleBag.isEmpty())shuffleBag.append(int(items.size()-1));planNext();
        }}
    } else {
        if(verb=="remove" && lists.size()<=1) return;
        syncList();stop();leaveCompare();priorityRows.clear();clearShuffle();
        if(verb=="remove") {lists.removeAt(row);row=std::min(row,int(lists.size())-1);}
        m_listIndex=row;m_queue=lists.at(row).toMap().value("tracks").toList();
        m_index=-1;m_current.clear();m_from=m_to=0;m_a=m_b=-1;m_loop=false;
        if(m_queue.isEmpty()) refreshCurrent(); else choose(0,false);
    }
    emit queueChanged();scheduleSave();
}
void Studio::choose(int row,bool start) {
    if(row<0 || row>=m_queue.size()) return;
    if(compareOn) leaveCompare();
    selectTrack(row,start,false);
}
void Studio::selectTrack(int row,bool start,bool transition,double position) {
    if(!transition) { sessionId=engine.stop();setStatus(0); }
    finishListening();
    priorityRows.removeAll(row);
    if(integer(m_prefs,"mode")==3) {
        shuffleBag.removeAll(row);
        if(m_index>=0 && row!=m_index) {
            if(!shuffleFuture.isEmpty() && shuffleFuture.back()==row)shuffleFuture.removeLast();
            else shuffleFuture.clear();
            shufflePast.append(m_index);
            if(shufflePast.size()>2048)shufflePast.removeFirst();
        }
    }
    m_index=row; m_current=m_queue.at(row).toMap();
    if(sleepAtEnd && isLive(m_current))sleepAfter(0);
    auto fresh=m_library.entry(id());
    if(!fresh.isEmpty()) m_current=fresh;
    m_position=position;m_from=0;m_to=0;m_a=m_b=-1;m_loop=false;started=false;
    emit queueChanged(); refreshCurrent();
    if(transition) planNext();else if(start) play();
    scheduleSave();
}
void Studio::refreshCurrent() {
    setDsdOptions(m_current,m_prefs);
    if(taskType=="full" || taskType=="region" || taskType=="scales" || taskType=="markers") cancelJob();
    if(previewJob) previewJob->cancelled=true;
    if(zoomJob) zoomJob->cancelled=true;
    ++meterRevision;live.reset();full.reset();selected.reset();zoomSamples={};refine(0.,0.);
    m_nodes.clear();nodeSettings.clear();emit nodesChanged();
    m_extension.clear();emit extensionChanged();
    if(number(m_prefs,"low")>=safeRate(m_current)*.5 || number(m_prefs,"high")>safeRate(m_current)*.5) {
        m_prefs["low"]=0.;m_prefs["high"]=0.;emit prefsChanged();
    }
    m_lyrics=isFile(m_current)?m_library.lyricsFor(m_current,&m_lyricSource):List{};
    emit currentChanged();emit markersChanged();emit positionChanged();emit rangeChanged();emit selectionChanged();
    emit metersChanged();emit reportChanged();emit regionChanged();emit zoomChanged();
    if(!isLive(m_current) && !m_current.isEmpty()) {
        previewSoon();queueAnalysis();
    }
    updateDevices();
}
int Studio::successor(int direction,bool automatic) {
    int n=int(m_queue.size());
    if(!n || (automatic && sleepAtEnd)) return -1;
    if(direction>0 && queuedNext()>=0 && queuedNext()<n)return queuedNext();
    int mode=integer(m_prefs,"mode");
    if(automatic && mode==2) return m_index;
    if(mode==3 && n>1) {
        if(direction<0 && !shufflePast.isEmpty())return shufflePast.back();
        if(direction>0 && !shuffleFuture.isEmpty())return shuffleFuture.back();
        if(shuffleBag.isEmpty()) {
            shuffleBag.reserve(n);
            for(int i=0;i<n;++i)if(i!=m_index)shuffleBag.append(i);
            std::shuffle(shuffleBag.begin(),shuffleBag.end(),*QRandomGenerator::global());
        }
        return shuffleBag.back();
    }
    int index=m_index+direction;
    if(automatic && mode==0 && (index<0 || index>=n)) return -1;
    return (index+n)%n;
}
void Studio::planNext() {
    nextIndex=compareOn || isLive(m_current) ? -1:successor(1,true);
    emit nextPlanned();
    Map next=nextIndex>=0?m_queue.at(nextIndex).toMap():Map{};
    if(m_status) {setDsdOptions(next,m_prefs);engine.setNext(next,gainFor(next));}
}
void Studio::finishListening() {
    if(listenTime.isValid()) {heard+=listenTime.elapsed()/1000.;listenTime.invalidate();}
    if(started && heard>.01) m_library.registerPlay(id(),heard,false);
    heard=0;started=false;
}
void Studio::scheduleMeter() {
    if(m_status==1) {int fps=std::clamp(integer(m_prefs,"fps",30),10,90);clock.start(qRound(1000./fps));lastTick.restart();}
    else clock.stop();
}
void Studio::setStatus(int s) {
    if(s!=2){resumeByRestart=false;reconnectDevice.clear();}
    if(m_status==s) return;
    if(m_status==1 && listenTime.isValid()) {heard+=listenTime.elapsed()/1000.;listenTime.invalidate();}
    m_status=s;
    if(s==1 && started) listenTime.restart();
    scheduleMeter();emit statusChanged();
}
double Studio::gainFor(const Map &t) const {
    return trackGain(t,m_prefs,t.value("metrics").toMap());
}
void Studio::startEngine() {
    if(taskType=="sweep"){cancelJob();return;}
    if(m_current.isEmpty()) return;
    previewTimer.stop();if(previewJob) previewJob->cancelled=true;
    if(m_loop && (m_position<m_a || m_position>=m_b)) m_position=m_a;
    if(duration()>0 && m_position>=duration()) m_position=0;
    if(profiling())profile(!blind(),true);
    Playback p;
    p.dsdMode=compareOn?0:m_dsdMode;
    p.track=m_current;p.settings=m_prefs;p.dsp=m_dsp;p.position=m_position;p.gain=gainFor(m_current);
    if(m_loop) {p.loopA=m_a;p.loopB=m_b;}
    if(compareOn) {
        p.track=slotA;p.b=slotB;
        p.offsetB=number(lastCompare,"offset");
        p.alignment=lastCompare;
        for(auto key:{"response","perception","intervals","thirdOctaves","peaq","peaqAdvanced","clockIntervals","maskTimeline"})p.alignment.remove(key);
        p.gain=amp(number(lastCompare,"gainA"));p.gainB=amp(number(lastCompare,"gainB"));
        if(flag(lastCompare,"flipB"))p.gainB=-p.gainB;
        const double start=bounded(lastCompare,"begin",std::max(0.,-p.offsetB),0.,duration());
        const double end=bounded(lastCompare,"end",std::min(duration(),number(p.b,"duration")-p.offsetB),start,duration());
        if(p.loop()) {
            p.loopA=std::max(p.loopA,start);p.loopB=std::min(p.loopB,end);
            if(p.loop() && (p.position<p.loopA || p.position>=p.loopB))p.position=p.loopA;
        }
        if(p.position<start || p.position>=end)p.position=start;
        m_position=p.position;
        nextIndex=-1;
    } else {
        nextIndex=isLive(m_current)?-1:successor(1,true);
        if(nextIndex>=0) p.next=m_queue.at(nextIndex).toMap();
        setDsdOptions(p.next,m_prefs);
        p.nextGain=gainFor(p.next);
    }
    emit nextPlanned();
    if(p.dsdMode && integer(p.track,"dsdRate")){live.reset();emit metersChanged();}
    engine.select(compareOn?(audible=="X"?hidden:audible=="B"?1:audible=="Δ"?2:0):0);
    engine.bus.discard();++meterRevision;
    sessionId=engine.play(std::move(p));setStatus(1);
    m_device["waiting"]=true;emit deviceChanged();emit positionChanged();
}
void Studio::toggle() { if(m_status==1) pause();else play(); }
void Studio::play() {
    if(taskType=="sweep"){cancelJob();return;}
    if(m_status==1) return;
    if(m_status==2 && !resumeByRestart) {engine.pause(false);setStatus(1);return;}
    if(m_current.isEmpty()) {
        if(m_queue.isEmpty()) {emit message(trText("请先打开音频或选择测试信号","Open audio or select a test signal"));return;}
        choose(0,true);return;
    }
    startEngine();
}
void Studio::pause() {
    reconnectDevice.clear();
    if(m_status!=1) return;
    engine.pause(true);setStatus(2);
    scheduleSave();
}
void Studio::stop() {
    if(taskType=="sweep")cancelJob();
    sessionId=engine.stop();engine.bus.discard();setStatus(0);finishListening();
    if(integer(m_device,"dsdMode") || flag(m_device,"pendingRestart"))updateDevices();
    else {m_device["waiting"]=false;emit deviceChanged();}
    m_position=0.;emit positionChanged();scheduleSave();
}
void Studio::next(int direction) {
    int row=successor(direction,false);
    if(row<0)return;
    if(direction<0 && integer(m_prefs,"mode")==3 && !shufflePast.isEmpty()) {
        shufflePast.removeLast();
        shuffleFuture.append(m_index);
        // Backtracking doesn't create another entry in the history.
        m_index=-1;
    }
    const bool paused=m_status==2;
    choose(row,m_status==1);
    if(paused){resumeByRestart=true;setStatus(2);updateDevices();}
}
void Studio::seek(double time) {
    if(isLive(m_current) || m_current.isEmpty() || !std::isfinite(time)) return;
    m_position=std::clamp(time,0.,duration());
    if(m_loop && (m_position<m_a || m_position>=m_b)) {m_loop=false;emit rangeChanged();}
    emit positionChanged();
    if(m_status==1) startEngine();
    else {
        if(m_status==2) {sessionId=engine.stop();resumeByRestart=true;updateDevices();}
        previewSoon();
    }
    scheduleSave();
}
void Studio::setLoop(double a,double b,bool enabled) {
    bool was=m_loop;
    m_a=a<0?-1.:std::clamp(a,0.,duration());
    m_b=b<0?-1.:std::clamp(b,0.,duration());
    m_loop=enabled && m_a>=0 && m_b>m_a && m_b-m_a>=1./safeRate(m_current);
    if(enabled && !m_loop) emit message(trText("请将 B 点放在 A 点之后","Place B after A"));
    if(m_loop && (m_position<m_a || m_position>=m_b)) {m_position=m_a;emit positionChanged();}
    if(m_loop && sleepAtEnd)sleepAfter(0);
    if((was || m_loop) && m_status==1) startEngine();
    else if((was || m_loop) && m_status==2) {sessionId=engine.stop();resumeByRestart=true;updateDevices();}
    emit rangeChanged();scheduleSave();
}
void Studio::selectRange(double a,double b) {
    m_from=std::clamp(std::min(a,b),0.,duration());m_to=std::clamp(std::max(a,b),m_from,duration());
    selected.reset();emit regionChanged();emit selectionChanged();scheduleSave();
}
void Studio::mark(double at,double end,const QString &label) {
    if(m_current.isEmpty()) return;
    auto items=markers();
    Map record{{"from",at},{"to",std::max(at,end)},{"label",label.trimmed().isEmpty()?timeText(at,true):label.trimmed()}};
    if(selected && at==m_from && end==m_to) {
        record["metrics"]=selected->stats;
        record["options"]=selected->options;
    }
    items.append(record);
    std::stable_sort(items.begin(),items.end(),[](const QVariant &x,const QVariant &y){return number(x.toMap(),"from")<number(y.toMap(),"from");});
    annotations[id()]=items;emit markersChanged();scheduleSave();
}
void Studio::deleteMark(int index) {
    auto items=markers();if(index<0 || index>=items.size()) return;
    items.removeAt(index);annotations[id()]=items;emit markersChanged();scheduleSave();
}
void Studio::resetMeters() {
    ++meterRevision;engine.bus.discard();
    if(!m_status) previewSoon();
}
void Studio::previewSoon() {
    if(!m_status && !m_current.isEmpty() && !isLive(m_current)) previewTimer.start(90);
}
void Studio::openPreview() {
    if(m_status || isLive(m_current) || m_current.isEmpty()) return;
    if(previewJob) previewJob->cancelled=true;
    auto job=previewJob=std::make_shared<Job>();
    auto future=new QFutureWatcher<LivePtr>(this);
    connect(future,&QFutureWatcher<LivePtr>::finished,this,[this,future,job]{
        future->deleteLater();
        if(previewJob!=job || job->stop() || m_status) return;
        live=future->result();
        if(live) {live->title=displayName(m_current,english());live->position=m_position;}
        emit metersChanged();
    });
    future->setFuture(QtConcurrent::run(&workers,[job,t=m_current,pos=m_position,p=m_prefs,c=m_dsp]{
        return Monitor::preview(t,pos,p,c,job);
    }));
}
void Studio::onTick() {
    if(meterBusy)return;
    engine.bus.drain(samples);
    if(samples.empty()) return;
    // Only one frame is in flight. Slow analysis can skip visual refreshes
    // without losing audio samples or adding jobs to the GUI event queue.
    meterBusy=true;submittedRevision=meterRevision;
    meterJob.setFuture(QtConcurrent::run(&meterPool,[this,params=m_prefs,revision=meterRevision]{
        QElapsedTimer compute;compute.start();
        const auto &last=samples.back();
        if(revision!=workerRevision || last.epoch!=workerEpoch || !analyzer || analyzer->data->rate!=last.hz) {
            workerRevision=revision;workerEpoch=last.epoch;
            analyzer=std::make_unique<Monitor>(last.hz,params);
            analyzer->data->preview=false;
        } else analyzer->setOptions(params);
        int first=0;
        while(first<int(samples.size()) && samples[first].epoch!=last.epoch)++first;
        analyzer->feed(samples.data()+first,int(samples.size())-first);
        analyzer->measure();
        auto frame=std::make_shared<LiveData>(*analyzer->data);
        frame->values["computeMs"]=compute.nsecsElapsed()/1.e6;
        return frame;
    }));
}
}

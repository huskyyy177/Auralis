#include "Studio.h"
#include "Vst.h"
#include <QtConcurrent>

namespace audio {
bool Studio::trustedEffect(const QString &path) const {return Vst::permitted(path);}
bool Studio::vstReady() const {
    for(const auto &item:Vst::rack(m_dsp)) {
        auto x=item.toMap();
        if(flag(x,"on") && Vst::permitted(str(x.value("meta").toMap(),"path")))return true;
    }
    return false;
}
void Studio::pickEffect(const QString &url) {
    if(url.isEmpty()) {
        if(scanJob)scanJob->cancelled=true;
        ++m_pluginRequest;m_pluginBusy=false;
        emit dspChanged();return;
    }
    loadEffect(asPath(url),-1);
}
void Studio::loadEffect(const QString &file,int replace) {
    if(m_pluginBusy || file.isEmpty())return;
    if(replace<0 && Vst::rack(m_dsp).size()>=8) {
        emit message(trText("插件链最多 8 个实例","Up to 8 plugin instances"));return;
    }
    m_pluginBusy=true;emit dspChanged();
    auto rev=++m_pluginRequest;
    auto future=new QFutureWatcher<Map>(this);
    connect(future,&QFutureWatcher<Map>::finished,this,[this,future,rev,replace] {
        auto meta=future->result();future->deleteLater();
        if(rev!=m_pluginRequest)return;
        m_pluginBusy=false;
        if(meta.contains("error")) {
            emit dspChanged();
            notifyError(trText("无法载入效果器","Could not open effect")+" · "+str(meta,"error"));return;
        }
        auto chain=Vst::rack(m_dsp);
        Map row{{"key",newId()}};
        if(replace>=0 && replace<chain.size())row=chain.at(replace).toMap();
        row["meta"]=meta;row["on"]=true;row.remove("error");
        if(replace>=0 && replace<chain.size())chain[replace]=row;
        else chain.append(row);
        m_dsp["effects"]=chain;
        m_dsp["vst"]=true;
        Vst::normalize(m_dsp);
        rebuildDsp();scheduleSave();
        emit message(trText("已载入效果器","Effect loaded")+" · "+str(meta,"name"));
    });
    future->setFuture(QtConcurrent::run(&workers,[file,rate=dspRate()]{
        return Vst::inspect(file,rate);
    }));
}
void Studio::scanEffects(const QString &url) {
    if(m_pluginBusy)return;
    const QString dir=QFileInfo(asPath(url)).canonicalFilePath();
    if(!QFileInfo(dir).isDir() || dir.size()<4 || !QDir::isAbsolutePath(dir))return;
    scanJob=std::make_shared<Job>();
    const auto rev=++m_pluginRequest;
    m_pluginBusy=true;m_plugins.clear();emit dspChanged();
    auto *w=new QFutureWatcher<List>(this);
    connect(w,&QFutureWatcher<List>::finished,this,[this,w,rev]{
        const auto results=w->result();w->deleteLater();
        if(m_pluginRequest!=rev)return;
        m_pluginBusy=false;scanJob.reset();
        m_plugins=results;emit dspChanged();
        int success=0;
        for(auto item:results)success+=!item.toMap().contains("error");
        emit message(trText("插件扫描完成","Plugin scan complete")+" · "+QString::number(success)+" / "+QString::number(results.size()));
    });
    w->setFuture(QtConcurrent::run(&workers,[job=scanJob,dir,rate=dspRate()] {
        List out;
        QDirIterator it(dir,{"*.vst3","*.clap"},QDir::Files|QDir::NoSymLinks,QDirIterator::Subdirectories);
        while(!job->stop() && it.hasNext() && out.size()<256) {
            const auto file=it.next();
            const auto meta=Vst::inspect(file,rate);
            Map record{{"name",str(meta,"name",QFileInfo(file).completeBaseName())},{"path",file},
                       {"format",QFileInfo(file).suffix().toUpper()}};
            if(meta.contains("error"))record["error"]=meta.value("error");
            out.append(record);
        }
        return out;
    }));
}
void Studio::pluginValue(int index,const QString &id,double value) {
    auto chain=Vst::rack(m_dsp);
    if(index<0 || index>=chain.size() || !std::isfinite(value))return;
    auto key=str(chain.at(index).toMap(),"key");
    auto all=m_dsp.value("vstParams").toMap(),v=all.value(key).toMap();
    if(id.isEmpty())v.clear();
    else v[id]=std::clamp(value,0.,1.);
    all[key]=v;
    changeDsp("vstParams",all);
}
void Studio::saveEffectState(const QString &key,const QByteArray &data) {
    if(data.isEmpty()) {
        emit message(trText("插件未返回状态，已保留参数","No state returned. Parameter values are saved."));return;
    }
    auto chain=Vst::rack(m_dsp);
    for(auto &item:chain) {
        auto row=item.toMap();if(str(row,"key")!=key)continue;
        row["state"]=QString::fromLatin1(data.toBase64());
        item=row;m_dsp["effects"]=chain;scheduleSave();emit dspChanged();
        emit message(trText("插件状态已保存","Plugin state saved")+" · "+QString::number(data.size())+" B");
        return;
    }
}
void Studio::pluginIssue(const QString &error) {
    auto key=error.section('|',1,1),message=error.section('|',2);
    auto chain=Vst::rack(m_dsp);
    for(auto &item:chain) {
        auto row=item.toMap();if(str(row,"key")!=key)continue;
        row["on"]=false;row["error"]=message;item=row;
        m_dsp["effects"]=chain;
        if(!vstReady())m_dsp["vst"]=false;
        emit issueRecorded("Effect host","Slot bypassed after failure",0);
        // The failed slot is already dry with its original delay. Preserve
        // all healthy processors and their tails until the next rack edit.
        emit dspChanged();scheduleSave();
        notifyError(trText("插件异常，已单独旁路","Plugin failed and was bypassed")+" · "+str(row.value("meta").toMap(),"name")+" · "+message);
        return;
    }
}
void Studio::effect(const QString &action,int index,const Map &args) {
    auto chain=Vst::rack(m_dsp);
    if(index<0 || index>=chain.size() || m_pluginBusy)return;
    auto row=chain.at(index).toMap(),meta=row.value("meta").toMap();
    auto key=str(row,"key"),path=str(meta,"path");
    if(action=="reload" || (action=="enable" && !trustedEffect(path))) {
        loadEffect(path,index);return;
    }
    if(action=="enable" || action=="disable") {
        row["on"]=action=="enable";row.remove("error");chain[index]=row;
        if(action=="enable")m_dsp["vst"]=true;
    } else if(action=="remove")chain.removeAt(index);
    else if(action=="move")chain.move(index,std::clamp(integer(args,"to"),0,int(chain.size()-1)));
    else if(action=="clearState"){row.remove("state");chain[index]=row;}
    else if(action=="save") {
        if(!trustedEffect(path))return;
        if(m_status && !integer(m_device,"dsdMode") && flag(row,"on") && !flag(m_dsp,"bypass") && flag(m_dsp,"vst") && !isLive(m_current)) {
            if(m_status==1)pause();
            engine.snapshot(key);return;
        }
        auto params=m_dsp.value("vstParams").toMap().value(key).toMap();
        auto w=new QFutureWatcher<QByteArray>(this);
        m_pluginBusy=true;emit dspChanged();
        const auto rev=++m_pluginRequest;
        connect(w,&QFutureWatcher<QByteArray>::finished,this,[this,w,rev,key] {
            auto data=w->result();w->deleteLater();
            if(m_pluginRequest!=rev)return;
            m_pluginBusy=false;emit dspChanged();saveEffectState(key,data);
        });
        w->setFuture(QtConcurrent::run(&workers,[row,meta,params] {
            const int channels=std::clamp(integer(meta,"channels",2),2,8);
            Vst instance(row,std::clamp(integer(meta,"rate",48000),8000,768000),channels);
            if(!instance.error().isEmpty())return QByteArray{};
            instance.configure(params,{});
            Samples silent(64*channels);instance.process(silent.data(),64,channels,0.,1./48000);
            return instance.save();
        }));
        return;
    } else if(action=="curve") {
        auto automation=m_dsp.value("automation").toMap(),lanes=automation.value(key).toMap();
        const auto control=str(args,"id");
        lanes[control]=args.value("points").toList().mid(0,256);
        automation[key]=lanes;m_dsp["automation"]=automation;
        Vst::normalize(m_dsp);
        engine.setDsp(m_dsp);emit dspChanged();scheduleSave();return;
    } else return;
    m_dsp["effects"]=chain;
    Vst::normalize(m_dsp);rebuildDsp();scheduleSave();
}
}

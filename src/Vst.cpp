#include "Vst.h"
#include "../host/Channel.h"
#include <windows.h>
#include <QtConcurrent>
#include <spdlog/spdlog.h>
#include <algorithm>

namespace audio {
namespace {
using namespace bridge;
QMutex permissionLock;
QStringList allowed;
QString issue(int code) {
    switch(code) {
    case 1:return "VST3 · DLL / Windows x64";
    case 2:return "VST3 · Plugin factory";
    case 3:return "VST3 · IComponent";
    case 4:return "VST3 · Float32";
    case 5:return "VST3 · Audio bus layout";
    case 8:return "VST3 · State restore";
    case 6:return "VST3 · Sample rate";
    case 7:return "VST3 · process()";
    default:return "VST3 · Host stopped";
    }
}
}
struct Vst::State {
    HANDLE file=nullptr,go=nullptr,done=nullptr,process=nullptr,job=nullptr;
    Channel *mem=nullptr;
    int count=0;
    bool offline=false,valid=false;
    QString problem,uid,format="VST3";
    int channels=2,delay=0;
    bool automated=false,scan=false;
    struct Point {double time,value;};
    struct Param {QString id;double initial;int steps;std::vector<Point> curve;};
    std::vector<Param> params;
    bool awaitBlock(DWORD milliseconds) {
        HANDLE events[]={done,process};
        DWORD result=WaitForMultipleObjects(2,events,FALSE,milliseconds);
        if(result==WAIT_OBJECT_0 && !mem->status)return true;
        valid=false;
        problem=result==WAIT_TIMEOUT?QStringLiteral("VST3 · Timeout"):issue(result==WAIT_OBJECT_0?mem->status:0);
        return false;
    }
    bool launch(const QString &path,int rate,int ch,const QByteArray &state={}) {
        format=QFileInfo(path).suffix().toUpper();
        auto name=newId();
        auto label=(QStringLiteral("Local\\Auralis-")+name).toStdWString();
        file=CreateFileMappingW(INVALID_HANDLE_VALUE,nullptr,PAGE_READWRITE,0,sizeof(Channel),label.c_str());
        if(!file || GetLastError()==ERROR_ALREADY_EXISTS)return false;
        mem=static_cast<Channel*>(MapViewOfFile(file,FILE_MAP_ALL_ACCESS,0,0,sizeof(Channel)));
        if(!mem || path.size()>=pathSize)return false;
        const auto binary=QDir::toNativeSeparators(path).toStdWString();
        std::copy_n(binary.c_str(),binary.size()+1,mem->path);
        mem->parent=GetCurrentProcessId();mem->rate=rate;mem->offline=offline;
        mem->channels=std::clamp(ch,2,maxChannels);
        if(scan)mem->offline=2;
        if(state.size()>maxState){problem=issue(8);return false;}
        if(!state.isEmpty()){mem->length=uint32_t(state.size());std::memcpy(mem->state,state.data(),state.size());}
        go=CreateEventW(nullptr,FALSE,FALSE,(label+L"-go").c_str());
        done=CreateEventW(nullptr,FALSE,FALSE,(label+L"-done").c_str());
        if(!go || !done)return false;
        auto exe=QDir::toNativeSeparators(QCoreApplication::applicationDirPath()+"/AuralisVst.exe").toStdWString();
        auto command=L"\""+exe+L"\" "+name.toStdWString();
        STARTUPINFOW startup{sizeof(STARTUPINFOW)};
        startup.dwFlags=STARTF_USESHOWWINDOW;startup.wShowWindow=SW_HIDE;
        PROCESS_INFORMATION info{};
        if(!CreateProcessW(exe.c_str(),command.data(),nullptr,nullptr,FALSE,CREATE_NO_WINDOW|CREATE_SUSPENDED,
                          nullptr,nullptr,&startup,&info))return false;
        process=info.hProcess;
        job=CreateJobObjectW(nullptr,nullptr);
        if(job) {
            JOBOBJECT_EXTENDED_LIMIT_INFORMATION policy{};
            policy.BasicLimitInformation.LimitFlags=JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE;
            if(SetInformationJobObject(job,JobObjectExtendedLimitInformation,&policy,sizeof(policy)))
                AssignProcessToJobObject(job,process);
        }
        ResumeThread(info.hThread);CloseHandle(info.hThread);
        if(!awaitBlock(8000))return false;
        if(mem->channels<2 || mem->channels>maxChannels || (!scan && mem->channels>ch) || mem->latency>1048576) {
            problem=issue(5); return false;
        }
        channels=mem->channels;delay=mem->latency;
        count=std::clamp(int(mem->count),0,maxControls);
        params.reserve(count);
        for(int i=0;i<count;i++)params.push_back({QString::number(mem->params[i].id),mem->params[i].initial,mem->params[i].steps,{}});
        return valid=true;
    }
    ~State() {
        if(process) {
            if(valid) {mem->frames=0;SetEvent(go);}
            if(WaitForSingleObject(process,valid?350:50)==WAIT_TIMEOUT)TerminateProcess(process,1);
        }
        if(mem)UnmapViewOfFile(mem);
        for(auto h:{file,go,done,process,job})if(h)CloseHandle(h);
    }
};

QString Vst::resolve(const QString &input) {
    auto path=QFileInfo(input).canonicalFilePath();
    if(!path.endsWith(".vst3",Qt::CaseInsensitive) && !path.endsWith(".clap",Qt::CaseInsensitive))return {};
    if(QFileInfo(path).isDir())
        path=QFileInfo(path+"/Contents/x86_64-win/"+QFileInfo(path).fileName()).canonicalFilePath();
    if(!QFileInfo(path).isFile() || !(path.endsWith(".vst3",Qt::CaseInsensitive) || path.endsWith(".clap",Qt::CaseInsensitive)) ||
       path.size()<4 || path[1]!=':' || GetDriveTypeW((path.left(2)+"\\").toStdWString().c_str())==DRIVE_REMOTE)return {};
    return path;
}
bool Vst::permitted(const QString &file) {
    if(file.isEmpty())return false;
    QMutexLocker lock(&permissionLock);return allowed.contains(file);
}
Map Vst::inspect(const QString &path,int rate) {
    auto file=resolve(path);
    if(file.isEmpty())return {{"error","VST3 / CLAP · Local Windows x64 module"}};
    State d;
    d.scan=true;
    if(!d.launch(file,rate,2))return {{"error",(d.problem.isEmpty()?issue(0):d.problem).replace("VST3",d.format)}};
    auto &mem=*d.mem;
    List controls;
    for(int i=0;i<d.count;++i) {
        auto &p=mem.params[i];
        auto title=QString::fromUtf16(p.title,128).section(QChar(0),0,0);
        controls.append(Map{{"name",title},{"id",d.params[i].id},{"steps",p.steps},{"initial",d.params[i].initial}});
    }
    QMutexLocker lock(&permissionLock);
    if(!allowed.contains(file))allowed.append(file);
    return {{"path",file},{"name",QString::fromUtf8(mem.name,strnlen(mem.name,sizeof(mem.name)))},
            {"vendor",QString::fromUtf8(mem.vendor,strnlen(mem.vendor,sizeof(mem.vendor)))},
            {"controls",controls},{"latency",mem.latency},{"rate",rate},{"format",d.format},{"channels",d.channels}};
}
List Vst::rack(const Map &config) {return config.value("effects").toList();}
void Vst::normalize(Map &config) {
    List list=rack(config).mid(0,8);
    if(list.isEmpty() && !str(config,"vstPath").isEmpty()) {
        auto meta=config.value("vstMeta").toMap();
        meta["path"]=str(config,"vstPath");meta["format"]="VST3";
        list.append(Map{{"meta",meta},{"key","legacy"},{"on",true}});
        config["vstParams"]=Map{{"legacy",config.value("vstParams")}};
    }
    for(auto k:{"vstPath","vstMeta"})config.remove(k);
    QSet<QString> used;
    Map values,curves;
    bool enabled=false;
    List cleaned;
    for(const auto &item:list) {
        auto entry=item.toMap(),meta=entry.value("meta").toMap();
        if(str(meta,"path").isEmpty())continue;
        auto key=str(entry,"key");
        if(key.isEmpty() || key.size()>50 || used.contains(key))key=newId();
        used.insert(key);
        auto original=config.value("vstParams").toMap().value(key).toMap();
        auto lanes=config.value("automation").toMap().value(key).toMap();
        List controls=meta.value("controls").toList().mid(0,maxControls);
        Map data,automation;
        for(auto &row:controls) {
            auto x=row.toMap();auto id=str(x,"id");
            if(original.contains(id))data[id]=bounded(original,id,0.,0.,1.);
            if(!lanes.contains(id) || automation.size()>=32)continue;
            QMap<double,double> sorted;
            for(auto v:lanes.value(id).toList().mid(0,256)) {
                auto p=v.toMap();
                sorted[bounded(p,"time",0.,0.,86400.)]=bounded(p,"value",0.,0.,1.);
            }
            List points;
            for(auto p=sorted.cbegin();p!=sorted.cend();++p)points.append(Map{{"time",p.key()},{"value",p.value()}});
            if(!points.isEmpty())automation[id]=points;
        }
        meta["controls"]=controls;
        const bool allowedNow=permitted(str(meta,"path"));
        entry["key"]=key;entry["meta"]=meta;
        entry["on"]=allowedNow && flag(entry,"on",true);
        enabled|=flag(entry,"on");
        if(str(entry,"state").size()>4*((maxState+2)/3))entry.remove("state");
        values[key]=data;curves[key]=automation;
        cleaned.append(entry);
    }
    config["effects"]=cleaned;config["vstParams"]=values;config["automation"]=curves;
    if(!enabled)config["vst"]=false;
}
// Keep the dry path and its delay history outside the child process. A
// replacement can then warm up without moving any of the other channels.
struct Vst::Runtime {
    int rate=0,channels=2,capacity=0,cursor=0,warm=0,fade=0,attempts=0,restored=0;
    bool pending=false,processed=false;
    QString file,lastProblem;
    QByteArray saved;
    Map values,lanes;
    Samples history;
    QElapsedTimer retryWindow;
    QFuture<std::shared_ptr<State>> future;
    void reserve(int frames) {
        if(frames<=capacity)return;
        Samples next(size_t(frames)*channels);
        for(int i=0;i<capacity;++i)
            std::copy_n(history.data()+size_t((cursor+i)%capacity)*channels,channels,
                next.data()+size_t(frames-capacity+i)*channels);
        history.swap(next);capacity=frames;cursor=0;
    }
    void mix(float *input,int frames,int delay,const State &plugin) {
        const int fadeFrames=std::max(1,rate/100);
        for(int i=0;i<frames;++i) {
            float wet=plugin.valid?1.f:0.f;
            if(plugin.valid && warm>0){wet=0;--warm;}
            else if(plugin.valid && fade>0)wet=1.f-float(--fade)/fadeFrames;
            const int pos=cursor>=delay?cursor-delay:cursor-delay+capacity;
            for(int c=0;c<channels;++c) {
                auto &x=input[i*channels+c];
                const float dry=delay?history[pos*channels+c]:x;
                history[cursor*channels+c]=x;
                x=wet>0 && c<plugin.channels?std::lerp(dry,plugin.mem->output[c][i],wet):dry;
            }
            if(++cursor==capacity)cursor=0;
        }
    }
};
Vst::Vst(const Map &slot,int rate,int channels,bool offline):d(std::make_shared<State>()),live(std::make_unique<Runtime>()) {
    d->uid=str(slot,"key");d->offline=offline;
    live->rate=rate;live->channels=channels;
    live->file=str(slot.value("meta").toMap(),"path");
    live->saved=QByteArray::fromBase64(str(slot,"state").toLatin1());
    if(!permitted(live->file) || resolve(live->file)!=live->file)d->problem="VST3 · Select module";
    else if(!d->launch(live->file,rate,channels,live->saved) && d->problem.isEmpty())d->problem=issue(0);
    live->reserve(std::max(d->delay,std::min(65536,rate/4)));
}
Vst::~Vst()=default;
void Vst::recover() {
    if(d->offline || live->pending || d->valid)return;
    live->lastProblem=QString(d->problem).replace("VST3",d->format);
    if(!live->retryWindow.isValid() || live->retryWindow.elapsed()>30000) {
        live->retryWindow.start();live->attempts=0;
    }
    if(live->attempts>=1 || live->restored>=3)return;
    const auto file=live->file,key=d->uid;
    const auto saved=live->saved;
    int rate=live->rate,ch=live->channels;
    live->pending=true;++live->attempts;
    live->future=QtConcurrent::run([file,key,rate,ch,saved,reason=live->lastProblem]{
        spdlog::warn("Isolated effect {} failed ({}), restarting",key.toStdString(),reason.toStdString());
        auto child=std::make_shared<State>();child->uid=key;
        if(!Vst::permitted(file) || Vst::resolve(file)!=file)child->problem="VST3 · Permission changed";
        else if(!child->launch(file,rate,ch,saved) && child->problem.isEmpty())child->problem=issue(0);
        return child;
    });
}
void Vst::adopt() {
    if(!live->pending || !live->future.isFinished())return;
    live->pending=false;
    std::shared_ptr<State> replacement;
    try {replacement=live->future.result();}catch(...) {}
    live->future={};
    if(!replacement || !replacement->valid) {
        d->problem+=QStringLiteral(" · Restart failed");
        if(replacement)QThreadPool::globalInstance()->start([retired=std::move(replacement)]()mutable{retired.reset();});
        return;
    }
    d.swap(replacement);
    QThreadPool::globalInstance()->start([retired=std::move(replacement)]()mutable{retired.reset();});
    live->warm=d->delay;live->fade=std::max(1,live->rate/100);++live->restored;
    live->reserve(d->delay);
    configure(live->values,live->lanes);
}
QString Vst::error() const {
    return d->problem.isEmpty() || live->pending?QString():QStringLiteral("Effect|")+d->uid+"|"+QString(d->problem).replace("VST3",d->format);
}
int Vst::latency() const {return d->delay;}
Map Vst::status() const {
    return {{"latency",d->delay},{"channels",d->channels},{"recoveries",live->restored},
        {"recovering",live->pending || live->warm>0 || live->fade>0},{"bypassed",!d->valid},
        {"lastError",live->lastProblem}};
}
const QString &Vst::key() const {return d->uid;}
QByteArray Vst::save() {
    if(!d->valid)return {};
    d->mem->frames=-1;SetEvent(d->go);
    if(!d->awaitBlock(1600)){recover();return {};}
    if(!d->mem->length || d->mem->length>maxState)return {};
    live->saved=QByteArray(reinterpret_cast<char*>(d->mem->state),d->mem->length);
    return live->saved;
}
void Vst::configure(const Map &values,const Map &automation) {
    live->values=values;live->lanes=automation;
    if(!d->valid)return;
    d->automated=false;
    int i=0;
    for(auto &p:d->params) {
        d->mem->values[i++]=bounded(values,p.id,p.initial,0.,1.);
        p.curve.clear();
        for(auto point:automation.value(p.id).toList()) {
            const auto v=point.toMap();
            p.curve.push_back({number(v,"time"),bounded(v,"value",0.,0.,1.)});
        }
        d->automated|=!p.curve.empty();
    }
}
void Vst::process(float *pcm,int frames,int ch,double seconds,double step) {
    if(ch!=live->channels || !pcm || frames<=0)return;
    adopt();
    for(int offset=0;offset<frames;) {
        if(!d->valid) {live->mix(pcm+offset*ch,frames-offset,d->delay,*d);break;}
        auto &m=*d->mem;
        int n=std::min(d->automated?256:blockSize,frames-offset);
        const double at=std::max(0.,seconds+offset*step);
        m.projectFrame=std::llround(at*m.rate);
        if(d->automated)for(int i=0;i<d->count;++i) {
            auto &p=d->params[i];auto &v=p.curve;
            if(v.empty())continue;
            auto b=std::upper_bound(v.begin(),v.end(),at,[](double x,const State::Point &point){return x<point.time;});
            double x=b==v.begin()?v.front().value:b==v.end()?v.back().value:
                std::lerp((b-1)->value,b->value,(at-(b-1)->time)/(b->time-(b-1)->time));
            if(b!=v.end() && step>0 && b->time<at+n*step)n=std::min(n,std::max(1,int(std::llround((b->time-at)/step))));
            m.values[i]=p.steps>0?std::round(x*p.steps)/p.steps:x;
        }
        float *p=pcm+offset*ch;
        for(int c=0;c<d->channels;c++)for(int i=0;i<n;i++)m.input[c][i]=p[i*ch+c];
        m.frames=n;
        SetEvent(d->go);
        if(d->awaitBlock(d->offline?3000:40)) {
            if(m.latency>1048576 || m.channels!=d->channels) {d->problem=issue(5);d->valid=false;}
            if(d->valid && int(m.latency)!=d->delay) {
                if(d->offline && live->processed) {
                    d->problem="VST3 · Latency changed during offline processing";d->valid=false;
                } else {
                    d->delay=int(m.latency);
                    live->reserve(d->delay);
                    if(live->warm)live->warm=d->delay;
                }
            }
            for(int c=0;c<d->channels && d->valid;++c)for(int i=0;i<n;++i)if(!std::isfinite(m.output[c][i])) {
                d->valid=false;d->problem=QStringLiteral("VST3 · Non-finite output");break;
            }
        }
        live->mix(p,n,d->delay,*d);
        live->processed=true;
        if(!d->valid)recover();
        offset+=n;
    }
}
}

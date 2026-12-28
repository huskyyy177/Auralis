#include "Studio.h"
#include "../sdk/auralis_analysis.h"
#include <QDesktopServices>
#include <QtConcurrent>
#include <windows.h>
#include <cstring>

namespace audio {
namespace {
Map problem(const QString &text) {return {{"error",text}};}
bool localPathOnly(const QString &path) {
    if(!QRegularExpression("^[a-zA-Z]:/[^:]+$").match(QDir::fromNativeSeparators(path)).hasMatch())return false;
    auto type=GetDriveTypeW((path.left(2)+"\\").toStdWString().c_str());
    return type==DRIVE_FIXED || type==DRIVE_REMOVABLE;
}
bool numeric(const QVariant &v) {
    auto t=v.typeId();
    return (t==QMetaType::Int || t==QMetaType::Double || t==QMetaType::LongLong) && std::isfinite(v.toDouble());
}
bool label(const QString &s,int limit=96) {
    return !s.trimmed().isEmpty() && s.size()<=limit && !s.contains(QRegularExpression("[\\x00-\\x1f<>]"));
}
Map decodeResult(const QByteArray &bytes) {
    const auto doc=QJsonDocument::fromJson(bytes);
    if(!doc.isObject())return problem("Analyzer returned invalid JSON");
    const auto json=doc.object();
    const auto metrics=json.value("metrics").toArray(),points=json.value("series").toArray();
    if(json.value("protocol").toInt()!=1 || metrics.size()>128 || points.size()>8192 || (metrics.isEmpty() && points.isEmpty()))
        return problem("Analyzer result does not match protocol 1");
    List fields,series;
    for(const auto &v:metrics) {
        const auto m=v.toObject();
        auto name=m.value("name").toString(),unit=m.value("unit").toString();
        if(!label(name) || (!unit.isEmpty() && !label(unit,24)) || !m.value("value").isDouble())return problem("Invalid analyzer metric");
        fields.append(Map{{"name",name},{"value",m.value("value").toDouble()},{"unit",unit}});
    }
    auto name=json.value("label").toString(),unit=json.value("unit").toString();
    if((!name.isEmpty() && !label(name)) || (!unit.isEmpty() && !label(unit,24)))return problem("Invalid analyzer labels");
    double prior=-1;
    const bool frequency=json.value("axis").toString()=="hz";
    QString axis=frequency?"hz":"time";
    for(const auto &v:points) {
        auto row=v.toObject();const auto x=row.value(axis).toDouble(-1);
        if(!row.value("value").isDouble() || x<=prior || x<0 || (frequency && x<=0))return problem("Invalid or unordered analyzer series");
        prior=x;
        Map point{{axis,x},{"value",row.value("value").toDouble()}};
        if(row.value("second").isDouble())point["second"]=row.value("second").toDouble();
        series.append(point);
    }
    return {{"metrics",fields},{"series",series},{"label",name},{"unit",unit},{"axis",axis},{"protocol",1}};
}
struct ProcessGroup {
    HANDLE handle=nullptr;
    ~ProcessGroup(){if(handle)CloseHandle(handle);}
    bool bind(qint64 pid) {
        handle=CreateJobObjectW(nullptr,nullptr);
        JOBOBJECT_EXTENDED_LIMIT_INFORMATION lim{};
        lim.BasicLimitInformation.LimitFlags=JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE|JOB_OBJECT_LIMIT_PROCESS_MEMORY|JOB_OBJECT_LIMIT_ACTIVE_PROCESS;
        lim.BasicLimitInformation.ActiveProcessLimit=1;
        lim.ProcessMemoryLimit=SIZE_T(1536)*1024*1024;
        if(!handle || !SetInformationJobObject(handle,JobObjectExtendedLimitInformation,&lim,sizeof lim))return false;
        auto process=OpenProcess(PROCESS_SET_QUOTA|PROCESS_TERMINATE,FALSE,DWORD(pid));
        if(!process)return false;
        bool ok=AssignProcessToJobObject(handle,process);
        CloseHandle(process);
        return ok;
    }
};
Map runProcess(Map track,const Map &manifest,const Map &params,double start,double seconds,const JobPtr &job) {
    const int ch=std::max(1,integer(track,"channels",2));
    if(ch>AURALIS_MAX_CHANNELS)return problem("Analyzer supports up to 24 channels");
    Reader src;
    track["preserveChannels"]=true;
    if(!src.open(track,0,start,[job]{return job->stop();},ch))return problem(src.error());
    qint64 expected=qRound64((seconds>0?seconds:std::max(0.,number(track,"duration")-start))*src.rate());
    auto limit=seconds>0?expected:std::numeric_limits<qint64>::max();
    ProcessGroup group;
    QProcess child;
    child.setCreateProcessArgumentsModifier([](QProcess::CreateProcessArguments *args){args->flags|=CREATE_NO_WINDOW;});
    child.setWorkingDirectory(QFileInfo(str(manifest,"file")).absolutePath());
    child.start(str(manifest,"file"),QStringList{});
    if(!child.waitForStarted(5000))return problem(child.errorString());
    auto stop=[&](QString why){
        if(child.state()!=QProcess::NotRunning){child.kill();child.waitForFinished(1500);}
        return problem(why);
    };
    if(!group.bind(child.processId()))return stop("Cannot assign analyzer process limits");
    AuralisAnalysisHeader header{};
    std::memcpy(header.magic,AURALIS_MAGIC,8);
    header.version=AURALIS_ANALYSIS_VERSION;header.header_size=sizeof header;
    header.channels=uint32_t(ch);header.sample_rate=uint32_t(src.rate());header.block_frames=AURALIS_MAX_FRAMES;
    header.parameter_count=uint32_t(params.size());header.expected_frames=uint64_t(expected);header.start_seconds=start;
    auto send=[&](const void *ptr,qint64 n){return child.write(static_cast<const char*>(ptr),n)==n;};
    if(!send(&header,sizeof header))return stop("Analyzer header write failed");
    for(auto it=params.begin();it!=params.end();++it) {
        AuralisParameter item{};
        strncpy_s(item.name,it.key().toLatin1().constData(),_TRUNCATE);item.value=it.value().toDouble();
        if(!send(&item,sizeof item))return stop("Analyzer parameter write failed");
    }
    Samples pcm(ch*AURALIS_MAX_FRAMES);
    QByteArray output;
    qint64 done=0,diagnosticBytes=0;
    auto collect=[&] {
        output+=child.readAllStandardOutput();diagnosticBytes+=child.readAllStandardError().size();
        return output.size()<=1024*1024 && diagnosticBytes<=1024*1024;
    };
    QElapsedTimer stall;stall.start();
    while(!job->checkpoint() && done<limit) {
        const int n=src.read(pcm.data(),int(std::min<qint64>(header.block_frames,limit-done)));
        if(n<=0)break;
        const auto length=uint32_t(n);
        if(!send(&length,4) || !send(pcm.data(),qint64(n)*ch*4))return stop("Analyzer disconnected");
        stall.restart();
        while(child.bytesToWrite()>512*1024) {
            if(job->stop())return stop("Cancelled");
            if(child.waitForBytesWritten(50))stall.restart();
            if(stall.elapsed()>15000 || child.state()==QProcess::NotRunning)return stop("Analyzer stopped reading PCM");
            if(!collect())return stop("Analyzer output exceeded 1 MiB");
        }
        if(!collect() || !output.isEmpty())return stop("Unexpected analyzer output before EOF");
        done+=n;
        if(expected)job->percent=int(std::min(95.,95.*done/expected));
    }
    if(job->stop())return stop("Cancelled");
    if(!src.error().isEmpty() || !done)return stop(src.error().isEmpty()?"No samples":src.error());
    uint32_t end=0;
    if(!send(&end,4))return stop("Analyzer disconnected before EOF");
    child.closeWriteChannel();stall.restart();
    while(child.state()!=QProcess::NotRunning) {
        if(job->stop())return stop("Cancelled");
        child.waitForFinished(50);
        if(stall.elapsed()>60000)return stop("Analyzer timed out");
        if(!collect())return stop("Analyzer output exceeded 1 MiB");
    }
    if(!collect() || child.exitStatus()!=QProcess::NormalExit || child.exitCode())
        return problem(QString("Analyzer process failed (%1)").arg(child.exitCode()));
    auto result=decodeResult(output);
    result.insert(Map{{"frames",done},{"trackId",str(track,"id")},{"from",start},{"to",start+double(done)/src.rate()},
        {"rate",src.rate()},{"channels",ch},{"pluginId",str(manifest,"id")},{"name",str(manifest,"name")},
        {"version",str(manifest,"version")},{"parameters",params}});
    return result;
}
}

Map Studio::inspectAnalyzer(const QString &url) const {
    auto path=asPath(url);
    if(!localPathOnly(path))return problem("Select a local analyzer.json file");
    auto info=QFileInfo(path);
    auto local=info.canonicalFilePath();
    if(!localPathOnly(local) || !info.isFile() || info.suffix().toLower()!="json" || info.size()>65536)return problem("Invalid analyzer manifest");
    QFile f(local);
    if(!f.open(QIODevice::ReadOnly))return problem(f.errorString());
    auto m=fromJson(f.read(65536));
    auto id=str(m,"id"),name=str(m,"name"),entry=str(m,"executable"),version=str(m,"version");
    if(integer(m,"protocol")!=1 || !QRegularExpression("^[a-zA-Z][a-zA-Z0-9._-]{1,63}$").match(id).hasMatch() ||
        !QRegularExpression("^[a-zA-Z0-9_-][a-zA-Z0-9._ -]{0,112}\\.exe$",QRegularExpression::CaseInsensitiveOption).match(entry).hasMatch() ||
        !label(name) || !label(version,24))return problem("Unsupported analyzer manifest");
    QFileInfo file(info.canonicalPath()+"/"+entry);
    if(!file.isFile() || !localPathOnly(file.canonicalFilePath()) || file.isSymLink() || file.canonicalPath()!=info.canonicalPath())
        return problem("Analyzer must be a local executable beside its manifest");
    List parameters;
    QSet<QString> seen;
    const auto rows=m.value("parameters").toList();
    if(rows.size()>AURALIS_MAX_PARAMETERS)return problem("Too many parameters");
    for(const auto &item:rows) {
        auto p=item.toMap();
        auto key=str(p,"id"),unit=str(p,"unit");
        if(!QRegularExpression("^[A-Za-z][A-Za-z0-9_]{0,46}$").match(key).hasMatch() || seen.contains(key) ||
            !label(str(p,"label"),64) || (!unit.isEmpty() && !label(unit,16)) || !numeric(p["min"]) || !numeric(p["max"]) || !numeric(p["default"]) ||
            number(p,"min")< -1.e9 || number(p,"max")>1.e9 || number(p,"min")>number(p,"default") || number(p,"max")<number(p,"default"))
            return problem("Invalid analyzer parameter");
        seen.insert(key);
        parameters.append(Map{{"id",key},{"label",str(p,"label")},{"zhLabel",label(str(p,"zhLabel"))?str(p,"zhLabel"):str(p,"label")},
            {"unit",unit},{"min",p["min"]},{"max",p["max"]},{"default",p["default"]}});
    }
    return {{"id",id},{"name",name},{"zhName",label(str(m,"zhName"))?str(m,"zhName"):name},{"protocol",1},{"version",version},
        {"parameters",parameters},{"file",file.canonicalFilePath()},{"manifest",local},{"bytes",file.size()},
        {"modified",file.lastModified().toMSecsSinceEpoch()},{"manifestModified",info.lastModified().toMSecsSinceEpoch()}};
}
void Studio::readAnalyzers() {
    auto sample=inspectAnalyzer(QCoreApplication::applicationDirPath()+"/analyzers/dynamics/analyzer.json");
    if(str(sample,"id")=="auralis.dynamics" && QFileInfo(str(sample,"file")).fileName()=="AuralisDynamics.exe") {
        sample["bundled"]=true;installed.append(sample);
    }
    QFile file(directory+"/analyzers.json");
    if(!file.open(QIODevice::ReadOnly) || file.size()>1024*1024)return;
    const auto known=QJsonDocument::fromJson(file.readAll()).array().toVariantList();
    for(const auto &v:known.mid(0,32)) {
        const auto m=v.toMap();
        auto item=inspectAnalyzer(str(m,"manifest"));
        if(!item.contains("error") && !str(item,"id").startsWith("auralis.") && item==m)installed.append(item);
    }
}
void Studio::saveAnalyzers() {
    List custom;
    for(const auto &v:std::as_const(installed))if(!flag(v.toMap(),"bundled"))custom.append(v);
    if(!writeBytes(directory+"/analyzers.json",QJsonDocument::fromVariant(custom).toJson()))notifyError("Cannot save analyzer choices");
    emit analyzersChanged();
}
void Studio::registerAnalyzer(const Map &manifest) {
    const auto current=inspectAnalyzer(str(manifest,"manifest"));
    const auto key=str(current,"id");
    if(current!=manifest || current.contains("error") || key.startsWith("auralis.") || installed.size()>=33) {
        notifyError(trText("插件不可用，或清单已变化","Analyzer unavailable or manifest changed"));return;
    }
    installed.removeIf([&](const QVariant &v){return str(v.toMap(),"id")==key;});
    installed.append(current);saveAnalyzers();
}
void Studio::unregisterAnalyzer(const QString &key) {
    installed.removeIf([&](const QVariant &v){return str(v.toMap(),"id")==key && !flag(v.toMap(),"bundled");});
    saveAnalyzers();
}
void Studio::openSdk() {
    auto path=QCoreApplication::applicationDirPath()+"/sdk";
#ifdef AURALIS_QA
    if(!QDir(path).exists())path=QDir::current().absoluteFilePath("sdk");
#endif
    QDesktopServices::openUrl(QUrl::fromLocalFile(path));
}
Map Studio::runAnalyzer(const QString &uid,const Map &options) {
    if(task || isLive(m_current) || m_current.isEmpty() || blind())return problem("Choose an idle local source");
    Map analyzer;
    for(const auto &v:std::as_const(installed))if(str(v.toMap(),"id")==uid){analyzer=v.toMap();break;}
    if(analyzer.isEmpty())return problem("Select a registered analyzer");
    analyzer.remove("bundled");
    if(analyzer!=inspectAnalyzer(str(analyzer,"manifest")))return problem("Analyzer changed. Review it locally first.");
    auto input=options.value("parameters").toMap();
    Map settings;
    for(const auto &item:analyzer.value("parameters").toList()) {
        auto p=item.toMap();auto key=str(p,"id");
        auto v=input.contains(key)?input.take(key):p["default"];
        if(!numeric(v) || v.toDouble()<number(p,"min") || v.toDouble()>number(p,"max"))return problem("Parameter out of range: "+key);
        settings[key]=v;
    }
    if(!input.isEmpty())return problem("Unknown analyzer parameter");
    auto from=bounded(options,"from",0.,0.,864000.),duration=bounded(options,"duration",0.,0.,864000.);
    if(!beginJob("extension"))return problem("Analyzer busy");
    const auto source=m_current;
    auto job=task;
    auto *future=new QFutureWatcher<Map>(this);
    connect(future,&QFutureWatcher<Map>::finished,this,[this,future,source,job]{
        auto result=future->result();future->deleteLater();
        if(!job->stop() && !result.contains("error")) {
            if(id()!=str(source,"id") || blind())result["error"]="Active source changed";
            else {
                m_extension=result;m_extension["ticket"]=m_task.value("ticket");emit extensionChanged();
            }
        }
        if(str(result,"error").startsWith("Analyzer process failed") || str(result,"error").contains("timed out"))
            emit issueRecorded("Analysis plug-in","Worker exit or timeout",0);
        finishJob(str(result,"error"));
    });
    future->setFuture(QtConcurrent::run(&workers,[=]{
        try{return runProcess(source,analyzer,settings,from,duration,job);}
        catch(const std::exception &e){return problem(QString::fromUtf8(e.what()));}
    }));
    return m_task;
}
}

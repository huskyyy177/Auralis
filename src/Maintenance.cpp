#include "Maintenance.h"
#include <QDesktopServices>
#include <QNetworkReply>
#include <windows.h>
#include <cstdio>

namespace audio {
namespace {
constexpr auto releasesUrl="https://github.com/huskyyy177/Auralis/releases";
constexpr auto api="https://api.github.com/repos/huskyyy177/Auralis/releases/latest";
constexpr auto pattern="incident-*.json";
static wchar_t crashFile[32768]{};
static char build[48]{};
static LONG entered=0;

// Exception path uses only preallocated storage and Windows/CRT functions.
// Exclude the library, user name, workspace, audio samples and process memory.
bool recordCrash(DWORD code,void *pc) noexcept {
    if(!crashFile[0] || InterlockedExchange(&entered,1))return false;
    SYSTEMTIME when{};
    GetSystemTime(&when);
    MEMORY_BASIC_INFORMATION memory{};
    VirtualQuery(pc,&memory,sizeof memory);
    char path[1024]{},module[160]{};
    GetModuleFileNameA(static_cast<HMODULE>(memory.AllocationBase),path,sizeof path-1);
    auto leaf=std::strrchr(path,'\\');
    leaf=leaf?leaf+1:path;
    for(int i=0;leaf[i] && i<sizeof(module)-1;++i) {
        char c=leaf[i];
        module[i]=(c>='a' && c<='z') || (c>='A' && c<='Z') || (c>='0' && c<='9') || c=='_' || c=='.' || c=='-'?c:'_';
    }
    const auto offset=memory.AllocationBase?reinterpret_cast<uintptr_t>(pc)-reinterpret_cast<uintptr_t>(memory.AllocationBase):0;
    char data[1024]{};
    int n=_snprintf_s(data,sizeof data,_TRUNCATE,
        "{\"schema\":1,\"utc\":\"%04u-%02u-%02uT%02u:%02u:%02uZ\",\"version\":\"%s\",\"component\":\"Auralis\","
        "\"kind\":\"unhandled exception\",\"code\":\"0x%08lX\",\"module\":\"%s\",\"offset\":\"0x%llX\",\"thread\":%lu}\r\n",
        when.wYear,when.wMonth,when.wDay,when.wHour,when.wMinute,when.wSecond,build,code,module,
        static_cast<unsigned long long>(offset),GetCurrentThreadId());
    HANDLE f=CreateFileW(crashFile,GENERIC_WRITE,FILE_SHARE_READ,nullptr,CREATE_NEW,FILE_ATTRIBUTE_NORMAL,nullptr);
    if(f==INVALID_HANDLE_VALUE)return false;
    DWORD size=0;
    const bool saved=n>0 && WriteFile(f,data,n,&size,nullptr) && int(size)==n;
    FlushFileBuffers(f);CloseHandle(f);
    return saved;
}
LONG WINAPI unhandled(EXCEPTION_POINTERS *record) {
    if(record && record->ExceptionRecord)recordCrash(record->ExceptionRecord->ExceptionCode,record->ExceptionRecord->ExceptionAddress);
    return EXCEPTION_CONTINUE_SEARCH;
}
QFileInfoList reports(const QString &root) {
    return QDir(root+"/Crashes").entryInfoList({pattern},QDir::Files|QDir::NoSymLinks,QDir::Time);
}
}
void Maintenance::installCrashHandler(const QString &data) {
    if(!QDir().mkpath(data+"/Crashes"))return;
    const auto target=QDir::toNativeSeparators(data+"/Crashes/incident-"+newId()+".json");
    if(target.size()>=std::size(crashFile))return;
    wcscpy_s(crashFile,target.toStdWString().c_str());
    strncpy_s(build,QCoreApplication::applicationVersion().toLatin1().constData(),_TRUNCATE);
    SetUnhandledExceptionFilter(unhandled);
}
#ifdef AURALIS_QA
bool Maintenance::syntheticReport() {
    bool ok=recordCrash(0xe0420001,reinterpret_cast<void*>(&unhandled));
    InterlockedExchange(&entered,0);return ok;
}
#endif
Maintenance::Maintenance(const QString &data,bool desktop):root(data) {
    prune();
    QFile prefs(data+"/releases.json");
    Map saved;
    if(prefs.open(QIODevice::ReadOnly))saved=fromJson(prefs.read(8192));
    autoCheck=flag(saved,"automatic");
    state={{"checking",false},{"checked",saved.value("checked")},{"tag",saved.value("tag")},{"source",releasesUrl}};
    if(!str(saved,"tag").isEmpty()) {
        auto recent=releaseState(QJsonDocument(QJsonObject{{"tag_name",str(saved,"tag")}}).toJson(),QCoreApplication::applicationVersion());
        if(!recent.contains("error"))state.insert(recent);
    }
    if(desktop) {
        auto task=new QTimer(this);task->setInterval(3600000);
        auto trigger=[this]{
            if(!autoCheck)return;
            auto last=QDateTime::fromString(str(state,"checked"),Qt::ISODate);
            const auto now=QDateTime::currentDateTimeUtc();
            if(!last.isValid() || last>now || last.secsTo(now)>=86400)check();
        };
        connect(task,&QTimer::timeout,this,trigger);task->start();
        QTimer::singleShot(8000,this,trigger);
    }
}
void Maintenance::save() const {
    writeBytes(root+"/releases.json",serial({{"checked",state.value("checked")},{"tag",state.value("tag")},{"automatic",autoCheck}}).toUtf8());
}
void Maintenance::setAutomatic(bool on) {
    if(on==autoCheck)return;
    autoCheck=on;save();emit changed();
    if(on)check();
}
Map Maintenance::releaseState(const QByteArray &body,const QString &version) {
    auto r=fromJson(body);
    auto tag=str(r,"tag_name");
    static const QRegularExpression stable("^v?([0-9]{1,6}\\.[0-9]{1,6}\\.[0-9]{1,6})$");
    auto match=stable.match(tag);
    if(flag(r,"draft") || flag(r,"prerelease") || !match.hasMatch())return {{"error","Invalid or prerelease version"}};
    const auto latest=QVersionNumber::fromString(match.captured(1));
    auto current=QVersionNumber::fromString(version);
    if(current.isNull())return {{"error","Unknown local version"}};
    return {{"tag",tag},{"available",QVersionNumber::compare(latest.normalized(),current.normalized())>0},
        {"url",QString(releasesUrl)+"/tag/"+tag}};
}
void Maintenance::check() {
    if(flag(state,"checking"))return;
    state["checking"]=true;state.remove("error");state.remove("empty");emit changed();
    // GitHub keeps /latest pointed at the current stable release. Inspect
    // just the Location header, without downloading release notes or assets.
    QNetworkRequest head{QUrl(QString(releasesUrl)+"/latest")};
    head.setAttribute(QNetworkRequest::RedirectPolicyAttribute,QNetworkRequest::ManualRedirectPolicy);
    head.setHeader(QNetworkRequest::UserAgentHeader,"Auralis/"+QCoreApplication::applicationVersion());
    head.setTransferTimeout(12000);
    auto *redirect=client.head(head);
    connect(redirect,&QNetworkReply::finished,this,[this,redirect]{
        const auto location=redirect->attribute(QNetworkRequest::RedirectionTargetAttribute).toUrl();
        const auto link=redirect->url().resolved(location);
        redirect->deleteLater();
        static const QString prefix="/huskyyy177/Auralis/releases/tag/";
        if(redirect->error()!=QNetworkReply::NoError || link.scheme()!="https" || link.host()!="github.com" ||
            link.port(443)!=443 || !link.path().startsWith(prefix)) {checkApi();return;}
        auto result=releaseState(QJsonDocument(QJsonObject{{"tag_name",link.path().mid(prefix.size())}}).toJson(),QCoreApplication::applicationVersion());
        if(result.contains("error")){checkApi();return;}
        state.insert(result);state["checking"]=false;
        state["checked"]=QDateTime::currentDateTimeUtc().toString(Qt::ISODate);
        if(flag(result,"available"))emit notifyUpdate(str(result,"tag"));
        save();emit changed();
    });
}
void Maintenance::checkApi() {
    QNetworkRequest request(QUrl(QString::fromLatin1(api)));
    request.setRawHeader("Accept","application/vnd.github+json");
    request.setHeader(QNetworkRequest::UserAgentHeader,"Auralis/"+QCoreApplication::applicationVersion());
    request.setAttribute(QNetworkRequest::RedirectPolicyAttribute,QNetworkRequest::SameOriginRedirectPolicy);
    request.setTransferTimeout(15000);
    auto *reply=client.get(request);
    reply->setReadBufferSize(1048577);
    connect(reply,&QIODevice::readyRead,reply,[reply]{if(reply->bytesAvailable()>1048576)reply->abort();});
    connect(reply,&QNetworkReply::finished,this,[this,reply]{
        const int status=reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        reply->deleteLater();
        state["checking"]=false;
        state["checked"]=QDateTime::currentDateTimeUtc().toString(Qt::ISODate);
        if(status==404) {
            state.remove("tag");state.remove("url");state["empty"]=true;state["available"]=false;
        } else if(status==403 || status==429)state["error"]="GitHub · HTTP "+QString::number(status)+" · try again later";
        else if(status!=200 || reply->error()!=QNetworkReply::NoError)state["error"]=reply->errorString().left(280);
        else {
            auto result=releaseState(reply->readAll(),QCoreApplication::applicationVersion());
            state.insert(result);
            if(flag(result,"available"))emit notifyUpdate(str(result,"tag"));
        }
        save();emit changed();
    });
}
void Maintenance::releases() const {
    QDesktopServices::openUrl(QUrl(str(state,"url",releasesUrl)));
}
void Maintenance::prune() const {
    const auto files=reports(root);
    for(qsizetype i=20;i<files.size();++i) {
        static QRegularExpression own("^incident-[a-fA-F0-9-]{36}\\.json$");
        if(own.match(files.at(i).fileName()).hasMatch())QFile::remove(files.at(i).absoluteFilePath());
    }
}
void Maintenance::incident(const QString &source,const QString &kind,int code) {
    const auto utc=QDateTime::currentDateTimeUtc().toString(Qt::ISODate);
    Map row{{"schema",1},{"utc",utc},{"version",QCoreApplication::applicationVersion()},
        {"component",source.left(48)},{"kind",kind.left(96)},{"code",code}};
    if(writeBytes(root+"/Crashes/incident-"+newId()+".json",QJsonDocument::fromVariant(row).toJson())) {
        prune();emit incidentsChanged();
    }
}
List Maintenance::crashes() const {
    List results;
    for(const auto &item:reports(root).mid(0,20)) {
        QFile f(item.absoluteFilePath());
        if(f.open(QIODevice::ReadOnly) && f.size()<=8192) {
            auto m=fromJson(f.readAll());
            if(integer(m,"schema")==1)results.append(m);
        }
    }
    return results;
}
QString Maintenance::report(int index) const {
    auto items=crashes();
    if(index<0 || index>=items.size())return {};
    return QString::fromUtf8(QJsonDocument::fromVariant(items.at(index)).toJson());
}
void Maintenance::showCrashes() const {
    QDesktopServices::openUrl(QUrl::fromLocalFile(root+"/Crashes"));
}
}

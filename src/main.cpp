#include "Plot.h"
#include "LyricText.h"
#ifndef AURALIS_LITE
#include "LocalAI.h"
#include "Control.h"
#endif
#include "Maintenance.h"
#include "AsioPort.h"
#include "SystemControls.h"
#include <QtGui/QGuiApplication>
#include <QtGui/QFontDatabase>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QQuickStyle>
#include <QQuickWindow>
#include <QQuickGraphicsConfiguration>
#include <QIcon>
#include <windows.h>
#include <dwmapi.h>
#include <dbt.h>
#include <spdlog/spdlog.h>
#include <spdlog/sinks/rotating_file_sink.h>
extern "C" {
#include <libavformat/avformat.h>
#include <libavutil/log.h>
}
#ifdef AURALIS_QA
#include "Inspection.h"
#endif

namespace {
using namespace audio;
void qtLog(QtMsgType type,const QMessageLogContext &,const QString &s) {
    auto utf=s.toUtf8();
    if(type==QtWarningMsg) spdlog::warn("{}",utf.constData());
    else if(type==QtCriticalMsg || type==QtFatalMsg) spdlog::error("{}",utf.constData());
    else if(type==QtInfoMsg) spdlog::info("{}",utf.constData());
#ifdef AURALIS_QA
    std::fprintf(stderr,"%s\n",utf.constData());
    std::fflush(stderr);
#endif
}
void styleWindow(QWindow *w,const Map &prefs) {
    if(!w || !w->isVisible()) return;
    auto hwnd=reinterpret_cast<HWND>(w->winId());
    BOOL dark=integer(prefs,"theme")!=1;
    DwmSetWindowAttribute(hwnd,20,&dark,sizeof(dark));
    auto bg=flag(prefs,"highContrast")?(dark?RGB(0,0,0):RGB(255,255,255)):(dark?RGB(18,23,29):RGB(239,244,248));
    DwmSetWindowAttribute(hwnd,35,&bg,sizeof(bg));
}
class WindowsKeys final:public QAbstractNativeEventFilter {
    Studio &desk;
    QTimer changed;
    bool hot=false;
public:
    WindowsKeys(Studio &s):desk(s) {
        changed.setSingleShot(true);changed.setInterval(800);
        QObject::connect(&changed,&QTimer::timeout,&desk,&Studio::refreshDevices);
        refresh();
    }
    void refresh() {
        bool enabled=flag(desk.prefs(),"hotkeys");
        if(hot==enabled)return;
        if(hot) for(int i=0;i<4;++i) UnregisterHotKey(nullptr,0x5620+i);
        hot=enabled;
        if(hot) {
            int i=0;bool ok=true;
            for(int key:{VK_SPACE,VK_LEFT,VK_RIGHT,VK_DOWN}) if(!RegisterHotKey(nullptr,0x5620+i++,MOD_NOREPEAT|MOD_CONTROL|MOD_ALT,key)) ok=false;
            if(!ok) desk.showMessage(desk.trText("部分全局快捷键已被占用","Some global shortcuts are in use"));
        }
    }
    bool nativeEventFilter(const QByteArray &,void *message,qintptr *) override {
        auto *m=static_cast<MSG*>(message);
        if(SystemControls::handle(desk,message))return true;
        if(m->message==EndpointMonitor::message) {changed.start();return true;}
        if(m->message==WM_DEVICECHANGE && (m->wParam==DBT_DEVNODES_CHANGED || m->wParam==DBT_DEVICEARRIVAL || m->wParam==DBT_DEVICEREMOVECOMPLETE)) changed.start();
        if(hot && m->message==WM_HOTKEY && m->wParam>=0x5620 && m->wParam<=0x5623) {
            switch(m->wParam-0x5620) {
            case 0:desk.toggle();break; case 1:desk.next(-1);break; case 2:desk.next(1);break; case 3:desk.stop();break;
            }
            return true;
        }
        return false;
    }
    ~WindowsKeys() override {if(hot)for(int i=0;i<4;i++)UnregisterHotKey(nullptr,0x5620+i);}
};
}
int main(int argc,char **argv) {
    using namespace audio;
#ifdef AURALIS_LITE
    QCoreApplication::setApplicationName("Auralis Lite");
#else
    QCoreApplication::setApplicationName("Auralis");
#endif
    QCoreApplication::setOrganizationName("Auralis");
    QCoreApplication::setApplicationVersion(AURALIS_VERSION);
    QGuiApplication::setHighDpiScaleFactorRoundingPolicy(Qt::HighDpiScaleFactorRoundingPolicy::PassThrough);
    if(qEnvironmentVariableIsEmpty("QSG_RHI_BACKEND")) QQuickWindow::setGraphicsApi(QSGRendererInterface::Direct3D11);
    QQuickStyle::setStyle("Basic");
    QGuiApplication gui(argc,argv);
    gui.setWindowIcon(QIcon(":/assets/brand.png"));
    auto args=gui.arguments().mid(1);
#ifdef AURALIS_LITE
    constexpr bool independent=false;
#else
    const bool independent=args.size()==2 && args.first()=="--mcp-private" && !QUuid(args.last()).isNull();
#endif
    QString data=QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation);
    bool inspect=false;
    QUrl qmlRoot("qrc:/qml/");
#ifdef AURALIS_QA
    inspect=args.contains("--inspect");
    if(inspect || args.contains("--verify") || args.contains("--accuracy") || args.contains("--lab")) data=QDir::current().absoluteFilePath(".build/inspection");
#ifndef AURALIS_LITE
    if(inspect) qmlRoot=QUrl::fromLocalFile(QDir::current().absoluteFilePath("qml")+"/");
#endif
#endif
    const QString overrideDir=qEnvironmentVariable("AURALIS_DATA_DIR");
    if(!overrideDir.isEmpty() && QDir::isAbsolutePath(overrideDir)
       && !args.contains("--verify") && !args.contains("--accuracy"))
        data=QDir::cleanPath(overrideDir);
#ifndef AURALIS_LITE
    if(independent)data+="/MCP Standalone";
#endif
    if(!QDir().mkpath(data))return 3;
    Maintenance::installCrashHandler(data);
#ifndef AURALIS_LITE
    QLockFile privateLock(data+"/engine.lock");
    if(independent && !privateLock.tryLock(0))return 4;
#endif
    try {
        auto log=spdlog::rotating_logger_mt("auralis",(data+"/auralis.log").toStdString(),2*1024*1024,2);
        spdlog::set_default_logger(log);spdlog::flush_on(spdlog::level::warn);
        qInstallMessageHandler(qtLog);
    } catch(...) {}
    av_log_set_level(AV_LOG_ERROR);avformat_network_init();
    spdlog::info("Auralis {} | Qt {} | FFmpeg {} | {} logical processors",gui.applicationVersion().toStdString(),qVersion(),av_version_info(),QThread::idealThreadCount());
#if defined(AURALIS_QA) && !defined(AURALIS_LITE)
    if(args.contains("--verify")) return verifyCore(data);
    if(args.contains("--lab")) return runLab(args.mid(args.indexOf("--lab")+1));
    if(args.contains("--accuracy")) return measureAccuracy(args.mid(args.indexOf("--accuracy")+1));
#endif
    int exitCode=0;
    {
        Maintenance maintenance(data,!independent && !inspect);
        Studio desk(data);
        QObject::connect(&desk,&Studio::issueRecorded,&maintenance,&Maintenance::incident);
        QObject::connect(&maintenance,&Maintenance::notifyUpdate,&desk,[&desk](QString tag){
            desk.showMessage(desk.trText("发现新版本，请在「设置 → 关于」查看","Update available in Settings → About")+" · "+tag);
        });
#ifndef AURALIS_LITE
        LocalAI ai(*desk.library(),data);
        ai.setParent(&desk);
        QObject::connect(&ai,&LocalAI::completed,&maintenance,[&](const Map &state){
            if(str(state,"fallback").contains("GPU worker stopped") || str(state,"fallback").contains("timed out"))
                maintenance.incident("GPU worker","Worker exit or timeout");
        });
        QObject::connect(&ai,&LocalAI::exportFinished,&desk,&Studio::notifySaved);
        Control control(desk,ai,independent?args.last():QString{});
        if(independent) {
            if(!control.enabled())return 5;
            desk.setting("autoAnalyze",false);
            desk.setting("autoplay",false);
            desk.setting("watch",false);
            desk.ready();
            QObject::connect(&gui,&QGuiApplication::aboutToQuit,&desk,&Studio::persist);
            exitCode=gui.exec();
        } else
#endif
        {
            Plot::studio=&desk;
            WindowsKeys hotkeys(desk);gui.installNativeEventFilter(&hotkeys);
            qmlRegisterType<Plot>("Auralis",1,0,"SignalPlot");
            qmlRegisterType<LyricText>("Auralis",1,0,"LyricText");
            qmlRegisterUncreatableType<Catalog>("Auralis",1,0,"Catalog","Managed by Auralis");
            qmlRegisterSingletonInstance("Auralis",1,0,"App",&desk);
#ifndef AURALIS_LITE
            qmlRegisterSingletonInstance("Auralis",1,0,"Ai",&ai);
            qmlRegisterSingletonInstance("Auralis",1,0,"Mcp",&control);
#endif
            qmlRegisterSingletonInstance("Auralis",1,0,"Maintenance",&maintenance);
            qmlRegisterSingletonType(qmlRoot.resolved(QUrl("Design.qml")),"Auralis",1,0,"Ui");
            QQmlApplicationEngine engine;
            engine.addImageProvider("icon",new Icons());
            engine.addImageProvider("cover",new Covers());
            engine.load(qmlRoot.resolved(QUrl("Main.qml")));
            if(engine.rootObjects().isEmpty()) return 2;
            auto *win=qobject_cast<QQuickWindow*>(engine.rootObjects().first());
            if(!win)return 3;
            SystemControls controls(desk,reinterpret_cast<void*>(win->winId()));
            EndpointMonitor monitor(reinterpret_cast<void*>(win->winId()));
            AsioPort::setWindow(reinterpret_cast<void*>(win->winId()));
            styleWindow(win,desk.prefs());
            QObject::connect(&desk,&Studio::prefsChanged,&desk,[&,previous=desk.prefs()]() mutable {
                auto settings=desk.prefs();
                const bool restyle=previous.value("theme")!=settings.value("theme") || previous.value("highContrast")!=settings.value("highContrast");
                previous=settings;
                hotkeys.refresh();
                if(!restyle)return;
                for(auto *w:gui.topLevelWindows())if(qobject_cast<QQuickWindow*>(w))styleWindow(w,desk.prefs());
            });
            QObject::connect(&gui,&QGuiApplication::focusWindowChanged,&desk,[&desk](QWindow *w){
                if(qobject_cast<QQuickWindow*>(w))styleWindow(w,desk.prefs());
            });
            QObject::connect(&gui,&QGuiApplication::aboutToQuit,&desk,&Studio::persist);
            desk.ready();
#ifdef AURALIS_QA
#ifndef AURALIS_LITE
            if(inspect && args.contains("studioLab"))inspectSurfaces(gui,desk,control,maintenance,win);
            else
#endif
            if(inspect)inspectUi(gui,desk,win,args);
#endif
            if(!inspect && !args.isEmpty()) {
                List paths;
                for(auto &v:args) if(QFileInfo::exists(v)) paths.append(QFileInfo(v).absoluteFilePath());
                if(!paths.isEmpty()) desk.openFiles(paths,4);
            }
            exitCode=gui.exec();
            gui.removeNativeEventFilter(&hotkeys);
        }
        desk.library()->cancelScan();
    }
    QThreadPool::globalInstance()->waitForDone();
    Plot::studio=nullptr;
    spdlog::info("Session closed");
    avformat_network_deinit();
    qInstallMessageHandler(nullptr);spdlog::shutdown();
    return exitCode;
}

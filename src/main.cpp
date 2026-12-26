#include "Plot.h"
#include "LocalAI.h"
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
    QCoreApplication::setApplicationName("Auralis");
    QCoreApplication::setOrganizationName("Auralis");
    QCoreApplication::setApplicationVersion("1.1.0");
    QGuiApplication::setHighDpiScaleFactorRoundingPolicy(Qt::HighDpiScaleFactorRoundingPolicy::PassThrough);
    if(qEnvironmentVariableIsEmpty("QSG_RHI_BACKEND")) QQuickWindow::setGraphicsApi(QSGRendererInterface::Direct3D11);
    QQuickStyle::setStyle("Basic");
    QGuiApplication gui(argc,argv);
    gui.setWindowIcon(QIcon(":/assets/brand.png"));
    auto args=gui.arguments().mid(1);
    QString data=QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation);
    bool inspect=false;
    QUrl qmlRoot("qrc:/qml/");
#ifdef AURALIS_QA
    inspect=args.contains("--inspect");
    if(inspect || args.contains("--verify") || args.contains("--accuracy")) data=QDir::current().absoluteFilePath(".build/inspection");
    if(inspect) qmlRoot=QUrl::fromLocalFile(QDir::current().absoluteFilePath("qml")+"/");
#endif
    const QString overrideDir=qEnvironmentVariable("AURALIS_DATA_DIR");
    if(!overrideDir.isEmpty() && QDir::isAbsolutePath(overrideDir)
       && !args.contains("--verify") && !args.contains("--accuracy"))
        data=QDir::cleanPath(overrideDir);
    if(!QDir().mkpath(data))return 3;
    try {
        auto log=spdlog::rotating_logger_mt("auralis",(data+"/auralis.log").toStdString(),2*1024*1024,2);
        spdlog::set_default_logger(log);spdlog::flush_on(spdlog::level::warn);
        qInstallMessageHandler(qtLog);
    } catch(...) {}
    av_log_set_level(AV_LOG_ERROR);avformat_network_init();
    spdlog::info("Auralis {} | Qt {} | FFmpeg {} | {} logical processors",gui.applicationVersion().toStdString(),qVersion(),av_version_info(),QThread::idealThreadCount());
#ifdef AURALIS_QA
    if(args.contains("--verify")) return verifyCore(data);
    if(args.contains("--accuracy")) return measureAccuracy(args.mid(args.indexOf("--accuracy")+1));
#endif
    int exitCode=0;
    {
        Studio desk(data);
        LocalAI ai(*desk.library(),data);
        ai.setParent(&desk);
        QObject::connect(&ai,&LocalAI::exportFinished,&desk,&Studio::notifySaved);
        Plot::studio=&desk;
        WindowsKeys hotkeys(desk);gui.installNativeEventFilter(&hotkeys);
        qmlRegisterType<Plot>("Auralis",1,0,"SignalPlot");
        qmlRegisterUncreatableType<Catalog>("Auralis",1,0,"Catalog","Managed by Auralis");
        qmlRegisterSingletonInstance("Auralis",1,0,"App",&desk);
        qmlRegisterSingletonInstance("Auralis",1,0,"Ai",&ai);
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
        if(inspect) inspectUi(gui,desk,win,args);
#endif
        if(!inspect && !args.isEmpty()) {
            List paths;
            for(auto &v:args) if(QFileInfo::exists(v)) paths.append(QFileInfo(v).absoluteFilePath());
            if(!paths.isEmpty()) desk.openFiles(paths,4);
        }
        exitCode=gui.exec();
        gui.removeNativeEventFilter(&hotkeys);
        desk.library()->cancelScan();
    }
    QThreadPool::globalInstance()->waitForDone();
    Plot::studio=nullptr;
    spdlog::info("Session closed");
    avformat_network_deinit();
    qInstallMessageHandler(nullptr);spdlog::shutdown();
    return exitCode;
}

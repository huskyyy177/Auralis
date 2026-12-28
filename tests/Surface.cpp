#include "Inspection.h"
#include "Maintenance.h"
#include "Control.h"
#include <QQuickItem>

using namespace audio;

void inspectSurfaces(QGuiApplication &app,Studio &studio,Control &bridge,Maintenance &maintenance,QQuickWindow *window) {
    auto root=studio.dataDir();
    if(!root.contains("/.build/") || !QFileInfo(root+"/surface-qa").isFile()) {app.exit(3);return;}
    studio.setting("autoAnalyze",false);studio.setting("autoplay",false);studio.setting("language","zh");
    studio.setting("volume",-80.);studio.setting("mute",true);
    if(!bridge.enabled())bridge.enable(true);
    if(!bridge.enabled()){qWarning()<<"QA bridge unavailable"<<bridge.latest();app.exit(2);return;}
    for(auto key:{"import","export","dsp"})bridge.grant(key,true);
    window->setWindowState(Qt::WindowNoState);
    window->resize(1372,860);
    window->show();
    auto request=new QTimer(window);
    request->setInterval(75);
    QObject::connect(request,&QTimer::timeout,window,[&,root,window,request]{
        QFile f(root+"/qa.json");
        if(!f.open(QIODevice::ReadOnly))return;
        auto params=fromJson(f.readAll());
        f.close();
        if(params.isEmpty())return;
        f.remove();
        request->stop();
        auto action=str(params,"action");
        if(action=="end"){bridge.enable(false);app.quit();return;}
        auto name=str(params,"name");
        if(!QRegularExpression("^[a-zA-Z0-9_]+$").match(name).hasMatch()){app.exit(3);return;}
        int tool=integer(params,"tool");
        auto *target=tool?window->findChild<QQuickWindow*>("tool"+QString::number(tool)):window;
        if(!target){qWarning()<<"FAIL missing window"<<tool;app.exit(4);return;}
        if(action=="settings") {
            auto *sheet=window->findChild<QObject*>("generalSettings",Qt::FindChildrenRecursively);
            if(sheet) {
                sheet->setProperty("section",integer(params,"section"));
                QMetaObject::invokeMethod(sheet,"open");
            }
        }
        if(action=="close") {
            for(auto sheet:window->findChildren<QObject*>("generalSettings"))if(sheet->property("visible").toBool())QMetaObject::invokeMethod(sheet,"close");
            if(auto *dialog=window->findChild<QObject*>("aiSheet"))QMetaObject::invokeMethod(dialog,"close");
        }
        if(action=="checkUpdates")maintenance.check();
        if(action=="maintenance") {
            auto future=Maintenance::releaseState(R"({"tag_name":"v1.10.0"})","1.2.0");
            auto past=Maintenance::releaseState(R"({"tag_name":"v1.1.8"})","1.2.0");
            auto malformed=Maintenance::releaseState(R"({"tag_name":"v5.0.0-rc2"})","1.2.0");
            bool saved=Maintenance::syntheticReport();
            maintenance.incident("Analysis plug-in","Worker exit or timeout",6);
            bool pass=flag(future,"available") && !flag(past,"available") && malformed.contains("error") && saved && maintenance.crashes().size()>=2;
            qInfo()<<(pass?"PASS":"FAIL")<<"release comparison and local incident writer"<<maintenance.crashes();
            maintenance.check();
        }
        if(params.contains("language"))studio.setting("language",params["language"]);
        if(params.contains("theme"))studio.setting("theme",params["theme"]);
        if(params.contains("width"))target->resize(integer(params,"width"),integer(params,"height"));
        if(action=="closeTools") {
            for(int i:{5,6,7})if(auto *w=window->findChild<QQuickWindow*>("tool"+QString::number(i)))w->close();
        }
        QTimer::singleShot(integer(params,"delay",450),target,[&,root,name,params,target,request]{
            if(!flag(params,"skip")) {
                auto img=target->grabWindow();
                if(img.isNull() || !img.save(root+"/"+name+".png"))qWarning()<<"FAIL capture"<<name;
            }
            writeBytes(root+"/"+name+".json",serial({{"page",studio.prefs()["space"]},{"version",studio.version()},
                {"update",maintenance.update()},{"image",target->size().width()}}).toUtf8());
            request->start();
        });
    });
    writeBytes(root+"/ready",QByteArrayLiteral("ready"));
    request->start();
    QTimer::singleShot(240000,&app,&QCoreApplication::quit);
}

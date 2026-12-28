#pragma once
#include "Studio.h"
#include "LocalAI.h"
#include <QLocalServer>
#include <QLocalSocket>

namespace audio {
// Desktop authority for all MCP requests. Socket I/O and mutations happen
// on the Qt owner thread. Numerical jobs stay in the normal worker pools.
class Control final:public QObject {
    Q_OBJECT
    Q_PROPERTY(bool enabled READ enabled NOTIFY changed)
    Q_PROPERTY(QVariantMap grants READ grants NOTIFY changed)
    Q_PROPERTY(int clients READ clients NOTIFY changed)
    Q_PROPERTY(QString latest READ latest NOTIFY changed)
    Q_PROPERTY(QString program READ program CONSTANT)
    Q_PROPERTY(QString exportRoot READ exportRoot CONSTANT)
public:
    Control(Studio &studio,LocalAI &models,const QString &session={});
    ~Control() override;
    bool enabled() const {return server.isListening();}
    Map grants() const {return access;}
    int clients() const {return int(peers.size());}
    QString latest() const {return lastTool;}
    QString program() const {return QDir::toNativeSeparators(QCoreApplication::applicationDirPath()+"/AuralisMcp.exe");}
    QString exportRoot() const {return s.dataDir()+"/MCP Exports";}
    Q_INVOKABLE void enable(bool on);
    Q_INVOKABLE void grant(const QString &name,bool allow);
    Q_INVOKABLE QString configuration(bool toml,bool standalone) const;
signals:
    void changed();
    void showView(QString page,QString detail);
private:
    Studio &s;
    LocalAI &ai;
    const QString session;
    QLocalServer server;
    QSet<QLocalSocket*> peers;
    QPointer<QLocalSocket> sweepOwner,captureOwner;
    QString captureId;
    void releaseCapture();
    Map access,importing,latestBatch;
    QStringList batchIds;
    QMap<QString,Map> batchValues;
    List history;
    QMap<QString,QString> lastTicket;
    QString lastTool,target;
    void receive(QLocalSocket *client);
    void record(Map item);
    Map execute(const QString &op,const Map &p);
    Map status() const;
    Map jobs(const Map &p);
    Map report(const Map &p) const;
    Map series(const Map &p) const;
    struct PcmWindow {
        Map meta;
        Samples pcm;
    };
    QList<std::shared_ptr<PcmWindow>> windows;
    Map sampleJob(const Map &p);
    Map samplePage(const Map &p) const;
    Map aiResult(const Map &p) const;
    Map exportData(const Map &p);
    void assign(const List &tracks,const QString &destination);
};
}

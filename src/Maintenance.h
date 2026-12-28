#pragma once
#include "Audio.h"
#include <QNetworkAccessManager>

namespace audio {
// Never invoked by an imported project or a remote client.
class Maintenance final:public QObject {
    Q_OBJECT
    Q_PROPERTY(QVariantMap update READ update NOTIFY changed)
    Q_PROPERTY(bool automatic READ automatic WRITE setAutomatic NOTIFY changed)
    Q_PROPERTY(QVariantList crashes READ crashes NOTIFY incidentsChanged)
public:
    explicit Maintenance(const QString &data,bool desktop);
    Map update() const {return state;}
    bool automatic() const {return autoCheck;}
    void setAutomatic(bool on);
    List crashes() const;
    Q_INVOKABLE void check();
    Q_INVOKABLE void releases() const;
    Q_INVOKABLE void showCrashes() const;
    Q_INVOKABLE QString report(int index) const;
    void incident(const QString &source,const QString &kind,int code=0);
    static void installCrashHandler(const QString &data);
    static Map releaseState(const QByteArray &body,const QString &version);
#ifdef AURALIS_QA
    static bool syntheticReport();
#endif
signals:
    void changed();
    void incidentsChanged();
    void notifyUpdate(QString tag);
private:
    const QString root;
    QNetworkAccessManager client;
    bool autoCheck=false;
    Map state;
    void save() const;
    void checkApi();
    void prune() const;
};
}

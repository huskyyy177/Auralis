#pragma once
#include "Catalog.h"
#include "Inference.h"

namespace audio {
class LocalAI: public QObject {
    Q_OBJECT
    Q_PROPERTY(QVariantMap models READ models CONSTANT)
    Q_PROPERTY(QVariantMap state READ state NOTIFY changed)
    Q_PROPERTY(QVariantList queued READ queued NOTIFY queueChanged)
    Q_PROPERTY(QVariantList recent READ recent NOTIFY queueChanged)
    Q_PROPERTY(QVariantList results READ results NOTIFY resultsChanged)
    Q_PROPERTY(QVariantMap searches READ searches NOTIFY resultsChanged)
    Q_PROPERTY(QVariantMap exports READ exports NOTIFY resultsChanged)
    Q_PROPERTY(QVariantMap notes READ notes NOTIFY resultsChanged)
    Q_PROPERTY(QVariantMap voice READ voice NOTIFY resultsChanged)
    Q_PROPERTY(QVariantMap hints READ hints NOTIFY resultsChanged)
    Q_PROPERTY(QVariantMap draft READ draft NOTIFY draftChanged)
public:
    LocalAI(Catalog &catalog,const QString &directory);
    ~LocalAI() override;
    Map models() const {return Inference::availability();}
    Map state() const {return status;}
    List queued() const;
    List recent() const;
    Q_INVOKABLE QVariantMap evidence(const QString &id) const;
    Map result(const QString &ticket,const QString &operation) const;
    static bool saveResult(const Map &data,const QString &path,const QString &format);
    Q_INVOKABLE bool manage(const QString &ticket,const QString &action);
    Q_INVOKABLE bool recall(const QString &ticket);
    List results() const {return ranked;}
    Map searches() const {return lastSearch;}
    Map exports() const {return stems;}
    Map hints() const {return labels;}
    Map draft() const {return transcript;}
    Q_INVOKABLE void editCaption(int index,const QString &text,double start,double end);
    Q_INVOKABLE bool saveCaptions(const QString &url,const QString &format) const;
    Q_INVOKABLE bool useCaptions();
    Map voice() const {return f0?f0->summary():Map{};}
    Q_INVOKABLE QVariantMap voiceAt(double seconds) const {return f0?f0->at(seconds):Map{};}
    Q_INVOKABLE QVariantList pitchTrace(double from,double to,int width) const {return f0?f0->ranges(from,to,width):List{};}
    Q_INVOKABLE void saveAnalysis(const QString &url,const QString &kind,bool midi=false);
    bool exportVoice(const QString &url) const;
    Map notes() const {return noteEvents?noteEvents->summary():Map{};}
    Q_INVOKABLE QVariantMap note(int i) const {return noteEvents?noteEvents->at(i):Map{};}
    bool exportNotes(const QString &url,bool midi) const;
    Q_INVOKABLE QVariantMap run(const QString &operation,const QVariantMap &options);
    Q_INVOKABLE void cancel();
    Q_INVOKABLE void pause();
    Q_INVOKABLE void refreshCount();
signals:
    void changed();
    void queueChanged();
    void completed(QVariantMap status);
    void rejected(QString reason);
    void resultsChanged();
    void exportFinished(QString url,bool ok);
    void draftChanged();
private:
    struct Request { Map summary,parameters; };
    QList<Request> waiting;
    QList<Request> history;
    void dispatch();
    void remember(Map summary,Map data);
    void publish(const Map &data);
    Catalog &library;
    QString root;
    Map status,stems,transcript,labels,lastSearch;
    NotePtr noteEvents;
    VocalPtr f0;
    quint64 countVersion=0;
    List ranked;
    QThreadPool worker;
    std::unique_ptr<Inference> runner;
    int pref=-1;
    QTimer timer,idle;
    JobPtr job;
    QFutureWatcher<Map> watcher;
};
}

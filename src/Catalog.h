#pragma once
#include "Audio.h"
#include <QSqlDatabase>
#include <QSqlQuery>
namespace audio {
class Catalog final:public QAbstractListModel {
    Q_OBJECT
    Q_PROPERTY(int count READ count NOTIFY changed)
    Q_PROPERTY(QStringList searches READ searches NOTIFY searchesChanged)
    Q_PROPERTY(int total READ total NOTIFY changed)
    Q_PROPERTY(bool fullText READ fullText NOTIFY changed)
    Q_PROPERTY(QStringList categories READ categories NOTIFY changed)
    Q_PROPERTY(QStringList roots READ roots NOTIFY rootsChanged)
    Q_PROPERTY(bool importing READ importing NOTIFY importingChanged)
    Q_PROPERTY(int importPercent READ importPercent NOTIFY importProgress)
public:
    explicit Catalog(const QString &directory,QObject *parent=nullptr);
    ~Catalog() override;
    int rowCount(const QModelIndex &parent={}) const override { return parent.isValid()?0:int(filtered.size()); }
    QVariant data(const QModelIndex &index,int role) const override;
    QHash<int,QByteArray> roleNames() const override;
    int count() const {return int(filtered.size());}
    int total() const {return int(records.size());}
    bool fullText() const {return fts;}
    bool importing() const {return scanCount>0;}
    int importPercent() const {return workTotal ? int(100*workDone/workTotal) : -1;}
    QStringList categories() const {return groups;}
    QStringList roots() const {return folders;}
    QStringList searches() const {return savedSearches.keys();}
    Q_INVOKABLE QVariantMap searchFields(const QString &label) const {return savedSearches.value(label);}
    Q_INVOKABLE bool saveSearch(const QString &label,const QVariantMap &filters);
    Q_INVOKABLE void removeSearch(const QString &label);
    Q_INVOKABLE QStringList visibleIds() const {return filtered;}
    Q_INVOKABLE QVariantMap album(const QString &id) const;
    QStringList allIds() const {return ids;}
    QMap<QString,Map> snapshot() const {return records;}
    Q_INVOKABLE QVariantMap get(int row) const;
    Q_INVOKABLE QVariantMap entry(const QString &id) const;
    Q_INVOKABLE int indexOf(const QString &id) const;
    Q_INVOKABLE QStringList inView(QStringList selection) const;
    Q_INVOKABLE QVariantList tree(const QStringList &folded) const;
    Q_INVOKABLE QStringList range(const QString &first,const QString &last) const;
    Q_INVOKABLE void setArtwork(const QStringList &ids,int index,const QString &external);
    Q_INVOKABLE void filter(const QString &text,const QString &field,const QString &value,int smart,const QString &sort,bool desc);
    Q_INVOKABLE void rate(const QString &id,int value);
    Q_INVOKABLE void like(const QString &id,bool liked);
    Q_INVOKABLE void forget(const QString &id);
    Q_INVOKABLE void rescans();
    Q_INVOKABLE void stopWatching(const QString &path);
    Q_INVOKABLE void cancelScan();
    Q_INVOKABLE void edit(const QStringList &ids,const QVariantMap &fields);
    Q_INVOKABLE void findSimilar(const QString &id);
    QString insertOrUpdate(Map t,bool overwrite=false);
    void commitChanges();
    void upgradeMetadata();
    List lyricsFor(const Map &track,QString *source=nullptr) const;
    bool storeLyrics(const QString &id,const QString &name,const QString &text);
    void lyricOffset(const QString &id,double seconds);
    void acceptFiles(const List &rows,bool copying);
    bool referencedByCue(const QString &path) const;
    bool indexed(const QString &path) const {return sourceIndex.contains(QDir::cleanPath(path).toCaseFolded());}
    void lockFiles(bool locked) {fileOperation=locked;}
    void importPaths(const QStringList &paths,int action,bool monitor);
    void updateStats(const QString &id,const Map &stats);
    void storeBatchStats(const QMap<QString,Map> &items);
    void registerPlay(const QString &id,double elapsed,bool newPlay);
    void setWatching(bool enabled);
    void setSession(const Map &data);
    Map session() const;
    QString error() const {return dbError;}
    bool isOpen() const {return db.isOpen();}
    static QString identity(const Map &t);
signals:
    void changed();
    void importingChanged();
    void importProgress();
    void reloaded();
    void rootsChanged();
    void searchesChanged();
    void imported(QStringList ids,int action);
    void importFinished(int action,QStringList ids,QString error,bool cancelled);
    void updated(QString id);
    void metricsStored();
    void warning(QString error);
private:
    QSqlDatabase db;
    std::unique_ptr<QSqlQuery> writeTrack,writeSearch;
    qint64 workTotal=0,workDone=0;
    QString dbError;
    QMap<QString,Map> records,savedSearches;
    QMap<QString,QString> sourceIndex;
    QStringList ids,filtered,groups,folders,watchedDirs;
    QString search,groupKey,groupValue,sortBy="added",similarId;
    bool descending=true,fts=false,watching=true,fileOperation=false;
    int smart=0,scanCount=0;
    QFileSystemWatcher watcher;
    QTimer refresh;
    QTimer sortTimer;
    JobPtr scan;
    void watch();
    bool save(const QString &id,bool text=false);
    void rebuild();
    QString searchable(const Map &t) const;
};
}

#pragma once
#include "Catalog.h"
#include "Engine.h"
#include "Analysis.h"
class QQuickWindow;

namespace audio {
class Studio final:public QObject {
    Q_OBJECT
#ifdef AURALIS_QA
    friend void inspectListening(const QString &,Studio &,QQuickWindow *);
#endif
#ifndef AURALIS_LITE
    friend class Control;
#endif
    Q_PROPERTY(audio::Catalog* library READ library CONSTANT)
    Q_PROPERTY(int dsdMode READ dsdMode NOTIFY prefsChanged)
    Q_PROPERTY(QVariantMap prefs READ prefs NOTIFY prefsChanged)
    Q_PROPERTY(QVariantMap dsp READ dsp NOTIFY dspChanged)
    Q_PROPERTY(QVariantList envelopeParams READ envelopeParams CONSTANT)
    Q_PROPERTY(QStringList dspSnapshots READ dspSnapshots NOTIFY presetsChanged)
    Q_PROPERTY(bool vstLoading READ vstLoading NOTIFY dspChanged)
    Q_PROPERTY(QVariantList plugins READ plugins NOTIFY dspChanged)
    Q_PROPERTY(bool vstReady READ vstReady NOTIFY dspChanged)
    Q_PROPERTY(QVariantMap generator READ generator NOTIFY generatorChanged)
    Q_PROPERTY(QVariantList signalsList READ signalsList CONSTANT)
    Q_PROPERTY(QVariantMap current READ current NOTIFY currentChanged)
    Q_PROPERTY(int queueCount READ queueCount NOTIFY queueChanged)
    Q_PROPERTY(QStringList playlists READ playlists NOTIFY queueChanged)
    Q_PROPERTY(int listIndex READ listIndex NOTIFY queueChanged)
    Q_PROPERTY(int index READ index NOTIFY queueChanged)
    Q_PROPERTY(int queuedNext READ queuedNext NOTIFY queueChanged)
    Q_PROPERTY(int plannedNext READ plannedNext NOTIFY nextPlanned)
    Q_PROPERTY(QVariantList history READ history NOTIFY historyChanged)
    Q_PROPERTY(QVariantList lyrics READ lyrics NOTIFY lyricsChanged)
    Q_PROPERTY(QString lyricSource READ lyricSource NOTIFY currentChanged)
    Q_PROPERTY(int sleepSeconds READ sleepSeconds NOTIFY sleepChanged)
    Q_PROPERTY(QVariantList markers READ markers NOTIFY markersChanged)
    Q_PROPERTY(QVariantList outputs READ outputs NOTIFY devicesChanged)
    Q_PROPERTY(QVariantList inputs READ inputs NOTIFY devicesChanged)
    Q_PROPERTY(QVariantMap device READ device NOTIFY deviceChanged)
    Q_PROPERTY(int status READ status NOTIFY statusChanged)
    Q_PROPERTY(double position READ position NOTIFY positionChanged)
    Q_PROPERTY(double duration READ duration NOTIFY currentChanged)
    Q_PROPERTY(double loopA READ loopA NOTIFY rangeChanged)
    Q_PROPERTY(double loopB READ loopB NOTIFY rangeChanged)
    Q_PROPERTY(bool looping READ looping NOTIFY rangeChanged)
    Q_PROPERTY(double from READ from NOTIFY selectionChanged)
    Q_PROPERTY(double to READ to NOTIFY selectionChanged)
    Q_PROPERTY(QVariantMap meters READ meters NOTIFY metersChanged)
    Q_PROPERTY(QVariantMap report READ report NOTIFY reportChanged)
    Q_PROPERTY(QVariantMap spatial READ spatial NOTIFY reportChanged)
    Q_PROPERTY(QVariantMap region READ region NOTIFY regionChanged)
    Q_PROPERTY(QVariantMap details READ details NOTIFY reportChanged)
    Q_PROPERTY(QVariantMap baseline READ baseline NOTIFY baselineChanged)
    Q_PROPERTY(QVariantMap analysisOptions READ analysisOptions NOTIFY prefsChanged)
    Q_PROPERTY(double detailStep READ detailStep NOTIFY detailChanged)
    Q_PROPERTY(QVariantMap job READ job NOTIFY jobChanged)
    Q_PROPERTY(QVariantMap filePlan READ filePlan NOTIFY filePlanChanged)
    Q_PROPERTY(QVariantMap duplicates READ duplicates NOTIFY duplicatesChanged)
    Q_PROPERTY(QVariantMap benchmark READ benchmark NOTIFY benchmarkChanged)
    Q_PROPERTY(QVariantMap compare READ compare NOTIFY compareChanged)
    Q_PROPERTY(QVariantMap measurement READ measurement NOTIFY measurementChanged)
    Q_PROPERTY(QVariantMap nodes READ nodes NOTIFY nodesChanged)
    Q_PROPERTY(QVariantMap performance READ performance NOTIFY performanceChanged)
    Q_PROPERTY(bool profiling READ profiling NOTIFY performanceChanged)
    Q_PROPERTY(QVariantList extensions READ analyzers NOTIFY analyzersChanged)
    Q_PROPERTY(QVariantMap extension READ extension NOTIFY extensionChanged)
    Q_PROPERTY(QStringList nodeKeys READ nodeKeys NOTIFY dspChanged)
    Q_PROPERTY(bool canUndoEq READ canUndoEq NOTIFY dspChanged)
    Q_PROPERTY(QVariantMap layouts READ layouts NOTIFY layoutChanged)
    Q_PROPERTY(QStringList presets READ presets NOTIFY presetsChanged)
    Q_PROPERTY(QVariantMap diagnostics READ diagnostics NOTIFY deviceChanged)
    Q_PROPERTY(QString dataDir READ dataDir CONSTANT)
    Q_PROPERTY(QString version READ version CONSTANT)
public:
    explicit Studio(QString directory,QObject *parent=nullptr);
    ~Studio() override;
    Catalog *library() {return &m_library;}
    int dsdMode() const {return m_dsdMode;}
    int dspRate() const;
    Q_INVOKABLE void armDsd(int mode,const QString &device);
    Map prefs() const {return m_prefs;}
    Map dsp() const {return m_dsp;}
    List envelopeParams() const;
    QStringList dspSnapshots() const {return m_snapshots.keys();}
    Q_INVOKABLE bool setEnvelope(const QString &key,const QVariantList &points);
    bool vstLoading() const {return m_pluginBusy;}
    bool vstReady() const;
    List plugins() const {return m_plugins;}
    Map generator() const {return m_generator;}
    List signalsList() const {return m_testSignals;}
    Map current() const;
    List queue() const {return m_queue;}
    int queueCount() const {return int(m_queue.size());}
    Q_INVOKABLE QVariantMap queueItem(int index) const {
        return index>=0 && index<m_queue.size()?m_queue.at(index).toMap():Map{};
    }
    QStringList playlists() const;
    int listIndex() const {return m_listIndex;}
    int index() const {return m_index;}
    int plannedNext() const {return nextIndex;}
    int queuedNext() const {return priorityRows.isEmpty()?-1:priorityRows.first();}
    List history() const {return m_history;}
    List lyrics() const {return blind()?List{}:m_lyrics;}
    QString lyricSource() const {return blind() || !isFile(m_current)?QString{}:m_lyricSource;}
    Q_INVOKABLE int lyricAt(double seconds,bool nearest=false) const;
    Q_INVOKABLE QVariantList lyricMatches(const QString &query) const;
    Q_INVOKABLE QString lyricDraft() const;
    Q_INVOKABLE bool replaceLyricsText(QObject *document,int from,int to,const QString &text);
    Q_INVOKABLE QVariantList parseDraft(const QString &body) const;
    Q_INVOKABLE bool saveDraft(const QString &uid,const QString &body,int revision);
    Q_INVOKABLE QVariantList queueMatches(const QString &query) const;
    int sleepSeconds() const;
    Q_INVOKABLE void sleepAfter(int minutes);
    List markers() const {return annotations.value(id()).toList();}
    List outputs() const {return m_outputs;}
    List inputs() const {return m_inputs;}
    Map device() const {
        if(!blind())return m_device;
        auto v=m_device;v.remove("reduction");return v;
    }
    int status() const {return m_status;}
    double position() const {return m_position;}
    double duration() const {return number(m_current,"duration");}
    double loopA() const {return m_a;}
    double loopB() const {return m_b;}
    bool looping() const {return m_loop;}
    double from() const {return m_from;}
    double to() const {return m_to;}
    Map meters() const {return live && !blind()?live->values:Map{};}
    Map spatial() const {return full?full->spatial:Map{};}
    Map report() const {return full?full->stats:Map{};}
    Map region() const {return selected?selected->stats:Map{};}
    Map analysisOptions() const;
    double detailStep() const {return detail?detail->step:0.;}
    const DetailPtr &detailData() const {return detail;}
    Q_INVOKABLE void selectBand(double low,double high);
    Q_INVOKABLE void refine(double from,double length);
    Map details() const;
    Map baseline() const {return blind()?Map{}:m_baseline;}
    Q_INVOKABLE void rememberReport();
    Q_INVOKABLE void clearBaseline() {m_baseline.clear();emit baselineChanged();scheduleSave();}
    Q_INVOKABLE QVariantList reportRows(bool selection) const;
    Map job() const {return m_task;}
    Map filePlan() const {return m_plan;}
    Q_INVOKABLE void previewFiles(const QStringList &ids,const QVariantMap &options);
    Q_INVOKABLE QVariantList filePage(int page) const;
    Q_INVOKABLE void dismissPlan();
    Q_INVOKABLE void applyFiles(int revision);
    Map duplicates() const {return blind()?Map{}:m_duplicates;}
    Map benchmark() const {return blind()?Map{}:m_benchmark;}
    Map compare() const;
    Map measurement() const {return m_measurement;}
    Q_INVOKABLE QVariantMap sweepInfo(const QVariantMap &options) const;
    Map nodes() const {auto copy=m_nodes;if(!copy.isEmpty())copy["stale"]=nodeSettings!=m_dsp;return copy;}
    QStringList nodeKeys() const {return activeNodes(m_dsp);}
    List analyzers() const {return installed;}
    Map performance() const {return blind()?Map{}:m_performance;}
    bool profiling() const {return engine.performance.enabled.load();}
    Q_INVOKABLE void profile(bool enabled,bool reset=false);
    Map extension() const {return m_extension;}
    Q_INVOKABLE QVariantMap inspectAnalyzer(const QString &manifest) const;
    Q_INVOKABLE void registerAnalyzer(const QVariantMap &manifest);
    Q_INVOKABLE void unregisterAnalyzer(const QString &uid);
    Q_INVOKABLE void openSdk();
    Q_INVOKABLE QVariantMap runAnalyzer(const QString &uid,const QVariantMap &settings);
    Map layouts() const {return m_layouts;}
    QStringList presets() const {return dspPresets.keys();}
    Map diagnostics() const;
    QString version() const {return QCoreApplication::applicationVersion();}
    QString dataDir() const {return directory;}
    QString id() const {return str(m_current,"id");}
    bool english() const {return str(m_prefs,"language")=="en";}
    bool blind() const {return compareOn && roundActive;}
    QString trText(const QString &zh,const QString &en) const {return bi(english(),zh,en);}
    const LivePtr &liveData() const {return live;}
    int stageMeter(const LivePtr &frame);
    Q_INVOKABLE int stageLive() {return stageMeter(live);}
    const Report &offlineData() const {return full;}
    const Report &regionData() const {return selected;}
    const DiffPtr &diffData() const {return diff;}
    const Clip &zoomData() const {return detail?detail->samples:zoomSamples;}
    double zoomTime() const {return detail?detail->sampleStart:zoomBegin;}
    const Samples &filterShape() const {return response;}
    QString cachePath(const Map &t) const;
    Q_INVOKABLE Map accuracyResults() const;
    Q_INVOKABLE void openAccuracyReport();
    Q_INVOKABLE QString guide(bool english) const;
    Q_INVOKABLE void ready();
    Q_INVOKABLE void persist();
    Q_INVOKABLE void setting(const QString &key,const QVariant &value);
    Q_INVOKABLE void resetSettings(const QString &area);
    Q_INVOKABLE void changeDsp(const QString &key,const QVariant &value);
    Q_INVOKABLE QString localPath(const QString &url) const {return asPath(url);}
    Q_INVOKABLE void playNext(int row);
    Q_INVOKABLE void queueSelection(const QStringList &ids,int action) {receiveTracks(ids,action);}
    Q_INVOKABLE void resetDsp();
    Q_INVOKABLE void pickEffect(const QString &url);
    Q_INVOKABLE void scanEffects(const QString &url);
    Q_INVOKABLE void effect(const QString &action,int index,const QVariantMap &args);
    Q_INVOKABLE bool trustedEffect(const QString &path) const;
    Q_INVOKABLE void pluginValue(int index,const QString &id,double value);
    Q_INVOKABLE void preset(const QString &action,const QString &name);
    Q_INVOKABLE QVariantList frequencies(int bands) const;
    Q_INVOKABLE void setLayout(int space,const QVariantMap &layout);
    Q_INVOKABLE void setGenerator(const QString &key,const QVariant &value);
    Q_INVOKABLE QStringList signalLabels() const {return signalNames(english());}
    Q_INVOKABLE void loadSignal(int index,bool play);
    Q_INVOKABLE void openFiles(const QVariantList &urls,int action);
    Q_INVOKABLE void openUrls(const QList<QUrl> &urls,int action);
    Q_INVOKABLE void importLyrics(const QString &uid,const QUrl &url);
    Q_INVOKABLE void clearLyrics(const QString &uid);
    Q_INVOKABLE void copyText(const QString &text);
    Q_INVOKABLE void setLyricOffset(const QString &uid,double seconds);
    Q_INVOKABLE QVariantMap pictureInfo(const QVariantMap &track) const;
    Q_INVOKABLE void openPath(const QString &file,int action);
    Q_INVOKABLE void openStream(const QString &url,int rawRate,int channels,int rawBits=16);
    Q_INVOKABLE void capture(bool loopback,const QString &deviceId);
    Q_INVOKABLE void refreshDevices();
    Q_INVOKABLE void enqueue(const QString &id,int action);
    Q_INVOKABLE void addFiltered(int action);
    Q_INVOKABLE void playHistory(int row);
    Q_INVOKABLE void clearHistory();
    Q_INVOKABLE void choose(int index,bool start);
    Q_INVOKABLE void move(int row,int dest);
    Q_INVOKABLE void remove(int row);
    Q_INVOKABLE void clearQueue();
    Q_INVOKABLE void listAction(const QString &verb,int row,const QString &name);
    Q_INVOKABLE bool saveToList(const QStringList &ids,int row,const QString &name);
    Q_INVOKABLE QVariantList listContents(const QStringList &ids) const;
    Q_INVOKABLE bool playAlbum(const QString &id,const QString &start);
    Q_INVOKABLE void toggle();
    Q_INVOKABLE void play();
    Q_INVOKABLE void pause();
    Q_INVOKABLE void stop();
    Q_INVOKABLE void next(int direction);
    Q_INVOKABLE void seek(double seconds);
    Q_INVOKABLE void setLoop(double a,double b,bool enabled);
    Q_INVOKABLE void selectRange(double from,double to);
    Q_INVOKABLE void mark(double at,double end,const QString &label);
    Q_INVOKABLE void deleteMark(int row);
    Q_INVOKABLE void resetMeters();
    Q_INVOKABLE void analyzeNow(bool selection,bool force);
    Q_INVOKABLE void requestScales();
    Q_INVOKABLE void measureMarkers();
    Q_INVOKABLE void analyzeBatch(bool filtered);
    Q_INVOKABLE void batchTracks(QStringList ids);
    Q_INVOKABLE void analyzeTrack(const QString &uid);
    Q_INVOKABLE void cancelJob();
    Q_INVOKABLE void pauseJob();
    Q_INVOKABLE void zoom(double at,double length);
    Q_INVOKABLE QVariantMap inspect(double time,double frequency,bool useDetail=true) const;
    Q_INVOKABLE void slotTrack(int which,int row);
    Q_INVOKABLE void slotCurrent(int which);
    Q_INVOKABLE QVariantMap diagnoseAudio(const QString &query,const QVariantMap &context) const;
    Q_INVOKABLE void runDuplicates(QStringList ids,const QVariantMap &options);
    Q_INVOKABLE void runBenchmark(QStringList ids,const QVariantMap &options);
    Q_INVOKABLE void runCompare(const QVariantMap &options);
    Q_INVOKABLE void listen(const QString &branch);
    Q_INVOKABLE void blindAction(const QString &action);
    Q_INVOKABLE void leaveCompare();
    Q_INVOKABLE void measure(const QVariantMap &options);
    Q_INVOKABLE void runNodes(const QVariantMap &options);
    Q_INVOKABLE void fitResponse(const QString &url,const QString &targetUrl,const QVariantMap &settings);
    Q_INVOKABLE bool applyCorrection(bool undo);
    bool canUndoEq() const {return !priorEq.isEmpty();}
    Q_INVOKABLE void exportFile(const QString &path,const QString &type,const QVariantMap &options);
    Q_INVOKABLE void importFile(const QString &path,const QString &type);
    Q_INVOKABLE QString filePath(const QString &url) const {return asPath(url);}
    Q_INVOKABLE QString fileUrl(const QString &path) const {return QUrl::fromLocalFile(path).toString();}
    Q_INVOKABLE QString artUrl(const QVariantMap &t) const;
    Q_INVOKABLE void reveal(const QString &file);
    Q_INVOKABLE QString formatTime(double t,bool ms=false) const {return timeText(t,ms);}
    Q_INVOKABLE void showMessage(const QString &text) {emit message(text);}
    Q_INVOKABLE void notifySaved(const QString &path,bool ok);
    Q_INVOKABLE void clearCache();
    Q_INVOKABLE QStringList extensionsList() const {return extensions();}
    Q_INVOKABLE QStringList filteredIds() const {return m_library.visibleIds();}
signals:
    void prefsChanged();
    void dspChanged();
    void generatorChanged();
    void currentChanged();
    void lyricsChanged();
    void sleepChanged();
    void queueChanged();
    void nextPlanned();
    void historyChanged();
    void markersChanged();
    void devicesChanged();
    void deviceChanged();
    void statusChanged();
    void positionChanged();
    void rangeChanged();
    void selectionChanged();
    void metersChanged();
    void reportChanged();
    void baselineChanged();
    void regionChanged();
    void jobChanged();
    void jobFinished(QVariantMap summary);
    void batchItemReady(QString id,QVariantMap metrics);
    void filePlanChanged();
    void compareChanged();
    void benchmarkChanged();
    void duplicatesChanged();
    void measurementChanged();
    void nodesChanged();
    void performanceChanged();
    void extensionChanged();
    void analyzersChanged();
    void layoutChanged();
    void presetsChanged();
    void zoomChanged();
    void detailChanged();
    void message(QString text);
    void requestPage(int page);
    void requestSettings();
    void issueRecorded(QString source,QString kind,int code);
    void projectLoaded();
private:
    QString directory;
    Catalog m_library;
    Engine engine;
    QList<int> priorityRows;
    QList<int> shuffleBag,shufflePast,shuffleFuture;
    void clearShuffle();
    void remapRows(int row,int dest);
    bool resumeByRestart=false;
    QTimer sleepTimer;
    int reconnectSession=0;
    void holdForOutput();
    void recoverOutput();
    QString reconnectDevice;
    QDeadlineTimer sleepDeadline;
    bool sleepAtEnd=false;
    QElapsedTimer lastRecovery;
    int sessionId=0,m_status=0,m_index=-1,m_listIndex=0,nextIndex=-1;
    double m_position=0,m_a=-1,m_b=-1,m_from=0,m_to=0;
    bool m_loop=false,started=false;
    List lists,m_queue,m_history,m_lyrics,m_outputs,m_inputs,m_testSignals;
    QString m_lyricSource;
    Map m_snapshots;
    Map m_current,m_prefs,m_dsp,m_generator,m_layouts,dspPresets,annotations,m_device,m_task,m_measurement;
    std::shared_ptr<Samples> measuredImpulse;
    LivePtr live,staged;
    int stageSerial=0;
    double stagedDuration=8.;
    Report full,selected;
    Clip zoomSamples;
    double zoomBegin=0,heard=0;
    DiffPtr diff;
    Samples response;
    Map m_duplicates,m_benchmark,slotA,slotB,lastCompare,savedTransport,m_baseline;
    Map priorEq,m_nodes,nodeSettings,m_extension;
    Map m_performance;
    List perfHistory;
    int meterDropBase=0;
    List installed;
    void readAnalyzers();
    void saveAnalyzers();
    QString audible="A";
    bool compareOn=false,roundActive=false;
    int hidden=0,correct=0,trials=0;
    List trialLog;
    QTimer clock,saveTimer,previewTimer,analysisTimer,jobTimer,dspTimer;
    QElapsedTimer lastTick,listenTime;
    QThreadPool meterPool;
    QFutureWatcher<LivePtr> meterJob;
    quint64 meterRevision=0,submittedRevision=0,workerRevision=0;
    bool meterBusy=false;
    int workerEpoch=-1;
    std::unique_ptr<Monitor> analyzer;
    std::vector<TapSample> samples;
    JobPtr task,previewJob,zoomJob,planning,detailJob;
    DetailPtr detail;
    int planRevision=0;
    Map m_plan;
    List planned;
    QFutureWatcher<List> *fileWorker=nullptr;
    void commitFiles();
    QString taskType;
    QThreadPool workers;
    QStringList backlog;
    QList<JobPtr> batchJobs;
    QMap<QString,Map> batchStats;
    Map batchOptions;
    QElapsedTimer batchCommit;
    int batchCount=0,completed=0,batchParallel=1;
    bool autoplayNext=false,m_pluginBusy=false;
    int m_dsdMode=0;
    int m_pluginRequest=0;
    List m_plugins;
    JobPtr scanJob;
    void loadEffect(const QString &file,int replace);
    void saveEffectState(const QString &key,const QByteArray &data);
    void pluginIssue(const QString &error);
    void receiveTracks(const QStringList &ids,int action);
    void insertQueue(const List &tracks,int action);
    void refreshCurrent();
    void syncList();
    void scheduleSave();
    void onTick();
    void startEngine();
    void setStatus(int s);
    void planNext();
    int successor(int direction,bool automatic);
    void selectTrack(int row,bool start,bool transition,double position=0.);
    void finishListening();
    void openPreview();
    void rebuildDsp();
    void updateDevices();
    void launchBatchItem();
    void flushBatch();
    void previewSoon();
    void queueAnalysis();
    void applyReport(const Report &result,bool selection);
    bool beginJob(const QString &type);
    void finishJob(const QString &error={});
    void updateJob();
    void resetCompare();
    void resetTrial();
    void refreshLevel();
    double gainFor(const Map &t) const;
    struct LocalQueue {List tracks,refs;};
    std::vector<LocalQueue> cachedLists;
    Map stateForSaving(bool project=true);
    static Map cleanLayouts(const Map &data);
    void restore(const Map &data,bool project);
    void scheduleMeter();
    void setSlot(int which,const Map &t);
    void notifyError(const QString &text);
};
}

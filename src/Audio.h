#pragma once
#include <QtCore>
#include <QImage>
#include <atomic>
#include <cstdint>
#include <functional>
#include <memory>
#include <algorithm>
#include <cmath>
#include <numbers>
#include <vector>

namespace audio {
using Map = QVariantMap;
using List = QVariantList;
using Samples = std::vector<float>;
using Interrupt = std::function<bool()>;
constexpr double pi = std::numbers::pi;
constexpr double tau = pi * 2;
inline float db(double x) { return x > 1.e-9 ? float(20 * std::log10(x)) : -180.f; }
inline double amp(double d) { return std::pow(10.0, d * .05); }
inline double number(const Map &m, const QString &key, double def = 0) {
    bool ok = false;
    double x = m.value(key).toDouble(&ok);
    return ok && std::isfinite(x) ? x : def;
}
inline int integer(const Map &m, const QString &k, int def = 0) { return int(std::clamp(number(m,k,def),double(INT_MIN),double(INT_MAX))); }
inline bool flag(const Map &m, const QString &key, bool def = false) { return m.value(key,def).toBool(); }
inline QString str(const Map &m, const QString &key, const QString &def = {}) { return m.value(key,def).toString(); }
inline double bounded(const Map &m, const QString &key, double def, double lo, double hi) { return std::clamp(number(m,key,def),lo,hi); }
inline QString bi(bool en, const QString &cn, const QString &english) { return en ? english : cn; }
inline QString asPath(const QString &s) { return s.startsWith("file:",Qt::CaseInsensitive) ? QUrl(s).toLocalFile() : s; }
inline QString timeText(double t, bool ms=false) {
    if(!std::isfinite(t)) return "—";
    const qint64 n = qRound64(std::abs(t)*1000);
    QString a = n >= 3600000 ? QString("%1:").arg(n/3600000) : "";
    a += QString("%1:%2").arg(n/60000%60,2,10,QLatin1Char('0')).arg(n/1000%60,2,10,QLatin1Char('0'));
    if(ms) a += QString(".%1").arg(n%1000,3,10,QLatin1Char('0'));
    return t < 0 ? "-" + a : a;
}
inline QString serial(const Map &obj) { return QString::fromUtf8(QJsonDocument::fromVariant(obj).toJson(QJsonDocument::Compact)); }
inline Map fromJson(const QByteArray &data) { return QJsonDocument::fromJson(data).object().toVariantMap(); }
// The pre-1.1 "dr" field was a gated RMS percentile statistic.
inline bool upgradeMetrics(Map &record) {
    auto metrics=record.value("metrics").toMap();
    if(!metrics.contains("dr"))return false;
    auto legacy=metrics.take("dr");
    metrics["rmsPercentileRange"]=legacy;
    record["metrics"]=metrics;
    return true;
}
inline bool writeBytes(const QString &path, const QByteArray &data) {
    QSaveFile f(path);
    return f.open(QIODevice::WriteOnly) && f.write(data)==data.size() && f.commit();
}
inline QString newId() { return QUuid::createUuid().toString(QUuid::WithoutBraces); }
inline bool isLive(const Map &t) { return str(t,"type")=="stream" || str(t,"type")=="capture"; }
inline bool isTone(const Map &t) { return str(t,"type")=="tone"; }
inline bool isFile(const Map &t) { return str(t,"type")=="file"; }
inline QString displayName(const Map &t, bool english) {
    return english ? str(t,"enTitle", str(t,"title")) : str(t,"title");
}
inline int safeRate(const Map &t) { return std::clamp(integer(t,"rate",48000),8000,768000); }
const QStringList &extensions();
QString textFile(const QString &path);
// A folder scan already has these directory entries. Reuse them instead of probing
// every potential artwork and subtitle extension on disk for each audio file.
using CompanionIndex=QMap<QString,QFileInfo>;
Map companionInfo(const QFileInfo &media,const CompanionIndex *files=nullptr);
Map probeFile(const QString &path, QString *error = nullptr, Interrupt stop = {},const CompanionIndex *files=nullptr);
List expandSource(const QString &file, QStringList &errors, Interrupt stop = {}, int depth=0,const CompanionIndex *files=nullptr);
Map toneTrack(const Map &parameters={});
Map streamTrack(const QString &address, int rawRate=0, int channels=2);
Map captureTrack(const QString &device, bool loopback, const QString &name);
QImage coverImage(const QString &path, int size=512, int index=0);
constexpr int metadataSchema=2;
void supplementTags(const QString &path,Map &track);
QByteArray pictureBytes(const Map &track);
Map describePicture(const Map &track);
List readLyrics(const Map &track,const QString &manual={});
QString lyricCompanion(const Map &track);
bool writeTags(const QString &path, const Map &fields, QString &error);
QStringList signalNames(bool english);

struct StreamStats {
    qint64 packets=0,lost=0,late=0,malformed=0;
    double jitterMs=0.;
    bool sequence=false;
};
// Each instance owns one stream, including its demuxer, decoder and resampler.
// Frame positions are relative to the virtual track (CUE INDEX 01 is frame 0).
class Reader {
public:
    Reader();
    ~Reader();
    Reader(const Reader &) = delete;
    Reader &operator=(const Reader &) = delete;
    bool open(const Map &track, int rate=0, double startSeconds=0, Interrupt stop={}, int channels=2, int outputDepth=0);
    // When requested, matching integer decoders expose signed, left-aligned
    // words. This skips all floating-point processing in the playback path.
    bool hasWords() const;
    int readWords(int32_t *out,int frames);
    int read(float *out, int frames);
    bool seek(double seconds);
    int rate() const;
    int channels() const;
    qint64 length() const;
    qint64 position() const;
    qint64 bytesRead() const;
    StreamStats streamStats() const;
    int decodeErrors() const;
    QString error() const;
    Map info() const;
private:
    struct State;
    std::unique_ptr<State> d;
};

struct Clip {
    Samples pcm;
    int rate=0;
    QString error;
    int frames() const { return int(pcm.size()/2); }
};
Clip excerpt(const Map &t, int rate, double from, double duration, Interrupt stop={});
struct Job {
    std::atomic_bool cancelled=false, paused=false;
    std::atomic_int percent=0;
    std::atomic_int finishedItems=0;
    bool stop() const { return cancelled.load(std::memory_order_relaxed); }
    bool checkpoint() const {
        while (paused && !stop()) QThread::msleep(40);
        return stop();
    }
};
using JobPtr = std::shared_ptr<Job>;
}

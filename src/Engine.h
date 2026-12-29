#pragma once
#include "Wasapi.h"
#include "Monitor.h"
#include "Performance.h"
#include <thread>
#include <condition_variable>
#include <mutex>

namespace audio {
struct Playback {
    Map track, next, b, settings, dsp, alignment;
    int dsdMode=0;
    double position=0, loopA=-1,loopB=-1, offsetB=0;
    double gain=1,nextGain=1,gainB=1;
    bool loop() const { return loopA>=0 && loopB>loopA; }
    bool compare() const { return !b.isEmpty(); }
};
class Engine final: public QObject {
    Q_OBJECT
public:
    explicit Engine(QObject *parent=nullptr);
    ~Engine() override;
    int play(Playback spec);
    int stop();
    void pause(bool on);
    void setNext(const Map &track,double gain);
    void setDsp(const Map &cfg);
    void snapshot(const QString &key);
    void setLevel(double db,bool mute);
    void select(int mode);
    TapBus bus;
    PerfStream performance;
    std::atomic_int meterNode=-1;
signals:
    void state(int serial, QVariantMap info);
    void advanced(int serial,QString id,double position);
    void pluginState(int serial,QString key,QByteArray state);
    void dspFailed(int serial,QString error);
    void ended(int serial, QString error);
private:
    std::mutex control;
    std::condition_variable wake;
    Playback pending;
    std::atomic_bool snapshotPending=false;
    QString snapshotKey;
    std::atomic_bool closing=false,paused=false,dsdMuted=false;
    std::atomic_int generation=0,mode=0,dspChange=0,nextChange=0;
    std::atomic<float> volume=.25f;
    std::jthread thread;
    void mainLoop();
    QString renderDsd(Playback &req,int serial);
    QString render(Playback &req,int serial,int dspRev,int nextRev);
    QString capture(Playback &req,int serial,int dspRev);
    bool alive(int serial) const {return !closing && generation==serial;}
};
}

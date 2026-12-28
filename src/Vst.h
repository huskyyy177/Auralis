#pragma once
#include "Audio.h"
namespace audio {
// VST3 / CLAP processor isolated in a dedicated native host. A project cannot
// authorize new modules. Session trust comes from manual selection or scan.
class Vst {
public:
    static QString resolve(const QString &input);
    static Map inspect(const QString &path,int rate);
    static bool permitted(const QString &file);
    static List rack(const Map &config);
    static void normalize(Map &config);
    Vst(const Map &slot,int rate,int channels,bool offline=false);
    ~Vst();
    Vst(const Vst&)=delete;
    void configure(const Map &values,const Map &automation);
    void process(float *pcm,int frames,int channels,double seconds,double step);
    QString error() const;
    int latency() const;
    Map status() const;
    const QString &key() const;
    QByteArray save();
private:
    struct State;
    struct Runtime;
    std::shared_ptr<State> d;
    std::unique_ptr<Runtime> live;
    void recover();
    void adopt();
};
}

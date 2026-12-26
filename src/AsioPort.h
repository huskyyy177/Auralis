#pragma once
#include "Audio.h"

namespace audio {
// The only ASIO stream in this process owns the callbacks. Enumeration only
// reads Windows registration, it never instantiates drivers.
class AsioPort {
public:
    static List devices();
    static void setWindow(void *owner);
    AsioPort();
    ~AsioPort();
    bool open(const QString &device,int rate,int channels,bool capture,int firstChannel,int frames,bool dither);
    bool openDsd(const QString &device,int bitRate,int channels,int firstChannel);
    bool writeDsd(const uint8_t *data,int byteFrames,bool mute);
    int rate() const;
    int channels() const;
    int bits() const;
    bool floating() const;
    QString name() const;
    QString error() const;
    int capacity() const;
    int pending();
    void wait(int ms);
    bool start();
    void stop(bool reset);
    bool write(const float *samples,int frames,int channels);
    int capture(Samples &samples);
    Map status() const;
#ifdef AURALIS_QA
    static bool inspectBuffers();
    static bool inspectDsd();
#endif
private:
    struct State;
    std::unique_ptr<State> d;
};
}

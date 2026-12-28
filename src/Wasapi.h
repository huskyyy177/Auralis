#pragma once
#include "Audio.h"

namespace audio {
struct ComThread {
    ComThread();
    ~ComThread();
private:
    bool success;
};

class EndpointMonitor {
public:
    static constexpr unsigned message=0x8000+0x231;
    explicit EndpointMonitor(void *hwnd);
    ~EndpointMonitor();
private:
    struct State;
    std::unique_ptr<State> d;
};

// Pack left-aligned signed PCM for little-endian WAVEFORMATEXTENSIBLE.
void packPcm(uint8_t *out,const int32_t *samples,int size,int bytes);
class Endpoint {
public:
    Endpoint();
    ~Endpoint();
    static List devices(bool capture);
    bool open(const QString &id, int rate, int channels, bool exclusive, int bufferMs,
              bool input=false, bool loopback=false, int bits=0,int firstChannel=0,int asioFrames=0,bool dither=true,int preferPcm=0);
    Map status() const;
    int rate() const;
    int channels() const;
    int bits() const;
    bool floating() const;
    bool exclusive() const;
    QString name() const;
    QString error() const;
    int capacity() const;
    int pending();
    void wait(int timeoutMs);
    bool start();
    void stop(bool reset);
    bool write(const float *pcm,int frames,int channels,bool dither);
    bool writeWords(const int32_t *pcm,int frames);
    int capture(Samples &block,bool *discontinuous=nullptr);
private:
    struct State;
    std::unique_ptr<State> d;
};
}

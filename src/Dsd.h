#pragma once
#include "Audio.h"
#include <array>

namespace audio {

constexpr std::array<uint8_t,256> reversedDsd=[]{
    std::array<uint8_t,256> data{};
    for(int i=0;i<256;++i)for(int b=0;b<8;++b)data[i]|=((i>>b)&1)<<(7-b);
    return data;
}();

// Every DSD transport uses interleaved, MSB-first byte frames internally.
// Each byte frame is eight consecutive one-bit samples per channel.
struct DsdSpec {
    int bitRate=0,channels=0;
    qint64 bitCount=0;
    bool dst=false,lsb=false;
    QString container;
    void describe(Map &track) const;
};
int dsdPcmRate(const Map &options);
void setDsdOptions(Map &track,const Map &options);
Map dsdTrack(const QString &file,int area,int index);
List sacdAlbum(const QString &file,QString &error,Interrupt stop={});
bool isDsdContainer(const QString &path);
bool decodeDst(QByteArrayView compressed,uint8_t *out,int bytesPerChannel,int channels);

class DsdStream {
public:
    DsdStream();
    ~DsdStream();
    bool open(const Map &track,Interrupt stop={});
    bool seek(qint64 byteFrame);
    int read(uint8_t *interleaved,int byteFrames);
    const DsdSpec &spec() const;
    QString error() const;
private:
    struct State;
    std::unique_ptr<State> d;
};

class DsdPcm {
public:
    DsdPcm();
    ~DsdPcm();
    bool open(const Map &track,Interrupt stop={});
    int rate() const;
    int channels() const;
    qint64 frames() const;
    bool seek(qint64 frame);
    int read(float *interleaved,int count);
    QString error() const;
private:
    struct State;
    std::unique_ptr<State> d;
};

void packDop(int32_t *out,const uint8_t *input,int frames,int channels,bool &alternate,bool mute=false);
bool canPassDsd(const Map &prefs,int mode);
}

#pragma once
#include "Audio.h"

namespace audio {
// Writes stereo float blocks to a native libavcodec encoder. A seekable
// QSaveFile backs libavformat so cancelled renders leave the destination intact.
class Encoder {
public:
    Encoder();
    ~Encoder();
    static QString extension(const QString &codec);
    static int rateFor(const QString &codec,int requested);
    bool open(QSaveFile &file,const QString &codec,const Map &track,int rate,int bits,int kbps,bool dither);
    bool append(const float *stereo,int frames);
    bool finish();
    QString error() const;
private:
    struct State;
    std::unique_ptr<State> s;
};
}
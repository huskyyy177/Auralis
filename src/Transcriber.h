#pragma once
#include "Audio.h"

namespace Ort { struct Env; }
namespace audio {
class Transcriber {
public:
    explicit Transcriber(Ort::Env &env);
    ~Transcriber();
    Map transcribe(const Map &track,const Map &options,const JobPtr &job);
private:
    struct Impl;
    std::unique_ptr<Impl> d;
};
QString captionText(const List &segments,const QString &format);
}

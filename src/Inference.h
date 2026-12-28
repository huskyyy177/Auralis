#pragma once
#include "Audio.h"
#include "Notes.h"
#include "Voice.h"

namespace audio {
// Owned by the serial inference worker. Sessions are lazy and stay warm across
// queries until the idle timer expires. No model runs in an audio callback.
class Inference {
public:
    explicit Inference(int preference);
    ~Inference();
    static QString model(const QString &name);
    static Map availability();
    Samples text(const QString &query);
    void prepare(const QString &operation,bool roformer,const Map &options={},const JobPtr &job={});
    Map resources() const;
    Map speech(const Map &track,const Map &options,const JobPtr &job);
    VocalPtr voice(const Map &track,const Map &options,const JobPtr &job);
    NotePtr notes(const Map &track,const Map &options,const JobPtr &job);
    Samples music(const Map &track,const JobPtr &job);
    Map hints(const Map &track,const JobPtr &job);
    Samples embed(const Map &track,const JobPtr &job);
    Map separate(const Map &track,const QString &destination,bool four,bool roformer,double start,double length,const JobPtr &job);
    QString backend() const;
    QString fallback() const;
private:
    struct Private;
    std::unique_ptr<Private> d;
};
}

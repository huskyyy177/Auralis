#pragma once
#include "Audio.h"

namespace audio {
struct VocalF0 {
    QString id,title;
    double origin=0,length=0;
    int voiced=0;
    float low=0,high=0,median=0;
    struct Point {float hz,score;};
    std::vector<Point> points;
    Map summary() const;
    Map at(double at) const;
    List ranges(double from,double to,int columns) const;
    bool save(const QString &path) const;
};
using VocalPtr=std::shared_ptr<VocalF0>;
using SalienceNetwork=std::function<Samples(Samples&)>;
VocalPtr detectVoice(const Map &track,const Map &opts,const JobPtr &job,const SalienceNetwork &infer);
}

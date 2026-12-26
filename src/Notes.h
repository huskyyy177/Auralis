#pragma once
#include "Audio.h"
#include <array>

namespace audio {
// Times are relative to the analyzed selection. The CSV and the UI also
// expose the original file position. MIDI uses the same time origin as a stem.
struct NoteEvent {
    double start=0,end=0;
    float score=0,cents=0;
    int midi=0,velocity=0;
};
struct NoteEvents {
    QString id,title;
    double origin=0,length=0;
    std::vector<NoteEvent> events;
    Map summary() const;
    Map at(int row) const;
    bool save(const QString &path,bool midi) const;
};
using NotePtr=std::shared_ptr<NoteEvents>;
struct PitchActivations {
    Samples frames,onsets,contours;
};
using PitchNetwork=std::function<PitchActivations(Samples&)>;
NotePtr detectNotes(const Map &track,const Map &options,const JobPtr &job,const PitchNetwork &infer);
}

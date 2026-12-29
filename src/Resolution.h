#pragma once
#include "Analysis.h"

namespace audio {
// Three centered STFTs on the same timeline. The middle window also
// supplies cross-spectral phase and local energy measurements.
class ResolutionBank {
    struct Plan;
    std::array<std::unique_ptr<Plan>,3> plans;
public:
    ResolutionBank(Analysis &a,qint64 expected,int mode,bool stereo);
    ~ResolutionBank();
    void feed(const float *pcm,int count,int stride);
    void finish();
};
}

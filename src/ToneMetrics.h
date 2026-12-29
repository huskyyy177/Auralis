#pragma once
#include "Audio.h"

namespace audio {
// Known-frequency least squares with simultaneous DC, fundamentals and partials.
// The same estimator runs on measurement clips and latency-aligned DSP nodes.
Map toneMetrics(const std::vector<double> &x,int rate,double frequency,double second,
                const Map &options,const JobPtr &job);
}

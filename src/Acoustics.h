#pragma once
#include "Analysis.h"

namespace audio {
void roomAnalysis(Map &result,const Samples &ir,int hz,const Map &params,const JobPtr &job);
void resonanceAnalysis(Map &result,const Map &params);
Map correction(const List &source,const List &target,const Map &params,int rate);
List readResponse(const QString &path,QString &error);
List readCalibration(const Map &params,const QString &prefix,QString &error);
void applyCalibration(Map &result,const List &points,const Map &params,const QString &prefix);
List loopbackProfile(const Map &result);
Samples deconvolve(const Samples &reference,const Samples &recorded,int hz,const JobPtr &job);
Map sweepPlan(const Map &options);
Samples sweepSignal(const Map &params);
Map acquireSweep(const Map &track,const Map &params,const JobPtr &job,Samples &impulse);
bool floatWave(const QString &path,int rate,int channels,const Samples &samples);
}

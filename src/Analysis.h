#pragma once
#include "Spectral.h"
namespace audio {
struct Envelope {
    float loL=1.e6f,hiL=-1.e6f,loR=1.e6f,hiR=-1.e6f;
    void add(float l,float r) {
        loL=std::min(loL,l);hiL=std::max(hiL,l);loR=std::min(loR,r);hiR=std::max(hiR,r);
    }
    void add(const Envelope &o) {
        loL=std::min(loL,o.loL); hiL=std::max(hiL,o.hiL);
        loR=std::min(loR,o.loR); hiR=std::max(hiR,o.hiR);
    }
};
using Waveform=std::vector<Envelope>;
struct ScaleImages {
    static constexpr int bins=24;
    static constexpr double base=27.5;
    QImage cqt,morlet;
    QString error,ticket;
    double highest() const {return base*std::exp2((cqt.height()-1)/double(bins));}
};
using ScalePtr=std::shared_ptr<ScaleImages>;
ScalePtr makeScales(const Map &track,int rate,qint64 frames,int channel,const QString &cache,const JobPtr &job);
struct Analysis {
    QString ticket;
    Map track,options,stats,spatial;
    QString error;
    int rate=0,n=0,hop=0;
    double begin=0,end=0;
    qint64 frames=0,stride=1;
    Waveform wave;
    std::vector<double> bandIntegral;
    std::vector<Waveform> mip;
    Samples exact;
    Samples spectrum,psd,left,right,histogram,cepstrum,autocorr,crosscorr,bands;
    Samples rms,peak,moment,shortTerm,psr,centroid,flux,pitch,chroma,mfcc;
    Samples stereoCorr,stereoWidth,phaseBins,bass,midrange,treble,flatnessHistory;
    List silence,clips,chords,beats,sections,onsets,diagnostics;
    QImage heat,mel,similarity,multi;
    ScalePtr scales;
    void pyramid();
    void selectBand(double low,double high);
    bool valid() const {return frames>0 && error.isEmpty();}
    bool whole() const {return begin==0 && !flag(options,"selection");}
    Map summary() const;
    bool store(const QString &file) const;
    static std::shared_ptr<Analysis> load(const QString &file,const Map &track,const Map &options);
};
using Report=std::shared_ptr<Analysis>;
struct MusicFrames {
    std::vector<std::array<float,12>> chromas;
    Samples weights;
    double step=.5;
    Samples novelty;
    double secondsPerFrame=.02;
};
void diagnose(Analysis &data);
Map diagnosticQuery(const Analysis &data,const QString &query,const Map &context={});
void analyzeMusic(Analysis &data,const MusicFrames &frames);
Report analyze(const Map &track,const Map &settings,const JobPtr &job);
QByteArray compressCache(const QByteArray &data);
QByteArray unpack(const QByteArray &bytes);
struct SpectralDetail {
    double begin=0,end=0,step=0;
    Clip samples;
    double sampleStart=0;
    QImage heat;
    bool covers(double first,double last) const {return !heat.isNull() && first>=begin-1.e-7 && last<=end+1.e-7;}
};
using DetailPtr=std::shared_ptr<SpectralDetail>;
DetailPtr resolveSpectrum(const Map &track,const Map &options,int rate,qint64 total,double begin,double length,const JobPtr &job);

struct Difference {
    Map results;
    QString error;
    Samples freqA,freqB,freqDelta;
    Waveform a,b,delta;
    QImage heat;
    double begin=0,duration=0;
};
using DiffPtr=std::shared_ptr<Difference>;
Map findRecordings(List items,const Map &opt,const JobPtr &job);
Map benchmarkVersions(const Map &reference,const List &candidates,const Map &options,const JobPtr &job);
DiffPtr compareTracks(const Map &a,const Map &b,const Map &options,const JobPtr &job);
Map abxStatistics(int correct,int total);
double binomialTail(int correct,int total);
inline int chooseBlindSource(QRandomGenerator &r) {return r.bounded(2);}
Map testSignal(const Map &track,const Map &options,const JobPtr &job,Samples *impulse=nullptr);
}

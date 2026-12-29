#include "Analysis.h"
#include <zstd.h>

namespace audio {
QByteArray compressCache(const QByteArray &plain) {
    QByteArray data(qsizetype(ZSTD_compressBound(plain.size())),Qt::Uninitialized);
    const auto n=ZSTD_compress(data.data(),data.size(),plain.constData(),plain.size(),2);
    if(ZSTD_isError(n)) return {};
    data.resize(qsizetype(n));
    return data;
}
QByteArray unpack(const QByteArray &bytes) {
    auto n=ZSTD_getFrameContentSize(bytes.constData(),bytes.size());
    if(!n || n>160*1024*1024) return {};
    QByteArray data(qsizetype(n),Qt::Uninitialized);
    if(ZSTD_decompress(data.data(),data.size(),bytes.constData(),bytes.size())!=n) return {};
    return data;
}
namespace {
constexpr quint32 formatVersion=10;
template<class T> void saveVector(QDataStream &out,const std::vector<T> &x) {
    out<<quint32(x.size()); if(!x.empty())out.writeRawData(reinterpret_cast<const char*>(x.data()),x.size()*sizeof(T));
}
template<class T> bool loadVector(QDataStream &in,std::vector<T> &x) {
    quint32 n=0;in>>n;if(n>1048576) return false;
    x.resize(n);
    return !n || in.readRawData(reinterpret_cast<char*>(x.data()),n*sizeof(T))==qsizetype(n*sizeof(T));
}
void saveImage(QDataStream &out,const QImage &src) {
    out<<qint32(src.width())<<qint32(src.height());
    for(int y=0;y<src.height();y++) out.writeRawData(reinterpret_cast<const char*>(src.constScanLine(y)),src.width());
}
bool loadImage(QDataStream &in,QImage &dst) {
    qint32 w=0,h=0;in>>w>>h;
    if(!w && !h) return true;
    if(w<1 || h<1 || w>4096 || h>2048) return false;
    dst=QImage(w,h,QImage::Format_Grayscale8);
    if(dst.isNull()) return false;
    for(int y=0;y<h;y++) if(in.readRawData(reinterpret_cast<char*>(dst.scanLine(y)),w)!=w) return false;
    return true;
}
bool match(const Map &p,const Map &q) {
    for(const auto &key:{"analysisFft","analysisWindow","overlap","silentDb","channel","begin","end","ambix"})
        if(number(p,key)!=number(q,key)) return false;
    return true;
}
}
bool Analysis::store(const QString &file) const {
    if(!valid() || !whole()) return false;
    QByteArray payload;
    QDataStream out(&payload,QIODevice::WriteOnly);
    out.setVersion(QDataStream::Qt_6_8);
    out<<formatVersion<<track.value("stamp").toLongLong()<<track.value("bytes").toLongLong()<<str(track,"path")
       <<number(track,"offset")<<number(track,"duration")<<track.value("generator").toMap()<<options<<stats<<rate<<n<<hop<<begin<<end<<frames<<stride;
    saveVector(out,wave);saveVector(out,bandIntegral);
    for(const auto *v:{&exact,&spectrum,&psd,&left,&right,&histogram,&cepstrum,&autocorr,&crosscorr,&bands,&rms,&peak,
                       &moment,&shortTerm,&psr,&centroid,&flux,&pitch,&chroma,&mfcc,&stereoCorr,&stereoWidth,&phaseBins,&bass,&midrange,&treble,&flatnessHistory}) saveVector(out,*v);
    out<<silence<<clips<<chords<<beats<<sections<<onsets<<spatial<<diagnostics;
    saveImage(out,heat);saveImage(out,mel);saveImage(out,similarity);saveImage(out,multi);
    if(out.status()!=QDataStream::Ok) return false;
    auto packed=compressCache(payload);
    return !packed.isEmpty() && writeBytes(file,packed);
}
Report Analysis::load(const QString &file,const Map &track,const Map &options) {
    QFile f(file);
    if(!f.open(QIODevice::ReadOnly) || f.size()>80*1024*1024) return {};
    auto bytes=unpack(f.readAll()); if(bytes.isEmpty()) return {};
    QDataStream in(bytes); in.setVersion(QDataStream::Qt_6_8);
    quint32 version=0; qint64 stamp=0,size=0;
    double offset=0,duration=0;
    Map generator;
    QString path;
    auto p=std::make_shared<Analysis>();
    in>>version;
    if(version!=formatVersion) return {};
    in>>stamp>>size>>path>>offset>>duration>>generator>>p->options;
    if(in.status()!=QDataStream::Ok || stamp!=track.value("stamp").toLongLong() || size!=track.value("bytes").toLongLong() ||
       path!=str(track,"path") || offset!=number(track,"offset") || duration!=number(track,"duration") ||
       generator!=track.value("generator").toMap() || !match(p->options,options)) return {};
    if(isFile(track)) {
        QFileInfo info(path);
        if(info.size()!=size || info.lastModified().toMSecsSinceEpoch()!=stamp) return {};
    }
    if(integer(track,"dsdRate"))for(auto k:{"dsdPcmRate","dsdLowpass","dsdGain"})
        if(number(options,k)!=number(p->options,k))return {};
    p->track=track;
    in>>p->stats>>p->rate>>p->n>>p->hop>>p->begin>>p->end>>p->frames>>p->stride;
    if(p->n<256 || p->n>65536 || p->rate<1000 || p->rate>1536000 || p->stride<1 || p->frames<1 || !loadVector(in,p->wave) ||
        !loadVector(in,p->bandIntegral) || p->bandIntegral.size()!=size_t(p->n/2+2)) return {};
    for(auto *v:{&p->exact,&p->spectrum,&p->psd,&p->left,&p->right,&p->histogram,&p->cepstrum,&p->autocorr,&p->crosscorr,&p->bands,
                 &p->rms,&p->peak,&p->moment,&p->shortTerm,&p->psr,&p->centroid,&p->flux,&p->pitch,&p->chroma,&p->mfcc,&p->stereoCorr,&p->stereoWidth,&p->phaseBins,&p->bass,&p->midrange,&p->treble,&p->flatnessHistory})
        if(!loadVector(in,*v)) return {};
    in>>p->silence>>p->clips>>p->chords>>p->beats>>p->sections>>p->onsets>>p->spatial>>p->diagnostics;
    if(!loadImage(in,p->heat) || !loadImage(in,p->mel) || !loadImage(in,p->similarity) || !loadImage(in,p->multi) || p->multi.isNull() ||
       p->stereoCorr.size()!=p->stereoWidth.size() || p->bass.size()!=p->midrange.size() ||
       p->bass.size()!=p->treble.size() || p->bass.size()!=p->flatnessHistory.size() ||
       in.status()!=QDataStream::Ok || p->wave.empty() || p->spectrum.size()!=size_t(p->n/2+1)) return {};
    p->selectBand(number(options,"low"),number(options,"high"));
    p->pyramid(); return p;
}
}

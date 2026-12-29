#pragma once
#include "Audio.h"

namespace audio::automation {
enum class Target { Gain, Width, Balance, Mix, Threshold, Ratio, Makeup, Feed, Ceiling };
struct Parameter {
    const char *key,*module,*cn,*en,*unit;
    double lo,hi;
    Target target;
};
inline constexpr Parameter parameters[]={
    {"preamp","gain","前级增益","Preamp","dB",-36,24,Target::Gain},
    {"width","stereo","立体声宽度","Stereo width","%",0,250,Target::Width},
    {"balance","stereo","左右平衡","Balance","%",-100,100,Target::Balance},
    {"mix","ir","卷积湿声","Impulse wet mix","%",0,100,Target::Mix},
    {"threshold","compress","压缩门限","Compressor threshold","dB",-80,0,Target::Threshold},
    {"ratio","compress","压缩比","Compression ratio","∶1",1,40,Target::Ratio},
    {"makeup","compress","压缩补偿","Makeup gain","dB",-12,24,Target::Makeup},
    {"gateDb","gate","噪声门限","Gate threshold","dB",-100,-5,Target::Threshold},
    {"expandDb","expand","扩展门限","Expander threshold","dB",-90,-1,Target::Threshold},
    {"expandRatio","expand","扩展比","Expansion ratio","∶1",1,8,Target::Ratio},
    {"feed","cross","交叉馈送","Crossfeed","%",0,60,Target::Feed},
    {"ceiling","limit","峰值上限","Limiter ceiling","dBFS",-30,0,Target::Ceiling}
};
inline const Parameter *find(const QString &key) {
    for(const auto &spec:parameters)if(key==spec.key)return &spec;
    return nullptr;
}
// Validate at the control boundary. Reject an invalid lane as a unit.
inline bool canonical(const QString &key,const QVariant &raw,List &clean) {
    const auto *spec=find(key);
    if(!spec || raw.typeId()!=QMetaType::QVariantList)return false;
    const auto points=raw.toList();
    if(points.size()>256)return false;
    QMap<double,double> ordered;
    for(const auto &point:points) {
        const auto m=point.toMap();
        const auto numeric=[](const QVariant &v){
            switch(v.typeId()){
            case QMetaType::Int:case QMetaType::LongLong:case QMetaType::Double:case QMetaType::Float:return std::isfinite(v.toDouble());
            default:return false;
            }
        };
        if(!numeric(m.value("time")) || !numeric(m.value("value")))return false;
        const double t=number(m,"time"),v=number(m,"value");
        if(t<0 || t>86400 || v<spec->lo || v>spec->hi)return false;
        ordered[std::round(t*1.e6)*1.e-6]=v;
    }
    clean.clear();
    for(auto it=ordered.cbegin();it!=ordered.cend();++it)clean.append(Map{{"time",it.key()},{"value",it.value()}});
    return true;
}
struct Lane {
    struct Point { double time,value,slope; };
    Target target;
    std::vector<Point> points;
    size_t cursor=0;
    Lane(Target k,const List &values):target(k) {
        points.reserve(values.size());
        for(const auto &entry:values) {
            const auto v=entry.toMap();
            Point next{number(v,"time"),number(v,"value"),0.};
            if(!points.empty()) {
                auto &last=points.back();
                last.slope=(next.value-last.value)/(next.time-last.time);
            }
            points.push_back(next);
        }
    }
    // Sequential playback normally advances by zero or one point. Seeks can
    // jump in either direction. A lane has at most 256 points.
    double at(double t) {
        if(t<points[cursor].time)cursor=0;
        while(cursor+1<points.size() && t>=points[cursor+1].time)++cursor;
        const auto &p=points[cursor];
        return p.value+std::max(0.,t-p.time)*p.slope;
    }
};
}

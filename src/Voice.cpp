#include "Voice.h"

namespace audio {
namespace {
constexpr int rate=16000,hop=160,bands=360,context=64;
constexpr int frames=768,advance=frames-context*2;
constexpr int samples=frames*hop;
constexpr double step=double(hop)/rate;
VocalF0::Point decodeVocalPitch(const float *salience,float threshold) {
    const auto peak=int(std::max_element(salience,salience+bands)-salience);
    const float score=salience[peak];
    if(score<=threshold)return {0,score};
    double sum=0,weighted=0;
    for(int i=std::max(0,peak-4);i<=std::min(bands-1,peak+4);++i) {
        const auto weight=std::max(0.f,salience[i]);
        sum+=weight;weighted+=i*weight;
    }
    const double cents=1997.3794084376191+20.*weighted/sum;
    return {float(10.*std::exp2(cents/1200.)),score};
}
}
Map VocalF0::summary() const {
    return {{"id",id},{"title",title},{"from",origin},{"length",length},{"count",int(points.size())},
            {"voiced",voiced},{"median",median},{"low",low},{"high",high}};
}
Map VocalF0::at(double at) const {
    if(points.empty() || !std::isfinite(at))return {};
    const int k=std::clamp(qRound((at-origin)/step),0,int(points.size())-1);
    const auto &p=points[k];
    return {{"time",origin+k*step},{"score",p.score},{"hz",p.hz},{"midi",p.hz>0?69.+12.*std::log2(p.hz/440.):-1.}};
}
List VocalF0::ranges(double from,double to,int columns) const {
    List result;
    if(points.empty() || !(to>from) || columns<1)return result;
    columns=std::clamp(columns,1,4096);
    result.reserve(2*columns);
    const auto bound=[&](int i) {
        const auto sec=std::lerp(from,to,i/double(columns));
        return int(std::ceil(std::clamp((sec-origin)/step,0.,double(points.size()))));
    };
    for(int c=0;c<columns;++c) {
        auto a=bound(c),b=bound(c+1);
        b=std::min(int(points.size()),std::max(a+1,b));
        float lower=1.e6f,upper=0;
        for(int i=a;i<b;++i)if(points[i].hz>0) {
            lower=std::min(lower,points[i].hz);upper=std::max(upper,points[i].hz);
        }
        result.append(upper>0?lower:0.f);result.append(upper);
    }
    return result;
}
bool VocalF0::save(const QString &path) const {
    if(points.empty() || path.isEmpty())return false;
    QSaveFile out(path);
    if(!out.open(QIODevice::WriteOnly))return false;
    QTextStream text(&out);text.setRealNumberNotation(QTextStream::FixedNotation);text.setRealNumberPrecision(6);
    text<<"source_time_s,time_s,f0_hz,voiced,peak_salience,midi_float\n";
    for(size_t i=0;i<points.size();++i) {
        const auto &p=points[i];
        text<<origin+i*step<<','<<i*step<<','<<p.hz<<','<<(p.hz>0?1:0)<<','<<p.score<<',';
        if(p.hz>0)text<<69.+12.*std::log2(p.hz/440.);
        text<<'\n';
    }
    text.flush();return text.status()==QTextStream::Ok && out.commit();
}
VocalPtr detectVoice(const Map &track,const Map &opts,const JobPtr &job,const SalienceNetwork &infer) {
    auto r=std::make_shared<VocalF0>();
    const double duration=number(track,"duration");
    r->id=str(track,"id");r->title=str(track,"title");
    r->origin=bounded(opts,"from",0,0,duration);
    const auto length=bounded(opts,"length",0,0,duration-r->origin);
    const float threshold=float(bounded(opts,"voiceGate",.03,.01,.99));
    const auto expected=qRound64((length>0?length:duration-r->origin)*rate);
    const auto limit=length>0?expected:std::numeric_limits<qint64>::max();
    Reader input;
    if(!input.open(track,rate,r->origin,[job]{return job->stop();},1))
        throw std::runtime_error(input.error().toStdString());
    Samples pcm(samples),voiced;
    qint64 count=0,base=0;
    int held=context*hop;
    while(!job->checkpoint()) {
        const int need=int(std::min<qint64>(samples-held,limit-count));
        int got=0;
        while(got<need && !job->checkpoint()){
            int n=input.read(pcm.data()+held+got,std::min(8192,need-got));
            if(n<=0)break;
            got+=n;
        }
        if(job->stop())return {};
        if(!input.error().isEmpty())throw std::runtime_error(input.error().toStdString());
        count+=got;
        if(base>=count)break;
        std::fill(pcm.begin()+held+got,pcm.end(),0.f);
        const auto salience=infer(pcm);
        if(salience.size()<frames*bands)throw std::runtime_error("RMVPE · frame count");
        for(int i=0;i<advance && base+i*hop<count;++i) {
            const auto p=decodeVocalPitch(salience.data()+(i+context)*bands,threshold);
            r->points.push_back(p);
            if(p.hz>0)voiced.push_back(p.hz);
        }
        base+=advance*hop;
        if(base>=count && (got<need || count>=limit))break;
        job->percent=std::min(99,int(99.*base/std::max<qint64>(1,expected)));
        held=samples-advance*hop;
        std::memmove(pcm.data(),pcm.data()+advance*hop,held*sizeof(float));
    }
    if(job->stop())return {};
    if(!count)throw std::runtime_error("RMVPE · no samples");
    r->length=count/double(rate);
    if(!voiced.empty()) {
        const auto [lo,hi]=std::minmax_element(voiced.begin(),voiced.end());
        r->low=*lo;r->high=*hi;r->voiced=int(voiced.size());
        auto mid=voiced.begin()+voiced.size()/2;
        std::nth_element(voiced.begin(),mid,voiced.end());r->median=*mid;
    }
    return r;
}
}

#include "Dsp.h"
#include "Vst.h"
#include "DspAutomation.h"
#include <SoundTouch.h>
#include <deque>

namespace audio {
QStringList dspOrder() {
    return {"gain","dc","eq","peq","filter","fir","ir","gate","compress","expand","stereo","cross","delay","polarity","vst","limit"};
}
QStringList orderedModules(const Map &config) {
    QStringList keys=dspOrder(),result;
    for(const auto &name:config.value("order").toStringList()) if(keys.removeOne(name)) result.append(name);
    return result+keys;
}
QStringList activeNodes(const Map &config) {
    QStringList out;
    if(flag(config,"bypass"))return out;
    for(const auto &key:orderedModules(config)) {
        if(!flag(config,key))continue;
        if(key!="vst")out.append(key);
        else {
            int index=0;
            for(const auto &row:Vst::rack(config)) {
                if(flag(row.toMap(),"on"))out.append("effect:"+QString::number(index));
                ++index;
            }
        }
    }
    return out;
}
int nodeCode(const QString &key) {
    static const auto keys=[]{
        auto names=dspOrder();
        for(int i=0;i<8;++i)names.append("effect:"+QString::number(i));
        return names;
    }();
    return int(keys.indexOf(key));
}
Samples eqFrequencies(int n) {
    if(n==15) return {25,40,63,100,160,250,400,630,1000,1600,2500,4000,6300,10000,16000};
    if(n==31) return {20,25,31.5,40,50,63,80,100,125,160,200,250,315,400,500,630,800,1000,1250,1600,2000,2500,3150,4000,5000,6300,8000,10000,12500,16000,20000};
    return {31.5,63,125,250,500,1000,2000,4000,8000,16000};
}
Map defaultDsp() {
    List bands;
    for(int f:{90,350,1000,3500,10000}) bands.append(Map{{"hz",f},{"q",1.},{"db",0.},{"shape",0},{"on",true}});
    Map config{{"bypass",true},{"order",dspOrder()},{"gain",true},{"preamp",0.},{"dc",false},
        {"eq",true},{"bands",10},{"gains",arrayValues(Samples(10,0))},{"peq",false},{"peaks",bands},
        {"filter",false},{"filterType",1},{"frequency",80.},{"q",.707},{"filterDb",0.},{"fir",false},{"firHz",9000.},{"firHigh",false},
        {"ir",false},{"impulse",""},{"mix",100.},{"gate",false},{"gateDb",-60.},{"compress",false},
        {"threshold",-18.},{"ratio",3.},{"attack",10.},{"release",150.},{"makeup",0.},
        {"expand",false},{"expandDb",-40.},{"expandRatio",1.5},{"stereo",false},{"matrix",0},
        {"balance",0.},{"width",100.},{"cross",false},{"feed",18.},{"feedHz",700.},
        {"delay",false},{"leftMs",0.},{"rightMs",0.},{"polarity",false},{"flipL",false},{"flipR",true},
        {"vst",false},{"effects",List{}},{"vstParams",Map{}},{"automation",Map{}},{"envelopes",Map{}},
        {"limit",true},{"ceiling",-1.},{"limRelease",80.}};
    return config;
}
Map normalizeDsp(const Map &input) {
    auto cfg=defaultDsp();
    for(auto it=cfg.begin();it!=cfg.end();++it) {
        const auto key=it.key();auto x=input.value(key);
        if(!x.isValid() || x.isNull())continue;
        switch(it.value().typeId()) {
        case QMetaType::Bool:it.value()=x.toBool();break;
        case QMetaType::Int:case QMetaType::Double:it.value()=bounded(input,key,it.value().toDouble(),-100000.,100000.);break;
        case QMetaType::QString:it.value()=x.toString();break;
        case QMetaType::QVariantMap:it.value()=x.toMap();break;
        default:it.value()=x;
        }
    }
    Map lanes;
    const auto raw=cfg.value("envelopes").toMap();
    for(const auto &spec:automation::parameters) {
        List points;
        if(automation::canonical(spec.key,raw.value(spec.key),points) && !points.isEmpty())lanes[spec.key]=points;
    }
    cfg["envelopes"]=lanes;
    cfg["order"]=orderedModules(input);
    const int n=int(eqFrequencies(integer(cfg,"bands",10)).size());
    cfg["bands"]=n;
    List gains=cfg.value("gains").toList().mid(0,n);
    for(auto &g:gains) g=std::clamp(g.toDouble(),-18.,18.);
    while(gains.size()<n)gains.append(0.);
    cfg["gains"]=gains;
    auto bands=cfg.value("peaks").toList().mid(0,16);
    for(auto &v:bands) {
        const auto b=v.toMap();
        v=Map{{"on",flag(b,"on",true)},{"shape",std::clamp(integer(b,"shape"),0,7)},
            {"hz",bounded(b,"hz",1000,5,96000)},{"q",bounded(b,"q",1.,.1,30)},{"db",bounded(b,"db",0,-24,24)}};
    }
    cfg["peaks"]=bands;
    cfg["matrix"]=std::clamp(integer(cfg,"matrix"),0,8);
    cfg["filterType"]=std::clamp(integer(cfg,"filterType",1),0,7);
    if(input.contains("vstPath")){cfg["vstPath"]=input.value("vstPath");cfg["vstMeta"]=input.value("vstMeta");}
    Vst::normalize(cfg);
    return cfg;
}
double trackGain(const Map &t,const Map &settings,const Map &metrics) {
    double dbs=0.;
    const int mode=integer(settings,"normalization");
    if(mode==1 || mode==2) {
        QString key=mode==2 ? "replaygain_album_gain" : "replaygain_track_gain";
        dbs=str(t,key,str(t,"replaygain_track_gain")).section(' ',0,0).toDouble();
    } else if(mode==3 && number(metrics,"lufs",-180)>-160) {
        dbs=number(settings,"target",-16)-number(metrics,"lufs");
    }
    if(mode && flag(settings,"avoidClip",true)) {
        double peak=mode==3 ? number(metrics,"truePeak",-180) : db(str(t,"replaygain_track_peak").toDouble());
        if(peak>-160) dbs=std::min(dbs,-.1-peak);
    }
    return amp(std::clamp(dbs,-36.,24.));
}
namespace {
struct Biquad {
    double b0=1,b1=0,b2=0,a1=0,a2=0;
    std::array<double,8> z1{},z2{};
    Biquad(int type,double hz,double q,double gain,int rate) {
        double w=tau*std::clamp(hz,3.,.49*rate)/rate,c=std::cos(w),alpha=std::sin(w)/(2*std::clamp(q,.1,30.));
        double A=std::pow(10.,gain/40.),a0=1+alpha;
        a1=-2*c; a2=1-alpha;
        switch(type) {
        case 1:b0=(1+c)/2.; b1=-(1+c); b2=b0; break;      // high-pass
        case 2:b0=(1-c)/2.; b1=1-c; b2=b0; break;           // low-pass
        case 3:b0=alpha; b1=0; b2=-alpha; break;
        case 4:b0=1; b1=a1; b2=1; break;
        case 5:{ double v=2*std::sqrt(A)*alpha;
            b0=A*((A+1)-(A-1)*c+v); b1=2*A*((A-1)-(A+1)*c); b2=A*((A+1)-(A-1)*c-v);
            a0=A+1+(A-1)*c+v; a1=-2*((A-1)+(A+1)*c); a2=A+1+(A-1)*c-v; break; }
        case 6:{ double v=2*std::sqrt(A)*alpha;
            b0=A*((A+1)+(A-1)*c+v); b1=-2*A*((A-1)+(A+1)*c); b2=A*((A+1)+(A-1)*c-v);
            a0=A+1-(A-1)*c+v; a1=2*((A-1)-(A+1)*c); a2=A+1-(A-1)*c-v; break; }
        case 7:b0=1-alpha; b1=a1; b2=a0; break;
        default:b0=1+alpha*A; b1=a1; b2=1-alpha*A; a0=1+alpha/A; a2=1-alpha/A;
        }
        b0/=a0; b1/=a0; b2/=a0; a1/=a0; a2/=a0;
    }
    float tick(float x,int c) {
        double y=b0*x+z1[c];
        z1[c]=b1*x-a1*y+z2[c]; z2[c]=b2*x-a2*y;
        return float(y);
    }
    double response(double w) const {
        std::complex<double> z=std::polar(1.,-w);
        return std::abs((b0+b1*z+b2*z*z)/(1.+a1*z+a2*z*z));
    }
};
// The first partition runs directly. The frequency-domain tail arrives at
// the next partition boundary, so this convolution introduces no block delay.
class Convolver {
    static constexpr int B=256,N=B+1;
    std::unique_ptr<Fourier> fft;
    int head=0,write=0,parts=0,taps=0,ready=0;
    alignas(64) std::array<float,2*B> delay{};
    alignas(64) std::array<float,B> weights{},tail{},overlap{};
    Samples work;
    Bins filters,history,sum;
    std::vector<int> active;
    void calculate() {
        if(!parts) return;
        std::copy_n(delay.data(),B,work.data());
        std::fill(work.begin()+B,work.end(),0.f);
        fft->forward(work.data(),history.data()+write*N);
        ready=std::min(ready+1,parts);
        std::fill(sum.begin(),sum.end(),Complex{});
        for(int i:active) {
            if(i>=ready)break;
            auto x=history.data()+(write<i?write+parts-i:write-i)*N;
            auto h=filters.data()+i*N;
            accumulateBins(reinterpret_cast<const float*>(x),reinterpret_cast<const float*>(h),
                           reinterpret_cast<float*>(sum.data()),N);
        }
        fft->inverse(sum.data(),work.data());
        for(int i=0;i<B;++i) { tail[i]=work[i]+overlap[i]; overlap[i]=work[i+B]; }
        if(++write==parts)write=0;
    }
public:
    explicit Convolver(const Samples &h) {
        taps=std::min(B,int(h.size()));
        std::reverse_copy(h.begin(),h.begin()+taps,weights.begin());
        parts=std::max(0,(int(h.size())-1)/B);
        if(!parts)return;
        fft=std::make_unique<Fourier>(B*2);
        filters.resize(parts*N);history.resize(parts*N);
        work.resize(B*2);sum.resize(N);
        for(int p=0;p<parts;++p) {
            const int first=(p+1)*B,length=std::min(B,int(h.size())-first);
            if(std::none_of(h.begin()+first,h.begin()+first+length,[](float v){return v!=0.f;}))continue;
            std::copy_n(h.data()+first,length,work.data());
            std::fill(work.begin()+length,work.end(),0.f);
            fft->forward(work.data(),filters.data()+p*N);
            active.push_back(p);
        }
    }
    float tick(float v) {
        // A mirrored history keeps the causal window contiguous across wrap.
        delay[head]=delay[head+B]=v;
        float out=tail[head]+dotSamples(delay.data()+head+B+1-taps,weights.data(),taps);
        if(++head==B) {head=0;calculate();}
        return out;
    }
};
Samples firKernel(double freq,int rate,bool high) {
    constexpr int n=255;
    Samples h(n);
    double fc=std::clamp(freq,5.,rate*.49)/rate,sum=0;
    for(int i=0;i<n;i++) {
        int m=i-n/2;
        double sinc=m?std::sin(tau*fc*m)/(pi*m):2*fc;
        h[i]=float(sinc*(.42-.5*std::cos(tau*i/(n-1))+.08*std::cos(2*tau*i/(n-1))));
        sum+=h[i];
    }
    for(auto &v:h) v=float(v/(high?-sum:sum));
    if(high) h[n/2]+=1.f;
    return h;
}
struct Module {
    QString key;
    int code=-1;
    std::vector<Biquad> filters;
    std::unique_ptr<Vst> vst;
    std::vector<std::unique_ptr<Convolver>> conv;
    Samples kernel,delayL,delayR;
    size_t idxL=0,idxR=0;
    double gain=1,threshold=-20,ratio=3,attack=.9,release=.999,env=0,amount=1;
    double left=1,right=1,width=1,mix=1,feed=0,pole=0,lpL=0,lpR=0;
    std::vector<automation::Lane> lanes;
    int mode=0;
    void automate(double t) {
        using enum automation::Target;
        for(auto &lane:lanes) {
            const double v=lane.at(t);
            switch(lane.target) {
            case Gain:case Makeup:gain=amp(v);break;
            case Width:width=v*.01;break;
            case Balance:left=std::min(1.,1.-v*.01);right=std::min(1.,1.+v*.01);break;
            case Mix:mix=v*.01;break;
            case Threshold:threshold=v;break;
            case Ratio:ratio=v;break;
            case Feed:feed=v*.01;break;
            case Ceiling:threshold=amp(v);break;
            }
        }
    }
    Module(const QString &name,const Map &cfg,int hz,int channels,QString &error,bool offline,const Map &slot={}):key(name) {
        if(key=="vst") {
            vst=std::make_unique<Vst>(slot,hz,channels,offline);
            const auto id=vst->key();
            vst->configure(cfg.value("vstParams").toMap().value(id).toMap(),cfg.value("automation").toMap().value(id).toMap());
            if(!vst->error().isEmpty() && error.isEmpty())error=vst->error();
            return;
        }
        const auto curves=cfg.value("envelopes").toMap();
        if(!curves.isEmpty())for(const auto &spec:automation::parameters)if(key==spec.module) {
            List points;
            if(automation::canonical(spec.key,curves.value(spec.key),points) && !points.isEmpty())lanes.emplace_back(spec.target,points);
        }
        auto val=[&](const char *k,double v,double lo,double hi) {return bounded(cfg,k,v,lo,hi);};
        auto tc=[&](double ms){return std::exp(-1000./(ms*hz));};
        if(key=="gain") gain=amp(val("preamp",0,-36,24));
        if(key=="dc") filters.emplace_back(1,10,.707,0,hz);
        if(key=="eq") {
            auto freq=eqFrequencies(integer(cfg,"bands",10)),g=sampleValues(cfg.value("gains"));
            double q=freq.size()==31?4.318:freq.size()==15?2.14:1.414;
            for(size_t i=0;i<std::min(freq.size(),g.size());++i) if(std::abs(g[i])>.001 && freq[i]<hz*.49)
                filters.emplace_back(0,freq[i],q,std::clamp(g[i],-18.f,18.f),hz);
        }
        if(key=="peq") {
            const auto peaks=cfg.value("peaks").toList();
            for(const auto &entry:peaks.mid(0,16)) {
                auto m=entry.toMap();
                if(flag(m,"on",true)) filters.emplace_back(integer(m,"shape"),number(m,"hz",1000),number(m,"q",1),bounded(m,"db",0,-24,24),hz);
            }
        }
        if(key=="filter") filters.emplace_back(integer(cfg,"filterType",1),val("frequency",80,5,96000),val("q",.707,.1,30),val("filterDb",0,-24,24),hz);
        if(key=="fir") {
            kernel=firKernel(val("firHz",9000,5,96000),hz,flag(cfg,"firHigh"));
            for(int i=0;i<channels;++i) conv.push_back(std::make_unique<Convolver>(kernel));
        }
        if(key=="ir") {
            QString p=str(cfg,"impulse");
            if(!QFileInfo(p).isFile()) {error="IR · "+p;return;}
            auto data=excerpt(Map{{"type","file"},{"path",p}},hz,0,65536./hz);
            if(data.frames()==0) { error="IR · "+data.error; return; }
            mix=val("mix",100,0,100)*.01;
            for(int c=0;c<2;++c) {
                Samples h; h.reserve(data.frames());
                double energy=0;
                for(int i=0;i<data.frames();++i) { double v=data.pcm[2*i+c]; energy+=v*v; h.push_back(float(v)); }
                if(energy>1) for(auto &v:h) v=float(v/std::sqrt(energy));
                conv.push_back(std::make_unique<Convolver>(h));
            }
        }
        if(key=="stereo") {
            mode=integer(cfg,"matrix");
            double balance=val("balance",0,-100,100)*.01;
            left=std::min(1.,1.-balance); right=std::min(1.,1.+balance);
            width=val("width",100,0,250)*.01;
        }
        if(key=="polarity") {left=flag(cfg,"flipL")?-1:1; right=flag(cfg,"flipR")?-1:1;}
        if(key=="cross") {
            feed=val("feed",18,0,60)*.01;
            pole=std::exp(-tau*val("feedHz",700,30,10000)/hz);
        }
        if(key=="delay") {
            delayL.resize(size_t(qRound(val("leftMs",0,0,500)*hz*.001)));
            delayR.resize(size_t(qRound(val("rightMs",0,0,500)*hz*.001)));
        }
        attack=tc(val("attack",10,.1,500)); release=tc(val("release",150,2,3000));
        if(key=="compress") {
            threshold=val("threshold",-18,-80,0); ratio=val("ratio",3,1,40);
            gain=amp(val("makeup",0,-12,24));
        }
        if(key=="gate") { threshold=val("gateDb",-60,-100,-5); attack=tc(1); }
        if(key=="expand") { threshold=val("expandDb",-40,-90,-1); ratio=val("expandRatio",1.5,1,8); }
        if(key=="limit") { threshold=amp(val("ceiling",-1,-30,0)); release=tc(val("limRelease",80,2,2000)); }
    }
    void apply(float *buf,int frames,int ch,double time,double step) {
        const bool moving=!lanes.empty();
        for(auto &s:filters) for(int i=0;i<frames;++i) for(int c=0;c<ch;++c) {
            auto &v=buf[i*ch+c]; v=s.tick(v,c);
        }
        if(!conv.empty()) {
            for(int i=0;i<frames;++i) {
                if(moving)automate(time+i*step);
                for(int c=0;c<std::min(ch,int(conv.size()));++c) {
                    auto &v=buf[i*ch+c]; v=float(v*(1.-mix)+mix*conv[c]->tick(v));
                }
            }
        }
        if(key=="gain") {
            if(!moving)for(int i=0;i<frames*ch;++i)buf[i]*=float(gain);
            else for(int i=0;i<frames;++i) {
                automate(time+i*step);
                for(int c=0;c<ch;++c)buf[i*ch+c]*=float(gain);
            }
        }
        else if(key=="compress" || key=="limit" || key=="gate" || key=="expand") {
            bool limiter=key=="limit",compress=key=="compress",gate=key=="gate";
            for(int i=0;i<frames;++i) {
                if(moving)automate(time+i*step);
                auto p=buf+i*ch;
                double peak=0;
                for(int c=0;c<ch;++c) peak=std::max(peak,std::abs(double(p[c])));
                if(limiter) amount=std::min(1.-release*(1.-amount),threshold/std::max(1.e-12,peak));
                else {
                    double k=peak>env?attack:release;
                    env=env*k+peak*(1.-k);
                    double delta=db(env)-threshold;
                    if(compress) amount=amp(-std::max(0.,delta)*(1.-1./ratio));
                    else if(gate) amount=.99*amount+(delta>=0?.01:0.);
                    else amount=amp(std::max(-100.,std::min(0.,delta)*(ratio-1)));
                }
                for(int c=0;c<ch;++c) p[c]*=float(amount*gain);
            }
        } else if(key=="stereo" || key=="polarity") {
            for(int i=0;i<frames;++i) {
                if(moving)automate(time+i*step);
                float *p=buf+i*ch;
                double l=p[0],r=p[1],m=.5*(l+r),s=.5*(l-r)*width;
                switch(mode) {
                case 1:l=r=m;break;
                case 2:l=m-s;r=m+s;break;
                case 3:r=l;break;
                case 4:l=r;break;
                case 5:l=r=s;break;
                case 6:r=0;break;
                case 7:l=0;break;
                case 8:l=m;r=s;break;
                default:l=m+s;r=m-s;
                }
                p[0]=float(l*left); p[1]=float(r*right);
            }
        } else if(key=="cross") {
            for(int i=0;i<frames;++i) {
                if(moving)automate(time+i*step);
                auto p=buf+i*ch;
                lpL=lpL*pole+p[0]*(1-pole); lpR=lpR*pole+p[1]*(1-pole);
                p[0]=float((p[0]+feed*lpR)/(1+feed)); p[1]=float((p[1]+feed*lpL)/(1+feed));
            }
        } else if(key=="delay") {
            for(int i=0;i<frames;++i) {
                if(!delayL.empty()) { std::swap(buf[i*ch],delayL[idxL]); idxL=(idxL+1)%delayL.size(); }
                if(!delayR.empty()) { std::swap(buf[i*ch+1],delayR[idxR]); idxR=(idxR+1)%delayR.size(); }
            }
        }
    }
};
}
struct Dsp::State {
    int hz=0,ch=2;
    QString problem;
    double time=0.;
    std::vector<Module> chain;
};
Dsp::Dsp(const Map &config,int rate,int channels,bool offline):d(std::make_unique<State>()) {
    d->hz=rate; d->ch=std::clamp(channels,2,8);
    const auto nodes=activeNodes(config);
    if(!flag(config,"bypass"))
        for(const auto &id:orderedModules(config))
            if(flag(config,id)) {
                if(id=="vst") {
                    for(auto row:Vst::rack(config)) {
                        auto item=row.toMap();
                        if(flag(item,"on"))d->chain.emplace_back(id,config,rate,d->ch,d->problem,offline,item);
                    }
                } else d->chain.emplace_back(id,config,rate,d->ch,d->problem,offline);
            }
    for(size_t i=0;i<d->chain.size();++i)d->chain[i].code=nodeCode(nodes.value(i));
}
Dsp::~Dsp()=default;
bool Dsp::empty() const {return d->chain.empty();}
void Dsp::process(float *buf,int frames,double seconds,double speed,DspTap *tap) {
    if(d->chain.empty())return;
    if(seconds>=0)d->time=seconds;
    const double step=speed/d->hz;
    int prior=0;
    for(auto &module:d->chain) {
        if(tap)tap->before(module.code);
        if(module.vst) {
            module.vst->process(buf,frames,d->ch,d->time-prior*step,step);
            prior+=module.vst->latency();
            if(d->problem.isEmpty())d->problem=module.vst->error();
        } else module.apply(buf,frames,d->ch,d->time-prior*step,step);
        if(tap)tap->observe(module.code,buf,frames,d->ch,prior);
    }
    d->time+=frames*step;
    for(int i=0;i<frames*d->ch;++i) if(!std::isfinite(buf[i])) buf[i]=0;
}
double Dsp::response(double freq) const {
    double value=1.,w=tau*freq/d->hz;
    for(auto &module:d->chain) {
        value*=module.gain;
        for(auto &section:module.filters) value*=section.response(w);
        if(!module.kernel.empty()) {
            std::complex<double> h{};
            int i=0;
            for(auto v:module.kernel) h+=double(v)*std::polar(1.,-w*i++);
            value*=std::abs(h);
        }
    }
    return db(value);
}
double Dsp::reduction() const {
    double g=1.; for(auto &s:d->chain) g*=s.amount; return -db(g);
}
int Dsp::latency() const {
    int count=0;
    for(const auto &m:d->chain)if(m.vst)count+=m.vst->latency();
    return count;
}
Map Dsp::effectsStatus() const {
    Map out;
    for(const auto &m:d->chain)if(m.vst)out[m.vst->key()]=m.vst->status();
    return out;
}
QByteArray Dsp::snapshot(const QString &key) {
    for(auto &m:d->chain)if(m.vst && m.vst->key()==key)return m.vst->save();
    return {};
}
bool Dsp::updateVst(const Map &values,const Map &automation) {
    bool matched=false;
    for(auto &module:d->chain) if(module.vst && module.vst->error().isEmpty()) {
        const auto id=module.vst->key();
        module.vst->configure(values.value(id).toMap(),automation.value(id).toMap());
        matched=true;
    }
    return matched;
}
QString Dsp::error() const {return d->problem;}
}

#include "Acoustics.h"
#include "Studio.h"
#include <numeric>
#include <QtConcurrent>

namespace audio {
namespace {
struct Response {
    std::vector<double> x,y;
    explicit Response(const List &rows) {
        QMap<double,double> valid;
        for(auto &v:rows) {
            const auto p=v.toMap();
            const auto hz=number(p,"hz"),db=number(p,"db",500.);
            if(hz>=1. && hz<=384000. && std::abs(db)<300.)valid[hz]=db;
        }
        for(auto it=valid.cbegin();it!=valid.cend();++it){x.push_back(std::log2(it.key()));y.push_back(it.value());}
    }
    double get(double f) const {
        auto i=std::lower_bound(x.begin(),x.end(),f)-x.begin();
        if(!i)return y.front();
        if(i==x.size())return y.back();
        return std::lerp(y[i-1],y[i],(f-x[i-1])/(x[i]-x[i-1]));
    }
    double smooth(double f,double sigma) const {
        // Sample at equal log-frequency intervals even if the original
        // response has one linear FFT bin per row or irregular CSV spacing.
        double sum=0,w=0;
        for(int i=-8;i<=8;++i) {
            const double v=i*.375,g=std::exp(-.5*v*v);
            sum+=g*get(f+v*sigma);w+=g;
        }
        return sum/w;
    }
};
struct Bell {
    double hz,q,gain;
    double effect(double w,int rate) const {
        // RBJ peaking EQ, identical to the filter used by Dsp::Module.
        const double a=std::pow(10.,gain/40.),w0=tau*hz/rate;
        const double u=std::cos(w)-std::cos(w0),v=std::sin(w)*std::sin(w0)/(2.*q);
        return 10.*std::log10((u*u+v*v*a*a)/(u*u+v*v/(a*a)));
    }
};
double energy(const std::vector<double> &x) {return std::inner_product(x.begin(),x.end(),x.begin(),0.)/x.size();}
}
List readResponse(const QString &url,QString &error) {
    QFile f(asPath(url));
    if(!f.open(QIODevice::ReadOnly) || f.size()>16*1024*1024) {error="Unreadable response or larger than 16 MiB";return {};}
    List points;
    const QRegularExpression record(R"(^\s*([+\-0-9.eE]+)[,;\s]+([+\-0-9.eE]+)(?:[,;\s]|$))");
    while(!f.atEnd() && points.size()<200000) {
        const auto m=record.match(QString::fromUtf8(f.readLine(65536)));
        if(!m.hasMatch())continue;
        bool fOk=false,yOk=false;
        const double freq=m.captured(1).toDouble(&fOk),db=m.captured(2).toDouble(&yOk);
        if(fOk && yOk && freq>=1. && freq<=384000. && std::abs(db)<300.)points.append(Map{{"hz",freq},{"db",db}});
    }
    if(points.size()<8)error="Expected at least 8 rows of Hz and dB";
    return points;
}
List readCalibration(const Map &params,const QString &prefix,QString &error) {
    auto path=str(params,prefix+"Path");
    if(path.isEmpty())return {};
    auto points=readResponse(path,error);
    if(!error.isEmpty())return {};
    Response curve(points);
    if(curve.x.size()<8 || curve.x.back()-curve.x.front()<1. ||
       std::any_of(curve.y.begin(),curve.y.end(),[](double db){return std::abs(db)>40.;})) {
        error=prefix+" calibration requires relative values within +/-40 dB and at least eight frequencies over one octave";
        return {};
    }
    return points;
}
void applyCalibration(Map &result,const List &points,const Map &params,const QString &prefix) {
    if(points.isEmpty() || result.contains("error"))return;
    Response curve(points);
    const bool add=str(params,prefix+"Curve")=="correction";
    auto rows=result.value("response").toList();
    int corrected=0;
    for(auto &entry:rows) {
        auto row=entry.toMap();
        double x=std::log2(number(row,"hz")),raw=number(row,"db");
        if(!row.contains("rawDb"))row["rawDb"]=raw;
        if(x>=curve.x.front() && x<=curve.x.back()) {
            double change=(add?1.:-1.)*curve.get(x);
            row[prefix+"AdjustmentDb"]=change;
            row["db"]=raw+change;
            ++corrected;
        }
        entry=row;
    }
    if(!corrected){result["error"]=prefix+" calibration is outside the measurement bandwidth";return;}
    result["response"]=rows;
    result[prefix+"Calibration"]=Map{{"name",QFileInfo(asPath(str(params,prefix+"Path"))).fileName()},
        {"curve",add?"correction":"response"},{"points",int(curve.x.size())},{"adjustedBins",corrected},
        {"minHz",std::exp2(curve.x.front())},{"maxHz",std::exp2(curve.x.back())},
        {"scope","Magnitude only within calibration band. Phase, impulse, decay and SPL are unmodified."}};
}
List loopbackProfile(const Map &result) {
    if(integer(result,"type")!=3)return {};
    const auto rows=result.value("response").toList();
    // Normalize the raw transfer at the median of a one-third-octave
    // neighbourhood of 1 kHz. Never bake applied corrections back in.
    std::vector<double> levels;
    for(const auto &item:rows) {
        const auto row=item.toMap();
        if(std::abs(std::log2(number(row,"hz")/1000.))<=1./6.)
            levels.push_back(number(row,"rawDb",number(row,"db")));
    }
    if(levels.size()<3)return {};
    std::sort(levels.begin(),levels.end());
    const double center=levels[levels.size()/2];
    List curve;
    double prev=0;
    for(const auto &item:rows) {
        const auto row=item.toMap();
        const double f=number(row,"hz"),d=number(row,"rawDb",number(row,"db"))-center;
        if(f<20. || f>20000.)continue;
        if(std::abs(d)>40. || (prev>0 && f-prev>std::max(f*.15,2.*integer(result,"rate")/std::max(1,integer(result,"responseFft")))))return {};
        curve.append(Map{{"hz",f},{"db",d}});
        prev=f;
    }
    if(curve.size()<16 || number(curve.first().toMap(),"hz")>200. || prev<2000.)return {};
    return curve;
}
Map correction(const List &source,const List &target,const Map &params,int rate) {
    Response measured(source),reference(target);
    if(measured.x.size()<8 || (!target.isEmpty() && reference.x.size()<2))return {};
    const bool headphones=flag(params,"headphones");
    const double upper=std::min({std::exp2(measured.x.back()),bounded(params,"eqMaxHz",headphones?12000.:500.,50.,24000.),rate*.45});
    double bottom=std::max(std::log2(20.),measured.x.front()),top=std::log2(upper);
    if(!target.isEmpty()){bottom=std::max(bottom,reference.x.front());top=std::min(top,reference.x.back());}
    if(top-bottom<1.)return {};
    const int n=1+int((top-bottom)*36.);
    const double tilt=bounded(params,"targetTilt",0.,-6.,6.);
    const double lift=bounded(params,"maxBoost",headphones?4.:0.,0.,6.);
    int limit=std::clamp(integer(params,"bands",8),1,16);
    std::vector<double> freq(n),delta(n),desired(n),original(n),omega(n);
    for(int i=0;i<n;++i) {
        auto x=std::lerp(bottom,top,i/double(n-1));
        freq[i]=std::exp2(x);omega[i]=tau*freq[i]/rate;
        original[i]=measured.smooth(x,headphones?.075:.055);
        desired[i]=(target.isEmpty()?0.:reference.smooth(x,.06))+tilt*(x-std::log2(1000.));
        delta[i]=original[i]-desired[i];
    }
    auto sorted=delta;
    std::sort(sorted.begin(),sorted.end());
    double normalization=sorted[n/2];
    for(int i=0;i<n;++i){desired[i]+=normalization;delta[i]-=normalization;}
    const double before=std::sqrt(energy(delta));
    std::vector<Bell> filters;
    // Greedy least squares followed by coordinate refinement. Evaluate the
    // digital response, not an analog bell approximation, near Nyquist.
    auto add=[&](Bell b,double scale){
        for(int i=0;i<n;++i)delta[i]+=b.effect(omega[i],rate)*scale;
    };
    auto cost=[&](Bell b) {
        double sum=0;
        for(int i=0;i<n;++i) {
            double e=delta[i]+b.effect(omega[i],rate);
            sum+=e*e;
        }
        return sum/n+.0003*b.gain*b.gain;
    };
    auto refine=[&](Bell b){
        double best=cost(b);
        for(double step:{.15,.06,.025,.01}) {
            for(int dim=0;dim<3;++dim)for(double sign:{-1.,1.}) {
                auto p=b;
                if(dim==0)p.hz=std::clamp(p.hz*std::exp2(step*sign),freq.front(),freq.back());
                if(dim==1)p.q=std::clamp(p.q*std::exp2(step*sign*3.),.4,headphones?6.:10.);
                if(dim==2)p.gain=std::clamp(p.gain+step*sign*9.,-10.,lift);
                double score=cost(p);
                if(score<best){best=score;b=p;}
            }
        }
        return b;
    };
    for(int j=0;j<limit;++j) {
        const double start=energy(delta);
        double best=start;Bell candidate{};
        for(int i=0;i<n;i+=3) {
            double gain=std::clamp(-delta[i],-10.,lift);
            if(std::abs(gain)<.55)continue;
            if(std::any_of(filters.begin(),filters.end(),[&](Bell b){return std::abs(std::log2(b.hz/freq[i]))<.10;}))continue;
            for(double q:{.5,1.,2.,4.,6.,9.}) {
                if(headphones && q>6.)break;
                Bell b{freq[i],q,gain};
                const double score=cost(b);
                if(score<best) {best=score;candidate=b;}
            }
        }
        if(start-best<.006 || std::abs(candidate.gain)<.55)break;
        auto found=refine(candidate);
        filters.push_back(found);add(found,1.);
    }
    for(int pass=0;pass<2;++pass)for(auto &b:filters) {add(b,-1.);b=refine(b);add(b,1.);}
    List eq,curve;
    double maxGain=0.;
    std::sort(filters.begin(),filters.end(),[](Bell a,Bell b){return a.hz<b.hz;});
    for(auto b:filters)eq.append(Map{{"hz",b.hz},{"db",b.gain},{"q",b.q},{"on",true},{"shape",0}});
    for(int i=0;i<n;++i) {
        const auto pred=desired[i]+delta[i];
        curve.append(Map{{"hz",freq[i]},{"measured",original[i]},{"target",desired[i]},
            {"corrected",pred},{"eqDb",pred-original[i]},{"error",delta[i]}});
        maxGain=std::max(maxGain,pred-original[i]);
    }
    for(int i=0;i<2048;++i) {
        double w=tau*5.*std::pow(.098*rate,i/2047.)/rate,sum=0;
        for(auto &b:filters)sum+=b.effect(w,rate);
        maxGain=std::max(maxGain,sum);
    }
    return {{"eqBands",eq},{"eqPreview",curve},{"eqRate",rate},{"eqBefore",before},
            {"eqAfter",std::sqrt(energy(delta))},{"eqPreamp",maxGain>.01?-std::ceil(10.*(maxGain+1.))/10.:0.},
            {"eqMinHz",freq.front()},{"eqMaxHz",freq.back()},{"eqTargetTilt",tilt},{"eqMaxBoost",lift},
            {"eqProfile",headphones?"headphone":"room"},{"eqCustomTarget",!target.isEmpty()}};
}

void Studio::fitResponse(const QString &url,const QString &targetUrl,const Map &settings) {
    if(!beginJob("correction"))return;
    auto job=task;
    auto source=m_measurement.value("response").toList();
    const int rate=dspRate();
    auto w=new QFutureWatcher<Map>(this);
    connect(w,&QFutureWatcher<Map>::finished,this,[this,w,job]{
        auto result=w->result();w->deleteLater();
        if(!job->stop() && !result.contains("error")) {
            if(result.contains("title")){m_measurement.clear();measuredImpulse.reset();}
            m_measurement.insert(result);m_measurement["ticket"]=m_task.value("ticket");
            emit measurementChanged();scheduleSave();
        }
        finishJob(str(result,"error"));
    });
    w->setFuture(QtConcurrent::run(&workers,[url,targetUrl,settings,rate,job,source=std::move(source)]() mutable {
        try {
            QString error;
            if(!url.isEmpty())source=readResponse(url,error);
            List target;
            if(error.isEmpty() && !targetUrl.isEmpty())target=readResponse(targetUrl,error);
            if(!error.isEmpty())return Map{{"error",error}};
            job->percent=20;
            if(job->checkpoint())return Map{};
            auto data=correction(source,target,settings,rate);
            if(data.isEmpty())return Map{{"error","Insufficient frequency coverage for equalization"}};
            data["eqBandLimit"]=integer(settings,"bands",8);
            if(!url.isEmpty()) {
                data["type"]=5;data["title"]=QFileInfo(asPath(url)).fileName();
                data["rate"]=rate;data["points"]=source.size();
                List display;
                const int step=std::max(1,int((source.size()+2047)/2048));
                for(int i=0;i<source.size();i+=step)display.append(source[i]);
                std::sort(display.begin(),display.end(),[](auto &a,auto &b){return number(a.toMap(),"hz")<number(b.toMap(),"hz");});
                data["response"]=display;
            }
            return data;
        }catch(const std::exception &x){return Map{{"error",QString::fromUtf8(x.what())}};}
    }));
}
bool Studio::applyCorrection(bool undo) {
    if(undo) {
        if(priorEq.isEmpty())return false;
        m_dsp.insert(priorEq);priorEq.clear();
    } else {
        const auto bands=m_measurement.value("eqBands").toList();
        if(bands.isEmpty())return false;
        Map patch{{"peaks",bands},{"peq",true}};
        if(number(m_measurement,"eqPreamp")<0.) {
            patch["gain"]=true;
            patch["preamp"]=std::min(number(m_measurement,"eqPreamp"),flag(m_dsp,"gain")?number(m_dsp,"preamp"):0.);
        }
        auto normalized=normalizeDsp(patch);
        priorEq.clear();
        for(auto it=patch.begin();it!=patch.end();++it) {
            priorEq[it.key()]=m_dsp.value(it.key());m_dsp[it.key()]=normalized.value(it.key());
        }
    }
    rebuildDsp();scheduleSave();
    emit message(undo?trText("已还原均衡参数","EQ restored"):trText("已写入参数均衡器，总旁路状态保持不变","PEQ updated. Master bypass unchanged."));
    return true;
}
}

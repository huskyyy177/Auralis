#include "Inspection.h"
#include "Alignment.h"
#include "Vst.h"
#include "Inference.h"

using namespace audio;

namespace {
template<typename T> Map checkTransform(int n) {
    using C=std::complex<T>;
    std::vector<T> input(n),output(n);
    std::vector<C> expected(n/2+1),baseline(n/2+1),spectrum(n/2+1);
    // Closed-form forward bins include an off-centre impulse, DC, Nyquist,
    // a signed sine, and a phase-shifted cosine.
    for(int i=0;i<n;++i)input[i]=T(.05+((i&1)?-.09:.09)+.31*std::sin(tau*13*i/n)+
        .27*std::cos(tau*79*i/n+.8)+(i==17?.36:0.));
    for(int k=0;k<=n/2;++k)expected[k]=std::polar(T(.36/n),T(-tau*17*k/n));
    expected.front()+=T(.05);expected.back()+=T(.09);
    expected[13]+=C(0,T(-.155));expected[79]+=std::polar(T(.135),T(.8));
    List rows;
    double delta=0;
    for(auto backend:{TransformBackend::Default,TransformBackend::Avtx}) {
        RealTransform<T> transform(n,backend);
        transform.forward(input.data(),spectrum.data());
        const auto original=spectrum;
        transform.inverse(spectrum.data(),output.data());
        double peak=0,bin=0;
        for(int i=0;i<n;++i)peak=std::max(peak,double(std::abs(output[i]-input[i])));
        for(int i=0;i<=n/2;++i) {
            bin=std::max(bin,double(std::abs(original[i]/T(n)-expected[i])));
            if(backend==TransformBackend::Default)baseline[i]=original[i];
            else delta=std::max(delta,double(std::abs(original[i]-baseline[i]))/n);
        }
        const bool ok=spectrum==original && peak<(sizeof(T)==4?1.e-5:1.e-11) && bin<(sizeof(T)==4?1.e-6:1.e-12);
        rows.append(Map{{"backend",QString::fromLatin1(transform.backendName(backend))},{"pass",ok},
                        {"peakError",peak},{"binError",bin},{"inputPreserved",spectrum==original}});
    }
    return {{"length",n},{"backends",rows},{"delta",delta}};
}
Map nodeLatency(const Map &spec, const JobPtr &job) {
    auto meta=Vst::inspect(str(spec,"plugin"),48000);
    if(meta.contains("error"))return meta;
    Map slot{{"meta",meta},{"key","test"},{"on",true}};
    Map cfg{{"bypass",false},{"vst",true},{"effects",List{slot}},
        {"vstParams",Map{{"test",Map{{"18",1.}}}}},{"gain",false},{"limit",false}};
    auto t=toneTrack({{"kind",5},{"route",4},{"rate",48000},{"seconds",1.437}});
    return analyzeNodes(t,cfg,{{"from",.1},{"duration",5.}},job);
}
Map benchmarkWaves() {
    // A single differential sweep of 131,072 distinct stereo kernels.
    constexpr int n=131072,radius=173;
    Samples l(n+2*radius),r(l.size()),re(radius+1),im(radius+1);
    std::vector<double> scalar(n);
    for(int j=0;j<int(l.size());++j) {
        l[j]=float(std::cos(.55*j)+.17*std::cos(.02*j));
        r[j]=float(std::sin(.55*j+.01*std::sin(.1*j)));
    }
    for(int j=0;j<=radius;++j) {
        re[j]=float(std::cos(.55*j)/radius);
        im[j]=float(-std::sin(.55*j)/radius);
    }
    QElapsedTimer clock;clock.start();
    for(int j=0;j<n;++j) {
        auto x=l.data()+j+radius,y=r.data()+j+radius;
        float a=x[0]*re[0],b=0,c=y[0]*re[0],d=0;
        for(int i=1;i<=radius;++i) {
            a+=(x[i]+x[-i])*re[i];b+=(x[i]-x[-i])*im[i];
            c+=(y[i]+y[-i])*re[i];d+=(y[i]-y[-i])*im[i];
        }
        scalar[j]=.5*(double(a)*a+double(b)*b+double(c)*c+double(d)*d);
    }
    auto scalarNs=clock.nsecsElapsed();clock.restart();
    double error=0;
    for(int j=0;j<n;++j) {
        auto p=waveletPower(l.data()+radius+j,r.data()+radius+j,re.data(),im.data(),radius);
        error=std::max(error,std::abs(p-scalar[j]));
    }
    auto vectorNs=clock.nsecsElapsed();
    return {{"scalarMs",scalarNs/1.e6},{"simdMs",vectorNs/1.e6},{"maxPowerDelta",error},
        {"kernels",n},{"speedup",double(scalarNs)/std::max<qint64>(1,vectorNs)},{"target",simdTarget()}};
}
Map recovery(const Map &spec) {
    auto meta=Vst::inspect(str(spec,"plugin"),48000);
    if(meta.contains("error"))return meta;
    Map slot{{"meta",meta},{"key","test"},{"on",true}};
    Vst plugin(slot,48000,8);
    if(!plugin.error().isEmpty())return {{"error",plugin.error()}};
    plugin.configure({{"18",1.}},{}); // unity before and after the interruption
    int cursor=0;
    auto sample=[](int t,int c){return t<0?0.f:float(((t*13+c*21)%251-125)/128.);};
    double maxError=0;
    auto pump=[&](int n){
        Samples pcm(8*n);
        for(int i=0;i<n;++i)for(int c=0;c<8;++c)pcm[i*8+c]=sample(cursor+i,c);
        plugin.process(pcm.data(),n,8,cursor/48000.,1./48000.);
        for(int i=0;i<n;++i)for(int c=0;c<8;++c)
            maxError=std::max(maxError,std::abs(double(pcm[i*8+c])-sample(cursor+i-37,c)));
        cursor+=n;
    };
    pump(317);
    plugin.configure({{"18",.03125}},{});pump(127);
    const auto interrupted=plugin.status();
    plugin.configure({{"18",1.}},{});
    QElapsedTimer clock;clock.start();
    while(flag(plugin.status(),"recovering") && clock.elapsed()<9000) {
        QThread::msleep(3);pump(113);
    }
    const auto resumed=plugin.status();
    plugin.configure({{"18",.03125}},{});pump(97);
    const bool latched=!plugin.error().isEmpty() && !flag(plugin.status(),"recovering");
    Vst adjusted(slot,48000,8,true);
    adjusted.configure({{"18",.71875}},{});
    Samples impulse(128*8);std::fill_n(impulse.begin(),8,1.f);
    adjusted.process(impulse.data(),128,8,0.,1./48000.);
    return {{"interrupted",interrupted},{"resumed",resumed},{"latched",latched},{"maxError",maxError},
        {"dynamicDelay",adjusted.latency()},{"wet",impulse[53*8]},{"other",impulse[53*8+7]},
        {"ok",flag(interrupted,"recovering") && integer(resumed,"recoveries")==1 && latched &&
              maxError==0 && adjusted.latency()==53 && impulse[53*8]==.71875f && impulse[53*8+7]==1.f}};
}
}
// QA only. Receives a recipe of independent experiments and records the
// numerical output via the same core used by the desktop and MCP.
int runLab(const QStringList &args) {
    if(args.size()!=2)return 2;
    QFile source(args.first());
    if(!source.open(QIODevice::ReadOnly))return 3;
    auto cases=QJsonDocument::fromJson(source.readAll()).array().toVariantList();
    Map observations;
    for(auto entry:cases) {
        auto spec=entry.toMap(),options=spec.value("options").toMap();
        auto verb=str(spec,"op"),name=str(spec,"name");
        auto job=std::make_shared<Job>();
        QElapsedTimer clock;clock.start();
        Map out;
        try {
            auto a=probeFile(str(spec,"a"));
            if(verb=="transforms") {
                out={{"single",checkTransform<float>(1536)},{"double",checkTransform<double>(32768)}};
            } else if(verb=="compare") {
                auto d=compareTracks(a,probeFile(str(spec,"b")),options,job);
                out=d->results;
                if(!d->error.isEmpty())out["error"]=d->error;
            } else if(verb=="measure")out=testSignal(a,options,job);
            else if(verb=="insights") {
                auto source=analyze(a,options,job);
                if(!source->valid())out["error"]=source->error;
                else {
                    auto path=args.last()+".cache";
                    source->store(path);
                    auto d=Analysis::load(path,a,options);
                    QFile::remove(path);
                    if(!d){out["error"]="Cache round-trip";continue;}
                    out=d->summary();
                    out["multiHeight"]=d->multi.height();
                    out["hits"]=diagnosticQuery(*d,str(spec,"query"));
                    List peaks;
                    for(const auto &probe:spec.value("probes").toList()) {
                        const double hz=number(probe.toMap(),"hz"),time=number(probe.toMap(),"time");
                        const int y=qRound((1.-std::log1p(hz/40.)/std::log1p(d->rate/80.))*(d->multi.height()-1));
                        const int x=std::clamp(int(time/d->end*d->multi.width()),0,d->multi.width()-1);
                        peaks.append(d->multi.constScanLine(y)[x]*144./255.-144.);
                    }
                    out["probeLevels"]=peaks;
                }
            }
            else if(verb=="analyze")out=analyze(a,options,job)->stats;
            else if(verb=="duplicates") {
                List records;
                int index=0;
                for(const auto &v:spec.value("versions").toStringList()) {
                    auto track=probeFile(v);track["id"]=QString::number(++index);records.append(track);
                }
                out=findRecordings(records,options,job);
            }
            else if(verb=="benchmark") {
                List records;
                int index=0;
                a["id"]="reference";
                for(const auto &v:spec.value("versions").toStringList()) {
                    auto track=probeFile(v);track["id"]=QString::number(++index);records.append(track);
                }
                out=benchmarkVersions(a,records,options,job);
            }
            else if(verb=="nodes")out=analyzeNodes(a,spec.value("config").toMap(),options,job);
            else if(verb=="nodeLatency")out=nodeLatency(spec,job);
            else if(verb=="kernel")out=benchmarkWaves();
            else if(verb=="recovery")out=recovery(spec);
            else if(verb=="abx")out=abxStatistics(integer(spec,"correct"),integer(spec,"trials"));
            else out["error"]="Unknown operation";
        } catch(const std::exception &x) {out["error"]=QString::fromUtf8(x.what());}
        out["elapsedMs"]=clock.elapsed();
        observations.insert(name,out);
    }
    return writeBytes(args.last(),QJsonDocument::fromVariant(observations).toJson(QJsonDocument::Compact))?0:4;
}

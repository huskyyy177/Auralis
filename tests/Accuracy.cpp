#include "Inspection.h"
#include <numeric>
#ifdef AURALIS_FFTW
// Independent reference for the historical resampler tests.
#include <fftw3.h>
#endif

using namespace audio;
namespace {
struct Results {
    List rows;
    int failed=0;
    void add(const QString &name,bool pass,Map data) {
        data["test"]=name;data["pass"]=pass;
        rows.append(data);
        if(!pass)++failed;
        qInfo().noquote()<<(pass?"PASS":"FAIL")<<serial(data);
    }
    int finish(QString suite) {
        auto dir=QDir::current().absoluteFilePath(".build/accuracy");
        QDir().mkpath(dir);
        Map report{{"suite",suite},{"application",QCoreApplication::applicationVersion()},
                   {"date",QDate::currentDate().toString(Qt::ISODate)},{"total",rows.size()},{"failed",failed},{"results",rows}};
        if(!writeBytes(dir+"/"+suite+".json",QJsonDocument::fromVariant(report).toJson(QJsonDocument::Indented)))return 2;
        return failed || rows.isEmpty()?1:0;
    }
};

Map readMeter(const QString &path) {
    QString why;
    auto t=probeFile(path,&why);
    if(t.isEmpty())return {{"error",why}};
    t["preserveChannels"]=true;
    const int ch=integer(t,"channels");
    Reader src;
    if(ch<1 || ch>24 || !src.open(t,0,0.,{},ch))return {{"error",src.error()}};
    Loudness loud(src.rate(),ch,false,true,str(t,"layout"));
    int block=std::max(1,src.rate()/10);
    Samples data(block*ch);
    qint64 frames=0;
    double maxMoment=-180.,maxShort=-180.,peak=0.;
    for(int got=0;(got=src.read(data.data(),block))>0;) {
        loud.add(data.data(),got);
        for(int i=0;i<got*ch;++i)peak=std::max(peak,double(std::abs(data[i])));
        frames+=got;
        maxMoment=std::max(maxMoment,loud.momentary());
        maxShort=std::max(maxShort,loud.shortTerm());
    }
    maxMoment=std::max(maxMoment,loud.maximumMomentary());
    Map row{{"frames",frames},{"channels",ch},{"rate",src.rate()},{"bits",integer(t,"bits")},{"layout",str(t,"layout")},
            {"integrated",loud.integrated()},{"maxM",maxMoment},{"maxS",maxShort},{"lra",loud.range()},{"samplePeak",db(peak)}};
    loud.drainTruePeak();
    row["truePeak"]=loud.truePeak();
    if(!src.error().isEmpty() || src.decodeErrors())row["error"]=src.error();
    return row;
}
void itu(Results &out,const QDir &root,const QStringList &subset) {
    for(int i=2;i<=48;++i) {
        if(i>=31 && i<=40)continue;
        if(!subset.isEmpty() && !subset.contains(QString::number(i)))continue;
        const auto prefix=QString("%1_").arg(i,2,10,QChar('0'));
        auto files=root.entryList({prefix+"*.wav"},QDir::Files);
        if(files.size()!=1){out.add(prefix,false,{{"error","Expected one ITU file"}});continue;}
        const auto name=files.first();
        auto row=readMeter(root.absoluteFilePath(name));
        auto expected=i==2?-18.:i==11 || i==24?-180.:i==29?-69.5:i==30?-10.:
            (i>=41?(i%2==1?-24.:-23.):i<=15?-23.:-24.);
        auto delta=number(row,"integrated")-expected;
        row["target"]=expected;row["errorLU"]=delta;
        const bool ok=!row.contains("error") && number(row,"frames")>0 && integer(row,"rate")==48000 &&
           integer(row,"bits")==16 && (expected<=-175.?delta==0.:std::abs(delta)<=.1);
        out.add(name,ok,row);
    }
}

void ebu(Results &out,const QDir &root,const QStringList &subset) {
    const QRegularExpression pattern(R"(^seq-(3341|3342)-(\d+)-.*\.wav$)");
    for(const auto &name:root.entryList({"seq-*.wav"},QDir::Files,QDir::Name)) {
        auto m=pattern.match(name);
        if(!m.hasMatch() || (!subset.isEmpty() && !subset.contains(name)))continue;
        auto standard=m.captured(1);
        int k=m.captured(2).toInt();
        QString key;
        double expected=0.,lo=-.1,hi=.1;
        if(standard=="3342" && k>=1 && k<=4) {
            key="lra";expected=std::array<double,4>{10.,5.,20.,15.}[k-1];lo=-1.;hi=1.;
        } else if(standard=="3341" && k>=15 && k<=23) {
            key="truePeak";expected=k<19?-6.:k==19?3.:0.;lo=-.4;hi=.2;
        } else if(standard=="3341" && k>=1 && k<=6) {
            key="integrated";expected=k==2?-33.:-23.;
        } else if(standard=="3341" && (k==10 || k==13)) {
            key=k==10?"maxS":"maxM";expected=-23.;
        } else continue;
        auto row=readMeter(root.absoluteFilePath(name));
        double delta=number(row,key)-expected;
        row["target"]=expected;row["delta"]=delta;row["metric"]=key;row["acceptance"]=List{lo,hi};
        out.add(name,!row.contains("error") && row.contains(key) && delta>=lo && delta<=hi,row);
    }
    if(subset.isEmpty() && out.rows.size()!=60)out.add("Fixture count",false,{{"expected",60},{"found",out.rows.size()}});
}
bool writeFloat(const QString &name,const Samples &pcm,int rate) {
    QSaveFile file(name);
    if(!file.open(QIODevice::WriteOnly))return false;
    auto bytes=quint32(pcm.size()*sizeof(float));
    QDataStream s(&file);s.setByteOrder(QDataStream::LittleEndian);
    s.writeRawData("RIFF",4);s<<quint32(36+bytes);s.writeRawData("WAVEfmt ",8);
    s<<quint32(16)<<quint16(3)<<quint16(2)<<quint32(rate)<<quint32(rate*8)<<quint16(8)<<quint16(32);
    s.writeRawData("data",4);s<<bytes;
    return file.write(reinterpret_cast<const char*>(pcm.data()),bytes)==bytes && file.commit();
}
void converters(Results &out,const QString &dir) {
    // Both phases of the 2:1 decimator are measured in one stereo pass.
    constexpr int n=65536;
    Samples input(n*2);
    input[n]=1;input[n-1]=1;
    const auto name=dir+"/polyphase.wav";
    if(!writeFloat(name,input,96000)) {out.add("SRC",false,{{"error","Could not stage stimulus"}});return;}
    auto t=probeFile(name);
    for(int mode=0;mode<=2;++mode) {
        auto title=QStringList{"SWR 64","SoXR 24","SoXR 33"}.at(mode);
        t["resampler"]=mode;t["cutoff"]=.955;
        Reader r;Samples y(n+512);
        if(!r.open(t,48000)) {out.add(title,false,{{"error",r.error()}});continue;}
        int got=r.read(y.data(),n/2+256);
        if(got!=n/2 || !r.error().isEmpty()) {out.add(title,false,{{"frames",got},{"error",r.error()}});continue;}
#ifdef AURALIS_FFTW
        auto x=fftw_alloc_real(n);
        auto z=fftw_alloc_complex(n/2+1);
        auto plan=fftw_plan_dft_r2c_1d(n,x,z,FFTW_ESTIMATE);
        std::copy_n(y.begin(),n,x);
        fftw_execute(plan);
        auto magnitude=[&](int k){return std::hypot(z[k][0],z[k][1]);};
        double passMin=100.,passMax=-100.,stopPeak=-300.,dc=magnitude(0);
        for(int k=1;k<=n/2;++k) {
            double f=k*96000./n,level=20.*std::log10(std::max(1.e-15,magnitude(k)/dc));
            if(f>=20. && f<=20000.) {passMin=std::min(passMin,level);passMax=std::max(passMax,level);}
            if(f>=26000.)stopPeak=std::max(stopPeak,level);
        }
        fftw_destroy_plan(plan);fftw_free(x);fftw_free(z);
        out.add(title,std::abs(dc-1.)<.001 && passMax-passMin<.02 && stopPeak< -65.,
            {{"passMinDb",passMin},{"passMaxDb",passMax},{"rippleDb",passMax-passMin},{"stopAttenuationDb",-stopPeak},
             {"fft",n},{"rateIn",96000},{"rateOut",48000},{"dc",dc},{"cutoff",mode?.955:.97},
             {"passHz",List{20,20000}},{"stopHz",List{26000,48000}}});
#else
        out.add(title,false,{{"error","Requires FFTW double precision"}});
#endif
    }
}
void bench(Results &out) {
    QTemporaryDir dir(QDir::current().absoluteFilePath(".build/metrology-XXXXXX"));
    if(!dir.isValid()){out.add("staging",false,{});return;}
    auto job=std::make_shared<Job>();
    struct Case {int hz;double f,level,phase,length;};
    for(auto v:{Case{48000,1000,-1,0,1},Case{44100,613.125,-22.5,31.2,.85},
                Case{96000,12345.67,-48.03,-47.,.5},Case{48000,83.25,-83.5,127.,2.}}) {
        auto t=toneTrack({{"kind",1},{"freq",v.f},{"level",v.level},{"phase",v.phase},{"seconds",v.length},{"rate",v.hz}});
        auto row=testSignal(t,{{"type",0},{"freq",v.f},{"duration",v.length},{"channel",1}},job);
        double delta=number(row,"level",-180.)-v.level;
        out.add("Sine fit",!row.contains("error") && std::abs(delta)<=.01,
            {{"hz",v.f},{"rate",v.hz},{"phase",v.phase},{"frames",row.value("frames")},{"targetDbfs",v.level},
             {"measuredDbfs",row.value("level")},{"errorDb",delta},{"thdnDb",row.value("thdnDb")},{"window",row.value("window")},
             {"bandHz",row.value("measurementBandHz")},{"excludeDc",true}});
    }
    {
        // One known harmonic 80 dB below the fundamental, plus DC, on coherent bins.
        Samples x(48000*2);
        for(int i=0;i<48000;++i)x[2*i]=x[2*i+1]=float(.001+.5*std::sin(tau*i/48.)+.00005*std::cos(tau*i/24.));
        auto path=dir.filePath("harmonic.wav");
        if(!writeFloat(path,x,48000)){out.add("Harmonic",false,{});return;}
        auto row=testSignal(probeFile(path),{{"type",0},{"freq",1000.},{"duration",1.}},job);
        out.add("THD+N with H2",std::abs(number(row,"thdnDb")+80.)<.01,
            {{"sourceHz",1000.},{"harmonicHz",2000.},{"targetDb",-80.},{"thdnDb",row.value("thdnDb")},
             {"thdDb",row.value("distortionDb")},{"dc",row.value("dc")},{"rate",48000},{"frames",48000}});
    }
    converters(out,dir.path());
    {
        auto track=toneTrack({{"kind",5},{"level",-12},{"route",4},{"rate",44100},{"seconds",1.25}});
        auto diff=compareTracks(track,track,{{"auto",false},{"match",false}},job);
        const auto &m=diff->results;
        out.add("Identical null",diff->error.isEmpty() && number(m,"comparedFrames")==55125 &&
            number(m,"residualPeakLinear",1)==0 && number(m,"residualRmsLinear",1)==0,
            {{"frames",m.value("comparedFrames")},{"rate",44100},{"channels",2},{"peakLinear",m.value("residualPeakLinear")},
             {"rmsLinear",m.value("residualRmsLinear")},{"autoAlign",false},{"match",false}});
    }
    {
        constexpr int count=4096;constexpr quint32 seed=638221;
        QRandomGenerator r(seed);
        int a=0,changes=0,last=-1;
        for(int i=0;i<count;++i) {
            auto x=chooseBlindSource(r);
            if(x==0)++a;
            if(i && x!=last)++changes;
            last=x;
        }
        const auto p=binomialTail(13,16),reference=697./65536.;
        out.add("ABX",std::abs(a-2048)<128 && std::abs(changes-2048)<128 && std::abs(p-reference)<1e-12,
            {{"seed",seed},{"draws",count},{"A",a},{"B",count-a},{"transitions",changes},
             {"correct",13},{"trials",16},{"oneSided",p},{"reference",reference}});
    }
    {
        // Ten complete blocks with 25% duty, a different amplitude in each
        // block. Each 100 ms segment uses the same energy and peak.
        constexpr int rate=48000;
        Samples x(30*rate*2);
        for(int i=0;i<30*rate;++i) {
            const double a=.05*(1+i/(3*rate));
            const double y=i%4800<1200?a*std::sin(tau*i/48.):0.;
            x[2*i]=float(y);x[2*i+1]=float(.5*y);
        }
        auto path=dir.filePath("dynamics.wav");
        if(!writeFloat(path,x,rate)){out.add("Dynamics",false,{});return;}
        auto report=analyze(probeFile(path),{},job);
        auto m=report->stats;
        const auto drRef=20.*std::log10(.45/(.5*std::sqrt((.45*.45+.5*.5)*.5)));
        const auto rprRef=20.*std::log10(.5/.10);
        auto tp=number(m,"truePeak");
        const bool ok=report->valid() && integer(m,"drBlocks")==10 && integer(m,"psrWindows")==271 &&
            std::abs(number(m,"drMeter")-drRef)<1e-5 && std::abs(number(m,"rmsPercentileRange")-rprRef)<1e-5 &&
            std::abs(number(m,"plr")-tp+number(m,"lufs"))<1e-5 && number(m,"psr")>-10. && number(m,"psr")<30.;
        out.add("Dynamics",ok,{{"drBlocks",m.value("drBlocks")},{"drMeter",m.value("drMeter")},{"drExpected",drRef},
            {"rmsPercentileRange",m.value("rmsPercentileRange")},{"rprExpected",rprRef},{"psr",m.value("psr")},
            {"psrWindows",m.value("psrWindows")},{"plr",m.value("plr")},{"truePeak",tp},{"lufs",m.value("lufs")},
            {"lra",m.value("lra")},{"crest",m.value("crest")}});
    }
}
}
int measureAccuracy(const QStringList &args) {
    auto suite=args.value(0);
    auto dir=QDir(args.value(1,".build/"+suite));
    Results result;
    if(suite=="itu")itu(result,dir,args.mid(2));
    else if(suite=="ebu")ebu(result,dir,args.mid(2));
    else if(suite=="bench")bench(result);
    else return 2;
    return result.finish(suite);
}

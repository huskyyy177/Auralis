#include "Acoustics.h"
#include <numeric>
#include <bit>

namespace audio {
namespace {
double powerDb(double e){return 10.*std::log10(std::max(e,1.e-18));}
struct Regression {
    double x=0,y=0,xx=0,yy=0,xy=0,first=0,last=0;
    int n=0;
    void add(double t,double d) {
        if(!n)first=d;
        ++n;last=d;x+=t;y+=d;xx+=t*t;yy+=d*d;xy+=t*d;
    }
    Map estimate(double start,double end,double range) const {
        const double a=n*xx-x*x,b=n*yy-y*y,c=n*xy-x*y;
        double slope=a>1.e-18?c/a:0.;
        double r2=a*b>1.e-18?std::clamp(c*c/(a*b),0.,1.):0.;
        // The fit interval must actually have been observed at a sufficient
        // signal-to-noise ratio. A near-zero time is not a valid RT.
        const double minR2=start==0?.80:.90,required=-end+10.;
        QString reason;
        if(range<required)reason="noiseFloor";
        else if(n<16)reason="short";
        else if(slope>=0)reason="noDecay";
        else if(first<start-.7 || last>end+.7)reason="coverage";
        else if(r2<minR2)reason="nonlinear";
        Map result{{"valid",reason.isEmpty()},{"samples",n},{"r2",r2},{"slopeDbS",slope},{"fromDb",start},{"toDb",end},
                   {"minR2",minR2},{"minRangeDb",required}};
        if(n){result["observedFromDb"]=first;result["observedToDb"]=last;}
        if(reason.isEmpty())result["seconds"]=-60./slope;
        else result["reason"]=reason;
        return result;
    }
};
Map roomMetrics(const Samples &ir,int hz,int start,bool display) {
    const auto p=ir.data()+start;
    const int count=int(ir.size())-start;
    if(count<32)return {};
    const int block=std::max(8,std::min(hz/100,count/16));
    auto energy=[&](int from,int to){
        double e=0;
        for(int i=from;i<to;++i)e+=double(p[i])*p[i];
        return e;
    };
    double floor=0,maximum=0;
    const int tail=std::max(block,count/10);
    // Estimate background only in a stationary tail. Treat a still decaying
    // tail conservatively as a finite measurement rather than extrapolating.
    const double late=energy(count-tail,count)/tail;
    const double before=energy(count-2*tail,count-tail)/tail;
    if(before<2.*late)floor=late;
    int last=count;
    for(int i=0;i<count;i+=block) {
        int stop=std::min(count,i+block);
        double mean=energy(i,stop)/(stop-i);
        maximum=std::max(maximum,mean);
    }
    if(maximum<1.e-24)return {};
    double range=std::min(180.,powerDb(maximum/std::max(late,1.e-30)));
    if(floor>1.e-24) {
        // Exclude the noise-only tail. Subtract the estimated background
        // power from every remaining sample before integration.
        last=block;
        for(int i=0;i+block<=count;i+=block)
            if(energy(i,i+block)>floor*2.5*block)last=i+block;
    }
    std::vector<double> edc(last+1);
    double sum=0,moment=0,pk=0;
    for(int i=last-1;i>=0;--i) {
        const double e=double(p[i])*p[i];
        pk=std::max(pk,e);
        sum+=e-floor;
        moment+=i*(e-floor);
        edc[i]=std::max(sum,edc[i+1]);
    }
    if(edc[0]<=1.e-18)return {};
    const double total=edc[0];
    Map result{{"usableRangeDb",range},{"noiseDb",powerDb(late)},{"noiseCompensated",floor>0},
        {"integrationEnd",double(last)/hz},{"tsMs",std::max(0.,1000.*moment/(total*hz))}};
    for(int ms:{50,80}) {
        int i=qRound(hz*ms*.001);
        if(i>=count)continue;
        const double lateEnergy=edc[std::min(last,i)];
        const double early=std::max(0.,total-lateEnergy);
        if(ms==50)result["d50"]=100.*early/total;
        if(lateEnergy>1.e-15*total && early>0)result[QString("c%1").arg(ms)]=powerDb(early/lateEnergy);
    }
    Regression early,t20,t30;
    List curve;
    // Dense early samples for the direct sound and short reflections.
    int next=0;
    const double earlyEnd=std::min(.12*hz,.3*last);
    for(int i=0;i<last;++i) {
        const double t=double(i)/hz,d=powerDb(edc[i]/total);
        if(d<=0. && d>=-10.)early.add(t,d);
        if(d<=-5. && d>=-25.)t20.add(t,d);
        if(d<=-5. && d>=-35.)t30.add(t,d);
        if(display && i==next) {
            const int stride=i<earlyEnd?std::max(1,int(earlyEnd/320)):std::max(1,int((last-earlyEnd)/720));
            next=std::min(last,i+stride);
            double maximumLocal=0;
            for(int j=i;j<next;++j)maximumLocal=std::max(maximumLocal,double(p[j])*p[j]);
            curve.append(Map{{"time",t},{"db",d},{"etc",powerDb(maximumLocal/std::max(pk,1.e-24))}});
        }
    }
    Map fits{{"edt",early.estimate(0,-10,range)},{"t20",t20.estimate(-5,-25,range)},{"t30",t30.estimate(-5,-35,range)}};
    for(auto key:{"edt","t20","t30"}) {
        const auto fit=fits.value(key).toMap();
        if(flag(fit,"valid"))result[key]=fit["seconds"];
    }
    if(result.contains("t30") || result.contains("t20")) {
        bool longFit=result.contains("t30");
        result["rt60"]=result[longFit?"t30":"t20"];result["rtMethod"]=longFit?"T30":"T20";
    }
    result["fits"]=fits;
    if(display)result["decay"]=curve;
    return result;
}
// Two biquads per edge. Start filters at the direct arrival, avoiding
// contamination from the leading silence in the octave-band energy fit.
void butterworth(Samples &x,int hz,double f,bool highPass) {
    const double w=tau*f/hz,c=std::cos(w);
    for(double q:{.541196100146197,1.306562964876377}) {
        double a=std::sin(w)/(2.*q),a0=1.+a,a1=-2.*c/a0,a2=(1.-a)/a0;
        double b0=(1.+(highPass?c:-c))/(2.*a0),b1=highPass?-2.*b0:2.*b0,s=0,u=0;
        for(float &v:x) {
            double y=b0*v+s;s=b1*v-a1*y+u;u=b0*v-a2*y;v=float(y);
        }
    }
}
void waterfall(Map &result,const Samples &ir,int hz,int arrival,const JobPtr &job) {
    const int available=int(ir.size())-arrival;
    int n=std::clamp(int(std::bit_ceil(unsigned(hz*.16))),2048,131072);
    Fourier fft(n);Samples block(n),window(n);Bins bins(n/2+1);
    const int rows=std::clamp(available/(hz/100),5,64),cols=144;
    const double span=std::min(available*.92/hz,std::clamp(1.25*number(result,"rt60",.6),.15,5.));
    const double high=std::min(20000.,hz*.47);
    List frequencies,times,lines;
    double peak=-180;
    for(int j=0;j<cols;++j)frequencies.append(20.*std::pow(high/20.,j/double(cols-1)));
    // A flat left edge retains the impulse. The raised cosine at the far
    // edge suppresses spectral leakage from the right truncation.
    for(int i=0;i<n;++i)window[i]=i<n/2?1.f:float(.5-.5*std::cos(tau*i/n));
    for(int r=0;r<rows && !job->checkpoint();++r) {
        int offset=qRound(hz*span*r/(rows-1));
        times.append(double(offset)/hz);
        int length=std::max(0,std::min(n,available-offset));
        windowSamples(ir.data()+arrival+offset,window.data(),block.data(),length);
        std::fill(block.begin()+length,block.end(),0.f);
        fft.forward(block.data(),bins.data());
        List levels;
        for(const auto &v:frequencies) {
            double k=v.toDouble()*n/hz;
            int lo=std::clamp(qRound(k*.97153),1,n/2),hi=std::clamp(qRound(k*1.0293),lo,n/2);
            double e=0.;for(int i=lo;i<=hi;++i)e+=std::norm(bins[i]);
            double level=powerDb(e/(hi-lo+1));levels.append(level);peak=std::max(peak,level);
        }
        lines.append(Map{{"time",times.last()},{"db",levels}});
    }
    result["waterfall"]=lines;result["waterfallHz"]=frequencies;result["waterfallPeak"]=peak;
    result["waterfallFft"]=n;
}
}
void roomAnalysis(Map &result,const Samples &ir,int hz,const Map &params,const JobPtr &job) {
    const auto max=std::max_element(ir.begin(),ir.end(),[](float a,float b){return std::abs(a)<std::abs(b);});
    if(max==ir.end() || std::abs(*max)<1.e-9) {result["error"]="No impulse";return;}
    const int peak=int(max-ir.begin());
    int loc=0;
    while(loc<peak && std::abs(ir[loc])<.1*std::abs(*max))++loc;
    if(params.contains("arrivalMs"))loc=qRound(number(params,"arrivalMs")*.001*hz);
    if(loc<0 || loc>=int(ir.size())-32){result["error"]="Arrival outside the measured impulse";return;}
    result["arrivalSample"]=loc;result["arrivalMs"]=1000.*loc/hz;result["peakSample"]=peak;
    auto metrics=roomMetrics(ir,hz,loc,true);
    if(metrics.isEmpty()){result["error"]="Insufficient impulse energy";return;}
    result.insert(metrics);
    result["decayAvailable"]=metrics.contains("rt60");
    job->percent=34;
    List octaves;
    // Limit octave fitting to the useful decay interval on long recordings.
    const int frames=std::min(int(ir.size())-loc,int(std::min(30.,std::max(3.,number(result,"rt60",8.)*2.))*hz));
    for(double f:{31.5,63.,125.,250.,500.,1000.,2000.,4000.,8000.,16000.}) {
        if(job->checkpoint())return;
        if(f*std::sqrt(2.)>=hz*.48)break;
        Samples band(ir.begin()+loc,ir.begin()+loc+frames);
        butterworth(band,hz,f/std::sqrt(2.),true);
        butterworth(band,hz,f*std::sqrt(2.),false);
        auto row=roomMetrics(band,hz,0,false);
        row["hz"]=f;octaves.append(row);
        job->percent+=3;
    }
    result["octaves"]=octaves;
    waterfall(result,ir,hz,loc,job);
}
Samples deconvolve(const Samples &reference,const Samples &recorded,int hz,const JobPtr &job) {
    int length=int(std::min(reference.size(),recorded.size()));
    if(length<64 || length>4194304)return {};
    const int n=int(std::bit_ceil(unsigned(length)));
    Fourier fft(n);
    Samples block(n);Bins left(n/2+1),right(n/2+1);
    std::copy_n(reference.begin(),length,block.begin());fft.forward(block.data(),left.data());
    if(job->checkpoint())return {};
    std::fill(block.begin()+length,block.end(),0.f);
    std::copy_n(recorded.begin(),length,block.begin());fft.forward(block.data(),right.data());
    double peak=0;for(auto v:left)peak=std::max(peak,double(std::norm(v)));
    if(peak<1.e-16)return {};
    for(int k=0;k<=n/2;++k)right[k]=right[k]*std::conj(left[k])/float(std::norm(left[k])+peak*1.e-9);
    fft.inverse(right.data(),block.data());
    // The negative-time end of a circular deconvolution is not room decay.
    block.resize(std::min({n/2,length,15*hz}));
    return block;
}
void resonanceAnalysis(Map &result,const Map &params) {
    auto response=result.value("response").toList();
    List peaks;
    for(int i=1;i<response.size()-1;++i) {
        auto row=response.at(i).toMap();
        const double f=number(row,"hz"),a=number(row,"db");
        if(f>350.)break;
        if(a<=number(response[i-1].toMap(),"db") || a<number(response[i+1].toMap(),"db"))continue;
        int left=i,right=i;
        double low=a,high=a;
        while(left>0 && number(response[left].toMap(),"hz")>f*.85)low=std::min(low,number(response[--left].toMap(),"db"));
        while(right+1<response.size() && number(response[right].toMap(),"hz")<f*1.15)high=std::min(high,number(response[++right].toMap(),"db"));
        double prominence=a-std::max(low,high);
        if(prominence<3.)continue;
        int l=i,r=i;
        while(l>left && number(response[l].toMap(),"db")>a-3.)--l;
        while(r<right && number(response[r].toMap(),"db")>a-3.)++r;
        const double bw=number(response[r].toMap(),"hz")-number(response[l].toMap(),"hz");
        peaks.append(Map{{"hz",f},{"db",a},{"prominence",prominence},{"q",f/std::max(.01,bw)}});
    }
    result["resonances"]=peaks;
    if(!params.contains("lengthM") || !params.contains("widthM") || !params.contains("heightM"))return;
    const double x=bounded(params,"lengthM",5,1.,100.),y=bounded(params,"widthM",4,1.,100.),
        z=bounded(params,"heightM",2.7,1.,50.),temperature=bounded(params,"temperatureC",20.,-20.,50.);
    const double c=331.3+.606*temperature;
    auto limit=[&](double v){return std::min(32,int(600.*v/c));};
    List modes;
    for(int i=0;i<=limit(x);++i)for(int j=0;j<=limit(y);++j)for(int k=0;k<=limit(z);++k) {
        if(!i && !j && !k)continue;
        double f=.5*c*std::sqrt(i*i/(x*x)+j*j/(y*y)+k*k/(z*z));
        if(f>300)continue;
        int order=(i!=0)+(j!=0)+(k!=0);
        Map row{{"hz",f},{"nx",i},{"ny",j},{"nz",k},{"family",order==1?"axial":order==2?"tangential":"oblique"}};
        double best=std::max(1.5,f*.025);
        for(auto &peak:peaks) {
            double measured=number(peak.toMap(),"hz");
            if(std::abs(f-measured)<best) {best=std::abs(f-measured);row["nearestPeakHz"]=measured;}
        }
        modes.append(row);
    }
    std::sort(modes.begin(),modes.end(),[](const auto &a,const auto &b){return number(a.toMap(),"hz")<number(b.toMap(),"hz");});
    result["modes"]=modes.mid(0,512);result["soundSpeed"]=c;
    result["room"]=Map{{"lengthM",x},{"widthM",y},{"heightM",z},{"temperatureC",temperature}};
    if(number(result,"rt60")>0)result["schroederHz"]=2000.*std::sqrt(number(result,"rt60")/(x*y*z));
}
}

#include "Alignment.h"
#include "Spectral.h"
#include <bit>
#include <numeric>

namespace audio {
TimeMap::TimeMap(const Map &r) {
    offset=bounded(r,"offset",0.,-60.,60.);
    skew=bounded(r,"appliedPpm",0.,-5000.,5000.)*1.e-6;
    if(str(r,"appliedMode")!="nonlinear")return;
    const auto points=r.value("anchors").toList();
    const double hz=bounded(r,"rate",48000.,8000.,768000.);
    for(const auto &v:points) {
        auto p=v.toMap();
        if(!flag(p,"accepted") || !p.contains("fitSamples"))continue;
        double t=number(p,"time",-1),d=number(p,"fitSamples")/hz;
        if(!std::isfinite(t+d) || t<0 || t>864000 || std::abs(d-offset-t*skew)>2. ||
           (!knots.empty() && (t<=knots.back().first ||
            std::abs(d-knots.back().second)>.01*(t-knots.back().first))) || knots.size()>=128) {
            knots.clear();return;
        }
        knots.emplace_back(t,d);
    }
    if(knots.size()<3)knots.clear();
}
double TimeMap::delay(double time) const {
    if(knots.empty())return offset+skew*time;
    auto right=std::upper_bound(knots.begin(),knots.end(),time,
        [](double t,const auto &v){return t<v.first;});
    // Piecewise Hermite interpolation keeps the resampling ratio continuous.
    // Use local secants at the ends to avoid extrapolating a curved fit.
    auto gradient=[&](auto it){
        if(it==knots.begin())return ((it+1)->second-it->second)/((it+1)->first-it->first);
        if(it+1==knots.end())return (it->second-(it-1)->second)/(it->first-(it-1)->first);
        return ((it+1)->second-(it-1)->second)/((it+1)->first-(it-1)->first);
    };
    if(right==knots.begin() || right==knots.end()) {
        auto it=right==knots.begin()?right:right-1;
        const double dt=time-it->first;
        return it->second+skew*dt+(gradient(it)-skew)*std::clamp(dt,-1.,1.);
    }
    const auto &l=*(right-1);
    const double h=right->first-l.first,u=(time-l.first)/h;
    return std::lerp(l.second,right->second,u*u*(3.-2.*u))
           +h*u*(1.-u)*((1.-u)*gradient(right-1)-u*gradient(right));
}
double TimeMap::inverse(double target,double upper) const {
    if(source(0)>=target)return 0;
    if(source(upper)<=target)return upper;
    double lo=0,hi=upper;
    for(int i=0;i<60;++i) {
        double x=.5*(lo+hi);
        if(source(x)<target)lo=x;else hi=x;
    }
    return .5*(lo+hi);
}
bool TimeMap::integral(int rate) const {
    return knots.empty() && skew==0. && std::abs(offset*rate-std::round(offset*rate))<1.e-8;
}
namespace {
constexpr int phases=1024,taps=2*WarpedStereo::radius;
using Kernel=std::array<float,taps>;
const Kernel *sincTable() {
    // Blackman-Harris windowed sinc with phase interpolation and unity DC.
    static const auto table=[]{
        std::vector<Kernel> v(phases+1);
        for(int p=0;p<=phases;++p) {
            double sum=0;
            for(int i=0;i<taps;++i) {
                double d=i-(taps/2-1)-double(p)/phases,x=pi*d,theta=tau*d/taps;
                double w=.35875+.48829*std::cos(theta)+.14128*std::cos(theta*2)+.01168*std::cos(theta*3);
                double h=w*(std::abs(x)<1.e-14?1.:std::sin(x)/x);
                sum+=h;v[p][i]=float(h);
            }
            for(float &h:v[p])h=float(h/sum);
        }
        return v;
    }();
    return table.data();
}
void interpolateStereo(const float *center,double fraction,float *dest) {
    if(fraction<1.e-8 || fraction>1.-1.e-8) {
        if(fraction>.5)center+=2;
        dest[0]=center[0];dest[1]=center[1];return;
    }
    const double u=fraction*phases;
    const int p=int(u);
    auto h=sincTable()+p;
    const auto a=h[0].data(),b=h[1].data();
    const float w=float(u-p);
    const auto x=center-2*(taps/2-1);
    double l=0,r=0;
    for(int i=0;i<taps;++i) {
        const double f=a[i]+w*(b[i]-a[i]);
        l+=f*x[2*i];r+=f*x[2*i+1];
    }
    dest[0]=float(l);dest[1]=float(r);
}
}
Samples sampleGrid(const Samples &input,double first,double step,int count,const JobPtr &job) {
    if(count<=0 || !(step>0.) || !(first>=0.) || first+step*(count-1)>=input.size())return {};
    Samples out(count);
    auto table=sincTable();
    for(int i=0;i<count;++i) {
        if((i&4095)==0 && job->checkpoint())return {};
        const double at=first+i*step;
        const int center=int(at);
        const auto position=(at-center)*phases;
        const int index=int(position);
        const float delta=float(position-index);
        auto h=table[index].data(),g=table[index+1].data();
        double sum=0.;
        const int begin=center-(taps/2-1);
        for(int j=std::max(0,-begin);j<std::min(taps,int(input.size())-begin);++j)
            sum+=input[begin+j]*double(h[j]+delta*(g[j]-h[j]));
        out[i]=float(sum);
    }
    return out;
}

WarpedStereo::WarpedStereo(TimeMap timeline,int hz,double start):map(std::move(timeline)),rate(hz),
    cursor(qRound64(start*hz)),base(std::max<qint64>(0,qint64(std::floor(source(cursor)))-radius)),end(base) {
    if(!map.integral(rate))sincTable();
}
double WarpedStereo::source(qint64 frame) const {return frame+map.delay(double(frame)/rate)*rate;}
int WarpedStereo::read(Reader &reader,float *out,int frames) {
    if(frames<=0)return 0;
    const auto first=std::max<qint64>(0,qint64(std::floor(source(cursor)))-radius);
    const auto last=qint64(std::ceil(source(cursor+frames-1)))+radius+2;
    if(first>base) {
        const auto drop=std::min(first,end)-base;
        buffer.erase(buffer.begin(),buffer.begin()+2*drop);
        base+=drop;
    }
    if(!eof && last>end) {
        const auto more=int(last-end);
        buffer.resize(2*(last-base));
        const int got=reader.read(buffer.data()+2*(end-base),more);
        end+=got;
        eof=got<more;
        buffer.resize(2*(end-base));
    }
    int i=0;
    for(;i<frames;++i,++cursor) {
        const auto x=source(cursor);
        if(x>=end-1.e-8)break;
        const qint64 center=qint64(std::floor(x));
        if(center-radius>=base && center+radius<end)
            interpolateStereo(buffer.data()+2*(center-base),x-center,out+2*i);
        else if(std::abs(x-std::round(x))<1.e-8 && qRound64(x)>=base && qRound64(x)<end)
            std::copy_n(buffer.data()+2*(qRound64(x)-base),2,out+2*i);
        else {
            std::array<float,2*taps> edge{};
            for(int j=0;j<taps;++j) {
                auto k=center+j-(radius-1);
                if(k>=base && k<end)std::copy_n(buffer.data()+2*(k-base),2,edge.data()+2*j);
            }
            interpolateStereo(edge.data()+2*(radius-1),x-center,out+2*i);
        }
    }
    return i;
}

AlignedPair::AlignedPair(const Map &alignment,double first,double dbA,double dbB):
    warped(TimeMap(alignment),integer(alignment,"rate"),first),rate(integer(alignment,"rate")),
    gainA(float(amp(dbA))),gainB(float(amp(dbB))*(flag(alignment,"flipB")?-1.f:1.f)),start(first) {}
bool AlignedPair::open(const Map &first,const Map &second,const Interrupt &stop) {
    return a.open(first,rate,start,stop) && b.open(second,rate,warped.startTime(),stop);
}
int AlignedPair::read(float *x,float *y,float *difference,int frames) {
    const int count=std::min(a.read(x,frames),warped.read(b,y,frames));
    for(int i=0;i<2*count;++i) {
        x[i]*=gainA;
        y[i]*=gainB;
        difference[i]=x[i]-y[i];
    }
    return count;
}

namespace {
struct Point {
    double time=0,lag=0,score=0,contrast=0,fit=0;
    bool accepted=false;
};
double median(std::vector<double> q) {
    if(q.empty())return 0.;
    const auto middle=q.begin()+q.size()/2;
    std::nth_element(q.begin(),middle,q.end());
    return q.size()%2?*middle:.5*(*middle+*std::max_element(q.begin(),middle));
}
Samples mono(const Clip &clip,int sign) {
    Samples s(clip.frames());
    for(int i=0;i<clip.frames();++i)s[i]=.5f*(clip.pcm[2*i]+sign*clip.pcm[2*i+1]);
    return s;
}
int direction(const Clip &clip) {
    double lr=0;
    for(int i=0;i<clip.frames();++i)lr+=double(clip.pcm[2*i])*clip.pcm[2*i+1];
    return lr<0?-1:1;
}
// Maximize the continuous, band-limited cross-correlation about the integer
// peak. Analytic derivatives avoid the bias of a three-point parabolic fit.
double fineLag(const float *x,const float *y,int count,int sign,double &center) {
    const int n=int(std::bit_ceil(unsigned(count)));
    Fourier fft(n);
    Samples time(n);
    Bins a(n/2+1),b(n/2+1);
    for(int c=0;c<2;++c) {
        auto input=c?y:x;
        double mean=std::accumulate(input,input+count,0.)/count;
        for(int i=0;i<count;++i)time[i]=float((input[i]-mean)*(.5-.5*std::cos(tau*i/count)));
        std::fill(time.begin()+count,time.end(),0.f);
        fft.forward(time.data(),(c?b:a).data());
    }
    // A nonuniform transient can move the effective delay measurement away
    // from the geometric window centre. Its derivative energy sets the
    // first-order sensitivity to clock skew.
    Bins derivative(n/2+1);
    for(int k=1;k<n/2;++k)derivative[k]=a[k]*Complex(0,float(tau*k/n));
    fft.inverse(derivative.data(),time.data());
    double moment=0,energy=0;
    for(int i=0;i<count;++i) {
        const double power=double(time[i])*time[i];
        energy+=power;moment+=power*i;
    }
    if(energy>1.e-15)center=moment/energy;
    double lag=0.;
    for(int it=0;it<6;++it) {
        double g=0,h=0;
        std::complex<double> unit=std::polar(1.,tau*lag/n),rot=unit;
        for(int k=1;k<n/2;++k,rot*=unit) {
            const double w=tau*k/n;
            auto v=std::complex<double>(std::conj(a[k])*b[k])*rot;
            g-=w*v.imag();h-=w*w*v.real();
        }
        if(sign*h>=-1.e-16)break;
        const double step=std::clamp(g/h,-.35,.35);
        lag=std::clamp(lag-step,-.8,.8);
        if(std::abs(step)<1.e-7)break;
    }
    return std::abs(lag)<1.e-6?0:lag;
}
// Match a complete template against valid B windows only. This avoids
// large, spurious normalized peaks at the endpoints of the search.
Point locate(const Map &a,const Map &b,int hz,double time,double prediction,double radius,
             double width,const JobPtr &job,bool fine,double skew=0.) {
    auto cancelled=[&]{return job->stop();};
    const qint64 na=qRound64(number(a,"duration")*hz),nb=qRound64(number(b,"duration")*hz);
    int size=int(std::min<qint64>({qRound64(width*hz),na,nb}));
    if(size<64)return {};
    const auto ax=std::clamp<qint64>(qRound64(time*hz)-size/2,0,na-size);
    const auto expect=ax+qRound64(prediction*hz),search=qRound64(radius*hz);
    const auto by=std::max<qint64>(0,expect-search);
    const auto stop=std::min(nb,expect+search+size);
    if(stop-by<size)return {};
    // For long takes the sample clocks can differ by several samples
    // inside one template. Express the A template on the predicted B grid,
    // leaving a pure translation for the correlation peak to estimate.
    const int guard=std::abs(skew)*size>.03?WarpedStereo::radius+2+int(std::ceil(size*std::abs(skew))):0;
    const bool matchRate=guard>0 && ax>=guard && ax+size+guard<=na;
    const int margin=matchRate?guard:0;
    auto u=excerpt(a,hz,double(ax-margin)/hz,double(size+2*margin)/hz,cancelled);
    auto v=excerpt(b,hz,double(by)/hz,double(stop-by)/hz,cancelled);
    if(job->stop() || u.frames()<size || v.frames()<size)return {};
    const int sign=direction(u);
    auto x=mono(u,sign),y=mono(v,sign);
    const double step=matchRate?1./(1.+skew):1.;
    if(matchRate) {
        x=sampleGrid(x,margin+.5*size*(1.-step),step,size,job);
        if(int(x.size())!=size)return {};
    } else x.resize(size);
    const int len=int(y.size()),n=int(std::bit_ceil(unsigned(len)));
    const double mean=std::accumulate(x.begin(),x.end(),0.)/size;
    Fourier fft(n);Bins X(n/2+1),Y(n/2+1);
    Samples pad(n);
    double xx=0;
    for(int j=0;j<size;++j) {
        pad[j]=float(x[j]-mean);xx+=double(pad[j])*pad[j];
    }
    if(xx<1.e-14*size)return {};
    fft.forward(pad.data(),X.data());
    std::copy(y.begin(),y.end(),pad.begin());
    std::fill(pad.begin()+len,pad.end(),0.f);
    fft.forward(pad.data(),Y.data());
    for(int i=0;i<=n/2;++i)X[i]=std::conj(X[i])*Y[i];
    fft.inverse(X.data(),pad.data());
    double yy=0,sum=0;
    for(int i=0;i<size;++i){yy+=double(y[i])*y[i];sum+=y[i];}
    int best=0;
    double score=0;
    for(int i=0;i<=len-size;++i) {
        double divisor=xx*(yy-sum*sum/size);
        double value=divisor>xx*size*1.e-14?std::clamp(pad[i]/std::sqrt(divisor),-1.,1.):0.;
        pad[i]=float(value);
        if(std::abs(value)>std::abs(score)+1.e-6 || (std::abs(std::abs(score)-std::abs(value))<=1.e-6 &&
           std::abs(by+i-expect)<std::abs(by+best-expect))) {score=value;best=i;}
        if(i<len-size) {
            sum+=double(y[i+size])-y[i];
            yy+=double(y[i+size])*y[i+size]-double(y[i])*y[i];
        }
    }
    double second=0;
    for(int i=0;i<=len-size;++i)if(std::abs(i-best)>std::max(3,hz/500))
        second=std::max(second,std::abs(double(pad[i])));
    double center=.5*size;
    double extra=fine && std::abs(score)>.12?fineLag(x.data(),y.data()+best,size,score<0?-1:1,center):0.;
    const auto delta=(center-.5*size)*(step-1.);
    return {(ax+center+delta)/hz,(by+best-ax+extra-delta)/hz,score,std::abs(score)-second};
}
struct Line {double origin=0,slope=0;double at(double t)const{return origin+t*slope;}};
Line fitLine(std::vector<Point> &points,double fallback,int hz,bool nonlinear) {
    // Median of pair slopes first, then weighted least squares on inliers.
    std::vector<double> slopes,offsets;
    for(auto &x:points)if(x.accepted)
        for(auto &y:points)if(y.accepted && y.time>x.time+.025)
            slopes.push_back((y.lag-x.lag)/(y.time-x.time));
    Line l{fallback,median(slopes)};
    if(std::abs(l.slope)>.005)l.slope=0;
    for(auto &x:points)if(x.accepted)offsets.push_back(x.lag-l.slope*x.time);
    if(offsets.empty())return l;
    l.origin=median(offsets);
    for(auto &v:offsets)v=std::abs(v-l.origin);
    double tol=std::max(1.5/hz,median(offsets)*(nonlinear?8.:5.));
    double sw=0,st=0,sy=0,stt=0,sty=0;
    for(auto &x:points) {
        if(!x.accepted || std::abs(x.lag-l.at(x.time))>tol){x.accepted=false;continue;}
        double w=x.score*x.score;
        sw+=w;st+=w*x.time;sy+=w*x.lag;stt+=w*x.time*x.time;sty+=w*x.time*x.lag;
    }
    double denom=sw*stt-st*st;
    if(denom>1.e-10) {
        auto slope=(sw*sty-st*sy)/denom;
        if(std::abs(slope)<=.005)l={(sy-st*slope)/sw,slope};
    }
    return l;
}
}

Map estimateAlignment(const Map &a,const Map &b,const Map &opt,int hz,const JobPtr &job) {
    const bool automatic=flag(opt,"auto",true);
    Line trend;
    const double duration=std::min(number(a,"duration"),number(b,"duration"));
    const double anchor=bounded(opt,"anchor",0.,0.,std::max(0.,duration));
    const auto mode=str(opt,"drift","linear");
    const bool flexible=mode=="nonlinear",trackDrift=automatic && mode!="fixed" && duration>.3;
    const auto polarity=str(opt,"polarity","detect");
    Line fit{bounded(opt,"offset",0.,-20.,20.),bounded(opt,"ppm",0.,-5000.,5000.)*1.e-6};
    Point seed;
    std::vector<Point> pts;
    double confidence=0,ppm=0,scatter=0,sign=0;
    int accepted=0,attempted=0;
    bool rateSeeded=false;
    double seedRate=0.;
    QString applied=automatic?"fixed":(fit.slope==0.?"manual":"manualLinear");
    if(automatic) {
        fit={};
        const int rough=std::min(hz,12000);
        for(double time:{anchor+.22,anchor+2.,duration*.48,duration*.8,duration*.15}) {
            if(job->checkpoint())break;
            auto p=locate(a,b,rough,std::min(time,duration-.1),0.,3.,std::min(.28,duration*.3),job,false);
            if(std::abs(p.score)>std::abs(seed.score))seed=p;
            if(std::abs(seed.score)>.42 && seed.contrast>.015)break;
        }
        // A 280 ms template can smear badly on an unlocked recorder.
        // A short broadband template seeds the search in that case.
        const bool weakSeed=std::abs(seed.score)<.35 || seed.contrast<.015;
        if(trackDrift && weakSeed) {
            for(double time:{anchor+.22,anchor+2.,duration*.48,duration*.8,duration*.15}) {
                if(job->checkpoint())break;
                auto p=locate(a,b,rough,std::min(time,duration-.1),0.,3.,.018,job,false);
                if(p.contrast>.025 && std::abs(p.score)>std::max(.35,std::abs(seed.score)))seed=p;
                if(std::abs(seed.score)>.55 && seed.contrast>.025)break;
            }
        }
        const auto coarse=seed;
        if(std::abs(seed.score)>.11) {
            auto p=locate(a,b,hz,seed.time,seed.lag,.006,.06,job,true);
            if(std::abs(p.score)>.16)seed=p;
            fit.origin=seed.lag;
        }
        Line prediction{fit.origin,0.};
        if(trackDrift && std::abs(coarse.score)>.15 &&
            (duration>60. || weakSeed || std::abs(seed.score)<.5 || coarse.contrast<.02)) {
            // A local, two-sided pilot slope allows the accumulated offset
            // to exceed three seconds. Keep the final fit independent of
            // these pilot observations, which are at a different rate.
            std::vector<Point> pilot;
            for(double delta:{0.,.42,-.42,1.8,-1.8,5.,-5.,17.,-17.,49.,-49.}) {
                const double at=coarse.time+delta;
                if(job->checkpoint())break;
                if(at<.02 || at>duration-.02)continue;
                auto p=locate(a,b,rough,at,coarse.lag,.009+.0052*std::abs(delta),.018,job,true);
                if(std::abs(p.score)>.28 && p.contrast>.02){p.accepted=true;pilot.push_back(p);}
            }
            auto predicted=fitLine(pilot,coarse.lag,rough,false);
            double earliest=duration,latest=0;
            int votes=0;
            for(const auto &p:pilot)if(p.accepted && std::abs(p.lag-predicted.at(p.time))<.001) {
                earliest=std::min(earliest,p.time);latest=std::max(latest,p.time);++votes;
            }
            if(votes>=3 && latest-earliest>.8 && std::abs(predicted.at(coarse.time)-coarse.lag)<.012) {
                prediction=predicted;rateSeeded=true;seedRate=predicted.slope;
                fit=predicted;
            }
        }
        job->percent=3;
        const double begin=std::max(0.,-fit.origin),end=std::min(number(a,"duration"),(number(b,"duration")-fit.origin)/(1.+fit.slope));
        const double width=std::min({.08,4096./hz,std::max(.004,(end-begin)*.3)});
        const double edge=std::min((end-begin)*.15,width*.75+std::min(.15,.001*duration));
        const int count=trackDrift?std::clamp(int(duration/(flexible?.22:7.))+9,9,flexible?113:33):1;
        for(int i=0;i<count && !job->checkpoint();++i) {
            ++attempted;
            double t=count==1?seed.time:std::lerp(begin+edge,end-edge,double(i)/(count-1));
            const double radius=std::min({3.,250000./hz,.012+std::abs(t-seed.time)*(rateSeeded?.0003:.0025)});
            auto p=locate(a,b,hz,t,prediction.at(t),radius,width,job,true,prediction.slope);
            if(std::abs(p.score)>.15) {
                p.accepted=p.contrast>.009 || (!trackDrift && std::abs(p.score)>.7);
                pts.push_back(p);
            }
            job->percent=3+int(13*(i+1)/count);
        }
        auto estimated=fitLine(pts,fit.origin,hz,flexible);
        trend=estimated;
        for(auto &p:pts)if(p.accepted) {
            ++accepted;sign+=p.score;confidence+=std::abs(p.score);
            scatter+=std::pow((p.lag-estimated.at(p.time))*hz,2);
        }
        if(accepted) {
            confidence/=accepted;scatter=std::sqrt(scatter/accepted);
            if(accepted>=3 && trackDrift && accepted*3>=count) {
                ppm=estimated.slope*1.e6;
                fit=estimated;
                applied="linear";
                // Reject drift below the precision of the observed anchors.
                if(std::abs(fit.slope)*hz*(end-begin)<std::max(.0001,scatter*2./std::sqrt(accepted))) {
                    std::vector<double> offsets;
                    for(auto &p:pts)if(p.accepted)offsets.push_back(p.lag);
                    fit={median(offsets),0.};applied="fixed";
                }
                if(flexible && accepted>=5 && scatter>.002) {
                    bool sane=true;
                    Point *prev=nullptr;
                    for(auto &p:pts)if(p.accepted) {
                        if(prev && std::abs(p.lag-prev->lag)>.009*(p.time-prev->time))sane=false;
                        if(std::abs(p.lag-fit.at(p.time))>2.)sane=false;
                        prev=&p;
                    }
                    if(sane)applied="nonlinear";
                }
            } else {
                const Point *nearest=nullptr;
                for(auto &p:pts)if(p.accepted && (!nearest || std::abs(p.time-anchor)<std::abs(nearest->time-anchor)))nearest=&p;
                fit={nearest->lag,0.};
            }
        } else if(std::abs(seed.score)>.18 && seed.contrast>.009) {
            confidence=std::abs(seed.score);sign=seed.score;fit={seed.lag,0.};
        } else fit={};
    } else {
        const double time=std::clamp(anchor+.12,std::max(0.,-fit.origin),std::max(duration,std::max(0.,-fit.origin)));
        const auto p=locate(a,b,hz,time,fit.at(time),0.,.08,job,false);
        sign=p.score;confidence=std::abs(p.score);
    }
    if(std::abs(fit.origin*hz-std::round(fit.origin*hz))<1.e-6)fit.origin=std::round(fit.origin*hz)/hz;
    bool known=confidence>.18 && std::abs(sign)>.1*std::max(1,accepted);
    bool inverted=known && sign<0;
    List anchors;
    for(auto &p:pts) {
        p.fit=applied=="nonlinear" && p.accepted?p.lag:fit.at(p.time);
        anchors.append(Map{{"time",p.time},{"offsetSamples",p.lag*hz},{"fitSamples",p.fit*hz},
            {"correlation",p.score},{"contrast",p.contrast},{"accepted",p.accepted}});
    }
    Map result{{"rate",hz},{"automatic",automatic},{"alignment",std::copysign(confidence,sign)},
        {"alignmentReliable",!automatic || (known && std::abs(sign)>.6*confidence*std::max(1,accepted))},
        {"offset",fit.origin},{"offsetSamples",fit.origin*hz},{"driftPpm",ppm},{"appliedPpm",fit.slope*1.e6},
        {"appliedMode",applied},{"drift",mode},{"fitErrorSamples",scatter},{"anchors",anchors},{"inliers",accepted},{"windowsExamined",attempted},
        {"polarity",polarity},{"polarityKnown",known},{"inverted",inverted},
        {"flipB",polarity=="invert" || (inverted && polarity=="correct")}};
    if(rateSeeded)result["pilotPpm"]=seedRate*1.e6;
    result["clockEvidence"]=automatic?"insufficient":"manual";
    if(accepted>=3 && trackDrift) {
        std::vector<Point> used;
        double mean=0.,total=0.,stt=0.;
        for(const auto &p:pts)if(p.accepted) {
            used.push_back(p);
            const auto w=p.score*p.score;
            total+=w;mean+=w*(p.time-mean)/total;
        }
        for(const auto &p:used)stt+=std::pow(p.score*(p.time-mean),2);
        const auto span=used.back().time-used.front().time;
        result["anchorSpanSeconds"]=span;
        const double coverage=std::clamp(span/std::max(duration,1.e-9),0.,1.);
        result["coverage"]=coverage;
        result["trendPpm"]=trend.slope*1.e6;
        List local;
        for(int i=1;i<accepted;++i) {
            const auto &left=used[i-1],&right=used[i];
            const auto distance=right.time-left.time;
            if(distance<.025)continue;
            local.append(Map{{"time",.5*(left.time+right.time)},{"from",left.time},{"to",right.time},
                {"ppm",1.e6*(right.lag-left.lag)/distance},{"trendPpm",trend.slope*1.e6},
                {"minCorrelation",std::min(std::abs(left.score),std::abs(right.score))}});
        }
        result["clockIntervals"]=local;
        if(stt>1.e-12 && accepted*3>=attempted && span>.1) {
            // Leverage-adjusted sandwich covariance (HC3) of the weighted
            // slope, conditional on the retained anchors. It does not account
            // for systematic recorder error or correlated acoustic reflections.
            double variance=0.;
            for(const auto &p:used) {
                const double w=p.score*p.score,x=p.time-mean;
                const double leverage=w*(1./total+x*x/stt);
                const double e=p.lag-trend.at(p.time);
                variance+=std::pow(w*x*e/(stt*std::max(.000001,1.-leverage)),2);
            }
            static constexpr double critical[]={0,12.7062,4.3027,3.1824,2.7764,2.5706,2.4469,2.3646,2.306,2.2622,2.2281};
            const double df=accepted-2;
            const double t=df<=10?critical[int(df)]:1.959964+2.37227/df+2.8225/(df*df)+2.555/(df*df*df);
            const double se=1.e6*std::sqrt(variance),half=t*se;
            result["driftStdErrorPpm"]=se;
            result["driftLowPpm"]=trend.slope*1.e6-half;
            result["driftHighPpm"]=trend.slope*1.e6+half;
            result["intervalMethod"]="Approximate 95% t interval for the linear trend, WLS HC3 given accepted anchors. Independent errors assumed.";
            const bool reliable=flag(result,"alignmentReliable") && accepted>=5 && accepted*2>=attempted &&
                span>=1. && coverage>=.5 && confidence>=.4;
            if(reliable)result["clockEvidence"]=applied=="nonlinear"?"varying":"supported";
            else result["clockEvidence"]="limited";
        }
    }
    if(applied=="nonlinear") {
        result["trendOffsetSamples"]=fit.origin*hz;
        const auto initial=TimeMap(result).delay(0.);
        result["offset"]=initial;result["offsetSamples"]=initial*hz;
    }
    return result;
}
}

#include "ToneMetrics.h"
#include "Spectral.h"
#include <numeric>

namespace audio {
namespace {
using Vector=std::vector<double>;
using Complex64=std::complex<double>;
double power(const Vector &v) {
    return std::inner_product(v.begin(),v.end(),v.begin(),0.)/v.size();
}
// Analytic finite sum of exp(j*omega*k), stable at exact DC and full cycles.
Complex64 sum(double hz,int rate,int count) {
    const double a=pi*std::remainder(hz/double(rate),1.);
    if(std::abs(a)<1.e-16)return {double(count),0};
    return std::polar(1.,a*(count-1))*(std::sin(a*count)/std::sin(a));
}
bool fit(const Vector &x,int rate,const Vector &freq,Vector &v,const JobPtr &job) {
    const int n=int(x.size()),p=1+2*int(freq.size());
    std::vector<Vector> g(p,Vector(p));
    v.assign(p,0.);
    v[0]=std::accumulate(x.begin(),x.end(),0.);
    g[0][0]=n;
    for(int i=1;i<p;i+=2) {
        if(job->checkpoint())return false;
        const double a=freq[i/2];
        const auto dc=sum(a,rate,n);
        g[0][i]=g[i][0]=dc.real();g[0][i+1]=g[i+1][0]=dc.imag();
        const auto z=std::polar(1.,tau*a/rate);
        Complex64 w{1.,0.},b{};
        for(const auto sample:x) {b+=sample*w;w*=z;}
        v[i]=b.real();v[i+1]=b.imag();
        for(int j=1;j<p;j+=2) {
            const double f=freq[j/2];
            const auto plus=sum(a+f,rate,n),minus=sum(a-f,rate,n);
            g[i][j]=.5*(plus.real()+minus.real());
            g[i+1][j+1]=.5*(minus.real()-plus.real());
            g[i+1][j]=.5*(plus.imag()+minus.imag());
            g[i][j+1]=.5*(plus.imag()-minus.imag());
        }
    }
    for(int i=0;i<p;++i) {
        int pivot=i;
        for(int j=i+1;j<p;++j)if(std::abs(g[j][i])>std::abs(g[pivot][i]))pivot=j;
        if(std::abs(g[pivot][i])<1.e-10*n)return false;
        if(pivot!=i){std::swap(g[i],g[pivot]);std::swap(v[i],v[pivot]);}
        for(int j=i+1;j<p;++j) {
            const double ratio=g[j][i]/g[i][i];
            for(int k=i+1;k<p;++k)g[j][k]-=ratio*g[i][k];
            v[j]-=ratio*v[i];
        }
    }
    for(int i=p-1;i>=0;--i) {
        for(int j=i+1;j<p;++j)v[i]-=g[i][j]*v[j];
        v[i]/=g[i][i];
    }
    return true;
}
Map residualBand(const Vector &x,int rate,double low,double high,const JobPtr &job) {
    const int n=fftSize(int(std::min<size_t>(x.size(),65536)));
    Fourier fft(n);
    Samples w(n),block(n);Bins bins(n/2+1);
    for(int k=0;k<n;++k)w[k]=float(.5-.5*std::cos(tau*k/n));
    const auto first=std::clamp(int(std::ceil(low*n/rate)),1,n/2);
    const auto last=std::clamp(int(std::floor(high*n/rate)),1,n/2);
    if(last-first<2)return {{"error","Measurement band too narrow for these samples"}};
    double total=0,weight=0;
    for(int start=-n/2;start<int(x.size());start+=n/2) {
        if(job->checkpoint())return {};
        for(int k=0;k<n;++k) {
            const int i=start+k;
            if(i<0 || i>=int(x.size()))block[k]=0.f;
            else {block[k]=float(x[i]*w[k]);weight+=w[k]*w[k];}
        }
        fft.forward(block.data(),bins.data());
        for(int k=first;k<=last;++k)total+=std::norm(bins[k])*(k==n/2?1.:2.);
    }
    return {{"power",total/(weight*n)},{"firstHz",double(first)*rate/n},{"lastHz",double(last)*rate/n},
        {"resolutionHz",double(rate)/n},{"fft",n},{"window","Hann 50% overlap"}};
}
}
Map toneMetrics(const Vector &x,int hz,double f,double second,const Map &params,const JobPtr &job) {
    const bool dual=second>0;
    const auto count=int(x.size());
    const auto high=bounded(params,"bandHighHz",hz*.5,1.,hz*.5);
    const auto low=bounded(params,"bandLowHz",0.,0.,hz*.5);
    const bool band=low>0 || high<hz*.5;
    if(count<32 || f*count/hz<5. || f>=hz*.5 || (dual && (std::abs(second-f)<3.*hz/count || second>=hz*.5)))
        return {{"error","Insufficient frequency resolution"}};
    if(low>=high || f<low || f>high || (dual && (second<low || second>high)))
        return {{"error","Measurement band must contain the reference tone(s)"}};
    Vector freq{f};
    if(dual) {
        freq.push_back(second);
        for(auto v:{std::abs(f-second),f+second,std::abs(2*f-second),std::abs(2*second-f),2*f+second,2*second+f}) {
            if(v<=0 || v>=.5*hz)continue;
            if(std::none_of(freq.begin(),freq.end(),[v](double other){return std::abs(v-other)<1.e-6;}))freq.push_back(v);
        }
    } else for(int i=2;i<=std::clamp(integer(params,"harmonics",12),2,32) && i*f<.5*hz;++i)freq.push_back(i*f);
    for(int i=0;i<int(freq.size());++i)for(int j=0;j<i;++j)
        if(std::abs(freq[i]-freq[j])<double(hz)/count)return {{"error","Unresolved partials. Increase the analysis duration."}};
    int clips=0;
    double peak=0;
    for(double a:x) {
        if(!std::isfinite(a))return {{"error","Non-finite samples"}};
        peak=std::max(peak,std::abs(a));clips+=std::abs(a)>=.999999;
    }
    Vector coeff;
    if(!fit(x,hz,freq,coeff,job))return {{"error",job->stop()?"Cancelled":"Unresolved test frequencies"}};
    auto amplitude=[&](int i){return std::hypot(coeff[2*i+1],coeff[2*i+2]);};
    if(amplitude(0)<1.e-7 || (dual && amplitude(1)<1.e-7))return {{"error","No reference tone"}};
    double signal=0,distortion=0,fullResidual=0,inResidual=0;
    Map result{{"measurementBandHz",List{low,high}},{"excludeDc",true},{"window","Rectangular"},
        {"method","Joint least squares (DC, reference tones and partials)"},{"level",db(amplitude(0))},
        {"phase",std::atan2(coeff[1],coeff[2])*180./pi},{"dc",coeff[0]},{"clipSamples",clips},
        {"frequency",f},{"frames",count},{"rate",hz},{"bandLimited",band}};
    if(dual)result["level2"]=db(amplitude(1));
    List components;
    Vector residual=x;
    for(auto &a:residual)a-=coeff[0];
    const int references=dual?2:1;
    for(int i=0;i<int(freq.size());++i) {
        if(job->checkpoint())return {};
        const auto z=std::polar(1.,tau*freq[i]/hz);
        Complex64 w{1,0};
        for(auto &a:residual){a-=coeff[2*i+1]*w.real()+coeff[2*i+2]*w.imag();w*=z;}
        if(i<references) {
            signal+=.5*amplitude(i)*amplitude(i);
            if(i+1==references) {
                fullResidual=power(residual);inResidual=fullResidual;
                if(band) {
                    auto b=residualBand(residual,hz,low,high,job);
                    if(b.contains("error") || job->stop())return b;
                    inResidual=number(b,"power");result["bandAnalysis"]=b;
                }
            }
        } else {
            const bool inside=freq[i]>=low && freq[i]<=high;
            if(inside)distortion+=.5*amplitude(i)*amplitude(i);
            components.append(Map{{"frequency",freq[i]},{"db",db(amplitude(i))},{"dbc",db(amplitude(i)/amplitude(0))},
                {"phase",std::atan2(coeff[2*i+1],coeff[2*i+2])*180./pi},{"inBand",inside}});
        }
    }
    double noise=power(residual);
    if(band) {
        const auto b=residualBand(residual,hz,low,high,job);
        if(b.contains("error"))return b;
        noise=number(b,"power");
    }
    if(job->stop())return {};
    const auto toneFraction=signal/(signal+fullResidual);
    result["toneFraction"]=toneFraction;result["verifiedLevel"]=toneFraction>.5 && amplitude(0)>peak*.1;
    result["distortion"]=100.*std::sqrt(distortion/signal);result["distortionDb"]=db(std::sqrt(distortion/signal));
    result["thdn"]=100.*std::sqrt(inResidual/signal);result["thdnDb"]=db(std::sqrt(inResidual/signal));
    result["sinad"]=-db(std::sqrt(inResidual/signal));result["snr"]=-db(std::sqrt(noise/signal));
    result["fullBandSinad"]=-db(std::sqrt(fullResidual/signal));result["noiseDbfs"]=db(std::sqrt(noise));
    result["components"]=components;
    return result;
}
}

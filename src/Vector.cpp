// Keep target-specific intrinsics outside the Qt include graph.
#undef HWY_TARGET_INCLUDE
#define HWY_TARGET_INCLUDE "Vector.cpp"
#include <hwy/foreach_target.h>
#include <hwy/highway.h>
#include <cmath>

HWY_BEFORE_NAMESPACE();
namespace audio {
namespace HWY_NAMESPACE {
namespace hn = hwy::HWY_NAMESPACE;
const char *SimdKernel() {return hwy::TargetName(HWY_TARGET);}
void StereoKernel(const float *p,const float *w,float *out,int count,int mode) {
    const hn::ScalableTag<float> d;
    const int step=int(hn::Lanes(d));
    int i=0;
    // The pointer may already refer to the right channel. Leave the last
    // pair for the scalar tail so the second load cannot overrun that buffer.
    for(;i+step<count;i+=step) {
        hn::Vec<decltype(d)> l,r;
        hn::LoadInterleaved2(d,p+2*i,l,r);
        const auto v=mode==1?l:mode==2?r:hn::Mul(hn::Set(d,.5f),mode==4?hn::Sub(l,r):hn::Add(l,r));
        hn::StoreU(hn::Mul(v,hn::LoadU(d,w+i)),d,out+i);
    }
    for(;i<count;++i) {
        float x=p[2*i];
        if(mode!=1) {
            float r=p[2*i+1];
            x=mode==2?r:mode==4?.5f*(x-r):.5f*(x+r);
        }
        out[i]=x*w[i];
    }
}
void MagnitudeKernel(const float *bins,float *out,int count,float scale) {
    const hn::ScalableTag<float> d;
    const auto norm=hn::Set(d,scale);
    const int step=int(hn::Lanes(d));
    int i=0;
    for(;i+step<=count;i+=step) {
        hn::Vec<decltype(d)> re,im;
        hn::LoadInterleaved2(d,bins+2*i,re,im);
        const auto mag=hn::Sqrt(hn::MulAdd(re,re,hn::Mul(im,im)));
        hn::StoreU(hn::Mul(mag,norm),d,out+i);
    }
    for(;i<count;++i)out[i]=std::hypot(bins[2*i],bins[2*i+1])*scale;
}
void WindowKernel(const float *p,const float *w,float *out,int count) {
    const hn::ScalableTag<float> d;
    const int step=int(hn::Lanes(d));
    int i=0;
    for(;i+step<=count;i+=step) hn::StoreU(hn::Mul(hn::LoadU(d,p+i),hn::LoadU(d,w+i)),d,out+i);
    for(;i<count;++i) out[i]=p[i]*w[i];
}
// Independent accumulators keep long FIR partitions off a single dependency chain.
float DotKernel(const float *x,const float *h,int n) {
    const hn::ScalableTag<float> d;
    const int step=int(hn::Lanes(d));
    auto a=hn::Zero(d),b=hn::Zero(d),c=hn::Zero(d),e=hn::Zero(d);
    int i=0;
    for(;i+4*step<=n;i+=4*step) {
        a=hn::MulAdd(hn::LoadU(d,x+i),hn::LoadU(d,h+i),a);
        b=hn::MulAdd(hn::LoadU(d,x+i+step),hn::LoadU(d,h+i+step),b);
        c=hn::MulAdd(hn::LoadU(d,x+i+2*step),hn::LoadU(d,h+i+2*step),c);
        e=hn::MulAdd(hn::LoadU(d,x+i+3*step),hn::LoadU(d,h+i+3*step),e);
    }
    a=hn::Add(hn::Add(a,b),hn::Add(c,e));
    for(;i+step<=n;i+=step) a=hn::MulAdd(hn::LoadU(d,x+i),hn::LoadU(d,h+i),a);
    float value=hn::ReduceSum(d,a);
    for(;i<n;++i)value+=x[i]*h[i];
    return value;
}
// The CQT and Morlet kernels have even real and odd imaginary weights.
// Traverse both sides of the time center, reusing each load for both sums.
double WaveletKernel(const float *l,const float *r,const float *re,const float *im,int radius) {
    const hn::ScalableTag<float> d;
    const int step=int(hn::Lanes(d));
    auto al=hn::Zero(d),bl=hn::Zero(d),ar=hn::Zero(d),br=hn::Zero(d);
    int i=1;
    for(;i+step-1<=radius;i+=step) {
        auto pr=hn::LoadU(d,re+i),pi=hn::LoadU(d,im+i);
        const auto x=hn::LoadU(d,l+i),y=hn::Reverse(d,hn::LoadU(d,l-i-step+1));
        const auto u=hn::LoadU(d,r+i),v=hn::Reverse(d,hn::LoadU(d,r-i-step+1));
        al=hn::MulAdd(hn::Add(x,y),pr,al);bl=hn::MulAdd(hn::Sub(x,y),pi,bl);
        ar=hn::MulAdd(hn::Add(u,v),pr,ar);br=hn::MulAdd(hn::Sub(u,v),pi,br);
    }
    float a=hn::ReduceSum(d,al)+l[0]*re[0],b=hn::ReduceSum(d,bl);
    float c=hn::ReduceSum(d,ar)+r[0]*re[0],e=hn::ReduceSum(d,br);
    for(;i<=radius;++i) {
        a+=(l[i]+l[-i])*re[i];b+=(l[i]-l[-i])*im[i];
        c+=(r[i]+r[-i])*re[i];e+=(r[i]-r[-i])*im[i];
    }
    return .5*(double(a)*a+double(b)*b+double(c)*c+double(e)*e);
}
void DecimateKernel(const float *p,const float *weights,float *out,int n) {
    const hn::ScalableTag<float> d;
    const int step=int(hn::Lanes(d));
    int j=0;
    for(;j+step<n;j+=step) {
        const auto *center=p+2*j;
        hn::Vec<decltype(d)> v,lo,hi,unused;
        hn::LoadInterleaved2(d,center,v,unused);
        v=hn::Mul(v,hn::Set(d,.5f));
        for(int k=1;k<=23;k+=2) {
            hn::LoadInterleaved2(d,center-k,lo,unused);
            hn::LoadInterleaved2(d,center+k,hi,unused);
            v=hn::MulAdd(hn::Set(d,weights[k/2]),hn::Add(lo,hi),v);
        }
        hn::StoreU(v,d,out+j);
    }
    for(;j<n;++j) {
        float v=.5f*p[2*j];
        for(int k=1;k<=23;k+=2)v+=weights[k/2]*(p[2*j-k]+p[2*j+k]);
        out[j]=v;
    }
}
void AccumulateKernel(const float *x,const float *h,float *sum,int count) {
    const hn::ScalableTag<float> d;
    const int step=int(hn::Lanes(d));
    int i=0;
    for(;i+step<=count;i+=step) {
        hn::Vec<decltype(d)> xr,xi,hr,hi,r,j;
        hn::LoadInterleaved2(d,x+2*i,xr,xi);
        hn::LoadInterleaved2(d,h+2*i,hr,hi);
        hn::LoadInterleaved2(d,sum+2*i,r,j);
        r=hn::NegMulAdd(xi,hi,hn::MulAdd(xr,hr,r));
        j=hn::MulAdd(xi,hr,hn::MulAdd(xr,hi,j));
        hn::StoreInterleaved2(r,j,d,sum+2*i);
    }
    for(;i<count;++i) {
        int k=2*i;
        sum[k]+=x[k]*h[k]-x[k+1]*h[k+1];
        sum[k+1]+=x[k]*h[k+1]+x[k+1]*h[k];
    }
}
void OutputKernel(const float *p,float *out,float gain,int count) {
    const hn::ScalableTag<float> d;
    auto g=hn::Set(d,gain),a=hn::Set(d,-1.f),b=hn::Set(d,1.f);
    const int step=int(hn::Lanes(d));
    int i=0;
    for(;i+step<=count;i+=step) {
        auto scaled=hn::Mul(hn::LoadU(d,p+i),g);
        hn::StoreU(hn::Min(b,hn::Max(a,scaled)),d,out+i);
    }
    for(;i<count;++i) {float v=p[i]*gain;out[i]=v>1.f?1.f:v< -1.f?-1.f:v;}
}
}
}
HWY_AFTER_NAMESPACE();
#if HWY_ONCE
namespace audio {
HWY_EXPORT(SimdKernel);
HWY_EXPORT(StereoKernel);
HWY_EXPORT(MagnitudeKernel);
const char *simdTarget() {return HWY_DYNAMIC_DISPATCH(SimdKernel)();}
void windowStereo(const float *p,const float *w,float *out,int n,int mode) {HWY_DYNAMIC_DISPATCH(StereoKernel)(p,w,out,n,mode);}
void magnitudeBins(const float *p,float *out,int n,float norm){HWY_DYNAMIC_DISPATCH(MagnitudeKernel)(p,out,n,norm);}
HWY_EXPORT(WindowKernel);
HWY_EXPORT(OutputKernel);
HWY_EXPORT(DotKernel);
HWY_EXPORT(WaveletKernel);
HWY_EXPORT(DecimateKernel);
double waveletPower(const float *l,const float *r,const float *re,const float *im,int radius){
    return HWY_DYNAMIC_DISPATCH(WaveletKernel)(l,r,re,im,radius);
}
void decimateHalf(const float *p,const float *w,float *out,int count){
    HWY_DYNAMIC_DISPATCH(DecimateKernel)(p,w,out,count);
}
HWY_EXPORT(AccumulateKernel);
float dotSamples(const float *x,const float *h,int n) {return HWY_DYNAMIC_DISPATCH(DotKernel)(x,h,n);}
void accumulateBins(const float *x,const float *h,float *sum,int n) {HWY_DYNAMIC_DISPATCH(AccumulateKernel)(x,h,sum,n);}
void windowSamples(const float *p,const float *w,float *out,int n) {HWY_DYNAMIC_DISPATCH(WindowKernel)(p,w,out,n);}
void scaleOutput(const float *p,float *out,float gain,int n) {HWY_DYNAMIC_DISPATCH(OutputKernel)(p,out,gain,n);}
}
#endif

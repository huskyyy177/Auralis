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
HWY_EXPORT(AccumulateKernel);
float dotSamples(const float *x,const float *h,int n) {return HWY_DYNAMIC_DISPATCH(DotKernel)(x,h,n);}
void accumulateBins(const float *x,const float *h,float *sum,int n) {HWY_DYNAMIC_DISPATCH(AccumulateKernel)(x,h,sum,n);}
void windowSamples(const float *p,const float *w,float *out,int n) {HWY_DYNAMIC_DISPATCH(WindowKernel)(p,w,out,n);}
void scaleOutput(const float *p,float *out,float gain,int n) {HWY_DYNAMIC_DISPATCH(OutputKernel)(p,out,gain,n);}
}
#endif

#include "Transform.h"
#include <algorithm>
#include <cstring>
#include <mutex>
#include <stdexcept>
#include <type_traits>
#ifdef AURALIS_FFTW
#include <fftw3.h>
#endif
extern "C" {
#include <libavutil/tx.h>
#include <libavutil/mem.h>
}

namespace audio {
namespace {
#ifdef AURALIS_FFTW
constexpr auto preferred=TransformBackend::Fftw;
std::mutex &plannerLock(){static std::mutex lock;return lock;}
template<typename T> struct Fftw;
template<> struct Fftw<float> {
    using Handle=fftwf_plan;
    using Pair=fftwf_complex;
    static inline const auto forward=fftwf_plan_dft_r2c_1d;
    static inline const auto inverse=fftwf_plan_dft_c2r_1d;
    static inline const auto execute=fftwf_execute;
    static inline const auto destroy=fftwf_destroy_plan;
};
template<> struct Fftw<double> {
    using Handle=fftw_plan;
    using Pair=fftw_complex;
    static inline const auto forward=fftw_plan_dft_r2c_1d;
    static inline const auto inverse=fftw_plan_dft_c2r_1d;
    static inline const auto execute=fftw_execute;
    static inline const auto destroy=fftw_destroy_plan;
};
#else
constexpr auto preferred=TransformBackend::Avtx;
#endif
}

template<typename T> struct RealTransform<T>::Plan {
    T *time=nullptr;
    Bin *bins=nullptr;
    AVTXContext *avForward=nullptr,*avInverse=nullptr;
    av_tx_fn avFwd=nullptr,avBack=nullptr;
#ifdef AURALIS_FFTW
    using Api=Fftw<T>;
    typename Api::Handle fwd=nullptr,back=nullptr;
#endif
    ~Plan() {
#ifdef AURALIS_FFTW
        if(fwd || back) {
            std::lock_guard guard(plannerLock());
            if(fwd)Api::destroy(fwd);
            if(back)Api::destroy(back);
        }
#endif
        av_tx_uninit(&avForward);av_tx_uninit(&avInverse);
        av_free(time);av_free(bins);
    }
    void prepare(int n,TransformBackend backend) {
        static_assert(sizeof(Bin)==2*sizeof(T) && std::is_trivially_copyable_v<Bin>);
        if(n<2 || n%2)throw std::invalid_argument("A real FFT requires a positive even length");
        time=static_cast<T*>(av_malloc_array(n,sizeof(T)));
        bins=static_cast<Bin*>(av_malloc_array(n/2+1,sizeof(Bin)));
        if(!time || !bins)throw std::bad_alloc();
        if(backend==TransformBackend::Default)backend=preferred;
        if(backend==TransformBackend::Avtx) {
            const T norm=T(1)/n,unity=T(1);
            const auto type=std::is_same_v<T,float>?AV_TX_FLOAT_RDFT:AV_TX_DOUBLE_RDFT;
            if(av_tx_init(&avForward,&avFwd,type,0,n,&unity,0)<0 ||
               av_tx_init(&avInverse,&avBack,type,1,n,&norm,0)<0)
                throw std::runtime_error("Cannot initialize FFmpeg real FFT");
            return;
        }
#ifdef AURALIS_FFTW
        auto *pairs=reinterpret_cast<typename Api::Pair*>(bins);
        std::lock_guard guard(plannerLock());
        fwd=Api::forward(n,time,pairs,FFTW_ESTIMATE);
        back=Api::inverse(n,pairs,time,FFTW_ESTIMATE);
        if(!fwd || !back)throw std::runtime_error("Cannot initialize FFTW plan");
#else
        throw std::invalid_argument("FFTW support was disabled at build time");
#endif
    }
};

template<typename T> RealTransform<T>::RealTransform(int n,TransformBackend backend)
    :size(n),plan(std::make_unique<Plan>()) {
    plan->prepare(n,backend);
}
template<typename T> RealTransform<T>::~RealTransform()=default;
template<typename T> const char *RealTransform<T>::backendName(TransformBackend backend) {
    if(backend==TransformBackend::Default)backend=preferred;
    if(backend==TransformBackend::Avtx)return "FFmpeg RDFT";
#ifdef AURALIS_FFTW
    return std::is_same_v<T,float>?fftwf_version:fftw_version;
#else
    return "Unavailable";
#endif
}
template<typename T> T *RealTransform<T>::input() const {return plan->time;}
template<typename T> const typename RealTransform<T>::Bin *RealTransform<T>::forwardBuffer() const {
#ifdef AURALIS_FFTW
    if(plan->fwd)Fftw<T>::execute(plan->fwd);
    else
#endif
        plan->avFwd(plan->avForward,plan->bins,plan->time,sizeof(T));
    return plan->bins;
}
template<typename T> void RealTransform<T>::forward(const T *src,Bin *dest) const {
    if(src!=plan->time)std::memcpy(plan->time,src,sizeof(T)*size);
    const auto *out=forwardBuffer();
    if(dest!=out)std::memcpy(dest,out,sizeof(Bin)*(size/2+1));
}
template<typename T> void RealTransform<T>::inverse(const Bin *src,T *dest) const {
    // Both libraries can overwrite the complex input during C2R.
    if(src!=plan->bins)std::memcpy(plan->bins,src,sizeof(Bin)*(size/2+1));
#ifdef AURALIS_FFTW
    if(plan->back) {
        Fftw<T>::execute(plan->back);
        const T scale=T(1)/size;
        for(int i=0;i<size;++i)dest[i]=plan->time[i]*scale;
        return;
    }
#endif
    plan->avBack(plan->avInverse,plan->time,plan->bins,sizeof(Bin));
    if(dest!=plan->time)std::memcpy(dest,plan->time,sizeof(T)*size);
}
template class RealTransform<float>;
template class RealTransform<double>;
}

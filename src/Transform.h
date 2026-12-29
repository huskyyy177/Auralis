#pragma once
#include <complex>
#include <memory>
#include <vector>

namespace audio {
using Complex=std::complex<float>;
using Bins=std::vector<Complex>;
enum class TransformBackend {Default,Fftw,Avtx};

// R2C returns N / 2 + 1 unscaled bins. C2R applies 1 / N and preserves its
// input. A plan owns its scratch buffers and is used by a single worker.
// Plan creation and destruction belong outside the audio callback.
template<typename T> class RealTransform {
public:
    using Bin=std::complex<T>;
    explicit RealTransform(int n,TransformBackend backend=TransformBackend::Default);
    ~RealTransform();
    RealTransform(const RealTransform&)=delete;
    RealTransform &operator=(const RealTransform&)=delete;
    void forward(const T *src,Bin *dest) const;
    void inverse(const Bin *src,T *dest) const;
    // The returned pointers are valid until the next use of this plan.
    T *input() const;
    const Bin *forwardBuffer() const;
    static const char *backendName(TransformBackend backend=TransformBackend::Default);
    const int size;
private:
    struct Plan;
    std::unique_ptr<Plan> plan;
};
extern template class RealTransform<float>;
extern template class RealTransform<double>;
using Fourier=RealTransform<float>;
using PrecisionFourier=RealTransform<double>;
}

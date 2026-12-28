#include "Perception.h"
#include <gstpeaq/auralis_peaq.h>
extern "C" {
#include <libavutil/opt.h>
#include <libswresample/swresample.h>
}

namespace audio {
struct PerceptualGrade::Stream {
    static constexpr int outputRate=48000;
    static constexpr int capacity=32768;
    const int inputRate;
    Map result;
    SwrContext *resampler=nullptr;
    GstPeaq *model=nullptr;
    qint64 processed=0;
    Samples quad,converted,left,right;
    double energyA=0.,energyB=0.;
    Stream(const QString &mode,int hz,double level,double duration):inputRate(hz) {
        result={{"model",mode},{"implementation","GstPEAQ 0.6.1 / Auralis"},{"reference","A"},
            {"fullScaleSpl",level},{"rate",outputRate},{"inputRate",hz},{"conformant",false},{"available",false}};
        if(mode=="off"){result["reason"]="disabled";return;}
        if(duration<1.){result["reason"]="tooShort";return;}
        if(hz!=outputRate) {
            AVChannelLayout channels=AV_CHANNEL_LAYOUT_QUAD;
            // All four channels use the same filter and timeline. No rematrixing,
            // independent gain changes, peak normalization or int conversion.
            if(swr_alloc_set_opts2(&resampler,&channels,AV_SAMPLE_FMT_FLT,outputRate,
                    &channels,AV_SAMPLE_FMT_FLT,hz,0,nullptr)<0) {result["reason"]="resampler";return;}
            av_opt_set_int(resampler,"resampler",SWR_ENGINE_SOXR,0);
            av_opt_set_double(resampler,"precision",28.,0);
            if(swr_init(resampler)<0) {result["reason"]="resampler";return;}
            quad.resize(4*4096);
            converted.resize(4*capacity);
            left.resize(2*capacity);right.resize(2*capacity);
        }
        model=auralis_peaq_create(mode=="advanced",level);
        if(!model)result["reason"]="model";
    }
    ~Stream() {auralis_peaq_destroy(model);swr_free(&resampler);}
    void feed(const float *a,const float *b,int n) {
        for(int i=0;i<2*n;++i) {
            energyA+=double(a[i])*a[i];
            energyB+=double(b[i])*b[i];
        }
        if(!std::isfinite(energyA+energyB)) {result["reason"]="nonFinite";return;}
        auralis_peaq_add(model,a,b,n);processed+=n;
    }
    int resample(int n) {
        const auto *source=reinterpret_cast<const uint8_t*>(quad.data());
        auto *dest=reinterpret_cast<uint8_t*>(converted.data());
        int count=swr_convert(resampler,&dest,capacity,n?&source:nullptr,n);
        if(count<0){result["reason"]="resampler";return -1;}
        for(int i=0;i<count;++i) {
            left[i*2]=converted[4*i];left[i*2+1]=converted[4*i+1];
            right[i*2]=converted[4*i+2];right[i*2+1]=converted[4*i+3];
        }
        if(count)feed(left.data(),right.data(),count);
        return count;
    }
    Map finish() {
        if(!model || result.contains("reason"))return result;
        if(resampler)while(resample(0)>0){}
        if(result.contains("reason"))return result;
        result["frames"]=processed;
        if(processed<outputRate){result["reason"]="tooShort";return result;}
        if(std::min(energyA,energyB)<processed*2.e-12) {result["reason"]="silence";return result;}
        AuralisPeaqOutput out{};
        bool ok=auralis_peaq_finish(model,&out)!=0;
        result["fftFrames"]=out.fft_frames;result["filterbankFrames"]=out.filter_frames;
        static const QStringList basic=QString("BandwidthRefB BandwidthTestB TotalNMRB WinModDiff1B ADBB EHSB AvgModDiff1B AvgModDiff2B RmsNoiseLoudB MFPDB RelDistFramesB").split(' ');
        static const QStringList advanced=QString("RmsModDiffA RmsNoiseLoudAsymA SegmentalNMRB EHSB AvgLinDistA").split(' ');
        const auto &labels=out.count==5?advanced:basic;
        List values;QStringList missing;
        for(int i=0;i<out.count;++i) {
            Map item{{"name",labels.value(i)}};
            if(std::isfinite(out.mov[i]))item["value"]=out.mov[i];
            else missing.append(labels.value(i));
            values.append(item);
        }
        result["movs"]=values;
        if(!ok) {result["reason"]="incompleteMov";result["missingMovs"]=missing;return result;}
        result["available"]=true;
        result["odg"]=out.odg;
        result["di"]=out.di;
        return result;
    }
};
PerceptualGrade::PerceptualGrade(const QString &mode,int rate,double spl,double seconds):
    stream(std::make_unique<Stream>(mode,rate,spl,seconds)) {}
PerceptualGrade::~PerceptualGrade()=default;
void PerceptualGrade::add(const float *a,const float *b,int frames) {
    auto &s=*stream;
    if(!s.model || s.result.contains("reason"))return;
    if(!s.resampler){s.feed(a,b,frames);return;}
    while(frames>0) {
        const int n=std::min(frames,4096);
        for(int i=0;i<n;++i) {
            s.quad[4*i]=a[2*i];s.quad[4*i+1]=a[2*i+1];
            s.quad[4*i+2]=b[2*i];s.quad[4*i+3]=b[2*i+1];
        }
        if(s.resample(n)<0)return;
        a+=2*n;b+=2*n;frames-=n;
    }
}
Map PerceptualGrade::finish(){return stream->finish();}
}

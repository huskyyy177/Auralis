#include "Encoder.h"
extern "C" {
#include <libavformat/avformat.h>
#include <libavcodec/avcodec.h>
#include <libavutil/channel_layout.h>
#include <libavutil/opt.h>
}
namespace audio {
namespace {
struct Format {const char *key,*encoder,*muxer,*ext;bool lossless;};
constexpr Format formats[]={
    {"flac","flac","flac","flac",true},
    {"alac","alac","ipod","m4a",true},
    {"aac","aac","ipod","m4a",false},
    {"mp3","libmp3lame","mp3","mp3",false},
    {"opus","libopus","opus","opus",false},
    {"vorbis","libvorbis","ogg","ogg",false}
};
const Format *findFormat(const QString &name) {
    for(const auto &f:formats) if(name==f.key)return &f;
    return nullptr;
}
int writePacket(void *data,const uint8_t *bytes,int count) {
    auto *file=static_cast<QSaveFile*>(data);
    return file->write(reinterpret_cast<const char*>(bytes),count)==count?count:AVERROR(EIO);
}
int64_t seekFile(void *data,int64_t offset,int whence) {
    auto *file=static_cast<QSaveFile*>(data);
    whence&=~AVSEEK_FORCE;
    if(whence==AVSEEK_SIZE)return file->size();
    if(whence==SEEK_CUR)offset+=file->pos();
    else if(whence==SEEK_END)offset+=file->size();
    else if(whence!=SEEK_SET)return AVERROR(EINVAL);
    return offset>=0 && file->seek(offset)?offset:AVERROR(EIO);
}
}
QString Encoder::extension(const QString &name) {
    const auto *f=findFormat(name);
    return f?QString::fromLatin1(f->ext):name=="wav"?name:QString{};
}
int Encoder::rateFor(const QString &name,int requested) {
    if(name=="opus")return 48000;
    if(name=="mp3" || name=="vorbis" || name=="aac") {
        if(requested==32000 || requested==44100 || requested==48000)return requested;
        if(name=="aac" && (requested==64000 || requested==88200 || requested==96000))return requested;
        return requested>0 && (requested%44100==0 || 44100%requested==0)?44100:48000;
    }
    return std::clamp(requested,8000,name=="flac"?384000:768000);
}
struct Encoder::State {
    AVFormatContext *output=nullptr;
    AVCodecContext *codec=nullptr;
    AVStream *stream=nullptr;
    AVIOContext *io=nullptr;
    AVFrame *frame=av_frame_alloc();
    AVPacket *packet=av_packet_alloc();
    int count=0,limit=0,depth=0;
    int64_t pts=0;
    bool tpdf=false;
    uint32_t rng=3817281;
    QString problem;
    ~State() {
        av_frame_free(&frame);av_packet_free(&packet);
        avcodec_free_context(&codec);
        if(output) {output->pb=nullptr;avformat_free_context(output);}
        if(io) {av_freep(&io->buffer);avio_context_free(&io);}
    }
    bool check(int code) {
        if(code>=0)return true;
        char buffer[AV_ERROR_MAX_STRING_SIZE]{};
        av_strerror(code,buffer,sizeof(buffer));
        problem=QString("FFmpeg · ")+QString::fromUtf8(buffer);
        return false;
    }
    bool start(QSaveFile &file,const Format &f,const Map &track,int rate,int bits,int kbps,bool dither) {
        if(!frame || !packet)return check(AVERROR(ENOMEM));
        const auto *encoder=avcodec_find_encoder_by_name(f.encoder);
        if(!encoder)return check(AVERROR_ENCODER_NOT_FOUND);
        if(!check(avformat_alloc_output_context2(&output,nullptr,f.muxer,file.fileName().toUtf8().constData())))return false;
        constexpr int ioSize=65536;
        auto *buffer=static_cast<uint8_t*>(av_malloc(ioSize));
        if(!buffer)return check(AVERROR(ENOMEM));
        io=avio_alloc_context(buffer,ioSize,1,&file,nullptr,writePacket,seekFile);
        if(!io) {av_free(buffer);return check(AVERROR(ENOMEM));}
        output->pb=io;
        output->flags|=AVFMT_FLAG_CUSTOM_IO;
        stream=avformat_new_stream(output,nullptr);
        codec=avcodec_alloc_context3(encoder);
        if(!codec || !stream)return check(AVERROR(ENOMEM));
        av_channel_layout_default(&codec->ch_layout,2);
        codec->sample_rate=rate;codec->time_base=AVRational{1,rate};
        stream->time_base=codec->time_base;
        if(f.lossless) {
            depth=bits==16?16:24;tpdf=dither;
            codec->bits_per_raw_sample=depth;
            codec->sample_fmt=depth==16?AV_SAMPLE_FMT_S16:AV_SAMPLE_FMT_S32;
            if(codec->codec_id==AV_CODEC_ID_ALAC)codec->sample_fmt=av_get_planar_sample_fmt(codec->sample_fmt);
            if(codec->codec_id==AV_CODEC_ID_FLAC)codec->compression_level=5;
        } else {
            codec->sample_fmt=codec->codec_id==AV_CODEC_ID_OPUS?AV_SAMPLE_FMT_FLT:AV_SAMPLE_FMT_FLTP;
            codec->bit_rate=std::clamp(kbps,64,320)*1000;
        }
        if(output->oformat->flags&AVFMT_GLOBALHEADER) codec->flags|=AV_CODEC_FLAG_GLOBAL_HEADER;
        if(!check(avcodec_open2(codec,encoder,nullptr)) ||
           !check(avcodec_parameters_from_context(stream->codecpar,codec)))return false;
        for(auto key:{"title","artist","album","album_artist","genre","date","track","composer","copyright"}) {
            auto value=str(track,key).trimmed();
            if(!value.isEmpty())av_dict_set(&output->metadata,key,value.toUtf8().constData(),0);
        }
        limit=codec->frame_size>0?codec->frame_size:4096;
        frame->format=codec->sample_fmt;frame->sample_rate=rate;frame->nb_samples=limit;
        if(!check(av_channel_layout_copy(&frame->ch_layout,&codec->ch_layout)) ||
           !check(av_frame_get_buffer(frame,0)))return false;
        if(codec->codec_id==AV_CODEC_ID_AAC || codec->codec_id==AV_CODEC_ID_ALAC)
            av_opt_set_int(output->priv_data,"movie_timescale",rate,0);
        if(codec->codec_id==AV_CODEC_ID_VORBIS)
            av_opt_set_int(output->priv_data,"page_duration",100000,0);
        return check(avformat_write_header(output,nullptr));
    }
    bool send(AVFrame *input) {
        if(input) {
            input->pts=pts;input->nb_samples=count;pts+=count;
            count=0;
        }
        if(!check(avcodec_send_frame(codec,input)))return false;
        while(true) {
            const int rc=avcodec_receive_packet(codec,packet);
            if(rc==AVERROR_EOF || rc==AVERROR(EAGAIN))return true;
            if(!check(rc))return false;
            packet->stream_index=stream->index;
            av_packet_rescale_ts(packet,codec->time_base,stream->time_base);
            const int written=av_interleaved_write_frame(output,packet);
            av_packet_unref(packet);
            if(!check(written))return false;
        }
    }
    double noise(){rng=rng*1664525u+1013904223u;return rng/4294967296.;}
    template<class T,bool planar> void copy(const float *p,int n) {
        auto *left=reinterpret_cast<T*>(frame->data[0]);
        auto *right=planar?reinterpret_cast<T*>(frame->data[1]):left+1;
        constexpr int stride=planar?1:2;
        auto quantize=[this](float x)->T {
            if constexpr(std::is_same_v<T,float>)return x;
            else {
                const double scale=double(1<<(depth-1));
                const double a=tpdf && x!=0.f?noise():0.;
                const double b=tpdf && x!=0.f?noise():0.;
                const int32_t v=int32_t(std::round(std::clamp(x*scale+(a-b),-scale,scale-1.)));
                if constexpr(sizeof(T)==4)return v*256;
                return T(v);
            }
        };
        for(int i=0;i<n;++i) {
            left[(count+i)*stride]=quantize(p[2*i]);
            right[(count+i)*stride]=quantize(p[2*i+1]);
        }
    }
    bool push(const float *pcm,int n) {
        while(n>0) {
            if(!count && !check(av_frame_make_writable(frame)))return false;
            const int amount=std::min(n,limit-count);
            switch(codec->sample_fmt) {
                case AV_SAMPLE_FMT_FLT:copy<float,false>(pcm,amount);break;
                case AV_SAMPLE_FMT_FLTP:copy<float,true>(pcm,amount);break;
                case AV_SAMPLE_FMT_S16:copy<int16_t,false>(pcm,amount);break;
                case AV_SAMPLE_FMT_S16P:copy<int16_t,true>(pcm,amount);break;
                case AV_SAMPLE_FMT_S32:copy<int32_t,false>(pcm,amount);break;
                case AV_SAMPLE_FMT_S32P:copy<int32_t,true>(pcm,amount);break;
                default:return check(AVERROR(EINVAL));
            }
            count+=amount;pcm+=2*amount;n-=amount;
            if(count==limit && !send(frame))return false;
        }
        return true;
    }
    bool close() {
        if((count && !send(frame)) || !send(nullptr) || !check(av_write_trailer(output)))return false;
        avio_flush(io);
        return check(io->error);
    }
};
Encoder::Encoder():s(std::make_unique<State>()){}
Encoder::~Encoder()=default;
bool Encoder::open(QSaveFile &file,const QString &name,const Map &t,int rate,int bits,int kbps,bool dither) {
    auto f=findFormat(name);
    if(!f)return s->check(AVERROR(EINVAL));
    return s->start(file,*f,t,rate,bits,kbps,dither);
}
bool Encoder::append(const float *p,int frames){return s->push(p,frames);}
bool Encoder::finish(){return s->close();}
QString Encoder::error() const {return s->problem;}
}
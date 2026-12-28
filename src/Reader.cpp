#include "Audio.h"
#include "Dsd.h"
#include <numeric>
#include "Signal.h"
#include "RtpInput.h"
#include <QImageReader>
extern "C" {
#include <libavformat/avformat.h>
#include <libavcodec/avcodec.h>
#include <libavutil/channel_layout.h>
#include <libavutil/opt.h>
#include <libswresample/swresample.h>
#ifndef AURALIS_LITE
#include <libswscale/swscale.h>
#endif
}

namespace audio {
namespace {
QString avError(int r) {
    char s[AV_ERROR_MAX_STRING_SIZE]{};
    av_strerror(r,s,sizeof s);
    return QString::fromUtf8(s);
}
struct Input {
    AVFormatContext *ctx=nullptr;
    int stream=-1;
    Interrupt interrupted;
    QElapsedTimer deadline;
    QString error;
    bool network=false;
    bool open(const QString &path, Interrupt stop, bool net=false, const Map &t={}) {
        network=net;
        interrupted=std::move(stop); deadline.start();
        ctx=avformat_alloc_context();
        if (!ctx) return false;
        ctx->interrupt_callback={[](void *opaque)->int {
            auto self=static_cast<Input*>(opaque);
            return (self->interrupted && self->interrupted()) || (self->network && self->deadline.elapsed()>12000);
        },this};
        AVDictionary *opts=nullptr;
        const AVInputFormat *fmt=nullptr;
        if(net) {
            av_dict_set(&opts,"protocol_whitelist","http,https,tcp,tls,udp,rtp,crypto,icecast",0);
            av_dict_set(&opts,"rw_timeout","10000000",0);
            av_dict_set(&opts,"analyzeduration","1600000",0);
            av_dict_set(&opts,"probesize","524288",0);
            av_dict_set(&opts,"icy","1",0);
            if(integer(t,"rawRate")>0) {
                fmt=av_find_input_format("s16le");
                av_dict_set_int(&opts,"sample_rate",integer(t,"rawRate"),0);
                av_dict_set(&opts,"ch_layout",integer(t,"rawChannels")==1?"mono":"stereo",0);
            }
        } else av_dict_set(&opts,"protocol_whitelist","file",0);
        QByteArray utf=path.toUtf8();
        int rc=avformat_open_input(&ctx,utf.constData(),fmt,&opts);
        av_dict_free(&opts);
        if(rc>=0) rc=avformat_find_stream_info(ctx,nullptr);
        if(rc>=0) rc=av_find_best_stream(ctx,AVMEDIA_TYPE_AUDIO,-1,-1,nullptr,0);
        if(rc<0) { error=avError(rc); return false; }
        stream=rc;
        if(par()->sample_rate<=0 || par()->sample_rate>(!net && isDsdContainer(path)?2822400:1536000) || par()->ch_layout.nb_channels<=0) {
            error="Unsupported PCM format"; return false;
        }
        return true;
    }
    AVStream *audioStream() const { return ctx->streams[stream]; }
    AVCodecParameters *par() const { return audioStream()->codecpar; }
    double seconds() const {
        auto s=audioStream();
        if (s->duration!=AV_NOPTS_VALUE && s->duration>0) return s->duration*av_q2d(s->time_base);
        return ctx->duration>0 ? double(ctx->duration)/AV_TIME_BASE : 0;
    }
    QString tag(const char *name) const {
        auto e=av_dict_get(audioStream()->metadata,name,nullptr,0);
        if(!e) e=av_dict_get(ctx->metadata,name,nullptr,0);
        return e ? QString::fromUtf8(e->value).trimmed() : QString{};
    }
    Map properties(bool detailed=false) const {
        auto p=par();
        QString codec=QString::fromLatin1(avcodec_get_name(p->codec_id)).toUpper();
        int bits=p->bits_per_raw_sample;
        if(!bits) bits=p->bits_per_coded_sample;
        if(bits<8 || bits>64) bits=av_get_exact_bits_per_sample(p->codec_id);
        const auto *descriptor=avcodec_descriptor_get(p->codec_id);
        if(descriptor && (descriptor->props&AV_CODEC_PROP_LOSSY) && !(descriptor->props&AV_CODEC_PROP_LOSSLESS))bits=0;
        char channelLayout[256]{};
        av_channel_layout_describe(&p->ch_layout, channelLayout, sizeof(channelLayout));
        Map m{{"rate",p->sample_rate},{"channels",p->ch_layout.nb_channels},{"layout",QString::fromUtf8(channelLayout)},
              {"bits",bits},{"codec",codec},{"kbps",int((p->bit_rate>0?p->bit_rate:ctx->bit_rate)/1000)},{"duration",seconds()}};
        for(const auto &key:{"title","artist","album","album_artist","genre","date","composer","publisher","track","disc","encoder","comment","lyrics","copyright","replaygain_track_gain","replaygain_album_gain","replaygain_track_peak"}) {
            QString s=tag(key); if(!s.isEmpty()) m.insert(QString::fromLatin1(key),s);
        }
        if(!m.contains("date")) m["date"]=tag("year");
        if(!m.contains("publisher")) m["publisher"]=tag("label");
        if(!m.contains("lyrics")) m["lyrics"]=tag("unsyncedlyrics");
        if(!m.contains("artist")) m["artist"]=tag("album_artist");
        int pictures=0;
        for(unsigned i=0;i<ctx->nb_streams;++i)
            if(ctx->streams[i]->disposition & AV_DISPOSITION_ATTACHED_PIC) ++pictures;
        m["pictures"]=pictures;
        if(!detailed)return m;
        m["container"]=QString::fromUtf8(ctx->iformat->long_name?ctx->iformat->long_name:ctx->iformat->name);
        if(descriptor && descriptor->long_name)m["codecName"]=QString::fromUtf8(descriptor->long_name);
        if(auto prof=avcodec_profile_name(p->codec_id,p->profile))m["profile"]=QString::fromUtf8(prof);
        if(descriptor) {
            const auto features=descriptor->props&(AV_CODEC_PROP_LOSSY|AV_CODEC_PROP_LOSSLESS);
            if(features==AV_CODEC_PROP_LOSSY)m["compression"]="lossy";
            else if(features==AV_CODEC_PROP_LOSSLESS)m["compression"]="lossless";
        }
        if(p->initial_padding>0)m["priming"]=p->initial_padding;
        if(p->trailing_padding>0)m["padding"]=p->trailing_padding;
        if(p->frame_size>0)m["frameSize"]=p->frame_size;
        if(p->bit_rate>0)m["bitrate"]=p->bit_rate;
        if(audioStream()->nb_frames>0)m["packets"]=audioStream()->nb_frames;
        if(ctx->nb_chapters)m["chapters"]=int(ctx->nb_chapters);
        Map tags;
        for(auto dict:{ctx->metadata,audioStream()->metadata}) {
            const AVDictionaryEntry *item=nullptr;
            while((item=av_dict_iterate(dict,item)) && tags.size()<160) {
                auto k=QString::fromUtf8(item->key).trimmed().toUpper();
                if(k.size()>120 || qstrnlen(item->value,8193)>8192)continue;
                auto value=QString::fromUtf8(item->value).trimmed();
                if(!value.isEmpty())tags[k]=value;
            }
        }
        m["containerTags"]=tags;
        List images;
        int audios=0;
        for(unsigned i=0;i<ctx->nb_streams;++i) {
            auto *s=ctx->streams[i];
            if(s->codecpar->codec_type==AVMEDIA_TYPE_AUDIO)++audios;
            if(!(s->disposition&AV_DISPOSITION_ATTACHED_PIC))continue;
            auto &pkt=s->attached_pic;
            auto raw=QByteArray::fromRawData(reinterpret_cast<const char*>(pkt.data),pkt.size);
            QString ext;
            if(raw.startsWith("\xff\xd8\xff"))ext="jpg";
            else if(raw.startsWith("\x89PNG"))ext="png";
            else if(raw.startsWith("GIF8"))ext="gif";
            else if(raw.startsWith("BM"))ext="bmp";
            else if(raw.startsWith("RIFF") && raw.mid(8,4)=="WEBP")ext="webp";
            auto size=QSize(s->codecpar->width,s->codecpar->height);
            if(!size.isValid() || size.isEmpty()) {
                QBuffer buffer(&raw);buffer.open(QIODevice::ReadOnly);
                size=QImageReader(&buffer).size();
            }
            auto kind=av_dict_get(s->metadata,"comment",nullptr,0);
            auto name=av_dict_get(s->metadata,"title",nullptr,0);
            images.append(Map{{"width",size.width()},{"height",size.height()},{"ext",ext},{"bytes",pkt.size},
                {"kind",kind?QString::fromUtf8(kind->value):QString{}},{"title",name?QString::fromUtf8(name->value):QString{}}});
        }
        m["audioStreams"]=audios;
        if(!images.isEmpty())m["artwork"]=images;
        return m;
    }
    ~Input() { if(ctx) avformat_close_input(&ctx); }
};
}

Map probeFile(const QString &path,QString *error,Interrupt stop,const CompanionIndex *files) {
    QFileInfo f(path);
    if(!f.isFile()) { if(error) *error="File not found"; return {}; }
    Input in;
    Map t;
    if(isDsdContainer(f.filePath())) {
        DsdStream raw;
        if(!raw.open({{"path",f.absoluteFilePath()}},stop)) {if(error)*error=raw.error();return {};}
        if(in.open(f.absoluteFilePath(),stop))t=in.properties(true);
        raw.spec().describe(t);
    } else {
        if(!in.open(f.absoluteFilePath(),std::move(stop))) { if(error) *error=in.error; return {}; }
        t=in.properties(true);
    }
    t["id"]=newId(); t["type"]="file"; t["path"]=f.absoluteFilePath(); t["folder"]=f.absolutePath();
    t["stamp"]=f.lastModified().toMSecsSinceEpoch(); t["bytes"]=f.size(); t["format"]=f.suffix().toUpper();
    supplementTags(f.absoluteFilePath(),t);
    if(str(t,"title").isEmpty()) t["title"]=f.completeBaseName();
    t.insert(companionInfo(f,files));
    return t;
}

QByteArray pictureBytes(const Map &track) {
    const auto info=describePicture(track);
    if(info.isEmpty() || number(info,"bytes")<=0 || number(info,"bytes")>67108864)return {};
    if(info.contains("file")) {
        QFile f(str(info,"file"));
        if(!f.open(QIODevice::ReadOnly) || f.size()>67108864)return {};
        return f.readAll();
    }
    Input input;
    if(!input.open(str(track,"path"),{}))return {};
    int index=integer(track,"artIndex");
    for(unsigned i=0;i<input.ctx->nb_streams;++i) {
        auto *s=input.ctx->streams[i];
        if((s->disposition&AV_DISPOSITION_ATTACHED_PIC) && index--==0) {
            const auto &pkt=s->attached_pic;
            if(pkt.size<=0 || pkt.size>67108864)break;
            return QByteArray(reinterpret_cast<const char*>(pkt.data),pkt.size);
        }
    }
    return {};
}

static QImage webpCover(const QByteArray &raw,int size) {
    if(raw.size()<12 || raw.size()>33554432 || !raw.startsWith("RIFF") || raw.mid(8,4)!="WEBP")return {};
#ifdef AURALIS_LITE
    // Load only the WebP decoder for artwork. Lite has no video/scaler DLL.
    struct Webp {
        using Info=int (*)(const uint8_t *,size_t,int *,int *);
        using Decode=uint8_t *(*)(const uint8_t *,size_t,uint8_t *,size_t,int);
        QLibrary dll{QCoreApplication::applicationDirPath()+"/libwebpdecoder-3.dll"};
        Info info=reinterpret_cast<Info>(dll.resolve("WebPGetInfo"));
        Decode decode=reinterpret_cast<Decode>(dll.resolve("WebPDecodeRGBAInto"));
    };
    static const Webp webp;
    const auto *bytes=reinterpret_cast<const uint8_t *>(raw.constData());
    int w=0,h=0;
    if(!webp.info || !webp.decode || !webp.info(bytes,raw.size(),&w,&h)
       || w<1 || h<1 || qint64(w)*h>32LL*1024*1024)return {};
    QImage decoded(w,h,QImage::Format_RGBA8888);
    if(decoded.isNull() || !webp.decode(bytes,raw.size(),decoded.bits(),decoded.sizeInBytes(),int(decoded.bytesPerLine())))return {};
    QSize target(w,h);
#else
    const auto *codec=avcodec_find_decoder(AV_CODEC_ID_WEBP);
    if(!codec)return {};
    auto *ctx=avcodec_alloc_context3(codec);
    auto *frame=av_frame_alloc();
    auto *packet=av_packet_alloc();
    SwsContext *scale=nullptr;
    auto guard=qScopeGuard([&] {
        if(scale)sws_freeContext(scale);
        av_packet_free(&packet);av_frame_free(&frame);avcodec_free_context(&ctx);
    });
    if(!ctx || !frame || !packet)return {};
    ctx->max_pixels=32LL*1024*1024;
    ctx->thread_count=1;
    if(avcodec_open2(ctx,codec,nullptr)<0 || av_new_packet(packet,int(raw.size()))<0)return {};
    std::memcpy(packet->data,raw.constData(),raw.size());
    if(avcodec_send_packet(ctx,packet)<0 || avcodec_receive_frame(ctx,frame)<0 || frame->width<1 || frame->height<1)return {};
    QSize target(frame->width,frame->height);
#endif
    int bound=std::clamp(size,64,1536);
    if(std::min(target.width(),target.height())>bound)
        target.scale(bound,bound,Qt::KeepAspectRatioByExpanding);
    if(std::max(target.width(),target.height())>3072)
        target.scale(3072,3072,Qt::KeepAspectRatio);
#ifdef AURALIS_LITE
    return decoded.scaled(target,Qt::IgnoreAspectRatio,Qt::SmoothTransformation);
#else
    QImage result(target,QImage::Format_RGBA8888);
    if(result.isNull())return {};
    scale=sws_getContext(frame->width,frame->height,AVPixelFormat(frame->format),target.width(),target.height(),
                        AV_PIX_FMT_RGBA,SWS_BILINEAR,nullptr,nullptr,nullptr);
    if(!scale)return {};
    uint8_t *out[]={result.bits(),nullptr,nullptr,nullptr};
    int stride[]={int(result.bytesPerLine()),0,0,0};
    if(sws_scale(scale,frame->data,frame->linesize,0,frame->height,out,stride)!=target.height())return {};
    return result;
#endif
}

QImage coverImage(const QString &path,int size,int index) {
    if(!QFileInfo::exists(path)) return {};
    std::unique_ptr<QImageReader> reader;
    QByteArray raw;
    QBuffer buffer(&raw);
    if(path.endsWith(".webp",Qt::CaseInsensitive)) {
        QFile f(path);
        if(!f.open(QIODevice::ReadOnly) || f.size()>33554432)return {};
        return webpCover(f.readAll(),size);
    }
    if(QStringList{"jpg","jpeg","png","bmp"}.contains(QFileInfo(path).suffix().toLower()))
        reader=std::make_unique<QImageReader>(path);
    else {
        Input in;
        if(!in.open(path,{})) return {};
        for(unsigned i=0;i<in.ctx->nb_streams;++i) {
            auto *s=in.ctx->streams[i];
            if((s->disposition&AV_DISPOSITION_ATTACHED_PIC) && index--==0 && s->attached_pic.size<=33554432) {
                raw=QByteArray(reinterpret_cast<char*>(s->attached_pic.data),s->attached_pic.size);
                break;
            }
        }
        if(raw.isEmpty()) return {};
        if(raw.startsWith("RIFF") && raw.mid(8,4)=="WEBP")return webpCover(raw,size);
        buffer.open(QIODevice::ReadOnly);
        reader=std::make_unique<QImageReader>(&buffer);
    }
    reader->setAutoTransform(true);
    auto wh=reader->size();
    if(wh.isValid()) {
        if(qint64(wh.width())*wh.height()>64LL*1024*1024)return {};
        if(wh.width()>size && wh.height()>size)wh.scale(size,size,Qt::KeepAspectRatioByExpanding);
        if(std::max(wh.width(),wh.height())>3072)wh.scale(3072,3072,Qt::KeepAspectRatio);
        reader->setScaledSize(wh);
    }
    return reader->read();
}

struct Reader::State {
    Input input;
    std::unique_ptr<RtpInput> rtp;
    std::unique_ptr<DsdPcm> dsd;
    Samples dsdBuffer;
    AVCodecContext *decoder=nullptr;
    SwrContext *swr=nullptr;
    AVPacket *packet=av_packet_alloc();
    AVFrame *frame=av_frame_alloc();
    Map track;
    int hz=0,ch=2,errors=0;
    qint64 maxFrames=-1,pos=0,lead=0,requestIn=0,nextIn=0;
    bool tone=false,eof=false,sent=false,flushed=false,seekPending=false,net=false;
    bool words=false,exactEnd=false,vorbisTimeline=false,countFromStart=false;
    std::vector<int32_t> intBlock;
    Samples block;
    int offset=0,frames=0;
    Generator generator;
    QString problem;
    ~State() {
        av_packet_free(&packet); av_frame_free(&frame);
        swr_free(&swr); avcodec_free_context(&decoder);
    }
    bool fail(int code) { problem=avError(code); return false; }
    bool init(const Map &t,int rate,double sec,Interrupt stop,int channels,int outputDepth) {
        track=t; tone=isTone(t); net=str(t,"type")=="stream";
        hz=rate>0 ? rate : safeRate(t); ch=std::clamp(channels,1,24);
        if(tone) {
            maxFrames=qRound64(number(t,"duration")*hz); return move(sec);
        }
        if(!net && isFile(t) && (integer(t,"dsdRate") || isDsdContainer(str(t,"path")))) {
            dsd=std::make_unique<DsdPcm>();
            input.interrupted=std::move(stop);
            if(!dsd->open(t,input.interrupted)) {problem=dsd->error();return false;}
            const auto sr=dsd->rate(),nc=dsd->channels();
            if(!rate)hz=sr;
            AVChannelLayout from{},to{};
            av_channel_layout_default(&from,nc);av_channel_layout_default(&to,ch);
            int rc=swr_alloc_set_opts2(&swr,&to,AV_SAMPLE_FMT_FLT,hz,&from,AV_SAMPLE_FMT_FLT,sr,0,nullptr);
            av_channel_layout_uninit(&from);av_channel_layout_uninit(&to);
            if(rc<0)return fail(rc);
            if(nc==1 && ch==2) {
                const double matrix[]={1.,1.};
                swr_set_matrix(swr,matrix,1);
            }
            if(sr!=hz && integer(t,"resampler",1)>0) {
                av_opt_set_int(swr,"resampler",SWR_ENGINE_SOXR,0);
                av_opt_set_double(swr,"precision",integer(t,"resampler")==2?33.:24.,0);
                av_opt_set_double(swr,"cutoff",bounded(t,"cutoff",.955,.8,.995),0);
            }
            if((rc=swr_init(swr))<0)return fail(rc);
            maxFrames=av_rescale_rnd(dsd->frames(),hz,sr,AV_ROUND_NEAR_INF);
            if(flag(t,"cue"))maxFrames=std::min(maxFrames,qRound64(number(t,"duration")*hz));
            exactEnd=true;
            dsdBuffer.resize(4096*nc);
            return move(sec);
        }
        if(net && integer(t,"rawRate")>0 && QUrl(str(t,"path")).scheme()=="rtp") {
            rtp=std::make_unique<RtpInput>();
            if(!rtp->open(t,std::move(stop))) {problem=rtp->error;return false;}
            int inputRate=integer(t,"rawRate"),inputCh=integer(t,"rawChannels");
            if(!rate)hz=inputRate;
            AVChannelLayout from{},to{};
            av_channel_layout_default(&from,inputCh);av_channel_layout_default(&to,ch);
            int rc=swr_alloc_set_opts2(&swr,&to,AV_SAMPLE_FMT_FLT,hz,&from,AV_SAMPLE_FMT_S16,inputRate,0,nullptr);
            av_channel_layout_uninit(&from);av_channel_layout_uninit(&to);
            if(rc<0)return fail(rc);
            if(inputCh==1 && ch==2) {
                const double matrix[]={1.,1.};
                swr_set_matrix(swr,matrix,1);
            }
            if(inputRate!=hz && integer(t,"resampler",1)>0) {
                av_opt_set_int(swr,"resampler",SWR_ENGINE_SOXR,0);
                av_opt_set_double(swr,"precision",integer(t,"resampler")==2?33.:24.,0);
                av_opt_set_double(swr,"cutoff",bounded(t,"cutoff",.955,.8,.995),0);
            }
            if((rc=swr_init(swr))<0)return fail(rc);
            return true;
        }
        if(!input.open(str(t,"path"),std::move(stop),net,t)) { problem=input.error; return false; }
        const AVCodec *codec=avcodec_find_decoder(input.par()->codec_id);
        if(!codec) return fail(AVERROR_DECODER_NOT_FOUND);
        decoder=avcodec_alloc_context3(codec);
        if(!decoder) return fail(AVERROR(ENOMEM));
        int rc=avcodec_parameters_to_context(decoder,input.par());
        decoder->pkt_timebase=input.audioStream()->time_base;
        // MOV/AAC edit lists and Ogg/Vorbis end granules describe a precise
        // number of presentation samples. An AAC decoder emits a full final
        // block. For a single-page Vorbis stream the demuxer can discard the
        // initial overlap twice, so we apply the end granule ourselves.
        if(rc>=0 && !net && input.audioStream()->duration>0) {
            auto *stream=input.audioStream();
            const QByteArray container(input.ctx->iformat->name);
            const bool aligned=stream->time_base.num==1 && stream->time_base.den==decoder->sample_rate;
            vorbisTimeline=aligned && decoder->codec_id==AV_CODEC_ID_VORBIS && container=="ogg";
            exactEnd=vorbisTimeline || (aligned && decoder->codec_id==AV_CODEC_ID_AAC && container.startsWith("mov"));
            if(vorbisTimeline)decoder->flags2|=AV_CODEC_FLAG2_SKIP_MANUAL;
        }
        if(rc>=0) rc=avcodec_open2(decoder,codec,nullptr);
        if(rc<0) return fail(rc);
        if(!rate) hz=decoder->sample_rate;
        if(decoder->ch_layout.order==AV_CHANNEL_ORDER_UNSPEC) {
            const int n=decoder->ch_layout.nb_channels;
            av_channel_layout_uninit(&decoder->ch_layout);
            av_channel_layout_default(&decoder->ch_layout,n);
        }
        AVChannelLayout layout{};
        if(ch>2 && ch==decoder->ch_layout.nb_channels && flag(track,"preserveChannels")) {
            if(av_channel_layout_copy(&layout,&decoder->ch_layout)<0)return fail(AVERROR(ENOMEM));
        } else av_channel_layout_default(&layout,ch);
        if(outputDepth>0 && isFile(t) && hz==decoder->sample_rate && ch==2 &&
           av_channel_layout_compare(&layout,&decoder->ch_layout)==0) {
            const auto fmt=av_get_packed_sample_fmt(decoder->sample_fmt);
            const auto actual=input.properties();
            const auto code=str(actual,"codec");
            const int bits=integer(actual,"bits");
            words=(fmt==AV_SAMPLE_FMT_S16 || fmt==AV_SAMPLE_FMT_S32) && bits>=8 && bits<=outputDepth &&
                (code.startsWith("PCM_S") || code=="FLAC" || code=="ALAC" || code=="APE" || code=="WAVPACK" || code=="TAK" || code=="TTA");
        }
        rc=swr_alloc_set_opts2(&swr,&layout,words?AV_SAMPLE_FMT_S32:AV_SAMPLE_FMT_FLT,hz,&decoder->ch_layout,decoder->sample_fmt,decoder->sample_rate,0,nullptr);
        av_channel_layout_uninit(&layout);
        if(rc<0) return fail(rc);
        if(decoder->ch_layout.nb_channels==1 && ch==2) {
            double matrix[]={1.,1.};
            swr_set_matrix(swr,matrix,1);
        }
        if(hz!=decoder->sample_rate && integer(t,"resampler",1)>0) {
            av_opt_set_int(swr,"resampler",SWR_ENGINE_SOXR,0);
            av_opt_set_double(swr,"precision",integer(t,"resampler",1)==2?33.:24.,0);
            av_opt_set_double(swr,"cutoff",bounded(t,"cutoff",.955,.80,.995),0);
        } else if(hz!=decoder->sample_rate) {
            av_opt_set_int(swr,"filter_size",64,0);
            av_opt_set_double(swr,"cutoff",.97,0);
        }
        if((rc=swr_init(swr))<0) return fail(rc);
        if(!net) {
            double len=number(t,"duration",input.seconds());
            if(len>0) maxFrames=qRound64(len*hz);
            if(exactEnd) {
                auto end=av_rescale_q(input.audioStream()->duration,input.audioStream()->time_base,{1,hz});
                end=std::max<int64_t>(0,end-qRound64(number(t,"offset")*hz));
                maxFrames=flag(t,"cue") && maxFrames>=0?std::min<qint64>(maxFrames,end):end;
            }
        }
        return move(sec);
    }
    bool move(double sec) {
        if(rtp)return false;
        pos=std::max<qint64>(0,qRound64(sec*hz));
        if(tone) { generator.configure(track.value("generator").toMap(),hz,pos); return true; }
        if(dsd) {
            const int sr=dsd->rate(),period=hz/std::gcd(sr,hz);
            auto requested=qRound64(number(track,"offset")*hz)+std::min(pos,maxFrames);
            // Set the resampler on a common input/output grid before the seek.
            auto start=hz==sr?requested:std::max<qint64>(0,requested-hz/8)/period*period;
            if(!dsd->seek(std::min(dsd->frames(),av_rescale_rnd(start,sr,hz,AV_ROUND_NEAR_INF)))) {problem=dsd->error();return false;}
            if(pos || frames || offset || flushed || eof) {
                swr_close(swr);
                int rc=swr_init(swr);if(rc<0)return fail(rc);
            }
            lead=requested-start;frames=offset=0;flushed=eof=false;problem.clear();
            return true;
        }
        const int sr=decoder->sample_rate;
        const double origin=number(track,"offset");
        const auto requestedOut=qRound64(origin*hz)+pos;
        requestIn=av_rescale_rnd(requestedOut,sr,hz,AV_ROUND_NEAR_INF);
        nextIn=0; lead=0;
        if(!net && (requestIn>sr || frames || eof || offset)) {
            // Decode a short lead-in to recover stateful codec and resampling history.
            auto *s=input.audioStream();
            qint64 pre=std::max<qint64>(0,requestIn-sr-sr/std::gcd(sr,hz));
            qint64 base=(s->start_time==AV_NOPTS_VALUE?0:s->start_time);
            qint64 ts=base+av_rescale_q(pre,AVRational{1,sr},s->time_base);
            int rc=avformat_seek_file(input.ctx,input.stream,INT64_MIN,ts,ts,AVSEEK_FLAG_BACKWARD);
            if(rc<0) rc=av_seek_frame(input.ctx,input.stream,ts,AVSEEK_FLAG_BACKWARD);
            if(rc<0) return fail(rc);
            nextIn=pre;
            avcodec_flush_buffers(decoder);
            swr_close(swr);
            if((rc=swr_init(swr))<0) return fail(rc);
        }
        countFromStart=nextIn==0 && vorbisTimeline;
        seekPending=requestedOut>0;
        frames=offset=0; eof=sent=flushed=false;
        av_packet_unref(packet); av_frame_unref(frame); problem.clear();
        return true;
    }
    int convert(const uint8_t **data, int n) {
        int cap=std::max(64,swr_get_out_samples(swr,n)+64);
        uint8_t *dst;
        if(words) {
            intBlock.resize(size_t(cap)*ch);
            dst=reinterpret_cast<uint8_t*>(intBlock.data());
        } else {
            block.resize(size_t(cap)*ch);
            dst=reinterpret_cast<uint8_t*>(block.data());
        }
        int got=swr_convert(swr,&dst,cap,data,n);
        if(got<0) { fail(got); return -1; }
        frames=got; offset=0;
        if(lead>0) { offset=int(std::min<qint64>(lead,frames)); lead-=offset; }
        if(!words) for(int i=offset*ch;i<frames*ch;++i) if(!std::isfinite(block[i])) block[i]=0;
        return frames-offset;
    }
    bool fill() {
        if(dsd) {
            while(!flushed && problem.isEmpty() && !(input.interrupted && input.interrupted())) {
                int n=dsd->read(dsdBuffer.data(),4096);
                if(!n){problem=dsd->error();flushed=true;}
                auto *bytes=reinterpret_cast<const uint8_t*>(dsdBuffer.data());
                if(problem.isEmpty() && convert(n?&bytes:nullptr,n)>0)return true;
            }
            return false;
        }
        if(rtp) {
            while(problem.isEmpty() && rtp->next()) {
                const auto *bytes=reinterpret_cast<const uint8_t*>(rtp->block.constData());
                if(convert(&bytes,int(rtp->block.size()/(2*integer(track,"rawChannels"))))>0)return true;
            }
            if(problem.isEmpty())problem=rtp->error;
            return false;
        }
        int bad=0;
        while(!flushed && problem.isEmpty()) {
            if(input.interrupted && input.interrupted()) return false;
            int rc=avcodec_receive_frame(decoder,frame);
            if(rc==AVERROR_EOF) {
                flushed=true;
                return convert(nullptr,0)>0;
            }
            if(rc==0) {
                if(frame->flags&AV_FRAME_FLAG_CORRUPT) ++errors;
                int trim=0;
                if(seekPending) {
                    auto s=input.audioStream();
                    if(!countFromStart && frame->best_effort_timestamp!=AV_NOPTS_VALUE) {
                        qint64 base=s->start_time==AV_NOPTS_VALUE ? 0 : s->start_time;
                        nextIn=av_rescale_q(frame->best_effort_timestamp-base,s->time_base,{1,decoder->sample_rate});
                    }
                    // Enter SWR on the original input/output lattice. An arbitrary
                    // packet boundary otherwise adds up to a sample of phase
                    // error at every new analysis anchor or seek.
                    const int sr=decoder->sample_rate,period=sr/std::gcd(sr,hz);
                    auto grid=std::max<qint64>(0,requestIn-sr/10)/period*period;
                    if(grid<nextIn)grid=((nextIn+period-1)/period)*period;
                    if(nextIn+frame->nb_samples<=grid) {
                        nextIn+=frame->nb_samples; av_frame_unref(frame); continue;
                    }
                    trim=int(grid-nextIn);
                    lead=std::max<qint64>(0,pos+qRound64(number(track,"offset")*hz)-av_rescale_rnd(grid,hz,sr,AV_ROUND_NEAR_INF));
                    seekPending=false;
                }
                std::vector<const uint8_t*> shifted;
                auto inputData=const_cast<const uint8_t**>(frame->extended_data);
                if(trim>0) {
                    auto fmt=AVSampleFormat(frame->format);
                    const bool planar=av_sample_fmt_is_planar(fmt)!=0;
                    const int channels=frame->ch_layout.nb_channels;
                    const int step=av_get_bytes_per_sample(fmt)*(planar?1:channels);
                    for(int i=0;i<(planar?channels:1);++i)shifted.push_back(inputData[i]+size_t(trim)*step);
                    inputData=shifted.data();
                }
                int n=convert(inputData,frame->nb_samples-trim);
                av_frame_unref(frame);
                if(n>0) return true;
                continue;
            }
            if(rc!=AVERROR(EAGAIN)) {
                ++errors; if(++bad>16) return fail(rc);
            }
            if(eof) {
                if(sent) {flushed=true; return false;}
                rc=avcodec_send_packet(decoder,nullptr); sent=true;
                if(rc<0 && rc!=AVERROR_EOF) return fail(rc);
                continue;
            }
            do {
                av_packet_unref(packet);
                input.deadline.restart();
                rc=av_read_frame(input.ctx,packet);
            } while(rc>=0 && packet->stream_index!=input.stream);
            if(rc==AVERROR_EOF) { eof=true; continue; }
            if(rc<0) { ++errors; return fail(rc); }
            if(packet->flags&AV_PKT_FLAG_CORRUPT) ++errors;
            rc=avcodec_send_packet(decoder,packet);
            av_packet_unref(packet);
            if(rc<0 && rc!=AVERROR(EAGAIN)) { ++errors; if(++bad>16) return fail(rc); }
        }
        return false;
    }
    template<class T> int read(T *out,int count) {
        constexpr bool asInteger=std::is_same_v<T,int32_t>;
        if(words!=asInteger || count<=0)return 0;
        // Only explicit region boundaries truncate data. Container durations may be approximate.
        if((tone || exactEnd || flag(track,"cue")) && maxFrames>=0)
            count=int(std::clamp<qint64>(maxFrames-pos,0,count));
        if constexpr(!asInteger) if(tone) { generator.render(out,count,ch); pos+=count; return count; }
        int n=0;
        while(n<count) {
            if(offset>=frames && !fill()) break;
            const int take=std::min(count-n,frames-offset);
            if constexpr(asInteger) std::copy_n(intBlock.data()+offset*ch,take*ch,out+n*ch);
            else std::copy_n(block.data()+offset*ch,take*ch,out+n*ch);
            offset+=take; n+=take;
        }
        pos+=n;
        return n;
    }
};
Reader::Reader():d(std::make_unique<State>()) {}
Reader::~Reader()=default;
bool Reader::open(const Map &t,int rate,double sec,Interrupt stop,int channels,int outputDepth) {
    d=std::make_unique<State>(); return d->init(t,rate,sec,std::move(stop),channels,outputDepth);
}
bool Reader::hasWords() const {return d->words;}
int Reader::readWords(int32_t *out,int frames) {return d->read(out,frames);}
int Reader::read(float *out,int frames) { return d->read(out,frames); }
bool Reader::seek(double seconds) { return d->move(seconds); }
int Reader::rate() const { return d->hz; }
int Reader::channels() const { return d->ch; }
qint64 Reader::length() const { return d->maxFrames; }
qint64 Reader::position() const { return d->pos; }
StreamStats Reader::streamStats() const {return d->rtp?d->rtp->stats:StreamStats{};}
qint64 Reader::bytesRead() const { if(d->rtp)return d->rtp->bytes;return d->input.ctx && d->input.ctx->pb ? d->input.ctx->pb->bytes_read : 0; }
int Reader::decodeErrors() const { return d->errors; }
QString Reader::error() const { return d->problem; }
Map Reader::info() const { return d->input.stream>=0 ? d->input.properties() : d->track; }
Clip excerpt(const Map &t,int rate,double from,double duration,Interrupt stop) {
    Clip result; Reader r;
    if(!r.open(t,rate,from,stop)) { result.error=r.error(); return result; }
    result.rate=r.rate();
    qint64 total=std::clamp<qint64>(qRound64(duration*result.rate),0,16777216);
    for(qint64 i=0;i<total && !(stop && stop());) {
        auto n=int(std::min<qint64>(total-i,16384));
        result.pcm.resize(size_t(i+n)*2);
        auto got=r.read(result.pcm.data()+i*2,n);
        i+=got;
        if(got<n) { result.pcm.resize(size_t(i)*2); break; }
    }
    result.error=r.error();
    return result;
}
}


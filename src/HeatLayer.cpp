#include "HeatLayer.h"
#include <QSGMaterialShader>
#include <QSGMaterial>
#include <QSGTexture>
#include <rhi/qrhi.h>
#include <cstring>

namespace audio {
namespace {
constexpr int rowCount=2048,bandCount=768,timelineWidth=2048;
class DynamicTexture final:public QSGTexture {
    std::unique_ptr<QRhiTexture> storage;
    QSize dimensions;
    QRhiTexture::Format format=QRhiTexture::UnknownFormat;
    QVarLengthArray<QRhiTextureUploadEntry,3> pending;
public:
    qint64 comparisonKey() const override {return qint64(quintptr(this));}
    QRhiTexture *rhiTexture() const override {return storage.get();}
    QSize textureSize() const override {return dimensions;}
    bool hasAlphaChannel() const override {return false;}
    bool hasMipmaps() const override {return false;}
    void init(QSize size,QRhiTexture::Format fmt,Filtering filter=Linear) {
        if(dimensions!=size || format!=fmt) {
            dimensions=size;format=fmt;pending.clear();storage.reset();
        }
        setFiltering(filter);
    }
    void put(QByteArray bytes,int offset,int rows) {
        QRhiTextureSubresourceUploadDescription part(bytes);
        part.setSourceSize(QSize(dimensions.width(),rows));
        part.setDestinationTopLeft(QPoint(0,offset));
        pending.append(QRhiTextureUploadEntry(0,0,part));
    }
    void replace(QByteArray bytes) {
        pending.clear();
        put(std::move(bytes),0,dimensions.height());
    }
    void commitTextureOperations(QRhi *rhi,QRhiResourceUpdateBatch *uploads) override {
        if(!storage) {
            storage.reset(rhi->newTexture(format,dimensions));
            if(!storage || !storage->create()){qWarning()<<"Texture allocation failed"<<dimensions;storage.reset();return;}
        }
        if(pending.isEmpty())return;
        QRhiTextureUploadDescription data;
        data.setEntries(pending.cbegin(),pending.cend());
        uploads->uploadTexture(storage.get(),data);
        pending.clear();
    }
};

class HeatShader final:public QSGMaterialShader {
public:
    HeatShader() {
        setShaderFileName(VertexStage,":/gpu/heat.vert.qsb");
        setShaderFileName(FragmentStage,":/gpu/heat.frag.qsb");
    }
    bool updateUniformData(RenderState &state,QSGMaterial *material,QSGMaterial *) override;
    void updateSampledImage(RenderState &state,int binding,QSGTexture **texture,QSGMaterial *material,QSGMaterial *) override;
};
struct Material final:QSGMaterial {
    DynamicTexture signal,palette,time;
    std::array<QRgb,256> colors{};
    std::array<float,12> uniforms{};
    quint64 stream=0,sequence=0;
    qint64 currentImage=0;
    explicit Material() {
        setFlag(Blending,true);setFlag(NoBatching,true);
        palette.init({256,1},QRhiTexture::RGBA8);
        time.init({1,1},QRhiTexture::R16,QSGTexture::Nearest);
        time.replace(QByteArray(2,0));
    }
    QSGMaterialType *type() const override {static QSGMaterialType t;return &t;}
    QSGMaterialShader *createShader(QSGRendererInterface::RenderMode) const override {return new HeatShader;}
    void setColors(const std::array<QRgb,256> &table) {
        if(table==colors)return;
        colors=table;
        QByteArray bytes(256*4,Qt::Uninitialized);
        auto *output=reinterpret_cast<unsigned char*>(bytes.data());
        for(auto c:colors) {
            *output++=qRed(c);*output++=qGreen(c);*output++=qBlue(c);*output++=255;
        }
        palette.replace(std::move(bytes));
    }
    void offline(const QImage &source) {
        if(!stream && currentImage==source.cacheKey())return;
        stream=sequence=0;currentImage=source.cacheKey();
        const bool wide=source.format()==QImage::Format_Grayscale16;
        const int stride=source.width()*(wide?2:1);
        signal.init(source.size(),wide?QRhiTexture::R16:QRhiTexture::R8);
        QByteArray bytes(stride*source.height(),Qt::Uninitialized);
        for(int y=0;y<source.height();y++)std::memcpy(bytes.data()+y*stride,source.constScanLine(y),stride);
        signal.replace(std::move(bytes));
    }
    void realtime(const LiveData &data,const HeatStyle &view) {
        const auto &hist=data.history;
        signal.init({bandCount,rowCount},QRhiTexture::R16);
        time.init({timelineWidth,1},QRhiTexture::R16,QSGTexture::Nearest);
        const quint64 oldest=data.sequence-hist.size();
        if(stream!=data.stream || sequence>data.sequence || sequence<oldest) {
            sequence=oldest;stream=data.stream;currentImage=0;
        }
        // Each new FFT frame is one contiguous subresource row. A wrap
        // produces at most two uploads, independent of the viewport size.
        while(sequence<data.sequence) {
            int row=int(sequence%rowCount);
            int n=std::min(int(data.sequence-sequence),rowCount-row);
            QByteArray rows(n*bandCount*2,Qt::Uninitialized);
            auto *out=reinterpret_cast<quint16*>(rows.data());
            for(int i=0;i<n;i++) {
                const auto &bands=hist[sequence+i-oldest].bands;
                for(int k=0;k<bandCount;++k) {
                    float value=(bands[k]+180.f)*(65535.f/204.f);
                    *out++=quint16(std::clamp(value+.5f,0.f,65535.f));
                }
            }
            signal.put(std::move(rows),row,n);
            sequence+=n;
        }
        QByteArray times(timelineWidth*2,Qt::Uninitialized);
        auto *dst=reinterpret_cast<quint16*>(times.data());
        size_t j=0;
        for(int i=0;i<timelineWidth;++i) {
            const double stamp=hist.back().seconds+view.duration*(view.first-1.+double(i)*(view.last-view.first)/(timelineWidth-1));
            while(j+1<hist.size() && hist[j+1].seconds<=stamp)++j;
            const auto index=(oldest+j)%rowCount;
            dst[i]=stamp<hist.front().seconds-.04?0:quint16(qRound((index+.5)*(65535./rowCount)));
        }
        time.replace(std::move(times));
    }
};
bool HeatShader::updateUniformData(RenderState &state,QSGMaterial *material,QSGMaterial *) {
    auto *m=static_cast<Material*>(material);
    auto *buffer=state.uniformData();
    auto matrix=state.combinedMatrix();
    m->uniforms[0]=state.opacity();
    std::memcpy(buffer->data(),matrix.constData(),64);
    std::memcpy(buffer->data()+64,m->uniforms.data(),48);
    return true;
}
void HeatShader::updateSampledImage(RenderState &state,int binding,QSGTexture **texture,QSGMaterial *material,QSGMaterial *) {
    auto *m=static_cast<Material*>(material);
    auto *source=binding==1?&m->signal:binding==2?&m->palette:&m->time;
    source->commitTextureOperations(state.rhi(),state.resourceUpdateBatch());
    *texture=source;
}
}
HeatLayer::HeatLayer() {
    auto *g=new QSGGeometry(QSGGeometry::defaultAttributes_TexturedPoint2D(),4);
    g->setDrawingMode(QSGGeometry::DrawTriangleStrip);
    setGeometry(g);setFlag(OwnsGeometry);
    setMaterial(new Material);setFlag(OwnsMaterial);
}
void HeatLayer::update(const HeatStyle &style,const std::array<QRgb,256> &colors,
                       const LiveData *live,const QImage *image) {
    auto *m=static_cast<Material*>(material());
    m->setColors(colors);
    if(live)m->realtime(*live,style);
    else if(image)m->offline(*image);
    m->uniforms={1.f,live?1.f:style.similarity?2.f:0.f,float(style.bottom),float(1./(style.top-style.bottom)),
                 float(style.low),float(style.high),style.log?1.f:0.f,live?float(1./std::log2(1.+live->rate/80.)):1.f,
                 float(style.first),float(style.last),float(style.cropTop),float(style.cropBottom)};
    QSGGeometry::updateTexturedRectGeometry(geometry(),style.rect,{0.,0.,1.,1.});
    markDirty(DirtyMaterial|DirtyGeometry);
}
}

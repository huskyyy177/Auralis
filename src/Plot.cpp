#include "Plot.h"
#include "RecordArt.h"
#include "HeatLayer.h"
#include <rhi/qrhi.h>
#include <QQuickWindow>
#include <QSGSimpleTextureNode>
#include <QSGVertexColorMaterial>
#include <QSvgRenderer>
#include <QPainter>
#include <QPainterPath>
#include <QFontMetricsF>

namespace audio {
Studio *Plot::studio=nullptr;
QImage Icons::requestImage(const QString &key,QSize *size,const QSize &requested) {
    auto name=key.section('/',0,0);
    auto color=key.section('/',1,1).left(6);
    auto edge=std::clamp(requested.width(),16,160);
    if(!requested.isValid())edge=48;
    if(size)*size=QSize(edge,edge);
    QFile file(":/assets/icons/"+name+".svg");
    QImage image(edge,edge,QImage::Format_ARGB32_Premultiplied);image.fill(Qt::transparent);
    if(!file.open(QIODevice::ReadOnly)) return image;
    auto xml=file.readAll().replace("currentColor","#"+color.toLatin1()).replace("stroke-width=\"2\"","stroke-width=\"1.8\"");
    if(key.endsWith("/fill")) xml.replace("fill=\"none\"","fill=\"#"+color.toLatin1()+"\"");
    QSvgRenderer renderer(xml); QPainter p(&image);renderer.render(&p);return image;
}
QImage Covers::requestImage(const QString &key,QSize *size,const QSize &requested) {
    const int edge=requested.isValid()?std::clamp(std::max(requested.width(),requested.height()),64,1536):512;
    const auto style=key.section('/',0,0);
    if(style=="vinyl") {
        if(size)*size=QSize(edge,edge);
        return vinylFace(edge);
    }
    if(style=="round" || style=="ambient" || style=="sleeve") {
        const auto id=key.section('/',1);
        const auto source=id=="fallback"?QImage{}:requestImage(id,nullptr,requested);
        auto art=playerArt(source,edge,style);
        if(size)*size=art.size();
        return art;
    }
    QImage img;
    {
        QMutexLocker lock(&mutex);
        if(auto *hit=decoded.object(key); hit && hit->bound>=edge)img=hit->image;
    }
    if(img.isNull()) {
        // Most controls share one decoded picture, even on a high-DPI display.
        const int bound=edge<=512?512:edge<=1024?1024:1536;
        const auto data=key.section('/',1).section('?',0,0).toLatin1();
        auto file=QString::fromUtf8(QByteArray::fromBase64(data,QByteArray::Base64UrlEncoding));
        img=coverImage(file,bound,key.section('/',0,0).toInt());
        if(img.isNull()) {img=QImage(1,1,QImage::Format_ARGB32_Premultiplied);img.fill(Qt::transparent);}
        QMutexLocker lock(&mutex);
        if(auto *hit=decoded.object(key);!hit || hit->bound<bound)
            decoded.insert(key,new Preview{img,bound},std::max<qsizetype>(16,(img.sizeInBytes()+1023)/1024));
    }
    if(std::min(img.width(),img.height())>edge)
        img=img.scaled(edge,edge,Qt::KeepAspectRatioByExpanding,Qt::SmoothTransformation);
    if(size)*size=img.size();
    return img;
}

namespace {
bool oneOf(const QString &value,const char *names) {
    // Avoid creating a QStringList per instrument per rendered frame.
    auto p=names;
    while(*p) {
        auto end=p;
        while(*end && *end!=' ')++end;
        if(value==QLatin1StringView(p,qsizetype(end-p)))return true;
        p=*end?end+1:end;
    }
    return false;
}
bool offline(const QString &type) {
    return oneOf(type,"mini wave multi stereoCorr stereoWidth phaseBins activity heat mel cqt morlet long psd autocorr crosscorr cepstrum distribution loudnessTimeline psrTimeline energy flux pitchTrack chroma mfcc similarity bands contour");
}
bool comparison(const QString &type) {return type.startsWith("diff");}
bool measurement(const QString &type) {return type.startsWith("test");}
List readings(const QString &type,const Studio &studio) {
    return studio.measurement().value(type=="testDecay"?"decay":"response").toList();
}
bool timePlot(const QString &type) {return oneOf(type,"wave multi stereoCorr stereoWidth activity heat mel cqt morlet loudnessTimeline psrTimeline energy flux pitchTrack contour diffWave diffHeat diffNull");}
bool heatPlot(const QString &type) {return oneOf(type,"spectrogram heat multi mel cqt morlet similarity diffHeat");}
bool scalePlot(const QString &type) {return type=="cqt" || type=="morlet";}
bool dbPlot(const QString &type) {return oneOf(type,"spectrum long psd diffSpectrum eq");}
bool mini(const QString &type) {return oneOf(type,"mini tiny musicBars");}
QColor alpha(QColor color,double a) {color.setAlphaF(float(std::clamp(a,0.,1.)));return color;}
QString freqText(double f) {
    return f>=999.5?QString::number(f*.001,'g',3)+"k":QString::number(qRound(f));
}
QString tickTime(double t,double range) {
    if(range<.5) return QString::number(t,'f',4);
    if(range<10) return QString::number(t,'f',2)+"s";
    return timeText(t);
}
double nice(double x) {
    double v=std::pow(10.,std::floor(std::log10(std::max(.0000001,x))));
    return (x/v>5?10:x/v>2?5:x/v>1?2:1)*v;
}
struct Style {
    QColor accent, grid,sub,axis,green,yellow,red,blue,violet,paper;
    bool light=false;
    explicit Style(const Map &m) {
        light=integer(m,"theme")==1;
        accent=QColor(str(m,"accent","#62c9d4"));
        if(light && accent.lightness()>120) accent=accent.darker(155);
        grid=light?QColor("#cbd5df"):QColor("#2b343e");
        sub=light?QColor("#e0e5ea"):QColor("#212932");
        axis=light?QColor("#475665"):QColor("#8e9ead");
        green=light?QColor("#148761"):QColor("#63d6a7");
        yellow=light?QColor("#b87515"):QColor("#f1bb68");
        red=light?QColor("#bb3543"):QColor("#ef7279");
        blue=light?QColor("#386fbc"):QColor("#719cec");
        violet=light?QColor("#7a4cac"):QColor("#b69af7");
        paper=light?QColor("#f7f9fc"):QColor("#11161c");
        if(flag(m,"highContrast")) {
            accent=light?QColor("#00536b"):QColor("#72f2ff");
            grid=light?QColor("#89929b"):QColor("#53616d");
            sub=light?QColor("#b7bec6"):QColor("#344451");
            axis=light?QColor("#080b0e"):QColor("#ffffff");
            green=light?QColor("#005532"):QColor("#89ffba");
            yellow=light?QColor("#754100"):QColor("#ffe38b");
            red=light?QColor("#930029"):QColor("#ff9c9c");
            blue=light?QColor("#153a85"):QColor("#a1cfff");
            violet=light?QColor("#4b2076"):QColor("#ddbdff");
            paper=light?QColor("#ffffff"):QColor("#000000");
        }
    }
};
struct Context {
    Studio &app;
    QString type;
    QRectF r;
    Map prefs;
    Style c;
    LivePtr live;
    Report data;
    DiffPtr diff;
    List points;
    QString ordinate,unit;
    int hz=48000;
    double low=20,high=20000,dbTop=0,dbBottom=-108,first=0,last=1,zoom=1,duration=0,offset=0;
    bool lg=true;
    DetailPtr detail;
    double cropStart=0,cropEnd=1,cropTop=0,cropBottom=1;
    Context(Studio &a,const Plot &p,LivePtr src):app(a),type(p.kind()),r(p.area()),prefs(a.prefs()),c(prefs),live(src),
        data(a.offlineData()),diff(a.diffData()),first(p.begin()),last(p.end()),zoom(p.gain()) {
        hz=offline(type) && data?data->rate:comparison(type)&&diff?integer(diff->results,"rate",48000):live?live->rate:safeRate(a.current());
        if(type=="eq") hz=a.dspRate();
        hz=std::max(8000,hz);
        low=bounded(prefs,"minHz",20,1,hz*.48);
        high=bounded(prefs,"maxHz",20000,low+1,hz*.5);
        if(flag(prefs,"autoScale",true)) {low=20;high=std::min(hz*.5,20000.);}
        lg=flag(prefs,"log",true);
        if(type=="eq") {lg=true;low=20;high=std::min(hz*.49,20000.);}
        if(!lg && flag(prefs,"autoScale",true)) low=0.;
        if(type=="heat" || type=="multi" || type=="diffHeat" || type=="mel") {low=0;high=hz*.5;}
        if(scalePlot(type)) {lg=true;low=ScaleImages::base;high=data && data->scales?data->scales->highest():std::min(hz*.43,20000.);}
        dbTop=bounded(prefs,"top",0,-36,24);dbBottom=bounded(prefs,"floor",-108,-180,dbTop-10);
        if(type=="eq") {dbBottom=-18;dbTop=18;}
        if(type=="psd") {dbTop=-18;dbBottom=-150;}
        if(type=="long" || type=="diffSpectrum") dbBottom=-132;
        if(oneOf(type,"loudness loudnessTimeline psrTimeline energy activity")) {dbTop=0;dbBottom=-72;}
        if(type=="psrTimeline") {dbTop=30.;dbBottom=-6.;}
        if(type=="scope" || type=="tiny") duration=number(prefs,"scopeMs",22.)/zoom;
        else if(type=="spectrogram" || type=="loudness") duration=number(prefs,"historySec",8.);
        else if(comparison(type) && diff) {duration=diff->duration;offset=diff->begin;}
        else duration=data?data->end:a.duration();
        if(measurement(type)) {
            hz=safeRate(a.measurement());
            points=readings(type,a);
            lg=true;low=20.;high=hz*.49;
            dbTop=0;dbBottom=-100;
            ordinate="db";unit="dB";
            if(type=="testDecay") duration=points.isEmpty()?1.:std::max(.001,number(points.last().toMap(),"time"));
            else if(type=="testPhase") {
                ordinate="phase";unit="°";dbTop=180;dbBottom=-180;
            } else {
                if(type=="testDelay"){ordinate="delay";unit="ms";}
                double margin=type=="testDelay"?.15:3.;
                double a=0,b=0;
                for(const auto &pt:std::as_const(points)) {
                    double q=number(pt.toMap(),ordinate);
                    a=std::min(a,q);b=std::max(b,q);
                }
                double step=nice((b-a+2*margin)/6.);
                dbBottom=std::floor((a-margin)/step)*step;
                dbTop=std::ceil((b+margin)/step)*step;
            }
        }
        if(last<=first) last=first+.000001;
        cropStart=first;cropEnd=last;
        if(type=="heat" && data) {
            const auto &tile=a.detailData();
            if(tile && tile->covers(time(0),time(1))) {
                detail=tile;
                cropStart=std::clamp((time(0)-tile->begin)/(tile->end-tile->begin),0.,1.);
                cropEnd=std::clamp((time(1)-tile->begin)/(tile->end-tile->begin),0.,1.);
            }
            if(p.focusBand()) {
                low=bounded(prefs,"low",0.,0.,high-1.);
                double upper=number(prefs,"high");
                if(upper>low)high=std::min(upper,high);
                cropTop=1.-std::log1p(high/40.)/std::log1p(hz/80.);
                cropBottom=1.-std::log1p(low/40.)/std::log1p(hz/80.);
            }
        }
    }
    double freq(double u) const {
        if(type=="mel") return 700.*std::expm1(u*std::log1p(high/700.));
        if(type=="heat" || type=="multi" || type=="diffHeat") return 40.*std::expm1(std::lerp(std::log1p(low/40.),std::log1p(high/40.),u));
        return lg?low*std::pow(high/std::max(1.,low),u):low+(high-low)*u;
    }
    double ratio(double f) const {
        if(type=="mel") return std::log1p(f/700.)/std::log1p(high/700.);
        if(type=="heat" || type=="multi" || type=="diffHeat") return (std::log1p(f/40.)-std::log1p(low/40.))/(std::log1p(high/40.)-std::log1p(low/40.));
        return lg?std::log(f/std::max(1.,low))/std::log(high/std::max(1.,low)):(f-low)/(high-low);
    }
    double x(double frac) const {return r.left()+r.width()*frac;}
    double y(double frac) const {return r.bottom()-r.height()*frac;}
    double dby(double db) const {return y(std::clamp((db-dbBottom)/(dbTop-dbBottom),0.,1.));}
    double time(double frac) const {return offset+duration*(first+frac*(last-first));}
    double fy(double frac) const {return freq(frac);}
};

class Layers final:public QSGNode {
public:
    quint64 revision=0;
    QSGSimpleTextureNode *raster=nullptr,*grid=nullptr;
    HeatLayer *heat=nullptr;
    QSGNode *mesh=nullptr;
    QSizeF size;
    double dpr=1;
    bool available=false;
    void surface(QSGSimpleTextureNode *&node,QQuickWindow *win,const QImage &image,const QRectF &box,bool background) {
        if(node) {removeChildNode(node);delete node;node=nullptr;}
        if(image.isNull()) return;
        auto *tex=win->createTextureFromImage(image);
        if(!tex) return;
        node=new QSGSimpleTextureNode;
        node->setTexture(tex); node->setOwnsTexture(true);
        node->setFiltering(QSGTexture::Linear);node->setRect(box);
        if(background) prependChildNode(node);else if(mesh)insertChildNodeBefore(node,mesh);else appendChildNode(node);
    }
};

struct Mesh {
    using Vertex=QSGGeometry::ColoredPoint2D;
    std::vector<Vertex> vertices;
    explicit Mesh(int width) {vertices.reserve(24*width);}
    static Vertex v(double x,double y,QColor color) {
        auto px=qPremultiply(color.rgba());
        Vertex p;p.set(float(x),float(y),qRed(px),qGreen(px),qBlue(px),qAlpha(px));return p;
    }
    void quad(Vertex a,Vertex b,Vertex c,Vertex d) {
        vertices.insert(vertices.end(),{a,b,c,a,c,d});
    }
    void box(double x,double y,double w,double h,QColor c) {
        quad(v(x,y,c),v(x+w,y,c),v(x+w,y+h,c),v(x,y+h,c));
    }
    void strip(QPointF a,QPointF b,double base,QColor top,QColor bottom) {
        quad(v(a.x(),a.y(),top),v(b.x(),b.y(),top),v(b.x(),base,bottom),v(a.x(),base,bottom));
    }
    void line(double x1,double y1,double x2,double y2,QColor color,double width=1.4,bool aa=false) {
        double dx=x2-x1,dy=y2-y1;
        double len=std::sqrt(dx*dx+dy*dy);if(len<1e-6) return;
        dx/=len;dy/=len;
        double ex=width*.5;
        auto vert=[&](bool second,double dist,QColor c) {return v((second?x2:x1)-dy*dist+(second?.18:-.18)*dx,
                                                                  (second?y2:y1)+dx*dist+(second?.18:-.18)*dy,c);};
        quad(vert(false,ex,color),vert(true,ex,color),vert(true,-ex,color),vert(false,-ex,color));
        if(aa) {
            auto clear=alpha(color,0.);
            for(int i:{-1,1}) quad(vert(false,i*(ex+.75),clear),vert(true,i*(ex+.75),clear),vert(true,i*ex,color),vert(false,i*ex,color));
        }
    }
    void connect(const QPointF &p,const QPointF &q,QColor col,double w=1.25,bool smooth=true) {
        line(p.x(),p.y(),q.x(),q.y(),col,w,smooth);
    }
    void commit(Layers &root) {
        // Qt can merge these into batches with 16-bit indices. Keep each
        // draw below 65535 vertices, even on long or high-DPI timelines.
        constexpr size_t chunk=60000;
        if(!root.mesh){root.mesh=new QSGNode;root.appendChildNode(root.mesh);}
        auto *next=root.mesh->firstChild();
        for(size_t offset=0;offset<vertices.size();offset+=chunk) {
            auto *node=static_cast<QSGGeometryNode*>(next);
            if(!node) {
                node=new QSGGeometryNode();
                auto *material=new QSGVertexColorMaterial();material->setFlag(QSGMaterial::Blending);
                auto *g=new QSGGeometry(QSGGeometry::defaultAttributes_ColoredPoint2D(),0);
                g->setDrawingMode(QSGGeometry::DrawTriangles);
                g->setVertexDataPattern(QSGGeometry::StreamPattern);
                node->setGeometry(g);node->setFlag(QSGNode::OwnsGeometry);
                node->setMaterial(material);node->setFlag(QSGNode::OwnsMaterial);
                root.mesh->appendChildNode(node);
            }
            const size_t n=std::min(chunk,vertices.size()-offset);
            auto *g=node->geometry();g->allocate(int(n));
            std::memcpy(g->vertexData(),vertices.data()+offset,n*sizeof(Vertex));
            g->markVertexDataDirty();node->markDirty(QSGNode::DirtyGeometry);
            next=node->nextSibling();
        }
        while(next) {
            auto *discard=next;next=next->nextSibling();
            root.mesh->removeChildNode(discard);delete discard;
        }
    }
};

QImage drawGrid(const Context &v,QSizeF size,double dpr) {
    if(mini(v.type)) return {};
    QSize wh((size*dpr).toSize());
    if(wh.isEmpty()) return {};
    QImage result(wh,QImage::Format_ARGB32_Premultiplied);
    result.setDevicePixelRatio(dpr);result.fill(Qt::transparent);
    QPainter p(&result);p.setRenderHint(QPainter::TextAntialiasing);
    QFont font("Cascadia Mono");font.setPixelSize(10);p.setFont(font);
    auto r=v.r;
    const auto &s=v.c;
    auto horizontal=[&](double y,bool subtle=false){
        p.setPen(subtle?s.sub:s.grid);p.drawLine(QPointF(r.left(),std::round(y)),QPointF(r.right(),std::round(y)));
    };
    auto vertical=[&](double x,bool subtle=false){
        p.setPen(subtle?s.sub:s.grid);p.drawLine(QPointF(std::round(x),r.top()),QPointF(std::round(x),r.bottom()));
    };
    auto left=[&](double y,const QString &txt){
        p.setPen(s.axis);
        p.drawText(QRectF(0,y-8,r.left()-7,16),Qt::AlignVCenter|Qt::AlignRight,txt);
    };
    auto below=[&](double x,const QString &txt){
        p.setPen(s.axis);double w=p.fontMetrics().horizontalAdvance(txt)+4;
        auto box=QRectF(std::clamp(x-w*.5,0.,std::max(0.,size.width()-w)),r.bottom()+4,w,15);
        p.drawText(box,Qt::AlignCenter,txt);
    };
    const auto &type=v.type;
    if(measurement(type)) {
        int ticks=std::clamp(int(r.height()/28.),2,8);
        double step=type=="testPhase"?(ticks<4?180.:ticks<6?90.:60.):nice((v.dbTop-v.dbBottom)/ticks);
        for(double t=std::floor(v.dbTop/step)*step;t>=v.dbBottom-.001*step;t-=step) {
            double y=v.dby(t);horizontal(y);left(y,QString::number(std::abs(t)<1e-6?0.:t,'g',4));
        }
        if(type=="testDecay") {
            int nx=std::clamp(int(r.width()/80.),2,10);
            for(int i=0;i<=nx;++i) {
                auto x=v.x(i/double(nx));vertical(x,true);
                below(x,QString::number(1000.*v.duration*i/nx,'g',4)+(i==nx?"ms":""));
            }
        } else {
            double prev=-100;
            for(double k=10;k<1000000;k*=10) for(int i:{1,2,3,4,5,6,7,8,9}) {
                if(i*k<v.low || i*k>v.high)continue;
                auto x=v.x(v.ratio(i*k));vertical(x,i!=1 && i!=2 && i!=5);
                if(x-prev>34 && (i==1 || i==2 || i==5)){below(x,freqText(i*k));prev=x;}
            }
        }
        return result;
    }
    bool dbAxis=dbPlot(type) || oneOf(type,"loudness loudnessTimeline psrTimeline energy activity rta freqhist bands");
    if(dbAxis) {
        int interval=type=="eq" || type=="psrTimeline"?6:r.height()<145?24:12;
        if(r.height()>365 && v.dbTop-v.dbBottom<=100)interval=6;
        if((v.dbTop-v.dbBottom)/interval*17>r.height())interval*=2;
        for(int dbs=int(std::floor(v.dbTop/interval))*interval;dbs>=v.dbBottom;dbs-=interval) {
            horizontal(v.dby(dbs));left(v.dby(dbs),QString::number(dbs));
        }
        if(type=="eq") {p.setPen(QPen(alpha(s.accent,.5),1,Qt::DashLine));p.drawLine(QPointF(r.left(),v.dby(0)),QPointF(r.right(),v.dby(0)));}
    }
    if(dbPlot(type)) {
        double last=-100;
        if(v.lg) {
            for(double base=1;base<=100000;base*=10) for(int i=1;i<10;i++) {
                double freq=i*base;
                double u=(v.ratio(freq)-v.first)/(v.last-v.first);
                if(u<-.000001 || u>1.000001) continue;
                bool label=i==1 || i==2 || i==5 || (r.width()>850 && (i==3 || i==7));
                double x=v.x(u);vertical(x,!label);
                if(label && x-last>34) {below(x,freqText(freq));last=x;}
            }
        } else {
            double lo=v.freq(v.first),hi=v.freq(v.last),inc=nice((hi-lo)/std::max(2.,r.width()/62));
            for(double f=std::ceil(lo/inc)*inc;f<=hi;f+=inc) {
                double x=v.x((f-lo)/(hi-lo));vertical(x);below(x,freqText(f));
            }
        }
        if(flag(v.prefs,"showRef") && type!="eq") {
            double y=v.dby(number(v.prefs,"refLine",-18));
            p.setPen(QPen(alpha(s.red,.72),1,Qt::DashLine));p.drawLine(QPointF(r.left(),y),QPointF(r.right(),y));
        }
    } else if(type=="phase") {
        p.setRenderHint(QPainter::Antialiasing,true);
        double radius=std::min(r.width(),r.height())*.47;auto center=r.center();
        p.setPen(QPen(s.grid,1));
        for(double f:{.25,.5,.75,1.})p.drawEllipse(center,radius*f,radius*f);
        for(int i=0;i<4;i++) {
            QPointF vector(radius*std::cos(i*pi/4),radius*std::sin(i*pi/4));
            p.setPen(QPen((i%2)?s.axis:s.grid,1,(i%2)?Qt::DotLine:Qt::SolidLine));
            p.drawLine(center-vector,center+vector);
        }
        p.setPen(s.axis);
        auto label=[&](double x,double y,const QString &text){p.drawText(QRectF(center.x()+radius*x-15,center.y()+radius*y-7,30,14),Qt::AlignCenter,text);};
        label(-.82,-.79,"L");label(.82,-.79,"R");label(0,-1.085,"M");label(1.095,0,"S");
        return result;
    } else if(type=="scope") {
        for(int i=0;i<=8;i++) {
            double y=v.y(i/8.);horizontal(y,(i%2)==1);
            if(i==0 || i==4 || i==8) left(y,i==0?"−1":i==4?"0":"+1");
        }
        for(int i=0;i<=10;i++) {
            double x=v.x(.1*i);vertical(x,i%2);
            if(!(i%2))below(x,QString::number(v.duration*.1*i,'g',3)+(i==10?"ms":""));
        }
    } else if(type=="wave" || type=="diffWave" || type=="diffNull") {
        for(int i=0;i<=8;++i) {
            double y=v.y(i/8.);
            horizontal(y,i%2);
            if(i==2 || i==6) left(y,i==2?"R":"L");
            if(i==0 || i==8) left(y,i==8?"+1":"−1");
        }
    } else if(type=="rta" || type=="bands") {
        auto centers=type=="bands"?eqFrequencies(10):v.live?v.live->centers:Samples{};
        double last=-50;
        for(int i=0;i<int(centers.size());++i) {
            double x=v.x((i+.5)/centers.size());
            if(x>last+39) {below(x,freqText(centers[i]));last=x;}
        }
    } else if(type=="chroma" || type=="mfcc") {
        QStringList notes={"C","C♯","D","E♭","E","F","F♯","G","A♭","A","B♭","B"};
        int count=type=="mfcc"?13:12;
        for(int i=0;i<count;i++) below(v.x((i+.5)/count),type=="mfcc"?QString::number(i):notes[i]);
        for(int i=0;i<=4;++i) horizontal(v.y(i*.25));
    } else if(heatPlot(type) && type!="similarity") {
        double last=-100;
        if(type=="heat" && v.high-v.low<v.hz*.4) {
            double inc=nice((v.high-v.low)/std::max(2.,v.r.height()/38.));
            for(double f=std::floor(v.high/inc)*inc;f>=v.low;f-=inc) {
                double y=v.y(v.ratio(f));if(y-last>18){left(y,QString::number(f,'g',5));last=y;}
            }
        } else for(double f:{200000,100000,50000,24000,20000,10000,5000,2000,1000,500,200,100,50,20,0}) {
            if(f>v.high || f<v.low)continue;
            double y=v.y(v.ratio(f));
            if(y-last>19) {left(y,freqText(f));last=y;}
        }
    } else if(type=="phaseBins" && v.data) {
        const auto &hist=v.data->phaseBins;
        double max=hist.empty()?0.:*std::max_element(hist.begin(),hist.end());
        for(int i=0;i<5;++i){
            const auto y=v.y(.25*i),x=v.x(.25*i);
            horizontal(y);left(y,QString::number(.25*i*max,'f',1)+"%");
            below(x,QString::number(i*90-180)+"°");
        }
    } else if(type=="similarity") {
        for(int j=0;j<=4;j++) {left(v.y(.25*j),timeText((1.-j*.25)*v.duration)); below(v.x(.25*j),timeText(j*.25*v.duration));}
    } else if(!dbAxis && type!="vu" && type!="surface" && type!="waterfall") {
        for(int i=0;i<=4;++i) {
            double y=v.y(i*.25);horizontal(y);
            if(type=="pitchTrack" || type=="contour") left(y,freqText(50.*std::pow(40.,i*.25)));
            else if(type=="stereoCorr" || type=="autocorr" || type=="crosscorr" || type=="cepstrum") left(y,QString::number(i*.5-1));
            else if(type!="waterfall" && type!="surface") left(y,QString::number(i*25)+"%");
        }
    }
    if(timePlot(type) || type=="loudness" || type=="spectrogram") {
        double range=v.duration*(v.last-v.first);
        bool live=type=="loudness" || type=="spectrogram";
        int ticks=std::clamp(int(r.width()/78.),2,12);
        for(int i=0;i<=ticks;i++) {
            double u=double(i)/ticks,x=v.x(u);
            if(!heatPlot(type)) vertical(x,true);
            double t=live?v.time(u)-v.duration:v.time(u);
            below(x,live?QString::number(t,'f',range/ticks<.1?3:range/ticks<1.?2:1)+"s":tickTime(t,range));
        }
    } else if(oneOf(type,"autocorr crosscorr cepstrum ampHist distribution freqhist")) {
        for(int i=0;i<=6;i++) {
            double t=i/6.,x=v.x(t);vertical(x,true);
            if(type=="ampHist" || type=="distribution") below(x,QString::number(t*2-1,'f',2));
            else if(type=="freqhist") below(x,freqText(v.hz*.5*t));
            else if(v.data) {
                double sample=type=="crosscorr"?(t-.5)*v.data->crosscorr.size():t*v.data->n*.5;
                below(x,QString::number(sample*1000/v.hz,'f',1)+(i==6?"ms":""));
            }
        }
    }
    if(!mini(type) && type!="phase") {
        p.setPen(alpha(s.axis,.35));p.setBrush(Qt::NoBrush);p.drawRect(r);
    }
    return result;
}
using Palette=std::array<QRgb,256>;
const Palette &colors(const Context &ctx) {
    auto index=integer(ctx.prefs,"palette");
    static thread_local std::array<Palette,5> stored;
    static thread_local std::array<bool,5> ready{};
    static thread_local QColor previous;
    index=std::clamp(index,0,4);
    auto &palette=stored[index];
    if(ready[index] && (index!=4 || previous==ctx.c.accent))return palette;
    if(index==4)previous=ctx.c.accent;
    ready[index]=true;
    QStringList stops;
    if(index==1) stops={"#040411","#200f44","#531479","#89337b","#c03b72","#eb5960","#fb8d6b","#ffc48a","#fcfdbf"};
    else if(index==2) stops={"#230e3e","#442057","#433e85","#385e8d","#287d8e","#1d9e89","#39b977","#88d548","#f3e620"};
    else if(index==3) stops={"#05070b","#f5f9ff"};
    else if(index==4) stops={"#0c1118","#10293b","#15495b",ctx.c.accent.name(),"#fff1c3"};
    else stops={"#090c18","#160e32","#351361","#5e1876","#8d286e","#ba3656","#e65c32","#fa9323","#fcc643","#f9f9ae"};
    for(int i=0;i<256;++i) {
        double t=i*(stops.size()-1)/255.;
        int k=std::min(int(t),int(stops.size()-2));t-=k;
        auto a=QColor(stops[k]),b=QColor(stops[k+1]);
        palette[i]=qRgb(qRound(a.red()*(1-t)+b.red()*t),qRound(a.green()*(1-t)+b.green()*t),qRound(a.blue()*(1-t)+b.blue()*t));
    }
    return palette;
}
const QImage *staticSheet(const Context &v) {
    if(v.type=="heat" && v.detail)return &v.detail->heat;
    if(v.type=="diffHeat" && v.diff)return &v.diff->heat;
    if(scalePlot(v.type) && v.data && v.data->scales)
        return v.type=="cqt"?&v.data->scales->cqt:&v.data->scales->morlet;
    if(v.data)return v.type=="multi"?&v.data->multi:v.type=="mel"?&v.data->mel:v.type=="similarity"?&v.data->similarity:&v.data->heat;
    return nullptr;
}
QImage colorMap(const Context &v) {
    const auto &lut=colors(v);
    auto map=[&](double d){return lut[std::clamp(qRound(255.*(d-v.dbBottom)/(v.dbTop-v.dbBottom)),0,255)];};
    if(v.type=="spectrogram") {
        if(!v.live || v.live->history.empty()) return {};
        const auto &hist=v.live->history;
        double rate=v.live->preview?48:bounded(v.prefs,"fps",30,10,90);
        int h=std::clamp(int(v.r.height()*1.5),64,768);
        int w=std::min(std::clamp(qRound(rate*v.duration*1.2),64,1536),std::max(64,int(v.r.width())));
        QImage img(w,h,QImage::Format_RGB32);
        std::vector<const float*> col(w);
        int idx=0;
        for(int i=0;i<w;++i) {
            double stamp=hist.back().seconds+v.time(double(i)/(w-1))-v.duration;
            while(idx+1<int(hist.size()) && hist[idx+1].seconds<=stamp)++idx;
            if(stamp>=hist.front().seconds-.04) col[i]=hist[idx].bands.constData();
        }
        for(int j=0;j<h;++j) {
            double f=v.freq(1.-double(j)/(h-1));
            int index=std::clamp(qRound(767*std::log1p(f/40.)/std::log1p(v.hz/80.)),0,767);
            auto *out=reinterpret_cast<QRgb*>(img.scanLine(j));
            for(int i=0;i<w;i++) out[i]=col[i]?map(col[i][index]):lut[0];
        }
        return img;
    }
    const auto *src=staticSheet(v);
    if(!src || src->isNull())return {};
    int from=std::clamp(int(src->width()*v.cropStart),0,src->width()-1),to=std::clamp(int(std::ceil(src->width()*v.cropEnd)),from+1,src->width());
    int top=std::clamp(int(src->height()*v.cropTop),0,src->height()-1);
    int bottom=std::clamp(int(std::ceil(src->height()*v.cropBottom)),top+1,src->height());
    QImage out(to-from,bottom-top,QImage::Format_RGB32);
    Palette lookup;
    for(int i=0;i<256;++i) lookup[i]=v.type=="similarity"?lut[i]:map(i*144./255.-144.);
    for(int j=top;j<bottom;++j) {
        auto *row=reinterpret_cast<QRgb*>(out.scanLine(j-top));
        if(src->format()==QImage::Format_Grayscale16) {
            auto x=reinterpret_cast<const quint16*>(src->constScanLine(j))+from;
            for(int i=0;i<out.width();++i) row[i]=map(x[i]*144./65535.-144.);
        } else {
            auto *x=src->constScanLine(j)+from;
            for(int i=0;i<out.width();++i) row[i]=lookup[x[i]];
        }
    }
    return out;
}

void frequencyCurve(Mesh &m,const Context &v,const Samples &values,QColor line,double fill,double thickness,bool eq=false) {
    if(values.size()<2) return;
    int points=std::clamp(qRound(v.r.width()*1.6),80,3500);
    QPointF prev;
    double lastBin=0;
    for(int i=0;i<=points;++i) {
        double u=double(i)/points,at=v.first+u*(v.last-v.first),hz=v.freq(at);
        double bin=(eq?at:2.*hz/v.hz)*(values.size()-1);
        int a=std::clamp(int(bin),0,int(values.size())-1),b=std::min(a+1,int(values.size())-1);
        double val=values[a]+std::clamp(bin-a,0.,1.)*(values[b]-values[a]);
        if(i && bin-lastBin>1.) {
            for(int j=int(lastBin)+1;j<=a;++j) val=std::max(val,double(values[j]));
        }
        QPointF p(v.x(u),v.dby(val));
        if(i) {
            if(fill>.001) m.strip(prev,p,eq?v.dby(0):v.r.bottom(),alpha(line,fill),alpha(line,.015));
            m.connect(prev,p,line,thickness);
        }
        prev=p;lastBin=bin;
    }
}
void series(Mesh &m,const Context &v,const Samples &y,QColor color,double lo,double hi,bool fill=false,bool logarithm=false) {
    if(y.size()<2) return;
    int steps=std::clamp(int(v.r.width()*1.5),2,int(y.size()));
    QPointF prev;
    for(int i=0;i<steps;++i) {
        double f=double(i)/(steps-1);
        int j=std::clamp(qRound((v.first+f*(v.last-v.first))*(y.size()-1)),0,int(y.size()-1));
        double value=logarithm?std::log(std::max(lo,double(y[j]))/lo)/std::log(hi/lo):(y[j]-lo)/(hi-lo);
        QPointF pt(v.x(f),v.y(std::clamp(value,0.,1.)));
        if(i) {
            if(fill) m.strip(prev,pt,v.r.bottom(),alpha(color,.22),alpha(color,.01));
            m.connect(prev,pt,color);
        }
        prev=pt;
    }
}
void histogram(Mesh &m,const Context &v,const Samples &values,int scale=0) {
    if(values.empty())return;
    double w=v.r.width()/values.size(),gap=std::min(3.,w*.22);
    double max=std::max(.00001,double(*std::max_element(values.begin(),values.end())));
    double min=std::min(0.,double(*std::min_element(values.begin(),values.end())));
    if(scale==1) {min=v.dbBottom;max=v.dbTop;}
    for(int j=0;j<int(values.size());++j) {
        double val=(values[j]-min)/(max-min);
        if(scale==2) val=std::sqrt(val);
        double x=v.r.left()+j*w+gap/2,y=v.y(std::clamp(val,0.,1.));
        double zero=scale==3?v.y(-min/(max-min)):v.r.bottom();
        auto color=v.type=="chroma" && val>.75?v.c.yellow:v.c.accent;
        m.strip({x,y},{x+w-gap,y},zero,alpha(color,.96),alpha(color,.23));
        m.box(x,y,w-gap,1.4,color);
    }
}
// A compact view of the existing monitor FFT. Keep the low bins distinct when
// possible and let high-frequency bars collect the peaks of wider bands.
void musicBars(Mesh &m,const Context &v) {
    const auto &levels=v.live->spectrum;
    if(levels.size()<2 || v.r.width()<8 || v.r.height()<10)return;
    const double bin=double(v.hz)/v.live->n;
    const int limit=std::min(int(levels.size())-1,int(20000./bin));
    if(limit<1)return;
    const int bars=std::clamp(int(v.r.width()/9.),24,88);
    const double span=v.r.width()/bars, radius=std::min(span*.295,4.);
    const double baseline=v.r.top()+v.r.height()*.73;
    const double available=std::max(0.,baseline-v.r.top()-radius-2.);
    const QColor end=v.c.light?QColor("#99451f"):QColor("#ffc796");
    const auto mix=[](QColor a,QColor b,double k) {
        return QColor::fromRgbF(float(a.redF()*(1.-k)+b.redF()*k),
                                float(a.greenF()*(1.-k)+b.greenF()*k),
                                float(a.blueF()*(1.-k)+b.blueF()*k));
    };
    const double bend=std::max(85.,bin*4.);
    const auto boundary=[&](int i) {
        return std::clamp(1+qRound(bend*std::expm1(double(i)/bars*std::log1p(limit*bin/bend))/bin),1,limit+1);
    };
    for(int i=0;i<bars;++i) {
        const int from=std::min(limit,boundary(i)),to=std::max(from+1,boundary(i+1));
        float db=-180.f;
        for(int k=from;k<to;++k)if(std::isfinite(levels[k]))db=std::max(db,levels[k]);
        const double t=double(i)/(bars-1),level=std::clamp((db+82.+t*7.)/76.,0.,1.);
        const double height=available*level;
        const double x=v.r.left()+span*(i+.5),top=baseline-height;
        const QColor hue=flag(v.prefs,"highContrast")?v.c.accent:mix(v.c.accent,end,t*t);
        const auto tip=alpha(hue,.37+.63*level);
        const auto base=alpha(hue,.37+.29*level);
        using V=Mesh;
        m.quad(V::v(x-radius,top,tip),V::v(x+radius,top,tip),
               V::v(x+radius,baseline,base),V::v(x-radius,baseline,base));
        for(int k=0;k<8;++k) {
            const double a=pi*k/8,b=pi*(k+1)/8;
            const auto dx=radius*std::cos(a),dy=radius*std::sin(a);
            const auto ex=radius*std::cos(b),ey=radius*std::sin(b);
            m.vertices.insert(m.vertices.end(),{V::v(x,top,tip),V::v(x+dx,top-dy,tip),V::v(x+ex,top-ey,tip),
                V::v(x,baseline,base),V::v(x+dx,baseline+dy,base),V::v(x+ex,baseline+ey,base)});
        }
        const double start=baseline+radius+4.;
        if(height>4.)m.strip({x-radius,start},{x+radius,start},std::min(v.r.bottom(),start+height*.31),
                            alpha(hue,.26*level),alpha(hue,0.));
    }
}
void oscilloscope(Mesh &m,const Context &v) {
    const auto &wave=v.live->wave;
    int n=int(wave.size()/2),take=std::clamp(int(v.duration*.001*v.hz),2,n);
    int start=n-take;
    if(flag(v.prefs,"trigger")) for(int i=start;i>0;--i)
        if(wave[i*2]>0 && wave[2*i-2]<=0){start=i;break;}
    const int points=std::min(int(v.r.width()*3),take);
    double gain=bounded(v.prefs,"meterZoom",1.,.1,50);
    for(int c=1;c>=0;--c) {
        QPointF prev;
        for(int i=0;i<points;++i) {
            double u=double(i)/(points-1);
            int idx=start+qRound(u*(take-1));
            QPointF p(v.x(u),v.y(.5+.49*std::clamp(gain*wave[2*idx+c],-1.,1.)));
            if(i) m.connect(prev,p,alpha(c?v.c.yellow:v.c.accent,.9),1.);
            prev=p;
        }
    }
}
void phaseScope(Mesh &m,const Context &v) {
    const auto &wave=v.live->wave;
    const int n=int(wave.size()/2),start=std::max(0,n-3600);
    double radius=std::min(v.r.width(),v.r.height())*.47;
    double max=0;
    for(int i=start;i<n;i++) max=std::max(max,double(std::hypot(wave[2*i],wave[2*i+1])));
    double scale=v.zoom*radius/std::max(.06,max);
    QPointF prev;
    for(int i=start;i<n;++i) {
        double l=wave[2*i],r=wave[2*i+1];
        auto p=v.r.center()+QPointF(std::clamp((r-l)*.707*scale,-radius,radius),std::clamp(-(r+l)*.707*scale,-radius,radius));
        auto t=double(i-start)/(n-start);
        if(i>start) m.connect(prev,p,alpha(v.c.accent,.035+t*.125),.65,false);
        m.box(p.x()-.65,p.y()-.65,1.3,1.3,alpha(v.c.green,.13+t*.56));
        prev=p;
    }
}
void waterfall(Mesh &m,const Context &v) {
    const auto &h=v.live->history;
    if(h.empty()) return;
    int count=std::min(48,int(h.size())),steps=std::min(300,int(v.r.width()*.56));
    if(steps<2)return;
    std::array<int,300> indices;
    for(int i=0;i<steps;++i)
        indices[i]=std::clamp(int(767*std::log1p(v.freq(i/double(steps-1))/40.)/std::log1p(v.hz/80.)),0,767);
    bool projection=v.type=="surface";
    for(int j=0;j<count;j++) {
        auto &bands=h[h.size()-1-size_t((count-1-j)*std::min(4,int(h.size())/count))].bands;
        double depth=double(j)/std::max(1,count-1);
        double base=.62*(1-depth);
        QPointF prev;
        QColor tint=QColor::fromHslF(float(.53-.24*(1.-depth)),.64f,.6f,float(.3+.66*depth));
        for(int i=0;i<steps;++i) {
            double x=i/double(steps-1);
            double mag=std::clamp((bands[indices[i]]-v.dbBottom)/(v.dbTop-v.dbBottom),0.,1.);
            QPointF p(v.x(projection?.12*(1.-depth)+x*.88:x),v.y(base+.36*mag));
            if(i) {
                if(projection) m.strip(prev,p,v.y(base),alpha(tint,.18),alpha(v.c.paper,.92));
                m.connect(prev,p,tint,.85,false);
            }
            prev=p;
        }
    }
}
void timeline(Mesh &m,const Context &v) {
    const auto &h=v.live->history;
    if(h.empty())return;
    for(int k=0;k<3;++k) {
        QPointF prev;bool have=false;
        QColor pen=k==0?v.c.blue:k==1?v.c.accent:v.c.yellow;
        for(const auto &pt:h) {
            double t=(1.-(h.back().seconds-pt.seconds)/v.duration-v.first)/(v.last-v.first);
            if(t>1.)break;
            auto value=k==0?pt.rms:k==1?pt.moment:pt.shortTerm;
            if(t<0 || value< -175.f) {have=false;continue;}
            QPointF p(v.x(t),v.dby(value));
            if(have) m.connect(prev,p,pen);
            prev=p;have=true;
        }
    }
}
void envelope(Mesh &m,const Context &v,const Waveform &wave,QColor color,double opacity,bool compact) {
    if(wave.empty()) return;
    int w=std::clamp(qRound(v.r.width()),1,4096);
    for(int i=0;i<w;i++) {
        double a=(v.first+(v.last-v.first)*i/w)*wave.size();
        double b=(v.first+(v.last-v.first)*(i+1)/w)*wave.size();
        auto l=std::clamp(int(a),0,int(wave.size())-1),r=std::clamp(int(std::ceil(b)),l+1,int(wave.size()));
        Envelope e=wave[l];for(int j=l+1;j<r;++j) e.add(wave[j]);
        double x=v.x(double(i)/w),width=v.r.width()/w;
        if(compact) {
            double z=std::clamp(double(std::max({std::abs(e.loL),std::abs(e.hiL),std::abs(e.loR),std::abs(e.hiR)})),0.,1.);
            double height=std::max(1.2,v.r.height()*std::pow(z,.64));
            m.box(x,v.r.center().y()-height*.5,width,height,alpha(color,opacity));
        } else for(int c=0;c<2;++c) {
            double hi=std::clamp(v.zoom*(c?e.hiR:e.hiL),-1.,1.);
            double lo=std::clamp(v.zoom*(c?e.loR:e.loL),-1.,1.);
            double center=c?.25:.75,y=v.y(center+hi*.238);
            auto ink=color;
            if(v.type=="wave" && c) ink=v.c.blue;
            if(std::abs(c?e.hiR:e.hiL)>=.999999 || std::abs(c?e.loR:e.loL)>=.999999) ink=v.c.red;
            m.box(x,y,width,std::max(1.,v.y(center+lo*.238)-y),alpha(ink,opacity));
        }
    }
}
void waveTrace(Mesh &m,const Context &v) {
    if(!v.data) return;
    auto &d=*v.data;
    bool compact=v.type=="mini";
    const auto &raw=d.exact.empty()?v.app.zoomData().pcm:d.exact;
    const double offset=d.exact.empty()?v.app.zoomTime():0;
    qint64 left=qRound64((v.first*d.end-offset)*d.rate),right=qRound64((v.last*d.end-offset)*d.rate);
    if(!compact && right>left && left>=0 && right<=qint64(raw.size()/2)+1 && right-left<v.r.width()*5) {
        for(int c=0;c<2;++c) {
            QPointF prev;
            for(auto i=left;i<std::min<qint64>(right,raw.size()/2);++i) {
                QPointF pt(v.x(double(i-left)/std::max<qint64>(1,right-left-1)),v.y((c?.25:.75)+.237*std::clamp(v.zoom*raw[2*i+c],-1.,1.)));
                const auto pen=c?v.c.blue:v.c.accent;
                if(i!=left) m.connect(prev,pt,pen);
                if(right-left<v.r.width()/4) m.box(pt.x()-1.65,pt.y()-1.65,3.3,3.3,pen);
                prev=pt;
            }
        }
        return;
    }
    if(!compact && left>=0 && right>left && right<=qint64(raw.size()/2) && (right-left)<d.stride*v.r.width()) {
        Waveform detail;
        int count=int(right-left),stride=std::max(1,int(count/v.r.width()/2));
        for(int i=0;i<count;++i) {
            if(i%stride==0) detail.emplace_back();
            auto k=2*(left+i);detail.back().add(raw[k],raw[k+1]);
        }
        auto magnified=v;magnified.first=0;magnified.last=1;
        envelope(m,magnified,detail,v.c.accent,.82,false);return;
    }
    const Waveform *wave=&d.wave;
    for(auto &candidate:d.mip) if(candidate.size()*(v.last-v.first)>v.r.width()*1.8) wave=&candidate;else break;
    envelope(m,v,*wave,v.c.accent,compact?.64:.86,compact);
}
void vuFace(Mesh &m,const Context &v) {
    for(int c=0;c<2;c++) {
        QPointF center(v.x(.25+c*.5),v.y(.08));
        double radius=std::min(v.r.height()*.95,v.r.width()*.275);
        auto point=[&](double speed,double len){
            double angle=pi*(1.28+.44*speed);
            return center+QPointF(std::cos(angle)*radius*len,std::sin(angle)*radius*len);
        };
        for(int i=0;i<=60;++i) {
            double u=i/60.;auto color=i>45?v.c.red:v.c.axis;
            m.connect(point(u,.9),point(u,i%5?.95:1.),color,1);
        }
        double value=number(v.live->values,c?"vuR":"vuL",-180);
        double pointer=std::clamp((value+45)/36,0.,1.);
        m.connect(center,point(pointer,.95),v.c.yellow,1.8);
        m.box(center.x()-3,center.y()-3,6,6,v.c.axis);
    }
}
void populate(Mesh &m,const Context &v) {
    const auto &type=v.type;
    auto d=v.data;auto live=v.live;
    auto &c=v.c;
    if(measurement(type)) {
        bool decay=type=="testDecay";
        for(int pass=decay?1:0;pass>=0;--pass) {
            QPointF prev;
            double last=0;
            bool seen=false;
            for(const auto &q:v.points) {
                auto point=q.toMap();
                double u=decay?number(point,"time")/v.duration:v.ratio(number(point,"hz"));
                if(u<0 || u>1.000001)continue;
                double value=number(point,pass?"etc":v.ordinate);
                QPointF cur{v.x(u),v.dby(value)};
                if(seen && (type!="testPhase" || std::abs(value-last)<=180.))
                    m.connect(prev,cur,pass?alpha(c.yellow,.75):c.accent,pass?1.:1.45);
                seen=true;prev=cur;last=value;
            }
        }
        return;
    }
    if(type=="mini" || type=="wave") {waveTrace(m,v);return;}
    if(type=="eq") {frequencyCurve(m,v,v.app.filterShape(),c.accent,.32,1.55,true);return;}
    if(comparison(type) && v.diff) {
        if(type=="diffSpectrum") {frequencyCurve(m,v,v.diff->freqA,c.accent,.16,1.15);frequencyCurve(m,v,v.diff->freqB,c.yellow,.08,1.1);}
        else if(type=="diffWave") {envelope(m,v,v.diff->a,c.accent,.63,false);envelope(m,v,v.diff->b,c.yellow,.47,false);}
        else if(type=="diffNull") envelope(m,v,v.diff->delta,c.red,.86,false);
        return;
    }
    if(offline(type) && d) {
        if(type=="long") {
            frequencyCurve(m,v,d->left,c.accent,.19,1.2);
            frequencyCurve(m,v,d->right,c.yellow,.06,1.0);
        }
        if(type=="psd") frequencyCurve(m,v,d->psd,c.accent,.24,1.2);
        if(type=="chroma") histogram(m,v,d->chroma);
        if(type=="mfcc") histogram(m,v,d->mfcc,3);
        if(type=="stereoCorr")series(m,v,d->stereoCorr,c.accent,-1.,1.);
        if(type=="stereoWidth")series(m,v,d->stereoWidth,c.yellow,0.,100.,true);
        if(type=="phaseBins")histogram(m,v,d->phaseBins);
        if(type=="activity") {
            series(m,v,d->bass,c.accent,-72,0,true);
            series(m,v,d->midrange,c.yellow,-72,0);
            series(m,v,d->treble,c.green,-72,0);
        }
        if(type=="distribution") histogram(m,v,d->histogram,2);
        if(type=="bands") histogram(m,v,d->bands,1);
        if(type=="autocorr")series(m,v,d->autocorr,c.accent,-1,1);
        if(type=="crosscorr")series(m,v,d->crosscorr,c.green,-1,1);
        if(type=="cepstrum")series(m,v,d->cepstrum,c.accent,-1,1);
        if(type=="psrTimeline") {
            const auto hop=number(d->stats,"rmsHop",.1);
            const double step=hop/std::max(1.e-12,d->end-d->begin),origin=.1/std::max(1.e-12,d->end-d->begin);
            auto first=std::max(0,int(std::floor((v.first-origin)/step)));
            const auto end=std::min(int(d->psr.size()),int(std::ceil((v.last-origin)/step))+1);
            QPointF prev;
            bool have=false;
            const int stride=std::max(1,int((end-first)/std::max(1.,v.r.width()*2)));
            auto append=[&](int index) {
                const double f=(index*step+origin-v.first)/(v.last-v.first);
                QPointF p(v.x(std::clamp(f,0.,1.)),v.dby(d->psr[index]));
                if(have){m.strip(prev,p,v.dby(0.),alpha(c.accent,.25),alpha(c.accent,.015));m.connect(prev,p,c.accent,1.5);}
                prev=p;have=true;
            };
            for(int k=first;k<end;k+=stride) {
                int low=-1,high=-1;
                auto flush=[&] {
                    if(low<0)return;
                    append(std::min(low,high));if(low!=high)append(std::max(low,high));
                    low=high=-1;
                };
                for(int j=k;j<std::min(end,k+stride);++j) {
                    if(d->psr[j]<=-175){flush();have=false;continue;}
                    if(low<0 || d->psr[j]<d->psr[low])low=j;
                    if(high<0 || d->psr[j]>d->psr[high])high=j;
                }
                flush();
            }
        }
        if(type=="energy") {series(m,v,d->rms,c.accent,-72,0,true);series(m,v,d->peak,c.yellow,-72,0);}
        if(type=="loudnessTimeline") {series(m,v,d->moment,c.accent,-72,0,true);series(m,v,d->shortTerm,c.yellow,-72,0);}
        if(type=="pitchTrack") series(m,v,d->pitch,c.yellow,50,2000,false,true);
        if(type=="contour")series(m,v,d->centroid,c.accent,50,2000,false,true);
        if(type=="flux" && !d->flux.empty())series(m,v,d->flux,c.accent,0,std::max(.001f,*std::max_element(d->flux.begin(),d->flux.end())),true);
        return;
    }
    if(!live || !live->valid()) return;
    if(type=="spectrum") {
        auto overlay=integer(v.prefs,"overlay");
        if(flag(v.prefs,"hold",true))frequencyCurve(m,v,live->hold,alpha(c.yellow,.86),0,.87);
        frequencyCurve(m,v,live->spectrum,c.accent,.33,1.28);
        if(overlay) frequencyCurve(m,v,overlay==1?live->right:live->before,alpha(c.violet,.92),0,.95);
    } else if(type=="musicBars") musicBars(m,v);
    else if(type=="scope" || type=="tiny") oscilloscope(m,v);
    else if(type=="phase") phaseScope(m,v);
    else if(type=="vu") vuFace(m,v);
    else if(type=="surface" || type=="waterfall") waterfall(m,v);
    else if(type=="loudness") timeline(m,v);
    else if(type=="rta") histogram(m,v,live->octaves,1);
    else if(type=="freqhist") histogram(m,v,live->frequencies,1);
    else if(type=="ampHist") histogram(m,v,live->amplitude,2);
}
}

Plot::Plot(QQuickItem *parent):QQuickItem(parent) {
    setFlag(ItemHasContents,true);setClip(true);
    if(!studio) return;
    connect(studio,&Studio::metersChanged,this,[this] {
        if(!freeze && !offline(type) && !comparison(type) && !measurement(type) && type!="eq") repaint();
    });
    connect(studio,&Studio::prefsChanged,this,&Plot::invalidate);
    connect(studio,&Studio::reportChanged,this,[this]{if(offline(type)) invalidate();});
    connect(studio,&Studio::zoomChanged,this,[this]{if(type=="wave")repaint();});
    connect(studio,&Studio::detailChanged,this,[this]{if(type=="heat")invalidate();});
    connect(studio,&Studio::dspChanged,this,[this]{if(type=="eq")repaint();});
    connect(studio,&Studio::measurementChanged,this,[this]{if(measurement(type))invalidate();});
    connect(studio,&Studio::compareChanged,this,&Plot::invalidate);
    connect(studio,&Studio::currentChanged,this,&Plot::invalidate);
}
void Plot::geometryChange(const QRectF &now,const QRectF &old) {QQuickItem::geometryChange(now,old);if(now.size()!=old.size())invalidate();}
void Plot::invalidate(){++rev;emit viewChanged();repaint();}
void Plot::repaint() {
    bool a=hasData();
    if(available!=a) {available=a;++rev;emit availableChanged();}
    if(isVisible()) update();
}
LivePtr Plot::source() const {return freeze?still:(studio?studio->liveData():LivePtr{});}
bool Plot::hasData() const {
    if(!studio || studio->blind()) return false;
    if(type=="eq") return true;
    if(type=="phaseBins" || type=="stereoCorr" || type=="stereoWidth") {
        const auto &d=studio->offlineData();
        return d && (type=="phaseBins"?!d->phaseBins.empty():d->stereoCorr.size()>1);
    }
    if(scalePlot(type))return studio->offlineData() && studio->offlineData()->scales;
    if(measurement(type)) return !readings(type,*studio).isEmpty();
    if(offline(type)) return bool(studio->offlineData());
    if(comparison(type)) return bool(studio->diffData());
    auto p=source();return p && p->valid();
}
void Plot::setKind(const QString &v){if(type==v)return;type=v;emit kindChanged();invalidate();}
void Plot::setBegin(double v){v=std::clamp(v,0.,.9999999999);if(start==v)return;start=v;invalidate();}
void Plot::setEnd(double v){v=std::clamp(v,0.,1.);if(finish==v)return;finish=v;invalidate();}
void Plot::setGain(double v){v=std::clamp(v,.2,128.);if(zoom==v)return;zoom=v;invalidate();}
void Plot::setFrozen(bool v){
    if(freeze==v)return;
    if(v && studio && studio->liveData()) still=studio->liveData();else still.reset();
    freeze=v;emit frozenChanged();invalidate();
}
QRectF Plot::area() const {
    if(mini(type)) return boundingRect();
    if(type=="phase" || type=="vu")return boundingRect().adjusted(11,10,-11,-9);
    if(type=="surface" || type=="waterfall")return boundingRect().adjusted(10,5,-10,-10);
    int left=type=="wave" || type=="scope"?29:type=="mfcc" || type=="chroma"?14:43;
    return QRectF(left,11,std::max(2.,width()-left-16),std::max(2.,height()-36));
}
double Plot::frequencyAt(double y) const {
    if(!studio)return 0.;
    Context v(*studio,*this,source());
    return v.fy(std::clamp(1.-(y-v.r.top())/v.r.height(),0.,1.));
}
double Plot::frequencyY(double hz) const {
    if(!studio)return 0.;
    Context v(*studio,*this,source());
    return v.y(std::clamp(v.ratio(std::clamp(hz,v.low,v.high)),0.,1.));
}
Map Plot::cursor(double px,double py) const {
    if(!studio || !hasData())return {};
    Context v(*studio,*this,source());
    double u=std::clamp((px-v.r.left())/v.r.width(),0.,1.),z=std::clamp(1.-(py-v.r.top())/v.r.height(),0.,1.);
    double f=v.first+u*(v.last-v.first);
    Map result{{"u",f},{"time",v.time(u)}};
    QString label;
    if(measurement(type)) {
        bool decay=type=="testDecay";
        double target=decay?v.time(u):v.freq(u);
        QString k=decay?"time":"hz";
        auto it=std::lower_bound(v.points.cbegin(),v.points.cend(),target,[&](const QVariant &p,double x){return number(p.toMap(),k)<x;});
        if(it==v.points.cend() || (it!=v.points.cbegin() && number(it->toMap(),k)-target>target-number((it-1)->toMap(),k)))--it;
        auto p=it->toMap();
        label=QString("%1 %2   %3 %4").arg(number(p,k)*(decay?1000:1),0,'f',2).arg(decay?"ms":"Hz")
             .arg(number(p,v.ordinate),0,'f',3).arg(v.unit);
        if(decay)label+=QString("   ETC %1 dB").arg(number(p,"etc"),0,'f',2);
    } else if(dbPlot(type)) {
        double hz=v.freq(f);
        double mag=v.dbBottom+z*(v.dbTop-v.dbBottom);
        auto sample=[&](const Samples &vec) {
            if(vec.empty()) return mag;
            auto index=std::clamp(qRound((vec.size()-1)*(type=="eq"?f:2*hz/v.hz)),0,int(vec.size())-1);
            return double(vec[index]);
        };
        if(type=="spectrum" && v.live)mag=sample(v.live->spectrum);
        else if(type=="long" && v.data)mag=sample(v.data->spectrum);
        else if(type=="psd" && v.data)mag=sample(v.data->psd);
        else if(type=="eq")mag=sample(v.app.filterShape());
        else if(type=="diffSpectrum" && v.diff)mag=sample(v.diff->freqA);
        result["frequency"]=hz;result["db"]=mag;
        label=QString("%1 Hz   %2   %3 dB").arg(hz,0,'f',1).arg(noteLabel(hz)).arg(mag,0,'f',2);
    } else if(type=="phaseBins" && v.data && !v.data->phaseBins.empty()) {
        const int i=std::clamp(int(u*v.data->phaseBins.size()),0,int(v.data->phaseBins.size())-1);
        result["degree"]=i*5-177.5;result["percent"]=v.data->phaseBins[i];
        label=QString("%1° … %2°    %3 %").arg(i*5-180).arg(i*5-175).arg(v.data->phaseBins[i],0,'f',3);
    } else if((type=="stereoCorr" || type=="stereoWidth" || type=="activity") && v.data) {
        const auto &d=*v.data;
        const double step=number(d.stats,type=="activity"?"activityHop":"rmsHop",.1);
        const int i=int(std::max(0.,(v.time(u)-d.begin)/step));
        label=timeText(v.time(u),true);
        if(type=="activity" && i<int(d.bass.size())) {
            label+=QString("    20–150 Hz  %1    150–4k  %2    4k–20k  %3 dBFS").arg(d.bass[i],0,'f',2).arg(d.midrange[i],0,'f',2).arg(d.treble[i],0,'f',2);
        } else if(type!="activity" && i<int(d.stereoCorr.size())) {
            label+=QString("    L/R  %1     W  %2 %").arg(d.stereoCorr[i],0,'f',4).arg(d.stereoWidth[i],0,'f',2);
        }
    } else if(scalePlot(type) || type=="mel" || type=="multi" || type=="diffHeat") {
        const auto &sheet=type=="diffHeat"?v.diff->heat:type=="multi"?v.data->multi:type=="mel"?v.data->mel:type=="cqt"?v.data->scales->cqt:v.data->scales->morlet;
        int column=std::clamp(int(f*sheet.width()),0,sheet.width()-1);
        int row=std::clamp(qRound((1.-z)*(sheet.height()-1)),0,sheet.height()-1);
        double hz=v.fy(1.-double(row)/(sheet.height()-1.));
        double mag=scalePlot(type)?reinterpret_cast<const quint16*>(sheet.constScanLine(row))[column]*144./65535.-144.:
            sheet.constScanLine(row)[column]*144./255.-144.;
        result["hz"]=hz;result["db"]=mag;
        label=QString("%1  %2 Hz  %3  %4 dB").arg(timeText(v.time(u),true)).arg(hz,0,'f',1).arg(noteLabel(hz)).arg(mag,0,'f',1);
    } else if(type=="psrTimeline" && v.data) {
        const auto &data=*v.data;
        const double hop=number(data.stats,"rmsHop",.1);
        const auto k=int(std::floor((v.time(u)-data.begin-.1)/hop+1.e-7));
        label=timeText(v.time(u),true)+"   PSR ";
        if(k>=0 && k<int(data.psr.size()) && data.psr[k]>-175.) {
            label+=QString::number(data.psr[k],'f',2)+" dB";
            result["psr"]=data.psr[k];
        } else label+="—";
    } else if(type=="heat" || type=="wave") {
        auto s=studio->inspect(v.time(u),type=="heat"?v.fy(z):-1,bool(v.detail));
        result.insert(s);
        label=timeText(v.time(u),true);
        if(type!="wave") label+=QString("   %1 Hz").arg(v.fy(z),0,'f',1);
        if(s.contains("db")) label+=QString("   %1 dB").arg(number(s,"db"),0,'f',1);
        if(type=="wave") {
            label+="   #"+QString::number(s.value("sample").toLongLong());
            if(s.contains("l")) label+=QString("   L %1   R %2").arg(number(s,"l"),0,'f',5).arg(number(s,"r"),0,'f',5);
        }
    } else if((type=="spectrogram" || type=="loudness") && v.live && !v.live->history.empty()) {
        const auto &history=v.live->history;
        const double age=(f-1.)*v.duration,stamp=history.back().seconds+age;
        result["time"]=age;
        label=QString("%1 s").arg(age,0,'f',3);
        if(stamp>=history.front().seconds-.04) {
            auto it=std::upper_bound(history.cbegin(),history.cend(),stamp,[](double t,const HistoryPoint &p){return t<p.seconds;});
            if(it!=history.cbegin())--it;
            if(type=="spectrogram" && !it->bands.empty()) {
                auto hz=v.fy(z);
                double bin=std::clamp(std::log1p(hz/40.)/std::log1p(v.hz/80.),0.,1.)*(it->bands.size()-1);
                auto l=int(bin),r=std::min(int(it->bands.size())-1,l+1);
                double value=it->bands[l]+(it->bands[r]-it->bands[l])*(bin-l);
                result["frequency"]=hz;result["db"]=value;
                label+=QString("   %1 Hz   %2 dB").arg(hz,0,'f',1).arg(value,0,'f',1);
            } else if(type=="loudness") {
                auto value=[](double x){return x>-175.?QString::number(x,'f',1):QString("—");};
                label+=QString("   M %1   S %2 LUFS").arg(value(it->moment),value(it->shortTerm));
                result["rms"]=it->rms;result["momentary"]=it->moment;result["shortTerm"]=it->shortTerm;
            }
        }
    }
    else if(type=="scope")label=QString("%1 ms   %2 FS").arg(u*v.duration,0,'f',2).arg(2*z-1,0,'f',3);
    else if(type=="rta" && v.live && !v.live->octaves.empty()) {
        int k=std::min(int(v.live->octaves.size())-1,int(v.live->octaves.size()*u));
        label=QString("%1 Hz   %2 dB").arg(v.live->centers[k],0,'f',1).arg(v.live->octaves[k],0,'f',2);
    } else if(timePlot(type)) label=timeText(v.time(u),true);
    result["label"]=label;return result;
}
QSGNode *Plot::updatePaintNode(QSGNode *old,UpdatePaintNodeData *) {
    if(!studio || !window() || width()<6 || height()<6 || area().width()<3 || area().height()<3) {delete old;return nullptr;}
    auto *root=static_cast<Layers*>(old);
    const bool created=!root;
    if(!root)root=new Layers();
    Context v(*studio,*this,source());
    double dpr=window()->effectiveDevicePixelRatio();
    bool dirty=created || rev!=root->revision || root->size!=size() || root->dpr!=dpr;
    bool ready=hasData();
    if(dirty || root->available!=ready) {
        root->revision=rev;root->size=size();root->dpr=dpr;root->available=ready;
        root->surface(root->grid,window(),drawGrid(v,size(),dpr),boundingRect(),false);
        if(!heatPlot(type) || !ready) root->surface(root->raster,window(),{},v.r,true);
    }
    const bool heat=ready && heatPlot(type);
    const bool live=type=="spectrogram";
    const auto *sheet=heat && !live?staticSheet(v):nullptr;
    auto *rhi=window()->rhi();
    const bool shader=heat && rhi && rhi->isTextureFormatSupported(QRhiTexture::R16)
                       && (live?v.live && !v.live->history.empty():sheet && !sheet->isNull());
    if(shader) {
        if(root->raster)root->surface(root->raster,window(),{},v.r,true);
        if(!root->heat) {root->heat=new HeatLayer;root->prependChildNode(root->heat);}
        root->heat->update({v.r,v.cropStart,v.cropEnd,v.duration,v.low,v.high,v.dbBottom,v.dbTop,v.lg,type=="similarity",v.cropTop,v.cropBottom},
                           colors(v),live?v.live.get():nullptr,sheet);
    } else {
        if(root->heat) {root->removeChildNode(root->heat);delete root->heat;root->heat=nullptr;}
        if(heat && (dirty || !root->raster || live))
            root->surface(root->raster,window(),colorMap(v),v.r,true);
    }
    if(ready && !heat) {
        Mesh m{int(width())};populate(m,v);m.commit(*root);
    } else if(root->mesh) {root->removeChildNode(root->mesh);delete root->mesh;root->mesh=nullptr;}
    return root;
}
}

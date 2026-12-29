#include "RecordArt.h"
#include <QPainter>
#include <QPainterPath>
#include <QRandomGenerator>
#include <algorithm>
#include <cmath>

namespace audio {
namespace {
QImage landscape() {
    // Original fallback sleeve. Use the same light source for the halo, the
    // reflection on the water and the warm edges of the mountains.
    QImage art(1024,1024,QImage::Format_ARGB32_Premultiplied);
    QPainter p(&art);p.setRenderHint(QPainter::Antialiasing);
    QLinearGradient sky(0,0,0,1024);
    sky.setColorAt(0,QColor("#092134"));sky.setColorAt(.29,QColor("#287083"));
    sky.setColorAt(.50,QColor("#acd2c8"));sky.setColorAt(.62,QColor("#ebac7a"));
    sky.setColorAt(.71,QColor("#5a94a4"));sky.setColorAt(1,QColor("#062038"));
    p.fillRect(art.rect(),sky);
    QRandomGenerator random(9471);
    auto rand=[&](){return random.generateDouble();};
    p.setPen(Qt::NoPen);
    for(int k=0;k<470;++k) {
        const double r=rand()*1.8;
        p.setBrush(QColor(241,246,236,40+int(rand()*148)));
        p.drawEllipse(QPointF(rand()*1024,rand()*446),r,r);
    }
    const QPointF sun(625,378);
    QRadialGradient glow(sun,420);
    glow.setColorAt(0,QColor(255,172,111,200));glow.setColorAt(1,QColor(255,169,100,0));
    p.setBrush(glow);p.drawEllipse(sun,420,420);
    QLinearGradient solar(0,204,0,550);solar.setColorAt(0,QColor("#ffefd0"));solar.setColorAt(1,QColor("#f18e62"));
    p.setBrush(solar);p.drawEllipse(sun,170,170);
    for(int i=1;i<=5;++i){
        p.setBrush(Qt::NoBrush);p.setPen(QPen(QColor(255,241,203,100-i*15),1.6));
        p.drawEllipse(sun,170+i*14.,170+i*14.);
    }
    auto ridge=[&](double base,double slope,const char *color,double h,double phase) {
        QPainterPath edge;
        double jitter=0;
        for(int x=0;x<=1024;x+=2) {
            jitter=.91*jitter+rand()*5-2.5;
            const double y=base+slope*(x-512)+h*(.6*std::sin(.009*x+phase)+.23*std::sin(.022*x+phase)
                +.09*std::sin(.043*x+phase)) + jitter;
            if(x==0)edge.moveTo(x,y);else edge.lineTo(x,y);
        }
        edge.lineTo(1024,1024);edge.lineTo(0,1024);edge.closeSubpath();
        p.fillPath(edge,QColor(color));
    };
    ridge(485,.035,"#879c9c",62,3.8);
    ridge(540,.21,"#587c86",52,.7);
    ridge(585,-.25,"#336375",40,4.6);
    ridge(646,.22,"#19465a",51,1.3);
    QLinearGradient sea(0,667,0,1024);
    sea.setColorAt(0,QColor("#b5c3ba"));sea.setColorAt(.26,QColor("#629898"));sea.setColorAt(1,QColor("#0c273d"));
    p.fillRect(0,667,1024,357,sea);
    for(int k=0;k<2600;++k) {
        double y=667.+rand()*357.,x=rand()*1024.;
        bool reflection=std::abs(x-sun.x())<rand()*(100+(y-667)*.49);
        p.fillRect(QRectF(x,y,rand()*(reflection?70:42),.7+rand()*1.9),
            reflection?QColor(255,201,146,40+int(rand()*130)):QColor(10,45,68,16+int(rand()*55)));
    }
    ridge(806,.41,"#0e3547",33,2.7);ridge(838,-.44,"#102d40",32,1.8);
    ridge(948,.52,"#071c2a",41,.2);
    p.end();
    for(int y=0;y<art.height();++y) {
        auto row=reinterpret_cast<QRgb*>(art.scanLine(y));
        for(int x=0;x<art.width();++x) {
            const int v=int(random.bounded(14))-7;
            auto shift=[&](int n){return std::clamp(n+v,0,255);};
            row[x]=qRgb(shift(qRed(row[x])),shift(qGreen(row[x])),shift(qBlue(row[x])));
        }
    }
    return art;
}

QImage atmosphere(const QImage &cover) {
    // A small low-pass color field, sampled from the actual artwork. Bound the
    // brightness in QML so even a white album remains legible under the lyrics.
    const auto sample=cover.scaled(9,9,Qt::IgnoreAspectRatio,Qt::SmoothTransformation);
    QImage out(112,72,QImage::Format_RGB32);
    for(int y=0;y<out.height();++y)for(int x=0;x<out.width();++x) {
        const auto tx=x*.076,ty=y*.116;
        double r=0,g=0,b=0,w=0;
        for(int j=0;j<9;++j)for(int i=0;i<9;++i) {
            const auto c=sample.pixelColor(i,j);
            const double k=std::exp(-.235*((i-tx)*(i-tx)+(j-ty)*(j-ty)))*c.alphaF();
            r+=k*c.red();g+=k*c.green();b+=k*c.blue();w+=k;
        }
        if(w<.001){out.setPixel(x,y,qRgb(41,63,79));continue;}
        double luma=(.22*r+.68*g+.1*b)/w;
        auto vivid=[&](double c){return std::clamp(qRound((luma+1.55*(c/w-luma))*.89+12.),0,255);};
        out.setPixel(x,y,qRgb(vivid(r),vivid(g),vivid(b)));
    }
    return out;
}
}
QImage playerArt(const QImage &cover,int size,const QString &style) {
    auto picture=cover;
    if(picture.width()<=1 || picture.height()<=1) {
        static const QImage artwork=landscape();
        picture=artwork;
    }
    if(style=="ambient")return atmosphere(picture);
    QImage out(size,size,QImage::Format_ARGB32_Premultiplied);out.fill(Qt::transparent);
    QPainter p(&out);p.setRenderHints(QPainter::Antialiasing|QPainter::SmoothPixmapTransform);
    const QRectF target(1,1,size-2,size-2);
    const auto side=std::min(picture.width(),picture.height());
    const QRectF crop(.5*(picture.width()-side),.5*(picture.height()-side),side,side);
    QPainterPath mask;
    if(style=="round")mask.addEllipse(target);
    else mask.addRoundedRect(target,size*.038,size*.038);
    p.setClipPath(mask);
    p.fillRect(target,QColor("#12212b"));p.drawImage(target,picture,crop);
    p.setClipping(false);p.setPen(QPen(QColor(255,255,255,44),std::max(1.,size*.0025)));
    p.drawPath(mask);
    return out;
}
QImage vinylFace(int size) {
    QImage out(size,size,QImage::Format_ARGB32_Premultiplied);out.fill(Qt::transparent);
    QPainter p(&out);p.setRenderHint(QPainter::Antialiasing);
    p.translate(size*.5,size*.5);p.scale(size/1000.,size/1000.);
    p.setPen(Qt::NoPen);
    QRadialGradient edge(0,0,499);
    edge.setColorAt(0,QColor("#11131a"));edge.setColorAt(.972,QColor("#101219"));
    edge.setColorAt(.982,QColor("#080a0d"));edge.setColorAt(.986,QColor("#3a4046"));
    edge.setColorAt(.991,QColor("#15191c"));edge.setColorAt(1,QColor("#05080a"));
    p.setBrush(edge);p.drawEllipse(QPointF(0,0),499.,499.);
    p.setBrush(Qt::NoBrush);
    for(int r=341;r<487;r+=3) {
        const int brightness=21+int(14.*std::sin(.27*r));
        p.setPen(QPen(QColor(188,201,214,brightness),1.3));p.drawEllipse(QPointF(0,0),r,r);
    }
    for(double r:{348.,383.,419.,455.,480.}) {
        p.setPen(QPen(QColor(0,0,0,174),3.));p.drawEllipse(QPointF(0,0),r,r);
    }
    QConicalGradient gleam(0,0,14);
    for(int i=0;i<=180;++i) {
        const double t=double(i)/180.;
        const double a=std::pow(std::abs(std::cos((t-.302)*6.283185)),29.);
        const double b=std::pow(std::abs(std::cos((t-.057)*6.283185)),17.);
        gleam.setColorAt(t,QColor(216,231,247,int(5+51*a+21*b)));
    }
    p.setPen(Qt::NoPen);p.setBrush(gleam);p.drawEllipse(QPointF(0,0),496.,496.);
    p.setBrush(QColor("#080b0f"));p.setPen(QPen(QColor(255,255,255,32),1.8));
    p.drawEllipse(QPointF(0,0),343.,343.);
    return out;
}
}

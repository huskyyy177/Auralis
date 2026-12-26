#pragma once
#include "Monitor.h"
#include <QSGGeometryNode>
namespace audio {
struct HeatStyle {
    QRectF rect;
    double first=0,last=1,duration=8,low=20,high=20000,bottom=-108,top=0;
    bool log=true,similarity=false;
    double cropTop=0,cropBottom=1;
};
class HeatLayer final: public QSGGeometryNode {
public:
    HeatLayer();
    void update(const HeatStyle &style,const std::array<QRgb,256> &colors,
                const LiveData *live,const QImage *image);
};
}

#pragma once
#include "Studio.h"
#include <QQuickItem>
#include <QQuickImageProvider>
#include <QCache>
#include <QMutex>

namespace audio {
class Icons final: public QQuickImageProvider {
public:
    Icons():QQuickImageProvider(QQuickImageProvider::Image){}
    QImage requestImage(const QString &id,QSize *size,const QSize &requested) override;
};
class Covers final: public QQuickImageProvider {
    struct Preview { QImage image; int bound; };
    QCache<QString,Preview> decoded{48*1024}; // KiB, in addition to the Qt texture cache
    QMutex mutex;
public:
    Covers():QQuickImageProvider(QQuickImageProvider::Image, QQuickImageProvider::ForceAsynchronousImageLoading){}
    QImage requestImage(const QString &id,QSize *size,const QSize &requested) override;
};
class Plot:public QQuickItem {
    Q_OBJECT
    Q_PROPERTY(QString kind READ kind WRITE setKind NOTIFY kindChanged)
    Q_PROPERTY(double begin READ begin WRITE setBegin NOTIFY viewChanged)
    Q_PROPERTY(double end READ end WRITE setEnd NOTIFY viewChanged)
    Q_PROPERTY(double gain READ gain WRITE setGain NOTIFY viewChanged)
    Q_PROPERTY(bool focusBand READ focusBand WRITE setFocusBand NOTIFY viewChanged)
    Q_PROPERTY(bool frozen READ frozen WRITE setFrozen NOTIFY frozenChanged)
    Q_PROPERTY(QRectF area READ area NOTIFY viewChanged)
    Q_PROPERTY(bool hasData READ hasData NOTIFY availableChanged)
public:
    explicit Plot(QQuickItem *parent=nullptr);
    static Studio *studio;
    QString kind() const {return type;}
    void setKind(const QString &v);
    double begin() const {return start;}
    double end() const {return finish;}
    double gain() const {return zoom;}
    bool frozen() const {return freeze;}
    bool focusBand() const {return band;}
    void setFocusBand(bool value){if(band!=value){band=value;invalidate();}}
    Q_INVOKABLE double frequencyAt(double y) const;
    Q_INVOKABLE double frequencyY(double hz) const;
    void setBegin(double v);
    void setEnd(double v);
    void setGain(double v);
    void setFrozen(bool v);
    QRectF area() const;
    bool hasData() const;
    Q_INVOKABLE QVariantMap cursor(double x,double y) const;
    Q_INVOKABLE void repaint();
    Q_INVOKABLE int stageMeter() const {return hasData()?studio->stageMeter(source()):0;}
signals:
    void kindChanged();
    void viewChanged();
    void frozenChanged();
    void availableChanged();
protected:
    QSGNode *updatePaintNode(QSGNode *,UpdatePaintNodeData *) override;
    void geometryChange(const QRectF &,const QRectF &) override;
private:
    QString type="spectrum";
    double start=0,finish=1,zoom=1;
    bool freeze=false,available=false,band=false;
    LivePtr still;
    quint64 rev=0;
    LivePtr source() const;
    void invalidate();
};
}

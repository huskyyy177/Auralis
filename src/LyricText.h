#pragma once
#include <QQuickPaintedItem>
#include <QTextLayout>

namespace audio {
// One text layout per visible enhanced LRC line. The foreground advances
// through the shaped glyphs, including proportional fonts and wrapped words.
class LyricText : public QQuickPaintedItem {
    Q_OBJECT
    Q_PROPERTY(QVariantMap cue READ cue WRITE setCue NOTIFY cueChanged)
    Q_PROPERTY(QFont font READ font WRITE setFont NOTIFY fontChanged)
    Q_PROPERTY(bool centered READ centered WRITE setCentered NOTIFY centeredChanged)
    Q_PROPERTY(QColor ink READ ink WRITE setInk NOTIFY inkChanged)
    Q_PROPERTY(QColor outline READ outline WRITE setOutline NOTIFY outlineChanged)
    Q_PROPERTY(QColor sung READ sung WRITE setSung NOTIFY sungChanged)
    Q_PROPERTY(double seconds READ seconds WRITE setSeconds NOTIFY secondsChanged)
public:
    explicit LyricText(QQuickItem *parent=nullptr);
    void paint(QPainter *painter) override;
    QVariantMap cue() const {return m_cue;}
    bool centered() const {return m_center;}
    QFont font() const {return m_layout.font();}
    QColor ink() const {return m_ink;}
    QColor outline() const {return m_outline;}
    void setOutline(QColor color) {if(color!=m_outline){m_outline=color;update();emit outlineChanged();}}
    QColor sung() const {return m_sung;}
    double seconds() const {return m_seconds;}
    void setCue(const QVariantMap &value);
    void setFont(const QFont &v);
    void setCentered(bool v);
    void setInk(QColor v);
    void setSung(QColor v);
    void setSeconds(double v);
signals:
    void cueChanged();
    void centeredChanged();
    void fontChanged();
    void inkChanged();
    void sungChanged();
    void outlineChanged();
    void secondsChanged();
private:
    struct Word {double at,to;int start,end;};
    bool m_center=false;
    double m_seconds=-1;
    QVariantMap m_cue;
    QVector<Word> words;
    QTextLayout m_layout;
    QColor m_outline=Qt::transparent;
    QColor m_sung=Qt::white,m_ink=Qt::gray;
    void shape();
};
}

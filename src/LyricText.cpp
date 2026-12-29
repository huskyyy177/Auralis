#include "LyricText.h"
#include "Audio.h"
#include <QPainter>

namespace audio {
LyricText::LyricText(QQuickItem *parent):QQuickPaintedItem(parent) {
    m_layout.setCacheEnabled(true);
    connect(this,&QQuickItem::widthChanged,this,&LyricText::shape);
}
void LyricText::setCue(const Map &value) {
    if(m_cue==value)return;
    m_cue=value;
    m_layout.setText(str(value,"text"));
    words.clear();
    auto tokens=value.value("words").toList();
    int start=0;
    for(int i=0;i<tokens.size();++i) {
        const auto token=tokens.at(i).toMap();
        const int end=start+int(str(token,"text").size());
        const auto at=number(token,"time");
        const auto boundary=i+1<tokens.size()?number(tokens.at(i+1).toMap(),"time"):number(value,"end",number(token,"end",at+.55));
        const auto to=std::min(boundary,number(token,"end",boundary));
        words.append({at,std::max(to,at),start,end});
        start=end;
    }
    shape();emit cueChanged();
}
void LyricText::setFont(const QFont &v) {
    if(v==font())return;
    m_layout.setFont(v);shape();emit fontChanged();
}
void LyricText::setCentered(bool v) {
    if(v==m_center)return;
    m_center=v;shape();emit centeredChanged();
}
void LyricText::setInk(QColor v) {if(v!=m_ink){m_ink=v;update();emit inkChanged();}}
void LyricText::setSung(QColor v) {if(v!=m_sung){m_sung=v;update();emit sungChanged();}}
void LyricText::setSeconds(double v) {
    if(v==m_seconds)return;
    m_seconds=v;emit secondsChanged();
    if(!words.isEmpty())update();
}
void LyricText::shape() {
    QTextOption options;
    options.setWrapMode(QTextOption::WrapAtWordBoundaryOrAnywhere);
    options.setAlignment(m_center?Qt::AlignHCenter:Qt::AlignLeft);
    m_layout.setTextOption(options);
    m_layout.beginLayout();
    double y=1.;
    if(width()>5.)for(;;) {
        auto row=m_layout.createLine();
        if(!row.isValid())break;
        row.setLineWidth(width()-4.);
        row.setPosition(QPointF(2,y));
        y+=std::ceil(row.height()*1.08);
    }
    m_layout.endLayout();
    setImplicitHeight(std::ceil(y+1));update();
}
void LyricText::paint(QPainter *p) {
    p->setRenderHint(QPainter::TextAntialiasing);
    if(m_outline.alpha()>0) {
        p->setPen(m_outline);
        for(int dy=-1;dy<=1;++dy)for(int dx=-1;dx<=1;++dx)if(dx || dy)m_layout.draw(p,{double(dx),double(dy)});
    }
    p->setPen(m_ink);
    m_layout.draw(p,{});
    if(m_seconds<0 || words.isEmpty() || m_seconds<words.front().at)return;
    auto it=std::upper_bound(words.cbegin(),words.cend(),m_seconds,[](double at,const Word &w){return at<w.at;});
    const auto &word=*(it-1);
    const double progress=std::clamp((m_seconds-word.at)/std::max(.001,word.to-word.at),0.,1.);
    double distance=0;
    auto span=[&](QTextLine row) {
        const auto a=std::clamp(word.start,row.textStart(),row.textStart()+row.textLength());
        const auto b=std::clamp(word.end,row.textStart(),row.textStart()+row.textLength());
        return std::abs(row.cursorToX(b)-row.cursorToX(a));
    };
    for(int i=0;i<m_layout.lineCount();++i)distance+=span(m_layout.lineAt(i));
    distance*=progress;
    p->setPen(m_sung);
    for(int i=0;i<m_layout.lineCount();++i) {
        const auto row=m_layout.lineAt(i);
        const int first=row.textStart(),last=first+row.textLength();
        if(first>=word.end)break;
        if(last<=word.start) {row.draw(p,{});continue;}
        double width=span(row),done=std::min(distance,width);
        distance-=done;
        const double left=row.cursorToX(first),right=row.cursorToX(last);
        const auto start=row.cursorToX(std::max(first,word.start));
        const auto x=start+(right>=left?done:-done);
        p->save();p->setClipRect(QRectF(std::min(x,left)-1,row.y(),std::abs(x-left)+1,row.height()+1));
        row.draw(p,{});p->restore();
    }
}
}

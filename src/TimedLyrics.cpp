#include "Audio.h"

namespace audio {
namespace {
// Absolute clock and second/millisecond timings used in local lyric files.
double timestamp(QStringView value) {
    if(value.isEmpty() || value.size()>48)return -1.;
    auto s=value.trimmed();
    double scale=1.;
    if(s.endsWith(u"ms")){s.chop(2);scale=.001;}
    else if(s.endsWith(u's'))s.chop(1);
    auto fields=s.split(u':');
    if(fields.size()>3)return -1.;
    double result=0;
    for(const auto part:fields) {
        bool ok=false;
        const double v=part.toDouble(&ok);
        if(!ok || !std::isfinite(v) || v<0 || v>864000)return -1.;
        result=result*60.+v;
    }
    return result*scale;
}
struct Sentence {
    double start=-1,end=-1;
    QString text,translation;
    List words;
    bool timed=false;
    void append(QString value,double at,double to,bool secondary,int &budget) {
        if(value.isEmpty())return;
        if(secondary){translation+=value;return;}
        if(at>=0) {
            if(start<0.)start=at;
            timed=true;
        }
        if(budget>0) {
            at=std::max({0.,start,at,words.isEmpty()?0.:number(words.last().toMap(),"time")});
            Map token{{"time",at},{"text",value}};
            if(to>at)token["end"]=to;
            if(!words.isEmpty() && number(words.last().toMap(),"time")==at) {
                token["text"]=str(words.last().toMap(),"text")+value;
                if(!token.contains("end") && words.last().toMap().contains("end"))token["end"]=words.last().toMap().value("end");
                words.last()=token;
            } else {words.append(token);--budget;}
        } else timed=false;
        text+=value;
    }
    Map finish(double begin,double duration) const {
        if(start<0 || (start<begin && end<=begin) || start>=begin+duration || text.trimmed().isEmpty())return {};
        const auto first=std::max(0.,start-begin);
        Map row{{"time",first},{"text",text}};
        if(end>start)row["end"]=std::min(duration,end-begin);
        if(!translation.trimmed().isEmpty())row["translation"]=translation.trimmed();
        if(timed && !words.isEmpty()) {
            List parts;
            for(const auto &value:words) {
                auto p=value.toMap();
                p["time"]=std::max(first,number(p,"time")-begin);
                if(p.contains("end"))p["end"]=std::min(duration,number(p,"end")-begin);
                parts.append(p);
            }
            row["words"]=parts;
        }
        return row;
    }
};
struct Segment {double at=-1,to=-1;bool secondary=false;};
List xmlLyrics(const QString &source,double begin,double duration) {
    QXmlStreamReader xml(source);
    xml.setEntityExpansionLimit(512);
    List out;int level=0,para=0,budget=160000;
    Sentence row;
    std::vector<Segment> context;
    bool root=false;
    while(!xml.atEnd()) {
        auto type=xml.readNext();
        if(type==QXmlStreamReader::DTD || type==QXmlStreamReader::EntityReference)return {};
        if(type==QXmlStreamReader::StartElement) {
            if(++level>48)return {};
            if(level==1)root=xml.name()==u"tt";
            if(!root)return {};
            const auto attributes=xml.attributes();
            const auto at=timestamp(attributes.value("begin")),to=timestamp(attributes.value("end"));
            double end=to;
            if(to<0 && at>=0) {
                auto delta=timestamp(attributes.value("dur"));
                if(delta>0.)end=at+delta;
            }
            if(xml.name()==u"p") {
                if(para)return {};
                row={};row.start=at;row.end=end;para=level;
                context.push_back({});
            } else if(para) {
                auto item=context.back();
                if(at>=0.){item.at=at;item.to=end;}
                for(const auto &attr:attributes)
                    if(attr.name()==u"role" && (attr.value()==u"x-translation" || attr.value()==u"translation" ||
                        attr.value()==u"x-roman" || attr.value()==u"x-romanization"))item.secondary=true;
                if(xml.name()==u"br")row.append("\n",-1,-1,item.secondary,budget);
                context.push_back(item);
            }
        } else if(type==QXmlStreamReader::Characters && para) {
            const auto value=xml.text();
            if(xml.isWhitespace() && (value.contains(u'\n') || value.contains(u'\r') || value.contains(u'\t')))continue;
            const auto &item=context.back();
            row.append(value.toString(),item.at,item.to,item.secondary,budget);
        } else if(type==QXmlStreamReader::EndElement) {
            if(para) {
                context.pop_back();
                if(level==para) {
                    const auto cue=row.finish(begin,duration);
                    if(!cue.isEmpty())out.append(cue);
                    para=0;
                    if(out.size()>=40000)break;
                }
            }
            --level;
        }
    }
    return xml.hasError()?List{}:out;
}
List wordLyrics(const QString &source,double begin,double duration) {
    // Plain-text YRC. Line and word starts are absolute milliseconds.
    static const QRegularExpression header(R"(^\[(\d{1,10}),(\d{1,9})\])");
    static const QRegularExpression mark(R"(\((\d{1,10}),(\d{1,9}),-?\d{1,8}\))");
    List out;
    int budget=160000;
    for(auto line:QStringView(source).split(u'\n')) {
        auto m=header.matchView(line.trimmed());
        if(!m.hasMatch())continue;
        Sentence row;
        row.start=m.captured(1).toDouble()*.001;
        row.end=row.start+m.captured(2).toDouble()*.001;
        auto body=line.trimmed().sliced(m.capturedEnd());
        auto tokens=mark.globalMatchView(body);
        if(!tokens.hasNext())row.append(body.toString(),-1,-1,false,budget);
        else if(tokens.peekNext().capturedStart()>0)
            row.append(body.left(tokens.peekNext().capturedStart()).toString(),-1,-1,false,budget);
        while(tokens.hasNext()) {
            const auto p=tokens.next();
            const auto at=p.captured(1).toDouble()*.001;
            const auto stop=tokens.hasNext()?tokens.peekNext().capturedStart():body.size();
            row.append(body.mid(p.capturedEnd(),stop-p.capturedEnd()).toString(),at,at+p.captured(2).toDouble()*.001,false,budget);
        }
        auto cue=row.finish(begin,duration);
        if(!cue.isEmpty())out.append(cue);
        if(out.size()>=40000)break;
    }
    return out;
}
}
List structuredLyrics(const QString &source,double begin,double duration,bool &recognized) {
    static const QRegularExpression tt(R"(<(?:[\w.-]+:)?tt(?:\s|>))");
    static const QRegularExpression yrc(R"((?:^|\n)\s*\[\d{1,10},\d{1,9}\]\s*\(\d{1,10},\d{1,9},-?\d{1,8}\))");
    const auto head=QStringView(source).trimmed();
    const bool xml=head.startsWith(u'<') && tt.matchView(head.left(4096)).hasMatch();
    recognized=xml || yrc.matchView(head).hasMatch();
    if(!recognized)return {};
    auto cues=xml?xmlLyrics(source,begin,duration):wordLyrics(source,begin,duration);
    std::stable_sort(cues.begin(),cues.end(),[](const auto &a,const auto &b){return number(a.toMap(),"time")<number(b.toMap(),"time");});
    List lines;
    for(const auto &value:cues) {
        auto row=value.toMap();
        if(!lines.isEmpty()) {
            auto last=lines.last().toMap();
            const auto t=number(row,"time");
            if(t-number(last,"time")<.0005) {
                if(str(row,"text")!=str(last,"text") && str(last,"translation").size()<4096) {
                    const auto prev=str(last,"translation");
                    last["translation"]=prev.isEmpty()?str(row,"text"):prev+"\n"+str(row,"text");
                    lines.last()=last;
                }
                continue;
            }
            last["end"]=std::min(t,number(last,"end",t));
            lines.last()=last;
        }
        lines.append(row);
    }
    return lines;
}
}

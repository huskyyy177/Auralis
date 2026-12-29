#pragma once
#include "Audio.h"

namespace audio {
// A deliberately small bilingual query grammar. Parsed constraints are
// returned with the results so the user can see what has been applied.
struct DiagnosticFilter {
    double from,to,low=-1.,high=-1.,threshold=0.;
    QString relation,unit,issue;
    bool timed=false,band=false;
    static double time(const QString &spec) {
        double seconds=0.;
        for(auto part:spec.split(':'))seconds=seconds*60.+part.toDouble();
        return seconds;
    }
    DiagnosticFilter(const QString &query,double start,double end,int rate):from(start),to(end) {
        static const QRegularExpression bandRange(
            R"((\d+(?:\.\d+)?)\s*(khz|hz|千赫兹?|赫兹?)?\s*(?:-|–|~|～|至|到|to)\s*(\d+(?:\.\d+)?)\s*(khz|hz|千赫兹?|赫兹?))");
        static const QRegularExpression timeRange(
            R"(((?:\d{1,4}:){0,2}\d{1,6}(?:\.\d+)?)\s*(?:秒|seconds?|secs?|s)?\s*(?:-|–|~|～|到|至|to)\s*((?:\d{1,4}:){0,2}\d{1,6}(?:\.\d+)?)\s*(秒|seconds?|secs?|s)?)");
        static const QRegularExpression compare(
            R"((>=|<=|≤|≥|>|<|高于|超过|大于|低于|小于|至少|不低于|不超过|不高于|at least|at most|above|below|over\b|under\b|greater than|less than)\s*([+-]?\d+(?:\.\d+)?)\s*(dbfs|dbtp|db|lufs|hz|%|秒|seconds?|secs?|s\b|帧|frames?|半音|st\b)?)");
        auto text=query;
        text.replace(QChar(0x2212),'-').replace(QChar(0xff1e),'>').replace(QChar(0xff1c),'<').replace(QChar(0xff1a),':');
        auto b=bandRange.match(text);
        if(b.hasMatch()) {
            auto factor=[](const QString &u){return u.startsWith('k') || u.startsWith(QChar(0x5343))?1000.:1.;};
            low=b.captured(1).toDouble()*factor(b.captured(2).isEmpty()?b.captured(4):b.captured(2));
            high=b.captured(3).toDouble()*factor(b.captured(4));
            if(low>=high || low<0 || high>rate*.5)issue="frequencyRange";
            band=true;
            text.replace(b.capturedStart(),b.capturedLength()," ");
        }
        auto t=timeRange.match(text);
        if(t.hasMatch() && (t.captured(1).contains(':') || t.captured(2).contains(':') || !t.captured(3).isEmpty())) {
            timed=true;
            from=std::max(start,time(t.captured(1)));to=std::min(end,time(t.captured(2)));
            if(to<=from)issue="timeRange";
            text.replace(t.capturedStart(),t.capturedLength()," ");
        }
        auto m=compare.match(text);
        if(!m.hasMatch())return;
        const auto op=m.captured(1);
        threshold=m.captured(2).toDouble();unit=m.captured(3);
        if(QStringList{"<=","≤","不高于","不超过","at most"}.contains(op))relation="<=";
        else if(QStringList{">=","≥","不低于","至少","at least"}.contains(op))relation=">=";
        else if(QStringList{"<","低于","小于","below","under","less than"}.contains(op))relation="<";
        else relation=">";
        if(unit=="秒" || unit.startsWith("sec"))unit="s";
        if(unit=="帧" || unit=="frame")unit="frames";
        if(unit=="半音")unit="st";
    }
    bool meets(double v) const {
        return relation.isEmpty() || (relation==">"?v>threshold:relation=="<"?v<threshold:relation==">="?v>=threshold:v<=threshold);
    }
    bool accepts(double a,double b) const {return a<to && b>from;}
    bool compatible(const QString &u) const {
        return unit.isEmpty() || u.toLower()==unit || (unit=="db" && u.startsWith("dB"));
    }
    Map describe() const {
        Map out;
        if(timed){out["from"]=from;out["to"]=to;}
        if(band){out["lowHz"]=low;out["highHz"]=high;}
        if(!relation.isEmpty()){out["operator"]=relation;out["value"]=threshold;out["unit"]=unit;}
        if(!issue.isEmpty())out["issue"]=issue;
        return out;
    }
};
}

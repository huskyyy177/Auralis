#include "Studio.h"
#include "DiagnosticFilter.h"

namespace audio {
namespace {
struct Finding {
    const char *code,*zh,*en,*unit,*view;
    int severity;
};
constexpr Finding definitions[]={
    {"fullScale","满幅采样","Full scale","frames","heat",2},
    {"silence","静音区间","Silence","s","energy",1},
    {"negative","左右负相关","Negative L/R correlation","ρ","stereoCorr",2},
    {"noise","低电平宽带噪声候选","Low-level broadband noise candidate","dBFS","multi",1},
    {"bass","低频瞬态","Bass transient","dBFS","activity",0},
    {"treble","高频突增","Treble rise","dBFS","activity",0},
    {"pitch","基频变化候选","Pitch change candidate","st","pitchTrack",0},
    {"rms","强电平片段","Loud passage","dBFS","energy",0},
    {"width","声场宽度变化","Width change","pp","stereoWidth",0},
    {"psr","低短时峰响比","Low short-term PSR","dB","psrTimeline",1},
    {"voice","模型基频片段","Model pitch segment","Hz","pitchTrack",0},
    {"notes","模型音符事件","Model note event","Hz","multi",0},
    {"speech","转录时间段","Transcription segment","s","multi",0},
    {"bassPeak","低频强段","Strong bass","dBFS","activity",0},
    {"treblePeak","高频强段","Strong treble","dBFS","activity",0},
    {"midPeak","中频强段","Strong midrange","dBFS","activity",0},
    {"band","频段峰值估计","Band peak estimate","dBFS","multi",0},
    {"level","均方根电平","RMS level","dBFS","energy",0},
    {"samplePeak","采样峰值","Sample peak","dBFS","energy",0},
    {"moment","瞬时响度","Momentary loudness","LUFS","energy",0},
    {"fundamental","基频估计","Estimated pitch","Hz","pitchTrack",0},
    {"stereoWidth","立体声宽度","Stereo width","%","stereoWidth",0},
    {"corr","声道相关系数","L/R correlation","ρ","stereoCorr",0},
    {"dc","声道直流偏移","Channel DC offset","% FS","heat",1},
    {"balance","声道电平差","Channel imbalance","dB","energy",1},
    {"truePeak","样本间峰值超限","True peak above full scale","dBTP","energy",2}
};
const Finding &definition(const QString &code) {
    for(const auto &item:definitions)if(code==item.code)return item;
    return definitions[0];
}
Map finding(const Analysis &a,const QString &code,double from,double to,double value,double at=-1) {
    const auto &item=definition(code);
    from=std::clamp(from,a.begin,a.end);to=std::clamp(to,from,a.end);
    at=at<0?.5*(from+to):std::clamp(at,from,to);
    Map row{{"kind",code},{"zh",item.zh},{"en",item.en},{"unit",item.unit},{"view",item.view},{"severity",item.severity},
        {"from",from},{"to",to},{"time",at},{"value",value},{"source","DSP"}};
    if(code=="dc" || code=="balance") {
        row["scope"]="whole";row.remove("time");return row;
    }
    const int j=int((at-a.begin)/number(a.stats,"rmsHop",.1));
    const int k=int((at-a.begin)/number(a.stats,"activityHop",.1));
    if(j>=0 && j<int(a.rms.size())) {
        row["rmsDbfs"]=a.rms[j];row["peakDbfs"]=a.peak[j];
        if(a.pitch[j]>0.)row["pitchHz"]=a.pitch[j];
        if(j<int(a.stereoCorr.size())) {row["correlation"]=a.stereoCorr[j];row["width"]=a.stereoWidth[j];}
    }
    if(k>=0 && k<int(a.bass.size())) {
        row["bassDbfs"]=a.bass[k];row["midDbfs"]=a.midrange[k];row["trebleDbfs"]=a.treble[k];
        row["flatness"]=a.flatnessHistory[k];
    }
    return row;
}
// A centered FFT can put one attack into two neighbouring buckets. Count
// it once at the strongest bucket. Suppress broadband clicks in the bass
// detector by requiring low-band energy within 6 dB of the other bands.
template<typename Sink>
void forRises(const Analysis &a,bool high,Sink emitRise) {
    const auto &levels=high?a.treble:a.bass;
    int first=-1,strongest=-1;
    auto finish=[&] {
        if(first>=1)emitRise(strongest,double(levels[strongest])-std::max(-90.f,levels[first-1]));
        first=-1;
    };
    for(int i=1;i<int(levels.size());++i) {
        const double level=levels[i];
        if(level<-58. || level-std::max(-90.f,levels[i-1])<=7.5 ||
           (!high && level<std::max(a.midrange[i],a.treble[i])-6.)) {
            finish();continue;
        }
        if(first<0)first=i;
        strongest=i;
    }
    finish();
}
void takeTop(List &target,List choices,int max,double spacing=0.) {
    std::stable_sort(choices.begin(),choices.end(),[](const auto &a,const auto &b){
        return number(a.toMap(),"priority")>number(b.toMap(),"priority");
    });
    std::vector<double> taken;
    for(const auto &choice:choices) {
        auto row=choice.toMap();
        const double time=number(row,"time");
        if(std::any_of(taken.begin(),taken.end(),[&](double other){return std::abs(time-other)<spacing;}))continue;
        taken.push_back(time);row.remove("priority");target.append(row);
        if(int(taken.size())>=max)break;
    }
}
}
void diagnose(Analysis &a) {
    const auto &s=a.stats;
    const auto hop=number(s,"rmsHop",.1),step=number(s,"activityHop",.1);
    auto &out=a.diagnostics;
    QMap<QString,List> candidates;
    Map available,retained;
    auto add=[&](QString code,double from,double to,double value,double priority,Map details={},double at=-1) {
        if(from>=a.end || to<=a.begin || to<=from || !std::isfinite(value))return;
        auto &list=candidates[code];
        available[code]=integer(available,code)+1;
        auto row=finding(a,code,from,to,value,at);
        row.insert(details);row["priority"]=priority;
        list.append(row);
        if(list.size()>256) {
            std::stable_sort(list.begin(),list.end(),[](const auto &x,const auto &y){return number(x.toMap(),"priority")>number(y.toMap(),"priority");});
            list=list.mid(0,128);
        }
    };
    for(const auto &v:a.clips) {
        const auto row=v.toMap();double n=number(row,"samples");
        add("fullScale",number(row,"from"),number(row,"to"),n,n,{{"consecutive",n>=3}});
    }
    for(const auto &v:a.silence) {
        const auto row=v.toMap();
        double begin=number(row,"from"),end=number(row,"to");
        add("silence",begin,end,end-begin,end-begin,{{"thresholdDbfs",number(a.options,"silentDb",-60)}});
    }
    if(flag(s,"dcWarning"))add("dc",a.begin,a.end,100.*std::max(std::abs(number(s,"dcL")),std::abs(number(s,"dcR"))),1);
    if(flag(s,"imbalance"))add("balance",a.begin,a.end,number(s,"balance"),1);
    if(number(s,"truePeak")>0)add("truePeak",number(s,"truePeakFrom",a.begin),number(s,"truePeakTo",a.end),number(s,"truePeak"),1.,{{"scope","meterBlock"}});
    if(s.contains("psr") && number(s,"psr")<6.) {
        auto end=number(s,"psrMinEnd");
        add("psr",end-3.,end,number(s,"psr"),1.);
    }
    int start=-1;
    double minimum=0,when=0;
    for(int i=0;i<=int(a.rms.size());++i) {
        const double t=a.begin+i*hop;
        if(i<int(a.stereoCorr.size()) && a.stereoCorr[i]<-.45 && a.rms[i]>-70) {
            if(start<0)start=i;
            if(a.stereoCorr[i]<minimum) {minimum=a.stereoCorr[i];when=t+.05;}
        } else if(start>=0) {
            add("negative",a.begin+start*hop,t,minimum,(i-start)*std::abs(minimum),{{"threshold",-.45}},when);
            start=-1;minimum=0;
        }
        if(i==int(a.rms.size()))break;
        if(a.rms[i]>-80 && (!i || a.rms[i]>=a.rms[i-1]) && (i+1==int(a.rms.size()) || a.rms[i]>a.rms[i+1]))
            add("rms",t,t+.1,a.rms[i],a.rms[i]);
        if(i && i<int(a.stereoWidth.size()) && a.rms[i]>-65 && a.rms[i-1]>-65) {
            const double change=a.stereoWidth[i]-a.stereoWidth[i-1];
            if(std::abs(change)>22.)add("width",t-hop,t+.1,change,std::abs(change),{},t+.05);
        }
        if(i && a.pitch[i]>45 && a.pitch[i-1]>45 && a.rms[i]>-55 && a.rms[i-1]>-55) {
            const auto delta=12.*std::log2(a.pitch[i]/a.pitch[i-1]);
            if(std::abs(delta)>3.)add("pitch",t-hop,t+.1,delta,std::abs(delta),{{"previousHz",a.pitch[i-1]}},t+.05);
        }
    }
    int noise=-1;
    for(int i=0;i<=int(a.bass.size());++i) {
        const double t=a.begin+i*step;
        const int j=int(i*step/hop);
        const bool quiet=j<int(a.rms.size()) && a.rms[j]<-36. && a.rms[j]>-92.;
        if(i<int(a.flatnessHistory.size()) && quiet && a.flatnessHistory[i]>.28) {
            if(noise<0)noise=i;
        } else if(noise>=0) {
            if((i-noise)*step>=.25) {
                const int mid=int(.5*(i+noise)*step/hop);
                if(mid<int(a.rms.size()))add("noise",a.begin+noise*step,t,a.rms[mid],(i-noise)*step,{{"minFlatness",.28}});
            }
            noise=-1;
        }
        if(i==int(a.bass.size()))break;
        if(a.midrange[i]>-58. && (!i || a.midrange[i]>=a.midrange[i-1]) &&
           (i+1==int(a.midrange.size()) || a.midrange[i]>a.midrange[i+1]))add("midPeak",t,t+step,a.midrange[i],a.midrange[i]);
        for(int band=0;band<2;++band) {
            const auto &values=band?a.treble:a.bass;
            double level=values[i];
            if(level< -58.)continue;
            bool peak=(!i || level>=values[i-1]) && (i+1==int(values.size()) || level>values[i+1]);
            if(peak)add(band?"treblePeak":"bassPeak",t,t+step,level,level);

        }
    }
    for(bool high:{false,true})forRises(a,high,[&](int i,double rise) {
        const auto level=(high?a.treble:a.bass)[i];
        const double t=a.begin+i*step;
        add(high?"treble":"bass",t,t+step,level,level+.35*rise,{{"riseDb",rise}});
    });
    for(const auto &def:definitions) {
        const auto before=out.size();
        takeTop(out,candidates.value(def.code),def.severity?128:64,def.severity?0.:.4);
        if(out.size()>before)retained[def.code]=out.size()-before;
    }
    a.stats["diagnosticCandidates"]=available;
    a.stats["diagnosticRetained"]=retained;
    std::stable_sort(out.begin(),out.end(),[](const auto &x,const auto &y){
        const auto a=x.toMap(),b=y.toMap();
        if(integer(a,"severity")!=integer(b,"severity"))return integer(a,"severity")>integer(b,"severity");
        return number(a,"from")<number(b,"from");
    });
    a.stats["findings"]=int(std::count_if(out.cbegin(),out.cend(),[](const QVariant &v){return integer(v.toMap(),"severity")>0;}));
}

Map diagnosticQuery(const Analysis &data,const QString &input,const Map &context) {
    const auto query=input.trimmed().toLower().left(512);
    const auto id=str(data.track,"id");
    const auto validContext=!id.isEmpty() && str(context,"id")==id;
    const auto contains=[&](const QString &pattern){return query.contains(QRegularExpression(pattern));};
    DiagnosticFilter filter(query,data.begin,data.end,data.rate);
    QStringList kinds;
    const bool overview=query.isEmpty() || contains("质量|诊断|问题|异常|quality|diagnos|issue|problem");
    const bool instruments=contains("乐器|伴奏|标签|风格|情绪|instrument|style|genre|tag|mood");
    const bool compare=contains("版本|混音差异|对比|version|compar|mix diff");
    if(contains("削波|满幅|爆音|clip|peak|过载|真峰|峰值"))kinds<<"fullScale"<<"truePeak";
    if(contains("声场|宽度|空间|立体声|stereo|width|spatial"))kinds<<"width"<<"balance"<<"negative";
    if(contains("相位|反相|相关|phase|polarity|correl"))kinds<<"negative";
    if(contains("噪声|噪音|底噪|noise|hiss"))kinds<<"noise";
    if(contains("静音|无声|空白|silence|silent|dropout|停顿"))kinds<<"silence";
    if(contains("鼓|低频|低音|bass|kick|drum|瞬态|transient"))kinds<<"bass"<<"bassPeak";
    if(contains("中频|中音|midrange|mid band"))kinds<<"midPeak";
    if(contains("高频|明亮|刺耳|treble|bright|sibil"))kinds<<"treble"<<"treblePeak";
    if(contains("频谱|频段|spectr"))kinds<<"bassPeak"<<"midPeak"<<"treblePeak";
    if(contains("动态|响度|最响|音量|rms|loud|dynamic|psr|lufs|电平"))kinds<<"rms"<<"psr";
    if(contains("音高|基频|人声|音符|旋律|唱|pitch|note|vocal|voice|melod"))kinds<<"pitch"<<"voice"<<"notes";
    if(contains("语音|说话|转录|speech|transcript"))kinds<<"speech";
    if(contains("直流|\\bdc\\b"))kinds<<"dc";
    kinds.removeDuplicates();
    const bool all=contains("全部|所有|\\ball\\b");
    const bool generic=all && kinds.isEmpty() && !filter.band && !instruments && !compare;
    const bool timed=filter.timed;
    bool limited=false;
    List rows;
    constexpr int resultLimit=2048;
    const auto append=[&](const Map &row) {
        if(rows.size()>=resultLimit){limited=true;return;}
        rows.append(row);
    };
    QString selector;
    const Samples *series=nullptr;
    const bool rises=contains("增幅|增强|突增|rise|increase");
    const bool constrained=!filter.relation.isEmpty();
    const double hop=number(data.stats,"rmsHop",.1),step=number(data.stats,"activityHop",.1);
    double interval=hop;
    Samples spectral;
    if(filter.band && filter.issue.isEmpty()) {
        // This is a locator on the cached ridge image, never an integrated
        // band RMS or a replacement for a measurement on re-decoded audio.
        const auto &image=data.multi;
        if(image.isNull())filter.issue="frequencyRange";
        else {
            auto row=[&](double hz){return std::clamp(qRound((image.height()-1)*(1.-std::log1p(hz/40.)/std::log1p(data.rate/80.))),0,image.height()-1);};
            const int top=row(filter.high),bottom=row(filter.low);
            spectral.assign(image.width(),-144.f);
            for(int y=top;y<=bottom;++y) {
                const auto *pixels=image.constScanLine(y);
                for(int x=0;x<image.width();++x)spectral[x]=std::max(spectral[x],pixels[x]*(144.f/255.f)-144.f);
            }
            series=&spectral;interval=(data.end-data.begin)/image.width();selector="band";
        }
    } else if(constrained) {
        if(contains("负相关|相关|correl")){selector="corr";series=&data.stereoCorr;}
        else if(kinds.contains("width")){selector="stereoWidth";series=&data.stereoWidth;}
        else if(kinds.contains("pitch") && filter.unit=="hz"){selector="fundamental";series=&data.pitch;}
        else if(contains("lufs|瞬时响度")){selector="moment";series=&data.moment;}
        else if(contains("采样峰|sample peak")){selector="samplePeak";series=&data.peak;}
        else if(kinds.contains("bass")){selector="bassPeak";series=&data.bass;interval=step;}
        else if(kinds.contains("midPeak")){selector="midPeak";series=&data.midrange;interval=step;}
        else if(kinds.contains("treble")){selector="treblePeak";series=&data.treble;interval=step;}
        else if((kinds.contains("rms") && !contains("psr")) || (kinds.isEmpty() && filter.unit=="dbfs")){selector="level";series=&data.rms;}
    }
    const bool enumerateRises=!series && (all || timed || rises) && (kinds.contains("bass") || kinds.contains("treble"));
    if(series && filter.issue.isEmpty()) {
        kinds={selector};
        if(!filter.compatible(rises?QString("dB"):QString(definition(selector).unit)))filter.issue="unit";
        if(series->empty())filter.issue="noSeries";
        if(filter.issue.isEmpty()) {
            int start=-1;
            double best=0.,when=0.,peakRise=0.;
            const bool minimum=filter.relation.startsWith('<');
            for(int i=0;i<=int(series->size());++i) {
                const auto at=data.begin+i*interval;
                const double val=i<int(series->size())?series->at(i):-180.;
                const double change=i && i<int(series->size())?val-std::max(-90.f,series->at(i-1)):0.;
                const double evidence=rises?change:val;
                const bool valid=selector=="fundamental"?val>0.:selector=="moment"?val>-175.:true;
                const bool pass=valid && i<int(series->size()) && filter.accepts(at,at+interval) &&
                    (rises?i>0 && change>0.:true) && (constrained?filter.meets(evidence):(rises?change>7.5:val>-58.));
                if(pass) {
                    if(start<0 || (minimum?evidence<best:evidence>best)) {
                        when=at+.5*interval;best=evidence;peakRise=change;
                    }
                    if(start<0)start=i;
                } else if(start>=0) {
                    const double a=std::max(filter.from,data.begin+start*interval),b=std::min(filter.to,at);
                    if(b>a) {
                        auto event=finding(data,selector,a,b,rises?series->at(std::clamp(int((when-data.begin)/interval),start,i-1)):best,when);
                        if(rises)event["riseDb"]=peakRise;
                        if(filter.band){event["lowHz"]=filter.low;event["highHz"]=filter.high;event["estimate"]=true;}
                        event["windows"]=i-start;
                        append(event);
                    }
                    start=-1;
                }
                if(limited)break;
            }
        }
    } else if(filter.issue.isEmpty()) {
        if(enumerateRises) {
            for(const auto &code:{QString("bass"),QString("treble")}) {
                if(!kinds.contains(code))continue;
                const auto &values=code=="bass"?data.bass:data.treble;
                forRises(data,code=="treble",[&](int i,double rise) {
                    const double t=data.begin+i*step;
                    if(limited || !filter.accepts(t,t+step))return;
                    auto row=finding(data,code,t,t+step,values[i]);
                    row["riseDb"]=rise;append(row);
                });
            }
        }
        auto candidates=data.diagnostics;
        if(validContext)for(const auto &v:context.value("events").toList()) {
            const auto item=v.toMap();
            const auto code=str(item,"kind");
            if(code!="speech" && code!="notes" && code!="voice")continue;
            const double from=number(item,"from"),to=number(item,"to");
            if(from>=data.end || to<=data.begin || to<=from)continue;
            auto row=finding(data,code,from,to,number(item,"value"));
            row["source"]=str(item,"source");
            if(item.contains("score"))row["modelScore"]=item.value("score");
            candidates.append(row);
        }
        const bool fullClips=(all || timed || constrained) && kinds.contains("fullScale");
        const bool fullSilence=(all || timed || constrained) && kinds.contains("silence");
        for(const auto &v:candidates) {
            const auto row=v.toMap();
            const auto kind=str(row,"kind");
            if((timed && str(row,"scope")=="whole") || !filter.accepts(number(row,"from"),number(row,"to")))continue;
            if(enumerateRises && (kind=="bass" || kind=="treble" || kind=="bassPeak" || kind=="treblePeak"))continue;
            if((fullClips && kind=="fullScale") || (fullSilence && kind=="silence"))continue;
            if((overview && integer(row,"severity")>0) || generic || kinds.contains(kind)) {
                if(filter.compatible(str(row,"unit")) && filter.meets(number(row,"value")))append(row);
            }
        }
        for(const bool clips:{true,false}) {
            if(clips?!fullClips:!fullSilence)continue;
            const auto &regions=clips?data.clips:data.silence;
            for(const auto &v:regions) {
                const auto region=v.toMap();
                const double a=number(region,"from"),b=number(region,"to"),val=clips?number(region,"samples"):b-a;
                if(!filter.accepts(a,b) || !filter.meets(val) || !filter.compatible(clips?"frames":"s"))continue;
                auto row=finding(data,clips?"fullScale":"silence",a,b,val);
                if(clips)row["consecutive"]=val>=3;
                else row["thresholdDbfs"]=number(data.options,"silentDb",-60.);
                append(row);
                if(limited)break;
            }
        }
    }
    if(!overview || timed)std::stable_sort(rows.begin(),rows.end(),[](const auto &a,const auto &b){return number(a.toMap(),"from")<number(b.toMap(),"from");});
    Map out{{"id",id},{"ticket",data.ticket},{"intents",kinds},{"known",overview || all || instruments || compare || filter.band || !kinds.isEmpty()},
        {"interpretation","Local keyword and range rules. Values are from event windows. Track-wide statistics have no local evidence. Optional model candidates are labeled separately."},
        {"query",query},{"events",rows},{"filters",filter.describe()},{"truncated",limited},{"limit",resultLimit},
        {"candidates",data.stats.value("diagnosticCandidates")},{"retained",data.stats.value("diagnosticRetained")},
        {"thresholds",Map{{"noiseMinFlatness",.28},{"noiseMinSeconds",.25},{"negativeCorrelation",-.45},{"riseDb",7.5},{"bassMaxDeficitDb",6.}}}};
    if(series){out["interval"]=interval;out["series"]=selector;}
    if(filter.band)out["bandMethod"]="Peak of the multiresolution display cells, approximate, 144/255 dB per step, capped at 0 dBFS, not integrated energy.";
    if(validContext) {
        if(context.contains("tags"))out["tags"]=context.value("tags");
        if(instruments && context.contains("instruments"))out["instruments"]=context.value("instruments");
        out["sources"]=context.value("sources");
    }
    if(compare)out["suggestedView"]="benchmark";
    else if(instruments)out["suggestedView"]="tags";
    else if(kinds.contains("speech"))out["suggestedView"]="speech";
    else if(kinds.contains("voice") || selector=="fundamental")out["suggestedView"]=contains("音符|note")?"notes":"voice";
    return out;
}
Map Studio::diagnoseAudio(const QString &query,const Map &context) const {
    if(blind() || !full || !full->valid() || id()!=str(full->track,"id"))return {};
    return diagnosticQuery(*full,query,context);
}
}

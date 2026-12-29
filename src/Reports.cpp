#include "Studio.h"
#include "Encoder.h"
#include "Acoustics.h"
#include <QtConcurrent>
#include <QPdfWriter>
#include <QTextDocument>
#include <QPageSize>
#include <QPainter>
#include <QSvgGenerator>

namespace audio {
namespace {
struct Field {const char *key,*cn,*en,*unit;int decimals;};
const Field fields[]={
    {"length","时长","Duration","s",4},{"frames","采样帧数","Sample frames","",0},{"rate","采样率","Sample rate","Hz",0},
    {"channels","测量声道","Measured channels","",0},{"lufs","综合响度","Integrated loudness","LUFS",2},
    {"maxShort","最大短时响度","Maximum short-term","LUFS",2},{"maxMoment","最大瞬时响度","Maximum momentary","LUFS",2},
    {"lra","响度范围","Loudness range","LU",2},{"truePeak","真峰值","True peak","dBTP",3},
    {"peak","采样峰值","Sample peak","dBFS",3},{"rms","有效值","RMS","dBFS",3},
    {"crest","峰均比","Crest factor","dB",2},{"plr","PLR · 真峰值与综合响度差","PLR · True peak minus integrated","dB",2},
    {"psr","PSR · 最小短时峰响比","PSR · Minimum (3 s)","dB",2},{"psrMax","PSR · 最大值","PSR · Maximum (3 s)","dB",2},
    {"psrMinEnd","最低 PSR 窗口终点","Minimum PSR window end","s",3},{"drMeter","DR Meter · 3 秒块","DR Meter · 3 s blocks","dB",2},
    {"rmsPercentileRange","RMS 百分位跨度 P95 − P10","RMS Percentile Range (P95 − P10)","dB",2},{"noiseFloor","非静音 RMS 第 5 百分位","Active RMS 5th percentile","dBFS",2},
    {"clips","满幅采样点","Full-scale samples","",0},{"longestClip","最长连续满幅","Longest full-scale run","frames",0},
    {"dcL","直流偏移 L","DC offset L","FS",7},{"dcR","直流偏移 R","DC offset R","FS",7},
    {"balance","声道平衡 R − L","Balance R − L","dB",2},{"correlation","左右声道相关系数","Channel correlation","",5},
    {"width","立体声宽度","Stereo width","%",1},{"delayMs","声道相关延迟","Inter-channel lag","ms",3},
    {"mid","中置信号","Mid RMS","dBFS",2},{"side","侧向信号","Side RMS","dBFS",2},
    {"leading","开头静音","Leading silence","s",4},{"trailing","结尾静音","Trailing silence","s",4},
    {"silentRegions","静音区间数","Silent regions","",0},{"decodeErrors","解码异常计数","Decode incidents","",0},
    {"quantBits","非零量化位估计","Non-zero bit estimate","bit",0},
    {"fft","FFT 点数","FFT size","",0},{"binHz","频率分辨率","Bin width","Hz",3},{"hopMs","时间步长","Hop","ms",3},
    {"centroid","频谱质心","Centroid","Hz",1},{"bandwidth","频谱带宽","Bandwidth","Hz",1},
    {"rolloff","85% 滚降频率","85% roll-off","Hz",1},{"roll95","95% 滚降频率","95% roll-off","Hz",1},
    {"flatness","频谱平坦度","Spectral flatness","",6},{"spectralFlux","频谱通量","Spectral flux","",5},
    {"highEdge","高频能量边界","Upper energy edge","Hz",0},{"bandDb","选定频带能量","Band RMS","dBFS",2},
    {"bandShare","选定频带占比","Energy in band","%",2},{"onsetsPerSec","起音密度","Onset density","/s",2},
    {"bpm","估计速度","Estimated tempo","BPM",2},{"key","估计调性","Estimated key","",-1},
    {"chordCount","和弦区段","Chord segments","",0}};
QString valueText(const Map &m,const Field &f) {
    if(!m.contains(f.key)) return "—";
    if(f.decimals<0) return str(m,f.key);
    auto x=number(m,f.key);if(x<=-179.999) return "—";
    return QString::number(x,'f',f.decimals);
}
QString csvField(QString t) {
    qsizetype first=0;
    while(first<t.size() && t[first].isSpace())++first;
    if(first<t.size() && QStringLiteral("=+-@").contains(t[first]))t.prepend('\'');
    return "\""+t.replace("\"","\"\"")+"\"";
}
QByteArray utfCsv(const QString &text) {return QByteArray("\xef\xbb\xbf")+text.toUtf8();}
QByteArray json(const QVariant &data) { return QJsonDocument::fromVariant(data).toJson(QJsonDocument::Indented); }
QString real(double v) {return QString::number(v,'g',11);}
// The raw tags, the source format and the analysis settings describe different things.
// Keep them separate, even when a mono file has been measured through a stereo path.
Map exportMetadata(Map track) {
    const bool embedded=!str(track,"lyrics").trimmed().isEmpty();
    track["embeddedLyrics"]=embedded;
    track["lyricSource"]=!str(track,"lyricName").isEmpty()?"imported":
        !str(track,"sidecar").isEmpty()?"sidecar":embedded?"embedded":"none";
    for(auto k:{"lyrics","lyricRev","lyricOffset","lyricName","sidecar","sidecarVersion","customArt","art","artVersion","artIndex","artRev",
                "markers","id","added","listened","lastPlay","rating","plays","containerTags"})track.remove(k);
    return track;
}
QString csvValue(const QVariant &v) {
    if(!v.isValid() || v.isNull())return {};
    if(v.typeId()==QMetaType::QString)return csvField(v.toString());
    if(v.typeId()==QMetaType::Bool)return v.toBool()?"true":"false";
    return v.toString();
}
bool writeCatalog(const QString &path,const QStringList &ids,const QMap<QString,Map> &records,
                  bool asJson,bool includeActivity,const JobPtr &job) {
    static const QStringList source{
        "title","artist","album","album_artist","disc","discTotal","track","trackTotal","date","originalDate",
        "genre","mood","language","composer","lyricist","arranger","conductor","performer","producer","remixer",
        "engineer","work","movement","movementNumber","subtitle","discTitle","grouping","publisher","copyright",
        "isrc","barcode","catalogNumber","mbTrack","mbAlbum","mbArtist","tagBpm","tagKey","comment",
        "format","container","codec","profile","compression","rate","dsdRate","bits","channels","layout","duration",
        "kbps","bytes","encoder","encodedBy","mpeg","channelMode","seekHeader","mpegFrames","tagFormat","tagBytes",
        "replaygain_track_gain","replaygain_track_peak","replaygain_album_gain","replaygain_album_peak",
        "pictures","lyricSource","embeddedLyrics","sacdArea","sacdTrack","path"
    };
    static const QStringList metrics{
        "lufs","truePeak","peak","rms","rmsPercentileRange","drMeter","lra","crest","plr","psr","psrMax","bpm",
        "key","clips","correlation","balance","rolloff","bandwidth","decodeErrors"
    };
    QSaveFile file(path);
    if(!file.open(QIODevice::WriteOnly))return false;
    QByteArray data;
    data.reserve(128*1024);
    if(asJson)data="{\"format\":\"Auralis metadata\",\"version\":1,\"tracks\":[\n";
    else {
        auto header=source;
        header<<"coverFormat"<<"coverWidth"<<"coverHeight"<<"coverBytes"<<"measuredRate"<<"measuredChannels";
        header.append(metrics);
        if(includeActivity)header<<"plays"<<"rating";
        data=utfCsv(header.join(',')+"\r\n");
    }
    const auto flush=[&] {
        if(file.write(data)!=data.size())return false;
        data.resize(0);
        return true;
    };
    int count=0;
    for(const auto &id:ids) {
        if(job->checkpoint())return false;
        const auto item=records.constFind(id);
        if(item==records.cend())return false;
        const auto track=exportMetadata(*item);
        if(asJson) {
            if(count)data+=",\n";
            data+=QJsonDocument::fromVariant(track).toJson(QJsonDocument::Compact);
        } else {
            QStringList row;
            row.reserve(source.size()+metrics.size()+8);
            for(const auto &k:source)row.append(csvValue(track.value(k)));
            const auto cover=track.value("artwork").toList().value(0).toMap();
            for(auto k:{"ext","width","height","bytes"})row.append(csvValue(cover.value(k)));
            const auto measured=track.value("metrics").toMap();
            row<<csvValue(measured.value("rate"))<<csvValue(measured.value("channels"));
            for(const auto &k:metrics)row.append(csvValue(measured.value(k)));
            if(includeActivity)row<<csvValue(item->value("plays"))<<csvValue(item->value("rating"));
            data+=row.join(',').toUtf8();
            data+="\r\n";
        }
        if(data.size()>=128*1024 && !flush())return false;
        job->percent=int(++count*100LL/ids.size());
    }
    if(asJson)data+="\n]}\n";
    return count>0 && !job->checkpoint() && flush() && file.commit();
}
QString selectionHtml(const List &entries,const QString &title,bool en) {
    auto t=[&](const char *zh,const char *english){return bi(en,zh,english);};
    QString html="<html><head><meta charset=\"utf-8\"><style>body{font-family:'Segoe UI','Microsoft YaHei UI',sans-serif;color:#182934;font-size:10pt;margin:24px}h1{color:#126971;font-size:18pt}h2{font-size:13pt;margin-top:18pt}td,th{padding:4px 6px;border-bottom:1px solid #d6dee4;text-align:left}table{border-collapse:collapse;width:100%}th{background:#deeff2;color:#145766}</style></head><body>";
    html+="<h1>Auralis &nbsp; "+title.toHtmlEscaped()+"</h1>";
    html+="<p>"+t("RPR 为非静音 100 ms 块的 RMS 百分位跨度。DR Meter 采用完整的 3 秒块。PSR 取最小值。","RPR is the RMS Percentile Range of active 100 ms blocks. DR Meter uses full 3 s blocks. PSR is the minimum.")+"</p>";
    html+="<table width=\"100%\" cellspacing=\"0\"><thead><tr><th>"+t("名称","Name")+"</th><th>"+t("时长","Length")+"</th><th>LUFS-I</th><th>dBTP</th><th>RMS</th><th>RPR</th><th>DR Meter</th><th>LRA</th><th>PLR</th><th>PSR</th><th>"+t("满幅","Clips")+"</th></tr></thead>";
    auto metric=[](const Map &m,const char *k){
        return !m.contains(k) || number(m,k)<=-179.99?QString("—"):QString::number(number(m,k),'f',2);
    };
    for(const auto &v:entries) {
        auto row=v.toMap(),m=row.value("metrics").toMap();
        if(m.isEmpty())continue;
        auto label=str(row,"label",displayName(row,en)).toHtmlEscaped();
        if(row.contains("from"))label+="<br><small>"+timeText(number(row,"from"),true)+" – "+timeText(number(row,"to"),true)+"</small>";
        html+="<tr><td>"+label+"</td><td>"+timeText(number(m,"length"),true)+"</td>";
        for(auto k:{"lufs","truePeak","rms","rmsPercentileRange","drMeter","lra","plr","psr"})html+="<td>"+metric(m,k)+"</td>";
        html+="<td>"+str(m,"clips")+"</td></tr>";
    }
    return html+"</table></body></html>";
}
QString summaryHtml(const Analysis &data,bool en) {
    auto t=[en](const char *c,const char *e){return bi(en,c,e);};
    const auto &s=data.stats;
    QString html="<html><head><meta charset=\"utf-8\"><style>body{font-family:'Segoe UI','Microsoft YaHei UI',sans-serif;color:#172833;font-size:10pt;margin:32px}h1{font-size:19pt;color:#126971}h2{font-size:13pt}p{color:#405665}table{border-collapse:collapse;width:100%}td,th{padding:4px 8px;border-bottom:1px solid #d4dee3;text-align:left}th{background:#e4f0f2;color:#1a606b}.n{font-family:Consolas;text-align:right}small{color:#61727c}</style></head><body>";
    html+="<h1>Auralis &nbsp; "+t("音频分析报告","Audio analysis report")+"</h1>";
    html+="<h2>"+displayName(data.track,en).toHtmlEscaped()+"</h2><p>"+str(data.track,"path").toHtmlEscaped()+"<br>"+
        timeText(data.begin,true)+" &nbsp;–&nbsp; "+timeText(data.end,true)+" · "+str(data.track,"codec").toHtmlEscaped()+" · "+
        QDateTime::currentDateTime().toString("yyyy-MM-dd HH:mm")+"</p>";
    html+="<table cellspacing=\"0\" cellpadding=\"3\" width=\"100%\"><tr><th>"+t("指标","Metric")+"</th><th>"+t("测量值","Value")+"</th><th>"+t("单位","Unit")+"</th></tr>";
    for(auto &f:fields) html+="<tr><td>"+t(f.cn,f.en)+"</td><td class=\"n\">"+valueText(s,f).toHtmlEscaped()+"</td><td>"+f.unit+"</td></tr>";
    html+="</table><h2>"+t("质量提示","Quality notes")+"</h2>";
    QStringList findings;
    if(number(s,"clips")>0) findings<<t("存在达到满幅的采样点，建议查看相邻波形。","Full-scale samples found. Inspect their waveform context.");
    if(flag(s,"dcWarning")) findings<<t("声道直流分量超过 0.1% FS。","DC component exceeds 0.1% FS.");
    if(flag(s,"phaseWarning")) findings<<t("左右声道显著负相关。","Strong negative correlation between channels.");
    if(flag(s,"imbalance")) findings<<t("左右声道 RMS 差值超过 3 dB。","Channel RMS difference exceeds 3 dB.");
    if(flag(s,"suspectLossy")) findings<<t("频谱特征提示可能存在有损来源。","Bandwidth suggests a possible lossy source.");
    if(flag(s,"suspectUpsample")) findings<<t("频谱特征提示可能存在升采样。","Bandwidth suggests possible upsampling.");
    if(number(s,"decodeErrors")) findings<<t("解码器报告异常。","Decoder reported an incident.");
    if(findings.isEmpty()) findings<<t("未触发所列警告。","No listed warning was triggered.");
    html+="<p>"+findings.join("<br>")+"</p><p>"+t("频带边界、调性、速度和位深均为估计，不足以证明文件来源。RMS 百分位跨度取非静音 100 ms 块的 P95 − P10。DR Meter 按声道计算，使用 3 秒块次高峰与最高 20% 的正弦校准 RMS。PSR 为同一 3 秒内真峰值减短时响度。窗口不足显示为 —。","Bandwidth, key, tempo and bit estimates cannot prove source history. RMS Percentile Range uses active 100 ms blocks. DR Meter compares the second highest 3 s sample peak with the top 20% sine-calibrated RMS by channel. PSR uses true peak and loudness in each 3 s window. Incomplete measurements show —.")+"</p>";
    if(!data.diagnostics.isEmpty()) {
        html+="<h2>"+t("诊断与事件","Findings and events")+"</h2><p>"+t("显示前 80 条线索。响度和低频值取事件附近的分析窗。","First 80 candidates. RMS and bass values refer to analysis windows near each event.")+"</p>";
        html+="<table><tr><th>"+t("特征","Feature")+"</th><th>"+t("起止时间","Time range")+"</th><th>"+t("读数","Value")+"</th><th>RMS dBFS</th><th>20–150 Hz dBFS</th></tr>";
        for(const auto &event:data.diagnostics.mid(0,80)) {
            const auto v=event.toMap();
            auto fixed=[&](const QString &key){return v.contains(key)?QString::number(number(v,key),'f',2):QString("—");};
            html+="<tr><td>"+str(v,en?"en":"zh").toHtmlEscaped()+"</td><td>"+timeText(number(v,"from"),true)+" – "+
                timeText(number(v,"to"),true)+"</td><td>"+fixed("value")+" "+str(v,"unit").toHtmlEscaped()+
                "</td><td>"+fixed("rmsDbfs")+"</td><td>"+fixed("bassDbfs")+"</td></tr>";
        }
        html+="</table>";
    }
    for(auto &events:{data.clips,data.silence}) if(!events.isEmpty()) {
        html+="<h2>"+(events.first().toMap().contains("samples")?t("满幅区间","Full-scale regions"):t("静音区间","Silent regions"))+"</h2><p>";
        for(const auto &event:events.mid(0,200)) {
            auto e=event.toMap();
            html+=timeText(number(e,"from"),true)+" – "+timeText(number(e,"to"),true)+"<br>";
        }
        if(events.size()>200) html+="…";
        html+="</p>";
    }
    return html+"</body></html>";
}
bool writePdf(const QString &path,const QString &html) {
    QSaveFile f(path);if(!f.open(QIODevice::WriteOnly)) return false;
    {
        QPdfWriter writer(&f);writer.setResolution(96);
        writer.setPageSize(QPageSize::A4);writer.setPageMargins(QMarginsF(14,15,14,16),QPageLayout::Millimeter);
        writer.setCreator("Auralis"); writer.setTitle("Audio analysis");
        QTextDocument doc;doc.setDefaultFont(QFont("Microsoft YaHei UI",9));
        doc.setHtml(html);doc.setPageSize(QSizeF(writer.width(),writer.height()));
        doc.print(&writer);
    }
    return f.size()>100 && f.commit();
}
bool spectrumSvg(const QString &path,const Samples &s,int rate) {
    if(s.empty()) return false;
    QSaveFile file(path); if(!file.open(QIODevice::WriteOnly)) return false;
    {
        QSvgGenerator gen;gen.setOutputDevice(&file); gen.setSize(QSize(1280,600));gen.setViewBox(QRect(0,0,1280,600));
        gen.setTitle("Auralis • Spectrum");
        QPainter p(&gen);p.fillRect(0,0,1280,600,QColor("#111820"));
        p.setFont(QFont("Consolas",12));p.setPen(QColor("#cdd5df"));p.drawText(60,32,"Auralis    /    FFT    ·    dBFS");
        auto x=[rate](double hz){return 70+1175*std::log(hz/20.)/std::log(rate/40.);};
        for(int i=0;i<=10;++i) {
            p.setPen(QColor("#283742"));p.drawLine(70,55+i*49,1245,55+i*49);
            p.setPen(QColor("#a8baca"));p.drawText(14,60+i*49,QString::number(-12*i));
        }
        for(int f:{20,50,100,200,500,1000,2000,5000,10000,20000}) if(f<rate*.5) {
            p.setPen(QColor("#283742"));p.drawLine(int(x(f)),55,int(x(f)),545);
            p.setPen(QColor("#a8baca"));p.drawText(int(x(f))-9,572,QString::number(f));
        }
        QPolygonF trace;
        for(int k=1;k<int(s.size());++k) {
            double f=.5*rate*k/(s.size()-1);
            if(f>=20) trace.append(QPointF(x(f),55-std::clamp(double(s[k]),-120.,0.)*490/120.));
        }
        p.setPen(QPen(QColor("#62c9d4"),1.5));p.drawPolyline(trace);
    }
    return file.commit();
}
}
void Studio::rememberReport() {
    if((!full && !selected) || blind())return;
    m_baseline.clear();
    auto save=[&](const Report &report,const char *key){
        if(!report)return;
        m_baseline[key]=Map{{"title",displayName(report->track,english())},{"path",str(report->track,"path")},
            {"options",report->options},{"metrics",report->stats}};
    };
    save(full,"analysis");save(selected,"selectionReport");
    m_baseline["date"]=QDateTime::currentDateTime().toString("yyyy-MM-dd HH:mm:ss");
    emit baselineChanged();scheduleSave();
}
List Studio::reportRows(bool selection) const {
    List rows;
    if(blind())return rows;
    const auto old=m_baseline.value(selection?"selectionReport":"analysis").toMap().value("metrics").toMap();
    const auto current=selection?region():report();
    for(const auto &f:fields) {
        if(!old.contains(f.key) && !current.contains(f.key)) continue;
        const auto before=valueText(old,f),now=valueText(current,f);
        QString delta="—";
        if(f.decimals>=0 && before!="—" && now!="—") {
            auto d=number(current,f.key)-number(old,f.key);
            delta=QString::number(d,'f',f.decimals);
            if(delta.toDouble()>0.)delta.prepend('+');
            else if(delta.toDouble()==0.)delta="0";
        }
        rows.append(Map{{"label",trText(f.cn,f.en)},{"unit",f.unit},{"saved",before},{"value",now},{"delta",delta}});
    }
    return rows;
}
void Studio::notifySaved(const QString &path,bool ok) {
    emit message((ok?trText("已保存","Saved"):trText("未能保存","Could not save"))+" · "+QDir::toNativeSeparators(asPath(path)));
}
void Studio::exportFile(const QString &url,const QString &type,const Map &opts) {
    QString path=asPath(url);
    if(path.isEmpty()) return;
    if(type=="cover" || type=="metadata") {
        auto t=m_library.entry(str(opts,"id"));
        if(!isFile(t)) {notifyError(trText("找不到所选曲目","The selected track is unavailable"));return;}
        auto ext=QFileInfo(path).suffix().toLower();
        if(type=="metadata") {
            if(ext.isEmpty())path+=".json";
            else if(ext!="json") {notifyError(trText("请使用 JSON 扩展名","Use the JSON extension"));return;}
            notifySaved(path,writeBytes(path,json(exportMetadata(t))));
            return;
        }
        t["artIndex"]=integer(opts,"index",integer(t,"artIndex"));
        if(opts.contains("file"))t["customArt"]=str(opts,"file");
        auto info=describePicture(t);
        auto expected=str(info,"ext");
        if(!QStringList{"jpg","png","bmp","webp","gif"}.contains(expected)) {
            notifyError(trText("没有可提取的封面","No supported artwork to extract"));return;
        }
        if(ext.isEmpty())path+="."+expected;
        else if(ext!=expected && !(ext=="jpeg" && expected=="jpg")) {
            notifyError(trText("请保留原图扩展名","Keep the original picture extension")+" · "+expected);return;
        }
        if(info.contains("file") && QFileInfo(path)==QFileInfo(str(info,"file"))) {
            notifyError(trText("请选择不同的目标文件","Choose a different destination"));return;
        }
        auto *future=new QFutureWatcher<bool>(this);
        connect(future,&QFutureWatcher<bool>::finished,this,[this,future,path]{
            notifySaved(path,future->result());future->deleteLater();
        });
        future->setFuture(QtConcurrent::run(&workers,[t,path]{
            auto bytes=pictureBytes(t);
            return !bytes.isEmpty() && writeBytes(path,bytes);
        }));
        return;
    }
    const auto audioCodec=str(opts,"codec","wav");
    auto suffix=Encoder::extension(audioCodec);
    QString ext=QFileInfo(path).suffix().toLower();
    if(type=="impulse" || type=="sweep") {
        const bool ir=type=="impulse";
        if(blind() || (ir && (!measuredImpulse || (opts.contains("ticket") && str(opts,"ticket")!=str(m_measurement,"ticket"))))) {
            notifyError(trText("请重新测量以生成脉冲响应","Measure again to generate an impulse response"));return;
        }
        if(ext.isEmpty())path+=".wav";
        else if(ext!="wav"){notifyError(trText("请选择 WAV 格式","Choose WAV format"));return;}
        if(isFile(m_current) && QFileInfo(path)==QFileInfo(str(m_current,"path"))){notifyError(trText("请另选导出文件","Choose a different destination"));return;}
        if(!beginJob("audio"))return;
        const int rate=ir?integer(m_measurement,"rate"):48000;
        auto job=task;
        auto *future=new QFutureWatcher<RenderResult>(this);
        connect(future,&QFutureWatcherBase::finished,this,[this,future,path,job]{
            auto result=future->result();future->deleteLater();
            if(!job->stop() && result.error.isEmpty()) {
                m_task["frames"]=result.frames;notifySaved(path,true);
            }
            finishJob(result.error);
        });
        future->setFuture(QtConcurrent::run(&workers,[ir,pcm=measuredImpulse,opts,rate,path,job]() -> RenderResult {
            try {
                auto rendered=ir?Samples{}:sweepSignal(opts);
                const auto &data=ir?*pcm:rendered;
                if(job->checkpoint())return {"Cancelled"};
                if(!floatWave(path,rate,ir?1:2,data))return {"Could not write float WAV"};
                return {{},qint64(data.size())/(ir?1:2)};
            } catch(const std::exception &e){return {QString::fromUtf8(e.what())};}
        }));
        return;
    }
    if(type=="alignedA" || type=="alignedB" || type=="residual") {
        if(blind() || !diff || !lastCompare.contains("comparedFrames") ||
           (opts.contains("ticket") && str(opts,"ticket")!=str(lastCompare,"ticket"))) {
            notifyError(trText("请先完成当前两路音频的对比","Compare the current A/B pair first"));return;
        }
        if(ext.isEmpty())path+=".wav";
        else if(ext!="wav"){notifyError(trText("请选择 WAV 格式","Choose WAV format"));return;}
        if(!beginJob("audio"))return;
        auto job=task;
        auto *future=new QFutureWatcher<RenderResult>(this);
        connect(future,&QFutureWatcherBase::finished,this,[this,future,path,job]{
            auto result=future->result();future->deleteLater();
            if(!job->stop() && result.error.isEmpty()) {
                m_task["frames"]=result.frames;notifySaved(path,true);
            }
            finishJob(result.error);
        });
        future->setFuture(QtConcurrent::run(&workers,[a=slotA,b=slotB,result=lastCompare,type,path,job]{
            return renderComparison(a,b,result,type,path,job);
        }));
        return;
    }
    if(type=="lyricDraft") {
        const auto body=str(opts,"body");
        if(blind() || ext!="lrc" || parseDraft(body).isEmpty()) {notifyError(trText("请检查歌词与 LRC 文件名","Check lyrics and LRC filename"));return;}
        notifySaved(path,writeBytes(path,body.toUtf8()));return;
    }
    if(ext.isEmpty()) {
        ext=type=="project"?"auralis":type=="audio"?suffix:type=="playlist"?"m3u8":type=="library" || type=="spectrum"?"csv":"json";
        path+="."+ext;
    }
    if(type=="audio"?(suffix.isEmpty() || ext!=suffix):
        !QStringList{"json","auralis","csv","html","htm","pdf","svg","m3u","m3u8"}.contains(ext)) {
        emit message(trText("请选择对应的文件扩展名","Choose a matching file extension"));return;
    }
    if(type=="audio") {
        bool range=flag(opts,"selection");
        if(range && m_to<=m_from) {emit message(trText("尚未选择时间范围","No time range selected"));return;}
        if(isFile(m_current) && QFileInfo(path)==QFileInfo(str(m_current,"path"))) {emit message(trText("请另选导出文件","Choose a different destination"));return;}
        if(!beginJob("audio")) return;
        auto job=task;auto cfg=m_dsp;
        if(!flag(opts,"dsp",true)) cfg["bypass"]=true;
        cfg["speed"]=number(m_prefs,"speed",1.);cfg["pitch"]=number(m_prefs,"pitch");
        cfg["audioCodec"]=audioCodec;cfg["audioKbps"]=integer(opts,"kbps",integer(m_prefs,"audioKbps",192));
        for(auto k:{"dsdPcmRate","dsdLowpass","dsdGain"})cfg[k]=m_prefs.value(k);
        cfg["resampler"]=integer(m_prefs,"resampler",1);cfg["cutoff"]=number(m_prefs,"cutoff",.955);
        auto future=new QFutureWatcher<RenderResult>(this);
        connect(future,&QFutureWatcher<RenderResult>::finished,this,[this,future,path,job]{
            auto result=future->result();future->deleteLater();
            if(!job->stop() && result.error.isEmpty()){m_task["frames"]=result.frames;notifySaved(path,true);}
            finishJob(result.error);
        });
        future->setFuture(QtConcurrent::run(&workers,[job,t=m_current,path,begin=range?m_from:0.,end=range?m_to:0.,
            cfg,rate=integer(opts,"rate",integer(m_prefs,"audioRate")),bits=integer(m_prefs,"audioBits",24),dither=flag(m_prefs,"dither")]{
            return renderAudio(t,path,begin,end,cfg,rate,bits,dither,job);
        }));return;
    }
    QByteArray payload;
    if(type=="project") {
        syncList();auto state=stateForSaving();state["application"]="Auralis";
        state["savedAt"]=QDateTime::currentDateTime().toString("yyyy-MM-dd HH:mm:ss");
        if(full) state["analysis"]=full->summary();
        if(selected) state["selectionReport"]=selected->summary();
        state["comparison"]=lastCompare;
        payload=json(state);
        if(payload.size()>=64*1024*1024) {
            notifyError(trText("工程超过 64 MiB，请减少预设或插件状态后保存","Project exceeds 64 MiB. Reduce presets or stored plugin states before saving."));return;
        }
    } else if(type=="layout") payload=json(Map{{"layouts",m_layouts},{"space",integer(m_prefs,"space")}});
    else if(type=="dsp") payload=json(Map{{"dsp",m_dsp}});
    else if(type=="playlist") {
        QString text="#EXTM3U\n";
        for(const auto &v:m_queue) {
            auto t=v.toMap();if(!isFile(t) && str(t,"type")!="stream") continue;
            if(integer(t,"sacdTrack"))text+=QString("#AURALIS-SACD:%1/%2\n").arg(integer(t,"sacdArea")).arg(integer(t,"sacdTrack"));
            text+="#EXTINF:"+QString::number(int(number(t,"duration")))+","+displayName(t,english()).replace('\n',' ')+"\n"+str(t,"path")+"\n";
        }
        payload=text.toUtf8();
    } else if(type=="markers" || type=="group" || type=="batch") {
        List entries;
        if(type=="markers") entries=markers();
        else if(type=="batch")entries=opts.value("batchSnapshot").toMap().value("entries").toList();
        else for(auto &uid:m_library.visibleIds()) entries.append(m_library.entry(uid));
        entries.removeIf([](const QVariant &v){return !v.toMap().value("metrics").toMap().contains("frames");});
        if(type=="batch" && ext=="json") {notifySaved(path,writeBytes(path,json(opts.value("batchSnapshot"))));return;}
        if(entries.isEmpty()){emit message(trText("没有可导出的测量结果","No measured results to export"));return;}
        QString title=type=="markers"?displayName(m_current,english())+trText(" · 区域测量"," · Marked regions"):trText("多文件分析报告","Track comparison");
        if(ext=="pdf"){notifySaved(path,writePdf(path,selectionHtml(entries,title,english())));return;}
        if(ext=="html" || ext=="htm")payload=selectionHtml(entries,title,english()).toUtf8();
        else if(ext=="csv") {
            QString text="name,from_s,to_s";
            for(auto &f:fields)text+=","+QString::fromLatin1(f.key);
            text+="\r\n";
            for(const auto &v:entries) {
                auto item=v.toMap();auto m=item["metrics"].toMap();
                text+=csvField(str(item,"label",displayName(item,english())))+","+real(number(m,"begin"))+","+real(number(m,"end"));
                for(auto &f:fields)text+=","+(f.decimals<0?csvField(valueText(m,f)):valueText(m,f));
                text+="\r\n";
            }
            payload=utfCsv(text);
        } else payload=json(Map{{"title",title},{"entries",entries}});
    } else if(type=="library") {
        if(ext!="csv" && ext!="json"){notifyError(trText("请选择 CSV 或 JSON 文件","Use a CSV or JSON file"));return;}
        // An empty explicit selection must never silently expand to the whole library.
        const auto ids=opts.contains("ids")?opts.value("ids").toStringList():m_library.visibleIds();
        if(ids.isEmpty()){notifyError(trText("没有可导出的曲目","No tracks to export"));return;}
        if(!beginJob("metadataExport"))return;
        auto job=task;
        auto *future=new QFutureWatcher<bool>(this);
        connect(future,&QFutureWatcher<bool>::finished,this,[this,future,job,path] {
            const bool saved=future->result();
            if(!job->stop() && saved)notifySaved(path,true);
            future->deleteLater();
            finishJob(saved?QString():trText("无法写入媒体库数据","Cannot write library data"));
        });
        future->setFuture(QtConcurrent::run(&workers,[path,ids,records=m_library.snapshot(),asJson=ext=="json",
                                                       activity=flag(opts,"activity"),job] {
            return writeCatalog(path,ids,records,asJson,activity,job);
        }));
        return;
    } else if(type=="compare") payload=json(Map{{"A",slotA},{"B",slotB},{"result",lastCompare},{"trials",trialLog},{"p",binomialTail(correct,trials)},{"statistics",abxStatistics(correct,trials)}});
    else if(type=="benchmark" && !m_benchmark.isEmpty() && !blind()) {
        if(opts.contains("ticket") && str(opts,"ticket")!=str(m_benchmark,"ticket")) {notifyError(trText("请重新选择当前报告","Use the current report"));return;}
        if(ext=="csv") {
            QStringList keys=QString("rank title id codec inputRate eligible reason duration coverage alignment clockEvidence trendPpm driftLowPpm driftHighPpm offsetSamples residual nullDepth nmr weightedLsd maxNmr worstTime").split(' ');
#ifndef AURALIS_LITE
            keys<<"basicOdg"<<"advancedOdg";
#endif
            const auto reference=m_benchmark.value("reference").toMap();
            QString text="reference,rate,metric,"+keys.join(",")+"\r\n";
            for(const auto &item:m_benchmark.value("entries").toList()) {
                const auto row=item.toMap();
                QStringList cells{csvField(str(reference,"title")),str(m_benchmark,"rate"),str(m_benchmark,"metric")};
                for(const auto &key:keys) {
                    const auto value=row.value(key);
                    cells.append(value.typeId()==QMetaType::QString?csvField(value.toString()):value.toString());
                }
                text+=cells.join(",")+"\r\n";
            }
            payload=utfCsv(text);
        } else if(ext=="json")payload=json(m_benchmark);
    }
    else if(type=="duplicates" && !m_duplicates.isEmpty() && !blind())payload=json(m_duplicates);
    else if(type=="measure") payload=json(m_measurement);
    else if(type=="loopback" && ext=="csv" && !blind()) {
        auto rows=loopbackProfile(m_measurement);
        if(rows.isEmpty()) {notifyError(trText("需要宽带双通道回环测量","Measure a broadband stereo loopback first"));return;}
        QString text="Hz,relative_dB\r\n";
        for(const auto &e:rows) {
            const auto v=e.toMap();
            text+=QString::number(number(v,"hz"),'g',12)+","+QString::number(number(v,"db"),'g',12)+"\r\n";
        }
        payload=text.toUtf8();
    }
    else if(type=="nodes" && !m_nodes.isEmpty() && !blind())payload=json(nodes());
    else if(type=="performance" && !m_performance.isEmpty() && !blind())payload=json(performance());
    else if(type=="extension" && !m_extension.isEmpty() && !blind())payload=json(m_extension);
    else if(type=="live" || type=="spectrum" || type=="meter") {
        const int ticket=integer(opts,"frame");
        if(blind() || (ticket && ticket!=stageSerial))return;
        auto frame=ticket?std::exchange(staged,LivePtr{}):live;
        if(!frame || !frame->valid()) {emit message(trText("没有仪表数据","No meter data"));return;}
        auto kind=type=="meter"?str(opts,"kind"):"spectrum";
        if(ext=="svg" && kind=="spectrum") {
            notifySaved(path,spectrumSvg(path,frame->spectrum,frame->rate));return;
        }
        if(ext!="json" && ext!="csv") {emit message(trText("请选择 CSV 或 JSON 文件","Use a CSV or JSON file"));return;}
        if(type=="live" && ext=="json") {
            payload=json(Map{{"track",frame->title},{"time",frame->position},{"meters",frame->values},{"settings",frame->parameters},
              {"spectrum",arrayValues(frame->spectrum)},{"hold",arrayValues(frame->hold)},{"waveformLR",arrayValues(frame->wave)}});
        } else {
            if(!beginJob("meterExport"))return;
            auto job=task;
            auto future=new QFutureWatcher<bool>(this);
            connect(future,&QFutureWatcher<bool>::finished,this,[this,future,path,job]{
                future->deleteLater();
                const bool saved=future->result();
                if(!job->stop() && saved)notifySaved(path,true);
                finishJob(saved?QString():trText("无法写入仪表数据","Cannot write meter data"));
            });
            future->setFuture(QtConcurrent::run(&workers,[frame,kind,path,ext,job,history=ticket?stagedDuration:number(m_prefs,"historySec",8.)]{
                return writeMeterData(path,kind,frame,history,ext=="json",job);
            }));
            return;
        }
    } else {
        auto d=type=="region"?selected:full;
        if(!d) {emit message(trText("请先执行分析","Run analysis first"));return;}
        if(ext=="csv") {
            QString text="metric,value,unit\r\n";
            for(auto &f:fields) text+=QString(f.key)+","+valueText(d->stats,f)+","+f.unit+"\r\n";
            text+="\r\nkind,from_s,to_s,value,unit,rms_dBFS,bass_dBFS,correlation\r\n";
            for(const auto &v:d->diagnostics) {
                const auto row=v.toMap();
                text+=str(row,"kind")+","+str(row,"from")+","+str(row,"to")+","+str(row,"value")+","+str(row,"unit")+","+
                    str(row,"rmsDbfs")+","+str(row,"bassDbfs")+","+str(row,"correlation")+"\r\n";
            }
            text+="\r\nfrequency_Hz,spectrum_dBFS,psd_dBFS_Hz,left_dBFS,right_dBFS\r\n";
            for(int k=0;k<int(d->spectrum.size());++k) text+=real(double(k)*d->rate/d->n)+","+real(d->spectrum[k])+","+real(d->psd[k])+","+real(d->left[k])+","+real(d->right[k])+"\r\n";
            payload=utfCsv(text);
        } else if(ext=="pdf") {notifySaved(path,writePdf(path,summaryHtml(*d,english())));return;}
        else if(ext=="html" || ext=="htm") payload=summaryHtml(*d,english()).toUtf8();
        else if(ext=="svg") {notifySaved(path,spectrumSvg(path,d->spectrum,d->rate));return;}
        else {
            auto obj=d->summary();obj["spectrum"]=arrayValues(d->spectrum);obj["psd"]=arrayValues(d->psd);obj["markers"]=markers();
            payload=json(obj);
        }
    }
    notifySaved(path,!payload.isEmpty() && writeBytes(path,payload));
}
void Studio::importFile(const QString &url,const QString &type) {
    auto path=asPath(url);
    if(type=="ir") {changeDsp("impulse",path);return;}
    if(type=="project" && fileWorker){emit message(trText("请等待文件整理结束","Wait for file operations to finish"));return;}
    QFile f(path);Map state;
    if(f.open(QIODevice::ReadOnly) && f.size()<64*1024*1024) state=fromJson(f.readAll());
    if(type=="project" && str(state,"application")=="Auralis" && state.value("lists").typeId()==QMetaType::QVariantList && integer(state,"schema",1)==1) {
        restore(state,true);
        lastCompare=state.value("comparison").toMap();
        if(!lastCompare.isEmpty()) {
            lastCompare["gainA"]=bounded(lastCompare,"gainA",0,-48.,24.);
            lastCompare["gainB"]=bounded(lastCompare,"gainB",0,-48.,24.);
            lastCompare["offset"]=bounded(lastCompare,"offset",0,-number(slotA,"duration"),number(slotB,"duration"));
        }
        emit compareChanged();
    } else if(type=="layout" && state.contains("layouts")) {
        m_layouts=cleanLayouts(state.value("layouts").toMap());emit layoutChanged();
        setting("space",std::clamp(integer(state,"space",2),0,7));
        emit projectLoaded();
    } else if(type=="dsp" && state.contains("dsp")) {
        ++m_pluginRequest;m_pluginBusy=false;
        m_dsp=normalizeDsp(state.value("dsp").toMap());rebuildDsp();
    } else {emit message(trText("无法识别文件内容","Unrecognized file contents"));return;}
    scheduleSave();emit message(trText("已载入","Loaded")+" · "+QFileInfo(path).fileName());
}
}

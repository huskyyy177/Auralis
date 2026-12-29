#include "Audio.h"
#include "Dsd.h"
#include <windows.h>
#include <fileref.h>
#include <tpropertymap.h>

namespace audio {
const QStringList &extensions() {
    static const QStringList formats=QString("flac wav wave ape m4a m4b mp4 alac aiff aif aifc wv wavpack mp3 mp2 aac ogg oga opus wma asf dsf dff dsd iso caf tak mka ac3 eac3 dts mpc tta aob au snd webm amr ra spx ac4 mlp thd mp4a ofr shn cue m3u m3u8 pls").split(' ');
    return formats;
}
QString textFile(const QString &path) {
    QFile f(path); if(!f.open(QIODevice::ReadOnly)) return {};
    QByteArray buf=f.read(8*1024*1024);
    if(buf.startsWith("\xff\xfe") || buf.startsWith("\xfe\xff")) return QStringDecoder(QStringDecoder::Utf16)(buf);
    QStringDecoder utf8(QStringDecoder::Utf8,QStringDecoder::Flag::Stateless);
    const QString u=utf8(buf);
    if(!utf8.hasError()) return u;
    auto n=MultiByteToWideChar(54936,0,buf.constData(),int(buf.size()),nullptr,0);
    if(!n) return QString::fromLocal8Bit(buf);
    std::wstring v(size_t(n),L'\0');
    MultiByteToWideChar(54936,0,buf.constData(),int(buf.size()),v.data(),n);
    return QString::fromStdWString(v);
}
QStringList signalNames(bool en) {
    return en ? QStringList{"Stereo reference","Sine","Square","Triangle","Sawtooth","White noise","Pink noise","Brown noise","Linear sweep","Log sweep","Dual tone","Impulse","Pulse train","MLS · 16 bit","Octave multitone"} :
        QStringList{"立体声参考信号","正弦波","方波","三角波","锯齿波","白噪声","粉红噪声","棕色噪声","线性扫频","对数扫频","双音信号","单脉冲","周期脉冲","最大长度序列 · 16 bit","倍频程多音"};
}
Map toneTrack(const Map &parameters) {
    Map p=parameters;
    int kind=std::clamp(integer(p,"kind"),0,14); p["kind"]=kind;
    if(!p.contains("level")) p["level"]=kind==0?-6.:-18.;
    const int rate=std::clamp(integer(p,"rate",48000),8000,384000);
    p["seconds"]=bounded(p,"seconds",32,.1,3600);
    auto sub=(kind>=1 && kind<=4) || kind==10 ? QString(" · %1 Hz").arg(number(p,"freq",997)) : QString{};
    const bool ref=parameters.isEmpty();
    return {{"type","tone"},{"generator",p},{"id",ref?QString("ref"):newId()},{"title",signalNames(false)[kind]+sub},{"enTitle",signalNames(true)[kind]+sub},
        {"artist","Auralis Lab"},{"format","PCM"},{"codec","PCM F32"},{"rate",rate},{"bits",32},{"channels",2},
        {"duration",p["seconds"]},{"kbps",rate*64/1000},{"path",QString("signal://%1").arg(kind)}};
}
Map streamTrack(const QString &address,int rawRate,int channels,int rawBits) {
    QUrl u(address);
    if(!u.isValid() || !QStringList{"http","https","tcp","udp","rtp","icecast"}.contains(u.scheme())) return {};
    if(rawBits!=16 && (rawBits!=24 || u.scheme()!="rtp" || !rawRate))return {};
    if(rawRate && (rawRate<8000 || rawRate>384000 || (channels!=1 && channels!=2)))return {};
    Map source{{"type","stream"},{"id",newId()},{"path",address},{"title",u.host().isEmpty()?u.scheme().toUpper():u.host()},
            {"format",u.scheme().toUpper()},{"rawRate",rawRate},{"rawChannels",channels},{"duration",0.}};
    if(rawRate) {
        source["rate"]=rawRate;source["channels"]=channels;source["bits"]=rawBits;source["rawBits"]=rawBits;
        source["codec"]=u.scheme()=="rtp"?(rawBits==24?"RTP · L24":"RTP · L16"):"PCM · S16LE";
    }
    return source;
}
Map captureTrack(const QString &device,bool loopback,const QString &name) {
    return {{"type","capture"},{"id",newId()},{"device",device},{"loopback",loopback},{"title",name},
        {"format",loopback?"LOOPBACK":"WASAPI IN"},{"duration",0.},{"path","capture://"+device}};
}
static List cueSheet(const QString &path,QStringList &errors,Interrupt stop) {
    const auto dir=QFileInfo(path).absoluteDir();
    const auto lines=textFile(path).split('\n');
    Map album,source,track;
    List entries;
    QString file;
    bool inside=false;
    const QRegularExpression command(R"(^([A-Za-z]+)\s+(.+)$)");
    const QRegularExpression fileArg(R"cue(^(?:"([^"]+)"|(.+?))\s+\w+\s*$)cue");
    const QRegularExpression index(R"(^01\s+(\d+):(\d+):(\d+))");
    for(const auto &raw:lines) {
        if(stop && stop()) break;
        auto match=command.match(raw.trimmed());
        if(!match.hasMatch()) continue;
        auto name=match.captured(1).toUpper(), arg=match.captured(2).trimmed();
        if(name=="FILE") {
            auto m=fileArg.match(arg);
            file=dir.absoluteFilePath(QDir::fromNativeSeparators(m.captured(1).isEmpty()?m.captured(2):m.captured(1)));
            QString why;
            source=probeFile(file,&why,stop);
            if(source.isEmpty()) errors<<file+" · "+why;
            inside=false;
        } else if(name=="TRACK") {
            inside=arg.endsWith("AUDIO",Qt::CaseInsensitive);
            track=source;
            track.insert(album);
            track["track"]=arg.section(' ',0,0); track["id"]=newId();
            track["cue"]=true; track["cuePath"]=path;
            if(inside && !source.isEmpty()) track["title"]=QString("%1 · %2").arg(track["track"].toString(),source["title"].toString());
        } else if(name=="TITLE" || name=="PERFORMER" || name=="SONGWRITER") {
            if(arg.startsWith('"') && arg.endsWith('"')) arg=arg.mid(1,arg.size()-2);
            QString key=name=="TITLE" ? (inside?"title":"album") : (name=="PERFORMER"?"artist":"composer");
            (inside?track:album)[key]=arg;
        } else if(name=="INDEX" && inside && !source.isEmpty()) {
            auto m=index.match(arg);
            if(!m.hasMatch()) continue;
            double sec=m.captured(1).toInt()*60+m.captured(2).toInt()+m.captured(3).toInt()/75.;
            if(sec>=number(source,"duration")) continue;
            if(!entries.isEmpty()) {
                auto prev=entries.last().toMap();
                if(str(prev,"path")==file && sec>number(prev,"offset")) {
                    prev["duration"]=sec-number(prev,"offset");
                    entries.last()=prev;
                }
            }
            track["offset"]=sec; track["duration"]=number(source,"duration")-sec;
            entries.append(track);
        }
    }
    return entries;
}
List expandSource(const QString &raw,QStringList &errors,Interrupt stop,int depth,const CompanionIndex *files) {
    List result;
    if(depth>5 || (stop && stop())) return result;
    const QString path=QDir::fromNativeSeparators(asPath(raw));
    if(auto stream=streamTrack(path); !stream.isEmpty()) return {stream};
    QFileInfo info(path);
    if(info.isDir()) {
        QDirIterator it(path,QDir::Files|QDir::Readable,QDirIterator::Subdirectories);
        QStringList names,cues;
        while(it.hasNext() && !(stop && stop())) {
            QString f=it.next();
            auto ext=it.fileInfo().suffix().toLower();
            if(ext=="cue") cues<<f;
            else if(extensions().contains(ext) && ext!="m3u" && ext!="m3u8" && ext!="pls") names<<f;
        }
        names.sort(Qt::CaseInsensitive); cues.sort(Qt::CaseInsensitive);
        for(const auto &f:cues) {
            auto items=cueSheet(f,errors,stop);
            for(const auto &i:items) names.removeAll(str(i.toMap(),"path"));
            result+=items;
        }
        for(const auto &f:names) {
            if(stop && stop()) break;
            result+=expandSource(f,errors,stop,depth+1);
        }
    } else if(info.suffix().compare("iso",Qt::CaseInsensitive)==0) {
        QString error;
        result=sacdAlbum(info.absoluteFilePath(),error,stop);
        if(!error.isEmpty())errors<<info.fileName()+" · "+error;
    } else if(info.suffix().compare("cue",Qt::CaseInsensitive)==0) {
        result=cueSheet(info.absoluteFilePath(),errors,stop);
        if(result.isEmpty()) errors<<path+" · CUE";
    } else if(QStringList{"m3u","m3u8","pls"}.contains(info.suffix().toLower())) {
        const auto lines=textFile(path).split('\n');
        int area=0,track=0;
        for(QString line:lines) {
            if(stop && stop()) break;
            line=line.trimmed();
            if(line.startsWith("#AURALIS-SACD:")) {
                auto entry=line.section(':',1);
                area=entry.section('/',0,0).toInt();track=entry.section('/',1,1).toInt();
                continue;
            }
            if(line.isEmpty() || line.startsWith('#') || line.startsWith('[')) continue;
            if(info.suffix().compare("pls",Qt::CaseInsensitive)==0) {
                if(!line.startsWith("File",Qt::CaseInsensitive)) continue;
                line=line.section('=',1);
            }
            if(line.contains("://") && !line.startsWith("file:")) {
                const auto s=streamTrack(line);
                if(!s.isEmpty()) result.append(s);
            } else {
                const auto file=info.absoluteDir().absoluteFilePath(QDir::fromNativeSeparators(asPath(line)));
                if(area && track && file.endsWith(".iso",Qt::CaseInsensitive)) {
                    auto t=dsdTrack(file,area,track);
                    if(!t.isEmpty())result.append(t);
                    else errors<<QFileInfo(file).fileName()+" · SACD";
                    area=track=0;
                    continue;
                }
                area=track=0;
                if(!QFileInfo(file).isDir() && file!=info.absoluteFilePath()) result+=expandSource(file,errors,stop,depth+1);
            }
        }
    } else {
        QString why;
        auto t=probeFile(path,&why,stop,files);
        if(!t.isEmpty()) result.append(t);
        else errors<<info.fileName()+" · "+why;
    }
    return result;
}

namespace {
QFileInfo findCompanion(const QString &prefix,std::initializer_list<const char*> suffixes,const CompanionIndex *files) {
    const auto key=files?prefix.toCaseFolded():prefix;
    for(const auto suffix:suffixes) {
        if(files) {
            auto it=files->constFind(key+suffix);
            if(it!=files->cend())return *it;
        } else {
            QFileInfo f(key+suffix);
            if(f.isFile())return f;
        }
    }
    return {};
}
constexpr const char *lyricSuffixes[]={".ttml",".yrc",".lrc",".srt",".vtt"};
QString fileVersion(const QFileInfo &file) {
    return QString::number(file.lastModified().toMSecsSinceEpoch())+"-"+QString::number(file.size());
}
}
Map companionInfo(const QFileInfo &file,const CompanionIndex *files) {
    Map info;
    if(files && files->isEmpty())return info;
    const auto dir=file.absolutePath()+"/";
    QStringList versions;
    for(auto suffix:lyricSuffixes) {
        const auto lyric=findCompanion(dir+file.completeBaseName(),{suffix},files);
        if(lyric.filePath().isEmpty())continue;
        if(versions.isEmpty())info["sidecar"]=lyric.fileName();
        versions.append(suffix+fileVersion(lyric));
    }
    if(!versions.isEmpty())info["sidecarVersion"]=versions.join('|');
    for(const auto &base:{file.completeBaseName(),QString("cover"),QString("folder"),QString("front")}) {
        auto cover=findCompanion(dir+base,{".jpg",".png",".jpeg",".webp",".bmp"},files);
        if(cover.filePath().isEmpty())continue;
        info["art"]=cover.absoluteFilePath();
        info["artVersion"]=fileVersion(cover);
        break;
    }
    return info;
}
List structuredLyrics(const QString &source,double begin,double duration,bool &recognized);
static List parseLyrics(const Map &track,QString raw,bool manual,bool structuredOnly=false) {
    if(raw.trimmed().isEmpty() || raw.contains(QChar::Null))return {};
    raw.replace("\r\n","\n").replace('\r','\n');
    const double begin=manual?0.:number(track,"offset");
    bool recognized=false;
    const auto structured=structuredLyrics(raw,begin,!manual && flag(track,"cue")?number(track,"duration"):1.e12,recognized);
    if(recognized || structuredOnly)return structured;
    const auto inRange=[&](double t){
        return manual || !flag(track,"cue") || (t>=0 && t<number(track,"duration"));
    };
    static const QRegularExpression stamp(R"(^(?:(\d+):)?(\d{1,3}):(\d{2})[,.](\d{1,3})\s+-->\s+(?:(\d+):)?(\d{1,3}):(\d{2})[,.](\d{1,3}))");
    static const QRegularExpression markup(R"(<[^>]{1,120}>)");
    if(raw.contains("-->")) {
        List cues;
        auto lines=raw.split('\n');
        for(qsizetype i=0;i<lines.size() && cues.size()<40000;++i) {
            auto m=stamp.match(lines.at(i).trimmed());
            if(!m.hasMatch())continue;
            auto seconds=[&](int n){return m.captured(n).toInt()*3600.+m.captured(n+1).toInt()*60.+
                m.captured(n+2).toInt()+("0."+m.captured(n+3)).toDouble()-begin;};
            auto from=seconds(1),to=seconds(5);
            QStringList body;
            while(i+1<lines.size() && !lines.at(i+1).trimmed().isEmpty() && !lines.at(i+1).contains("-->"))
                body<<lines.at(++i).trimmed();
            auto text=body.join('\n').remove(markup).trimmed();
            if(inRange(from) && to>from && !text.isEmpty())cues.append(Map{{"time",from},{"end",to},{"text",text}});
        }
        if(!cues.isEmpty()) {
            std::stable_sort(cues.begin(),cues.end(),[](const QVariant &a,const QVariant &b){return number(a.toMap(),"time")<number(b.toMap(),"time");});
            return cues;
        }
    }
    static const QRegularExpression lineTime(R"(\[(\d+):(\d+(?:[.:]\d+)?)\])");
    static const QRegularExpression wordTime(R"(<(\d+):(\d+(?:[.:]\d+)?)>)");
    static const QRegularExpression offset(R"(\[offset:\s*([+-]?\d+)\s*\])",QRegularExpression::CaseInsensitiveOption);
    static const QRegularExpression metadata(R"(^\[(ar|ti|al|by|au|la|re|ve|offset|length|tool|kana|id|language|artist|title|album):.*\]$)",QRegularExpression::CaseInsensitiveOption);
    const double shift=offset.match(raw).captured(1).toInt()/1000.-begin;
    auto time=[&](const QRegularExpressionMatch &m) {
        return 60.*m.captured(1).toInt()+m.captured(2).replace(':','.').toDouble()+shift;
    };
    List timed,untimed;
    int wordBudget=160000;
    qsizetype textBudget=4*1024*1024;
    for(const auto &line:raw.split('\n')) {
        if(timed.size()+untimed.size()>=40000 || textBudget<=0)break;
        const QString plain=QString(line).remove(lineTime).trimmed();
        auto matches=lineTime.globalMatch(line);
        if(!matches.hasNext()) {
            if(!plain.isEmpty() && !metadata.match(plain).hasMatch())untimed.append(Map{{"time",-1.},{"text",plain}});
            continue;
        }
        const double first=time(matches.peekNext());
        QString text=QString(plain).remove(wordTime);
        while(matches.hasNext() && timed.size()<40000 && textBudget>0) {
            double sec=time(matches.next());
            if(!inRange(sec))continue;
            textBudget-=text.size();
            Map row{{"time",std::max(0.,sec)},{"text",text}};
            if(wordBudget>0 && plain.contains('<')) {
                // In repeated choruses enhanced LRC word stamps are relative to the first line tag.
                auto wm=wordTime.globalMatch(plain);
                List words;
                if(wm.hasNext() && wm.peekNext().capturedStart()>0)
                    words.append(Map{{"time",sec},{"text",plain.left(wm.peekNext().capturedStart())}});
                double previous=sec;
                while(wm.hasNext() && wordBudget>0) {
                    const auto w=wm.next();
                    const auto at=std::max(previous,time(w)-first+sec);
                    previous=at;
                    auto token=plain.mid(w.capturedEnd(),wm.hasNext()?wm.peekNext().capturedStart()-w.capturedEnd():-1);
                    if(!token.isEmpty())words.append(Map{{"time",at},{"text",token}});
                    else if(!wm.hasNext() && at>sec)row["end"]=at;
                    --wordBudget;
                }
                if(!words.isEmpty() && !wm.hasNext())row["words"]=words;
            }
            timed.append(row);
        }
    }
    std::stable_sort(timed.begin(),timed.end(),[](const QVariant &a,const QVariant &b){return number(a.toMap(),"time")<number(b.toMap(),"time");});
    // Group translations without advancing twice at the same instant. An empty
    // timestamp marks a musical break and does not create a selectable blank line.
    List lines=untimed;
    for(const auto &v:std::as_const(timed)) {
        auto row=v.toMap();
        const auto at=number(row,"time");
        auto last=lines.isEmpty()?Map{}:lines.back().toMap();
        if(number(last,"time",-1.)>=0.) {
            if(std::abs(at-number(last,"time"))<.0005) {
                const auto second=str(row,"text").trimmed();
                if(!second.isEmpty() && second!=str(last,"text").trimmed() && str(last,"translation").size()<4096) {
                    if(!last.contains("words") && row.contains("words"))std::swap(row,last);
                    const auto old=str(last,"translation");
                    last["translation"]=old.isEmpty()?str(row,"text"):old+"\n"+str(row,"text");
                    lines.back()=last;
                }
                continue;
            }
            if(str(row,"text").trimmed().isEmpty() || last.contains("words") || number(last,"end")>at) {
                last["end"]=std::min(at,number(last,"end",at));
                lines.back()=last;
            }
        }
        if(!str(row,"text").trimmed().isEmpty())lines.append(row);
    }
    return lines;
}

List readLyrics(const Map &track,const QString &manual,QString *source) {
    if(source)source->clear();
    if(!manual.isEmpty()) {
        if(source)*source=str(track,"lyricName");
        return parseLyrics(track,manual,true);
    }
    const QFileInfo file(str(track,"path"));
    List plain;
    QString plainName;
    if(!file.filePath().isEmpty())for(auto suffix:lyricSuffixes) {
        const QFileInfo candidate(file.absolutePath()+"/"+file.completeBaseName()+suffix);
        if(!candidate.isFile() || candidate.size()>8*1024*1024)continue;
        const auto ext=candidate.suffix().toLower();
        auto lines=parseLyrics(track,textFile(candidate.filePath()),false,ext=="ttml" || ext=="yrc");
        if(lines.isEmpty())continue;
        if(number(lines.last().toMap(),"time",-1.)>=0.) {
            if(source)*source=candidate.fileName();
            return lines;
        }
        if(ext=="lrc"){plain=std::move(lines);plainName=candidate.fileName();}
    }
    if(!plain.isEmpty()) {
        if(source)*source=plainName;
        return plain;
    }
    return parseLyrics(track,str(track,"lyrics"),false);
}

bool writeTags(const QString &path,const Map &fields,QString &error) {
    QFileInfo file(path);
    if(!file.isFile() || !file.isWritable() || fields.isEmpty()) { error="Read-only or empty selection"; return false; }
    // TagLib edits a temporary copy. Commit only after it accepts every requested field.
    QTemporaryDir dir(file.absolutePath()+"/.auralis-XXXXXX");
    const QString scratch=dir.filePath(file.fileName());
    if(!dir.isValid() || !QFile::copy(path,scratch)) { error="Cannot stage tag changes"; return false; }
    {
        TagLib::FileRef ref(scratch.toStdWString().c_str(),false);
        if(ref.isNull()) { error="Unsupported tag format"; return false; }
        auto props=ref.properties();
        for(auto i=fields.cbegin();i!=fields.cend();++i) {
            QString k=i.key().trimmed().toUpper();
            if(k=="TRACK") k="TRACKNUMBER";
            if(k=="ALBUM_ARTIST") k="ALBUMARTIST";
            TagLib::String key(k.toStdWString()), value(i.value().toString().toStdWString());
            if(value.isEmpty()) props.erase(key);
            else if(!props.replace(key,TagLib::StringList(value))) { error="Invalid tag "+k; return false; }
        }
        const auto rejected=ref.setProperties(props);
        for(auto i=fields.cbegin();i!=fields.cend();++i)
            if(rejected.contains(TagLib::String(i.key().toUpper().toStdWString()))) { error="Unsupported tag "+i.key(); return false; }
        if(!ref.save()) { error="TagLib write failed"; return false; }
    }
    QSaveFile dst(path);
    QFile src(scratch);
    if(!dst.open(QIODevice::WriteOnly) || !src.open(QIODevice::ReadOnly)) { error="Cannot open file"; return false; }
    while(!src.atEnd()) {
        const auto data=src.read(1024*1024);
        if(data.isEmpty() || dst.write(data)!=data.size()) { error="Write failed"; return false; }
    }
    if(!dst.commit()) { error=dst.errorString(); return false; }
    return true;
}
}

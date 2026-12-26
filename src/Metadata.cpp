#include "Studio.h"
#include <QClipboard>
#include <QGuiApplication>
#include <QImageReader>
#include <fileref.h>
#include <tpropertymap.h>
#include <mpeg/mpegproperties.h>
#include <mpeg/xingheader.h>

namespace audio {
namespace {
bool machineText(const QString &s) {
    if(s.startsWith("163 key(",Qt::CaseInsensitive) || s.startsWith("iTunNORM",Qt::CaseInsensitive))return true;
    if(s.size()<150)return false;
    static const QRegularExpression opaque("^[A-Za-z0-9+/=_-]{150,}$");
    return opaque.match(s).hasMatch();
}
QString tagValue(const TagLib::String &s) {
    return QString::fromStdWString(s.toWString()).trimmed();
}
}
void supplementTags(const QString &path,Map &track) {
    track["metadataSchema"]=metadataSchema;
    const auto suffix=QFileInfo(path).suffix().toLower();
    if(machineText(str(track,"comment")))track.remove("comment");
    Map tags=track.take("containerTags").toMap();
    for(auto it=tags.begin();it!=tags.end();) {
        auto key=it.key().toUpper();
        if(machineText(it.value().toString()) || key.contains("LYRIC") || key.contains("PICTURE") || key.contains("PRIV") || key.contains("ITUN"))
            it=tags.erase(it);
        else ++it;
    }
    if(suffix=="mp3" || suffix=="mp2" || suffix=="aac") {
        QFile file(path);
        if(file.open(QIODevice::ReadOnly)) {
            auto head=file.read(10);
            if(head.size()==10 && head.startsWith("ID3")) {
                track["tagFormat"]=QString("ID3v2.%1.%2").arg(quint8(head[3])).arg(quint8(head[4]));
                int bytes=0;
                for(int i=6;i<10;++i)bytes=(bytes<<7)|(head[i]&127);
                if(bytes+10<=file.size())track["tagBytes"]=bytes+10;
            }
        }
    } else if(suffix=="flac" || suffix=="ogg" || suffix=="oga" || suffix=="opus")track["tagFormat"]="Vorbis Comment";
    else if(suffix=="m4a" || suffix=="mp4" || suffix=="m4b")track["tagFormat"]="MP4";
    static const QMap<QString,QString> fields{
        {"TITLE","title"},{"ARTIST","artist"},{"ALBUM","album"},{"ALBUMARTIST","album_artist"},{"ALBUM_ARTIST","album_artist"},
        {"GENRE","genre"},{"DATE","date"},{"YEAR","date"},{"TRACK","track"},{"TRACKNUMBER","track"},{"TRACKTOTAL","trackTotal"},
        {"TOTALTRACKS","trackTotal"},{"DISC","disc"},{"DISCNUMBER","disc"},{"DISCTOTAL","discTotal"},{"TOTALDISCS","discTotal"},
        {"COMPOSER","composer"},{"LYRICIST","lyricist"},{"WRITER","lyricist"},{"CONDUCTOR","conductor"},
        {"ARRANGER","arranger"},{"PERFORMER","performer"},{"PRODUCER","producer"},{"REMIXER","remixer"},{"ENGINEER","engineer"},
        {"PUBLISHER","publisher"},{"LABEL","publisher"},{"COPYRIGHT","copyright"},{"ISRC","isrc"},{"BARCODE","barcode"},
        {"CATALOGNUMBER","catalogNumber"},{"ORIGINALDATE","originalDate"},{"ORIGINALYEAR","originalDate"},
        {"ENCODER","encoder"},{"ENCODEDBY","encodedBy"},{"ENCODERSETTINGS","encoder"},{"ENCODING","encoder"},
        {"LANGUAGE","language"},{"MOOD","mood"},{"BPM","tagBpm"},{"INITIALKEY","tagKey"},{"KEY","tagKey"},
        {"SUBTITLE","subtitle"},{"DISCSUBTITLE","discTitle"},{"GROUPING","grouping"},{"COMMENT","comment"},
        {"WORK","work"},{"MOVEMENT","movement"},{"MOVEMENTNUMBER","movementNumber"},{"LYRICS","lyrics"},{"UNSYNCEDLYRICS","lyrics"},
        {"REPLAYGAIN_TRACK_GAIN","replaygain_track_gain"},{"REPLAYGAIN_TRACK_PEAK","replaygain_track_peak"},
        {"REPLAYGAIN_ALBUM_GAIN","replaygain_album_gain"},{"REPLAYGAIN_ALBUM_PEAK","replaygain_album_peak"},
        {"MUSICBRAINZ_TRACKID","mbTrack"},{"MUSICBRAINZ_ALBUMID","mbAlbum"},{"MUSICBRAINZ_ARTISTID","mbArtist"}
    };
    for(auto it=tags.cbegin();it!=tags.cend();++it) {
        auto k=fields.value(it.key().toUpper());
        if(!k.isEmpty() && str(track,k).isEmpty())track[k]=it.value();
    }
    // No iterators outlive the FileRef. File names travel through TagLib's wide Windows API.
    try {
        TagLib::FileRef ref(path.toStdWString().c_str(),suffix=="mp3",TagLib::AudioProperties::Fast);
        if(!ref.isNull()) {
            if(auto p=dynamic_cast<TagLib::MPEG::Properties*>(ref.audioProperties())) {
                auto ver=QStringList{"1","2","2.5","4"}.value(p->version());
                track["mpeg"]=QString("MPEG-%1 Layer %2").arg(ver,QStringList{"","I","II","III"}.value(p->layer()));
                track["channelMode"]=QStringList{"Stereo","Joint stereo","Dual mono","Mono"}.value(p->channelMode());
                if(auto x=p->xingHeader();x && x->isValid()) {
                    track["seekHeader"]=x->type()==TagLib::MPEG::XingHeader::VBRI?"VBRI":"Xing / Info";
                    if(x->totalFrames())track["mpegFrames"]=x->totalFrames();
                }
            }
            auto props=ref.properties();
            for(auto it=props.begin();it!=props.end();++it) {
                auto k=tagValue(it->first).toUpper();
                if(k.size()>120 || k.contains("PICTURE") || k.contains("ITUN") || k.startsWith("PRIV"))continue;
                QStringList values;
                for(const auto &item:it->second) {
                    auto value=tagValue(item);
                    if(!value.isEmpty() && !machineText(value) && value.size()<=262144 && !values.contains(value))values<<value;
                }
                if(values.isEmpty())continue;
                auto key=fields.value(k),value=values.join(" / ");
                if(!key.isEmpty() && (str(track,key).isEmpty() || values.size()>1))track[key]=value;
                if(!k.contains("LYRIC") && value.size()<=8192 && tags.size()<160)tags[k]=value;
            }
        }
    } catch(...) {} // FFmpeg tags still work for malformed or unsupported tag containers.
    for(auto key:{"track","disc"}) {
        auto v=str(track,key);
        if(v.contains('/'))track[QString(key)+"Total"]=v.section('/',1,1).trimmed();
    }
    if(!tags.isEmpty())track["tags"]=tags;
}

Map describePicture(const Map &track) {
    const auto custom=str(track,"customArt");
    auto index=integer(track,"artIndex");
    auto pictures=track.value("artwork").toList();
    if(custom.isEmpty() && index>=0 && index<pictures.size())return pictures[index].toMap();
    QString file=custom.isEmpty()?str(track,"art"):custom;
    if(file.isEmpty())return {};
    QImageReader reader(file);
    auto size=reader.size();
    auto type=QFileInfo(file).suffix().toLower();
    if(type=="jpeg")type="jpg";
    return {{"file",file},{"width",size.width()},{"height",size.height()},{"bytes",QFileInfo(file).size()},{"ext",type}};
}
Map Studio::pictureInfo(const Map &track) const {return describePicture(track);}
void Studio::copyText(const QString &text) {
    if(text.isEmpty())return;
    QGuiApplication::clipboard()->setText(text);
    emit message(trText("已复制","Copied"));
}
void Studio::importLyrics(const QString &uid,const QUrl &url) {
    const auto t=m_library.entry(uid);
    if(!isFile(t)) {notifyError(trText("请先选择本地歌曲","Select a local song first"));return;}
    QFileInfo f(url.toLocalFile());
    if(!url.isLocalFile() || !f.isFile() || f.size()>2*1024*1024 ||
       !QStringList{"lrc","txt","srt","vtt"}.contains(f.suffix().toLower())) {
        notifyError(trText("请选择不超过 2 MB 的 LRC、TXT、SRT 或 VTT 文件","Choose an LRC, TXT, SRT or VTT file up to 2 MB"));return;
    }
    const auto text=textFile(f.absoluteFilePath()).trimmed();
    if(text.isEmpty() || text.contains(QChar::Null) || text.count('\n')>40000 || readLyrics(t,text).isEmpty()) {
        notifyError(trText("歌词为空、过长或无法读取","Lyrics are empty, too long or unreadable"));return;
    }
    if(!m_library.storeLyrics(uid,f.fileName(),text)) {notifyError(trText("未能保存歌词","Could not save lyrics"));return;}
    emit message(trText("已导入歌词","Imported lyrics")+" · "+f.fileName());
}
void Studio::clearLyrics(const QString &uid) {
    if(m_library.storeLyrics(uid,{},{}))emit message(trText("已恢复自动匹配歌词","Restored automatic lyric matching"));
}
void Studio::setLyricOffset(const QString &uid,double seconds) {m_library.lyricOffset(uid,seconds);}
}

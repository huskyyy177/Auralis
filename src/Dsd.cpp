#include "Dsd.h"
#include <windows.h>
#include <QtEndian>
#include <bit>

namespace audio {
namespace {
constexpr int reference=44100,baseByteRate=352800,isoFrame=4704;
bool validRate(int rate) {
    return rate==64*reference || rate==128*reference || rate==256*reference || rate==512*reference;
}
template<class T> T be(const QByteArray &a,int i) {return qFromBigEndian<T>(a.constData()+i);}
template<class T> T le(const QByteArray &a,int i) {return qFromLittleEndian<T>(a.constData()+i);}
int u8(const QByteArray &bytes,int i) {return quint8(bytes.at(i));}
int timeCode(const QByteArray &bytes,int i) {
    int seconds=u8(bytes,i+1),frames=u8(bytes,i+2);
    if(seconds>=60 || frames>=75)return -1;
    return (60*u8(bytes,i)+seconds)*75+frames;
}
QByteArray sector(QFile &file,int size,qint64 index) {
    auto pos=index*size+(size==2064?12:0);
    if(index<0 || index>=file.size()/size || (file.pos()!=pos && !file.seek(pos)))return {};
    auto data=file.read(2048);
    if(data.size()!=2048)return {};
    return data;
}
QString isoText(const QByteArray &b,int start,int charset) {
    if(start<=0 || start>=b.size())return {};
    constexpr int pages[]={28591,20127,28591,932,949,936,950,28591};
    const char *ptr=b.constData()+start;
    int len=int(qstrnlen(ptr,b.size()-start));
    if(!len)return {};
    std::wstring wide(len,L'\0');
    auto n=MultiByteToWideChar(pages[charset&7],0,ptr,len,wide.data(),len);
    return n?QString::fromWCharArray(wide.data(),n).trimmed():QString{};
}
void isoTags(Map &m,const QByteArray &b,int position,int codePage) {
    if(position<8 || position+4>b.size())return;
    int count=u8(b,position);
    int ptr=position+4;
    for(int j=0;j<count && ptr+2<b.size();++j) {
        const int key=u8(b,ptr);
        ptr+=2;
        auto text=isoText(b,ptr,codePage);
        const char *fields[]={"","title","artist","lyricist","composer","arranger","comment","subtitle"};
        if(key>=1 && key<=7 && !text.isEmpty())m[fields[key]]=text;
        while(ptr<b.size() && b[ptr])++ptr;
        while(ptr<b.size() && !b[ptr])++ptr;
    }
}
void folderArt(const QFileInfo &file,Map &m) {
    for(auto base:{file.completeBaseName(),QString("cover"),QString("folder"),QString("front")}) {
        for(auto ext:{".jpg",".png",".jpeg",".webp"}) {
            const auto p=file.absolutePath()+"/"+base+ext;
            if(QFileInfo::exists(p)){m["art"]=p;return;}
        }
    }
}
}

void DsdSpec::describe(Map &m) const {
    const int speed=bitRate/reference;
    m["dsdRate"]=bitRate;m["dsdSpeed"]=speed;m["dsdBits"]=bitCount;
    m["dst"]=dst;m["bitOrder"]=lsb?"LSB":"MSB";
    m["codec"]=QString("DSD%1").arg(speed)+(dst?QStringLiteral(" · DST"):QString{});
    m["codecName"]=dst?"Direct Stream Transfer":"Direct Stream Digital";
    m["compression"]="lossless";m["bits"]=1;m["channels"]=channels;
    m["container"]=container;
    m["rate"]=176400;
    m["layout"]=QStringList{"","mono","stereo","3.0","quad","5.0","5.1","6.1","7.1"}.value(channels);
    m["duration"]=double(bitCount)/bitRate;
    if(!dst || integer(m,"kbps")<=0) {
        m["kbps"]=bitRate*channels/1000;
        m["bitrate"]=bitRate*channels;
    }
}
bool isDsdContainer(const QString &path) {
    auto suffix=QFileInfo(path).suffix();
    return suffix.compare("dsf",Qt::CaseInsensitive)==0 || suffix.compare("dff",Qt::CaseInsensitive)==0 ||
           suffix.compare("dsd",Qt::CaseInsensitive)==0;
}
int dsdPcmRate(const Map &options) {
    auto r=integer(options,"dsdPcmRate");
    return r==88200 || r==352800?r:176400;
}
void setDsdOptions(Map &track,const Map &opt) {
    if(!integer(track,"dsdRate"))return;
    const int rate=dsdPcmRate(opt);
    track["rate"]=rate;track["dsdPcmRate"]=rate;
    track["dsdLowpass"]=std::clamp(integer(opt,"dsdLowpass",40000),30000,70000);
    track["dsdGain"]=bounded(opt,"dsdGain",0.,-6.,6.);
    // Normalization and A/B matching must use measurements from this PCM conversion.
    if(track.contains("metrics")) {
        const auto stats=track.value("metrics").toMap();
        if(integer(stats,"rate")!=rate || integer(stats,"dsdLowpass",40000)!=integer(track,"dsdLowpass") ||
           number(stats,"dsdGain")!=number(track,"dsdGain"))track.remove("metrics");
    }
}

// Read album and per-track metadata from the clear, logical sectors of an
// SACD image. Nothing here handles physical discs, keys or content protection.
List sacdAlbum(const QString &path,QString &error,Interrupt stop) {
    List tracks;
    QFile file(path);
    if(!file.open(QIODevice::ReadOnly)){error=file.errorString();return {};}
    QFileInfo info(file);
    int unit=2048;
    auto master=sector(file,unit,510);
    if(!master.startsWith("SACDMTOC")){unit=2064;master=sector(file,unit,510);}
    if(!master.startsWith("SACDMTOC")){error="SACD · master TOC";return {};}
    auto album=sector(file,unit,511);
    Map common{{"type","file"},{"format","SACD ISO"},{"path",info.absoluteFilePath()},{"folder",info.absolutePath()},
        {"stamp",info.lastModified().toMSecsSinceEpoch()},{"bytes",info.size()},{"metadataSchema",metadataSchema},
        {"isoUnit",unit},{"tagFormat","Scarlet Book"},{"album",info.completeBaseName()}};
    auto number=be<quint16>(master,18);
    if(number)common["disc"]=QString::number(number);
    auto year=be<quint16>(master,120);
    if(year>1900 && year<3000)common["date"]=QString::number(year);
    if(album.startsWith("SACDText")) {
        const int cp=u8(master,138);
        for(auto [k,i]:std::initializer_list<std::pair<const char*,int>>{
            {"album",16},{"album_artist",18},{"publisher",20},{"copyright",22},{"discTitle",32},{"artist",34}}) {
            auto v=isoText(album,be<quint16>(album,i),cp);
            if(!v.isEmpty())common[k]=v;
        }
        if(!common.contains("artist"))common["artist"]=str(common,"album_artist");
    }
    folderArt(info,common);
    for(int area=1;area<=2;++area) {
        if(stop && stop())return {};
        quint32 lsn=be<quint32>(master,64+(area-1)*8);
        auto header=sector(file,unit,lsn);
        const auto marker=area==1?"TWOCHTOC":"MULCHTOC";
        if(!lsn || !header.startsWith(marker)) {
            lsn=be<quint32>(master,68+(area-1)*8);
            if(!lsn || !(header=sector(file,unit,lsn)).startsWith(marker))continue;
        }
        const int count=u8(header,69),sectors=be<quint16>(header,10),ch=u8(header,32);
        const int fmt=u8(header,21)&15;
        if(!count || sectors<3 || sectors>96 || ch<1 || ch>6 || (fmt!=0 && fmt!=2 && fmt!=3))continue;
        QByteArray offsets,timing,text,isrc;
        for(int j=1;j<sectors;++j) {
            auto data=sector(file,unit,qint64(lsn)+j);
            if(data.startsWith("SACDTRL1"))offsets=data;
            if(data.startsWith("SACDTRL2"))timing=data;
            if(data.startsWith("SACDTTxt") && text.isEmpty())text=data;
            if(data.startsWith("SACD_IGL"))isrc=data;
        }
        if(offsets.isEmpty() || timing.isEmpty())continue;
        for(int j=0;j<count;++j) {
            const qint64 begin=be<quint32>(offsets,8+4*j),span=be<quint32>(offsets,1028+4*j);
            const int first=timeCode(timing,8+4*j),frames=timeCode(timing,1028+4*j);
            if(begin<510 || !span || begin+span>file.size()/unit || first<0 || frames<=0)continue;
            Map t=common;
            DsdSpec spec{2822400,ch,qint64(frames)*isoFrame*8,fmt==0,false,"Super Audio CD"};
            if(spec.dst)t["kbps"]=int(span*2048.*8*75/frames/1000);
            spec.describe(t);
            t["id"]=newId();t["sacdArea"]=area;t["sacdTrack"]=j+1;
            t["isoSector"]=begin;t["isoLength"]=span;t["isoTime"]=first;
            t["track"]=QString::number(j+1);t["trackTotal"]=QString::number(count);
            t["title"]=QString("Track %1").arg(j+1,2,10,QChar('0'));
            if(!text.isEmpty())isoTags(t,text,be<quint16>(text,8+2*j),u8(header,90));
            if(!isrc.isEmpty() && 8+12*(j+1)<=isrc.size()) {
                auto code=QString::fromLatin1(isrc.constData()+8+j*12,12);
                if(!code.contains(QChar(0)) && !code.trimmed().isEmpty())t["isrc"]=code.trimmed();
            }
            t["tags"]=Map{{"AREA",marker},{"TRACKNUMBER",j+1},{"CHANNELS",ch},{"TITLE",t.value("title")}};
            tracks.append(t);
        }
    }
    if(tracks.isEmpty())error="SACD · no readable audio tracks";
    return tracks;
}
Map dsdTrack(const QString &file,int area,int index) {
    QString error;
    for(const auto &item:sacdAlbum(file,error)){
        auto t=item.toMap();
        if(integer(t,"sacdArea")==area && integer(t,"sacdTrack")==index)return t;
    }
    return {};
}

struct DsdStream::State {
    DsdSpec info;
    QFile file;
    Interrupt stop;
    QString problem;
    qint64 total=0,pos=0,base=0,length=0;
    int plane=0;
    QByteArray source;
    std::vector<uint8_t> block;
    qint64 cached=-1;
    // DSDIFF frames may be variable length and interspersed with CRC chunks.
    std::vector<qint64> dstFrames;
    qint64 nextChunk=0;
    int frameSize=0;
    int unit=0,timeBase=0,packetAt=0,framesAt=0,bodyAt=0,packetCount=0,timeCount=0;
    qint64 firstSector=0,endSector=0,nextSector=0;
    QByteArray image,assembled;
    bool fail(const QString &error){problem=error;return false;}
    bool halted() const{return stop && stop();}
    QByteArray bytes(qint64 start,int n) {
        if(start<0 || start>file.size()-n || (file.pos()!=start && !file.seek(start)))return {};
        auto data=file.read(n);
        return data.size()==n?data:QByteArray{};
    }
    bool dsf() {
        auto head=bytes(0,92);
        if(head.isEmpty() || le<quint64>(head,4)!=28 || head.mid(28,4)!="fmt " ||
           le<quint64>(head,32)!=52 || le<quint32>(head,44)!=0 || head.mid(80,4)!="data")return fail("DSF · header");
        info.container="DSF";info.channels=le<quint32>(head,52);info.bitRate=le<quint32>(head,56);
        auto order=le<quint32>(head,60);
        info.bitCount=qint64(le<quint64>(head,64));info.lsb=order==1;
        plane=int(le<quint32>(head,72));base=92;
        auto span=le<quint64>(head,84);
        if((order!=1 && order!=8) || plane<1 || plane>1024*1024 || span<=12 ||
           span-12>quint64(file.size()-base))return fail("DSF · data size or bit order");
        length=qint64(span-12);
        return true;
    }
    bool dff() {
        info.container="DSDIFF";
        auto root=bytes(0,16);
        if(root.isEmpty() || root.mid(12,4)!="DSD ")return fail("DSDIFF · header");
        const auto n=be<quint64>(root,4);
        if(n<4 || n>quint64(file.size()-12))return fail("DSDIFF · length");
        int chunks=0;
        auto parse=[&](auto &&self,qint64 at,qint64 end,bool prop)->bool {
            while(at+12<=end && !halted()) {
                if(++chunks>16384)return false;
                auto h=bytes(at,12);if(h.isEmpty())return false;
                at+=12;
                const auto count=be<quint64>(h,4);
                if(count>quint64(end-at))return false;
                auto tag=h.first(4);
                if(prop) {
                    if(tag=="FS  " && count==4) {
                        auto data=bytes(at,4);if(data.isEmpty())return false;
                        info.bitRate=be<quint32>(data,0);
                    }
                    if(tag=="CHNL" && count>=2) {
                        auto data=bytes(at,2);if(data.isEmpty())return false;
                        info.channels=be<quint16>(data,0);
                    }
                } else if(tag=="PROP" && count>=4 && bytes(at,4)=="SND ") {
                    if(!self(self,at+4,at+qint64(count),true))return false;
                } else if(tag=="DSD " || tag=="DST ") {
                    base=at;length=qint64(count);info.dst=tag=="DST ";
                }
                at+=qint64(count+(count&1));
            }
            return !halted();
        };
        if(!parse(parse,16,qint64(n)+12,false) || !validRate(info.bitRate) || info.channels<1 || info.channels>8 ||
           length<=0)return fail("DSDIFF · properties");
        if(info.dst) {
            auto fr=bytes(base,18);
            if(fr.isEmpty() || !fr.startsWith("FRTE") || be<quint64>(fr,4)!=6 || be<quint16>(fr,16)!=75 ||
               info.channels>6)return fail("DST · frame table");
            frameSize=info.bitRate/600;
            const auto count=be<quint32>(fr,12);
            if(!count || count>length/13)return fail("DST · frame count");
            info.bitCount=qint64(count)*frameSize*8;
            nextChunk=base+18;
        } else info.bitCount=length/info.channels*8;
        return true;
    }
    bool open(const Map &track) {
        file.setFileName(str(track,"path"));
        if(!file.open(QIODevice::ReadOnly))return fail(file.errorString());
        if(integer(track,"sacdTrack")>0) {
            // Never trust sector addresses passed in via a project or playlist.
            const auto row=dsdTrack(file.fileName(),integer(track,"sacdArea"),integer(track,"sacdTrack"));
            if(row.isEmpty())return fail("SACD · track not found");
            info={2822400,integer(row,"channels"),row.value("dsdBits").toLongLong(),flag(row,"dst"),false,"Super Audio CD"};
            unit=integer(row,"isoUnit");firstSector=row.value("isoSector").toLongLong();
            endSector=std::min(file.size()/unit,firstSector+row.value("isoLength").toLongLong()+32);
            frameSize=isoFrame;timeBase=integer(row,"isoTime");
        } else {
            auto id=bytes(0,4);
            if(id=="DSD ") {if(!dsf())return false;}
            else if(id=="FRM8") {if(!dff())return false;}
            else return fail("DSD · expected DSF or DSDIFF");
        }
        if(!validRate(info.bitRate) || info.channels<1 || info.channels>8 || info.bitCount<1 ||
           info.bitCount>qint64(info.bitRate)*7*24*3600)return fail("DSD · unsupported rate, channels or duration");
        total=(info.bitCount+7)/8;
        if(!unit && !info.dst && total>length/info.channels)return fail("DSD · truncated file");
        if(plane)block.resize(size_t(plane)*info.channels);
        if(frameSize)block.resize(size_t(frameSize)*info.channels);
        if(unit || info.dst)assembled.reserve(65536);
        return seek(0);
    }
    bool dsfBlock(qint64 index) {
        if(cached==index)return true;
        const auto offset=index*plane*info.channels;
        int width=int(std::min<qint64>(plane,(length-offset)/info.channels));
        if(width<=0)return fail("DSF · missing block");
        source=bytes(base+offset,width*info.channels);
        if(source.isEmpty())return fail("DSF · read");
        const auto ptr=reinterpret_cast<const uint8_t*>(source.constData());
        for(int c=0;c<info.channels;++c) {
            auto *dst=block.data()+c;
            const auto *start=ptr+c*width;
            if(info.lsb)for(int j=0;j<width;++j)dst[j*info.channels]=reversedDsd[start[j]];
            else for(int j=0;j<width;++j)dst[j*info.channels]=start[j];
        }
        cached=index;
        return true;
    }
    bool dffFrame(qint64 index) {
        while(qint64(dstFrames.size())<=index && !halted()) {
            if(nextChunk+12>base+length)return fail("DST · missing frame");
            const auto h=bytes(nextChunk,12);
            if(h.isEmpty())return fail("DST · read");
            auto n=be<quint64>(h,4);
            if(n>quint64(base+length-nextChunk-12))return fail("DST · length");
            if(h.startsWith("DSTF")) {
                if(n<2 || n>262144)return fail("DST · frame length");
                dstFrames.push_back(nextChunk);
            }
            nextChunk+=12+qint64(n+(n&1));
        }
        if(halted())return false;
        auto ptr=dstFrames[size_t(index)];
        auto h=bytes(ptr,12);
        if(h.isEmpty() || be<quint64>(h,4)>262144)return fail("DST · header");
        auto data=bytes(ptr+12,int(be<quint64>(h,4)));
        if(!decodeDst(data,block.data(),frameSize,info.channels))return fail("DST · unsupported or invalid frame");
        cached=index;
        return true;
    }
    // Binary search only reads timecodes, avoiding a full scan of long images.
    void locate(int target) {
        qint64 left=firstSector,right=endSector;
        while(right-left>128 && !halted()) {
            qint64 mid=left+(right-left)/2;
            int time=-1;
            for(int j=0;j<32 && mid+j<right;++j) {
                auto page=sector(file,unit,mid+j);
                if(page.isEmpty())break;
                int count=u8(page,0)>>5;
                if(((u8(page,0)>>2)&7)>0){time=timeCode(page,1+count*2);break;}
            }
            if(time<0)break;
            if(time<target)left=mid;
            else right=mid;
        }
        nextSector=std::max(firstSector,left-32);
        packetAt=packetCount=0;
        cached=-1;
    }
    bool sacdFrame(qint64 index) {
        const int target=int(index)+timeBase;
        if(index!=cached+1 || nextSector<firstSector)locate(target);
        assembled.clear();
        bool collecting=false;
        while(!halted()) {
            if(packetAt==packetCount) {
                if(nextSector>=endSector)break;
                image=sector(file,unit,nextSector++);
                if(image.isEmpty())return fail("SACD · short sector");
                int flags=u8(image,0);
                packetCount=flags>>5;timeCount=(flags>>2)&7;
                packetAt=framesAt=0;
                if(!packetCount)continue;
                if(bool(flags&1)!=info.dst || timeCount>packetCount)return fail("SACD · unsupported audio sector");
                bodyAt=1+packetCount*2+timeCount*(info.dst?4:3);
            }
            int p=be<quint16>(image,1+packetAt*2),size=p&2047;
            int type=(p>>11)&7;
            if(bodyAt+size>2048)return fail("SACD · packet length");
            if(type==2 && (p&0x8000)) {
                if(collecting)break; // Leave the next frame header for the next call.
                if(framesAt>=timeCount)return fail("SACD · missing timecode");
                int time=timeCode(image,1+packetCount*2+framesAt*(info.dst?4:3));
                if(time<0 || time>target)return fail("SACD · frame timing");
                collecting=time==target;++framesAt;
            }
            if(type==2 && collecting) {
                if(assembled.size()+size>65536)return fail("SACD · frame too large");
                assembled.append(image.constData()+bodyAt,size);
            }
            bodyAt+=size;++packetAt;
            if(!info.dst && assembled.size()==qsizetype(block.size()))break;
        }
        if(halted())return false;
        if(info.dst) {
            if(!decodeDst(assembled,block.data(),frameSize,info.channels))return fail("SACD · invalid or unsupported DST frame");
        } else {
            if(assembled.size()!=qsizetype(block.size()))return fail("SACD · incomplete DSD frame");
            std::memcpy(block.data(),assembled.constData(),block.size());
        }
        cached=index;
        return true;
    }
    bool seek(qint64 frame) {
        if(frame<0 || frame>total)return fail("DSD · position");
        pos=frame;problem.clear();
        if(!plane && !frameSize && !file.seek(base+pos*info.channels))return fail(file.errorString());
        return true;
    }
    int read(uint8_t *dst,int n) {
        if(!problem.isEmpty() || !dst || n<=0 || halted())return 0;
        n=int(std::min<qint64>(total-pos,n));
        const int width=info.channels;
        int done=0;
        if(!plane && !frameSize) {
            qint64 took=file.read(reinterpret_cast<char*>(dst),qint64(width)*n);
            if(took!=qint64(width)*n){fail("DSDIFF · short data");return 0;}
            done=n;pos+=n;
        } else {
            const int span=plane?plane:frameSize;
            while(done<n && !halted()) {
                auto id=pos/span;
                if(cached!=id && !(plane?dsfBlock(id):unit?sacdFrame(id):dffFrame(id)))break;
                int start=int(pos%span),take=std::min(n-done,span-start);
                std::copy_n(block.data()+start*width,take*width,dst+done*width);
                pos+=take;done+=take;
            }
        }
        // Bits outside sample_count are transport padding, not audio.
        if(done && pos==total && info.bitCount%8) {
            const int keep=255<<(8-info.bitCount%8);
            for(int c=0;c<width;++c) {
                auto &v=dst[(done-1)*width+c];
                v=uint8_t((v&keep)|(0x69&~keep));
            }
        }
        return done;
    }
};
DsdStream::DsdStream():d(std::make_unique<State>()){}
DsdStream::~DsdStream()=default;
bool DsdStream::open(const Map &track,Interrupt stop) {
    d=std::make_unique<State>();d->stop=std::move(stop);
    return d->open(track);
}
bool DsdStream::seek(qint64 frame){return d->seek(frame);}
int DsdStream::read(uint8_t *out,int n){return d->read(out,n);}
const DsdSpec &DsdStream::spec() const{return d->info;}
QString DsdStream::error() const{return d->problem;}
}

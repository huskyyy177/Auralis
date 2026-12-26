#include "Dsd.h"
#include "AsioPort.h"
#include "Catalog.h"
#include "Wasapi.h"
#include <QtEndian>

using namespace audio;
namespace {
void put(QByteArray &b,int off,quint32 n){qToBigEndian(n,b.data()+off);}
void small(QByteArray &b,int off,quint16 n){qToBigEndian(n,b.data()+off);}
void put64(QByteArray &b,int off,quint64 n){qToBigEndian(n,b.data()+off);}
void little(QByteArray &b,int off,quint32 n){qToLittleEndian(n,b.data()+off);}
void little64(QByteArray &b,int off,quint64 n){qToLittleEndian(n,b.data()+off);}
QByteArray dsfSignal(int speed,QByteArray &plain) {
    const int rate=speed*44100,n=rate/40;
    constexpr int block=4096;
    const int total=((n+block-1)/block)*block;
    QByteArray file(92+2*total,0);
    file.replace(0,4,"DSD ");little64(file,4,28);little64(file,12,file.size());
    file.replace(28,4,"fmt ");little64(file,32,52);little(file,40,1);
    little(file,48,2);little(file,52,2);little(file,56,rate);little(file,60,1);
    little64(file,64,n*8);little(file,72,block);
    file.replace(80,4,"data");little64(file,84,12+2*total);
    plain.resize(n*2);
    // First-order one-bit modulator with an exact 1 kHz, 0.25 peak test tone.
    double error=0;
    for(int i=0;i<n;++i) {
        int bits=0;
        for(int k=0;k<8;++k) {
            error+=.25*std::sin(tau*1000*(i*8+k)/rate);
            bool high=error>=0.;
            bits=(bits<<1)|int(high);error-=high?1.:-1.;
        }
        int off=92+(i/block)*block*2+i%block;
        file[off]=char(reversedDsd[bits]);file[off+block]=char(reversedDsd[bits^255]);
        plain[2*i]=char(bits);plain[2*i+1]=char(bits^255);
    }
    return file;
}
QByteArray chunk(const char *id,QByteArray data) {
    QByteArray b(12,0);
    b.replace(0,4,id);put64(b,4,data.size());
    if(data.size()%2)data.append(char(0));
    return b+data;
}
QByteArray interchange(const QByteArray &payload,bool compressed) {
    QByteArray fs(4,0),ch(2,0);
    put(fs,0,2822400);small(ch,0,2);
    auto prop=chunk("PROP",QByteArray("SND ")+chunk("FS  ",fs)+chunk("CHNL",ch+"SLFTSRGT")+
        chunk("CMPR",QByteArray(compressed?"DST ":"DSD ")+char(0)));
    auto body=QByteArray("DSD ")+chunk("FVER",QByteArray("\1\5\0\0",4))+prop+chunk(compressed?"DST ":"DSD ",payload);
    return chunk("FRM8",body);
}
void tc(QByteArray &b,int pos,int tick) {
    b[pos]=char(tick/4500);b[pos+1]=char((tick/75)%60);b[pos+2]=char(tick%75);
}
QByteArray disc() {
    // Two tracks in the stereo area, one track in the six-channel area.
    // The latter carries DST frames in their lossless uncompressed mode.
    QByteArray img(550*2048,0);
    img.replace(510*2048,8,"SACDMTOC");
    put(img,510*2048+64,520);put(img,510*2048+72,528);
    img.replace(511*2048,8,"SACDText");small(img,511*2048+16,64);
    img.replace(511*2048+64,4,"Test");
    for(int a=0;a<2;++a) {
        int ptr=(a?528:520)*2048;
        img.replace(ptr,8,a?"MULCHTOC":"TWOCHTOC");
        small(img,ptr+10,4);img[ptr+20]=4;img[ptr+21]=a?0:2;
        img[ptr+32]=a?6:2;img[ptr+69]=a?1:2;
        img.replace(ptr+2048,8,"SACDTRL1");img.replace(ptr+4096,8,"SACDTRL2");
        img.replace(ptr+6144,8,"SACDTTxt");small(img,ptr+6152,64);
        img[ptr+6208]=1;img[ptr+6212]=1;img[ptr+6213]=32;img.replace(ptr+6214,5,"Probe");
        for(int j=0;j<(a?1:2);++j) {
            const int start=img.size()/2048,frames=a?2:j?3:31,offset=75+(j?31:0);
            for(int i=0;i<frames;++i) {
                QByteArray data(4704*(a?6:2),char(17+i+(j?32:0)));
                if(a)data.prepend(char(0));
                bool first=true;
                while(data.size()) {
                    QByteArray page(2048,0);
                    int header=3+(first?(a?4:3):0),length=std::min(2048-header,int(data.size()));
                    page[0]=char(32+(first?4:0)+a);
                    small(page,1,(first?0x9000:0x1000)+length);
                    if(first)tc(page,3,offset+i);
                    page.replace(header,length,data.left(length));img.append(page);data.remove(0,length);first=false;
                }
            }
            put(img,ptr+2048+8+j*4,start);put(img,ptr+2048+1028+j*4,img.size()/2048-start);
            tc(img,ptr+4096+8+j*4,offset);tc(img,ptr+4096+1028+j*4,frames);
        }
    }
    return img;
}
}
void inspectDsd(const QString &dir,const QString &only) {
    auto check=[](bool ok,QString label,QString value={}){
        qInfo().noquote()<<(ok?"PASS":"FAIL")<<label<<value;
    };
    auto wanted=[&](QString name){return only.isEmpty() || name==only;};
    QTemporaryDir test(dir+"/dsd-XXXXXX");
    if(!test.isValid()){check(false,"DSD temporary folder");return;}
    for(int speed:{64,128,256,512})if(wanted(QString::number(speed))) {
        auto path=test.filePath(QString("DSD%1.dsf").arg(speed));
        QByteArray expected;
        auto file=dsfSignal(speed,expected);
        QString err;
        if(!writeBytes(path,file)){check(false,"DSF write");continue;}
        auto t=probeFile(path,&err);
        DsdStream s;QByteArray data(expected.size()+20,0);
        bool opened=s.open(t);
        auto received=opened?s.read(reinterpret_cast<uint8_t*>(data.data()),int(expected.size()/2)+10):0;
        check(received*2==expected.size() && data.first(expected.size())==expected && integer(t,"bits")==1 && integer(t,"dsdSpeed")==speed,
            QString("DSF DSD%1 deinterleave, LSB, padded tail").arg(speed),QString::number(received)+" byte frames "+s.error()+err);
        int pcmRate=speed==64?88200:speed==128?352800:176400;
        double gain=speed==256?6.:0.;
        setDsdOptions(t,{{"dsdPcmRate",pcmRate},{"dsdGain",gain},{"dsdLowpass",speed==128?70000:30000}});
        int outputRate=speed==512?48000:pcmRate;
        QElapsedTimer clock;clock.start();
        Reader r;
        int total=outputRate/5;
        Samples pcm(2*total+18);
        int n=r.open(t,outputRate)?r.read(pcm.data(),total+9):0;
        double sq=0.,opp=0.;int begin=outputRate/25;
        for(int i=begin;i<n-begin;++i){sq+=pcm[2*i]*double(pcm[2*i]);opp=std::max(opp,std::abs(double(pcm[2*i]+pcm[2*i+1])));}
        double level=db(std::sqrt(2*sq/std::max(1,n-2*begin)));
        double ms=clock.nsecsElapsed()/1.e6;
        int seekTo=outputRate*3/40;
        Samples excerpt(222);
        bool seekOk=r.seek(double(seekTo)/outputRate) && r.read(excerpt.data(),111)==111;
        double error=0.;
        for(int i=0;seekOk && i<222;++i)error=std::max(error,std::abs(double(excerpt[i]-pcm[2*seekTo+i])));
        check(n==total && std::abs(level-(-12.0411998+gain))<.01 && opp<.00001 && seekOk && error<.000005,
              QString("DSD%1 to PCM %2 Hz").arg(speed).arg(outputRate),
              QString("%1 frames, %2 dBFS, opposite %3, seek %4, %5 ms ").arg(n).arg(level,0,'f',7).arg(opp).arg(error).arg(ms,0,'f',2)+r.error());
    }
    if(wanted("dop")) {
        const uint8_t bytes[]={0x01,0x23,0x45,0x67,0x89,0xAB,0xCD,0xEF,0xA1,0x33,0x45,0x88};
        bool marker=false;
        int32_t pcm[8]{};
        packDop(pcm,bytes,1,2,marker);packDop(pcm+2,bytes+4,2,2,marker);packDop(pcm+6,bytes,1,2,marker,true);
        uint8_t transport[24];
        packPcm(transport,pcm,8,3);
        const uint8_t expected[]={0x45,1,5,0x67,0x23,5,0xCD,0x89,0xFA,0xEF,0xAB,0xFA,0x45,0xA1,5,0x88,0x33,5,0x69,0x69,0xFA,0x69,0x69,0xFA};
        check(!marker && !std::memcmp(expected,transport,sizeof expected),"DoP payload, marker continuity, mute");
        check(!canPassDsd({},1) && !canPassDsd({{"device","fake"}},1) && !canPassDsd({{"device","asio:x"},{"exclusive",true}},1)
              && !canPassDsd({{"device","fake"}},2) && canPassDsd({{"device","asio:x"}},2),"DSD explicit backend guard");
        check(AsioPort::inspectDsd(),"Native DSD LSB + MSB ASIO mock, ring wrap, mute, underrun");
    }
    if(wanted("dff") || only=="dst") {
        QByteArray plain(9408,0);
        for(int i=0;i<plain.size();++i)plain[i]=char(i*37);
        std::vector<uint8_t> block(9408);
        if(only!="dst") {
        auto path=test.filePath("stereo.dff");
        writeBytes(path,interchange(plain,false));
        auto track=probeFile(path);
        DsdStream s;
        check(integer(track,"dsdSpeed")==64 && s.open(track) && s.seek(4567) && s.read(block.data(),1000)==137 &&
            !std::memcmp(block.data(),plain.constData()+4567*2,274),"DSDIFF MSB seek and end",s.error());
        }
        QByteArray frte(6,0);put(frte,0,2);small(frte,4,75);
        // A valid coded single segment. Zero FIR and half probabilities with
        // zero range code emit only ones. These bytes never leave this test.
        // Allow the 46-bit header and the 12-bit arithmetic code register.
        QByteArray coded(9408+8,0);
        QString prefix="11111100" "00000000" "000000000" "0000010" "1111111" "1111111" "0";
        for(int i=0;i<prefix.size();++i)if(prefix[i]=='1')coded[i/8]=char(quint8(coded[i/8])|(128>>(i%8)));
        auto dp=test.filePath("coded.dff");
        writeBytes(dp,interchange(chunk("FRTE",frte)+chunk("DSTF",QByteArray(1,0)+plain)+chunk("DSTF",coded),true));
        DsdStream dst;
        bool ok=dst.open({{"path",dp}}) && dst.read(block.data(),4704)==4704 && !std::memcmp(block.data(),plain.constData(),9408);
        int got=dst.read(block.data(),4704);
        int diff=int(std::count_if(block.begin(),block.end(),[](auto x){return x!=255;}));
        check(ok && got==4704 && !diff,"DSDIFF FRTE, uncompressed and arithmetic-coded DST",
            QString("escape %1, frames %2, mismatch %3 ").arg(ok).arg(got).arg(diff)+dst.error());
    }
    if(wanted("iso")) {
        auto path=test.filePath("Album.iso");
        writeBytes(path,disc());
        QStringList errors;auto tracks=expandSource(path,errors);
        if(tracks.size()!=3) {check(false,"SACD ISO track count",errors.join(","));return;}
        const auto a=tracks[0].toMap(),b=tracks[1].toMap(),c=tracks[2].toMap();
        check(integer(a,"channels")==2 && str(a,"title")=="Probe" && str(b,"album")=="Test" && integer(c,"channels")==6,
              "SACD TOC, titles, 2ch / 6ch",str(a,"title"));
        DsdStream s;std::vector<uint8_t> block(2*6*4704);
        bool ok=s.open(a) && s.seek(28*4704+44) && s.read(block.data(),5000)==5000 && block[0]==45 && block[2*(4704-44)]==46;
        check(ok && s.open(b) && s.read(block.data(),4704*4)==4704*3 && block[0]==49,"SACD sector lookup and track boundary",s.error());
        check(s.open(c) && s.read(block.data(),4704*2)==4704*2 && block[0]==17 && block.back()==18,"SACD multichannel DST assembly",s.error());
        auto list=test.filePath("One.m3u8");
        writeBytes(list,"#EXTM3U\n#AURALIS-SACD:1/2\n#EXTINF:1,Track\nAlbum.iso\n");
        auto items=expandSource(list,errors);
        check(items.size()==1 && integer(items.first().toMap(),"sacdTrack")==2,"SACD playlist identity");
    }
}

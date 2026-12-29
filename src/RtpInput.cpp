#include "RtpInput.h"
#include <QtEndian>
#include <cstring>

namespace audio {
bool RtpInput::open(const Map &source,Interrupt stop) {
    interrupted=std::move(stop);
    const QUrl url(str(source,"path"));
    rate=integer(source,"rawRate");channels=integer(source,"rawChannels");bits=integer(source,"rawBits",16);
    auto name=url.host();
    if(name.isEmpty())name="0.0.0.0";
    if(name=="localhost")name="127.0.0.1";
    QHostAddress address(name);
    if(address.isNull() || url.port()<=0 || rate<8000 || rate>384000 || channels<1 || channels>2 || (bits!=16 && bits!=24)) {
        error="RTP · IP / port / L16 / L24";return false;
    }
    auto group=address.isMulticast();
    const auto wildcard=address.protocol()==QAbstractSocket::IPv6Protocol?QHostAddress::AnyIPv6:QHostAddress::AnyIPv4;
    if(!socket.bind(group?QHostAddress(wildcard):address,quint16(url.port()),group?QUdpSocket::ShareAddress:QUdpSocket::DontShareAddress)
        || (group && !socket.joinMulticastGroup(address))) {
        error="RTP · "+socket.errorString();return false;
    }
    socket.setSocketOption(QAbstractSocket::ReceiveBufferSizeSocketOption,1024*1024);
    stats.sequence=true;
    origin.start();silence.start();
    return true;
}
bool RtpInput::acceptPacket(const QByteArray &data) {
    const auto *b=reinterpret_cast<const quint8*>(data.constData());
    int length=int(data.size());
    if(length<12 || (b[0]>>6)!=2)return false;
    int type=b[1]&127;
    // PT 10/11 are static 44.1 kHz stereo/mono. Dynamic payloads
    // use the rate and channel count selected in the stream dialog.
    if(type<96 && (packed24() || (type!=10 && type!=11)))return false;
    if((type==10 || type==11) && (rate!=44100 || channels!=(type==10?2:1)))return false;
    int header=12+4*(b[0]&15);
    if(header>length)return false;
    if(b[0]&16) {
        if(header+4>length)return false;
        header+=4+4*int(qFromBigEndian<quint16>(b+header+2));
        if(header>length)return false;
    }
    if(b[0]&32) {
        int padding=b[length-1];
        if(padding<1 || padding>length-header)return false;
        length-=padding;
    }
    int n=length-header;
    const int width=bits/8;
    if(n<=0 || n%(channels*width))return false;
    auto src=qFromBigEndian<quint32>(b+8);
    auto sequence=qFromBigEndian<quint16>(b+2);
    auto timestamp=qFromBigEndian<quint32>(b+4);
    const double now=origin.nsecsElapsed()*.000000001;
    if(payloadType<0) {
        expected=sequence;sender=src;payloadType=type;
    } else {
        if(src!=sender || type!=payloadType)return false;
        const auto delta=(now-arrival)*rate-qint32(timestamp-stamp);
        jitter+=(std::abs(delta)-jitter)/16.;
        stats.jitterMs=1000.*jitter/rate;
    }
    stamp=timestamp;arrival=now;
    qint64 serial=expected+qint16(sequence-quint16(expected));
    if(serial<expected || ahead.contains(serial)) {++stats.late;return true;}
    if(serial-expected>128) {
        stats.lost+=serial-expected-ahead.size();
        ahead.clear();expected=serial;gap.invalidate();
    }
    ++stats.packets;
    QByteArray samples(n/width*(packed24()?4:2),Qt::Uninitialized);
    if(packed24()) {
        // RFC 3190: signed, packed big-endian L24. Left-align in S32 so
        // swresample uses the same full scale for negative and positive PCM.
        for(int i=0;i<n/3;++i) {
            const auto *p=b+header+i*3;
            const quint32 word=quint32(p[0])<<24 | quint32(p[1])<<16 | quint32(p[2])<<8;
            std::memcpy(samples.data()+4*i,&word,4);
        }
    } else qFromBigEndian<qint16>(b+header,n/2,samples.data());
    ahead.insert(serial,std::move(samples));silence.restart();
    return true;
}
bool RtpInput::next() {
    while(!interrupted || !interrupted()) {
        if(!ahead.isEmpty()) {
            if(ahead.firstKey()==expected) {
                block=ahead.take(expected++);
                previousSize=int(block.size());gap.invalidate();
                return true;
            }
            if(!gap.isValid())gap.start();
            if(ahead.size()>=3 || gap.elapsed()>=35) {
                ++expected;++stats.lost;
                block.fill(0,previousSize?previousSize:ahead.first().size());
                return true;
            }
        }
        if(silence.elapsed()>12000) {error=packed24()?"RTP · L24 timeout":"RTP · L16 timeout";return false;}
        if(!socket.hasPendingDatagrams() && !socket.waitForReadyRead(ahead.isEmpty()?25:4))continue;
        qint64 bytesPending=socket.pendingDatagramSize();
        if(bytesPending<0)continue;
        QByteArray packet(int(std::min<qint64>(bytesPending,65536)),Qt::Uninitialized);
        auto got=socket.readDatagram(packet.data(),packet.size());
        if(got<0){error="RTP · "+socket.errorString();return false;}
        packet.resize(got);
        bytes+=got;
        if(!acceptPacket(packet))++stats.malformed;
    }
    return false;
}
}

#pragma once
#include "Audio.h"
#include <QtNetwork/QUdpSocket>
namespace audio {
// Explicit RTP/L16 and RTP/L24 receiver. Encoded RTP and other stream formats go to
// libavformat. Release reordered audio on a short packet/time threshold.
class RtpInput {
public:
    bool open(const Map &source,Interrupt interrupted);
    bool next();
    bool packed24() const {return bits==24;}
    int frames() const {return int(block.size())/((packed24()?4:2)*channels);}
    QByteArray block;
    QString error;
    StreamStats stats;
    qint64 bytes=0;
private:
    QUdpSocket socket;
    Interrupt interrupted;
    int rate=0,channels=0,bits=16,previousSize=0,payloadType=-1;
    quint32 sender=0,stamp=0;
    qint64 expected=0;
    double jitter=0,arrival=0;
    QElapsedTimer origin,silence,gap;
    QMap<qint64,QByteArray> ahead;
    bool acceptPacket(const QByteArray &data);
};
}

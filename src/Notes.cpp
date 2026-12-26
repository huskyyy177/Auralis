#include "Notes.h"
#include "Spectral.h"
#include <QtEndian>

namespace audio {
namespace {
constexpr int sampleRate=22050,hop=256,keys=88,firstMidi=21;
constexpr int window=43844,margin=15,kept=172-2*margin,advance=kept*hop;
constexpr int scaleBins=keys*3;

QString noteName(int midi) {
    static const QStringList names={"C","C#","D","D#","E","F","F#","G","G#","A","A#","B"};
    return names.at(midi%12)+QString::number(midi/12-1);
}
double pitchHz(int midi,double cents) {return 440.*std::exp2((midi-69+cents*.01)/12.);}
struct Active {
    int64_t start=-1,last=-1;
    int hits=0;
    double energy=0,detune=0,spectralCents=0,spectralWeight=0;
    float previousOnset=0;
};
// Online hysteresis avoids materializing the full 88+88+264 logits per frame.
// Keep an active key across brief drops in confidence, but split reattacks.
struct Tracker {
    NoteEvents &result;
    double gate,minDuration,attack;
    std::array<Active,keys> active{};
    void finish(int k,double limit) {
        auto &key=active[k];
        if(key.hits && key.energy>0) {
            double start=key.start/double(sampleRate);
            double end=std::min(limit,(key.last+hop)/double(sampleRate));
            if(end-start>=minDuration && key.hits*hop>=sampleRate*minDuration*.65) {
                if(result.events.size()>=1000000)throw std::runtime_error("Basic Pitch · choose a shorter range");
                float mean=float(key.energy/key.hits);
                const double shift=key.spectralWeight>0?key.spectralCents/key.spectralWeight:key.detune/key.energy;
                result.events.push_back({start,end,mean,float(shift),firstMidi+k,std::clamp(qRound(127*mean),1,127)});
            }
        }
        key={};
    }
    void frame(qint64 pos,const float *p,const float *onset,const float *contour,const Spectrum *spectrum) {
        for(int k=0;k<keys;++k) {
            auto &v=active[k];
            const bool hit=onset[k]>=attack && v.previousOnset<attack;
            if(v.start>=0 && (pos>v.last+5*hop || (hit && pos-v.start>=minDuration*sampleRate)))
                finish(k,pos/double(sampleRate));
            v.previousOnset=onset[k];
            if(p[k]<gate)continue;
            if(v.start<0) {
                if(!hit && p[k]<std::min(.97,gate+.12))continue;
                v.start=pos;
            }
            v.last=pos;
            ++v.hits;
            v.energy+=p[k];
            double mass=0,moment=0;
            for(int j=std::max(0,k*3-1);j<=std::min(scaleBins-1,k*3+1);++j) {
                const double weight=double(contour[j])*contour[j];
                mass+=weight;moment+=(j-3*k)*weight;
            }
            if(mass>1.e-8)v.detune+=p[k]*moment/mass*(100./3.);
            if(spectrum) {
                // Salience bins are 33 1/3 cents apart. Refine against a
                // resolved local fundamental, rejecting slopes and sidelobes.
                const auto &a=spectrum->values;
                const double ref=pitchHz(k+firstMidi,0),bin=ref*spectrum->size/sampleRate;
                const int peak=spectrum->maxBin(int(bin*.969),int(std::ceil(bin*1.032))+1);
                if(peak<2 || peak+2>=int(a.size()) || a[peak]<1.e-6f ||
                   a[peak]<a[peak-1] || a[peak]<=a[peak+1])continue;
                const auto hz=spectrum->peakHz(sampleRate,peak,peak+1);
                const double cents=1200.*std::log2(hz/ref);
                if(std::abs(cents)<=50.) {
                    const double w=p[k]*a[peak]*a[peak];
                    v.spectralWeight+=w;v.spectralCents+=w*cents;
                }
            }
        }
    }
};
void variableLength(QByteArray &out,quint32 n) {
    unsigned char bytes[4];int i=0;
    bytes[i++]=n&127;
    while((n>>=7)>0 && i<4)bytes[i++]=128|(n&127);
    while(i)out.append(char(bytes[--i]));
}
void midiEventDelta(QByteArray &out,qint64 ticks) {
    // SMF limits one delta to four bytes. A zero-length text event can span
    // an exceptionally long stretch of silence without moving any note.
    constexpr qint64 maxDelta=0xfffffff;
    while(ticks>maxDelta) {
        variableLength(out,maxDelta);
        out.append("\xff\x01\x00",3);ticks-=maxDelta;
    }
    variableLength(out,quint32(ticks));
}
QByteArray toMidi(const std::vector<NoteEvent> &events,double length) {
    // Format 0, one channel, 960 PPQ at 120 BPM. Fixed tempo preserves time
    // in seconds without inventing a tempo map for rubato or speech.
    constexpr int ticks=1920;
    struct Mark {qint64 time;int key,velocity;};
    std::vector<Mark> points;
    points.reserve(2*events.size());
    for(auto &n:events) {
        const auto a=qRound64(n.start*ticks);
        points.push_back({a,n.midi,n.velocity});
        points.push_back({std::max<qint64>(a+1,qRound64(n.end*ticks)),n.midi,0});
    }
    std::sort(points.begin(),points.end(),[](const Mark &a,const Mark &b){
        if(a.time!=b.time)return a.time<b.time;
        if(a.velocity!=b.velocity)return a.velocity<b.velocity; // release before reattack
        return a.key<b.key;
    });
    QByteArray track("\x00\xff\x51\x03\x07\xa1\x20",7);
    qint64 previous=0;
    for(auto &p:points) {
        midiEventDelta(track,p.time-previous);previous=p.time;
        track.append(char(p.velocity?0x90:0x80)).append(char(p.key)).append(char(p.velocity));
    }
    midiEventDelta(track,std::max<qint64>(0,qRound64(length*ticks)-previous));
    track.append("\xff\x2f\x00",3);
    QByteArray file("MThd\x00\x00\x00\x06\x00\x00\x00\x01\x03\xc0MTrk",18);
    auto size=qToBigEndian<quint32>(quint32(track.size()));
    file.append(reinterpret_cast<const char*>(&size),4).append(track);
    return file;
}
}
Map NoteEvents::summary() const {
    int low=127,high=0;
    for(const auto &n:events){low=std::min(low,n.midi);high=std::max(high,n.midi);}
    return {{"id",id},{"title",title},{"from",origin},{"length",length},{"count",int(events.size())},
            {"range",events.empty()?QString():noteName(low)+" – "+noteName(high)}};
}
Map NoteEvents::at(int i) const {
    if(i<0 || i>=int(events.size()))return {};
    const auto &n=events[i];
    return {{"midi",n.midi},{"name",noteName(n.midi)},{"hz",pitchHz(n.midi,n.cents)},{"velocity",n.velocity},
            {"start",origin+n.start},{"end",origin+n.end},{"score",n.score},{"cents",n.cents}};
}
bool NoteEvents::save(const QString &path,bool midi) const {
    if(events.empty() || path.isEmpty())return false;
    if(midi)return writeBytes(path,toMidi(events,length));
    QSaveFile file(path);
    if(!file.open(QIODevice::WriteOnly))return false;
    QTextStream text(&file);
    text.setRealNumberNotation(QTextStream::FixedNotation);text.setRealNumberPrecision(6);
    text<<"source_start_s,source_end_s,start_s,end_s,midi,note,velocity,note_activation,estimated_hz,estimated_cents\n";
    for(const auto &n:events)text<<origin+n.start<<','<<origin+n.end<<','<<n.start<<','<<n.end<<','<<n.midi
        <<','<<noteName(n.midi)<<','<<n.velocity<<','<<n.score<<','<<pitchHz(n.midi,n.cents)<<','<<n.cents<<'\n';
    text.flush();
    return text.status()==QTextStream::Ok && file.commit();
}
NotePtr detectNotes(const Map &track,const Map &opts,const JobPtr &job,const PitchNetwork &infer) {
    auto result=std::make_shared<NoteEvents>();
    result->id=str(track,"id");result->title=str(track,"title");
    const double duration=number(track,"duration");
    const double start=result->origin=bounded(opts,"from",0,0,duration);
    const double length=bounded(opts,"length",0,0,duration-start);
    const qint64 expected=qRound64((length>0?length:duration-start)*sampleRate);
    const qint64 limit=length>0?expected:std::numeric_limits<qint64>::max();
    Reader input;
    if(!input.open(track,sampleRate,start,[job]{return job->stop();},1))
        throw std::runtime_error(input.error().toStdString());
    Tracker tracker{*result,bounded(opts,"threshold",.3,.1,.85),bounded(opts,"minimum",128,30,1200)/1000.,.5};
    Samples data(window);
    constexpr int span=4096;
    Spectrum fine(16384,4);
    for(int i=0;i<span;++i)fine.win[i]=float(.5-.5*std::cos(tau*i/span));
    fine.norm=4./span;
    qint64 consumed=0,origin=0;
    int held=margin*hop;
    while(!job->checkpoint()) {
        const int want=int(std::min<qint64>(window-held,limit-consumed));
        int read=0;
        while(read<want && !job->checkpoint()) {
            int n=input.read(data.data()+held+read,std::min(8192,want-read));
            if(n<=0)break;
            read+=n;
        }
        if(job->stop())return {};
        if(!input.error().isEmpty())throw std::runtime_error(input.error().toStdString());
        consumed+=read;
        if(origin>=consumed)break;
        std::fill(data.begin()+held+read,data.end(),0.f);
        // Advance by an integer count of STFT hops. This keeps timestamps
        // aligned to decoded samples over long inputs and across chunk seams.
        const auto prediction=infer(data);
        for(int j=0;j<kept && origin+j*hop<consumed;++j) {
            auto i=j+margin;
            if(j%4==0)fine.measure(data.data()+i*hop-span/2,1,span);
            tracker.frame(origin+j*hop,prediction.frames.data()+i*keys,prediction.onsets.data()+i*keys,
                          prediction.contours.data()+i*scaleBins,j%4==0?&fine:nullptr);
        }
        origin+=advance;
        job->percent=std::min(99,int(99.*origin/std::max<qint64>(1,expected)));
        if(origin>=consumed && (read<want || consumed==limit))break;
        held=window-advance;
        std::memmove(data.data(),data.data()+advance,held*sizeof(float));
    }
    if(job->stop())return {};
    if(!consumed)throw std::runtime_error("Basic Pitch · no samples");
    result->length=consumed/double(sampleRate);
    for(int k=0;k<keys;++k)tracker.finish(k,result->length);
    std::sort(result->events.begin(),result->events.end(),[](const NoteEvent &a,const NoteEvent &b){
        return a.start==b.start?a.midi<b.midi:a.start<b.start;
    });
    return result;
}
}

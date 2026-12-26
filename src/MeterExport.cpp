#include "Studio.h"
#include <charconv>

namespace audio {
int Studio::stageMeter(const LivePtr &frame) {
    if(blind() || !frame || !frame->valid()) {
        emit message(trText("暂无可导出的仪表数据","No meter frame available"));return 0;
    }
    // UI actions capture one immutable frame before either format or path
    // selection. A frozen plot may refer to a different track altogether.
    staged=frame;
    stagedDuration=bounded(m_prefs,"historySec",8.,2.,20.);
    stageSerial=stageSerial>=1000000000?1:stageSerial+1;
    return stageSerial;
}
namespace {
struct DataWriter {
    QSaveFile file;
    QByteArray buffer;
    bool json,first=true;
    explicit DataWriter(const QString &path,bool json):file(path),json(json) {buffer.reserve(128*1024);}
    bool open(const LiveData &frame,const QString &kind,const QStringList &columns) {
        if(!file.open(QIODevice::WriteOnly))return false;
        if(json) {
            QJsonObject head{{"instrument",kind},{"track",frame.title},{"position",frame.position},
                {"meters",QJsonObject::fromVariantMap(frame.values)},{"parameters",QJsonObject::fromVariantMap(frame.parameters)},
                {"columns",QJsonArray::fromStringList(columns)}};
            buffer=QJsonDocument(head).toJson(QJsonDocument::Compact);
            buffer.chop(1);buffer+=",\"rows\":[\n";
        } else {
            buffer="\xEF\xBB\xBF";buffer+=columns.join(',').toUtf8();buffer+="\r\n";
        }
        return true;
    }
    bool flush() {
        bool success=file.write(buffer)==buffer.size();
        buffer.resize(0);
        return success;
    }
    bool append(const std::vector<double> &row) {
        if(json) {if(!first)buffer+=",\n";buffer+='[';}
        first=false;
        char tmp[48];
        for(size_t k=0;k<row.size();++k) {
            if(k)buffer+=',';
            if(!std::isfinite(row[k])) {if(json)buffer+="null";continue;}
            auto end=std::to_chars(tmp,tmp+sizeof(tmp),row[k],std::chars_format::general,10);
            if(end.ec!=std::errc())return false;
            buffer.append(tmp,end.ptr-tmp);
        }
        if(json)buffer+=']';else buffer+="\r\n";
        return buffer.size()<96*1024 || flush();
    }
    bool finish() {
        if(json)buffer+="\n]}\n";
        return flush() && file.commit();
    }
};
}

bool writeMeterData(const QString &path,const QString &kind,const LivePtr &frame,double historySeconds,bool json,const JobPtr &job) {
    if(!frame || !frame->valid() || frame->rate<=0 || frame->n<2)return false;
    const auto &d=*frame;
    const bool matrix=kind=="spectrogram" || kind=="waterfall" || kind=="surface";
    const bool timeline=matrix || kind=="loudness";
    const bool pcm=kind=="phase" || kind=="scope";
    const int n=d.n,rate=d.rate;
    QStringList columns;
    size_t first=0,count=1;
    if(timeline) {
        if(d.history.empty())return false;
        const auto end=d.history.back().seconds;
        while(first+1<d.history.size() && d.history[first].seconds<end-historySeconds)++first;
        count=d.history.size()-first;
        if(matrix) {
            columns<<"relative_s";
            int size=int(d.history.back().bands.size());
            if(size<2)return false;
            for(int i=0;i<size;++i)
                columns<<QString::number(40.*std::expm1(std::log1p(rate/80.)*i/(size-1)),'f',5)+"_Hz_dBFS";
        } else columns<<"relative_s"<<"momentary_LUFS"<<"shortTerm_LUFS"<<"rms_dBFS"<<"peak_dBFS";
    } else if(kind=="spectrum") {
        columns<<"Hz"<<"dBFS"<<"hold_dBFS"<<"right_dBFS"<<"raw_dBFS";
        count=std::min({d.spectrum.size(),d.hold.size(),d.right.size(),d.before.size()});
    } else if(pcm) {
        columns<<"relative_s"<<"left_FS"<<"right_FS"<<"mid_FS"<<"side_FS";
        count=d.wave.size()/2;
    } else if(kind=="rta") {
        columns<<"center_Hz"<<"dBFS";count=std::min(d.centers.size(),d.octaves.size());
    } else if(kind=="freqhist") {
        columns<<"from_Hz"<<"to_Hz"<<"dBFS";count=d.frequencies.size();
    } else if(kind=="ampHist") {
        columns<<"amplitude_FS"<<"samples";count=d.amplitude.size();
    } else {
        for(auto it=d.values.cbegin();it!=d.values.cend();++it)
            if(it->typeId()!=QMetaType::QString && it->canConvert<double>())columns.append(it.key());
    }
    DataWriter file(path,json);
    if(!count || columns.isEmpty() || !file.open(d,kind,columns))return false;
    std::vector<double> row;
    row.reserve(columns.size());
    for(size_t i=0;i<count;++i) {
        if((i%(matrix?8:512))==0) {
            if(job->checkpoint())return false;
            job->percent=int(99*i/count);
        }
        row.clear();
        if(timeline) {
            const auto &h=d.history[first+i];
            const double time=h.seconds-d.history.back().seconds;
            if(matrix) {
                if(h.bands.size()+1!=columns.size())return false;
                row.push_back(time);
                row.insert(row.end(),h.bands.cbegin(),h.bands.cend());
            } else row={time,h.moment,h.shortTerm,h.rms,h.peak};
        } else if(kind=="spectrum")row={double(i)*rate/n,d.spectrum[i],d.hold[i],d.right[i],d.before[i]};
        else if(pcm) {
            double l=d.wave[2*i],r=d.wave[2*i+1];
            row={(double(i)-double(count)+1)/rate,l,r,.5*(l+r),.5*(l-r)};
        } else if(kind=="rta")row={d.centers[i],d.octaves[i]};
        else if(kind=="freqhist") {
            const auto hz=[n,count,rate](size_t j){return double(j*(n/2)/count)*rate/n;};
            row={hz(i),hz(i+1),d.frequencies[i]};
        } else if(kind=="ampHist")row={(double(i)-50.)/50.,d.amplitude[i]};
        else for(const auto &key:std::as_const(columns))row.push_back(number(d.values,key));
        if(!file.append(row))return false;
    }
    if(job->stop())return false;
    job->percent=100;
    return file.finish();
}
}

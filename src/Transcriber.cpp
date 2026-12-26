#define ORT_API_MANUAL_INIT
#include <onnx/onnxruntime_cxx_api.h>
#include "Transcriber.h"
#include "Inference.h"
#include "Spectral.h"
#include <array>
#include <numeric>

namespace audio {
namespace {
constexpr int rate=16000,hop=160,fftLength=400,frames=3000,samples=hop*frames,melBands=80;
constexpr int eos=50257,sot=50258,transcribeId=50359,silence=50362,timestamps=50364,tokens=51865;
constexpr double tick=.02;
[[noreturn]] void error(const QString &reason){throw std::runtime_error(("Whisper · "+reason).toStdString());}
QJsonObject configuration(const QString &name) {
    QFile file(Inference::model(name));
    if(!file.open(QFile::ReadOnly) || file.size()>16*1024*1024)error(name);
    return QJsonDocument::fromJson(file.readAll()).object();
}
// Slaney's piecewise-linear / logarithmic mel scale and area normalization.
// Whisper base uses a 30 s zero-padded window, one 400-point transform per
// 10 ms frame and drops the last center-padded frame.
struct SpeechFeatures {
    Fourier fft{fftLength};
    std::array<float,fftLength> win{},time{};
    std::array<Complex,fftLength/2+1> bins{};
    struct Tap {int mel;float weight;};
    std::array<std::vector<Tap>,fftLength/2+1> weights;
    SpeechFeatures() {
        for(int i=0;i<fftLength;++i)win[i]=float(.5-.5*std::cos(tau*i/fftLength));
        std::array<double,melBands+2> edges{};
        const double upper=15.+27.*std::log(8.)/std::log(6.4);
        for(int j=0;j<=melBands+1;++j) {
            const double m=upper*j/(melBands+1);
            edges[j]=m<15.?m*(200./3.):1000.*std::exp((m-15.)*std::log(6.4)/27.);
        }
        for(int k=0;k<=fftLength/2;++k) {
            double hz=k*double(rate)/fftLength;
            for(int j=0;j<melBands;++j) {
                auto a=edges[j],b=edges[j+1],c=edges[j+2];
                double w=std::min((hz-a)/(b-a),(c-hz)/(c-b));
                if(w>0)weights[k].push_back({j,float(2.*w/(c-a))});
            }
        }
    }
    Samples operator()(const Samples &wave,int count) {
        Samples mel(melBands*frames);
        for(int i=0;i<frames && i*hop<count+fftLength/2;++i) {
            for(int j=0;j<fftLength;++j) {
                int k=std::abs(i*hop+j-fftLength/2);
                if(k>=samples)k=2*samples-2-k;
                time[j]=k<count?win[j]*wave[k]:0.f;
            }
            fft.forward(time.data(),bins.data());
            for(int k=0;k<=fftLength/2;++k) {
                const float power=std::norm(bins[k]);
                for(auto &tap:weights[k])mel[tap.mel*frames+i]+=power*tap.weight;
            }
        }
        const auto floor=std::max(1.e-10f,*std::max_element(mel.begin(),mel.end())*1.e-8f);
        for(auto &v:mel)v=(std::log10(std::max(floor,v))+4.f)*.25f;
        return mel;
    }
};
struct Segment {
    double from=0,to=0;
    QString text;
};
struct Passage {
    std::vector<Segment> lines;
    QString language;
    double advance=0;
};
QString clockText(double time,const QString &format) {
    auto ms=qRound64(1000.*std::max(0.,time));
    const auto units=[](qint64 x,int places=2){return QString::number(x).rightJustified(places,'0');};
    auto label=units(ms/1000%60)+(format=="srt"?",":".")+units(ms%1000,3);
    if(format=="lrc")return "["+units(ms/60000)+":"+label+"]";
    return units(ms/3600000)+":"+units(ms/60000%60)+":"+label;
}
}
QString captionText(const List &segments,const QString &format) {
    if(!QStringList{"lrc","srt","vtt","txt"}.contains(format))return {};
    QString data=format=="vtt"?"WEBVTT\n\n":"";
    int n=0;
    for(auto &v:segments) {
        const auto row=v.toMap();
        auto body=str(row,"text").simplified();
        if(body.isEmpty())continue;
        ++n;
        if(format=="txt")data+=body+"\n";
        else if(format=="lrc")data+=clockText(number(row,"time"),format)+body+"\n";
        else {
            if(format=="srt")data+=QString::number(n)+"\n";
            data+=clockText(number(row,"time"),format)+" --> "+clockText(number(row,"end"),format)+"\n"+body+"\n\n";
        }
    }
    if(n==0)return {};
    return data;
}
struct Transcriber::Impl {
    SpeechFeatures features;
    Ort::MemoryInfo memory=Ort::MemoryInfo::CreateCpu(OrtArenaAllocator,OrtMemTypeDefault);
    Ort::Session encoder{nullptr},decoder{nullptr};
    std::vector<std::string> namesIn,namesOut;
    std::vector<const char*> inputs,outputs;
    std::vector<QByteArray> words;
    std::vector<int> suppress;
    QMap<QString,int> languages;
    explicit Impl(Ort::Env &env) {
        auto config=configuration("whisper-config.json");
        auto obj=config["lang_to_id"].toObject();
        for(auto i=obj.begin();i!=obj.end();++i)languages[i.key().mid(2,i.key().size()-4)]=i.value().toInt();
        if(languages.size()<90 || config["decoder_start_token_id"].toInt()!=sot)error("config");
        for(const auto &v:config["suppress_tokens"].toArray()) {
            int id=v.toInt(-1);
            if(id>=0 && id<tokens)suppress.push_back(id);
        }
        auto vocab=configuration("whisper-tokenizer.json")["model"].toObject()["vocab"].toObject();
        words.resize(eos);
        std::array<unsigned char,512> unicodeToByte{};
        int extra=256;
        for(int i=0;i<256;++i)unicodeToByte[(i>=33 && i<=126) || (i>=161 && i<=172) || i>=174?i:extra++]=static_cast<unsigned char>(i);
        for(auto i=vocab.begin();i!=vocab.end();++i) {
            int id=i.value().toInt(-1);
            if(id<0 || id>=eos)continue;
            for(auto c:i.key())if(c.unicode()<unicodeToByte.size())words[id].append(char(unicodeToByte[c.unicode()]));
        }
        if(words[220]!=" " || words[0]!="!")error("tokenizer");
        Ort::SessionOptions opt;
        opt.SetExecutionMode(ExecutionMode::ORT_SEQUENTIAL);
        opt.SetGraphOptimizationLevel(ORT_ENABLE_EXTENDED);
        opt.SetIntraOpNumThreads(std::clamp(QThread::idealThreadCount()/3,2,8));
        opt.SetInterOpNumThreads(1);
        opt.AddConfigEntry("session.intra_op.allow_spinning","0");
        encoder=Ort::Session(env,Inference::model("whisper-encoder.onnx").toStdWString().c_str(),opt);
        opt.SetIntraOpNumThreads(std::clamp(QThread::idealThreadCount()/6,2,4));
        decoder=Ort::Session(env,Inference::model("whisper-decoder.onnx").toStdWString().c_str(),opt);
        namesIn=decoder.GetInputNames();namesOut=decoder.GetOutputNames();
        for(auto &s:namesIn)inputs.push_back(s.c_str());
        for(auto &s:namesOut)outputs.push_back(s.c_str());
        if(inputs.size()!=27 || outputs.size()!=25 || namesIn.front()!="input_ids" ||
           namesIn.back()!="use_cache_branch" || namesOut.front()!="logits")error("unsupported decoder layout");
    }
    template<class T> Ort::Value tensor(T *p,size_t size,std::initializer_list<int64_t> shape) {
        return Ort::Value::CreateTensor<T>(memory,p,size,shape.begin(),shape.size());
    }
    Passage decode(const Samples &wave,int count,QString lang,const JobPtr &job) {
        Passage passage;
        const auto seconds=double(count)/rate;
        passage.advance=seconds;
        if(*std::max_element(wave.begin(),wave.begin()+count)<.00008f &&
           *std::min_element(wave.begin(),wave.begin()+count)>-.00008f)return passage;
        auto mel=features(wave,count);
        auto x=tensor(mel.data(),mel.size(),{1,melBands,frames});
        const char *in="input_features",*out="last_hidden_state";
        auto encoded=encoder.Run(Ort::RunOptions{nullptr},&in,&x,1,&out,1);
        if(job->checkpoint())return {};
        bool past=false;
        float unused=0;
        std::vector<Ort::Value> cache;
        cache.reserve(24);
        for(int i=0;i<24;++i)cache.push_back(tensor(&unused,0,{1,8,0,64}));
        std::vector<int64_t> next{sot};
        if(languages.contains(lang)){next.push_back(languages[lang]);next.push_back(transcribeId);}
        std::vector<int> generated;
        int lastTime=0;
        const int maxTs=std::clamp(int(std::ceil(seconds/tick)),1,tokens-timestamps-1);
        double noSpeech=0.,logProb=0.;
        int textCount=0;
        QByteArray body;
        const auto add=[&](double end) {
            auto text=QString::fromUtf8(body).simplified();
            body.clear();
            if(text.isEmpty() || text.contains(QChar::ReplacementCharacter))return;
            const auto start=std::min(seconds,lastTime*tick);
            end=std::min(seconds,end);
            if(end-start>=.02)passage.lines.push_back({start,end,text});
        };
        for(int step=0;step<438 && !job->checkpoint();++step) {
            std::vector<Ort::Value> args;
            args.reserve(inputs.size());
            args.push_back(tensor(next.data(),next.size(),{1,int64_t(next.size())}));
            args.push_back(std::move(encoded[0]));
            for(auto &value:cache)args.push_back(std::move(value));
            args.push_back(tensor(&past,1,{1}));
            auto output=decoder.Run(Ort::RunOptions{nullptr},inputs.data(),args.data(),args.size(),outputs.data(),outputs.size());
            if(output[0].GetTensorTypeAndShapeInfo().GetElementCount()!=tokens*next.size())error("decoder logits");
            auto *raw=output[0].GetTensorMutableData<float>();
            if(!std::isfinite(raw[0]))error("decoder values");
            // The merged decoder emits valid encoder K/V only on the initial
            // call. Move those tensors forward and avoid re-encoding all 30 s.
            encoded[0]=std::move(args[1]);
            for(int i=0;i<24;++i)cache[i]=past && (i%4)>=2?std::move(args[2+i]):std::move(output[1+i]);
            if(!past) {
                const float peak=*std::max_element(raw,raw+tokens);
                double total=0;
                for(int i=0;i<tokens;++i)total+=std::exp(double(raw[i])-peak);
                noSpeech=std::exp(double(raw[silence])-peak)/total;
                past=true;
                if(next.size()==1) {
                    int chosen=languages.value("en");
                    for(auto id:std::as_const(languages))if(id>=0 && id<tokens && raw[id]>raw[chosen])chosen=id;
                    lang=languages.key(chosen);
                    next={chosen,transcribeId};
                    continue;
                }
            }
            passage.language=lang;
            auto *p=raw+(next.size()-1)*tokens;
            constexpr float negative=-std::numeric_limits<float>::infinity();
            for(int token:suppress)p[token]=negative;
            std::fill(p+eos+1,p+timestamps,negative);
            const bool initial=generated.empty();
            const bool afterTime=!initial && generated.back()>=timestamps;
            const bool paired=afterTime && (generated.size()==1 || generated[generated.size()-2]>=timestamps);
            if(initial) {
                std::fill(p,p+timestamps,negative);
                std::fill(p+timestamps+std::min(50,maxTs)+1,p+tokens,negative);
            } else if(paired) {
                std::fill(p+timestamps,p+tokens,negative);
                if(generated.size()==1)p[220]=negative;
            } else {
                if(afterTime)std::fill(p,p+eos,negative);
                std::fill(p+timestamps,p+timestamps+lastTime+(afterTime?0:1),negative);
            }
            std::fill(p+timestamps+maxTs+1,p+tokens,negative);
            auto maxText=std::max_element(p,p+timestamps);
            auto maxTime=std::max_element(p+timestamps,p+tokens);
            auto peak=std::max(*maxText,*maxTime);
            if(!std::isfinite(peak))break;
            double sumTime=0.;
            for(auto a=p+timestamps;a<p+tokens;++a)sumTime+=std::exp(double(*a)-peak);
            auto best=sumTime>std::exp(double(*maxText)-peak)?maxTime:maxText;
            const int id=int(best-p);
            if(id==eos)break;
            if(id>=timestamps) {
                if(!body.isEmpty())add((id-timestamps)*tick);
                lastTime=id-timestamps;
                if(lastTime>=maxTs)break;
            } else if(id<eos) {
                double mass=sumTime;
                for(auto a=p;a<p+timestamps;++a)mass+=std::exp(double(*a)-peak);
                logProb+=double(*best)-peak-std::log(mass);
                ++textCount;body+=words[id];
            } else break;
            generated.push_back(id);next.assign(1,id);
            // Bound pathological loops on silence, feedback or non-speech.
            if(generated.size()>=24) {
                auto end=generated.end();
                if(std::equal(end-8,end,end-16) && std::equal(end-8,end,end-24)) {body.clear();break;}
            }
        }
        if(job->stop())return {};
        if(!body.isEmpty() && lastTime*tick<seconds)add(seconds);
        if(!textCount || (noSpeech>.60 && logProb/textCount<-1.) || logProb/textCount<-2.1)passage.lines.clear();
        // A chunk ending in the middle of speech is decoded again only from
        // the last complete sentence, with a minimum forward step.
        if(count==samples && !passage.lines.empty() && passage.lines.back().to<29.65 && passage.lines.back().to>15.)
            passage.advance=passage.lines.back().to;
        return passage;
    }
};
Transcriber::Transcriber(Ort::Env &env):d(std::make_unique<Impl>(env)){}
Transcriber::~Transcriber()=default;
Map Transcriber::transcribe(const Map &track,const Map &opts,const JobPtr &job) {
    const auto duration=number(track,"duration");
    const auto start=bounded(opts,"from",0,0,duration);
    const auto length=bounded(opts,"length",0,0,duration-start);
    const auto expected=qRound64((length>0?length:duration-start)*rate);
    const auto limit=length>0?expected:std::numeric_limits<qint64>::max();
    Reader input;
    if(!input.open(track,rate,start,[job]{return job->stop();},1))error(input.error());
    Samples audio(samples);
    qint64 consumed=0,origin=0;
    int held=0;
    QString lang=str(opts,"language").toLower().left(5);
    List segments;
    while(!job->checkpoint()) {
        const auto needed=int(std::min<qint64>(limit-consumed,samples-held));
        int got=0;
        while(got<needed && !job->checkpoint()) {
            auto n=input.read(audio.data()+held+got,std::min(16384,needed-got));
            if(n<=0)break;
            got+=n;
        }
        if(job->stop())return {};
        if(!input.error().isEmpty())error(input.error());
        consumed+=got;
        const int count=got+held;
        if(count<320)break;
        auto passage=d->decode(audio,count,lang,job);
        if(job->stop())return {};
        if(!passage.lines.empty())lang=passage.language;
        for(const auto &line:passage.lines) {
            if(segments.size()>=40000)error("too many segments");
            const auto base=start+origin/double(rate);
            segments.append(Map{{"time",line.from+base},{"end",line.to+base},{"text",line.text}});
        }
        if(count<samples || consumed>=limit)break;
        const auto next=std::clamp(qRound(passage.advance*rate),1,count);
        held=count-next;
        if(held)std::memmove(audio.data(),audio.data()+next,sizeof(float)*held);
        origin+=next;
        job->percent=std::min(99,int(99.*origin/std::max<qint64>(1,expected)));
        job->finishedItems=int(segments.size());
    }
    if(job->stop())return {};
    if(!consumed)error("no samples");
    return {{"id",str(track,"id")},{"title",str(track,"title")},{"segments",segments},{"language",lang},
            {"from",start},{"length",consumed/double(rate)}};
}
}

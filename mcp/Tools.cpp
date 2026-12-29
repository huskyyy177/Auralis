#include "Tools.h"
#include <windows.h>
#include <cmath>

namespace auralis_mcp {
QString configuration(const QString &command,bool toml,bool standalone) {
    Array args;
    if(standalone)args.append("--standalone");
    const auto path=QDir::toNativeSeparators(command);
    if(toml) {
        auto quoted=QJsonDocument(Array{path}).toJson(QJsonDocument::Compact);
        return "[mcp_servers.auralis]\ncommand = "+QString::fromUtf8(quoted.mid(1,quoted.size()-2))+
            "\nargs = "+QString::fromUtf8(QJsonDocument(args).toJson(QJsonDocument::Compact))+"\n";
    }
    const Object config{{"command",path},{"args",args}};
    return QString::fromUtf8(QJsonDocument(Object{{"mcpServers",Object{{"auralis",config}}}}).toJson());
}
QString pipeName(const QString &session) {
    DWORD id=0;
    ProcessIdToSessionId(GetCurrentProcessId(),&id);
    auto user=qEnvironmentVariable("USERNAME").replace(QRegularExpression("[^a-zA-Z0-9_~-]"),"_").left(48);
    return QString("Auralis.MCP.1.%1.%2.%3").arg(id).arg(user,session.isEmpty()?"desktop":session);
}
namespace {
Object text(QString desc={},int max=512) {
    Object o{{"type","string"},{"maxLength",max}};if(!desc.isEmpty())o["description"]=desc;return o;
}
Object numeric(double low,double high,QString desc={},bool whole=false) {
    Object o{{"type",whole?"integer":"number"},{"minimum",low},{"maximum",high}};
    if(!desc.isEmpty())o["description"]=desc;
    return o;
}
Object count(int low,int high,QString desc={}) {return numeric(low,high,desc,true);}
Object choice(const char *values,QString desc={}) {
    auto o=text(desc);o["enum"]=Array::fromStringList(QString::fromLatin1(values).split(' '));return o;
}
Object numbers(std::initializer_list<int> values) {
    Array a;for(auto v:values)a.append(v);return {{"type","integer"},{"enum",a}};
}
Object array(Object item,int max,int min=0) {return {{"type","array"},{"items",item},{"minItems",min},{"maxItems",max}};}
Object obj(Object p={},Array required={}) {
    return {{"type","object"},{"properties",p},{"additionalProperties",false},{"required",required}};
}
Object page(Object p={}) {
    p["offset"]=count(0,1000000000,"First row, zero based");
    p["limit"]=count(1,512,"Default 64, maximum 512");
    return p;
}
Object boolean{{"type","boolean"}};
Object time=numeric(0.,864000.,"Seconds");
Object hz=numeric(0.,384000.,"Hz");
Object fft=numbers({512,1024,2048,4096,8192,16384,32768,65536});
Object window=count(0,5,"0 Hann, 1 Hamming, 2 Blackman-Harris, 3 flat top, 4 rectangular, 5 Blackman");
Object channel=count(0,4,"0 full mix, 1 left, 2 right, 3 mid, 4 side");
Object micPath=text("Absolute local microphone calibration file. First two columns Hz and relative dB. Affects in-band magnitude and EQ only.",4096);
Object interfacePath=text("Absolute local audio interface loopback curve, Hz and relative dB. Applied independently from mic calibration.",4096);
Object micCurve=choice("response correction","Subtract manufacturer response (default) or add a supplied correction.");
Object destination=choice("current queue A B","Choose a silent current track, append, or assign a comparison slot");
Object biquad=obj({{"on",boolean},{"hz",numeric(5,96000)},{"db",numeric(-24,24)},{"q",numeric(.1,30)},{"shape",count(0,7)}},{"hz","db"});

Array definitions() {
    Array rows;
    auto add=[&](QString name,QString desc,Object properties={},Array required={},bool read=false){
        rows.append(Object{{"name","auralis_"+name},{"description",desc},{"inputSchema",obj(properties,required)},
            {"annotations",Object{{"readOnlyHint",read},{"destructiveHint",false},{"openWorldHint",false}}}});
    };
    add("status","Start here. Session permissions, transport, selection, track, output, A/B assignments and active tasks.",{}, {},true);
    add("library","Search local tracks or enumerate the queue. Returns stable IDs, zero-based queue rows and metadata. No changes to the UI filter.",
        page({{"source",choice("library queue")},{"query",text()},{"id",text()},{"metrics",boolean}}),{},true);
    add("open","Import local audio files asynchronously. Does not play. Single file for A or B. Poll auralis_jobs for imported IDs.",
        {{"paths",array(text("Absolute local audio path",4096),64,1)},{"destination",destination}},{"paths"});
    add("select","Use a library id or queue row. Omit both to assign the current source to A or B. Does not play.",
        {{"id",text()},{"row",count(0,99999999)},{"destination",destination}},{"destination"});
    add("generate","Set up a deterministic test signal without playback. Optionally select it or assign to A/B.",
        {{"kind",count(0,14,"0 reference, 1 sine, 2 square, 3 triangle, 4 saw, 5 white, 6 pink, 7 brown, 8/9 linear/log sweep, 10 dual tone, 11 impulse, 12 pulse train, 13 MLS, 14 multitone")},
        {"freq",hz},{"end",hz},{"level",numeric(-120,0,"dBFS")},{"seconds",numeric(.1,3600)},{"phase",numeric(-180,180)},
        {"period",numeric(.001,3600)},{"rate",count(8000,384000)},{"route",count(0,4)},{"destination",destination}},{"kind"});
    add("range","Set time selection (from/to), spectral band (low/high), optional loop and/or labeled marker. Zero high = Nyquist.",
        {{"from",time},{"to",time},{"low",hz},{"high",hz},{"loop",boolean},{"label",text({},160)}});
    add("analyze","Start an offline measurement, marker set, batch, or multi-resolution CQT/Morlet. Poll auralis_jobs then read report or series.",
        {{"scope",choice("track selection markers batch scales")},{"ids",array(text(),4096,1)},{"force",boolean},
         {"analysisFft",fft},{"analysisWindow",window},{"overlap",numbers({1,2,4,8})},{"analysisChannel",channel},{"silentDb",numeric(-100,-20)},{"ambix",boolean}});
    add("report","Read metrics or a paginated table from the active result. Omit table for a compact summary listing available tables. Tables include response, anchors, decay, channelInfo and batch entries. clipSamples is the full-scale sample count.",
        page({{"source",choice("track selection batch duplicates benchmark compare measure abx markers live nodes performance extension samples")},{"table",text("Table name from tables",80)},{"ticket",text("Require this completed ticket")}}),{},true);
    add("series","Read numeric arrays. For compare use wave (aligned envelopes), spectrum (A, B and residual) or heat (residual map). Bins are zero based. For maps supply one column.",
        page({{"source",choice("track selection live compare measure")},{"ticket",text("Require a matching analysis, comparison or measurement ticket")},{"name",choice("spectrum psd left right histogram cepstrum autocorr crosscorr bands rms peak moment shortTerm psr centroid flux pitch chroma mfcc wave heat multi mel cqt morlet stereoWidth stereoCorr phaseBins bass midrange treble flatnessHistory hold before octaves centers frequencies impulse")},{"column",count(0,9999999)}}),{"name"},true);
    add("samples","Decode a bounded float PCM window asynchronously. track/A/B keep the original channels. compare returns aligned L/R pairs for A, B and A minus B. Specify absolute frame OR seconds, default first available. Poll jobs then report(source=samples,table=pcm,ticket=...).",
        {{"source",choice("track A B compare")},{"from",time},{"frame",numeric(0,700000000000.,"Zero-based frame on the source or comparison A grid",true)},
         {"frames",count(1,32768,"Default 1024")},{"ticket",text("Optional comparison ticket for source=compare")}});
    add("probe","Read STFT dB and any available PCM sample at time and frequency. refineLength requests asynchronous local detail for long files.",
        {{"time",time},{"hz",hz},{"refineLength",numeric(.001,600)}},{"time","hz"});
    add("compare","Compare the assigned A and B tracks. Positive offset reads B later. drift is fixed, linear (default) or nonlinear. Read report(source=compare) when finished.",
        {{"auto",boolean},{"match",boolean},{"anchor",time},{"offset",numeric(-20,20,"Manual seconds")},{"ppm",numeric(-5000,5000,"Manual skew")},
         {"drift",choice("fixed linear nonlinear")},{"fft",numbers({1024,2048,4096,8192,16384,32768})},{"polarity",choice("detect correct invert")},
         {"peaq",choice("off basic advanced both","GstPEAQ objective grade estimate. A is the reference. Default basic. Research use, no conformance claim.")},
         {"fullScaleSpl",numeric(60,120,"SPL of a full-scale sine for masking and PEAQ, default 92 dB")}});
    add("diagnose","Query measured audio events by Chinese/English keywords, e.g. all bass rises, 1-3 s RMS above -24 dBFS, 00:01-00:03 70-110 Hz > -18 dBFS, phase, pitch, silence. Arbitrary bands are display-cell peak estimates. Inspect filters in the summary. Uses existing track analysis and optionally current local model evidence for this track. Read table=events. No new model jobs or changes.",
        page({{"query",text("Omit for quality findings",512)},{"table",choice("events tags sources intents instruments")},{"models",boolean},{"ticket",text()}}),{},true);
    add("duplicates","Find potential duplicate recordings by acoustic similarity in the specified library IDs, within a two-second duration window. Returns review candidates, never edits files. Read report(source=duplicates,table=pairs).",
        {{"ids",array(text({},96),4096,2)},{"minimum",numeric(.70,.99)}},{"ids"});
    add("benchmark","Compare versions or recordings on one time grid. First library ID is the reference. Read report(source=benchmark), including entries, anchors, changes, relativeClocks and bands. Excludes low-confidence results from ranking.",
        {{"ids",array(text({},96),65,2)},{"metric",choice("nullDepth nmr weightedLsd basicOdg advancedOdg")},{"match",boolean},
         {"drift",choice("linear nonlinear")},{"fft",numbers({1024,2048,4096,8192,16384,32768})},{"polarity",choice("detect correct invert")},
         {"peaq",choice("off basic advanced both")},{"fullScaleSpl",numeric(60,120)}},{"ids"});
    add("abx","Read statistics, switch A/B/null monitoring or run blinded trials. Starting audio requires playback permission. X is never disclosed during a trial.",
        {{"action",choice("stats listenA listenB null listenX start answerA answerB abort reset leave")}},{"action"});
    add("measure","Run tone, intermodulation, room impulse or two-channel transfer measurement. Input is the current file or the signal generator. Use report(source=measure).",
        {{"method",choice("tone dual impulse transfer deconvolve")},{"useGenerator",boolean},{"freq",hz},{"end",hz},{"from",time},{"duration",numeric(.05,30.)},
        {"harmonics",count(2,32)},{"bandLowHz",numeric(0,384000)},{"bandHighHz",numeric(1,384000)},
        {"interfacePath",interfacePath},{"interfaceCurve",micCurve},{"channel",channel},{"calibrated",boolean},{"splOffset",numeric(-200,200)},{"lengthM",numeric(1.,100.)},{"widthM",numeric(1.,100.)},
        {"heightM",numeric(1.,50.)},{"temperatureC",numeric(-20,50)},{"targetTilt",numeric(-6,6)},{"eqMaxHz",numeric(50,24000)},
        {"micPath",micPath},{"micCurve",micCurve},{"bands",count(1,16)},{"maxBoost",numeric(0,6)},{"arrivalMs",numeric(0,30000)}},{"method"});
    add("sweep","Room sweep with two clock synchronization pilots. plan is silent. render exports a 48 kHz stereo WAV. recording analyzes the current recorded WAV with matching settings. start plays sound and captures a microphone on desktop only. Requires playback and capture permission. Check levels with the listener first.",
        {{"action",choice("plan render recording start")},{"inputDevice",text()},{"outputDevice",text()},
         {"interfacePath",interfacePath},{"interfaceCurve",micCurve},{"micPath",micPath},{"micCurve",micCurve},{"speaker",choice("left right both")},{"channel",count(1,3,"Microphone channel: 1 left, 2 right, 3 mid")},
         {"sweepSeconds",numeric(2,12)},{"tailSeconds",numeric(.5,6)},{"level",numeric(-48,-18,"Peak dBFS, default -24. Hardware adds the app volume attenuation.")},
         {"from",time},{"lengthM",numeric(1.,100.)},{"widthM",numeric(1.,100.)},{"heightM",numeric(1.,50.)},
         {"temperatureC",numeric(-20,50)},{"targetTilt",numeric(-6,6)},{"eqMaxHz",numeric(50,24000)},{"maxBoost",numeric(0,6)},{"bands",count(1,16)}},{"action"});
    add("transport","Control playback when granted. Stop and pause are always available. Seeking is in seconds. No device or volume changes.",
        {{"action",choice("play pause stop seek next previous")},{"time",time}},{"action"});
    add("live","Inspect or configure real-time taps. 0 source, 1 after DSP, 2 pre-output. Read auralis_series(source=live) for arrays.",
        {{"profile",boolean},{"resetProfile",boolean},{"tap",count(0,2)},{"node",text("An active DSP node key instead of tap. Plugin monitoring needs playback. Use profile to enable timing and report(source=performance) to read it.",96)},{"fft",fft},{"window",window},{"channel",channel},{"average",count(0,2)},{"smooth",numeric(0,600)},{"reset",boolean}});
    add("capture","List local input/output devices or start microphone/loopback monitoring with explicit desktop permission. Stop with transport.",
        {{"action",choice("devices microphone loopback")},{"device",text()}},{"action"});
    add("view","Show a desktop workspace. Standalone sessions have no windows.",
        {{"page",choice("library player live offline quality compare dsp measurement ai")},
         {"detail",text("Optional panel, e.g. spatial or extensions (quality), nodes, envelopes or performance (dsp), drift or groupDelay (compare), waterfall or eqPreview (measurement), cqt (offline), separate (ai).",48)}},{"page"});
    add("dsp","Read current DSP settings, or patch safe built-in parameters atomically. Use get first to discover parameters. External paths and binary plugin state are excluded.",
        {{"action",choice("get set applyEq undoEq")},{"parameters",Object{{"type","object"},{"description","Keys from get, such as bypass, gain, preamp, peq, peaks, filter or order. Patch envelopes by lane, e.g. {\"envelopes\":{\"preamp\":[{\"time\":0,\"value\":-3},{\"time\":10,\"value\":0}]}}. Up to 256 points per lane in source seconds (0-86400). See envelopeParams for ranges. Use [] to clear one lane."},{"maxProperties",64}}},
         {"peaks",array(biquad,16)}},{"action"});
    add("correction","Fit parametric EQ to the last response or local Hz/dB CSV. Optional target curve, tilt in dB/octave. Review report(source=measure, table=eqBands) before applying.",
        {{"responsePath",text({},4096)},{"targetPath",text({},4096)},{"headphones",boolean},{"targetTilt",numeric(-6,6)},
         {"eqMaxHz",numeric(50,24000)},{"maxBoost",numeric(0,6)},{"bands",count(1,16)}});
    add("effect","Inspect live PDC, error/recovery state and trusted effect parameters, or adjust one existing parameter/automation lane. Cannot load modules.",
        page({{"index",count(0,7)},{"id",text()},{"value",numeric(0,1)},{"points",array(obj({{"time",time},{"value",numeric(0,1)}},{"time","value"}),256)}}));
    add("extension","List installed analysis plug-ins or run one by registered id on the current audio. External plug-ins require a local permission. Read report(source=extension).",
        {{"action",choice("list run")},{"id",text({},64)},{"from",time},{"duration",time},
         {"parameters",Object{{"type","object"},{"maxProperties",24},{"additionalProperties",numeric(-1.e9,1.e9)}}}},{"action"});
    add("nodes","Analyze synchronized DSP stages offline over a time range. Names are source, module names from dsp.get, effect:<slot>, and output. Read report(source=nodes).",
        {{"nodes",array(text({},96),32,1)},{"pairA",text({},96)},{"pairB",text({},96)},{"pairChannel",count(1,8)},
         {"toneHz",numeric(1,384000,"Known test tone only. First 3 seconds, at most 384000 frames.")},{"harmonics",count(2,32)},
         {"bandLowHz",numeric(0,384000)},{"bandHighHz",numeric(1,384000)},{"multichannel",boolean},{"from",time},{"duration",numeric(.01,600.)},{"fft",fft}});
    add("ai","Run local AI on a library file. Default track is current. Separation writes to a new export folder. Check jobs and ai_result.",
        {{"operation",choice("tags similar terms index separate notes voice speech")},{"id",text()},{"query",text()},{"mert",boolean},{"indexedOnly",boolean},
         {"language",text({},20)},{"roformer",boolean},{"four",boolean},{"from",time},{"length",time},{"compute",count(0,3,"0 Auto, 1 CPU, 2 DirectML, 3 CUDA")},
         {"vramMiB",count(0,65536)},{"precision",choice("auto fp32 fp16")},{"chunkSeconds",numbers({0,2,4,8})},{"overlapPercent",count(5,75)},{"voiceGate",numeric(.01,.99)},
         {"threshold",numeric(.1,.85)},{"minimum",numeric(30,1200,"Minimum note length in milliseconds")},{"queue",boolean},{"priority",count(0,2,"0 background, 1 normal, 2 high")}},{"operation"});
    add("ai_result","Read the latest result for an AI operation, including individual note events, F0 values and transcript segments.",
        page({{"operation",choice("models tags similar terms index separate notes voice speech")},{"ticket",text("One of the last ten AI jobs")}}),{"operation"},true);
    add("jobs","Get active, recently finished and import/AI tasks. Use ticket for one task. Control a specific running job by its ticket.",
        {{"action",choice("status pause resume cancel prioritize")},{"ticket",text()}});
    add("export","Save data in a new local file in the granted export folder. No overwrites. Audio rendering and large reports run as jobs.",
        {{"source",choice("track selection batch duplicates benchmark compare measure markers audio live nodes performance loopback extension notes voice speech residual alignedA alignedB impulse","residual, alignedA and alignedB export stereo float32 WAV over the measured overlap. impulse saves the latest measured IR as mono float WAV.")},{"format",choice("json csv html pdf svg wav flac alac aac mp3 opus vorbis mid srt lrc vtt txt")},
        {"ticket",text("Optional source ticket. Use the comparison ticket for aligned audio, or an AI ticket to export that specific result.")},
        {"selection",boolean},{"dsp",boolean},{"rate",numbers({0,32000,44100,48000,88200,96000,176400,192000,352800,384000})}},{"source"});
    return rows;
}
QString check(const Object &s,const QJsonValue &v,const QString &path,int depth=0) {
    if(depth>8)return path+" is nested too deeply";
    const auto type=s["type"].toString();
    if(s.contains("enum") && !s["enum"].toArray().contains(v))return path+" is not an allowed value";
    if(type=="string") {
        if(!v.isString() || v.toString().contains(QChar(0)) || v.toString().size()>s["maxLength"].toInt(4096))return path+" requires a bounded string";
    } else if(type=="boolean") {
        if(!v.isBool())return path+" requires a boolean";
    } else if(type=="integer" || type=="number") {
        double n=v.toDouble();
        if(!v.isDouble() || !std::isfinite(n) || (type=="integer" && n!=std::floor(n)) ||
           n<s["minimum"].toDouble(-1.e100) || n>s["maximum"].toDouble(1.e100))return path+" is not a valid "+type+" in range";
    } else if(type=="array") {
        auto a=v.toArray();
        if(!v.isArray() || a.size()<s["minItems"].toInt() || a.size()>s["maxItems"].toInt(4096))return path+" requires an array within size limits";
        for(auto item:a)if(auto err=check(s["items"].toObject(),item,path+"[]",depth+1);!err.isEmpty())return err;
    } else if(type=="object") {
        auto o=v.toObject(),fields=s["properties"].toObject();
        if(!v.isObject() || o.size()>s["maxProperties"].toInt(128))return path+" requires an object within size limits";
        for(auto key:s["required"].toArray())if(!o.contains(key.toString()))return path+"."+key.toString()+" is required";
        for(auto it=o.begin();it!=o.end();++it) {
            if(!fields.contains(it.key()) && !s["additionalProperties"].toBool(true))return path+"."+it.key()+" is unknown";
            auto schema=fields.contains(it.key())?fields.value(it.key()).toObject():s.value("additionalProperties").toObject();
            if(auto err=check(schema,it.value(),path+"."+it.key(),depth+1);!err.isEmpty())return err;
        }
    }
    return {};
}
}
const Array &tools(){static const auto all=definitions();return all;}
QString validate(const QString &name,const Object &args) {
    for(auto entry:tools()) {
        auto tool=entry.toObject();
        if(tool["name"].toString()==name)return check(tool["inputSchema"].toObject(),args,"arguments");
    }
    return "Unknown tool: "+name;
}
}

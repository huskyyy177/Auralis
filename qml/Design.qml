pragma Singleton
import QtQuick
import Auralis

QtObject {
    id: ui
    property var shell: null
    readonly property bool en: App.prefs.language === "en"
    readonly property int theme: App.prefs.theme || 0
    readonly property bool light: theme === 1
    readonly property bool black: theme === 2
    readonly property bool contrast: !!App.prefs.highContrast
    readonly property color bg: contrast ? (light ? "#edf1f4" : "#000000") : light ? "#e6ebf1" : black ? "#000000" : "#101318"
    readonly property color panel: contrast ? (light ? "#ffffff" : "#090e14") : light ? "#f9fafc" : black ? "#0a0a0b" : "#191e25"
    readonly property color head: contrast ? (light ? "#f2f5f7" : "#111923") : light ? "#f1f5f8" : black ? "#101113" : "#1d232b"
    readonly property color plot: contrast ? (light ? "#ffffff" : "#000000") : light ? "#fbfcfe" : black ? "#030405" : "#11161c"
    readonly property color base: contrast ? (light ? "#ffffff" : "#05090d") : light ? "#ffffff" : black ? "#101112" : "#151a21"
    readonly property color ctrl: contrast ? (light ? "#e9eff3" : "#192432") : light ? "#e9eff4" : black ? "#191a1c" : "#252d37"
    readonly property color hover: contrast ? (light ? "#d5e5ee" : "#293b50") : light ? "#dce6ed" : black ? "#222427" : "#303946"
    readonly property color rim: contrast ? (light ? "#667381" : "#6e8399") : light ? "#cfd8e2" : black ? "#24272c" : "#313b47"
    readonly property color hair: contrast ? (light ? "#adb9c4" : "#3a4a5c") : light ? "#dee4eb" : black ? "#1b1c1d" : "#272f39"
    readonly property color ink: contrast ? (light ? "#000000" : "#ffffff") : light ? "#1c2a36" : "#e1e7ee"
    readonly property color text: contrast ? (light ? "#080c10" : "#fbfdff") : light ? "#344551" : "#c0cbd6"
    readonly property color muted: contrast ? (light ? "#172331" : "#e5effa") : light ? "#475868" : "#adbbcb"
    readonly property color dim: contrast ? (light ? "#2d3c4a" : "#ccdbeb") : light ? "#546574" : "#9aabbd"
    readonly property color accent: contrast ? (light ? "#00536b" : "#72f2ff") : light ? Qt.darker(App.prefs.accent || "#62c9d4",1.58) : (App.prefs.accent || "#62c9d4")
    readonly property color onAccent: contrast ? (light ? "#ffffff" : "#001318") : light ? "white" : "#0c272b"
    readonly property color tint: mix(accent, panel, light ? 0.15 : 0.14)
    readonly property color green: contrast ? (light ? "#005532" : "#89ffba") : light ? "#168567" : "#61d2a0"
    readonly property color amber: contrast ? (light ? "#754100" : "#ffe38b") : light ? "#a2680d" : "#eab76e"
    readonly property color red: contrast ? (light ? "#930029" : "#ff9c9c") : light ? "#bd3744" : "#ef7379"
    readonly property color blue: contrast ? (light ? "#153a85" : "#a1cfff") : light ? "#3566b0" : "#80aaf1"
    readonly property color violet: contrast ? (light ? "#4b2076" : "#ddbdff") : light ? "#75419a" : "#b39ae6"
    readonly property string font: en ? "Segoe UI" : "Microsoft YaHei UI"
    readonly property string mono: "Cascadia Mono"
    readonly property string latin: "Segoe UI"
    readonly property real scale: App.prefs.textScale || 1
    readonly property var pages: en ? ["Library","Now playing","Live analysis","Offline analysis","Quality","Compare","DSP","Measurement"] : ["媒体库","正在播放","实时分析","离线分析","质量评估","音频对比","DSP","测量工具"]
    readonly property var pageIcons: ["library","disc-3","audio-lines","chart-area","shield-check","arrow-left-right","sliders-vertical","ruler"]
    readonly property var instruments: ["spectrum","spectrogram","scope","phase","loudness","rta","waterfall","surface","peak","rms","vu","correlation","balance","width","crest","freqhist","ampHist","dc","clips","pitch"]
    readonly property var instrumentNames: en ? ["FFT spectrum","Spectrogram","Oscilloscope","Goniometer","Loudness history","Octave analyzer","Waterfall","3D spectrum","Peak meter","RMS meter","VU meter","Phase correlation","Stereo balance","Stereo width","Crest factor","Frequency histogram","Amplitude histogram","DC offset","Clip monitor","Pitch monitor"] :
        ["FFT 频谱仪","实时声谱图","示波器","立体声矢量图","响度历史","倍频程分析","瀑布图","三维频谱","峰值电平","RMS 有效值","VU 表","相位相关性","声道平衡","立体声宽度","峰均比","频率能量分布","振幅直方图","直流偏移","削波监测","音高检测"]
    readonly property var offlineKinds: ["heat","mel","long","psd","loudnessTimeline","energy","autocorr","crosscorr","cepstrum","distribution","bands","flux","contour","pitchTrack","chroma","mfcc","similarity","cqt","morlet","psrTimeline","multi","stereoCorr","stereoWidth","phaseBins","activity"]
    readonly property var offlineNames: en ? ["Spectrogram · STFT","Mel spectrogram","Mean spectrum · L / R","Power density · Welch","Loudness · M / S","Envelope · RMS / Peak","Autocorrelation","Cross-correlation","Real cepstrum","Amplitude histogram","Band energy","Spectral flux","Spectral centroid","Pitch contour","Chroma","MFCC","Self-similarity","Constant-Q · 24 bins / oct","Morlet wavelet","PSR · 3 s","Multi-resolution STFT","L/R correlation","Stereo width","Phase distribution","Energy · Low / Mid / High"] :
        ["全曲声谱图 · STFT","Mel 频谱","平均频谱 · L / R","功率谱密度 · Welch","响度历史 · M / S","包络 · RMS / Peak","自相关","互相关","实倒谱","振幅直方图","分频段能量","频谱通量","频谱质心","音高轨迹","十二音级 · Chroma","梅尔倒谱系数 · MFCC","自相似矩阵","常 Q 变换 · CQT","Morlet 小波","PSR · 短时峰响比","多分辨率 STFT","左右相关性历史","立体声宽度历史","声道相位分布","低中高频能量历史"]
    readonly property var fftSizes: [512,1024,2048,4096,8192,16384,32768,65536]
    readonly property var windows: ["Hann","Hamming","Blackman–Harris","Flat top",t("矩形窗","Rectangular"),"Blackman"]
    readonly property var channels: [t("立体声","Stereo"),t("左声道","Left"),t("右声道","Right"),"Mid","Side"]
    readonly property var palettes: ["Inferno","Magma","Viridis",t("灰度","Grayscale"),t("主题色","Accent")]
    readonly property var taps: (en ? ["Source","Post DSP","Pre-output"] : ["原始信号","DSP 后","输出前"]).concat(App.nodeKeys.map(key=>nodeName(key)))
    function nodeName(key) {
        if(key==="source")return t("原始信号","Source")
        if(key==="output")return t("处理链输出","DSP output")
        if(key.startsWith("effect:"))return t("插件 ","Effect ")+(1+Number(key.slice(7)))
        return moduleName(key)
    }
    readonly property var modes: en ? ["Sequential","Repeat queue","Repeat one","Shuffle"] : ["顺序播放","列表循环","单曲循环","随机播放"]
    readonly property var moduleKeys: ["gain","dc","eq","peq","filter","fir","ir","gate","compress","expand","stereo","cross","delay","polarity","vst","limit"]
    readonly property var moduleNames: en ? ["Preamp","DC blocker","Graphic EQ","Parametric EQ","IIR filter","Linear-phase FIR","Convolution","Noise gate","Compressor","Expander","Stereo matrix","Crossfeed","Channel delay","Polarity","Plugin chain","Peak limiter"] :
        ["前级增益","直流阻断","图形均衡器","参数均衡器","IIR 滤波器","线性相位 FIR","卷积处理","噪声门","压缩器","扩展器","立体声矩阵","耳机交叉馈送","声道延迟","极性反转","插件链","峰值限制器"]
    function moduleName(key) {return moduleNames[moduleKeys.indexOf(key)] || key}
    function t(cn,english) {return en ? english : cn}
    function mix(a,b,f) {return Qt.rgba(a.r*f+b.r*(1-f),a.g*f+b.g*(1-f),a.b*f+b.b*(1-f),1)}
    function alpha(a,x) {return Qt.rgba(a.r,a.g,a.b,x)}
    function px(v) {return Math.round(v*scale)}
    function bytes(n) {return !n?"—":n>=1048576?fmt(n/1048576,2)+" MiB":fmt(n/1024,1)+" KiB"}
    function pictureLabel(pic) {
        if(!pic || !pic.ext)return ""
        return pic.ext.toUpperCase()+(pic.width>0 && pic.height>0?"  ·  "+pic.width+" × "+pic.height:"")+"  ·  "+bytes(pic.bytes)
    }
    function title(track) {return track && track.title ? (en && track.enTitle ? track.enTitle : track.title) : t("未载入音频","No audio loaded")}
    function artist(track) {return track && track.artist ? track.artist : t("未知艺术家","Unknown artist")}
    function playerArt(style,entry=App.current) {
        const url=App.artUrl(entry)
        return "image://cover/"+style+"/"+(url?url.slice("image://cover/".length):"fallback")
    }
    readonly property int lyricIndex:{
        const offset=App.current.lyricOffset,model=App.lyrics
        return model.length?App.lyricAt(App.position):-1
    }
    readonly property var currentLyric:lyricIndex>=0?(App.lyrics[lyricIndex]||{}):({})
    function live(t) {return t && (t.type==="stream" || t.type==="capture")}
    function fmt(x,n) {return x===undefined || x===null || !isFinite(Number(x)) ? "—" : Number(x).toFixed(n===undefined?1:n)}
    function db(x,n) {return x===undefined || x===null || !isFinite(x) ? "—" : x<=-175 ? "−∞" : Number(x).toFixed(n===undefined?1:n).replace("-","−")}
    function unit(x,u,n) {return x===undefined || x===null || !isFinite(x) || x<=-175 ? "—" : fmt(x,n===undefined?2:n)+" "+u}
    readonly property bool dsdActive:!!App.dsdMode && !!App.current.dsdRate && !App.compare.listening
    readonly property string dsdOutput:App.dsdMode===2?"Native DSD":"DoP"
    function sourceRate(song) {return song.dsdRate?"DSD"+song.dsdSpeed:rate(song.rate)}
    function rate(hz) {return hz>=1000000?Number((hz/1000000).toFixed(5))+" MHz":hz ? Number((hz/1000).toFixed(3))+" kHz" : "—"}
    function freq(hz) {return !hz?"—":hz>=1000 ? Number((hz/1000).toFixed(2))+" kHz" : Number(hz.toFixed(1))+" Hz"}
    function time(sec,ms) {
        let n=Math.round(Math.max(0,sec||0)*1000)
        let z=function(t){return t<10?"0"+t:""+t}
        return (n>=3600000 ? Math.floor(n/3600000)+":" : "")+z(Math.floor(n/60000)%60)+":"+z(Math.floor(n/1000)%60)+(ms?("." + ("00"+n%1000).slice(-3)):"")
    }
    function format(t) {
        let parts=[]
        if(t.format) parts.push(t.format)
        if(t.rate) parts.push(sourceRate(t))
        if(t.bits) parts.push(t.bits+" bit")
        if(t.channels) parts.push(t.channels===2?tStereo():t.channels+" ch")
        return parts.join("  ·  ")
    }
    function tStereo() {return t("立体声","Stereo")}
    function clamp(x,a,b){return Math.max(a,Math.min(b,x))}
    function choices(array,unit) {return array.map(function(x){return x+(unit||"")})}
    function first(arr,val) {return Math.max(0,arr.indexOf(val))}
    function copy(obj) {return JSON.parse(JSON.stringify(obj))}
    function jobName(k) {
        const a=["full","batch","region","audio","measure","compare","scales","markers","meterExport","metadataExport"]
        const n=en?["Analyzing track","Batch analysis","Measuring selection","Rendering audio","Measuring","Comparing audio","Multiscale analysis","Measuring marked ranges","Writing meter data","Exporting metadata"]:["整曲分析","批量分析","选区测量","渲染音频","信号测量","音频对比","多尺度分析","测量标记区域","导出仪表数据","导出元数据"]
        if(k==="extension")return t("运行分析插件","Running analyzer")
        if(k==="duplicates")return t("查找重复录音","Finding duplicate recordings")
        if(k==="benchmark")return t("多版本比较","Comparing versions")
        if(k==="nodes")return t("DSP 节点分析","Analyzing DSP nodes")
        if(k==="samples")return t("读取音频采样","Reading PCM samples")
        /*@full*/if(k==="aiExport")return t("导出 AI 分析","Exporting AI analysis")/*@end*/
        if(k==="sweep")return t("扫频与采集","Playing & capturing sweep")
        if(k==="correction")return t("计算均衡校正","Fitting parametric EQ")
        if(k==="organize")return t("整理文件","Organizing files")
        return k==="markers"?t("测量标记区域","Measuring ranges"):n[a.indexOf(k)] || t("处理中","Working")
    }
}

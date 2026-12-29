import QtQuick
import QtQuick.Layouts
import Auralis

ScrollColumn {
    id:path
    implicitHeight:Math.min(478,contentHeight)
    inset:1
    spacing:3
    readonly property var info:App.device
    readonly property bool capture:App.current.type==="capture"
    readonly property bool running:App.status!==0 && !info.waiting && info.rate>0 && !info.pendingRestart
    readonly property bool dsd:running && !!info.dsdMode
    readonly property bool direct:running && !!info.direct
    readonly property bool blind:App.current.type==="blind"
    readonly property var source:running && info.source?.rate?info.source:App.current
    readonly property string off:Ui.t("关闭","Off")
    readonly property string none:Ui.t("无","None")
    readonly property string driver:info.asio?"ASIO":info.exclusive?"WASAPI Exclusive":"WASAPI Shared"
    readonly property bool converted:running && !blind && !capture && !!source.rate && source.rate!==info.rate
    readonly property string reasons:{
        if(capture)return Ui.t("输入信号只送往分析仪，扬声器监听关闭。","Capture feeds the meters only. Speaker monitoring is off.")
        if(info.pendingRestart)return Ui.t("已保留暂停位置，继续播放时重新协商格式。","Paused at the saved position. Resume to negotiate the format again.")
        if(!running)return Ui.t("播放时显示协商后的格式。暂停时保留最后一次输出状态。","Start playback to view the negotiated format. Pause retains the last output state.")
        if(dsd)return Ui.t("DSD 直通时请在 DAC 上调节音量。实时 PCM 仪表暂停。","Use the DAC volume control during DSD passthrough. Live PCM meters are paused.")
        if(source.dsdRate)return Ui.t("DSD 转 PCM","DSD to PCM")+"   ·   "+Ui.rate(App.prefs.dsdPcmRate)+"   ·   LPF "+Ui.rate(Math.min(App.prefs.dsdLowpass,.38*App.prefs.dsdPcmRate))+"   ·   "+Ui.db(App.prefs.dsdGain,1)+" dB"
        if(direct)return Ui.t("解码后的整数 PCM 直接写入独占缓冲区，仪表单独读取浮点副本。设备内部处理无法由软件确认。","Decoded PCM words go directly to the exclusive buffer. Meters use a separate float copy. Internal DAC processing is unknown.")
        let r=[]
        if(!info.exclusive || info.asio)r.push(Ui.t("需要 WASAPI 独占","WASAPI exclusive required"))
        else {
            if(!App.prefs.exactPcm)r.push(Ui.t("未开启整数直通","Integer pass-through off"))
            if(info.float)r.push(Ui.t("设备使用浮点输出","Float output"))
        }
        if(info.compare)r.push(Ui.t("对比模式","Comparison"))
        else if(source.type!=="file" || source.channels!==2)r.push(Ui.t("需要本地双声道整数音频","Stereo integer file required"))
        else if(info.wordSource===false && info.exclusive && App.prefs.exactPcm && !info.float) {
            if(source.bits>info.bits)r.push(Ui.t("输出位深不足","Insufficient output depth"))
            else if(!converted && info.speed===1 && info.pitch===0) r.push(Ui.t("解码格式不支持直通","Incompatible decoder format"))
        }
        if(converted)r.push(Ui.t("已重采样","Resampling"))
        if(info.speed!==1 || info.pitch!==0)r.push(Ui.t("变速或变调","Speed or pitch changed"))
        if(info.dspActive)r.push("DSP")
        if(Math.abs(info.gainDb)>.00001)r.push(Ui.t("增益调整","Gain adjusted"))
        if(info.levelDb<-.00001)r.push(info.levelDb<=-175?Ui.t("静音","Muted"):Ui.t("输出衰减","Output attenuated"))
        return r.join("  ·  ") || Ui.t("等待下一缓冲区","Waiting for next buffer")
    }
    function submit() {return true}
    component Reading:Pair {Layout.fillWidth:true;Layout.rightMargin:10;Layout.leftMargin:4}
    component Bar:Line {Layout.fillWidth:true;Layout.rightMargin:8;Layout.topMargin:5;Layout.bottomMargin:5}
    component Stage:RowLayout {
        property string title
        property string icon
        Layout.fillWidth:true;Layout.topMargin:3;Layout.bottomMargin:2;Layout.leftMargin:4;spacing:8
        Icon {name:parent.icon;ink:Ui.accent;side:16}
        Txt {text:parent.title;strong:true;color:Ui.ink;size:13;Layout.fillWidth:true}
    }
    Stage {title:Ui.t("信号源","Source");icon:"audio-lines"}
    Reading {label:Ui.t("解码格式","Decoded format");value:path.blind?"ABX":path.capture?Ui.title(App.current):[path.source.codec||path.source.format||"—",Ui.rate(path.source.dsdRate||path.source.rate),path.source.bits?path.source.bits+" bit":"",path.source.channels?path.source.channels+" ch":""].filter(Boolean).join("  ·  ")}
    Reading {visible:!path.dsd && !path.capture && path.running && !path.blind;label:Ui.t("重采样","Sample rate conversion");value:path.converted?["SWResample","SoXR HQ","SoXR VHQ"][App.prefs.resampler]+"   →   "+Ui.rate(path.info.rate):path.none;ink:path.converted?Ui.amber:Ui.text}
    Reading {visible:!path.capture && path.running && !path.blind;label:Ui.t("声道映射","Channel routing");value:(path.source.channels||"—")+"   →   "+path.info.processingChannels+"   →   "+path.info.channels+" ch"}
    Bar {}
    Stage {title:Ui.t("处理链","Processing");icon:"sliders-horizontal"}
    Reading {visible:path.running && path.info.pluginLatency>0;label:Ui.t("插件总延迟","Plugin latency");value:path.info.pluginLatency+" smp   /   "+Ui.fmt(1000*path.info.pluginLatency/path.info.rate,2)+" ms"}
    Reading {label:Ui.t("变速 / 音高","Speed / pitch");visible:!path.dsd && !path.capture;value:Ui.fmt(path.running?path.info.speed:App.prefs.speed,2)+"×   /   "+Ui.fmt(path.running?path.info.pitch:App.prefs.pitch,1)+" st"}
    Reading {label:Ui.t("曲目增益 / 输出音量","Track gain / volume");visible:!path.dsd && !path.capture && !path.blind;value:(path.running?Ui.db(path.info.gainDb,2):"—")+" dB   /   "+Ui.db(path.running?path.info.levelDb:App.prefs.mute?-180:App.prefs.volume,2)+" dB"}
    Reading {
        visible:path.running && !path.capture && !path.blind && !path.dsd && App.prefs.crossfade>0
        label:Ui.t("交叉淡化","Crossfade")
        value:path.info.blendProgress>0?Ui.fmt(path.info.blendProgress*100,0)+"%":path.info.crossfadeSeconds>0?
            Ui.fmt(path.info.crossfadeSeconds,1)+" s · "+Ui.t("按曲长与预缓冲调整","Track and buffer dependent"):Ui.t("当前路径不可用","Unavailable on this path")
    }
    Reading {label:Ui.t("DSP / 量化抖动","DSP / dither");value:((path.running&&!path.capture?path.info.dspActive:!App.dsp.bypass)?Ui.t("开启","On"):Ui.t("旁路","Bypassed"))+"   /   "+(!path.running?"—":path.info.dither?"TPDF":path.off)}
    Bar {}
    Stage {title:path.capture?Ui.t("采集设备","Input"):Ui.t("输出设备","Output");icon:path.capture?"mic":"headphones"}
    Reading {label:path.driver;value:path.info.name||"—";mono:false}
    Reading {label:Ui.t("实际设备格式","Negotiated format");value:path.running?Ui.rate(path.info.rate)+"   ·   "+(path.info.dsdMode===2?"DSD ":path.info.float?"Float ":"PCM ")+path.info.bits+"   ·   "+path.info.channels+" ch":"—"}
    Reading {label:Ui.t("信号路径","Signal path");emphasis:true;mono:false;ink:path.direct?Ui.green:Ui.accent;value:!path.running?Ui.t("未协商","Pending"):path.dsd?Ui.dsdOutput:path.direct?Ui.t("整数 PCM 直通","Integer PCM pass-through"):path.capture?Ui.t("仅分析","Analysis only"):Ui.t("浮点处理","Float processing")}
    Reading {visible:path.running && !path.blind && path.info.bufferMs!==undefined;label:Ui.t("设备缓冲 / 待播放","Buffer / queued");value:Ui.unit(path.info.bufferMs,"ms",2)+"   /   "+(path.info.paddingFrames!==undefined?Ui.unit(1000*path.info.paddingFrames/path.info.rate,"ms",2):"—")}
    Reading {visible:path.running && path.info.asio && !path.blind;label:Ui.t("驱动声道 / 延迟","Driver channels / latency");value:(path.info.firstChannel||1)+" – "+((path.info.firstChannel||1)+(path.info.channels||1)-1)+"   /   "+Ui.unit(path.info.driverLatency,"ms",2)}
    Reading {visible:path.running && !path.blind && path.info.clockPpm!==undefined;label:Ui.t("时钟偏差 / 拟合时长","Clock drift / fit span");value:Ui.unit(path.info.clockPpm,"ppm",2)+"   /   "+Ui.unit(path.info.clockFitSeconds,"s",1)}
    Reading {visible:path.running && !path.blind && path.info.underruns!==undefined;label:Ui.t("供数中断 / 驱动欠载","Starvation / driver underruns");value:String(path.info.underruns||0)+"   /   "+(path.info.driverUnderruns??"—");ink:path.info.underruns||path.info.driverUnderruns?Ui.amber:Ui.text}
    Reading {visible:path.running && !path.blind && path.info.packets!==undefined;label:Ui.t("RTP 收到 / 丢失 / 抖动","RTP received / lost / jitter");value:(path.info.packets||0)+"   /   "+(path.info.lost||0)+"   /   "+Ui.unit(path.info.jitter,"ms",2)}
    Txt {Layout.fillWidth:true;Layout.topMargin:4;Layout.leftMargin:4;Layout.rightMargin:10;wrapMode:Text.Wrap;elide:Text.ElideNone;size:12;color:Ui.muted;lineHeight:1.3;text:path.reasons}
}
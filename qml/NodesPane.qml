import QtQuick
import QtQuick.Layouts
import Auralis

Box {
    id:pane
    readonly property var readings:App.compare.round?({}):App.nodes
    readonly property var stages:readings.stages||[]
    readonly property var names:stages.map(row=>row.name)
    readonly property var labels:names.map(key=>Ui.nodeName(key))
    readonly property bool ready:stages.length>0
    readonly property bool narrow:width<715
    property int scope:App.to>App.from?1:0
    property int fft:4096
    property real length:30
    property real offsetSec:0
    readonly property string measurementId:readings.ticket||""
    onMeasurementIdChanged:if(measurementId){
        offsetSec=readings.from??0
        scope=offsetSec>0?3:0
        length=Math.max(.01,readings.to-offsetSec)
        multi=readings.channels>2
        fft=readings.fft??4096
        const pair=readings.pair||{}
        reference=chain.includes(pair.a)?pair.a:"source"
        response=chain.includes(pair.b)?pair.b:"output"
        pairChannel=pair.channel||1
        testTone=(readings.toneHz||0)>0
        if(testTone)toneHz=readings.toneHz
    }
    property int a:0
    property int b:Math.max(0,stages.length-1)
    readonly property var chain:["source"].concat(App.nodeKeys).concat(["output"])
    readonly property var chainNames:chain.map(key=>Ui.nodeName(key))
    property string reference:"source"
    property string response:"output"
    property int pairChannel:1
    property bool testTone:false
    property real toneHz:App.current.generator?.freq??997
    readonly property var pair:readings.pair||({})
    onChainChanged:{
        if(!chain.includes(reference))reference="source"
        if(!chain.includes(response))response="output"
    }
    property int display:0
    property bool multi:false
    onStagesChanged:{a=0;b=Math.max(0,stages.length-1)}
    ScrollColumn {
        anchors.fill:parent;spacing:10
        RowLayout {
            Layout.fillWidth:true
            Section {Layout.fillWidth:true;glyph:"activity";text:Ui.t("同步节点分析","Synchronized nodes")}
            Btn {glyph:"download";flat:true;enabled:pane.ready;text:pane.narrow?"":"JSON";tip:Ui.t("导出节点数据","Export node data");onClicked:Ui.shell.saveAs("nodes","json")}
            Btn {
                primary:true;glyph:"play";text:Ui.t("分析各节点","Analyze chain")
                enabled:!App.job.active && !!App.current.type && !Ui.live(App.current) && !App.compare.round && (pane.scope!==1 || App.to>App.from)
                onClicked:App.runNodes({from:pane.scope===1?App.from:pane.scope===2?App.position:pane.scope===3?pane.offsetSec:0,
                    duration:pane.scope===1?Math.min(600,App.to-App.from):pane.length,fft:pane.fft,multichannel:pane.multi,
                    pairA:pane.reference,pairB:pane.response,pairChannel:pane.multi?pane.pairChannel:Math.min(2,pane.pairChannel),
                    toneHz:pane.testTone?pane.toneHz:0})
            }
        }
        RowLayout {
            Layout.fillWidth:true;spacing:8
            Choice {model:Ui.en?["From start","Selection","Playhead","Custom start"]:["从头开始","当前选区","从播放位置","自定起点"];selectedIndex:pane.scope;onActivated:i=>pane.scope=i;Layout.preferredWidth:116}
            Num {visible:pane.scope===3;value:pane.offsetSec;minimum:0;maximum:Math.max(0,App.duration-.01);step:1;decimals:3;suffix:"s";onEdited:n=>pane.offsetSec=n;Layout.preferredWidth:92}
            Num {enabled:pane.scope!==1;value:pane.scope===1?Math.min(600,Math.max(0,App.to-App.from)):pane.length;minimum:.01;maximum:600;step:5;decimals:2;suffix:"s";onEdited:n=>pane.length=n}
            Txt {text:"FFT";size:11;color:Ui.muted}
            Choice {model:[512,1024,2048,4096,8192,16384,32768,65536];selectedIndex:model.indexOf(pane.fft);onActivated:i=>pane.fft=model[i];Layout.preferredWidth:92}
            Item {Layout.fillWidth:true}
            Btn {visible:App.current.channels>2 && App.current.channels<=8;flat:true;active:pane.multi;text:App.current.channels+" CH";onClicked:pane.multi=!pane.multi}
        }
        RowLayout {
            Layout.fillWidth:true;spacing:7
            Txt {text:"A";color:Ui.accent;strong:true}
            Choice {model:pane.chainNames;selectedIndex:pane.chain.indexOf(pane.reference);onActivated:i=>pane.reference=pane.chain[i];Layout.fillWidth:true;Layout.preferredWidth:110}
            Txt {text:"→  B";color:Ui.amber;strong:true}
            Choice {model:pane.chainNames;selectedIndex:pane.chain.indexOf(pane.response);onActivated:i=>pane.response=pane.chain[i];Layout.fillWidth:true;Layout.preferredWidth:110}
            Choice {model:Array.from({length:pane.multi?Math.max(2,Math.min(8,App.current.channels||2)):2},(_,i)=>"CH "+(i+1));selectedIndex:Math.min(model.length,pane.pairChannel)-1;onActivated:i=>pane.pairChannel=i+1;Layout.preferredWidth:79}
            Btn {flat:true;text:"THD+N";active:pane.testTone;onClicked:pane.testTone=!pane.testTone}
        }
        RowLayout {
            visible:pane.testTone;Layout.fillWidth:true
            Num {value:pane.toneHz;minimum:1;maximum:(App.current.rate||48000)*.49;step:1;decimals:2;suffix:"Hz";onEdited:n=>pane.toneHz=n}
            Txt {Layout.fillWidth:true;wrapMode:Text.Wrap;size:11;color:Ui.amber;text:Ui.t("仅适用于已知纯音。取选定声道前 3 秒，最多 384000 帧。","Known sine tests only. First 3 s of this channel, up to 384,000 frames.")}
        }
        Txt {
            Layout.fillWidth:true;wrapMode:Text.Wrap;elide:Text.ElideNone;size:11
            color:pane.readings.stale || App.dsp.bypass?Ui.amber:Ui.muted
            text:pane.readings.stale?Ui.t("处理链已改变。下方保留上一次分析结果。","Chain changed since this measurement."):
                App.dsp.bypass?Ui.t("已开启整体旁路，只比较输入与输出。","Bypass is on. Only input and output are measured."):
                Ui.t("一次解码同步采集全部启用节点，补偿插件延迟。保留滤波器相位和声道延时，最多 600 秒。","One pass over all active stages, compensating plugin latency. Filter phase and intentional delays are retained. Up to 600 s.")
        }
        RowLayout {
            Layout.fillWidth:true;visible:!pane.ready
            ColumnLayout {
                Layout.fillWidth:true;spacing:2
                Repeater {
                    model:["source"].concat(App.nodeKeys).concat(["output"])
                    RowLayout {
                        id:signal;required property string modelData;required property int index
                        Layout.fillWidth:true;Layout.preferredHeight:34
                        Txt {text:String(signal.index+1).padStart(2,"0");size:11;numeric:true;color:Ui.dim;Layout.preferredWidth:32}
                        Txt {text:Ui.nodeName(signal.modelData);Layout.fillWidth:true}
                        Btn {
                            visible:signal.modelData!=="output" && signal.modelData!=="source"
                            text:Ui.t("实时仪表","Live meter");flat:true;glyph:"audio-lines"
                            onClicked:{App.setting("tap",signal.index+2);Ui.shell.gotoPage(2)}
                        }
                    }
                }
            }
        }
        Section {
            visible:pane.ready;Layout.fillWidth:true
            text:Ui.time(pane.readings.from,true)+" – "+Ui.time(pane.readings.to,true)
            hint:(pane.readings.channels||0)+" CH   ·   "+Ui.rate(pane.readings.rate)+"   ·   PDC  "+(pane.readings.latencySamples||0)+" smp"
        }
        MetricTable {
            visible:pane.ready;model:pane.stages
            Layout.fillWidth:true;Layout.preferredHeight:Math.max(100,Math.min(310,(count+1)*rowHeight+5))
            columns:pane.narrow?["name","rms","truePeak","lufs","gainDb","residualDbfs"]:["name","rms","truePeak","lufs","gainDb","residualDbfs","similarity","latencySamples"]
            titles:[Ui.t("节点","Node"),"RMS","dBTP","LUFS","Δ dB",Ui.t("残差 dBFS","Null dBFS")].concat(pane.narrow?[]:[Ui.t("相似度","Similarity"),"PDC"])
            formatter:(k,v,o)=>k==="name"?Ui.nodeName(v):Ui.fmt(v,k==="latencySamples"?0:k==="similarity"?5:2)
        }
        ColumnLayout {
            visible:pane.ready && !!pane.readings.toneHz;Layout.fillWidth:true
            Section {Layout.fillWidth:true;text:Ui.freq(pane.readings.toneHz||0)+"  ·  CH "+(pane.pair.channel||1);hint:Ui.t("无有效单音时留空","Blank for invalid reference")}
            MetricTable {
                model:pane.stages;Layout.fillWidth:true;Layout.preferredHeight:Math.max(98,Math.min(240,(count+1)*rowHeight+5))
                columns:["name","distortionDb","thdnDb","sinad","snr"];titles:[Ui.t("节点","Node"),"THD dB","THD+N dB","SINAD dB","SNR dB"]
                formatter:(k,v,o)=>k==="name"?Ui.nodeName(v):Ui.fmt(v,3)
            }
        }
        Section {
            visible:pane.ready && !!pane.pair.a;Layout.fillWidth:true
            text:Ui.nodeName(pane.pair.a||"source")+"  →  "+Ui.nodeName(pane.pair.b||"output")+"   ·   CH "+(pane.pair.channel||1)
            hint:"Δ PDC   "+Ui.fmt(pane.pair.latencyDifferenceSamples,0)+" smp"
        }
        StatStrip {
            visible:pane.ready && !!pane.pair.a;Layout.fillWidth:true;compact:true
            values:[[Ui.t("差分","Null"),Ui.db(pane.pair.residualDbfs,2),"dBFS",Ui.accent],[Ui.t("增益","Gain"),Ui.db(pane.pair.gainDb,2),"dB"],[Ui.t("相似度","Similarity"),Ui.fmt(pane.pair.similarity,5),""]]
        }
        RowLayout {
            visible:pane.ready;Layout.fillWidth:true
            Choice {model:[Ui.t("平均频谱","Mean spectrum"),Ui.t("电平时间线","RMS over time"),Ui.t("差分频谱","Null spectrum"),Ui.t("传递相位","Phase"),Ui.t("相干度","Coherence"),Ui.t("频带增益","Gain")];selectedIndex:pane.display;onActivated:i=>{pane.display=i;chart.resetZoom()}}
            Item {Layout.fillWidth:true}
            Rectangle {visible:pane.display<2;width:12;height:2;color:Ui.accent}
            Choice {visible:pane.display<2;model:pane.labels;selectedIndex:pane.a;onActivated:i=>pane.a=i;Layout.preferredWidth:Math.min(160,pane.width*.26)}
            Rectangle {visible:pane.display<2;width:12;height:2;color:Ui.amber}
            Choice {visible:pane.display<2;model:pane.labels;selectedIndex:pane.b;onActivated:i=>pane.b=i;Layout.preferredWidth:Math.min(160,pane.width*.26)}
        }
        Trace {
            id:chart;visible:pane.ready
            Layout.fillWidth:true;Layout.preferredHeight:Math.max(206,pane.height*.37)
            rows:(pane.display>1?pane.readings.transfer:pane.display?pane.readings.timeline:pane.readings.spectrum)||[]
            xKey:pane.display===1?"time":pane.display===2?"residualHz":"hz";xUnit:pane.display===1?"s":"Hz";logAxis:pane.display!==1
            yKey:pane.display>1?["residualDbfs","phase","coherence","gainDb"][pane.display-2]:(pane.names[pane.a]||"source")
            second:pane.display<2?(pane.names[pane.b]||"output"):""
            unit:["dBFS","dBFS","dBFS","°","","dB"][pane.display]
            phase:pane.display===3
            floorValue:pane.display===3?-180:pane.display===4?0:NaN;ceilingValue:pane.display===3?180:pane.display===4?1:NaN
        }
        Txt {
            visible:pane.ready;Layout.fillWidth:true;wrapMode:Text.Wrap;elide:Text.ElideNone;size:11;color:Ui.muted
            text:pane.display>=2?Ui.t("曲线取上次分析的 A、B。每组显示 A 最强的频点，差分显示最大残差。相干度至少需要两窗。","Last measured A and B. Strongest A bin per group or maximum null. Coherence requires at least two windows."):Ui.t("RMS、残差均为 dBFS。增益、残差和相似度以原始信号为参考。PDC 为累计补偿采样数。","RMS and residual are in dBFS. Gain, residual and cosine similarity reference the input. PDC is cumulative latency in samples.")
        }
    }
}

import QtQuick
import QtQuick.Layouts
import Auralis

Box {
    id:pane
    readonly property var readings:App.nodes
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
    }
    property int a:0
    property int b:Math.max(0,stages.length-1)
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
                    duration:pane.scope===1?Math.min(600,App.to-App.from):pane.length,fft:pane.fft,multichannel:pane.multi})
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
        RowLayout {
            visible:pane.ready;Layout.fillWidth:true
            Choice {model:[Ui.t("平均频谱","Mean spectrum"),Ui.t("电平时间线","RMS over time")];selectedIndex:pane.display;onActivated:i=>{pane.display=i;chart.resetZoom()}}
            Item {Layout.fillWidth:true}
            Rectangle {width:12;height:2;color:Ui.accent}
            Choice {model:pane.labels;selectedIndex:pane.a;onActivated:i=>pane.a=i;Layout.preferredWidth:Math.min(160,pane.width*.26)}
            Rectangle {width:12;height:2;color:Ui.amber}
            Choice {model:pane.labels;selectedIndex:pane.b;onActivated:i=>pane.b=i;Layout.preferredWidth:Math.min(160,pane.width*.26)}
        }
        Trace {
            id:chart;visible:pane.ready
            Layout.fillWidth:true;Layout.preferredHeight:Math.max(206,pane.height*.37)
            rows:(pane.display?pane.readings.timeline:pane.readings.spectrum)||[]
            xKey:pane.display?"time":"hz";xUnit:pane.display?"s":"Hz"
            yKey:pane.names[pane.a]||"source";second:pane.names[pane.b]||"output";unit:"dBFS"
        }
        Txt {
            visible:pane.ready;Layout.fillWidth:true;wrapMode:Text.Wrap;elide:Text.ElideNone;size:11;color:Ui.muted
            text:Ui.t("RMS、残差均为 dBFS。增益、残差和相似度以原始信号为参考。PDC 为累计补偿采样数。","RMS and residual are in dBFS. Gain, residual and cosine similarity reference the input. PDC is cumulative latency in samples.")
        }
    }
}

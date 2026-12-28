import QtQuick
import QtQuick.Layouts
import Auralis
ColumnLayout {
    id:pane
    property bool hardware:false
    property real seconds:4
    property real tail:3
    property real level:-24
    property int speaker:0
    property int channel:0
    property string inputDevice:""
    property string outputDevice:""
    property real start:0
    readonly property bool compact:width<580
    readonly property var sources:App.inputs.filter(d=>!d.asio)
    readonly property var sinks:App.outputs.filter(d=>!d.asio)
    readonly property var options:({
        sweepSeconds:seconds,tailSeconds:tail,level:level,speaker:["left","right","both"][speaker],
        channel:channel+1,from:hardware?0:start,liveSweep:hardware,inputDevice:inputDevice,outputDevice:outputDevice
    })
    readonly property var plan:{
        // Hardware readiness follows changes outside the measurement panel.
        const dependencies=[App.status,App.prefs.mute,App.prefs.volume,App.compare.listening,App.dsdMode,sources,sinks]
        return App.sweepInfo(options)
    }
    readonly property bool ready:hardware?!plan.blocked:(!!App.current.type && !Ui.live(App.current))
    function restore(p){
        seconds=p.sweepSeconds??4;tail=p.tailSeconds??3;level=p.level??-24
        speaker=Math.max(0,["left","right","both"].indexOf(p.speaker??"left"))
        channel=Ui.clamp((p.channel??1)-1,0,2);start=p.from??0
        inputDevice=p.inputDevice??"";outputDevice=p.outputDevice??""
        // Loading a project must never arm hardware capture.
        hardware=false
    }
    spacing:6
    enabled:!App.job.active
    RowLayout {
        Layout.fillWidth:true;spacing:5
        Choice {
            Layout.fillWidth:true;Layout.preferredWidth:165;Layout.minimumWidth:104
            model:Ui.en?["Recorded sweep","Play & capture"]:["分析扫频录音","播放并采集"]
            selectedIndex:pane.hardware?1:0;onActivated:i=>pane.hardware=i===1
        }
        Choice {
            Layout.preferredWidth:pane.compact?81:117;dropWidth:169
            model:Ui.en?["Left speaker","Right speaker","Both speakers"]:["左扬声器","右扬声器","左右同时"]
            selectedIndex:pane.speaker;onActivated:i=>pane.speaker=i
        }
        Choice {
            Layout.preferredWidth:pane.compact?81:106;dropWidth:150
            model:Ui.en?["Input L","Input R","Input M"]:["输入 L","输入 R","输入 M"]
            selectedIndex:pane.channel;onActivated:i=>pane.channel=i
        }
        Btn {
            glyph:"download";flat:true;text:pane.compact?"":"WAV"
            tip:Ui.t("导出含同步信号的扫频激励","Export sweep with synchronization pilots")
            onClicked:Ui.shell.saveAs("sweep","wav",Object.assign({title:"Auralis ESS"},pane.options))
        }
    }
    RowLayout {
        visible:pane.hardware;Layout.fillWidth:true;spacing:5
        Icon {name:"mic";side:14;ink:Ui.muted}
        Choice {
            Layout.fillWidth:true;Layout.preferredWidth:1;dropWidth:375
            model:[Ui.t("默认录音设备","Default input")].concat(pane.sources.map(d=>d.name))
            selectedIndex:pane.sources.findIndex(d=>d.id===pane.inputDevice)+1
            onActivated:i=>pane.inputDevice=i?pane.sources[i-1].id:""
        }
        Icon {name:"volume-2";side:14;ink:Ui.muted}
        Choice {
            Layout.fillWidth:true;Layout.preferredWidth:1;dropWidth:375
            model:[Ui.t("默认播放设备","Default output")].concat(pane.sinks.map(d=>d.name))
            selectedIndex:pane.sinks.findIndex(d=>d.id===pane.outputDevice)+1
            onActivated:i=>pane.outputDevice=i?pane.sinks[i-1].id:""
        }
        Btn {flat:true;glyph:"refresh-cw";tip:Ui.t("刷新设备","Refresh devices");onClicked:App.refreshDevices()}
    }
    GridLayout {
        Layout.fillWidth:true;columns:pane.compact?2:4;rowSpacing:5;columnSpacing:9
        FormLine {label:Ui.t("扫频","Sweep");Num {Layout.preferredWidth:75;minimum:2;maximum:12;step:1;decimals:1;suffix:"s";value:pane.seconds;onEdited:n=>pane.seconds=n}}
        FormLine {label:Ui.t("尾音","Tail");Num {Layout.preferredWidth:75;minimum:.5;maximum:6;step:.5;decimals:1;suffix:"s";value:pane.tail;onEdited:n=>pane.tail=n}}
        FormLine {label:Ui.t("峰值","Peak");Num {Layout.preferredWidth:91;minimum:-48;maximum:-18;step:1;decimals:0;suffix:"dBFS";value:pane.level;onEdited:n=>pane.level=n}}
        FormLine {visible:!pane.hardware;label:Ui.t("起点","Start");Num {Layout.preferredWidth:81;minimum:0;maximum:Math.max(0,App.duration-.5);step:.1;decimals:2;suffix:"s";value:pane.start;onEdited:n=>pane.start=n}}
        Txt {visible:pane.hardware;size:11;numeric:true;color:Ui.amber;text:"OUT  "+Ui.fmt(pane.plan.effectiveLevel,1)+" dBFS"}
    }
    Txt {
        Layout.fillWidth:true;wrapMode:Text.Wrap;elide:Text.ElideNone;size:11;color:pane.hardware?Ui.amber:Ui.muted
        text:pane.hardware?(pane.plan.blocked||Ui.t("将发出 20 Hz – 20 kHz 扫频。先调低硬件音量。2 秒后发声，静音或取消可停止。","20 Hz – 20 kHz sweep. Lower hardware volume. Starts after 2 seconds. Mute or cancel to stop.")):
             Ui.t("导出激励并录下完整播放。载入录音后保持相同扫频和尾音时长。","Export and record the full sweep. Open the recording and match sweep and tail lengths.")+"  ·  "+Ui.fmt(pane.plan.duration,2)+" s"
    }
}

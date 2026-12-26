import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import Auralis

ColumnLayout {
    id:sheet
    property bool selection:!App.baseline.analysis && !!App.baseline.selectionReport
    readonly property var previous:App.baseline[selection?"selectionReport":"analysis"]||{}
    readonly property var current:selection?App.region:App.report
    readonly property var rows:{
        let old=previous,now=current,english=Ui.en
        return App.reportRows(selection)
    }
    readonly property bool saved:!!previous.metrics
    readonly property var oldOptions:previous.options||{}
    function submit(){return true}
    function desc(v){
        return v.metrics?Ui.time(v.metrics.begin||0,true)+" – "+Ui.time(v.metrics.end,true)+"   ·   "+Ui.rate(v.metrics.rate)+"   ·   "+Ui.channels[v.options?.channel||0]+"   ·   FFT "+v.metrics.fft:"—"
    }
    spacing:9
    RowLayout {
        Layout.fillWidth:true;spacing:5
        Btn {text:Ui.t("整曲","Track");active:!sheet.selection;onClicked:sheet.selection=false}
        Btn {text:Ui.t("选区","Selection");active:sheet.selection;onClicked:sheet.selection=true}
        Item {Layout.fillWidth:true}
        Btn {flat:true;text:Ui.t("清除快照","Clear snapshot");enabled:!!(App.baseline.analysis||App.baseline.selectionReport);onClicked:App.clearBaseline()}
        Btn {text:Ui.t("以当前结果为快照","Capture current results");glyph:"camera";enabled:!!(App.report.frames || App.region.frames) && !App.compare.round;onClicked:App.rememberReport()}
    }
    ColumnLayout {
        Layout.fillWidth:true;spacing:1
        Pair {label:Ui.t("快照","Snapshot")+"   "+(App.baseline.date||"");Layout.fillWidth:true;value:sheet.previous.title||"—";mono:false;ink:Ui.amber}
        Pair {label:Ui.t("快照参数","Saved parameters");Layout.fillWidth:true;value:sheet.desc(sheet.previous);mono:false}
        Pair {label:Ui.t("当前音频","Current source");Layout.fillWidth:true;value:Ui.title(App.current);ink:Ui.accent;mono:false}
        Pair {label:Ui.t("当前参数","Current parameters");Layout.fillWidth:true;value:sheet.desc({metrics:sheet.current.frames?sheet.current:null,options:App.analysisOptions});mono:false}
    }
    Txt {
        Layout.fillWidth:true;color:Ui.muted;size:11
        text:sheet.saved?Ui.t("差值为当前值减去快照值。请核对音源、声道和测量范围。","Delta is current minus snapshot. Check source, channels and range."):
            Ui.t("分析后点击上方按钮保留读数，或打开已保存测量结果的工程。","Capture results after analysis or open a project containing measurements.")
    }
    component Cells:RowLayout {
        property var values:[]
        property bool header:false
        spacing:9
        Repeater {
            model:5
            Txt {
                required property int index
                Layout.fillWidth:index===0
                Layout.preferredWidth:index===0?160:index===4?64:110
                text:parent.values[index]||""
                horizontalAlignment:index===0||index===4?Text.AlignLeft:Text.AlignRight
                numeric:index!==0 && !parent.header
                size:parent.header?11:12;strong:parent.header
                color:index===1?Ui.amber:index===2?Ui.accent:index===4 || parent.header?Ui.muted:Ui.text
            }
        }
    }
    Rectangle {
        Layout.fillWidth:true;implicitHeight:31;color:Ui.ctrl;radius:3
        Cells {anchors.fill:parent;anchors.leftMargin:11;anchors.rightMargin:17;header:true;values:Ui.en?["Metric","Snapshot","Current","Delta","Unit"]:["指标","快照","当前","差值","单位"]}
    }
    ListView {
        id:table;Layout.fillWidth:true;Layout.fillHeight:true;Layout.preferredHeight:333;clip:true
        model:sheet.rows
        ScrollBar.vertical:ScrollBar {width:7}
        delegate:Rectangle {
            required property var modelData
            required property int index
            width:table.width;height:30;color:index%2?Ui.base:"transparent"
            Cells {anchors.fill:parent;anchors.leftMargin:11;anchors.rightMargin:17;values:[modelData.label,modelData.saved,modelData.value,modelData.delta,modelData.unit]}
        }
        Txt {anchors.centerIn:parent;visible:table.count===0;color:Ui.dim;text:Ui.t("暂无测量结果","No measurements available")}
    }
}
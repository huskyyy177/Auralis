import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import Auralis

Sheet {
    id:panel
    objectName:"accuracy"
    heading:Ui.t("精度验证","Measurement accuracy")+"    ·    "+Qt.application.name
    glyph:"badge-check"
    width:Math.min(1040,Overlay.overlay.width-40)
    height:Math.min(740,Overlay.overlay.height-36)
    property var archive:({})
    property int sheet:0
    readonly property var sets:["itu","ebu","bench"]
    readonly property var labels:["ITU-R BS.2217-2","EBU v05",Ui.t("软件基准","Bench tests")]
    readonly property var group:archive[sets[sheet]]||{}
    readonly property var all:group.results||[]
    readonly property var rows:{
        const t=filterBox.text.trim().toLocaleLowerCase()
        return all.filter(r=>!t || (r.test+" "+(r.metric||"")+" "+metric(r)).toLocaleLowerCase().includes(t))
    }
    readonly property var entry:rows[list.currentIndex]||{}
    function metric(r) {
        if(r.metric==="truePeak")return "True Peak"
        if(r.metric==="lra")return "LRA"
        if(r.metric==="maxM")return "M max"
        if(r.metric==="maxS")return "S max"
        return r.integrated!==undefined?"LUFS-I":r.test||""
    }
    function label(r) {
        if(r.hz)return Ui.freq(r.hz)+"   ·   "+Ui.rate(r.rate)
        if(r.test==="THD+N with H2")return "1 kHz + H2"
        if(r.rateIn)return r.rateIn/1000+" → "+r.rateOut/1000+" kHz"
        if(r.test==="Identical null")return "Null    ·    "+r.frames+" "+Ui.t("帧","frames")
        if(r.test==="ABX")return "ABX    ·    "+r.correct+" / "+r.trials
        if(r.test==="Dynamics")return "DR Meter    ·    "+r.drBlocks+" × 3 s"
        return (r.test||"").replace(/\.wav$/,"")
    }
    function measured(r) {
        if(r.integrated!==undefined)return Ui.db(r[r.metric||"integrated"],6)
        if(r.hz)return Ui.db(r.measuredDbfs,7)
        if(r.thdnDb!==undefined)return Ui.db(r.thdnDb,6)
        if(r.rateIn)return Ui.fmt(r.stopAttenuationDb,5)+" dB"
        if(r.rmsLinear!==undefined)return "RMS  "+r.rmsLinear
        if(r.oneSided!==undefined)return Ui.fmt(r.oneSided,9)
        return Ui.fmt(r.drMeter,7)
    }
    function expected(r) {
        if(r.integrated!==undefined)return Ui.db(r.target,1)
        if(r.hz)return Ui.db(r.targetDbfs,2)
        if(r.thdnDb!==undefined)return Ui.db(r.targetDb,1)
        if(r.rateIn)return Ui.t("阻带衰减","Stopband")
        if(r.rmsLinear!==undefined)return "0"
        if(r.oneSided!==undefined)return "697/65536"
        return Ui.fmt(r.drExpected,7)
    }
    function residual(r) {
        if(r.target<=-175)return "—"
        const d=r.delta??r.errorLU??r.errorDb??(r.rateIn?r.rippleDb:r.thdnDb!==undefined?r.thdnDb-r.targetDb:r.oneSided!==undefined?r.oneSided-r.reference:r.drMeter!==undefined?r.drMeter-r.drExpected:r.peakLinear)
        if(!d)return "0"
        return (d>0 && !r.rateIn?"+":"")+(Math.abs(d)<.00001?d.toExponential(3):d.toFixed(6))
    }
    function criterion(r) {
        if(!r.test)return ""
        if(r.integrated!==undefined) {
            let unit=r.metric==="truePeak"?"dBTP":r.metric==="lra"?"LU":"LUFS"
            let tolerance=r.target<=-175?Ui.t("仅 LFE · 无有效响度","LFE only · no finite loudness"):
                          r.metric==="truePeak"?"−0.4 … +0.2 dB":r.metric==="lra"?"±1 LU":"±0.1 LU"
            return [unit,tolerance,Ui.rate(r.rate),r.bits+" bit",r.channels+" ch",Ui.time(r.frames/r.rate,true)].join("    ·    ")
        }
        if(r.hz)return "±0.01 dB    ·    THD+N "+Ui.db(r.thdnDb,3)+" dB    ·    "+Ui.t("矩形窗","Rectangular")+"    ·    DC … "+Ui.freq(r.rate/2)+"  (−DC)"
        if(r.thdnDb!==undefined)return "H2  −80 dBc    ·    THD "+Ui.db(r.thdDb,6)+" dB    ·    "+Ui.rate(r.rate)
        if(r.rateIn)return Ui.t("偏差列为通带纹波","Deviation shows passband ripple")+" (dB)    ·    20 Hz … 20 kHz    ·    "+Ui.t("阻带","Stopband")+" 26 … 48 kHz    ·    FFT "+r.fft
        if(r.rmsLinear!==undefined)return Ui.t("关闭对齐和响度匹配","No alignment or loudness matching")+"    ·    "+Ui.rate(r.rate)+"    ·    Peak "+r.peakLinear
        if(r.oneSided!==undefined)return Ui.t("单侧二项分布","One-sided binomial")+"    ·    A "+r.A+"    ·    B "+r.B+"    ·    "+Ui.t("切换","Transitions")+" "+r.transitions
        return "RMS Percentile Range  "+Ui.fmt(r.rmsPercentileRange,5)+" dB    ·    PLR "+Ui.fmt(r.plr,3)+" dB    ·    PSR "+Ui.fmt(r.psr,3)+" dB"
    }
    function pick(i){sheet=i;filterBox.clear();list.currentIndex=0;list.positionViewAtBeginning()}
    onAboutToShow:{if(!archive.itu)archive=App.accuracyResults();pick(sheet)}
    component Cells:RowLayout {
        id:line
        property var record:({})
        property bool header:false
        spacing:10
        Icon {name:line.header?"":line.record.pass?"circle-check":"circle-alert";side:15;ink:line.record.pass?Ui.green:Ui.red;opacity:line.header?0:1}
        Txt {Layout.fillWidth:true;size:12;color:line.header?Ui.muted:Ui.ink;text:line.header?Ui.t("测试信号","Test case"):panel.label(line.record);elide:Text.ElideMiddle}
        Txt {Layout.preferredWidth:119;text:line.header?Ui.t("测量项","Metric"):panel.metric(line.record);size:12;color:line.header?Ui.muted:Ui.text}
        Txt {Layout.preferredWidth:106;text:line.header?Ui.t("参考","Reference"):panel.expected(line.record);numeric:!line.header;size:12;horizontalAlignment:Text.AlignRight;color:Ui.muted}
        Txt {Layout.preferredWidth:127;text:line.header?Ui.t("实测","Measured"):panel.measured(line.record);numeric:!line.header;size:12;horizontalAlignment:Text.AlignRight;color:line.header?Ui.muted:Ui.ink}
        Txt {Layout.preferredWidth:113;text:line.header?Ui.t("偏差","Deviation"):panel.residual(line.record);numeric:!line.header;size:12;horizontalAlignment:Text.AlignRight;color:line.header?Ui.muted:Ui.accent}
    }
    ColumnLayout {
        anchors.fill:parent;anchors.margins:17;spacing:10
        RowLayout {
            Layout.fillWidth:true;spacing:6
            Repeater {
                model:panel.labels
                Btn {
                    required property int index;required property string modelData
                    active:panel.sheet===index;flat:true
                    text:modelData+"   "+(panel.archive[panel.sets[index]]?.total||0)
                    onClicked:panel.pick(index)
                }
            }
            Item {Layout.fillWidth:true}
            Field {id:filterBox;glyph:"search";canClear:true;Layout.preferredWidth:190;placeholderText:Ui.t("按信号或测量项查找","Filter by case or metric");onTextChanged:list.currentIndex=0}
            Txt {color:Ui.green;strong:true;text:((panel.group.total||0)-(panel.group.failed||0))+" / "+(panel.group.total||0)+"  "+Ui.t("通过","passed");Layout.leftMargin:8}
        }
        Rectangle {
            Layout.fillHeight:true;Layout.fillWidth:true;radius:4;color:Ui.base;border.color:Ui.rim
            ColumnLayout {
                anchors.fill:parent;anchors.margins:1;spacing:0
                Cells {header:true;Layout.fillWidth:true;Layout.preferredHeight:36;Layout.leftMargin:12;Layout.rightMargin:19}
                Line {Layout.fillWidth:true;color:Ui.rim}
                ListView {
                    id:list;Layout.fillWidth:true;Layout.fillHeight:true;clip:true;model:panel.rows
                    boundsBehavior:Flickable.StopAtBounds
                    delegate:Rectangle {
                        id:row
                        required property int index;required property var modelData
                        height:35;width:list.width-7
                        color:ListView.isCurrentItem?Ui.tint:hover.hovered?Ui.hover:"transparent"
                        HoverHandler {id:hover}
                        TapHandler {onTapped:list.currentIndex=row.index}
                        Cells {anchors.fill:parent;anchors.leftMargin:12;anchors.rightMargin:12;record:row.modelData}
                        Line {width:parent.width;anchors.bottom:parent.bottom}
                    }
                    ScrollBar.vertical:ScrollBar {width:6}
                    Txt {visible:!list.count;anchors.centerIn:parent;text:Ui.t("无匹配记录","No matching tests");color:Ui.muted}
                }
            }
        }
        Txt {Layout.fillWidth:true;color:Ui.ink;strong:true;text:panel.entry.test||"—";elide:Text.ElideMiddle}
        Txt {Layout.fillWidth:true;color:Ui.text;text:panel.criterion(panel.entry);wrapMode:Text.Wrap;size:12}
        Line {Layout.fillWidth:true}
        RowLayout {
            Layout.fillWidth:true;spacing:9
            Txt {Layout.fillWidth:true;size:11;color:Ui.muted;text:(panel.group.date||"")+"   ·   "+Ui.t("离线测试选集，未经机构认证","Selected offline tests, no formal certification")}
            Btn {glyph:"external-link";text:Ui.t("完整报告","Full report");onClicked:App.openAccuracyReport()}
            Btn {glyph:"copy";text:Ui.t("复制本项","Copy case");enabled:!!panel.entry.test;onClicked:App.copyText(JSON.stringify(panel.entry,null,2))}
            Btn {glyph:"file-json";text:Ui.t("复制整组 JSON","Copy suite JSON");onClicked:App.copyText(JSON.stringify(panel.group,null,2))}
        }
    }
}

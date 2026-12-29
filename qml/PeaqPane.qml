import QtQuick
import QtQuick.Layouts
import Auralis
ColumnLayout {
    id:root
    property var metrics:({})
    property var advanced:({})
    property int modelIndex:1
    property real calibration:92
    property bool blind:false
    signal modelEdited(int next)
    signal levelEdited(real next)
    readonly property bool valid:!blind && metrics.available===true
    readonly property bool compact:width<580
    readonly property var labels:{
        return {
            BandwidthRefB:Ui.t("参考带宽 · FFT 格","Reference bandwidth · bins"),
            BandwidthTestB:Ui.t("被测带宽 · FFT 格","Test bandwidth · bins"),
            TotalNMRB:Ui.t("总噪声掩蔽比 · dB","Total noise-to-mask · dB"),
            WinModDiff1B:Ui.t("滑窗调制差","Windowed modulation"),
            ADBB:Ui.t("平均失真块","Average distorted block"),
            EHSB:Ui.t("误差谐波结构","Error harmonic structure"),
            AvgModDiff1B:Ui.t("平均调制差 1","Mean modulation 1"),
            AvgModDiff2B:Ui.t("平均调制差 2","Mean modulation 2"),
            RmsNoiseLoudB:Ui.t("噪声响度均方根","RMS noise loudness"),
            MFPDB:Ui.t("最大检出概率","Max. detection probability"),
            RelDistFramesB:Ui.t("失真帧比例","Distorted frame fraction"),
            RmsModDiffA:Ui.t("调制差均方根","RMS modulation difference"),
            RmsNoiseLoudAsymA:Ui.t("非对称噪声响度","Asymmetric noise loudness"),
            SegmentalNMRB:Ui.t("分段噪声掩蔽比 · dB","Segmental NMR · dB"),
            AvgLinDistA:Ui.t("平均线性失真","Mean linear distortion")
        }
    }
    readonly property string reason:{
        if(blind)return Ui.t("盲听期间已隐藏评分","Grades hidden during a blind trial")
        switch(metrics.reason) {
        case "disabled":return Ui.t("本次计算已关闭 PEAQ","PEAQ was disabled for this comparison")
        case "tooShort":return Ui.t("重叠时长不足 1 秒","Less than one second of overlap")
        case "silence":return Ui.t("一路或两路接近静音","One or both inputs are silent")
        case "incompleteMov":return Ui.t("测量量不完整，无法评分","Grade unavailable. Incomplete model outputs")+(metrics.missingMovs?.length?" · "+metrics.missingMovs.join(", "):"")
        case "model":return Ui.t("听觉模型初始化失败","Could not initialize the auditory model")
        case "resampler":return Ui.t("无法转换至 48 kHz","48 kHz conversion failed")
        case "nonFinite":return Ui.t("输入包含无效采样","Invalid input samples")
        default:return Ui.t("选择模型后点击「计算对比」","Choose a model and run Compare")
        }
    }
    spacing:0
    RowLayout {
        Layout.fillWidth:true;Layout.preferredHeight:39
        Layout.leftMargin:9;Layout.rightMargin:9;spacing:6;enabled:!root.blind
        Txt {text:Ui.t("下次对比","Next run");color:Ui.muted;size:11;visible:!root.compact}
        Choice {
            Layout.preferredWidth:root.compact?134:168
            selectedIndex:root.modelIndex
            model:[Ui.t("关闭评分","No grade"),"PEAQ · Basic","PEAQ · Advanced","Basic + Advanced"]
            onActivated:i=>root.modelEdited(i)
        }
        Item {Layout.fillWidth:true}
        Txt {text:Ui.t("满幅正弦","Full-scale sine");color:Ui.muted;size:11;visible:!root.compact}
        Num {Layout.preferredWidth:112;value:root.calibration;minimum:60;maximum:120;step:1;decimals:1;suffix:"dB SPL";onEdited:n=>root.levelEdited(n)}
    }
    Line {Layout.fillWidth:true}
    Txt {
        visible:!root.blind && !!root.advanced.model
        Layout.fillWidth:true;Layout.leftMargin:14;Layout.preferredHeight:29
        text:"Advanced   ·   ODG  "+Ui.fmt(root.advanced.odg,3)+"     DI  "+Ui.fmt(root.advanced.di,3)+"    "+(root.advanced.reason||"")
        color:Ui.amber;numeric:true
    }
    RowLayout {
        Layout.fillWidth:true;Layout.leftMargin:16;Layout.rightMargin:16;Layout.preferredHeight:70;spacing:16
        visible:root.valid
        ColumnLayout {
            spacing:1
            Txt {text:"ODG · "+(root.metrics.model==="advanced"?"Advanced":"Basic");size:10;color:Ui.muted}
            Txt {text:Ui.fmt(root.metrics.odg,3);numeric:true;size:22;strong:true;color:Ui.accent}
        }
        ColumnLayout {
            spacing:4;Layout.fillWidth:true
            RowLayout {
                Layout.fillWidth:true
                Txt {text:Ui.t("很烦扰","Very annoying");size:10;color:Ui.muted}
                Item {Layout.fillWidth:true}
                Txt {text:Ui.t("听不出差别","Imperceptible");size:10;color:Ui.muted}
            }
            Rectangle {
                id:scale;Layout.fillWidth:true;Layout.preferredHeight:5;radius:2
                gradient:Gradient {
                    orientation:Gradient.Horizontal
                    GradientStop {position:0;color:Ui.red}
                    GradientStop {position:.54;color:Ui.amber}
                    GradientStop {position:1;color:Ui.accent}
                }
                Rectangle {width:3;height:13;radius:1;y:-4;x:Ui.clamp(1+(root.metrics.odg||0)/4,0,1)*scale.width-width/2;color:Ui.ink;border.color:Ui.plot}
            }
            Item {
                Layout.fillWidth:true;Layout.preferredHeight:13
                Repeater {
                    model:5
                    Txt {required property int index;x:parent.width*index/4-width/2;text:String(index-4);numeric:true;size:10;color:Ui.muted}
                }
            }
        }
        ColumnLayout {
            visible:!root.compact;spacing:1
            Txt {text:Ui.t("失真指数","Distortion index");size:10;color:Ui.muted}
            Txt {text:"DI "+Ui.fmt(root.metrics.di,3);size:14;numeric:true;color:Ui.ink}
        }
    }
    Txt {
        visible:!root.valid;Layout.fillWidth:true;Layout.preferredHeight:44
        horizontalAlignment:Text.AlignHCenter;wrapMode:Text.Wrap;color:Ui.amber;size:11;text:root.reason
    }
    MetricTable {
        Layout.fillWidth:true;Layout.fillHeight:true
        visible:!root.blind && !!root.metrics.movs?.length
        model:visible?root.metrics.movs:[]
        columns:["name","value","note"]
        titles:["MOV",Ui.t("数值","Value"),Ui.t("说明","Meaning")]
        formatter:(key,v,row)=>key==="note"?root.labels[row.name]||"":key==="value"?Ui.fmt(v,5):String(v)
    }
    Item {Layout.fillHeight:true;visible:root.blind || !root.metrics.movs?.length}
}

import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import Auralis
Sheet {
    id:sheet
    heading:Ui.t("推理资源与任务队列","Inference resources and queue")
    glyph:"cpu"
    width:Math.min(720,(Overlay.overlay?.width||768)-46)
    height:Math.min(618,(Overlay.overlay?.height||680)-54)
    signal recalled(var record)
    function title(k){
        let i=["terms","similar","index","clearIndex","separate","notes","voice","speech","tags"].indexOf(k)
        return (Ui.en?["Text","Similar","Index","Clear","Stems","Notes","Pitch","Speech","Tags"]:
            ["文字搜索","相似音乐","更新索引","清除索引","音源分离","音符识别","音高跟踪","转录","声音标签"])[i]||k||""
    }
    component TaskRow:Rectangle {
        id:entry
        required property var record
        Layout.fillWidth:true;Layout.preferredHeight:52;radius:4
        color:record.busy?Ui.tint:Ui.base
        RowLayout {
            anchors.fill:parent;anchors.leftMargin:10;anchors.rightMargin:6;spacing:7
            Txt {text:sheet.title(entry.record.operation);size:12;color:Ui.accent;strong:true;Layout.preferredWidth:Ui.px(72)}
            ColumnLayout {
                Layout.fillWidth:true;spacing:2
                Txt {Layout.fillWidth:true;text:entry.record.query||entry.record.title||Ui.t("媒体库","Library");strong:true}
                Txt {
                    Layout.fillWidth:true;size:11
                    color:entry.record.error?Ui.red:entry.record.paused?Ui.amber:Ui.muted
                    text:entry.record.error || (entry.record.cancelled?Ui.t("已取消","Cancelled"):entry.record.paused?Ui.t("已暂停","Paused"):
                        entry.record.busy?entry.record.progress+" %":entry.record.queued?Ui.t("排队中","Queued"):
                        (entry.record.backend||"")+" · "+Ui.fmt(entry.record.ms/1000,2)+" s"+(entry.record.resources?.vramPeakMiB?" · "+entry.record.resources.vramPeakMiB+" MiB":""))
                    HoverHandler {id:why}
                    Tip {visible:why.hovered && (!!entry.record.fallback || parent.truncated);text:entry.record.fallback||parent.text}
                }
            }
            Btn {visible:!!entry.record.queued;flat:true;glyph:"arrow-up";tip:Ui.t("优先处理","Move to front");onClicked:Ai.manage(entry.record.ticket,"prioritize")}
            Btn {visible:!!entry.record.active;flat:true;glyph:entry.record.paused?"play":"pause";tip:Ui.t("暂停或继续","Pause or resume");onClicked:Ai.manage(entry.record.ticket,entry.record.paused?"resume":"pause")}
            Btn {visible:!!entry.record.active;flat:true;glyph:"x";tip:Ui.t("取消任务","Cancel job");onClicked:Ai.manage(entry.record.ticket,"cancel")}
            Btn {
                visible:!entry.record.active && !entry.record.cancelled && !entry.record.error && !["index","clearIndex"].includes(entry.record.operation)
                flat:true;enabled:!Ai.state.busy;glyph:"file-chart-column";text:Ui.t("查看","View")
                onClicked:if(Ai.recall(entry.record.ticket)){sheet.recalled(entry.record);sheet.close()}
            }
        }
    }
    ScrollColumn {
        anchors.fill:parent;inset:16;spacing:10
        Section {Layout.fillWidth:true;text:Ai.models.cuda?Ai.models.cudaGpu:Ai.models.gpu||"CPU";hint:Ai.models.cuda?"CUDA 13 · "+Ai.models.vramMiB+" MiB":Ui.t("CUDA 不可用","CUDA unavailable")}
        GridLayout {
            columns:2;Layout.fillWidth:true;columnSpacing:24;rowSpacing:8
            FormLine {
                Layout.preferredWidth:1;Layout.fillWidth:true;label:Ui.t("模型精度","Precision")
                Choice {model:[Ui.t("自动","Auto"),"FP32","FP16"];selectedIndex:App.prefs.aiPrecision;onActivated:i=>App.setting("aiPrecision",i)}
            }
            FormLine {
                Layout.preferredWidth:1;Layout.fillWidth:true;label:Ui.t("显存预算","VRAM budget")
                Num {value:App.prefs.aiVram;minimum:0;maximum:65536;decimals:0;step:512;suffix:"MiB";onEdited:n=>App.setting("aiVram",n)}
            }
            FormLine {
                Layout.preferredWidth:1;Layout.fillWidth:true;label:"BS-RoFormer"
                Choice {model:[Ui.t("自动","Auto"),"2 s","4 s","8 s"];selectedIndex:[0,2,4,8].indexOf(App.prefs.aiChunk);onActivated:i=>App.setting("aiChunk",[0,2,4,8][i])}
            }
            FormLine {
                Layout.preferredWidth:1;Layout.fillWidth:true;label:Ui.t("分离重叠","Stem overlap")
                Num {value:App.prefs.aiOverlap;minimum:5;maximum:75;decimals:0;step:5;suffix:"%";onEdited:n=>App.setting("aiOverlap",n)}
            }
        }
        Txt {Layout.fillWidth:true;wrapMode:Text.Wrap;elide:Text.ElideNone;size:11;color:Ui.muted
            text:Ui.t("显存设为 0 时自动分配，当前约 %1 MiB。FP16 需要配套模型。较长分块能保留更多上下文。每次运行一个模型任务，最多等待 24 项。","0 uses the automatic budget of about %1 MiB. FP16 requires a matching model. Longer blocks preserve more context. One task runs at a time, with up to 24 waiting.").arg(Ai.models.autoBudgetMiB)}
        Section {Layout.fillWidth:true;text:Ui.t("执行队列","Run queue");hint:String(Ai.queued.length+(Ai.state.busy?1:0))}
        TaskRow {record:Ai.state;visible:!!Ai.state.busy}
        Repeater {model:Ai.queued;TaskRow {required property var modelData;record:modelData}}
        Txt {visible:!Ai.state.busy && !Ai.queued.length;color:Ui.muted;Layout.fillWidth:true;text:Ui.t("没有等待执行的任务","The queue is empty")}
        Section {Layout.fillWidth:true;text:Ui.t("最近任务","Recent jobs");hint:Ui.t("本次会话 · 最多 10 项","This session · last 10")}
        Repeater {model:Ai.recent;TaskRow {required property var modelData;record:modelData}}
    }
}

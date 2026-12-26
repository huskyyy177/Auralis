import QtQuick
import QtQuick.Layouts
import QtQuick.Controls
import QtQuick.Dialogs
import Auralis

Sheet {
    id:panel
    heading:Ui.t("整理音频文件","Organize audio files")
    glyph:"folder-sync"
    width:Math.min(890,Overlay.overlay.width-40)
    height:Math.min(680,Overlay.overlay.height-42)
    property var ids:[]
    property int mode:0
    property int subfolders:0
    property string folder:""
    property int page:0
    property bool dirty:false
    property bool confirmation:false
    readonly property var plan:App.filePlan
    readonly property bool running:!!plan.running
    readonly property bool complete:!!plan.complete
    readonly property bool busy:dirty || !!plan.busy
    readonly property int pages:Math.max(1,Math.ceil((plan.total||0)/100))
    readonly property var names:Ui.en?["Rename","Copy","Move"]:["重命名","复制","移动"]
    readonly property var reasons:({
        "local":Ui.t("非本地文件","Not a file"),"cue":Ui.t("CUE 关联","CUE reference"),"playing":Ui.t("播放中","In use"),
        "missing":Ui.t("文件不可用","Unavailable"),"changed":Ui.t("源文件变更","Source changed"),"folder":Ui.t("选择有效目录","Choose folder"),
        "pattern":Ui.t("命名无效","Invalid name"),"same":Ui.t("无变化","Unchanged"),"exists":Ui.t("目标已存在","Already exists"),
        "conflict":Ui.t("批内重名","Name conflict")
    })
    function start(selection){
        ids=selection;folder="";mode=0;subfolders=0;template.text="{index} - {title}";page=0;confirmation=false
        open();refresh()
    }
    function refresh(){
        if(running || !visible)return
        confirmation=false;dirty=true;page=0;delay.restart()
    }
    Timer {
        id:delay;interval:180
        onTriggered:{
            panel.dirty=false
            App.previewFiles(panel.ids,{mode:panel.mode,pattern:template.text,folder:panel.folder,folders:panel.subfolders})
        }
    }
    onClosed:{delay.stop();if(!running)App.dismissPlan()}
    FolderDialog {
        id:destination
        title:Ui.t("选择音频目标目录","Choose destination")
        onAccepted:{panel.folder=App.localPath(selectedFolder.toString());panel.refresh()}
    }
    ColumnLayout {
        anchors.fill:parent;anchors.margins:18;spacing:10
        ColumnLayout {
            Layout.fillWidth:true;spacing:9
            enabled:!panel.running && !panel.complete
            RowLayout {
                spacing:6
                Repeater {
                    model:panel.names
                    Btn {
                        required property string modelData
                        required property int index
                        text:modelData;glyph:["file-pen-line","copy","move"][index];active:index===panel.mode
                        onClicked:{
                            panel.mode=index
                            if(index && template.text==="{index} - {title}")template.text="{original}"
                            panel.refresh()
                        }
                    }
                }
                Item{Layout.fillWidth:true}
                Txt {text:Ui.t("已选文件","Selected files")+"   "+panel.ids.length;size:11;numeric:true;color:Ui.muted}
            }
            RowLayout {
                visible:panel.mode!==0;Layout.fillWidth:true
                Btn {glyph:"folder-open";text:Ui.t("目标目录","Destination");onClicked:destination.open()}
                Field {readOnly:true;Layout.fillWidth:true;text:panel.folder;placeholderText:Ui.t("请选择目录","Select a folder")}
                Choice {
                    Layout.preferredWidth:180
                    selectedIndex:panel.subfolders
                    model:Ui.en?["No subfolders","Album","Artist","Artist / Album"]:["不建子目录","专辑","艺术家","艺术家 / 专辑"]
                    onActivated:i=>{panel.subfolders=i;panel.refresh()}
                }
            }
            RowLayout {
                Layout.fillWidth:true;spacing:8
                Txt {text:Ui.t("文件名","Filename");color:Ui.muted}
                Field {id:template;Layout.fillWidth:true;maximumLength:190;mono:true;onTextEdited:panel.refresh()}
                Btn {
                    text:Ui.t("插入字段","Insert field");glyph:"plus"
                    onClicked:Ui.shell.popup(this,["original","title","artist","album","album_artist","year","track","genre","index"].map(key=>Ui.shell.act("{"+key+"}","",()=>{template.insert(template.cursorPosition,"{"+key+"}");panel.refresh()})))
                }
                Btn {glyph:"refresh-cw";flat:true;tip:Ui.t("重新预览","Refresh preview");onClicked:panel.refresh()}
            }
            Txt {
                Layout.fillWidth:true;color:Ui.muted;size:11;wrapMode:Text.Wrap;elide:Text.ElideNone
                text:Ui.t("保留扩展名，不覆盖同名文件。仅整理音频，外部歌词、封面和播放列表保持原位。","Extensions are preserved. Existing files are skipped. External lyrics, artwork and playlists stay in place.")
            }
        }
        Rectangle {
            Layout.fillWidth:true;Layout.fillHeight:true;color:Ui.base;radius:4;border.color:Ui.rim
            ColumnLayout {
                anchors.fill:parent;anchors.margins:1;spacing:0
                Rectangle {
                    Layout.fillWidth:true;implicitHeight:32;color:Ui.head
                    RowLayout {
                        anchors.fill:parent;anchors.leftMargin:12;anchors.rightMargin:15;spacing:12
                        Txt {Layout.preferredWidth:180;text:Ui.t("源文件","Original file");color:Ui.muted;size:11}
                        Txt {Layout.fillWidth:true;text:Ui.t("目标路径","Destination path");color:Ui.muted;size:11}
                        Txt {Layout.preferredWidth:107;text:Ui.t("状态","Status");color:Ui.muted;size:11}
                    }
                }
                ListView {
                    id:list
                    clip:true;Layout.fillWidth:true;Layout.fillHeight:true
                    model:{
                        let current=panel.plan
                        return panel.busy?[]:App.filePage(panel.page)
                    }
                    ScrollBar.vertical:ScrollBar{width:7}
                    delegate:Rectangle {
                        id:pathRow
                        required property int index
                        required property var modelData
                        height:40;width:list.width;color:hover.hovered?Ui.hover:index%2?Ui.panel:"transparent"
                        readonly property string issue:modelData.issue||""
                        RowLayout {
                            anchors.fill:parent;anchors.leftMargin:12;anchors.rightMargin:15;spacing:12
                            Txt {Layout.preferredWidth:180;text:pathRow.modelData.source.split("/").pop();size:12;elide:Text.ElideMiddle}
                            Txt {Layout.fillWidth:true;text:pathRow.modelData.target||"—";color:Ui.muted;size:12;elide:Text.ElideMiddle}
                            Txt {
                                Layout.preferredWidth:107;size:11
                                text:pathRow.modelData.done?Ui.t("已完成","Done"):pathRow.issue==="win"?"Windows "+pathRow.modelData.code:panel.reasons[pathRow.issue]||(panel.complete?Ui.t("已跳过","Skipped"):panel.names[panel.mode])
                                color:pathRow.modelData.done?Ui.green:pathRow.issue?Ui.amber:Ui.accent
                            }
                        }
                        HoverHandler{id:hover}
                        Tip {visible:hover.hovered;text:pathRow.modelData.source+"\n"+pathRow.modelData.target}
                    }
                    Txt {visible:panel.busy;anchors.centerIn:parent;text:Ui.t("生成预览…","Preparing preview…");color:Ui.muted}
                }
            }
        }
        RowLayout {
            Layout.fillWidth:true;spacing:6
            Txt {
                Layout.fillWidth:true;color:panel.plan.stale?Ui.amber:Ui.text;size:12
                text:panel.plan.stale?Ui.t("文件或播放状态已变更，请刷新预览。","Changes detected. Refresh the preview."):
                    panel.running?Ui.jobName("organize")+"  "+(App.job.progress||0)+"%":
                    panel.complete?Ui.t("已完成","Completed")+"  "+(panel.plan.done||0)+" / "+panel.plan.total:
                    panel.busy?"":Ui.t("可执行","Ready")+"  "+(panel.plan.ready||0)+"    ·    "+Ui.t("跳过","Skipped")+"  "+((panel.plan.total||0)-(panel.plan.ready||0))
            }
            Btn {glyph:"chevron-left";visible:panel.pages>1;flat:true;enabled:panel.page>0;onClicked:--panel.page}
            Txt {visible:panel.pages>1;text:(panel.page+1)+" / "+panel.pages;numeric:true}
            Btn {glyph:"chevron-right";visible:panel.pages>1;flat:true;enabled:panel.page+1<panel.pages;onClicked:++panel.page}
        }
        Line {Layout.fillWidth:true}
        RowLayout {
            Layout.fillWidth:true;spacing:8
            Txt {
                Layout.fillWidth:true;color:Ui.amber;size:12;wrapMode:Text.Wrap;elide:Text.ElideNone
                text:panel.confirmation && !panel.running && !panel.complete?Ui.t("确认后会修改磁盘上的文件。已完成的操作不会自动撤销。","This changes files on disk. Completed operations cannot be undone here."):
                    App.library.importing?Ui.t("正在更新媒体库","Library update in progress"):App.job.active && !panel.running?Ui.t("请等待当前任务完成","Wait for the current task to finish"):""
            }
            Btn {visible:panel.running;glyph:App.job.paused?"play":"pause";onClicked:App.pauseJob()}
            Btn {visible:panel.running;text:Ui.t("取消剩余","Cancel remaining");onClicked:App.cancelJob()}
            Btn {flat:true;text:Ui.t("关闭","Close");onClicked:panel.close()}
            Btn {
                visible:!panel.complete && !panel.running
                enabled:!panel.busy && !!panel.plan.ready && !App.library.importing && !App.job.active
                primary:true
                text:(panel.confirmation?Ui.t("确认","Confirm "):"")+panel.names[panel.mode]+"  ·  "+(panel.plan.ready||0)
                onClicked:{if(panel.confirmation)App.applyFiles(panel.plan.revision);else panel.confirmation=true}
            }
        }
    }
}
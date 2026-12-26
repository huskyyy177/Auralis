import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import Auralis

ColumnLayout {
    id:view
    required property var draft
    readonly property var lines:draft.segments||[]
    readonly property bool canSeek:!!draft.id && App.current.id===draft.id
    property string notice:""
    onDraftChanged:notice=""
    function edit(i) {
        let v=lines[i]
        editor.index=i
        editor.start=v.time
        editor.end=v.end
        body.text=v.text
        editor.open()
        body.forceActiveFocus()
    }
    signal applied()
    spacing:6
    Sheet {
        id:editor
        property int index:-1
        property real start:0
        property real end:0
        width:Math.min(610,view.width);height:252
        heading:Ui.t("编辑字幕","Edit caption");glyph:"pen-line"
        ColumnLayout {
            anchors.fill:parent;anchors.margins:19;spacing:12
            RowLayout {
                Txt {text:Ui.t("起点","Start");color:Ui.muted}
                Num {Layout.preferredWidth:127;minimum:0;maximum:editor.end-.01;value:editor.start;step:.01;decimals:3;suffix:"s";onEdited:n=>editor.start=n}
                Txt {text:Ui.t("终点","End");color:Ui.muted}
                Num {Layout.preferredWidth:127;minimum:editor.start+.01;value:editor.end;step:.01;decimals:3;suffix:"s";onEdited:n=>editor.end=n}
            }
            Field {id:body;Layout.fillWidth:true;maximumLength:4096;Layout.preferredHeight:40;canClear:true;fontSize:14}
            Item {Layout.fillHeight:true}
            RowLayout {
                Layout.fillWidth:true
                Btn {text:Ui.t("删除此行","Delete line");flat:true;danger:true;glyph:"trash-2";onClicked:{editor.close();Ai.editCaption(editor.index,"",0,0)}}
                Item {Layout.fillWidth:true}
                Btn {text:Ui.t("取消","Cancel");onClicked:editor.close()}
                Btn {text:Ui.t("保存修改","Save changes");primary:true;enabled:!!body.text.trim();onClicked:{body.forceActiveFocus();Ai.editCaption(editor.index,body.text,editor.start,editor.end);editor.close()}}
            }
        }
    }
    Sheet {
        id:apply
        width:Math.min(495,view.width);height:246
        heading:Ui.t("将草稿用作歌词","Use draft as lyrics");glyph:"file-text"
        ColumnLayout {
            anchors.fill:parent;anchors.margins:19;spacing:10
            Txt {Layout.fillWidth:true;text:view.draft.title||"";color:Ui.ink;size:15;strong:true}
            Txt {Layout.fillWidth:true;wrapMode:Text.Wrap;elide:Text.ElideNone;color:Ui.text
                text:Ui.t("核对后再应用。此操作会替换这首歌在曲库中手动绑定的歌词。音频和原歌词文件保持不变。","Review the draft first. This replaces the manual lyrics for this track in the library. Original audio and lyric files are preserved.")}
            Item {Layout.fillHeight:true}
            RowLayout {
                Item {Layout.fillWidth:true}
                Btn {text:Ui.t("取消","Cancel");onClicked:apply.close()}
                Btn {text:Ui.t("应用到歌曲","Apply to track");primary:true;onClicked:{
                    apply.close()
                    if(Ai.useCaptions()){view.notice=Ui.t("已应用","Applied");view.applied()}
                    else view.notice=Ui.t("未能保存歌词","Could not apply lyrics")
                }}
            }
        }
    }
    RowLayout {
        Layout.fillWidth:true;Layout.margins:6;spacing:8
        Txt {text:Ui.t("转录草稿","Draft")+"   ·   "+(view.draft.language||"").toUpperCase()+"   ·   "+view.lines.length;strong:true;color:Ui.ink;size:14}
        Txt {Layout.fillWidth:true;text:view.notice;color:Ui.accent}
        Choice {id:format;Layout.preferredWidth:92;model:["LRC","SRT","VTT","TXT"];selectedIndex:0}
        Btn {text:Ui.t("导出","Export");glyph:"download";onClicked:Ui.shell.saveAs("captions",format.currentText.toLowerCase(),{title:view.draft.title})}
        Btn {text:Ui.t("用作歌词","Use as lyrics");primary:true;glyph:"check";onClicked:apply.open()}
    }
    Line {Layout.fillWidth:true}
    ListView {
        id:list
        Layout.fillWidth:true;Layout.fillHeight:true;clip:true;spacing:3
        model:view.visible?view.lines:[]
        ScrollBar.vertical:ScrollBar {width:6}
        delegate:Rectangle {
            id:cue
            required property int index
            required property var modelData
            width:list.width-8;height:Math.max(48,caption.implicitHeight+20)
            color:hover.hovered?Ui.hover:view.canSeek && App.position>=modelData.time && App.position<modelData.end?Ui.tint:index%2?"transparent":Ui.panel
            HoverHandler {id:hover}
            TapHandler {onDoubleTapped:view.edit(cue.index)}
            RowLayout {
                anchors.fill:parent;anchors.leftMargin:10;anchors.rightMargin:10;spacing:11
                Btn {visible:view.canSeek;flat:true;glyph:"crosshair";tip:Ui.t("定位到这句","Seek to caption");onClicked:App.seek(cue.modelData.time)}
                Txt {text:Ui.time(cue.modelData.time,true)+"  –  "+Ui.time(cue.modelData.end,true);numeric:true;color:Ui.muted;size:12}
                Txt {id:caption;Layout.fillWidth:true;wrapMode:Text.Wrap;elide:Text.ElideNone;size:14;color:Ui.ink;text:cue.modelData.text}
                Btn {flat:true;glyph:"pencil";tip:Ui.t("编辑","Edit");onClicked:view.edit(cue.index)}
            }
        }
    }
}

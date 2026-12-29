import QtQuick
import QtQuick.Layouts
import QtQuick.Controls
import Auralis
Sheet {
    id:sheet
    objectName:"lyricEditor"
    width:Math.min(1050,Ui.shell.width-70)
    height:Math.min(724,Ui.shell.height-68)
    heading:Ui.t("歌词与时间轴","Lyrics & timing")+"    ·    "+title
    glyph:"file-pen-line"
    property string uid:""
    property string title:""
    property string original:""
    property int revision:0
    property var lines:[]
    property var drafts:({})
    readonly property bool same:uid===App.current.id && !App.compare.listening
    readonly property bool changed:body.text!==original
    readonly property int index:{
        if(!same || !visible)return -1
        let l=0,r=lines.length
        while(l<r){
            let i=(l+r)>>1
            if(lines[i].time<=App.position)l=i+1
            else r=i
        }
        let row=lines[l-1]
        return row && row.time>=0 && (!row.end || row.end>App.position)?l-1:-1
    }
    function edit() {
        if(App.current.type!=="file" || App.compare.listening)return
        uid=App.current.id;title=Ui.title(App.current)
        revision=App.current.lyricRev||0
        original=App.lyricDraft()
        body.text=drafts[uid]?.revision===revision?drafts[uid].text:original
        lines=App.parseDraft(body.text)
        body.cursorPosition=0
        open()
        Qt.callLater(()=>{body.forceActiveFocus();if(index>=0)preview.positionViewAtIndex(index,ListView.Center)})
    }
    function timeTag(seconds) {
        const ms=Math.max(0,Math.round(seconds*1000))
        return String(Math.floor(ms/60000)).padStart(2,"0")+":"+String(Math.floor(ms/1000)%60).padStart(2,"0")+"."+String(ms%1000).padStart(3,"0")
    }
    function stamp(word=false) {
        if(!same || !body.text.length)return
        const at=App.position,pos=body.cursorPosition,str=body.text
        if(word) {
            const tag="<"+timeTag(at)+">"
            body.insert(pos,tag)
            body.cursorPosition=pos+tag.length
        } else {
            const start=pos>0?str.lastIndexOf("\n",pos-1)+1:0
            let end=str.indexOf("\n",pos)
            if(end<0)end=str.length
            const line=str.slice(start,end)
            const mark=line.match(/^\s*\[(\d+):(\d+(?:[.:]\d+)?)\]/)
            let value=line
            if(mark) {
                const delta=at-(Number(mark[1])*60+Number(mark[2].replace(":",".")))
                value=line.slice(mark[0].length).replace(/<(\d+):(\d+(?:[.:]\d+)?)>/g,
                    (_,min,sec)=>"<"+timeTag(Number(min)*60+Number(sec.replace(":","."))+delta)+">")
            }
            const updated="["+timeTag(at)+"]"+value
            if(!App.replaceLyricsText(body.textDocument,start,end,updated))return
            body.cursorPosition=Math.min(body.length,start+updated.length+1)
        }
        body.forceActiveFocus()
    }
    function apply() {
        if(App.saveDraft(uid,body.text,revision)){
            original=body.text
            delete drafts[uid]
            close()
        }
    }
    onClosed:{
        if(changed) {
            const keys=Object.keys(drafts)
            if(keys.length>=12 && !(uid in drafts))delete drafts[keys[0]]
            drafts[uid]={revision:revision,text:body.text}
        } else delete drafts[uid]
    }
    onIndexChanged:if(visible && index>=0 && !preview.moving)preview.positionViewAtIndex(index,ListView.Contain)
    Timer {id:parseDelay;interval:160;onTriggered:if(sheet.opened)sheet.lines=App.parseDraft(body.text)}
    ColumnLayout {
        anchors.fill:parent;anchors.margins:17;spacing:10
        RowLayout {
            Layout.fillWidth:true;spacing:6
            Btn {glyph:"rewind";flat:true;tip:Ui.t("后退 3 秒","Back 3 seconds");enabled:sheet.same;onClicked:App.seek(Math.max(0,App.position-3))}
            Btn {glyph:App.status===1?"pause":"play";filled:true;primary:true;enabled:sheet.same;tip:"Ctrl+Space";onClicked:App.toggle()}
            Txt {text:sheet.timeTag(sheet.same?App.position:0);size:14;numeric:true;color:Ui.accent;Layout.preferredWidth:114}
            Btn {glyph:"timer";text:Ui.t("标记本行","Time line");tip:"Ctrl+Enter";enabled:sheet.same && body.length>0;onClicked:sheet.stamp()}
            Btn {glyph:"text-cursor";text:Ui.t("逐词标记","Time word");tip:"Ctrl+Shift+Enter";enabled:sheet.same && body.length>0;onClicked:sheet.stamp(true)}
            Item {Layout.fillWidth:true}
            Btn {glyph:"undo-2";flat:true;enabled:body.canUndo;onClicked:body.undo();tip:Ui.t("撤销","Undo")}
            Btn {glyph:"rotate-cw";flat:true;enabled:body.canRedo;onClicked:body.redo();tip:Ui.t("重做","Redo")}
            Btn {glyph:"rotate-ccw";flat:true;enabled:sheet.changed;onClicked:{App.replaceLyricsText(body.textDocument,0,body.length,sheet.original);body.cursorPosition=0} tip:Ui.t("恢复本次打开时的歌词","Revert to saved lyrics")}
        }
        Txt {text:sheet.same?Ui.t("每行一句，Ctrl+Enter 标记当前时间并移到下一行。Ctrl+Shift+Enter 在光标处插入词时间。译文与原文使用相同时间。","One line per cue. Ctrl+Enter stamps a line and advances. Ctrl+Shift+Enter stamps a word. Give translations the same timestamp."):Ui.t("已切换歌曲。草稿仍属于打开编辑器时的歌曲。","Track changed. This draft still belongs to the original song.");Layout.fillWidth:true;wrapMode:Text.Wrap;color:sheet.same?Ui.muted:Ui.amber;size:11}
        RowLayout {
            Layout.fillWidth:true;Layout.fillHeight:true;spacing:12
            Rectangle {
                Layout.fillWidth:true;Layout.fillHeight:true;Layout.preferredWidth:1;color:Ui.base;radius:7;border.color:body.activeFocus?Ui.accent:Ui.rim
                ScrollView {
                    anchors.fill:parent;anchors.margins:6;clip:true
                    ScrollBar.horizontal.policy:ScrollBar.AlwaysOff
                    contentWidth:availableWidth
                    TextArea {
                        id:body;objectName:"draftText"
                        color:Ui.ink;font.family:Ui.mono;font.pixelSize:Ui.px(14)
                        selectionColor:Ui.accent;selectedTextColor:Ui.onAccent
                        textFormat:TextEdit.PlainText
                        padding:8;wrapMode:TextEdit.Wrap;selectByMouse:true
                        placeholderText:Ui.t("粘贴歌词或 LRC…","Paste lyrics or LRC…");placeholderTextColor:Ui.dim
                        background:null
                        onTextChanged:parseDelay.restart()
                        Keys.onPressed:e=>{
                            if(!(e.modifiers&Qt.ControlModifier))return
                            if(e.key===Qt.Key_Enter || e.key===Qt.Key_Return){e.accepted=true;sheet.stamp(!!(e.modifiers&Qt.ShiftModifier))}
                            else if(e.key===Qt.Key_Space && sheet.same){e.accepted=true;App.toggle()}
                            else if(e.key===Qt.Key_S && sheet.changed){e.accepted=true;sheet.apply()}
                        }
                    }
                }
            }
            ColumnLayout {
                Layout.fillHeight:true;Layout.fillWidth:true;Layout.preferredWidth:1
                Section {text:Ui.t("预览","Preview");hint:sheet.lines.length+Ui.t(" 行"," lines");Layout.fillWidth:true}
                ListView {
                    id:preview;Layout.fillHeight:true;Layout.fillWidth:true;model:sheet.lines;clip:true;spacing:3
                    boundsBehavior:Flickable.StopAtBounds
                    ScrollBar.vertical:ScrollBar {}
                    delegate:Rectangle {
                        id:cue;required property int index;required property var modelData
                        width:preview.width-10;height:content.implicitHeight+18;radius:5
                        color:index===sheet.index?Ui.tint:over.hovered?Ui.ctrl:"transparent"
                        HoverHandler {id:over;cursorShape:Qt.PointingHandCursor}
                        TapHandler {onTapped:if(sheet.same && cue.modelData.time>=0)App.seek(cue.modelData.time)}
                        RowLayout {
                            id:content;anchors.left:parent.left;anchors.right:parent.right;anchors.margins:9;anchors.verticalCenter:parent.verticalCenter;spacing:8
                            Txt {text:cue.modelData.time<0?"—":sheet.timeTag(cue.modelData.time);color:Ui.muted;numeric:true;size:10;Layout.preferredWidth:76}
                            ColumnLayout {
                                Layout.fillWidth:true;spacing:4
                                Txt {text:cue.modelData.text||"";textFormat:Text.PlainText;Layout.fillWidth:true;wrapMode:Text.Wrap;elide:Text.ElideNone;strong:true;color:cue.index===sheet.index?Ui.accent:Ui.ink;size:14}
                                Txt {visible:!!text;text:cue.modelData.translation||"";textFormat:Text.PlainText;Layout.fillWidth:true;wrapMode:Text.Wrap;elide:Text.ElideNone;size:12;color:Ui.muted}
                            }
                        }
                    }
                    Txt {visible:!sheet.lines.length;width:parent.width-12;anchors.centerIn:parent;wrapMode:Text.Wrap;horizontalAlignment:Text.AlignHCenter;color:Ui.muted;text:body.length?Ui.t("无可用歌词，检查格式或 2 MB 限制。","Check cue format and 2 MB limit."):Ui.t("点击带时间的歌词可跳转。","Tap a timed line to seek.")}
                }
            }
        }
        RowLayout {
            Layout.fillWidth:true
            Txt {text:Ui.t("保存到媒体库，原文件保持不变。关闭后在本次运行中保留草稿。","Saved in the library. Source files stay intact. Drafts are held for this session.");Layout.fillWidth:true;size:11;wrapMode:Text.Wrap;color:Ui.muted}
            Btn {text:Ui.t("导出 LRC","Export LRC");glyph:"download";enabled:!!sheet.lines.length;onClicked:Ui.shell.saveAs("lyricDraft","lrc",{title:sheet.title,body:body.text})}
            Btn {text:Ui.t("保存歌词","Save lyrics");primary:true;glyph:"save";enabled:!!sheet.lines.length && sheet.changed && !App.compare.round;onClicked:sheet.apply()}
        }
    }
}

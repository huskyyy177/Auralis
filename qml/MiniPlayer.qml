import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import Auralis

Window {
    id:mini
    objectName:"miniPlayer"
    title:Ui.title(App.current)+" · "+Qt.application.name
    flags:Qt.Window|Qt.FramelessWindowHint|(App.prefs.miniTop?Qt.WindowStaysOnTopHint:0)|
        (locked?Qt.WindowTransparentForInput|Qt.WindowDoesNotAcceptFocus:0)
    transientParent:null
    visible:false
    color:"transparent"
    property bool captions:false
    property bool locked:false
    property bool tracking:false
    readonly property string frameKey:captions?"captionsFrame":"miniFrame"
    readonly property color foreground:Ui.contrast?Ui.accent:[Ui.light?"#8ce9ff":Ui.accent,"#ffffff","#ffd390","#ff9fbb","#a8f4bc"][App.prefs.captionColor]
    readonly property color shade:Ui.contrast?Ui.bg:"#0c111a"
    readonly property real shadeOpacity:Ui.contrast?1:[0,.54,.79,.96][App.prefs.captionShade]
    readonly property bool floating:captions && (locked || !hover.hovered)
    minimumWidth:captions?440:373;maximumWidth:captions?1750:800
    minimumHeight:captions?Math.round(104+Ui.px(App.prefs.captionSize)*1.44):128;maximumHeight:minimumHeight
    width:438;height:minimumHeight
    readonly property string line:Ui.currentLyric.text||Ui.title(App.current)
    readonly property string second:Ui.currentLyric.translation && App.prefs.lyricTranslation?Ui.currentLyric.translation:
        Ui.lyricIndex>=0?(App.lyrics[Ui.lyricIndex+1]?.text||""):(App.current.artist||App.current.album||"")
    function remember() {
        if(!tracking || !screen || width<minimumWidth)return
        saveDelay.stop()
        App.setting(frameKey,JSON.stringify({name:screen.name,x:x,y:y,w:width}))
    }
    function display(asLyrics=false) {
        if(tracking)remember()
        tracking=false;saveDelay.stop()
        locked=false
        captions=asLyrics
        let box={}
        try {box=JSON.parse(App.prefs[frameKey]||"{}")||{}}catch(error){}
        const s=Qt.application.screens.find(item=>item.name===box.name)||Ui.shell.screen
        const area={x:s.virtualX,y:s.virtualY,width:Math.min(s.width,s.desktopAvailableWidth),height:Math.min(s.height,s.desktopAvailableHeight)}
        const ok=s.name===box.name && Number.isFinite(box.x) && Number.isFinite(box.y)
        screen=s
        width=Ui.clamp(Number.isFinite(box.w)?box.w:(captions?860:438),minimumWidth,Math.min(maximumWidth,area.width-22))
        height=minimumHeight
        x=ok?Math.round(Ui.clamp(box.x,area.x,area.x+area.width-width)):area.x+Math.round((area.width-width)/2)
        y=ok?Math.round(Ui.clamp(box.y,area.y,area.y+area.height-height)):area.y+area.height-height-36
        show();raise()
        tracking=true
    }
    function flip(){display(!captions)}
    function schedule(){if(tracking && visible)saveDelay.restart()}
    onXChanged:schedule()
    onYChanged:schedule()
    onWidthChanged:schedule()
    onVisibleChanged:if(!visible && tracking){remember();tracking=false}
    Timer {id:saveDelay;interval:300;onTriggered:mini.remember()}
    function lockPosition(){
        remember()
        locked=true
        Qt.callLater(()=>{show();tracking=true})
    }
    Shortcut {sequence:"Ctrl+Shift+L";onActivated:mini.display(true)}
    Shortcut {sequence:"Ctrl+Shift+M";onActivated:mini.display(false)}
    function expandPage() {hide();Ui.shell.openListening()}
    Shortcut {sequence:"Space";onActivated:App.toggle()}
    Shortcut {sequence:"Escape";onActivated:mini.hide()}
    Shortcut {sequence:"Ctrl+Left";onActivated:App.next(-1)}
    Shortcut {sequence:"Ctrl+Right";onActivated:App.next(1)}
    Rectangle {
        id:surface
        anchors.fill:parent;radius:15
        color:mini.floating?Ui.alpha(mini.shade,mini.shadeOpacity):Ui.alpha(Ui.bg,.98)
        border.color:mini.floating?"transparent":Ui.alpha(Ui.ink,.24)
        Behavior on color {ColorAnimation{duration:170}}
        HoverHandler {id:hover}
        MouseArea {
            anchors.fill:parent;cursorShape:Qt.SizeAllCursor
            onPressed:mini.startSystemMove()
            onDoubleClicked:mini.expandPage()
        }
        component BarButton:Btn {flat:true;implicitWidth:27;implicitHeight:27;corner:13;iconSize:15}
        RowLayout {
            anchors.top:parent.top;anchors.topMargin:7;anchors.left:parent.left;anchors.leftMargin:14;anchors.right:parent.right;anchors.rightMargin:10;spacing:2
            opacity:mini.floating?0:1
            enabled:opacity>.1
            Behavior on opacity {NumberAnimation{duration:130}}
            Icon {name:"grip-horizontal";side:16;ink:Ui.muted}
            Txt {text:mini.captions?Ui.title(App.current):Qt.application.name;Layout.leftMargin:5;Layout.fillWidth:true;size:11;color:Ui.muted}
            BarButton {visible:mini.captions;glyph:"skip-back";filled:true;tip:Ui.t("上一首","Previous");onClicked:App.next(-1)}
            BarButton {visible:mini.captions;glyph:App.status===1?"pause":"play";filled:true;tip:Ui.t("播放 / 暂停","Play / pause");onClicked:App.toggle()}
            BarButton {visible:mini.captions;glyph:"skip-forward";filled:true;tip:Ui.t("下一首","Next");onClicked:App.next(1)}
            BarButton {visible:mini.captions;glyph:"minus";tip:Ui.t("缩小歌词","Smaller lyrics");enabled:App.prefs.captionSize>18;onClicked:App.setting("captionSize",App.prefs.captionSize-2)}
            BarButton {visible:mini.captions;glyph:"plus";tip:Ui.t("放大歌词","Larger lyrics");enabled:App.prefs.captionSize<46;onClicked:App.setting("captionSize",App.prefs.captionSize+2)}
            BarButton {visible:mini.captions;glyph:"palette";ink:mini.foreground;enabled:!Ui.contrast;tip:Ui.t("切换歌词颜色","Cycle lyric color");onClicked:App.setting("captionColor",(App.prefs.captionColor+1)%5)}
            BarButton {visible:mini.captions;glyph:"contrast";enabled:!Ui.contrast;tip:Ui.t("切换背景透明度","Cycle background opacity")+"  "+Math.round(mini.shadeOpacity*100)+"%";onClicked:App.setting("captionShade",(App.prefs.captionShade+1)%4)}
            BarButton {visible:mini.captions;glyph:"lock";tip:Ui.t("锁定并允许鼠标穿透 · 在主窗口按 Ctrl+Shift+L 解锁","Lock and pass clicks through · Ctrl+Shift+L in main window unlocks");onClicked:mini.lockPosition()}
            BarButton {glyph:"pin";active:App.prefs.miniTop;tip:Ui.t("置顶","Always on top");onClicked:{App.setting("miniTop",!active);Qt.callLater(()=>{mini.show();mini.tracking=true})}}
            BarButton {glyph:mini.captions?"panels-top-left":"align-justify";tip:mini.captions?Ui.t("迷你播放器","Mini player"):Ui.t("桌面歌词","Desktop lyrics");onClicked:mini.flip()}
            BarButton {glyph:"expand";tip:Ui.t("展开播放页","Open player");onClicked:mini.expandPage()}
            BarButton {glyph:"x";tip:Ui.t("关闭","Close");onClicked:mini.hide()}
        }
        Column {
            anchors.left:parent.left;anchors.right:parent.right;anchors.margins:19
            anchors.verticalCenter:parent.verticalCenter;anchors.verticalCenterOffset:6
            visible:mini.captions;spacing:5
            id:captionsArea
            readonly property int target:Math.round(Ui.px(App.prefs.captionSize))
            readonly property real fit:target*Math.min(1,(width-12)/Math.max(1,measured.advanceWidth))
            readonly property bool karaoke:!!Ui.currentLyric.words?.length && fit>=16 && !mini.line.includes("\n")
            TextMetrics {
                id:measured;text:mini.captions?mini.line:""
                font:Qt.font({family:Ui.font,pixelSize:captionsArea.target,weight:Font.DemiBold})
            }
            LyricText {
                width:parent.width;visible:parent.karaoke
                cue:visible?Ui.currentLyric:({})
                font:Qt.font({family:Ui.font,pixelSize:Math.max(16,Math.floor(captionsArea.fit)),weight:Font.DemiBold})
                centered:true
                seconds:visible?App.position+(App.current.lyricOffset||0):-1
                ink:Ui.contrast?Ui.ink:"#eff6fb";sung:mini.foreground;outline:mini.shade
                Accessible.name:mini.line
            }
            Txt {
                width:parent.width;text:mini.line.replace(/\n/g,"  ");size:App.prefs.captionSize;strong:true;visible:!parent.karaoke
                color:mini.foreground;horizontalAlignment:Text.AlignHCenter;fontSizeMode:Text.HorizontalFit;minimumPixelSize:16
                style:Text.Outline;styleColor:mini.shade;maximumLineCount:1
            }
            Txt {
                width:parent.width;text:mini.second.replace(/\n/g,"  ");size:Math.max(14,Math.round(App.prefs.captionSize*.56));horizontalAlignment:Text.AlignHCenter;fontSizeMode:Text.HorizontalFit;minimumPixelSize:13
                color:Ui.contrast?Ui.ink:"#f2f6fc";style:Text.Outline;styleColor:mini.shade;maximumLineCount:1
            }
        }
        RowLayout {
            anchors.fill:parent;anchors.topMargin:36;anchors.bottomMargin:30;anchors.leftMargin:16;anchors.rightMargin:15;spacing:7
            visible:!mini.captions
            Turntable {
                Layout.preferredHeight:54;Layout.preferredWidth:54;compact:true
                MouseArea {anchors.fill:parent;cursorShape:Qt.PointingHandCursor;onClicked:mini.expandPage()}
            }
            ColumnLayout {
                Layout.fillWidth:true;spacing:4
                Txt {Layout.fillWidth:true;text:Ui.title(App.current);size:14;strong:true;color:Ui.ink}
                Txt {Layout.fillWidth:true;text:Ui.currentLyric.text||App.current.artist||Ui.format(App.current);color:Ui.lyricIndex>=0?Ui.accent:Ui.muted;maximumLineCount:1}
            }
            BarButton {visible:mini.width>416 && App.current.type==="file";glyph:"heart";filled:!!App.current.liked;ink:filled?Ui.red:Ui.text;tip:Ui.t("喜欢","Like");onClicked:App.library.like(App.current.id,!filled)}
            BarButton {glyph:"skip-back";filled:true;tip:Ui.t("上一首","Previous");onClicked:App.next(-1)}
            BarButton {glyph:App.status===1?"pause":"play";primary:true;implicitWidth:35;implicitHeight:35;corner:18;filled:true;iconSize:18;tip:Ui.t("播放 / 暂停","Play / pause");onClicked:App.toggle()}
            BarButton {glyph:"skip-forward";filled:true;tip:Ui.t("下一首","Next");onClicked:App.next(1)}
        }
        SongProgress {
            visible:!mini.floating;compact:true
            anchors.left:parent.left;anchors.right:parent.right;anchors.bottom:parent.bottom;anchors.margins:17;anchors.bottomMargin:9
        }
        MouseArea {
            anchors.right:parent.right;width:7;height:parent.height-24;anchors.verticalCenter:parent.verticalCenter
            cursorShape:Qt.SizeHorCursor;onPressed:mini.startSystemResize(Qt.RightEdge)
        }
    }
}

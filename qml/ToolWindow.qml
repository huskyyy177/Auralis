import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import Auralis

ApplicationWindow {
    id:tool
    required property int page
    objectName:"tool"+page
    title:Ui.pages[page]+"    ·    "+Qt.application.name
    flags:Qt.Window
    transientParent:null
    minimumWidth:Math.min(980,Screen.desktopAvailableWidth)
    minimumHeight:Math.min(646,Screen.desktopAvailableHeight-40)
    width:1240;height:790
    color:Ui.bg
    font.family:Ui.font
    font.pixelSize:Ui.px(12)
    palette.window:Ui.panel
    palette.windowText:Ui.text
    palette.text:Ui.text
    palette.base:Ui.base
    palette.button:Ui.ctrl
    palette.buttonText:Ui.text
    palette.highlight:Ui.accent
    palette.highlightedText:Ui.onAccent
    palette.mid:Ui.rim
    property bool ready:false
    property bool rightOpen:true
    property bool controlsFocus:activeFocusItem && (activeFocusItem instanceof TextInput || activeFocusItem instanceof TextEdit)
    property bool popupActive:dialogs.opened || settings.visible || actions.opened
    signal syncLayout()
    function popup(anchor,items){actions.show(anchor,items)}
    function openDialog(kind,args){dialogs.show(kind,args||{})}
    function openSettings(i=0){settings.section=i;settings.open()}
    function saveLayout(extra) {
        if(!ready || !visible)return
        const data=Ui.copy(App.layouts[String(page)]||{})
        data.rightOpen=rightOpen
        if(rightOpen && rail.width>=215)data.right=Math.round(rail.width)
        if(visibility===Window.Windowed)Object.assign(data,{width:width,height:height,x:x,y:y,screen:screen.name})
        if(extra)Object.assign(data,extra)
        App.setLayout(page,data)
    }
    function restoreLayout() {
        ready=false
        const saved=App.layouts[String(page)]||{}
        const shell=Ui.shell
        let target=shell.screen
        if(saved.screen)for(let s of Qt.application.screens)if(s.name===saved.screen){target=s;break}
        if(visibility!==Window.Maximized) {
            screen=target
            width=Ui.clamp(saved.width||1260,minimumWidth,Math.max(minimumWidth,target.width-26))
            height=Ui.clamp(saved.height||800,minimumHeight,Math.max(minimumHeight,target.height-94))
            const offset=(page-6)*23
            const left=isFinite(saved.x)?saved.x:shell.x+(shell.width-width)/2+offset
            const top=isFinite(saved.y)?saved.y:shell.y+(shell.height-height)/2+offset
            x=Math.round(Ui.clamp(left,target.virtualX+6,target.virtualX+target.width-width-8))
            y=Math.round(Ui.clamp(top,target.virtualY+36,target.virtualY+target.height-height-52))
        }
        rightOpen=saved.rightOpen!==false
        rail.SplitView.preferredWidth=Ui.clamp(saved.right || (width<1100?229:264),215,410)
        syncLayout()
        ready=true
    }
    function resetLayout(){App.setLayout(page,{});restoreLayout()}
    function toggleRail(){rightOpen=!rightOpen;saveLayout()}
    function showPair(){if(page===5 && bodyLoader.item)bodyLoader.item.batch=false}
    function compareVersions(ids){if(page===5 && bodyLoader.item)bodyLoader.item.openBenchmark(ids)}
    /*@full*/
    function showPanel(name) {
        const panel=bodyLoader.item
        if(!panel)return
        if(page===5 && name==="benchmark"){panel.openBenchmark([]);return}
        if(page===5)panel.batch=false
        if(page===5)panel.mode=["wave","spectrum","heat","null","drift","phase","groupDelay","residual","coherence","masking","gain","peaq","timeline","thirdOctaves","clockIntervals","maskTimeline"].indexOf(name)
        if(page===6) {
            panel.studying=name==="nodes"
            panel.profiling=name==="performance"
            panel.automating=name==="envelopes"
            if(!panel.studying && !panel.profiling && !panel.automating)panel.selectModule(name)
        }
        if(page===7)panel.showPanel(name)
    }
    /*@end*/
    function track(){if(visible && ready)geometryDelay.restart()}
    onXChanged:track()
    onYChanged:track()
    onWidthChanged:track()
    onHeightChanged:track()
    Timer {id:geometryDelay;interval:400;onTriggered:tool.saveLayout()}
    onClosing:{
        saveLayout()
        ready=false
        if(page===5)App.leaveCompare()
        if(page===7 && App.job.type==="sweep")App.cancelJob()
        if(Ui.shell)Ui.shell.tools=Ui.shell.tools.filter(w=>w!==tool)
        destroy()
    }
    Connections {
        target:App
        function onMessage(text){if(tool.active){notice.text=text;notice.open()}}
        function onProjectLoaded(){tool.restoreLayout()}
    }
    Notice {id:notice}
    SettingsPane {id:settings;host:tool}
    PopupList {id:actions;parent:Overlay.overlay}
    Dialogs {id:dialogs}
    ColumnLayout {
        anchors.fill:parent;spacing:0
        Rectangle {
            color:Ui.panel;Layout.fillWidth:true;Layout.preferredHeight:52
            RowLayout {
                anchors.fill:parent;anchors.leftMargin:15;anchors.rightMargin:9;spacing:6
                Icon {name:Ui.pageIcons[tool.page];side:19;ink:Ui.accent}
                Txt {text:Ui.pages[tool.page];strong:true;size:16;color:Ui.ink;Layout.rightMargin:9}
                Line {vertical:true;Layout.rightMargin:5}
                Btn {glyph:"folder-open";flat:true;tip:Ui.t("打开音频","Open audio")+"  Ctrl+O";enabled:!App.compare.round;onClicked:Ui.shell.openFiles()}
                Txt {Layout.fillWidth:true;strong:true;color:Ui.ink;text:Ui.title(App.current)}
                Btn {glyph:App.status===1?"pause":"play";primary:true;filled:true;implicitWidth:32;corner:16;tip:Ui.t("播放 / 暂停","Play / pause")+"  Space";onClicked:App.toggle()}
                Btn {glyph:"square";flat:true;tip:Ui.t("停止","Stop");iconSize:14;onClicked:App.stop()}
                Txt {numeric:true;text:Ui.time(App.position);size:12}
                Slide {
                    visible:!Ui.live(App.current);Layout.preferredWidth:tool.width<1120?83:156
                    from:0;to:Math.max(.01,App.duration);value:App.position
                    live:false;enabled:App.duration>0
                    id:scrub
                    onPressedChanged:if(!pressed)App.seek(valueAt(position))
                    Tip {visible:scrub.pressed;text:Ui.time(scrub.valueAt(scrub.position),true)}
                }
                Txt {visible:!Ui.live(App.current);numeric:true;text:Ui.time(App.duration);color:Ui.muted;size:12}
                Line {vertical:true;Layout.leftMargin:5;Layout.rightMargin:2}
                Btn {glyph:App.prefs.mute || !Ui.dsdActive && App.prefs.volume<=-80?"volume-x":"volume-2";flat:true;ink:App.prefs.mute?Ui.amber:Ui.text;tip:Ui.t("静音","Mute");onClicked:App.setting("mute",!App.prefs.mute)}
                Slide {visible:!Ui.dsdActive;Layout.preferredWidth:81;from:-80;to:0;stepSize:.5;value:App.prefs.volume;onMoved:App.setting("volume",value);tint:App.prefs.mute?Ui.dim:Ui.accent}
                Txt {visible:Ui.dsdActive;text:Ui.dsdOutput+" · DAC";color:Ui.amber}
                Txt {visible:!Ui.dsdActive;Layout.preferredWidth:62;numeric:true;size:11;text:(App.prefs.mute || App.prefs.volume<=-80?"−∞":Ui.db(App.prefs.volume))+" dB"}
                Line {vertical:true;Layout.leftMargin:3;Layout.rightMargin:3}
                Btn {glyph:"panel-right";active:tool.rightOpen;flat:true;tip:Ui.t("属性栏","Inspector")+"  Ctrl+2";onClicked:tool.toggleRail()}
                Btn {glyph:"settings";flat:true;tip:Ui.t("设置","Settings");onClicked:tool.openSettings()}
            }
        }
        Line {Layout.fillWidth:true}
        SplitView {
            id:split;Layout.fillWidth:true;Layout.fillHeight:true;Layout.margins:8
            onResizingChanged:if(!resizing)tool.saveLayout()
            handle:Rectangle {
                implicitWidth:7;color:SplitHandle.pressed?Ui.tint:Ui.bg
                Rectangle {width:2;height:36;radius:1;anchors.centerIn:parent;color:parent.SplitHandle.hovered?Ui.accent:Ui.rim}
            }
            Loader {
                id:bodyLoader;objectName:"toolBody";SplitView.fillWidth:true;SplitView.minimumWidth:510;clip:true
                source:["ComparePane","DspPane","ToolsPane"][tool.page-5]+".qml"
            }
            Inspector {
                id:rail;page:tool.page;visible:tool.rightOpen
                SplitView.minimumWidth:215;SplitView.maximumWidth:Math.min(410,tool.width*.33)
                SplitView.preferredWidth:264
            }
        }
        Rectangle {
            visible:!!App.job.active;Layout.fillWidth:true;Layout.preferredHeight:29;color:Ui.panel
            Rectangle {anchors.bottom:parent.bottom;height:2;width:parent.width*(App.job.progress||0)/100;color:Ui.accent}
            RowLayout {
                anchors.fill:parent;anchors.leftMargin:12;anchors.rightMargin:10
                Txt {text:Ui.jobName(App.job.type)+"    "+(App.job.progress||0)+" %";Layout.fillWidth:true;size:11;color:Ui.text}
                Btn {glyph:"x";iconSize:13;implicitHeight:23;flat:true;tip:Ui.t("取消任务","Cancel job");onClicked:App.cancelJob()}
            }
        }
    }
    DropArea {
        anchors.fill:parent;enabled:!App.compare.round
        onDropped:e=>{if(e.hasUrls){App.openUrls(e.urls,tool.page===5?(e.x<width/2?5:6):4);e.acceptProposedAction()}}
        Rectangle {
            anchors.fill:parent;anchors.margins:9;visible:parent.containsDrag;color:Ui.alpha(Ui.bg,.86);border.color:Ui.accent;border.width:2;radius:5
            Txt {anchors.centerIn:parent;text:tool.page===5?(parent.parent.drag.x<parent.width/2?"A":"B"):Ui.t("打开音频","Open audio");size:32;strong:true;color:Ui.accent}
        }
    }
    Shortcut {sequences:["Space","Media Toggle Play Pause"];enabled:!tool.controlsFocus && !tool.popupActive;onActivated:App.toggle()}
    Shortcut {sequences:["S","Media Stop"];enabled:!tool.controlsFocus && !tool.popupActive;onActivated:App.stop()}
    Shortcut {sequence:"Ctrl+O";enabled:!tool.popupActive && !App.compare.round;onActivated:Ui.shell.openFiles()}
    Shortcut {sequence:"Ctrl+E";enabled:!tool.popupActive;onActivated:tool.openDialog("render")}
    Shortcut {sequence:"Ctrl+B";enabled:!tool.popupActive;onActivated:App.changeDsp("bypass",!App.dsp.bypass)}
    Shortcut {sequence:"Ctrl+,";enabled:!tool.popupActive;onActivated:tool.openSettings()}
    Shortcut {sequence:"Ctrl+2";enabled:!tool.popupActive;onActivated:tool.toggleRail()}
    Shortcut {sequence:"F1";enabled:!tool.popupActive;onActivated:Ui.shell.openHandbook()}
    Instantiator {
        model:8
        delegate:Shortcut {required property int index;sequence:"Alt+"+(index+1);enabled:!tool.popupActive;onActivated:Ui.shell.gotoPage(index)}
    }
}

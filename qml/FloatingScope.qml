import QtQuick
import QtQuick.Controls
import Auralis
Window {
    id:popup
    property string kind:"spectrum"
    property bool prepared:false
    property var lastGeometry:({})
    width:760;height:450;minimumWidth:295;minimumHeight:215;color:Ui.bg
    title:Qt.application.name+"   ·   "+(Ui.instrumentNames[Ui.instruments.indexOf(kind)]||"")
    flags:Qt.Window
    transientParent:null
    function positionWindow(p) {
        const shell=Ui.shell
        let target=shell.screen
        if(p)for(let screen of Qt.application.screens) {
            if(screen.name===p.screen){target=screen;break}
        }
        screen=target
        width=Ui.clamp(Number(p?.width)||760,295,Math.max(295,target.width-35))
        height=Ui.clamp(Number(p?.height)||450,215,Math.max(215,target.height-96))
        let offset=shell.floating.length*23
        let left=p && isFinite(p.x)?p.x:shell.x+(shell.width-width)/2+offset
        let top=p && isFinite(p.y)?p.y:shell.y+(shell.height-height)/2+offset
        x=Math.round(Ui.clamp(left,target.virtualX+6,target.virtualX+target.width-width-8))
        y=Math.round(Ui.clamp(top,target.virtualY+36,target.virtualY+target.height-height-52))
        prepared=true
        track()
    }
    function placement(){return Object.assign({},lastGeometry,{kind:kind})}
    function track() {
        if(!prepared||!Ui.shell||visibility===Window.Minimized || visibility===Window.FullScreen || visibility===Window.Maximized)return
        lastGeometry={x:x,y:y,width:width,height:height,screen:screen.name}
        Ui.shell.scheduleWindows()
    }
    onXChanged:track()
    onYChanged:track()
    onWidthChanged:track()
    onHeightChanged:track()
    onKindChanged:track()
    Instrument {
        anchors.fill:parent;kind:popup.kind;detached:true
        globalFreeze:Ui.shell?Ui.shell.frozen:false
        maximized:popup.visibility===Window.FullScreen
        onChooseKind:name=>popup.kind=name
        onExpand:if(maximized)popup.showNormal();else popup.showFullScreen()
        onDockAction:side=>Ui.shell.dockWindow(popup)
    }
    Shortcut {sequence:"Escape";enabled:popup.visibility===Window.FullScreen;onActivated:popup.showNormal()}
    Shortcut {sequence:"F11";onActivated:if(popup.visibility===Window.FullScreen)popup.showNormal();else popup.showFullScreen()}
    onClosing: {
        prepared=false
        if(Ui.shell) {
            Ui.shell.floating=Ui.shell.floating.filter(t=>t!==popup)
            Ui.shell.scheduleWindows()
        }
        destroy()
    }
}

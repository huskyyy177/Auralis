import QtQuick
import QtQuick.Controls
import Auralis

Item {
    id:dock
    property bool rightEdge:false
    property bool expanded:false
    property real panelWidth:265
    property Component panel
    signal pin()
    width:expanded?panelWidth+9:9
    z:12
    onVisibleChanged:if(!visible)expanded=false
    HoverHandler {
        id:presence
        onHoveredChanged:{
            if(hovered) {hideDelay.stop();if(!dock.expanded)openDelay.restart()}
            else {openDelay.stop();hideDelay.restart()}
        }
    }
    Timer {id:openDelay;interval:225;onTriggered:if(presence.hovered)dock.expanded=true}
    Timer {
        id:hideDelay;interval:470
        onTriggered: {
            if(!dock.expanded||presence.hovered)return
            if(Ui.shell.popupActive || Ui.shell.controlsFocus)restart()
            else dock.expanded=false
        }
    }
    Rectangle {
        width:9;height:parent.height
        x:dock.rightEdge?parent.width-width:0
        color:Ui.bg
        Rectangle {
            width:3;height:72;anchors.centerIn:parent
            color:presence.hovered||dock.expanded?Ui.accent:Ui.dim;radius:2
        }
        MouseArea {
            id:edgeMouse;anchors.fill:parent;cursorShape:Qt.PointingHandCursor;hoverEnabled:true
            onClicked:dock.pin()
            Tip {visible:edgeMouse.containsMouse;text:Ui.t("单击固定侧栏","Click to pin sidebar")}
        }
    }
    Loader {
        anchors.top:parent.top;anchors.bottom:parent.bottom
        width:dock.panelWidth;x:dock.rightEdge?0:9
        sourceComponent:dock.panel
        active:dock.expanded && dock.visible
    }
}

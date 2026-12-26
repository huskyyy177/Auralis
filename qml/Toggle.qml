import QtQuick
import QtQuick.Controls
import Auralis
AbstractButton {
    id: sw
    property string tip: ""
    property bool small: false
    implicitWidth: small?28:33
    implicitHeight: 24
    checkable:true;hoverEnabled:true
    focusPolicy: Qt.TabFocus
    opacity:enabled?1:.45
    Accessible.name:tip
    background: Rectangle {
        width:sw.small?26:32;height:sw.small?14:17;anchors.centerIn:parent
        radius:height/2
        color:sw.checked?Ui.accent:sw.hovered?Ui.dim:Ui.rim
        border.width:sw.visualFocus?1:0;border.color:Ui.ink
        Rectangle {
            x:sw.checked?parent.width-width-3:3;anchors.verticalCenter:parent.verticalCenter
            width:parent.height-6;height:width;radius:width/2
            color:sw.checked?Ui.onAccent:Ui.ink
            Behavior on x {NumberAnimation {duration:90}}
        }
    }
    contentItem:Item{}
    Tip {visible:sw.hovered && sw.tip!=="";text:sw.tip}
}

import QtQuick
import QtQuick.Controls
import Auralis
Slider {
    id:s
    property color tint: Ui.accent
    property real zero: from
    property bool compact: false
    hoverEnabled:true
    focusPolicy: Qt.TabFocus
    padding: 3
    implicitWidth: horizontal?130:24
    implicitHeight: horizontal?24:125
    opacity: enabled?1:.42
    handle: Rectangle {
        x:s.leftPadding+(s.horizontal?s.visualPosition*(s.availableWidth-width):(s.availableWidth-width)/2)
        y:s.topPadding+(s.horizontal?(s.availableHeight-height)/2:s.visualPosition*(s.availableHeight-height))
        implicitWidth: s.horizontal ? (s.compact?9:12) : (s.compact?13:18)
        implicitHeight: s.horizontal?width:9
        radius:s.horizontal ? width/2 : 2
        color:s.pressed || s.hovered?Ui.ink:s.tint
        border.width:s.visualFocus?1:0;border.color:Ui.ink
    }
    background: Rectangle {
        x: s.leftPadding+(s.horizontal?s.handle.width/2:(s.availableWidth-width)/2)
        y: s.topPadding+(s.horizontal?(s.availableHeight-height)/2:s.handle.height/2)
        width:s.horizontal?s.availableWidth-s.handle.width:4
        height:s.horizontal?4:s.availableHeight-s.handle.height
        radius:2;color:Ui.rim
        readonly property real center: (s.zero-s.from)/(s.to-s.from)
        Rectangle {
            x:s.horizontal?Math.min(s.position,parent.center)*parent.width:0
            y:s.horizontal?0:(1-Math.max(s.position,parent.center))*parent.height
            width:s.horizontal?Math.abs(s.position-parent.center)*parent.width:parent.width
            height:s.horizontal?parent.height:Math.abs(s.position-parent.center)*parent.height
            radius:2;color:s.tint
        }
    }
}

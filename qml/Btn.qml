import QtQuick
import QtQuick.Controls
import Auralis

AbstractButton {
    id: b
    property string glyph: ""
    property string tip: ""
    property bool flat: false
    property bool primary: false
    property bool active: false
    property bool danger: false
    property bool filled: false
    property int iconSize: 16
    property int fontSize: 12
    property int corner: 4
    property bool alignLeft: false
    property color ink: !enabled ? Ui.dim : primary ? Ui.onAccent : danger ? Ui.red : active || checked ? Ui.accent : hovered ? Ui.ink : Ui.text
    property color back: primary ? (down ? Qt.darker(Ui.accent,1.08) : hovered ? Qt.lighter(Ui.accent,1.1) : Ui.accent) :
                         down ? Ui.rim : checked || active ? Ui.tint : hovered ? Ui.hover : flat ? "transparent" : Ui.ctrl
    property bool outline: !primary && !flat
    implicitWidth: text.length ? contentItem.implicitWidth + (alignLeft?16:20) : 30
    implicitHeight: 30
    hoverEnabled: true
    focusPolicy: Qt.TabFocus
    Accessible.name: text || tip
    opacity: enabled ? 1 : Ui.contrast ? .65 : .5
    background: Rectangle {
        radius: b.corner
        color: b.back
        border.width: b.visualFocus && Ui.contrast ? 2 : b.visualFocus || b.outline || Ui.contrast && b.active ? 1 : 0
        border.color: b.visualFocus ? Ui.accent : b.active || b.checked ? Ui.alpha(Ui.accent,.48) : b.hovered ? Ui.dim : Ui.rim
    }
    contentItem: Item {
        implicitWidth: (b.glyph ? b.iconSize : 0)+(b.text ? caption.implicitWidth+(b.glyph?7:0) : 0)
        implicitHeight: Math.max(b.iconSize,caption.implicitHeight)
        Row {
            spacing: 7
            height: parent.height
            x: b.alignLeft ? 9 : Math.round((parent.width-width)/2)
            Icon {visible: b.glyph!==""; name:b.glyph; side:b.iconSize; filled:b.filled; ink:b.ink; anchors.verticalCenter: parent.verticalCenter}
            Txt {
                id:caption; text:b.text; visible:b.text!==""
                width: Math.min(implicitWidth,Math.max(0,b.width-(b.glyph?b.iconSize+7:0)- (b.alignLeft?15:10)))
                height: parent.height; color:b.ink; size:b.fontSize; strong:b.primary || b.active
            }
        }
    }
    Tip {visible:b.hovered && b.tip.length>0; text:b.tip}
}

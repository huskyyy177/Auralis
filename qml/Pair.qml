import QtQuick
import QtQuick.Layouts
import Auralis
Item {
    id:row
    property string label
    property string value
    property color ink: Ui.text
    property bool mono: true
    property int fontSize: 12
    property bool emphasis:false
    property string tip:""
    implicitHeight: Math.max(24,Ui.px(fontSize+11))
    implicitWidth: 154
    Txt {
        id:key
        anchors.left:parent.left;anchors.right:reading.left;anchors.rightMargin:8;height:parent.height
        text:row.label;size:row.fontSize;color:Ui.muted
    }
    Txt {
        id:reading
        anchors.right:parent.right; height:parent.height
        width:Math.min(implicitWidth,row.width*.64)
        text:row.value;size:row.fontSize;color:row.ink;strong:row.emphasis;numeric:row.mono;horizontalAlignment:Text.AlignRight
    }
    HoverHandler {id:h}
    Tip {visible:h.hovered && (row.tip!=="" || reading.truncated || key.truncated);text:row.tip || row.label+"  ·  "+row.value}
}

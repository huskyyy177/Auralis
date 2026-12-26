import QtQuick
import QtQuick.Layouts
import Auralis

RowLayout {
    id:line
    property string label
    property string help:""
    property string value:""
    property color ink:Ui.text
    Layout.fillWidth:true
    Layout.minimumHeight:27
    spacing:7
    Txt {text:line.label;color:line.ink;size:12;Layout.fillWidth:true;Layout.minimumWidth:32
        HoverHandler {id:hover}
        Tip {visible:hover.hovered && (line.help.length>0 || parent.truncated);text:line.help || line.label}
    }
}

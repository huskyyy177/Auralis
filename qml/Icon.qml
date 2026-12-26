import QtQuick
import QtQuick.Layouts
import Auralis
Image {
    id: icon
    property string name
    property color ink: Ui.muted
    property int side: 16
    property bool filled: false
    width: side; height: side
    Layout.preferredWidth: side
    Layout.preferredHeight: side
    Layout.minimumWidth: side
    Layout.minimumHeight: side
    Layout.maximumWidth: side
    Layout.maximumHeight: side
    sourceSize: Qt.size(Math.max(32,side*3),Math.max(32,side*3))
    source: name ? "image://icon/"+name+"/"+ink.toString().slice(-6)+(filled?"/fill":"") : ""
    smooth: true
    mipmap: true
    opacity: ink.a
    fillMode: Image.PreserveAspectFit
}

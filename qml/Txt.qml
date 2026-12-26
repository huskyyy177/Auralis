import QtQuick
import Auralis
Text {
    property int size: 12
    property bool numeric: false
    property bool strong: false
    font.family: numeric ? Ui.mono : Ui.font
    font.pixelSize: Ui.px(size)
    font.weight: strong ? (Ui.contrast?Font.Bold:Font.DemiBold) : Ui.contrast && !numeric?Font.Medium:Font.Normal
    color: Ui.text
    verticalAlignment: Text.AlignVCenter
    elide: Text.ElideRight
    textFormat: Text.PlainText
    renderType: Text.QtRendering
}

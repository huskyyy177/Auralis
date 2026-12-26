import QtQuick
import QtQuick.Controls
import Auralis
ToolTip {
    id: tip
    delay: 520
    timeout: 5000
    padding: 7
    horizontalPadding: 10
    font.family: Ui.font
    font.pixelSize: 12
    contentItem: Txt {text: tip.text; color: Ui.ink; wrapMode: Text.Wrap; elide: Text.ElideNone}
    background: Rectangle {radius: 4; color: Ui.ctrl; border.color: Ui.rim}
}

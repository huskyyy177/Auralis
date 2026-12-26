import QtQuick
import Auralis
Rectangle {
    property bool vertical: false
    implicitWidth: vertical?1:100
    implicitHeight: vertical?20:1
    color:Ui.hair
}

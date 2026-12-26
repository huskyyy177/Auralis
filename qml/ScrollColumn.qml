import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import Auralis
Flickable {
    id:scroll
    default property alias dataItems:body.data
    property real inset:13
    property alias spacing:body.spacing
    property alias bodyItem:body
    clip:true
    contentWidth:width
    contentHeight:body.implicitHeight+2*inset
    boundsBehavior:Flickable.StopAtBounds
    flickableDirection:Flickable.VerticalFlick
    ScrollBar.vertical: ScrollBar {width:7;policy:scroll.contentHeight>scroll.height?ScrollBar.AsNeeded:ScrollBar.AlwaysOff}
    ColumnLayout {
        id:body
        x:scroll.inset;y:scroll.inset
        width:Math.max(1,scroll.width-2*scroll.inset)
        spacing:8
    }
}

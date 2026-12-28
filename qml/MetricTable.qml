import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import Auralis
ListView {
    id:grid
    property var columns:[]
    property var titles:columns
    property int decimals:3
    property int rowHeight:Ui.px(28)
    property var formatter:null
    clip:true;boundsBehavior:Flickable.StopAtBounds
    ScrollBar.vertical:ScrollBar {width:6}
    headerPositioning:ListView.OverlayHeader
    header:Rectangle {
        width:grid.width;height:grid.rowHeight+3;z:2;color:Ui.head
        RowLayout {
            anchors.fill:parent;anchors.rightMargin:6;spacing:2
            Repeater {
                model:grid.titles
                Txt {required property string modelData;Layout.fillWidth:true;Layout.preferredWidth:1;size:11;strong:true;color:Ui.muted;text:modelData;horizontalAlignment:Text.AlignHCenter}
            }
        }
    }
    delegate:Rectangle {
        id:entry
        required property int index
        required property var modelData
        width:grid.width;height:grid.rowHeight
        color:hover.hovered?Ui.tint:index%2?Ui.panel:Ui.base
        HoverHandler {id:hover}
        RowLayout {
            anchors.fill:parent;anchors.rightMargin:6;spacing:2
            Repeater {
                model:grid.columns
                Txt {
                    required property string modelData
                    readonly property var val:entry.modelData[modelData]
                    Layout.fillWidth:true;Layout.preferredWidth:1
                    size:11;numeric:true;horizontalAlignment:Text.AlignHCenter
                    text:grid.formatter?grid.formatter(modelData,val,entry.modelData):
                         val===undefined || val===null?"—":typeof val==="number"?Ui.fmt(val,grid.decimals):String(val)
                    color:modelData==="hz" || modelData==="name"?Ui.accent:Ui.text
                    HoverHandler {id:cellHover}
                    Tip {visible:cellHover.hovered && parent.truncated;text:parent.text}
                }
            }
        }
    }
    Txt {anchors.centerIn:parent;text:Ui.t("没有可用的记录","No records");color:Ui.muted;visible:!grid.count}
}

import QtQuick
import QtQuick.Layouts
import Auralis
Box {
    id:strip
    property var values:[]
    property bool compact:false
    implicitHeight:compact?69:81
    RowLayout {
        anchors.fill:parent;anchors.leftMargin:3;anchors.rightMargin:3;spacing:0
        Repeater {
            model:strip.values
            Item {
                id:cell
                required property var modelData;required property int index
                Layout.fillWidth:true;Layout.preferredWidth:1;Layout.fillHeight:true
                ColumnLayout {
                    anchors.fill:parent;anchors.leftMargin:strip.compact?11:16;anchors.rightMargin:7
                    spacing:4
                    Item{Layout.fillHeight:true}
                    Txt {text:cell.modelData[0];color:Ui.muted;size:strip.compact?11:12;Layout.fillWidth:true}
                    RowLayout {
                        spacing:6;Layout.fillWidth:true
                        Txt {text:cell.modelData[1];numeric:true;color:cell.modelData[3]||Ui.ink;size:strip.compact?18:23;Layout.maximumWidth:Math.max(50,cell.width-unit.implicitWidth-30);fontSizeMode:Text.HorizontalFit;minimumPixelSize:12}
                        Txt {id:unit;text:cell.modelData[2]||"";color:Ui.muted;size:10;numeric:true;Layout.alignment:Qt.AlignBottom;Layout.bottomMargin:3}
                        Item {Layout.fillWidth:true}
                    }
                    Item{Layout.fillHeight:true}
                }
                Line {vertical:true;height:parent.height*.57;anchors.verticalCenter:parent.verticalCenter;visible:cell.index>0;color:Ui.rim}
            }
        }
    }
}

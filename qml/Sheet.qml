import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import Auralis
Popup {
    id:frame
    property string heading
    property string glyph: ""
    default property alias body:inner.data
    anchors.centerIn: Overlay.overlay
    modal:true
    focus:true
    padding:1
    closePolicy:Popup.CloseOnEscape | Popup.CloseOnPressOutside
    width:480;height:340
    background: Rectangle {radius:7; color:Ui.panel; border.color:Ui.rim}
    Overlay.modal: Rectangle {color:"#97070a0f"}
    contentItem: ColumnLayout {
        spacing:0
        Rectangle {
            Layout.fillWidth:true;Layout.preferredHeight:47;color:Ui.head;radius:6
            RowLayout {
                anchors.fill:parent;anchors.leftMargin:17;anchors.rightMargin:10;spacing:9
                Icon {name:frame.glyph;visible:name!=="";ink:Ui.accent;side:17}
                Txt {text:frame.heading;strong:true;size:15;color:Ui.ink;Layout.fillWidth:true}
                Btn {glyph:"x";flat:true;onClicked:frame.close();tip:Ui.t("关闭","Close")}
            }
        }
        Line {Layout.fillWidth:true;color:Ui.rim}
        Item {id:inner;Layout.fillWidth:true;Layout.fillHeight:true;clip:true}
    }
}

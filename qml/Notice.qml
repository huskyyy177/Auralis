import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import Auralis
Popup {
    id:notice;property string text:""
    property int bottomSpace:100
    parent:Overlay.overlay
    x:Math.round((parent.width-width)/2);y:Math.max(8,parent.height-height-bottomSpace)
    padding:1;modal:false;focus:false;closePolicy:Popup.NoAutoClose
    width:Math.min(parent.width*.62,Math.max(230,noteLabel.implicitWidth+66))
    height:Math.max(40,noteLabel.contentHeight+22)
    onTextChanged: hideNotice.restart()
    onOpened: hideNotice.restart()
    Timer {id:hideNotice;interval:3600;onTriggered:notice.close()}
    background:Rectangle {color:Ui.ctrl;border.color:Ui.rim;radius:5}
    contentItem: RowLayout {
        spacing:8;Item{Layout.preferredWidth:3}
        Icon {name:"info";ink:Ui.accent}
        Txt {id:noteLabel;Layout.fillWidth:true;text:notice.text;wrapMode:Text.Wrap;elide:Text.ElideNone;color:Ui.ink}
        Btn {flat:true;glyph:"x";iconSize:13;onClicked:notice.close()}
    }
}

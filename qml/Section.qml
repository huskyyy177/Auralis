import QtQuick
import QtQuick.Layouts
import Auralis
RowLayout {
    id:head
    property string text
    property string glyph:""
    property string hint:""
    property color ink:Ui.ink
    implicitHeight: 30
    spacing:7
    Icon {visible:head.glyph!=="";name:head.glyph;side:15;ink:Ui.muted}
    Txt {text:head.text;color:head.ink;strong:true;size:13;Layout.fillWidth:true}
    Txt {text:head.hint;size:10;numeric:true;color:Ui.dim;visible:text!==""}
}

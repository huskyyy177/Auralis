import QtQuick
import QtQuick.Controls
import Auralis
TextField {
    id: field
    property string glyph: ""
    property bool mono: false
    property bool canClear: false
    property int fontSize: 12
    implicitHeight: 31; implicitWidth: 154
    leftPadding: glyph ? 32:10
    rightPadding: canClear ? 29:9
    color:Ui.ink
    placeholderTextColor:Ui.dim
    selectedTextColor:Ui.onAccent
    selectionColor:Ui.accent
    font.family:mono?Ui.mono:Ui.font
    font.pixelSize: Ui.px(fontSize)
    verticalAlignment: TextInput.AlignVCenter
    selectByMouse:true
    hoverEnabled:true
    clip:true
    Icon {visible:field.glyph.length>0;name:field.glyph;side:15;ink:field.activeFocus?Ui.accent:Ui.muted;x:10;anchors.verticalCenter:parent.verticalCenter}
    Btn {visible:field.canClear && field.length>0;glyph:"x";iconSize:13;flat:true;anchors.right:parent.right;anchors.rightMargin:3;anchors.verticalCenter:parent.verticalCenter;width:23;height:23;onClicked:field.clear()}
    background:Rectangle {radius:4;color:Ui.base;border.color:field.activeFocus?Ui.accent:field.hovered?Ui.dim:Ui.rim}
    Keys.onEscapePressed: focus=false
}

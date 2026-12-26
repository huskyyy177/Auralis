import QtQuick
import QtQuick.Controls
import Auralis
ComboBox {
    id: box
    property int fontSize: 12
    property bool mono: false
    property real dropWidth: width
    property string hint: ""
    property int selectedIndex: -1
    property var rowLabel: null
    function applySelection() {
        if (selectedIndex >= 0 && selectedIndex < count && selectedIndex !== currentIndex)
            currentIndex=selectedIndex
    }
    onModelChanged: Qt.callLater(applySelection)
    onSelectedIndexChanged: applySelection()
    Component.onCompleted:applySelection()
    implicitHeight: 29
    implicitWidth: 128
    leftPadding: 10;rightPadding: 26
    hoverEnabled:true
    focusPolicy: Qt.TabFocus
    font.family: mono?Ui.mono:Ui.font
    font.pixelSize: Ui.px(fontSize)
    opacity: enabled ? 1 : .5
    indicator: Icon {x:box.width-width-8;y:Math.round((box.height-height)/2);name:"chevron-down";side:13;ink:box.down?Ui.accent:Ui.muted}
    contentItem: Txt {
        text: box.displayText
        color: box.flat?Ui.ink:Ui.text
        size:box.fontSize
        numeric:box.mono
    }
    background: Rectangle {
        radius:4
        color:box.hovered || box.down ? Ui.hover : box.flat?"transparent":Ui.ctrl
        border.width: box.flat && !box.visualFocus ? 0 : 1
        border.color: box.visualFocus || box.down?Ui.accent:Ui.rim
    }
    delegate: ItemDelegate {
        id: del
        required property int index
        width: ListView.view.width
        height: 31
        leftPadding: 11
        rightPadding: 8
        hoverEnabled: true
        highlighted: box.highlightedIndex===index
        contentItem: Txt {text:box.rowLabel?box.rowLabel(del.index):box.textAt(del.index);color:del.index===box.currentIndex?Ui.accent:Ui.ink;size:box.fontSize;numeric:box.mono}
        background: Rectangle {color:del.hovered || del.highlighted?Ui.hover:box.currentIndex===del.index?Ui.tint:"transparent";radius:3}
    }
    popup: Popup {
        y: box.height+3
        width: Math.max(box.width,box.dropWidth)
        x: Math.min(0,box.width-width)
        padding: 4
        topMargin: 6;bottomMargin: 6;leftMargin: 6;rightMargin: 6
        implicitHeight: Math.min(320,contentItem.implicitHeight+8)
        contentItem: ListView {
            implicitHeight: contentHeight
            clip:true
            model: box.popup.visible ? box.delegateModel : null
            currentIndex: box.highlightedIndex
            highlightMoveDuration:0
            ScrollBar.vertical: ScrollBar {}
        }
        background: Rectangle {color:Ui.head;border.color:Ui.rim;radius:5}
    }
    Tip {visible:box.hovered && box.hint.length>0 && !box.down;text:box.hint}
}

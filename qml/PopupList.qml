import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import Auralis
Popup {
    id:box
    property var actions: []
    implicitWidth:232
    height:Math.min((parent?parent.height:800)-16,list.contentHeight+10)
    padding:5;focus:true
    closePolicy: Popup.CloseOnEscape | Popup.CloseOnPressOutside
    onClosed: actions=[]
    function show(anchor,items,bottom=true) {
        actions=items
        let loc=anchor.mapToItem(parent,0,bottom?anchor.height+4:0)
        x=Math.round(Ui.clamp(loc.x,5,parent.width-width-5))
        y=Math.round(Math.max(4,loc.y+height>parent.height-8?loc.y-height-(bottom?anchor.height+7:0):loc.y))
        open()
    }
    background:Rectangle {color:Ui.head;radius:5;border.color:Ui.rim}
    contentItem:ListView {
        id:list
        model:box.actions;clip:true
        implicitHeight:contentHeight
        delegate:Item {
            id:line;required property var modelData
            width:list.width
            height:modelData && modelData.text ? 32 : 9
            Line {visible:!action.visible;width:parent.width-10;anchors.centerIn:parent;color:Ui.rim}
            AbstractButton {
                id:action
                anchors.fill:parent;visible:!!line.modelData && !!line.modelData.text
                hoverEnabled:true;enabled:line.modelData.enabled!==false;opacity:enabled?1:.42
                background:Rectangle {color:action.hovered?Ui.hover:"transparent";radius:3}
                contentItem:RowLayout {
                    spacing:8
                    Item {Layout.preferredWidth:0}
                    Icon {name:line.modelData.icon||"";side:15;ink:line.modelData.checked?Ui.accent:Ui.muted}
                    Txt {Layout.fillWidth:true;text:line.modelData.text||"";color:line.modelData.danger?Ui.red:Ui.ink}
                    Txt {text:line.modelData.key||"";color:Ui.dim;size:11;numeric:true}
                    Item {Layout.preferredWidth:1}
                }
                onClicked: {
                    const run=line.modelData.run
                    box.close()
                    if(run)run()
                }
            }
        }
    }
}

import QtQuick
import Auralis
Field {
    id: n
    property real value: 0
    property int decimals: 1
    property real minimum: -100000000
    property real maximum: 100000000
    property real step: 1
    property string suffix: ""
    signal edited(real number)
    implicitWidth: 92
    height: 29
    mono: true
    horizontalAlignment: TextInput.AlignRight
    rightPadding: suffix.length?unit.implicitWidth+13:9
    leftPadding:5
    function setNum(v) {
        if(isFinite(v)) {
            let x=Number(Ui.clamp(v,minimum,maximum).toFixed(decimals))
            n.edited(x)
        }
        text=Ui.fmt(value,decimals)
    }
    text: Ui.fmt(value,decimals)
    onValueChanged: if(!activeFocus)text=Ui.fmt(value,decimals)
    onEditingFinished: setNum(Number(text.replace(",",".")))
    onActiveFocusChanged: if(activeFocus)selectAll()
    Keys.onUpPressed: setNum(value+step)
    Keys.onDownPressed: setNum(value-step)
    Keys.onReturnPressed: focus=false
    Keys.onEnterPressed: focus=false
    Txt {id:unit;anchors.verticalCenter:parent.verticalCenter;anchors.right:parent.right;anchors.rightMargin:7;size:10;color:Ui.muted;text:n.suffix}
    WheelHandler {
        enabled:n.activeFocus
        onWheel: event=>n.setNum(n.value+(event.angleDelta.y>0?1:-1)*n.step)
    }
}

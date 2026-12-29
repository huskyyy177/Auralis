import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import Auralis

RowLayout {
    id:timeline
    property color ink:Ui.ink
    property color tint:Ui.accent
    property bool compact:false
    readonly property bool live:Ui.live(App.current)
    readonly property real fraction:App.duration>0?Ui.clamp(App.position/App.duration,0,1):0
    readonly property real preview:hit.pressed?hit.ratio:fraction
    readonly property real cursorTime:hit.ratio*App.duration
    readonly property int cursorLine:hit.containsMouse || hit.pressed?App.lyricAt(cursorTime):-1
    readonly property string track:App.current.id||""
    spacing:compact?7:15
    Txt {
        text:Ui.time(hit.pressed?timeline.cursorTime:App.position);color:Ui.alpha(timeline.ink,.89)
        numeric:true;size:timeline.compact?10:12
    }
    Item {
        Layout.fillWidth:true;Layout.preferredHeight:timeline.compact?18:32
        Rectangle {
            anchors.verticalCenter:parent.verticalCenter
            width:parent.width;height:timeline.compact?3:hit.containsMouse || hit.pressed?6:4
            radius:height/2;color:Ui.alpha(timeline.ink,.23)
            Behavior on height {NumberAnimation{duration:140}}
            Rectangle {
                height:parent.height;width:parent.width*timeline.preview;radius:height/2
                color:timeline.tint
            }
            Rectangle {
                visible:App.loopA>=0 && App.loopB>App.loopA && App.duration>0
                x:App.loopA/Math.max(.0001,App.duration)*parent.width
                width:Math.max(0,App.loopB-App.loopA)/Math.max(.0001,App.duration)*parent.width
                height:parent.height+6;y:-3;radius:2;border.color:Ui.amber;color:Ui.alpha(Ui.amber,.22)
            }
            Rectangle {
                visible:hit.enabled;anchors.verticalCenter:parent.verticalCenter
                x:Math.round(timeline.preview*parent.width-width*.5)
                width:hit.pressed?16:hit.containsMouse?13:timeline.compact?6:9;height:width
                radius:width/2;color:timeline.tint
                Behavior on width {NumberAnimation{duration:120}}
            }
        }
        MouseArea {
            id:hit;anchors.fill:parent;enabled:!timeline.live && App.duration>0
            hoverEnabled:true;cursorShape:Qt.PointingHandCursor
            acceptedButtons:Qt.LeftButton|Qt.RightButton
            readonly property real ratio:Ui.clamp(mouseX/Math.max(1,width),0,1)
            property string scrubId:""
            onPressed:scrubId=timeline.track
            onReleased:m=>{
                if(scrubId!==timeline.track)return
                if(m.button===Qt.LeftButton)App.seek(timeline.cursorTime)
                else Ui.shell.openDialog("position")
            }
            Accessible.name:Ui.t("播放进度","Track position")
            Accessible.role:Accessible.Slider
            Accessible.onIncreaseAction:App.seek(App.position+5)
            Accessible.onDecreaseAction:App.seek(App.position-5)
            Tip {
                visible:(hit.containsMouse || hit.pressed) && hit.enabled;delay:80
                x:Ui.clamp(hit.mouseX-width*.5,0,Math.max(0,hit.width-width))
                text:Ui.time(timeline.cursorTime)+"  "+(App.lyrics[timeline.cursorLine]?.text||"").slice(0,40)
            }
        }
    }
    Txt {
        text:timeline.live?"LIVE":Ui.time(App.duration);color:Ui.alpha(timeline.ink,.7)
        numeric:true;size:timeline.compact?10:12
    }
}

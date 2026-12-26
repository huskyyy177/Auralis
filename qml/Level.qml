import QtQuick
import QtQuick.Layouts
import Auralis

RowLayout {
    id:level
    property string channel:"L"
    property real db:-180
    property real rms:-180
    property real maximum:-180
    property bool showValue:true
    property bool tall:false
    property real floor:-60
    property color tint:Ui.green
    spacing:7
    function ratio(v){return Ui.clamp((v-floor)/(-floor),0,1)}
    Txt {text:level.channel;size:11;numeric:true;color:Ui.muted;Layout.preferredWidth:12;visible:text!==""}
    Item {
        id:track
        Layout.fillWidth:true
        Layout.preferredHeight:level.tall?14:9
        clip:true
        Rectangle {anchors.fill:parent;radius:2;color:Ui.light?Ui.ctrl:Ui.bg}
        Item {
            width:track.width*level.ratio(level.db);height:parent.height;clip:true
            Rectangle {
                height:parent.height;width:track.width;radius:1
                gradient: Gradient {
                    orientation:Gradient.Horizontal
                    GradientStop {position:0;color:Qt.darker(level.tint,1.5)}
                    GradientStop {position:.7;color:level.tint}
                    GradientStop {position:.89;color:Ui.amber}
                    GradientStop {position:1;color:Ui.red}
                }
            }
        }
        Repeater {
            model:Math.floor(track.width/5)
            Rectangle {required property int index;x:index*5; width:1;height:track.height;color:Ui.alpha(Ui.bg,.45)}
        }
        Rectangle {visible:level.rms>level.floor;x:Math.max(0,track.width*level.ratio(level.rms)-1);height:parent.height;width:2;color:Ui.ink}
        Rectangle {visible:level.maximum>level.floor;x:Math.max(0,track.width*level.ratio(level.maximum)-1);height:parent.height;width:2;color:level.maximum>=0?Ui.red:Ui.amber}
    }
    Txt {visible:level.showValue;text:Ui.db(level.db);numeric:true;size:11;color:level.db>=0?Ui.red:Ui.text;horizontalAlignment:Text.AlignRight;Layout.preferredWidth:39}
}

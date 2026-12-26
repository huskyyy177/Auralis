import QtQuick
import QtQuick.Layouts
import Auralis
Item {
    id:corr
    property real value:0
    implicitHeight:24
    RowLayout {
        anchors.fill:parent;spacing:7
        Txt {text:"−1";numeric:true;size:10;color:Ui.dim}
        Item {
            Layout.fillWidth:true;Layout.preferredHeight:10
            Rectangle {height:4;radius:2;anchors.verticalCenter:parent.verticalCenter;width:parent.width
                gradient:Gradient {
                    orientation:Gradient.Horizontal
                    GradientStop{position:0;color:Ui.alpha(Ui.red,.9)}
                    GradientStop{position:.5;color:Ui.rim}
                    GradientStop{position:1;color:Ui.alpha(Ui.green,.9)}
                }
            }
            Rectangle {width:1;height:8;color:Ui.dim;x:parent.width/2;anchors.verticalCenter:parent.verticalCenter}
            Rectangle {x:Math.round((parent.width-3)*(.5+.5*Ui.clamp(corr.value,-1,1)));height:12;width:3;radius:1;anchors.verticalCenter:parent.verticalCenter;color:Ui.ink}
        }
        Txt {text:"+1";numeric:true;size:10;color:Ui.dim}
        Txt {text:(corr.value>=0?"+":"")+Ui.fmt(corr.value,2);color:corr.value<0?Ui.red:Ui.green;size:11;numeric:true}
    }
}

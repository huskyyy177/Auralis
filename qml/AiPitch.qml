import QtQuick
import QtQuick.Layouts
import QtQuick.Controls
import Auralis

ColumnLayout {
    id:view
    required property var info
    readonly property bool canSeek:!!info.id && App.current.id===info.id
    readonly property real first:info.from||0
    readonly property real last:first+(info.length||0)
    property real fromSec:first
    property real toSec:last
    readonly property real low:Math.max(22,(info.low||50)*.77)
    readonly property real high:Math.max(low*1.25,(info.high||600)*1.3)
    readonly property real fraction:move.containsMouse?Ui.clamp(move.mouseX/Math.max(1,plot.width),0,1):
                                     canSeek?Ui.clamp((App.position-fromSec)/(toSec-fromSec||1),0,1):0
    readonly property var cursor:info.id && visible?Ai.voiceAt(fromSec+(toSec-fromSec)*fraction):({})
    readonly property var ordinates:visible && info.count?Ai.pitchTrace(fromSec,toSec,Math.max(1,Math.floor(plot.width))):[]
    function timeFor(x){return fromSec+(toSec-fromSec)*Ui.clamp(x/plot.width,0,1)}
    function ordinate(f){return plot.height*(1-Math.log(f/low)/Math.log(high/low))}
    function reset(){fromSec=first;toSec=last}
    function zoom(s,at){
        let len=Ui.clamp((toSec-fromSec)*s,Math.min(.15,last-first),last-first)
        let atTime=fromSec+at*(toSec-fromSec)
        fromSec=Ui.clamp(atTime-at*len,first,last-len)
        toSec=fromSec+len
    }
    onInfoChanged:Qt.callLater(reset)
    onOrdinatesChanged:plot.requestPaint()
    spacing:5
    RowLayout {
        Layout.fillWidth:true;Layout.margins:6;spacing:10
        Txt {text:Ui.t("基频中位数","Median F0");color:Ui.muted}
        Txt {text:view.info.voiced?Ui.fmt(view.info.median,2)+" Hz":"—";strong:true;size:16;color:Ui.accent;numeric:true}
        Txt {text:Ui.t("有声帧","Voiced")+"  "+Ui.fmt(100*view.info.voiced/(view.info.count||1),1)+" %";color:Ui.text}
        Txt {text:"10 ms";numeric:true;color:Ui.dim}
        Item {Layout.fillWidth:true}
        Btn {flat:true;glyph:"minus";tip:Ui.t("缩小","Zoom out");onClicked:view.zoom(2,.5)}
        Btn {flat:true;glyph:"plus";tip:Ui.t("放大","Zoom in");onClicked:view.zoom(.5,.5)}
        Btn {flat:true;glyph:"rotate-ccw";tip:Ui.t("完整范围","Full range");onClicked:view.reset()}
        Btn {text:Ui.t("导出 CSV","Export CSV");glyph:"download";onClicked:Ui.shell.saveAs("voice","csv",{title:view.info.title})}
    }
    Rectangle {
        Layout.fillWidth:true;Layout.fillHeight:true;color:Ui.plot;clip:true
        Canvas {
            id:plot
            anchors.fill:parent;anchors.leftMargin:63;anchors.topMargin:14;anchors.bottomMargin:28;anchors.rightMargin:20
            onPaint:{
                let c=getContext("2d")
                c.reset()
                c.clearRect(0,0,width,height)
                if(!visible || !view.ordinates.length || width<1 || height<1)return
                let cols=view.ordinates.length/2,pen=false,last=0
                c.strokeStyle=Ui.hair;c.lineWidth=1;c.beginPath()
                for(let i=0;i<=5;i++){let y=i*height/5;c.moveTo(0,y);c.lineTo(width,y)}
                for(let j=0;j<=6;j++){let x=j*width/6;c.moveTo(x,0);c.lineTo(x,height)}
                c.stroke()
                c.strokeStyle=Ui.accent;c.lineWidth=1.7;c.beginPath()
                for(let k=0;k<cols;k++) {
                    let low=view.ordinates[2*k],high=view.ordinates[2*k+1]
                    if(high<=0){pen=false;continue}
                    let x=(k+.5)*width/cols,a=view.ordinate(low),b=view.ordinate(high)
                    if(pen && Math.abs(a-last)<height*.12)c.lineTo(x,a)
                    else c.moveTo(x,a)
                    c.lineTo(x,b-.5)
                    pen=true;last=b
                }
                c.stroke()
            }
            onWidthChanged:requestPaint()
            onHeightChanged:requestPaint()
            onVisibleChanged:if(visible)requestPaint()
            Repeater {
                model:6
                Txt {required property int index;x:-62;width:53;text:Ui.fmt(view.high*Math.pow(view.low/view.high,index/5),1);color:Ui.muted;numeric:true;size:11;y:index*plot.height/5-height/2;horizontalAlignment:Text.AlignRight}
            }
            Repeater {
                model:7
                Txt {required property int index;text:Ui.time(view.fromSec+index*(view.toSec-view.fromSec)/6,true);x:index*plot.width/6-width*(index===6? .92:index===0? .1:.5);y:plot.height+5;color:Ui.muted;numeric:true;size:11}
            }
            Rectangle {width:1;height:plot.height;x:view.fraction*(plot.width-1);visible:move.containsMouse || (view.canSeek && App.position>=view.fromSec && App.position<=view.toSec);color:Ui.amber}
            MouseArea {
                id:move;anchors.fill:parent;hoverEnabled:true;cursorShape:Qt.CrossCursor
                acceptedButtons:Qt.LeftButton|Qt.RightButton
                onWheel:w=>view.zoom(w.angleDelta.y>0? .67:1.5,w.x/width)
                onClicked:m=>{if(m.button===Qt.RightButton)view.reset();else if(view.canSeek)App.seek(view.timeFor(m.x))}
                onDoubleClicked:view.reset()
            }
        }
    }
    RowLayout {
        Layout.fillWidth:true;Layout.margins:7;spacing:16
        Txt {numeric:true;text:Ui.time(view.cursor.time||0,true)}
        Txt {text:view.cursor.hz?Ui.fmt(view.cursor.hz,2)+" Hz":Ui.t("无基频","Unvoiced");color:Ui.accent;numeric:true;strong:true}
        Txt {visible:!!view.cursor.hz;numeric:true;text:"MIDI  "+Ui.fmt(view.cursor.midi||0,2)}
        Txt {text:Ui.t("显著度","Salience")+"   "+Ui.fmt(view.cursor.score||0,3);numeric:true;color:Ui.muted}
        Item {Layout.fillWidth:true}
        Txt {text:(view.info.count||0)+"   "+Ui.t("帧","frames");color:Ui.muted}
    }
}

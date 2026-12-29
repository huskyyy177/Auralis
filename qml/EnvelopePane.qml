import QtQuick
import QtQuick.Layouts
import QtQuick.Controls
import Auralis

Box {
    id:pane
    objectName:"envelopes"
    property string initial:""
    readonly property var params:App.envelopeParams
    property int which:0
    readonly property var spec:params[which]
    readonly property var saved:App.dsp.envelopes?.[spec.key]||[]
    readonly property var points:dragged===null?saved:dragged
    readonly property bool on:!!App.dsp[spec.module]
    readonly property bool compact:width<750
    readonly property real fallback:Ui.clamp(App.dsp[spec.key],spec.lo,spec.hi)
    property var dragged:null
    property int selected:-1
    readonly property var cursor:points[selected]||null
    readonly property real total:Math.min(86400,Math.max(1,App.duration||60,saved.length?saved[saved.length-1].time:0))
    property real span:0
    property real origin:0
    readonly property real length:span?Math.min(span,total):total
    readonly property real begin:Ui.clamp(origin,0,total-length)
    readonly property real end:begin+length
    readonly property real actual:valueAt(App.position)
    property var undoPoints:null
    readonly property int digits:spec.unit==="%"?1:2
    function valueAt(t) {
        const a=points
        if(!a.length)return fallback
        if(t<=a[0].time)return a[0].value
        if(t>=a[a.length-1].time)return a[a.length-1].value
        let l=0,r=a.length-1
        while(l+1<r) {
            let m=(l+r)>>1
            if(a[m].time>t)r=m;else l=m
        }
        return a[l].value+(a[r].value-a[l].value)*(t-a[l].time)/(a[r].time-a[l].time)
    }
    function commit(a,t=-1) {
        const before=Ui.copy(saved)
        dragged=null
        if(!App.setEnvelope(spec.key,a))return
        undoPoints=before
        selected=t<0?-1:saved.findIndex(x=>Math.abs(x.time-t)<.000001)
        if(selected>=0 && (t<begin || t>end))origin=Ui.clamp(t-length*.5,0,total-length)
    }
    function place(t,v,i=-1) {
        const a=Ui.copy(saved)
        if(i>=0)a.splice(i,1)
        t=Number(Ui.clamp(t,0,86400).toFixed(3))
        const j=a.findIndex(p=>Math.abs(p.time-t)<.000001)
        if(j>=0)a.splice(j,1)
        if(a.length>=256)return
        a.push({time:t,value:Number(Ui.clamp(v,spec.lo,spec.hi).toFixed(digits))})
        commit(a,t)
    }
    function erase(i) {
        if(i<0)return
        const a=Ui.copy(saved)
        a.splice(i,1)
        commit(a)
    }
    function zoom(factor,center=.5) {
        const duration=Ui.clamp(length*factor,.1,total)
        origin=Ui.clamp(begin+(length-duration)*center,0,total-duration)
        span=duration>=total?0:duration
    }
    function resetView() {dragged=null;selected=-1;undoPoints=null;origin=0;span=0}
    Component.onCompleted:which=Math.max(0,params.findIndex(p=>p.module===initial))
    onWhichChanged:resetView()
    onSavedChanged:{
        if(selected>=saved.length)selected=-1
        if(dragged!==null)dragged=null
    }
    Connections {target:App;function onCurrentChanged(){pane.origin=0;pane.span=0}}
    ColumnLayout {
        anchors.fill:parent;anchors.margins:15;spacing:10
        RowLayout {
            Layout.fillWidth:true;spacing:8
            Choice {
                Layout.preferredWidth:pane.compact?170:220
                model:pane.params.map(p=>(App.dsp.envelopes?.[p.key]?.length?"•  ":"")+(Ui.en?p.en:p.cn))
                selectedIndex:pane.which;onActivated:i=>pane.which=i
            }
            Txt {text:Ui.moduleName(pane.spec.module);size:12;color:Ui.muted;visible:!pane.compact}
            Toggle {checked:pane.on;tip:Ui.moduleName(pane.spec.module);onToggled:App.changeDsp(pane.spec.module,checked)}
            Txt {
                text:App.dsp.bypass||!pane.on?Ui.t("旁路","Bypassed"):pane.saved.length?Ui.t("跟随曲线","Automated"):Ui.t("固定值","Static")
                size:11;color:App.dsp.bypass||!pane.on?Ui.amber:Ui.green
            }
            Item {Layout.fillWidth:true}
            Txt {text:Ui.time(App.position,true);numeric:true;color:Ui.muted;size:11;visible:!pane.compact}
            Txt {text:Ui.fmt(pane.actual,pane.digits)+" "+pane.spec.unit;color:Ui.accent;numeric:true;strong:true;size:16}
        }
        Line {Layout.fillWidth:true}
        RowLayout {
            Layout.fillWidth:true
            Txt {Layout.fillWidth:true;text:Ui.t("点击添加，拖动调整，右键删除。滚轮缩放。","Click to add, drag to move, right-click to remove. Scroll to zoom.");size:11;color:Ui.muted}
            Btn {flat:true;glyph:"minus";tip:Ui.t("缩小","Zoom out");onClicked:pane.zoom(2);enabled:pane.length<pane.total}
            Btn {flat:true;glyph:"plus";tip:Ui.t("放大","Zoom in");onClicked:pane.zoom(.5,pane.cursor?Ui.clamp((pane.cursor.time-pane.begin)/pane.length,0,1):.5);enabled:pane.length>.1}
            Btn {flat:true;text:Ui.t("全曲","Fit");onClicked:{pane.span=0;pane.origin=0}}
            Btn {glyph:"plus";text:Ui.t("在播放处添加","At playhead");enabled:pane.saved.length<256 && App.position<=86400;onClicked:pane.place(App.position,pane.actual)}
        }
        Rectangle {
            Layout.fillWidth:true;Layout.fillHeight:true;Layout.minimumHeight:92;radius:5;color:Ui.base
            Item {
                id:plot
                anchors.fill:parent;anchors.leftMargin:56;anchors.topMargin:16;anchors.rightMargin:28;anchors.bottomMargin:31
                function tx(t){return (t-pane.begin)/pane.length*width}
                function vy(v){return (pane.spec.hi-v)/(pane.spec.hi-pane.spec.lo)*height}
                function timeAt(x){return pane.begin+Ui.clamp(x/width,0,1)*pane.length}
                function amplitude(y){return pane.spec.hi-Ui.clamp(y/height,0,1)*(pane.spec.hi-pane.spec.lo)}
                Repeater {
                    model:plot.height>160?5:3
                    Item {
                        required property int index
                        width:plot.width;height:1
                        y:Math.round(index*plot.height/(plot.height>160?4:2))
                        Line {width:parent.width}
                        Txt {text:Ui.fmt(plot.amplitude(parent.y),1);x:-51;width:44;y:-8;horizontalAlignment:Text.AlignRight;numeric:true;size:10;color:Ui.muted}
                    }
                }
                Repeater {
                    model:plot.width>620?7:4
                    Item {
                        required property int index
                        width:1;height:plot.height
                        x:Math.round(index*plot.width/(plot.width>620?6:3))
                        Rectangle {anchors.fill:parent;color:Ui.hair}
                        Txt {text:Ui.time(plot.timeAt(parent.x),pane.length<12);x:-33;width:66;y:parent.height+7;horizontalAlignment:Text.AlignHCenter;numeric:true;size:10;color:Ui.muted}
                    }
                }
                Canvas {
                    id:curve;anchors.fill:parent
                    readonly property var points:pane.points
                    readonly property real begin:pane.begin
                    readonly property real length:pane.length
                    readonly property real fallback:pane.fallback
                    readonly property var spec:pane.spec
                    readonly property color ink:Ui.accent
                    onPointsChanged:requestPaint()
                    onBeginChanged:requestPaint()
                    onLengthChanged:requestPaint()
                    onFallbackChanged:requestPaint()
                    onSpecChanged:requestPaint()
                    onInkChanged:requestPaint()
                    onPaint:{
                        const c=getContext("2d")
                        c.reset()
                        c.beginPath()
                        c.moveTo(0,plot.vy(pane.valueAt(begin)))
                        for(const p of points)if(p.time>=begin && p.time<=pane.end)c.lineTo(plot.tx(p.time),plot.vy(p.value))
                        c.lineTo(width,plot.vy(pane.valueAt(pane.end)))
                        c.lineWidth=2;c.strokeStyle=ink;c.stroke()
                        c.lineTo(width,height);c.lineTo(0,height);c.closePath()
                        const fade=c.createLinearGradient(0,0,0,height)
                        fade.addColorStop(0,Ui.alpha(ink,.23));fade.addColorStop(1,Ui.alpha(ink,.025))
                        c.fillStyle=fade;c.fill()
                    }
                }
                Rectangle {x:plot.tx(App.position);width:1;height:parent.height;color:Ui.amber;visible:x>=0 && x<=parent.width}
                Repeater {
                    model:pane.points.length
                    Rectangle {
                        required property int index
                        readonly property var point:pane.points[index]||{time:0,value:0}
                        x:plot.tx(point.time)-width/2;y:plot.vy(point.value)-height/2
                        visible:point.time>=pane.begin && point.time<=pane.end
                        width:index===pane.selected?12:9;height:width;radius:width/2
                        border.color:Ui.accent;border.width:2;color:index===pane.selected?Ui.ink:Ui.panel
                    }
                }
                MouseArea {
                    id:mouse
                    anchors.fill:parent;anchors.margins:-7;hoverEnabled:true;cursorShape:pressed?Qt.ClosedHandCursor:Qt.CrossCursor
                    acceptedButtons:Qt.LeftButton|Qt.RightButton
                    function near(x,y) {
                        let found=-1,best=12
                        for(let i=0;i<pane.saved.length;i++) {
                            const p=pane.saved[i],d=Math.hypot(plot.tx(p.time)-x,plot.vy(p.value)-y)
                            if(d<best){best=d;found=i}
                        }
                        return found
                    }
                    onPressed:event=>{
                        const x=event.x-7,y=event.y-7,i=near(x,y)
                        if(event.button===Qt.RightButton){pane.erase(i);return}
                        pane.selected=i
                        if(i<0 && pane.saved.length<256) {
                            pane.dragged=Ui.copy(pane.saved)
                            const row={time:plot.timeAt(x),value:plot.amplitude(y)}
                            let j=pane.saved.findIndex(p=>p.time>=row.time)
                            if(j<0)j=pane.saved.length
                            const a=pane.dragged.slice();a.splice(j,0,row)
                            pane.dragged=a;pane.selected=j
                        }
                    }
                    onPositionChanged:event=>{
                        if(!(pressedButtons&Qt.LeftButton) || pane.selected<0)return
                        const a=pane.points.slice(),i=pane.selected
                        const lo=i?a[i-1].time+.001:0,hi=i+1<a.length?a[i+1].time-.001:86400
                        if(lo>hi)return
                        a[i]={time:Number(Ui.clamp(plot.timeAt(event.x-7),lo,hi).toFixed(3)),value:Number(plot.amplitude(event.y-7).toFixed(pane.digits))}
                        pane.dragged=a
                    }
                    onReleased:event=>{
                        if(!pane.dragged || !pane.cursor)return
                        const p=pane.cursor,a=pane.dragged.slice()
                        p.time=Number(p.time.toFixed(3));p.value=Number(p.value.toFixed(pane.digits))
                        pane.commit(a,p.time)
                    }
                    onCanceled:pane.dragged=null
                    onWheel:event=>pane.zoom(event.angleDelta.y>0?.67:1.5,Ui.clamp((event.x-7)/plot.width,0,1))
                    Tip {visible:mouse.containsMouse && !mouse.pressed;text:Ui.time(plot.timeAt(mouse.mouseX-7),true)+"    "+Ui.fmt(plot.amplitude(mouse.mouseY-7),pane.digits)+" "+pane.spec.unit}
                }
            }
        }
        ScrollBar {
            Layout.fillWidth:true;Layout.preferredHeight:10;visible:pane.length<pane.total
            orientation:Qt.Horizontal;policy:ScrollBar.AlwaysOn;size:pane.length/pane.total;position:pane.begin/pane.total
            onPositionChanged:if(pressed)pane.origin=position*pane.total
        }
        RowLayout {
            Layout.fillWidth:true;spacing:7
            Btn {flat:true;glyph:"chevron-left";enabled:pane.selected>0;onClicked:{--pane.selected;pane.origin=Ui.clamp(pane.cursor.time-pane.length/2,0,pane.total-pane.length)}}
            Txt {text:(pane.selected>=0?String(pane.selected+1):"—")+" / "+pane.points.length;color:Ui.muted;size:11;numeric:true}
            Btn {flat:true;glyph:"chevron-right";enabled:pane.selected+1<pane.points.length;onClicked:{++pane.selected;pane.origin=Ui.clamp(pane.cursor.time-pane.length/2,0,pane.total-pane.length)}}
            Num {enabled:!!pane.cursor;Layout.preferredWidth:116;minimum:0;maximum:86400;step:.1;decimals:3;suffix:"s";value:pane.cursor?.time||0;onEdited:t=>{if(pane.cursor && t!==pane.cursor.time)pane.place(t,pane.cursor.value,pane.selected)}}
            Num {enabled:!!pane.cursor;Layout.preferredWidth:106;minimum:pane.spec.lo;maximum:pane.spec.hi;step:.1;decimals:pane.digits;suffix:pane.spec.unit;value:pane.cursor?.value??pane.fallback;onEdited:v=>{if(pane.cursor && v!==pane.cursor.value)pane.place(pane.cursor.time,v,pane.selected)}}
            Btn {glyph:"trash-2";flat:true;tip:Ui.t("删除点","Remove point");enabled:!!pane.cursor;onClicked:pane.erase(pane.selected)}
            Item {Layout.fillWidth:true}
            Btn {glyph:"undo-2";flat:true;tip:Ui.t("切换上一次编辑","Toggle last edit");enabled:pane.undoPoints!==null;onClicked:pane.commit(pane.undoPoints)}
            Btn {glyph:"rotate-ccw";text:pane.compact?"":Ui.t("清空曲线","Clear lane");tip:Ui.t("恢复固定值","Restore static value");enabled:!!pane.saved.length;onClicked:pane.commit([])}
        }
        Txt {text:Ui.t("按源音频时间线性插值，首尾保持。曲线随处理链应用于每首歌，保存预设可复用。","Linear interpolation in source time. Ends hold. Curves apply to each track in this chain and are saved with presets.");Layout.fillWidth:true;size:11;wrapMode:Text.Wrap;color:Ui.muted}
    }
}

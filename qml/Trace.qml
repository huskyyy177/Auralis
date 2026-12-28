import QtQuick
import Auralis

Rectangle {
    id: view
    color: Ui.plot
    clip: true
    property var rows: []
    property string xKey: "hz"
    property string xUnit: "Hz"
    property string yKey: "db"
    property string second: ""
    property string third: ""
    property string unit: "dB"
    property string emptyText: Ui.t("没有可靠的测量点","No reliable points")
    property bool logAxis: xKey==="hz"
    property real floorValue: NaN
    property real ceilingValue: NaN
    property bool markers: false
    property bool phase: false
    property real leftEdge: 0
    property real rightEdge: 1
    property color lineColor: Ui.accent
    property color alternate: Ui.amber
    readonly property int x0: Ui.px(62)
    readonly property int y0: Ui.px(20)
    readonly property real span: Math.max(1,width-x0-22)
    readonly property real high: Math.max(1,height-y0-Ui.px(27))
    readonly property var limits: bounds(rows,xKey,yKey,second,third,logAxis,floorValue,ceilingValue,leftEdge,rightEdge)
    readonly property bool available: !!limits.ready
    function resetZoom() {leftEdge=0;rightEdge=1}
    function bounds(data,key,y,y2,y3,logScale,bottom,top,a,b) {
        if(!data || !data.length)return ({})
        let x1=Number(data[0][key]),x2=Number(data[data.length-1][key])
        if(!isFinite(x1+x2) || logScale && x1<=0)return ({})
        if(x2<=x1)x2=x1+1
        if(logScale){x1=Math.log(x1);x2=Math.log(x2)}
        let l=x1+(x2-x1)*a,r=x1+(x2-x1)*b
        let min=Infinity,max=-Infinity
        for(let i=0;i<data.length;++i){
            const row=data[i],x=logScale?Math.log(row[key]):row[key]
            if(x<l-1e-8 || x>r+1e-8)continue
            if(isFinite(row[y])){min=Math.min(min,row[y]);max=Math.max(max,row[y])}
            if(y3 && isFinite(row[y3])){min=Math.min(min,row[y3]);max=Math.max(max,row[y3])}
            if(y2 && isFinite(row[y2])){min=Math.min(min,row[y2]);max=Math.max(max,row[y2])}
        }
        if(!isFinite(min+max))return ({})
        let pad=Math.max((max-min)*.09,.002)
        if(max===min)pad=Math.max(1,Math.abs(min)*.05)
        if(!isFinite(bottom))bottom=min-pad
        if(!isFinite(top))top=max+pad
        return {ready:true,l:l,r:r,low:bottom,up:Math.max(bottom+1e-6,top)}
    }
    function xpos(x) {return x0+span*((logAxis?Math.log(x):x)-limits.l)/(limits.r-limits.l)}
    function ypos(y) {return y0+high*(limits.up-y)/(limits.up-limits.low)}
    function nearest(mx) {
        if(!available)return -1
        let lo=0,hi=rows.length-1
        while(lo<hi) {
            let i=(lo+hi)>>1
            if(xpos(rows[i][xKey])<mx)lo=i+1
            else hi=i
        }
        return lo>0 && mx-xpos(rows[lo-1][xKey])<xpos(rows[lo][xKey])-mx?lo-1:lo
    }
    onLimitsChanged: canvas.requestPaint()
    onVisibleChanged: if(visible)canvas.requestPaint()
    onLineColorChanged: canvas.requestPaint()
    onAlternateChanged: canvas.requestPaint()
    onUnitChanged: canvas.requestPaint()
    onMarkersChanged: canvas.requestPaint()
    onPhaseChanged: canvas.requestPaint()
    Connections {
        target: Ui
        function onRimChanged(){canvas.requestPaint()}
        function onScaleChanged(){canvas.requestPaint()}
    }
    Canvas {
        id:canvas
        anchors.fill: parent
        onPaint: {
            let g=getContext("2d")
            g.reset()
            if(!view.available || view.span<12 || view.high<12)return
            let x=view.x0,y=view.y0,w=view.span,h=view.high,l=view.limits
            g.font=Ui.px(10)+"px 'Segoe UI'"
            g.textAlign="right"
            g.textBaseline="middle"
            g.fillStyle=Ui.muted
            g.strokeStyle=Ui.hair
            g.lineWidth=1
            const yn=Math.max(2,Math.min(8,Math.floor(h/Ui.px(38))))
            const precision=Ui.clamp(Math.ceil(-Math.log10((l.up-l.low)/yn))+1,0,4)
            for(let j=0;j<=yn;++j) {
                let ny=Math.round(y+h*j/yn)+.5
                let v=l.up-(l.up-l.low)*j/yn
                g.beginPath();g.moveTo(x,ny);g.lineTo(x+w,ny);g.stroke()
                g.fillText(Ui.fmt(v,precision),x-8,ny)
            }
            g.fillText(view.unit,x-8,8)
            const xn=Math.max(2,Math.floor(w/Ui.px(83)))
            g.textAlign="center"
            for(let j=0;j<=xn;++j){
                let nx=Math.round(x+w*j/xn)+.5,v=l.l+(l.r-l.l)*j/xn
                if(view.logAxis)v=Math.exp(v)
                g.beginPath();g.moveTo(nx,y);g.lineTo(nx,y+h);g.stroke()
                let label=v>=1000?Ui.fmt(v/1000,1)+"k":Ui.fmt(v,v>=100?0:v>=10?1:2)
                if(!j)label+=" "+view.xUnit
                g.fillText(label,Math.min(width-Ui.px(24),nx),y+h+Ui.px(14))
            }
            g.save()
            g.beginPath();g.rect(x,y,w,h);g.clip()
            if(l.low<0 && l.up>0){
                g.strokeStyle=Ui.rim;g.beginPath();g.moveTo(x,view.ypos(0));g.lineTo(x+w,view.ypos(0));g.stroke()
            }
            const data=view.rows
            for(let line=0;line<(view.third?3:view.second?2:1);++line){
                let key=line===2?view.third:line?view.second:view.yKey
                g.lineWidth=1.5
                g.strokeStyle=line===2?Ui.green:line?view.alternate:view.lineColor
                g.beginPath()
                let open=false,last=0
                for(let i=0;i<data.length;++i) {
                    const row=data[i],value=row[key]
                    if(!isFinite(value) || view.markers && !line && row.accepted===false){open=false;continue}
                    const nx=view.xpos(row[view.xKey]),ny=view.ypos(value)
                    if(!open || view.phase && Math.abs(last-value)>180)g.moveTo(nx,ny)
                    else g.lineTo(nx,ny)
                    open=true;last=value
                }
                g.stroke()
                if(view.markers && !line || data.length===1)for(let k=0;k<data.length;++k){
                    const pt=data[k]
                    if(!isFinite(pt[key]))continue
                    g.fillStyle=pt.accepted===false?Ui.red:view.lineColor
                    g.beginPath();g.arc(view.xpos(pt[view.xKey]),view.ypos(pt[key]),2.8,0,Math.PI*2);g.fill()
                }
            }
            g.restore()
        }
    }
    Txt {anchors.centerIn:parent;visible:!view.available;color:Ui.muted;text:view.emptyText}
    MouseArea {
        id: pointer
        anchors.fill: parent
        hoverEnabled:true
        cursorShape:view.available?Qt.CrossCursor:Qt.ArrowCursor
        readonly property int idx:view.nearest(mouseX)
        readonly property var row:idx>=0?view.rows[idx]:null
        readonly property bool inside:!!row && containsMouse && mouseX>=view.x0 && mouseX<=view.x0+view.span
        onDoubleClicked:view.resetZoom()
        onWheel:event=>{
            if(!inside)return
            const p=Ui.clamp((mouseX-view.x0)/view.span,0,1)
            const a=view.leftEdge,b=view.rightEdge
            const span=Ui.clamp((b-a)*(event.angleDelta.y>0?.77:1.3),Math.min(1,4/view.rows.length),1)
            const start=Ui.clamp(a+(b-a)*p-span*p,0,1-span)
            view.leftEdge=start;view.rightEdge=start+span
        }
        Rectangle {
            visible:pointer.inside
            x:pointer.inside?view.xpos(pointer.row[view.xKey]):0;y:view.y0
            width:1;height:view.high;color:Ui.alpha(Ui.text,.6)
        }
        Rectangle {
            visible:pointer.inside
            x:Ui.clamp(pointer.mouseX+12,1,Math.max(1,parent.width-width-2))
            y:Ui.clamp(pointer.mouseY-height-10,1,Math.max(1,parent.height-height-2))
            width:readout.implicitWidth+18;height:readout.implicitHeight+12;radius:4
            border.color:Ui.rim;color:Ui.head
            Txt {
                id:readout;anchors.centerIn:parent;numeric:true;size:11
                text:pointer.inside?Ui.fmt(pointer.row[view.xKey],3)+" "+view.xUnit+"   "+Ui.fmt(pointer.row[view.yKey],4)
                    +(view.second?" / "+Ui.fmt(pointer.row[view.second],4):"")+(view.third?" / "+Ui.fmt(pointer.row[view.third],4):"")+" "+view.unit:""
            }
        }
    }
}

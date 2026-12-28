import QtQuick
import Auralis
Rectangle {
    id:root;color:Ui.plot;clip:true
    property var readings:({})
    readonly property var rows:readings.waterfall||[]
    readonly property var bins:readings.waterfallHz||[]
    property real span:60
    property int index:-1
    property int probe:-1
    readonly property int x0:Ui.px(51)
    readonly property int y0:Ui.px(27)
    readonly property real h:Math.max(1,(height-y0-32)*.65)
    readonly property real w:Math.max(1,(width-x0-53)*.84)
    readonly property real dx:w*.16
    readonly property real dy:h*.51
    readonly property real selected:index<0?0:index/Math.max(1,rows.length-1)
    function depth(i){return i/Math.max(1,rows.length-1)}
    function level(db){return Ui.clamp((readings.waterfallPeak-db)/span,0,1)}
    function probeAt(x,y){
        if(!rows.length || !bins.length)return
        let best=Infinity,idx=0,k=0
        for(let r=0;r<rows.length;r++){
            let t=depth(r),u=(x-x0-t*dx)/w
            let j=Math.round(Ui.clamp(u,0,1)*(bins.length-1))
            let distance=Math.abs(y-y0-(1-t)*dy-h*level(rows[r].db[j]))+w*Math.max(0,-u,u-1)
            if(distance<best){best=distance;idx=r;k=j}
        }
        index=idx;probe=k
    }
    onReadingsChanged:{index=-1;probe=-1;plot.requestPaint()}
    onSpanChanged:plot.requestPaint()
    onVisibleChanged:if(visible)plot.requestPaint()
    onIndexChanged:plot.requestPaint()
    Connections {target:Ui;function onRimChanged(){plot.requestPaint()}
        function onAccentChanged(){plot.requestPaint()}}
    Canvas {
        id:plot;anchors.fill:parent
        onPaint:{
            const g=getContext("2d");g.reset()
            const n=root.rows.length,count=root.bins.length
            if(!n || count<2 || height<60)return
            let x=root.x0,y=root.y0+root.dy,w=root.w,h=root.h
            g.font=Ui.px(10)+"px 'Segoe UI'"
            g.textAlign="right";g.textBaseline="middle"
            g.lineWidth=1;g.fillStyle=Ui.muted;g.strokeStyle=Ui.hair
            for(let j=0;j<=4;++j){
                let ny=y+h*j/4
                g.beginPath();g.moveTo(x,ny);g.lineTo(x+w,ny);g.stroke()
                g.fillText(String(-root.span*j/4),x-7,ny)
            }
            g.fillText("dB",x-7,y-14)
            let first=root.bins[0],last=root.bins[count-1]
            g.textAlign="center";let prev=-100
            for(let f of [20,50,100,200,500,1000,2000,5000,10000,20000]) {
                let nx=x+Math.log(f/first)/Math.log(last/first)*w
                if(f>last || nx-prev<Ui.px(31))continue
                g.beginPath();g.moveTo(nx,y+h);g.lineTo(nx+root.dx,y+h-root.dy);g.stroke()
                g.fillText(f>=1000?String(f/1000)+"k":String(f),nx,y+h+14)
                prev=nx
            }
            g.textAlign="left"
            for(let j=0;j<=4;j++){
                let t=j/4,sx=x+t*root.dx,sy=y-t*root.dy+h
                g.beginPath();g.moveTo(sx,sy);g.lineTo(sx+w+4,sy);g.stroke()
                if(j%2===0 && (j!==2 || root.dy>42))
                    g.fillText(Ui.fmt(root.rows[Math.round(t*(n-1))].time*1000,0)+" ms",sx+w+6,sy)
            }
            for(let r=n-1;r>=-1;--r){
                if(r===-1 && root.index<0)break
                const active=r===-1,idx=active?root.index:r
                const values=root.rows[idx].db,t=root.depth(idx),sx=x+t*root.dx,sy=y-t*root.dy
                let prev=1
                g.beginPath()
                for(let k=0;k<count;++k){
                    const v=root.level(values[k])
                    let nx=sx+w*k/(count-1),ny=sy+h*v
                    if(k===0 || (!active && v>=1 && prev>=1))g.moveTo(nx,ny)
                    else g.lineTo(nx,ny)
                    prev=v
                }
                g.strokeStyle=active?Ui.amber:Ui.alpha(Ui.mix(Ui.blue,Ui.accent,t),.90-.45*t)
                g.lineWidth=active?2:1
                g.stroke()
                if(!active){
                    g.beginPath();g.moveTo(sx,sy+h)
                    for(let k=0;k<count;++k)g.lineTo(sx+w*k/(count-1),sy+h*root.level(values[k]))
                    g.lineTo(sx+w,sy+h);g.closePath()
                    g.fillStyle=Ui.alpha(Ui.plot,.38);g.fill()
                }
            }
            g.fillStyle=Ui.muted;g.textAlign="right"
            g.fillText("Hz",width-12,y+h+14)
        }
    }
    MouseArea {
        anchors.fill:parent;hoverEnabled:true
        onPositionChanged:e=>root.probeAt(e.x,e.y)
        onExited:{root.index=-1;root.probe=-1}
        onWheel:e=>root.span=Ui.clamp(root.span+(e.angleDelta.y>0?-12:12),24,120)
    }
    Txt {
        x:10;y:5;size:10;numeric:true;color:root.index>=0?Ui.amber:Ui.muted
        text:root.index>=0 && root.probe>=0 && root.rows[root.index]?
            Ui.fmt(root.rows[root.index].time*1000,1)+" ms   "+Ui.freq(root.bins[root.probe])+"   "+Ui.fmt(root.rows[root.index].db[root.probe]-root.readings.waterfallPeak,2)+" dB":
            Ui.t("滚轮调节范围","Scroll for range")+" · "+root.span+" dB"
    }
}

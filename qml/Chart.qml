import QtQuick
import QtQuick.Controls
import Auralis

Rectangle {
    id: chart
    color:Ui.plot;clip:true
    property alias kind:plot.kind
    property alias frozen:plot.frozen
    property alias gain:plot.gain
    property alias area:plot.area
    property alias available:plot.hasData
    property bool timeAxis:false
    property bool interactive:true
    property bool bandPicking:false
    property alias focusBand:plot.focusBand
    readonly property bool hasBand:kind==="heat" && !!(App.prefs.low || App.prefs.high)
    function bandY(hz) {
        if(kind!=="heat")return 0
        let size=plot.area,zoom=plot.focusBand,source=App.current.rate,l=App.prefs.low,h=App.prefs.high
        return plot.frequencyY(hz)
    }
    property bool allowSelection:true
    property bool showPlayhead:timeAxis
    property bool crosshair:App.prefs.crosshair
    property bool frequencyZoom:kind==="spectrum" || kind==="long" || kind==="psd" || kind==="diffSpectrum" || kind==="spectrogram" || kind==="loudness"
    property real viewStart:0
    property real viewEnd:1
    property real localBegin:0
    property real localEnd:1
    property string emptyText:App.compare.round?Ui.t("盲听期间已隐藏图表","Plots hidden during blind listening"):
         App.job.active ? Ui.jobName(App.job.type)+"  "+(App.job.progress||0)+"%" : Ui.t("暂无分析数据","No analysis data")
    readonly property real range:Math.max(1e-10,viewEnd-viewStart)
    readonly property real markL:mouse.selecting?Math.min(mouse.downU,mouse.u):App.from/Math.max(.0001,App.duration)
    readonly property real markR:mouse.selecting?Math.max(mouse.downU,mouse.u):App.to/Math.max(.0001,App.duration)
    readonly property bool hovering:mouse.containsMouse && mouse.inside && plot.hasData
    property var info:({})
    signal viewRequest(real left,real right)
    signal readout(var data)
    signal doubleRequest()
    function stageMeter() {return plot.stageMeter()}
    function refreshCursor() {
        if(hovering && !mouse.panning && !mouse.selecting) {
            info=plot.cursor(mouse.mouseX,mouse.mouseY)
            readout(info)
        }
    }
    onKindChanged:{localBegin=0;localEnd=1}
    Connections {
        target:App
        enabled:chart.hovering && !chart.frozen && !chart.timeAxis && App.status===1
        function onMetersChanged(){chart.refreshCursor()}
    }
    function toX(t) {return plot.area.x+(t-viewStart)/range*plot.area.width}
    function zoomBy(factor,anchor) {
        if(!timeAxis && !frequencyZoom) {plot.gain=Ui.clamp(plot.gain/factor,.25,24);return}
        let left=timeAxis?viewStart:localBegin
        let right=timeAxis?viewEnd:localEnd
        let next=Ui.clamp((right-left)*factor,timeAxis?Math.min(.1,16/Math.max(1,(App.current.rate||48000)*App.duration)):.015,1)
        let from=Ui.clamp(left+anchor*(right-left-next),0,1-next)
        if(timeAxis)chart.viewRequest(from,from+next)
        else {localBegin=from;localEnd=from+next}
    }
    function resetZoom() {
        if(timeAxis)chart.viewRequest(0,1)
        localBegin=0;localEnd=1;plot.gain=1
    }
    SignalPlot {
        id:plot;anchors.fill:parent
        begin:chart.timeAxis?chart.viewStart:chart.frequencyZoom?chart.localBegin:0
        end:chart.timeAxis?chart.viewEnd:chart.frequencyZoom?chart.localEnd:1
    }
    Rectangle {
        visible:chart.timeAxis && chart.allowSelection && chart.markR>chart.markL && chart.markR>chart.viewStart && chart.markL<chart.viewEnd
        readonly property bool dragBand:mouse.selecting && mouse.rectangular
        readonly property real upper:chart.hasBand?chart.bandY(App.prefs.high || (App.report.rate||App.current.rate||48000)/2):0
        readonly property real lower:chart.hasBand?chart.bandY(App.prefs.low||0):0
        y:dragBand?Math.min(mouse.downY,mouse.boundY):chart.hasBand?upper:plot.area.y
        height:dragBand?Math.abs(mouse.downY-mouse.boundY):chart.hasBand?Math.max(1,lower-upper):plot.area.height
        x:chart.toX(Math.max(chart.markL,chart.viewStart));width:Math.max(0,chart.toX(Math.min(chart.markR,chart.viewEnd))-x)
        color:Ui.alpha(Ui.accent,.17);border.color:Ui.alpha(Ui.accent,.88)
    }
    Repeater {
        model:chart.timeAxis && chart.allowSelection?App.markers:[]
        delegate:Rectangle {
            required property var modelData
            x:chart.toX(modelData.from/Math.max(.0001,App.duration))
            visible:x>=plot.area.x && x<=plot.area.x+plot.area.width
            y:plot.area.y;width:1;height:plot.area.height;color:Ui.amber
            Rectangle {width:6;height:6;x:-2;rotation:45;color:Ui.amber}
        }
    }
    Rectangle {
        visible:chart.showPlayhead && App.duration>0 && x>=plot.area.x && x<=plot.area.x+plot.area.width
        y:plot.area.y;height:plot.area.height;x:chart.toX(App.position/Math.max(.0001,App.duration))
        width:1;color:Ui.light?"#193247":"#ecf4f9"
        Rectangle {x:-3;y:-3;width:7;height:5;radius:1;color:parent.color}
    }
    Rectangle {visible:chart.hovering && chart.crosshair;x:Math.round(mouse.mouseX);y:plot.area.y; width:1;height:plot.area.height;color:Ui.alpha(Ui.ink,.55)}
    Rectangle {visible:chart.hovering && chart.crosshair;y:Math.round(mouse.mouseY);x:plot.area.x;height:1;width:plot.area.width;color:Ui.alpha(Ui.ink,.32)}
    Rectangle {
        visible:chart.hovering && chart.crosshair && !!chart.info.label && !mouse.selecting
        x:Ui.clamp(mouse.mouseX+15+width<chart.width?mouse.mouseX+13:mouse.mouseX-width-13,3,chart.width-width-3)
        y:Ui.clamp(mouse.mouseY-32,3,chart.height-height-3)
        height:25;width:Math.min(chart.width-6,read.implicitWidth+17)
        radius:3;color:Ui.head;border.color:Ui.rim
        Txt {id:read;anchors.centerIn:parent;width:parent.width-10;horizontalAlignment:Text.AlignHCenter;numeric:true;size:11;color:Ui.ink;text:chart.info.label||""}
    }
    Txt {
        visible:!plot.hasData;anchors.centerIn:parent;text:chart.emptyText;size:12;color:Ui.muted
    }
    MouseArea {
        id:mouse;anchors.fill:parent;enabled:chart.interactive
        hoverEnabled:true;preventStealing:pressed
        acceptedButtons:Qt.LeftButton|Qt.RightButton|Qt.MiddleButton
        cursorShape:panning?Qt.ClosedHandCursor:inside?Qt.CrossCursor:Qt.ArrowCursor
        readonly property bool inside:mouseX>=plot.area.x && mouseX<=plot.area.x+plot.area.width && mouseY>=plot.area.y && mouseY<=plot.area.y+plot.area.height
        readonly property real frac:Ui.clamp((mouseX-plot.area.x)/Math.max(1,plot.area.width),0,1)
        readonly property real u:chart.viewStart+frac*chart.range
        property bool selecting:false
        property bool rectangular:false
        readonly property real boundY:Ui.clamp(mouseY,plot.area.y,plot.area.y+plot.area.height)
        property real downY:0
        property bool panning:false
        property real downU:0
        property real downX:0
        property real downStart:0
        property real downRange:1
        onPressed: event=>{
            downX=mouseX;downU=u;downY=boundY
            rectangular=chart.kind==="heat" && (chart.bandPicking || !!(event.modifiers&Qt.ShiftModifier))
            downStart=chart.timeAxis?chart.viewStart:chart.localBegin
            downRange=chart.timeAxis?chart.range:chart.localEnd-chart.localBegin
            panning=(event.button===Qt.RightButton || event.button===Qt.MiddleButton || (event.modifiers&Qt.ControlModifier)) && (chart.timeAxis || chart.frequencyZoom)
            selecting=chart.timeAxis && chart.allowSelection && !panning && inside
        }
        onReleased: event=>{
            if(selecting) {
                if(Math.abs(mouseX-downX)<4)App.seek(u*App.duration)
                else {
                    App.selectRange(downU*App.duration,u*App.duration)
                    if(rectangular && Math.abs(downY-boundY)>3) {
                        let a=plot.frequencyAt(downY),b=plot.frequencyAt(boundY)
                        App.selectBand(Math.floor(Math.min(a,b)),Math.ceil(Math.max(a,b)))
                    }
                }
            } else if(event.button===Qt.RightButton && Math.abs(mouseX-downX)<4)chart.resetZoom()
            selecting=false;panning=false
        }
        onCanceled:{selecting=false;panning=false}
        onDoubleClicked: event=>{
            if(chart.timeAxis && chart.allowSelection)App.seek(u*App.duration)
            else chart.doubleRequest()
        }
        onPositionChanged: {
            if(panning) {
                let left=Ui.clamp(downStart-(mouseX-downX)/plot.area.width*downRange,0,1-downRange)
                if(chart.timeAxis)chart.viewRequest(left,left+downRange)
                else {chart.localBegin=left;chart.localEnd=left+downRange}
            }
            if(inside && plot.hasData) {
                chart.info=plot.cursor(mouseX,mouseY)
                chart.readout(chart.info)
            }
        }
        onWheel: event=>{
            Qt.callLater(chart.refreshCursor)
            if(event.modifiers&Qt.ShiftModifier)plot.gain=Ui.clamp(plot.gain*(event.angleDelta.y>0?1.35:.74),.25,80)
            else chart.zoomBy(event.angleDelta.y>0?.7:1.428571,frac)
            event.accepted=true
        }
    }
}

import QtQuick
import QtQuick.Layouts
import Auralis

ScrollColumn {
    id:pane
    readonly property var readings:App.spatial
    readonly property var s:readings.spatial||({})
    readonly property var speakers:readings.speakerChannels||[]
    readonly property var pairs:readings.channelPairs||[]
    readonly property var path:readings.energyPath||[]
    readonly property bool ambi:(s.model||"").startsWith("AmbiX")
    property int view:0
    property int channel:0
    onReadingsChanged:{channel=0;map.requestPaint();matrix.requestPaint()}
    Connections {
        target:Ui
        function onRimChanged(){map.requestPaint();matrix.requestPaint()}
        function onAccentChanged(){map.requestPaint();matrix.requestPaint()}
    }
    RowLayout {
        Layout.fillWidth:true
        Section {Layout.fillWidth:true;text:pane.ambi?"AmbiX · ACN / SN3D":Ui.t("声道能量重心","Channel energy centroid")
            hint:pane.s.assumedLayout?Ui.t("推定布局","Layout assumed"):App.current.layout||""}
        Btn {
            visible:App.current.channels===4;flat:true
            text:Ui.t("按 AmbiX 分析","Interpret as AmbiX");active:!!App.prefs.ambix
            enabled:!App.job.active
            tip:"ACN / SN3D  ·  W Y Z X"
            onClicked:{App.setting("ambix",!App.prefs.ambix);App.analyzeNow(false,true)}
        }
    }
    Txt {
        visible:!pane.speakers.length;Layout.fillWidth:true;wrapMode:Text.Wrap;color:Ui.muted
        text:Ui.t("空间分析需要多声道源，并将离线声道设置为全部。","Select all channels for offline analysis of a multi-channel source.")
    }
    Btn {
        visible:App.current.channels>=2 && !pane.speakers.length
        text:Ui.t("分析全部声道","Analyze all channels");enabled:!App.job.active
        onClicked:{App.setting("analysisChannel",0);App.analyzeNow(false,true)}
    }
    RowLayout {
        visible:!!pane.speakers.length
        Layout.fillWidth:true;spacing:16
        Rectangle {
            Layout.preferredWidth:Math.min(330,pane.width*.42);Layout.preferredHeight:pane.view===1?184:224
            color:Ui.plot;radius:5
            Canvas {
                id:map;anchors.fill:parent
                onPaint:{
                    const g=getContext("2d");g.reset()
                    const x=width/2,y=height/2,r=Math.min(x,y)-26
                    if(r<8)return
                    g.lineWidth=1;g.strokeStyle=Ui.rim
                    for(let n=1;n<=3;++n){g.beginPath();g.arc(x,y,r*n/3,0,Math.PI*2);g.stroke()}
                    g.beginPath();g.moveTo(x-r,y);g.lineTo(x+r,y);g.moveTo(x,y-r);g.lineTo(x,y+r);g.stroke()
                    g.font=Ui.px(10)+"px 'Segoe UI'"
                    g.textAlign="center";g.textBaseline="middle"
                    if(pane.ambi || !pane.speakers.some(p=>p.located && p.azimuth===0 && p.elevation===0)){
                        g.fillStyle=Ui.muted;g.fillText("0°",x,y-r-13)
                    }
                    for(const p of pane.speakers){
                        if(!p.located)continue
                        g.fillStyle=p.up>0?Ui.blue:Ui.text
                        g.beginPath();g.arc(x-p.left*r,y-p.front*r,2+Math.sqrt(p.energyPercent)*.46,0,Math.PI*2);g.fill()
                        g.fillText(p.name,x-p.left*(r+15),y-p.front*(r+14))
                    }
                    const points=pane.path
                    let prev=null
                    for(let j=0;j<points.length;++j){
                        let p=points[j]
                        if(p.front===undefined){prev=null;continue}
                        if(prev){
                            g.strokeStyle=Ui.alpha(Ui.accent,.15+.7*j/points.length);g.lineWidth=1.6
                            g.beginPath();g.moveTo(x-prev.left*r,y-prev.front*r);g.lineTo(x-p.left*r,y-p.front*r);g.stroke()
                        }
                        prev=p
                    }
                    const s=pane.s
                    if(s.front!==undefined){
                        g.strokeStyle=Ui.amber;g.lineWidth=2;g.fillStyle=Ui.amber
                        g.beginPath();g.moveTo(x,y);g.lineTo(x-s.left*r,y-s.front*r);g.stroke()
                        g.beginPath();g.arc(x-s.left*r,y-s.front*r,4,0,Math.PI*2);g.fill()
                    }
                }
            }
        }
        ColumnLayout {
            Layout.fillWidth:true;spacing:pane.view===1?6:10
            Repeater {
                model:[[Ui.t("方位 · 左正","Azimuth · +L"),"azimuthDeg","°"],[Ui.t("仰角","Elevation"),"elevationDeg","°"],
                    [Ui.t("有效声道数","Effective channels"),"effectiveChannels",""],
                    [Ui.t("集中度","Concentration"),"concentration",""]].concat(pane.ambi?
                    [[Ui.t("扩散度","Diffuseness"),"diffuseness",""]]:
                    [[Ui.t("环绕能量","Surround"),"surroundPercent","%"],[Ui.t("高度能量","Height"),"heightPercent","%"],["LFE","lfePercent","%"]])
                Pair {required property var modelData;Layout.fillWidth:true;label:modelData[0];value:Ui.unit(pane.s[modelData[1]],modelData[2],modelData[2]?2:3)}
            }
        }
    }
    RowLayout {
        visible:!!pane.speakers.length;Layout.fillWidth:true
        Choice {
            Layout.preferredWidth:183
            model:Ui.en?["Channel energy","Correlation matrix","Channel pairs","Octave energy","Energy trajectory"]:["声道能量","相关矩阵","声道对","倍频带能量","能量轨迹"]
            selectedIndex:pane.view;onActivated:i=>pane.view=i
        }
        Choice {visible:pane.view===3;model:pane.speakers.map(p=>p.name);selectedIndex:pane.channel;onActivated:i=>pane.channel=i}
        Item {Layout.fillWidth:true}
        Txt {
            size:11;color:Ui.muted;Layout.maximumWidth:pane.width*.49
            text:pane.view===4?Ui.t("前 / 左 / 上","Front / Left / Up"):pane.view===1?"−1    ·    0    ·    +1":
                pane.view===3?Ui.t("分窗估计","Sampled windows"):Ui.t("全时段统计","All samples")
        }
    }
    MetricTable {
        visible:!!pane.speakers.length && (pane.view===0 || pane.view===2)
        Layout.fillWidth:true;Layout.preferredHeight:Math.min(360,Math.max(108,(count+1)*rowHeight+5))
        model:pane.view===2?pane.pairs:pane.speakers
        columns:pane.view===2?["pair","correlation","balanceDb"]:["name","rms","energyPercent","azimuth","elevation"]
        titles:pane.view===2?[Ui.t("声道对","Pair"),Ui.t("相关系数","Correlation"),"B / A · dB"]:
               [Ui.t("声道","Channel"),"RMS · dBFS",Ui.t("能量 %","Energy %"),Ui.t("方位 °","Azimuth °"),Ui.t("仰角 °","Elevation °")]
    }
    Rectangle {
        visible:pane.view===1 && !!pane.speakers.length;color:Ui.plot
        Layout.fillWidth:true;Layout.preferredHeight:Math.min(width,Math.max(212,pane.speakers.length*25+60))
        Canvas {
            id:matrix;anchors.fill:parent
            readonly property int n:pane.speakers.length
            readonly property real step:Math.min((height-51)/Math.max(1,n),(width-64)/Math.max(1,n))
            readonly property real x0:(width-step*n)/2+13
            function cell(a,b){
                if(a===b)return 1
                const i=Math.min(a,b),j=Math.max(a,b)
                return pane.pairs[i*(2*n-i-1)/2+j-i-1]?.correlation
            }
            onVisibleChanged:if(visible)requestPaint()
            onPaint:{
                const g=getContext("2d");g.reset()
                if(step<=0)return
                g.font=Math.min(Ui.px(11),Math.max(8,step*.46))+"px 'Segoe UI'"
                g.textAlign="center";g.textBaseline="middle"
                for(let a=0;a<n;++a){
                    g.fillStyle=Ui.muted
                    const label=step>23?pane.speakers[a].name:String(a+1)
                    g.fillText(label,x0+step*(a+.5),13);g.fillText(label,x0-18,24+step*(a+.5))
                    for(let b=0;b<n;++b){
                        const v=cell(a,b),x=x0+step*b,y=24+step*a
                        g.fillStyle=isFinite(v)?Ui.mix(Ui.head,v<0?Ui.red:Ui.accent,.08+.87*Math.abs(v)):Ui.panel
                        g.fillRect(x,y,step-1,step-1)
                        if(step>=38){g.fillStyle=isFinite(v) && Math.abs(v)>.64?Ui.base:Ui.ink;g.fillText(Ui.fmt(v,2),x+step*.5,y+step*.5)}
                    }
                }
            }
        }
        MouseArea {
            id:probe;anchors.fill:parent;hoverEnabled:true
            readonly property int a:Math.floor((mouseY-24)/matrix.step)
            readonly property int b:Math.floor((mouseX-matrix.x0)/matrix.step)
            Txt {
                anchors.bottom:parent.bottom;anchors.bottomMargin:4;anchors.horizontalCenter:parent.horizontalCenter
                text:probe.containsMouse && pane.speakers[probe.a] && pane.speakers[probe.b]?
                    pane.speakers[probe.a].name+" / "+pane.speakers[probe.b].name+"    "+Ui.fmt(matrix.cell(probe.a,probe.b),6):""
                numeric:true;size:11
            }
        }
    }
    Trace {
        visible:pane.view>=3 && !!pane.speakers.length
        Layout.fillWidth:true;Layout.preferredHeight:198
        rows:pane.view===3?(pane.readings.channelBands||[]).filter(p=>p.channel===pane.channel+1):pane.path
        xKey:pane.view===3?"hz":"time";xUnit:pane.view===3?"Hz":"s"
        yKey:pane.view===3?"bandPercent":"front";second:pane.view===4?"left":"";third:pane.view===4?"up":""
        unit:pane.view===3?"%":"";floorValue:pane.view===3?0:-1;ceilingValue:pane.view===3?100:1
        markers:pane.view===3
        onXKeyChanged:resetZoom()
    }
}

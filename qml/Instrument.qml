import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import Auralis

Box {
    id:scope
    property string kind:"spectrum"
    property bool detached:false
    property bool maximized:false
    property bool frozen:false
    property bool globalFreeze:false
    property bool dragEnabled:false
    property bool canClose:false
    property var held:({})
    readonly property bool stopped:frozen || globalFreeze
    readonly property var m:App.compare.round?{}:stopped?held:App.meters
    readonly property bool numeric:["peak","rms","correlation","balance","width","crest","dc","clips","pitch"].includes(kind)
    readonly property bool small:width<370
    readonly property var descriptions:{
        "spectrum":Ui.freq(m.dominant)+"   "+Ui.db(m.dbAtPeak)+" dB",
        "spectrogram":App.prefs.historySec+" s","scope":App.prefs.scopeMs+" ms",
        "phase":(m.correlation>=0?"+":"")+Ui.fmt(m.correlation,2),
        "loudness":Ui.db(m.lufs)+" LUFS","rta":"1/"+App.prefs.octaves+" oct",
        "vu":"0 VU = −18 dBFS"
    }
    signal chooseKind(string name)
    signal expand()
    signal floatOut()
    signal dragMoved(real x,real y)
    signal dragFinished(real x,real y)
    signal dragCancelled()
    signal dockAction(string side)
    onStoppedChanged:if(stopped)held=Ui.copy(App.meters)
    function list(anchor) {
        let options=[]
        for(let i=0;i<Ui.instruments.length;i++) {
            let item=Ui.instruments[i]
            options.push({text:Ui.instrumentNames[i],icon:scope.kind===item?"check":"",run:()=>scope.chooseKind(item)})
        }
        localMenu.show(anchor,options)
    }
    function more(anchor) {
        let w=Ui.shell,actions=[
            w.act(Ui.t("放大","Zoom in"),"zoom-in",()=>chart.zoomBy(.66,.5)),
            w.act(Ui.t("缩小","Zoom out"),"zoom-out",()=>chart.zoomBy(1.5,.5)),
            w.act(Ui.t("重置缩放","Reset zoom"),"rotate-ccw",()=>chart.resetZoom())]
        actions.push({})
        if(!detached) {
            actions.push(w.act(Ui.t("添加标签","Add tab"),"layers",()=>scope.dockAction("tab")))
            actions.push(w.act(Ui.t("向右拆分","Split right"),"columns-2",()=>scope.dockAction("right")))
            actions.push(w.act(Ui.t("向下拆分","Split below"),"rows-2",()=>scope.dockAction("bottom")))
            actions.push(w.act(Ui.t("移至独立窗口","Move to window"),"external-link",()=>scope.floatOut()))
            actions.push(w.act(Ui.t("关闭当前仪表","Close meter"),"x",()=>scope.dockAction("close"),"",scope.canClose))
        } else actions.push(w.act(Ui.t("停靠至实时工作区","Dock in live workspace"),"panels-top-left",()=>scope.dockAction("return")))
        actions.push({})
        actions.push(w.act(Ui.t("保存为 PNG","Save PNG"),"camera",()=>w.snapshot(scope)))
        actions.push(w.act(kind==="spectrum"?Ui.t("导出频谱…","Export spectrum…"):Ui.t("导出仪表数据…","Export meter data…"),"download",()=>{
            const ticket=chart.stageMeter()
            if(ticket)w.saveAs(kind==="spectrum"?"spectrum":"meter","",{frame:ticket,kind:scope.kind})
        },"",!App.compare.round && chart.available))
        actions.push(w.act(Ui.t("仪表设置","Instrument settings"),"settings-2",()=>w.openSettings(2)))
        localMenu.show(anchor,actions)
    }
    PopupList {id:localMenu;parent:Overlay.overlay;implicitWidth:205}
    ColumnLayout {
        anchors.fill:parent;anchors.margins:1;spacing:0
        Rectangle {
            color:Ui.head;Layout.fillWidth:true;Layout.preferredHeight:35
            RowLayout {
                anchors.fill:parent;anchors.leftMargin:scope.dragEnabled?5:10;anchors.rightMargin:6;spacing:2
                Item {
                    visible:scope.dragEnabled
                    Layout.preferredWidth:15;Layout.fillHeight:true
                    Icon {anchors.centerIn:parent;name:"grip-vertical";side:14;ink:drag.containsMouse?Ui.accent:Ui.dim}
                    MouseArea {
                        id:drag;anchors.fill:parent;hoverEnabled:true;cursorShape:pressed?Qt.ClosedHandCursor:Qt.OpenHandCursor
                        property point origin
                        property bool moving:false
                        preventStealing:true
                        onPressed:{origin=Qt.point(mouseX,mouseY);moving=false}
                        onPositionChanged:if(pressed) {
                            if(!moving && Math.abs(origin.x-mouseX)+Math.abs(origin.y-mouseY)>5)moving=true
                            if(moving){let p=mapToItem(null,mouseX,mouseY);scope.dragMoved(p.x,p.y)}
                        }
                        onReleased:if(moving){let p=mapToItem(null,mouseX,mouseY);scope.dragFinished(p.x,p.y);moving=false}
                        onCanceled:{moving=false;scope.dragCancelled()}
                        Tip {visible:drag.containsMouse && !drag.pressed;text:Ui.t("拖至标题交换，中央合并，边缘拆分，外部浮动","Drop on header to swap, center to stack, edge to split, outside to float")}
                    }
                }
                Btn {
                    id:titleBtn
                    Layout.preferredWidth:Math.min(implicitWidth,Math.max(70,scope.width-104))
                    implicitWidth:caption.implicitWidth+36
                    flat:true;implicitHeight:26;onClicked:scope.list(this)
                    contentItem:RowLayout {
                        spacing:5
                        Txt {id:caption;Layout.fillWidth:true;strong:true;color:Ui.ink;text:Ui.instrumentNames[Ui.instruments.indexOf(scope.kind)]||"FFT";size:12}
                        Icon {name:"chevron-down";side:12}
                        Item {Layout.preferredWidth:1}
                    }
                }
                Item {Layout.fillWidth:true}
                RowLayout {
                    visible:scope.width>(App.prefs.overlay?790:660) && scope.kind==="spectrum";spacing:6
                    Rectangle {width:14;height:2;color:Ui.accent}
                    Txt {text:Ui.channels[App.prefs.channel];size:11;color:Ui.muted}
                    Rectangle {visible:App.prefs.hold;Layout.leftMargin:7;width:14;height:2;color:Ui.amber}
                    Txt {visible:App.prefs.hold;text:Ui.t("峰值保持","Peak hold");size:11;color:Ui.muted}
                    Rectangle {visible:App.prefs.overlay>0;Layout.leftMargin:7;width:14;height:2;color:Ui.violet}
                    Txt {visible:App.prefs.overlay>0;text:App.prefs.overlay===1?"R":Ui.t("原始","Raw");size:11;color:Ui.muted}
                    Line {vertical:true;Layout.leftMargin:7;Layout.rightMargin:8;Layout.preferredHeight:13;color:Ui.rim}
                }
                Txt {
                    visible:scope.width>(scope.kind==="spectrum"?475:350) && text!==""
                    text:scope.descriptions[scope.kind]||"";numeric:true;color:scope.kind==="spectrum"?Ui.accent:Ui.muted;size:11
                    Layout.rightMargin:9
                }
                Btn {glyph:scope.stopped?"play":"pause";flat:true;active:scope.stopped;iconSize:13;implicitHeight:24;implicitWidth:24;tip:Ui.t("冻结 / 恢复","Freeze / resume");onClicked:scope.frozen=!scope.frozen;enabled:!scope.globalFreeze}
                Btn {visible:scope.detached;glyph:"panels-top-left";flat:true;iconSize:14;implicitHeight:24;implicitWidth:25;tip:Ui.t("停靠至实时工作区","Dock in live workspace");onClicked:scope.dockAction("return")}
                Btn {visible:scope.width>470 && !scope.detached;glyph:"external-link";flat:true;iconSize:14;implicitHeight:24;implicitWidth:25;tip:Ui.t("浮动窗口","Float");onClicked:scope.floatOut()}
                Btn {glyph:scope.maximized?"minimize-2":"maximize-2";flat:true;iconSize:14;implicitHeight:24;implicitWidth:24;tip:Ui.t("最大化 / 恢复","Maximize / restore");onClicked:scope.expand()}
                Btn {glyph:"ellipsis";flat:true;iconSize:15;implicitHeight:24;implicitWidth:24;tip:Ui.t("更多","More");onClicked:scope.more(this)}
            }
        }
        Line {Layout.fillWidth:true;color:Ui.hair}
        Item {
            Layout.fillWidth:true;Layout.fillHeight:true;clip:true
            Chart {
                id:chart;anchors.fill:parent;kind:scope.kind;visible:!scope.numeric
                frozen:scope.stopped
                crosshair:!["vu","phase","waterfall","surface"].includes(kind) && App.prefs.crosshair
                onDoubleRequest:scope.expand()
                emptyText:App.compare.round?Ui.t("盲听中","Blind trial"):App.current.type ? Ui.t("等待音频信号","Waiting for signal"):Ui.t("从左侧打开音频","Open audio from Sources")
            }
            Loader {
                anchors.fill:parent;active:scope.numeric
                sourceComponent:Component {
                    Rectangle {
                        color:Ui.plot
                        property var map:{
                          "peak":[Ui.db(scope.m.peak,2),"dBFS"],"rms":[Ui.db(scope.m.rms,2),"dBFS"],
                          "correlation":[Ui.fmt(scope.m.correlation,3),"L / R"],"balance":[Ui.db(scope.m.balance,2),"dB  R − L"],
                          "width":[Ui.fmt(scope.m.width,1),"%"],"crest":[Ui.db(scope.m.crest,2),"dB"],
                          "dc":[Ui.fmt(100*scope.m.dcL,4)+"  "+Ui.fmt(100*scope.m.dcR,4),"% FS  L / R"],
                          "clips":[scope.m.clips===undefined?"—":String(scope.m.clips),Ui.t("满幅采样点","Full-scale samples")],
                          "pitch":[scope.m.note||"—",Ui.freq(scope.m.pitch)]
                        }
                        property var pair: map[scope.kind]||["—",""]
                        ColumnLayout {
                            anchors.centerIn:parent;width:parent.width*.86;spacing:9
                            Txt {Layout.alignment:Qt.AlignHCenter;Layout.maximumWidth:parent.width;text:parent.parent.pair[0];numeric:true;size:Math.max(18,Math.min(44,parent.parent.height*.28,parent.width/(text.length*.62+1)));color:scope.kind==="clips" && scope.m.clips?Ui.red:Ui.accent}
                            Txt {Layout.alignment:Qt.AlignHCenter;text:parent.parent.pair[1];size:12;color:Ui.muted}
                            Correlation {visible:scope.kind==="correlation";Layout.fillWidth:true;value:scope.m.correlation||0}
                            Repeater {
                                model:["peak","rms","balance"].includes(scope.kind)?["L","R"]:[]
                                Level {required property string modelData;Layout.fillWidth:true;channel:modelData;db:scope.m[(scope.kind==="rms"?"rms":"peak")+modelData]??-180;rms:scope.m["rms"+modelData]??-180;tall:true}
                            }
                        }
                    }
                }
            }
            RowLayout {
                visible:scope.kind==="vu"
                anchors.fill:parent;spacing:0
                Repeater {model:["L","R"];Item{required property string modelData;Layout.fillWidth:true;Layout.fillHeight:true;Txt {anchors.horizontalCenter:parent.horizontalCenter;y:parent.height*.55;text:modelData+"    "+Ui.db(scope.m["vu"+modelData])+" dB";numeric:true;size:11;color:Ui.muted}}}
            }
        }
        Rectangle {
            visible:scope.kind==="phase";Layout.fillWidth:true;Layout.preferredHeight:28;color:Ui.plot
            Correlation {anchors.fill:parent;anchors.leftMargin:17;anchors.rightMargin:17;value:scope.m.correlation||0}
        }
    }

}

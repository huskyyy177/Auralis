import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import Auralis
Item {
    id:work
    property real startPos:0
    property real endPos:1
    property int kindIndex:Ui.clamp(App.layouts["3"]?.kind||0,0,Ui.offlineKinds.length-1)
    property real split:Ui.clamp(App.layouts["3"]?.split??.38,.22,.72)
    property string sourceId:App.current.id||""
    property string hoverText:""
    property var toolData:({})
    property bool beats:false
    property bool boxSelect:false
    property bool bandZoom:false
    readonly property bool hasBand:!!(App.prefs.low || App.prefs.high)
    readonly property bool timeDetail:kind==="heat" && span<.995 && !!App.report.frames && span*App.report.frames<=3145728
    readonly property string kind:Ui.offlineKinds[kindIndex]
    readonly property bool linked:["heat","mel","cqt","morlet","loudnessTimeline","psrTimeline","energy","flux","contour","pitchTrack","multi","stereoCorr","stereoWidth","activity"].includes(kind)
    readonly property bool multiscale:kind==="cqt" || kind==="morlet"
    function request(){if(multiscale && App.report.frames && !App.job.active)App.requestScales()}
    Connections {target:App;function onReportChanged(){Qt.callLater(work.request);if(work.span<.995)fetch.restart()}}
    onKindChanged:fetch.restart()
    onMultiscaleChanged:Qt.callLater(request)
    Component.onCompleted:Qt.callLater(request)
    readonly property bool compact:width<795
    readonly property bool tight:width<650
    readonly property var d:App.report
    readonly property real span:Math.max(.0000001,endPos-startPos)
    function view(a,b) {
        const min=16/Math.max(16,App.duration*(App.current.rate||48000))
        let w=Ui.clamp(b-a,min,1)
        startPos=Ui.clamp(a,0,1-w);endPos=startPos+w
        fetch.restart()
    }
    function fit(){
        if(App.to>App.from && App.duration>0)view(App.from/App.duration,App.to/App.duration)
    }
    onSourceIdChanged:{view(0,1);hoverText="";bandZoom=false}
    onHasBandChanged:if(!hasBand)bandZoom=false
    function persist(){if(Ui.shell)Ui.shell.saveLayout({kind:kindIndex,split:split})}
    Connections {
        target:Ui.shell
        function onSyncLayout(){let obj=App.layouts["3"]||{};work.kindIndex=Ui.clamp(obj.kind??0,0,Ui.offlineKinds.length-1);work.split=Ui.clamp(obj.split??.38,.22,.72)}
    }
    Timer {
        id:fetch;interval:95
        onTriggered:{
            let length=work.span*(work.d.length||App.duration),from=work.startPos*(work.d.length||App.duration)
            if(work.timeDetail)App.refine(from,length)
            else {App.refine(0,0);if(work.span<.999)App.zoom(from,length)}
        }
    }
    ColumnLayout {
        anchors.fill:parent;spacing:6
        Box {
            Layout.fillWidth:true;Layout.preferredHeight:44
            RowLayout {
                anchors.fill:parent;anchors.leftMargin:10;anchors.rightMargin:9;spacing:4
                Btn {primary:true;glyph:"activity";text:Ui.t("分析整曲","Analyze");enabled:!App.job.active && !Ui.live(App.current) && !!App.current.type;tip:"F5";onClicked:App.analyzeNow(false,true)}
                Line {vertical:true;Layout.leftMargin:5;Layout.rightMargin:4;color:Ui.rim}
                Btn {glyph:"zoom-in";flat:true;tip:Ui.t("放大","Zoom in");onClicked:wave.zoomBy(.5,.5)}
                Btn {glyph:"zoom-out";flat:true;tip:Ui.t("缩小","Zoom out");onClicked:wave.zoomBy(2,.5)}
                Btn {glyph:"scan-search";flat:true;tip:Ui.t("缩放至选区","Fit selection");enabled:App.to>App.from;onClicked:work.fit()}
                Btn {glyph:"maximize";flat:true;tip:Ui.t("适合整曲","Fit track");onClicked:work.view(0,1)}
                Txt {visible:!work.compact;text:Ui.fmt(1/work.span,1)+"×";numeric:true;color:Ui.muted;size:11}
                Item {Layout.fillWidth:true}
                Btn {glyph:"scan-line";text:work.compact?"":Ui.t("精确选区","Select");flat:true;tip:Ui.t("输入时间或采样点","Enter time or frame numbers");onClicked:Ui.shell.openDialog("range")}
                Btn {glyph:"bookmark-plus";flat:true;tip:Ui.t("将当前区域添加到标记","Save selection as marker");onClicked:Ui.shell.openDialog("marker")}
                Btn {glyph:"bookmark";visible:!work.tight;flat:true;tip:Ui.t("标记区域测量","Marked ranges");onClicked:Ui.shell.markedRanges()}
                Btn {glyph:"repeat";text:work.tight?"":"A–B";active:App.looping;flat:true;enabled:App.to>App.from || App.looping;tip:Ui.t("循环所选片段","Loop selection");onClicked:if(App.looping)App.setLoop(-1,-1,false);else {App.setLoop(App.from,App.to,true);App.play()}}
                Btn {glyph:"download";text:work.compact?"":Ui.t("报告","Report");enabled:!!work.d.frames;onClicked:Ui.shell.saveAs("report")}
                Btn {glyph:"file-audio";tip:Ui.t("导出音频","Render audio");onClicked:Ui.shell.openDialog("render")}
            }
        }
        Item {
            id:views;Layout.fillWidth:true;Layout.fillHeight:true
            Box {
                id:top
                width:parent.width;height:Math.max(84,Math.round((views.height-6)*work.split))
                ColumnLayout {
                    anchors.fill:parent;anchors.margins:1;spacing:0
                    RowLayout {
                        Layout.fillWidth:true;Layout.preferredHeight:34;Layout.leftMargin:11;Layout.rightMargin:8;spacing:9
                        Icon {name:"audio-waveform";side:15;ink:Ui.accent}
                        Txt {text:Ui.t("波形","Waveform");color:Ui.ink;strong:true}
                        Txt {text:Ui.title(App.current);Layout.fillWidth:true;color:Ui.muted;size:11}
                        Txt {visible:work.width>720;text:Ui.rate(work.d.rate);size:11;numeric:true;color:Ui.dim}
                        Btn {glyph:"activity";text:Ui.t("节拍","Beats");flat:true;active:work.beats;implicitHeight:25;enabled:!!App.details.beats?.length;onClicked:work.beats=!work.beats}
                        Btn {glyph:"camera";flat:true;implicitWidth:24;implicitHeight:25;iconSize:14;onClicked:Ui.shell.snapshot(top)}
                    }
                    Line {Layout.fillWidth:true}
                    Chart {
                        id:wave
                        Layout.fillWidth:true;Layout.fillHeight:true
                        kind:"wave";timeAxis:true;viewStart:work.startPos;viewEnd:work.endPos
                        onViewRequest:(a,b)=>work.view(a,b)
                        onReadout:data=>{work.hoverText=data.label||"";work.toolData=data}
                        Repeater {
                            model:work.beats?(App.details.beats||[]).filter(t=>t>work.startPos*App.duration && t<work.endPos*App.duration).slice(0,500):[]
                            Rectangle {required property real modelData;x:wave.toX(modelData/Math.max(.001,App.duration));y:wave.area.y;width:1;height:wave.area.height;color:Ui.alpha(Ui.amber,.47)}
                        }
                    }
                }
            }
            Rectangle {
                y:top.height;height:6;width:parent.width;color:divider.containsMouse || divider.pressed?Ui.tint:"transparent"
                MouseArea {
                    id:divider;anchors.fill:parent;hoverEnabled:true;cursorShape:Qt.SplitVCursor
                    onPositionChanged:if(pressed)work.split=Ui.clamp(mapToItem(views,mouseX,mouseY).y/views.height,.22,.72)
                    onReleased:work.persist()
                }
            }
            Box {
                id:bottom
                anchors.top:top.bottom;anchors.topMargin:6;anchors.bottom:parent.bottom;width:parent.width
                ColumnLayout {
                    anchors.fill:parent;anchors.margins:1;spacing:0
                    RowLayout {
                        Layout.fillWidth:true;Layout.preferredHeight:36;Layout.leftMargin:3;Layout.rightMargin:7;spacing:4
                        Choice {flat:true;model:Ui.offlineNames;selectedIndex:work.kindIndex;Layout.preferredWidth:work.tight?175:230;dropWidth:250;onActivated:i=>{work.kindIndex=i;work.persist()}}
                        Item {Layout.fillWidth:true}
                        Btn {
                            visible:work.kind==="heat";flat:true;glyph:"scan-line";iconSize:14
                            active:work.boxSelect;implicitHeight:26
                            tip:Ui.t("框选时间和频带，或按住 Shift 拖动","Select time and frequency or hold Shift while dragging")
                            text:work.tight?"":Ui.t("框选","Box select")
                            onClicked:work.boxSelect=!work.boxSelect
                        }
                        Btn {
                            visible:work.kind==="heat" && work.hasBand;flat:true;glyph:"scan-search";iconSize:14;active:work.bandZoom;implicitHeight:26
                            tip:Ui.t("聚焦所选频带","Focus selected band")
                            onClicked:work.bandZoom=!work.bandZoom
                        }
                        Btn {
                            visible:work.kind==="heat" && work.hasBand;flat:true;glyph:"rotate-ccw";iconSize:14;implicitHeight:26
                            tip:Ui.t("恢复全部频率","Restore full band")
                            onClicked:App.selectBand(0,0)
                        }
                        Txt {visible:!work.compact && !(work.kind==="heat" && work.hasBand && work.width<930);text:work.timeDetail && App.detailStep>0?"STFT  ·  "+Ui.fmt(App.detailStep*1000,2)+" ms  ·  16 bit":work.multiscale?"27.5 Hz  ·  24 / oct":work.kind==="multi"?(work.d.multiWindows||[]).join(" / ")+" · Hann":work.kind==="activity"?"20–150  /  150–4k  /  4k–20k Hz":work.kind==="phaseBins"?"R − L  ·  5°":work.kind.startsWith("stereo")?"L / R   ·   "+Ui.fmt((work.d.rmsHop||.1)*1000,0)+" ms":App.prefs.analysisFft+"  ·  "+Ui.windows[App.prefs.analysisWindow]+"  ·  "+Ui.fmt(work.d.hopMs,1)+" ms";size:10;color:Ui.muted;numeric:true}
                        Btn {visible:work.multiscale && !detail.available && !App.job.active && !!work.d.frames;text:Ui.t("计算","Compute");onClicked:work.request()}
                        Choice {
                            visible:work.kindIndex<=1 || work.kind==="multi" || work.kind==="similarity" || work.multiscale;Layout.preferredWidth:111;flat:true
                            model:Ui.palettes;selectedIndex:App.prefs.palette;onActivated:i=>App.setting("palette",i)
                        }
                        Btn {glyph:"camera";iconSize:14;flat:true;implicitWidth:26;implicitHeight:26;onClicked:Ui.shell.snapshot(bottom)}
                    }
                    Line {Layout.fillWidth:true}
                    Chart {
                        id:detail
                        Layout.fillWidth:true;Layout.fillHeight:true
                        kind:work.kind;timeAxis:work.linked
                        bandPicking:work.boxSelect
                        focusBand:work.bandZoom && work.hasBand && work.kind==="heat"
                        viewStart:work.linked?work.startPos:0;viewEnd:work.linked?work.endPos:1
                        onViewRequest:(a,b)=>work.view(a,b)
                        onReadout:data=>{work.hoverText=data.label||"";work.toolData=data}
                    }
                }
            }
        }
        Box {
            visible:work.span<.99999
            Layout.fillWidth:true;Layout.preferredHeight:26
            SignalPlot {kind:"mini";anchors.fill:parent;anchors.margins:2;opacity:.52}
            Rectangle {height:parent.height;width:Math.max(4,work.span*parent.width);x:work.startPos*parent.width;color:Ui.alpha(Ui.accent,.15);border.color:Ui.accent;radius:2}
            MouseArea {anchors.fill:parent;cursorShape:Qt.OpenHandCursor;function pan(){let a=mouseX/width-work.span/2;work.view(a,a+work.span)}onPressed:pan();onPositionChanged:if(pressed)pan()}
        }
        Box {
            Layout.fillWidth:true;Layout.preferredHeight:37
            RowLayout {
                anchors.fill:parent;anchors.leftMargin:11;anchors.rightMargin:7;spacing:9
                Icon {name:"crosshair";side:14;ink:Ui.accent}
                Txt {Layout.fillWidth:true;text:work.hoverText||Ui.offlineNames[work.kindIndex];numeric:work.hoverText!=="";size:11;color:Ui.muted}
                Txt {text:App.to>App.from?Ui.time(App.from,true)+" — "+Ui.time(App.to,true):Ui.time(work.span*App.duration,true);numeric:true;size:11;color:App.to>App.from?Ui.accent:Ui.muted}
                Btn {visible:App.to>App.from;glyph:"x";iconSize:12;flat:true;implicitWidth:20;implicitHeight:22;onClicked:App.selectRange(0,0)}
            }
        }
    }
}

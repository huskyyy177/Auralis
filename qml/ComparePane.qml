import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import Auralis
Item {
    id:work
    readonly property var host:Window.window
    readonly property var session:App.compare
    readonly property var result:session.result
    readonly property bool ready:!!session.a.type && !!session.b.type
    readonly property bool measured:result.duration>0
    readonly property bool narrow:width<760
    readonly property bool tight:width<620
    readonly property var kinds:["diffWave","diffSpectrum","diffHeat","diffNull"]
    readonly property var names:Ui.en?["Waveform overlap","Spectrum overlap","Residual spectrogram","Null test · A − B"]:["波形叠加","频谱叠加","差分声谱图","抵消测试 · A − B"]
    property int mode:Ui.clamp(App.layouts["5"]?.mode??1,0,3)
    property bool align:result.automatic??true
    property bool match:result.match??true
    property real anchor:0
    property real shift:Math.round(1000000*(result.offset||0))/1000
    property real start:0
    property real end:1
    function choosePlot(i) {mode=i;work.host.saveLayout({mode:i})}
    onMeasuredChanged:{start=0;end=1}
    Connections {target:work.host;function onSyncLayout(){work.mode=Ui.clamp(App.layouts["5"]?.mode??1,0,3)}}
    ColumnLayout {
        anchors.fill:parent;spacing:6
        RowLayout {
            Layout.fillWidth:true;spacing:6
            Repeater {
                model:2
                Box {
                    id:slot
                    required property int index
                    readonly property var track:index===0?work.session.a:work.session.b
                    readonly property color tint:index===0?Ui.accent:Ui.amber
                    readonly property string symbol:index===0?"A":"B"
                    Layout.fillWidth:true;Layout.preferredWidth:1;Layout.preferredHeight:work.height<600?104:122
                    ColumnLayout {
                        anchors.fill:parent;anchors.margins:10;spacing:4
                        RowLayout {
                            spacing:10;Layout.fillWidth:true
                            Rectangle {
                                Layout.preferredWidth:35;Layout.preferredHeight:35;radius:4
                                color:Ui.alpha(slot.tint,.13)
                                Txt {anchors.centerIn:parent;text:slot.symbol;size:21;strong:true;color:slot.tint;numeric:true}
                            }
                            ColumnLayout {
                                Layout.fillWidth:true;spacing:2
                                Txt {Layout.fillWidth:true;text:Ui.title(slot.track);size:13;strong:true;color:Ui.ink}
                                Txt {Layout.fillWidth:true;text:Ui.format(slot.track)+"  ·  "+Ui.time(slot.track.duration);size:11;color:Ui.muted}
                            }
                            Btn {glyph:"folder-open";text:work.narrow?"":Ui.t("浏览","Browse");tip:Ui.t("从文件载入","Choose file");enabled:!work.session.round;onClicked:Ui.shell.openFiles(5+slot.index)}
                        }
                        Item {Layout.fillHeight:true}
                        RowLayout {
                            Layout.fillWidth:true;spacing:6;enabled:!work.session.round
                            Choice {
                                Layout.fillWidth:true;Layout.preferredWidth:1;dropWidth:305
                                model:App.queueCount+1
                                displayText:Ui.t("从队列选择…","Choose from queue…")
                                rowLabel:i=>i>0 && i<=App.queueCount?i+"   "+Ui.title(App.queueItem(i-1)):displayText
                                selectedIndex:0;onActivated:i=>{if(i>0)App.slotTrack(slot.index,i-1);currentIndex=0}
                            }
                            Btn {glyph:"corner-down-left";text:work.tight?"":Ui.t("当前音频","Use current");tip:Ui.t("将当前音频指定为 ","Assign current track to ")+slot.symbol;enabled:!!App.current.type && !Ui.live(App.current);onClicked:App.slotCurrent(slot.index)}
                        }
                        Txt {
                            visible:work.measured && !work.session.round && work.height>=600
                            Layout.fillWidth:true;color:Ui.muted;size:10;numeric:true
                            text:"RMS "+Ui.db(work.result["rms"+slot.symbol],2)+"  ·  PK "+Ui.db(work.result["peak"+slot.symbol],2)+" dBFS    ·    "+Ui.t("增益 ","Gain ")+Ui.db(work.result["gain"+slot.symbol],2)+" dB"
                        }
                    }
                }
            }
        }
        Box {
            Layout.fillWidth:true;Layout.preferredHeight:47;enabled:!work.session.round
            RowLayout {
                anchors.fill:parent;anchors.leftMargin:10;anchors.rightMargin:9;spacing:work.tight?4:8
                Toggle {checked:work.align;onToggled:work.align=checked;small:work.narrow;tip:Ui.t("互相关搜索 ±3 秒","Cross-correlation within ±3 s")}
                Txt {text:Ui.t("自动对齐","Auto-align")}
                Line {vertical:true;visible:!work.narrow}
                Txt {text:work.align?Ui.t("参考起点","Anchor"):Ui.t("B 偏移","B offset");color:Ui.muted;size:11;visible:!work.tight}
                Num {
                    visible:work.align;Layout.preferredWidth:work.tight?68:85;value:work.anchor;minimum:0;maximum:Math.max(0,Math.min(work.session.a.duration||0,work.session.b.duration||0));decimals:2;step:1;suffix:"s";onEdited:n=>work.anchor=n
                }
                Num {
                    visible:!work.align;Layout.preferredWidth:work.tight?90:108;value:work.shift;minimum:-20000;maximum:20000;decimals:3;step:1;suffix:"ms";onEdited:n=>work.shift=n
                }
                Item {Layout.fillWidth:true}
                Toggle {checked:work.match;small:work.narrow;onToggled:work.match=checked;tip:Ui.t("只衰减较响的一路","Attenuate the louder source only")}
                Txt {text:work.tight?"LUFS":Ui.t("响度匹配","Match LUFS")}
                Btn {
                    primary:true;glyph:"arrow-left-right";text:Ui.t("计算对比","Compare");Layout.leftMargin:work.tight?0:6
                    enabled:work.ready && !App.job.active
                    onClicked:App.runCompare({"auto":work.align,"match":work.match,"offset":work.shift/1000,"anchor":work.anchor})
                }
            }
        }
        StatStrip {
            Layout.fillWidth:true;visible:work.measured && !work.session.round;compact:work.narrow || work.height<675
            values:[[Ui.t("B 时间偏移","B offset"),Ui.fmt(work.result.offset*1000,3),"ms",Ui.accent],
                    [Ui.t("相关系数","Correlation"),Ui.fmt(work.result.correlation,5),"",Math.abs(work.result.correlation)>.98?Ui.green:Ui.ink],
                    [Ui.t("残差 RMS","Residual RMS"),Ui.db(work.result.residual,2),"dBFS",Ui.amber],
                    [Ui.t("抵消深度","Null depth"),work.result.nullDepth>=179?"∞":Ui.fmt(work.result.nullDepth,2),"dB"]]
        }
        Box {
            id:plots;Layout.fillWidth:true;Layout.fillHeight:true
            ColumnLayout {
                anchors.fill:parent;anchors.margins:1;spacing:0
                RowLayout {
                    Layout.fillWidth:true;Layout.preferredHeight:39;Layout.leftMargin:6;Layout.rightMargin:7;spacing:4
                    Choice {model:work.names;selectedIndex:work.mode;Layout.preferredWidth:work.tight?168:210;flat:true;onActivated:i=>work.choosePlot(i)}
                    Item {Layout.fillWidth:true}
                    Txt {visible:work.mode<2;text:"━  A   ";numeric:true;color:Ui.accent}
                    Txt {visible:work.mode<2;text:"━  B   ";numeric:true;color:Ui.amber}
                    Txt {visible:work.measured && !work.narrow;text:Ui.rate(work.result.rate)+"  ·  "+Ui.time(work.result.duration,true);numeric:true;size:11;color:Ui.muted}
                    Btn {glyph:"maximize";tip:Ui.t("重置缩放","Reset zoom");flat:true;iconSize:14;onClicked:graph.resetZoom()}
                    Btn {glyph:"camera";tip:Ui.t("保存图片","Save plot");flat:true;iconSize:14;enabled:graph.available;onClicked:Ui.shell.snapshot(plots)}
                }
                Line {Layout.fillWidth:true}
                Chart {
                    id:graph;Layout.fillWidth:true;Layout.fillHeight:true
                    kind:work.kinds[work.mode];timeAxis:work.mode!==1;allowSelection:false;showPlayhead:false
                    viewStart:timeAxis?work.start:0;viewEnd:timeAxis?work.end:1
                    onViewRequest:(a,b)=>{work.start=a;work.end=b}
                    emptyText:work.session.round?Ui.t("ABX 盲听中，图表已隐藏","ABX trial in progress · Plots hidden"):App.job.type==="compare"?Ui.jobName("compare")+"  "+App.job.progress+" %":Ui.t("指定 A 和 B，点击“计算对比”查看差异","Assign A and B, then click Compare to inspect differences")
                    Rectangle {
                        visible:graph.timeAxis && work.measured && work.session.listening && !work.session.round && x>=graph.area.x && x<graph.area.x+graph.area.width
                        x:graph.toX((App.position-(work.result.begin||0))/Math.max(.001,work.result.duration||0))
                        y:graph.area.y;width:1;height:graph.area.height;color:Ui.ink
                    }
                }
                Line {Layout.fillWidth:true;visible:detail.visible}
                Txt {
                    id:detail;Layout.fillWidth:true;Layout.leftMargin:11;Layout.rightMargin:9;Layout.preferredHeight:30
                    visible:work.measured && !work.session.round
                    readonly property bool weak:!!work.result.automatic && Math.abs(work.result.alignment)<=.1
                    color:weak?Ui.amber:Ui.muted;size:11
                    text:weak?Ui.t("对齐置信度较低，偏移按零处理。可关闭自动对齐，手动输入偏移。","Weak alignment. Zero offset used. Disable auto-align to enter a manual offset."):
                         work.result.offsetSamples+Ui.t(" 帧"," frames")+"   ·   "+(work.result.match?(work.result.regional?Ui.t("参考段响度匹配","Excerpt LUFS match"):Ui.t("整曲响度匹配","Track LUFS match")):Ui.t("原始增益","Original gain"))+"   ·   "+Ui.t("残差峰值 ","Residual peak ")+Ui.db(work.result.residualPeak,2)+" dBFS"
                }
            }
        }
        Box {
            Layout.fillWidth:true;Layout.preferredHeight:55
            RowLayout {
                anchors.fill:parent;anchors.leftMargin:12;anchors.rightMargin:10;spacing:6
                Icon {name:"headphones";side:16;ink:Ui.accent}
                Txt {visible:!work.narrow;text:Ui.t("同步试听","Synchronous listening");color:Ui.ink;strong:true;Layout.rightMargin:5}
                Repeater {
                    model:["A","B","Δ","X"]
                    Btn {
                        required property string modelData
                        text:modelData==="Δ" && !work.tight?Ui.t("Δ 差分","Δ Null"):modelData;implicitWidth:text.length>1?80:46
                        enabled:work.ready && App.job.type!=="compare" && (modelData==="X"?work.session.round:modelData==="Δ"?!work.session.round:true)
                        active:work.session.listening && work.session.branch===modelData
                        onClicked:App.listen(modelData)
                    }
                }
                Item {Layout.fillWidth:true}
                Btn {visible:work.session.listening;glyph:App.status===1?"pause":"play";flat:true;tip:Ui.t("播放 / 暂停","Play / pause");onClicked:App.toggle()}
                Btn {visible:work.session.listening;text:Ui.t("退出试听","Leave");onClicked:App.leaveCompare()}
                Btn {visible:!work.host?.rightOpen;text:"ABX";glyph:"panel-right";onClicked:{work.host.rightOpen=true;work.host.saveLayout()}}
                Btn {glyph:"download";tip:Ui.t("导出对比与盲听记录","Export comparison and trials");enabled:!work.session.round && (work.measured || work.session.trials>0);onClicked:Ui.shell.saveAs("compare","json")}
            }
        }
    }
}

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
    property bool batch:false
    function openBenchmark(ids) {
        if(session.round)return
        batch=true
        if(ids && ids.length)versions.prepare(ids)
        else if(!versions.ids.length)versions.queue()
    }
    readonly property var kinds:["diffWave","diffSpectrum","diffHeat","diffNull"]
    // Keep saved plot IDs stable when an edition omits a view.
    readonly property var plotOptions:[
        [0,Ui.t("波形叠加","Waveform overlap")],[1,Ui.t("频谱叠加","Spectrum overlap")],
        [2,Ui.t("差分声谱图","Residual spectrogram")],[3,Ui.t("抵消测试 · A − B","Null test · A − B")],
        [4,Ui.t("时间漂移","Time drift")],[5,Ui.t("相位差","Relative phase")],
        [6,Ui.t("群延迟差","Group delay Δ")],[7,Ui.t("分频残差","Residual by frequency")],
        [8,Ui.t("幅值平方相干度","Magnitude-squared coherence")],[9,Ui.t("听觉掩蔽 · NMR","Auditory masking · NMR")],
        [10,Ui.t("增益 · B/A","Gain · B/A")],
        /*@full*/[11,Ui.t("PEAQ · 感知评分","PEAQ · Objective grade")],/*@end*/
        [12,Ui.t("残差时间线","Residual over time")],[13,Ui.t("三分之一倍频程残差","Residual by third octave")],
        [14,Ui.t("局部时钟偏差","Local clock skew")],[15,Ui.t("掩蔽误差时间线","Masking over time")]
    ]
    readonly property var names:plotOptions.map(row=>row[1])
    function restoredMode() {
        const saved=App.layouts["5"]?.mode??1
        return plotOptions.some(row=>row[0]===saved)?saved:1
    }
    property int mode:restoredMode()
    property int transformSize:result.fftSize??4096
    property int driftIndex:Math.max(0,["fixed","linear","nonlinear"].indexOf(result.drift??"linear"))
    property int polarityIndex:Math.max(0,["detect","correct","invert"].indexOf(result.polarity??"detect"))
    property real manualPpm:result.appliedPpm??0
    readonly property var auditory:result.perception||({})
    /*@full*/property int gradeIndex:Math.max(0,["off","basic","advanced","both"].indexOf(result.settings?.peaq??result.peaq?.model??"basic"))/*@end*/
    property real calibration:auditory.fullScaleSpl??92
    property bool align:result.automatic??true
    property bool match:result.match??true
    property real anchor:0
    property real shift:1000*(result.offset||0)
    property real start:0
    property real end:1
    readonly property string measurementId:result.ticket||""
    onMeasurementIdChanged:if(measurementId){
        const p=result.settings||({})
        align=result.automatic??true;match=p.match??true
        anchor=p.anchor??0;shift=1000*(result.offset||0)
        manualPpm=result.appliedPpm??0
        driftIndex=Math.max(0,["fixed","linear","nonlinear"].indexOf(result.drift??"linear"))
        polarityIndex=Math.max(0,["detect","correct","invert"].indexOf(result.polarity??"detect"))
        /*@full*/gradeIndex=Math.max(0,["off","basic","advanced","both"].indexOf(p.peaq??"basic"))/*@end*/
        calibration=p.fullScaleSpl??92;transformSize=result.fftSize??4096
    }
    function choosePlot(i) {mode=i;work.host.saveLayout({mode:i})}
    onMeasuredChanged:{start=0;end=1}
    Connections {target:work.host;function onSyncLayout(){work.mode=work.restoredMode()}}
    BenchmarkPane {id:versions;anchors.fill:parent;visible:work.batch && !work.session.round;onBack:work.batch=false}
    ColumnLayout {
        visible:!versions.visible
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
                    visible:!work.align;Layout.preferredWidth:work.tight?90:108;value:work.shift;minimum:-20000;maximum:20000;decimals:5;step:.001;suffix:"ms";onEdited:n=>work.shift=n
                }
                Item {Layout.fillWidth:true}
                Toggle {checked:work.match;small:work.narrow;onToggled:work.match=checked;tip:Ui.t("只衰减较响的一路","Attenuate the louder source only")}
                Txt {text:work.tight?"LUFS":Ui.t("响度匹配","Match LUFS")}
                Btn {
                    primary:true;glyph:"arrow-left-right";text:Ui.t("计算对比","Compare");Layout.leftMargin:work.tight?0:6
                    enabled:work.ready && !App.job.active
                    onClicked:App.runCompare({"auto":work.align,"match":work.match,"offset":work.shift/1000,"anchor":work.anchor,
                        "drift":["fixed","linear","nonlinear"][work.driftIndex],"ppm":work.manualPpm,
                        /*@full*/"peaq":["off","basic","advanced","both"][work.gradeIndex],/*@end*/
                        "fullScaleSpl":work.calibration,"fft":work.transformSize,
                        "polarity":["detect","correct","invert"][work.polarityIndex]})
                }
            }
        }
        RowLayout {
            Layout.fillWidth:true;Layout.leftMargin:5;Layout.rightMargin:5;spacing:7;enabled:!work.session.round
            Txt {text:Ui.t("时钟","Clock");color:Ui.muted;size:11}
            Choice {
                visible:work.align;Layout.preferredWidth:work.tight?114:155
                model:Ui.en?["Fixed delay","Linear drift","Nonlinear drift"]:["固定偏移","线性漂移补偿","非线性漂移校正"]
                selectedIndex:work.driftIndex;onActivated:i=>work.driftIndex=i
            }
            Num {visible:!work.align;Layout.preferredWidth:115;value:work.manualPpm;minimum:-5000;maximum:5000;step:1;decimals:3;suffix:"ppm";onEdited:n=>work.manualPpm=n}
            Txt {visible:!work.tight;text:Ui.t("极性","Polarity");color:Ui.muted;size:11}
            Choice {
                Layout.preferredWidth:work.tight?120:153
                model:Ui.en?["Detect only","Auto-correct","Invert B"]:["仅检测极性","自动校正反相","强制反转 B"]
                selectedIndex:work.polarityIndex;onActivated:i=>work.polarityIndex=i
            }
            Item {Layout.fillWidth:true}
            Txt {
                visible:work.measured && !work.session.round;numeric:true;size:11;color:Ui.accent
                text:Ui.fmt(work.result.appliedPpm,3)+" ppm"
            }
            Txt {
                visible:work.measured && !work.session.round && !work.tight;size:11
                color:work.result.inverted?Ui.amber:Ui.muted
                text:(work.result.polarityKnown?(work.result.inverted?Ui.t("反相","Inverted"):Ui.t("同相","Normal")):Ui.t("极性未定","Unknown polarity"))
                     +(work.result.flipB?Ui.t(" · 已反转 B"," · B flipped"):"")
            }
        }
        StatStrip {
            Layout.fillWidth:true;visible:work.measured && !work.session.round;compact:work.narrow || work.height<675
            values:[[Ui.t("B 时间偏移","B offset"),Ui.fmt(work.result.offset*1000,5),"ms",Ui.accent],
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
                    Choice {model:work.names;selectedIndex:work.plotOptions.findIndex(row=>row[0]===work.mode);Layout.preferredWidth:work.tight?168:210;flat:true;onActivated:i=>work.choosePlot(work.plotOptions[i][0])}
                    Item {Layout.fillWidth:true}
                    Num {
                        visible:(work.mode===9 || work.mode===15) && !work.session.round
                        Layout.preferredWidth:105;value:work.calibration;minimum:60;maximum:120
                        decimals:1;step:1;suffix:"dB SPL";onEdited:n=>work.calibration=n
                    }
                    Txt {visible:fftChoice.visible && !work.narrow;text:"FFT";size:11;color:Ui.dim}
                    Choice {
                        id:fftChoice;visible:![0,3,4,11,12,14].includes(work.mode) && !work.session.round
                        model:[1024,2048,4096,8192,16384,32768];Layout.preferredWidth:work.tight?77:89
                        selectedIndex:model.indexOf(work.transformSize)
                        onActivated:i=>work.transformSize=model[i]
                    }
                    Txt {visible:work.mode===12 && !work.session.round;text:"━  RMS";size:11;color:Ui.accent}
                    Txt {visible:work.mode===12 && !work.session.round;text:"━  "+Ui.t("峰值","Peak");size:11;color:Ui.amber}
                    Txt {visible:work.mode===4;text:"●  "+Ui.t("实测","Measured");size:11;color:Ui.accent}
                    Txt {visible:work.mode===4;text:"━  "+Ui.t("校正","Applied");size:11;color:Ui.amber}
                    Txt {visible:work.mode<2;text:"━  A   ";numeric:true;color:Ui.accent}
                    Txt {visible:work.mode<2;text:"━  B   ";numeric:true;color:Ui.amber}
                    Txt {visible:work.measured && !work.session.round && !work.narrow;text:Ui.rate(work.result.rate)+"  ·  "+Ui.time(work.result.duration,true);numeric:true;size:11;color:Ui.muted}
                    Btn {visible:work.mode!==11;glyph:"maximize";tip:Ui.t("重置缩放","Reset zoom");flat:true;iconSize:14;onClicked:work.mode<4?graph.resetZoom():curve.resetZoom()}
                    Btn {glyph:"camera";tip:Ui.t("保存图片","Save plot");flat:true;iconSize:14;enabled:!work.session.round && (/*@full*/work.mode===11?!!work.result.peaq:/*@end*/work.mode<4?graph.available:curve.available);onClicked:Ui.shell.snapshot(plots)}
                }
                Line {Layout.fillWidth:true}
                Chart {
                    id:graph;Layout.fillWidth:true;Layout.fillHeight:true
                    visible:work.mode<4;kind:work.kinds[work.mode]||"diffWave";timeAxis:work.mode!==1;allowSelection:false;showPlayhead:false
                    viewStart:timeAxis?work.start:0;viewEnd:timeAxis?work.end:1
                    onViewRequest:(a,b)=>{work.start=a;work.end=b}
                    emptyText:work.session.round?Ui.t("ABX 盲听中，图表已隐藏","ABX trial in progress · Plots hidden"):App.job.type==="compare"?Ui.jobName("compare")+"  "+App.job.progress+" %":Ui.t("指定 A 和 B，点击“计算对比”查看差异","Assign A and B, then click Compare to inspect differences")
                    Rectangle {
                        visible:graph.timeAxis && work.measured && work.session.listening && !work.session.round && x>=graph.area.x && x<graph.area.x+graph.area.width
                        x:graph.toX((App.position-(work.result.begin||0))/Math.max(.001,work.result.duration||0))
                        y:graph.area.y;width:1;height:graph.area.height;color:Ui.ink
                    }
                }
                Trace {
                    id:curve;Layout.fillWidth:true;Layout.fillHeight:true;visible:work.mode>=4 && work.mode!==11
                    rows:(!visible || work.session.round)?[]:work.mode===4?(work.result.anchors||[]):work.mode===9?(work.auditory.bands||[]):
                        work.mode===14?(work.result.clockIntervals||[]):work.mode===15?(work.result.maskTimeline||[]):work.mode===12?(work.result.intervals||[]):work.mode===13?(work.result.thirdOctaves||[]):(work.result.response||[])
                    xKey:work.mode===4 || work.mode===12 || work.mode>=14?"time":"hz";xUnit:xKey==="time"?"s":"Hz"
                    yKey:["offsetSamples","phase","groupMs","residual","coherence","nmr","gainDb","","residual","residual","ppm","nmr"][work.mode-4]||"db"
                    second:work.mode===4?"fitSamples":work.mode===12?"peak":work.mode===14?"trendPpm":work.mode===15?"maxNmr":""
                    unit:[Ui.t("采样","samples"),"°","ms","dBFS","γ²","dB","dB","","dBFS","dBFS","ppm","dB"][work.mode-4]||""
                    phase:work.mode===5;markers:work.mode===4 || work.mode===9 || work.mode===13
                    floorValue:work.mode===5?-180:work.mode===8?0:NaN
                    ceilingValue:work.mode===5?180:work.mode===8?1:NaN
                    emptyText:work.session.round?Ui.t("盲听期间已隐藏图表","Hidden during blind listening"):Ui.t("没有可用的测量点","No usable measurement points")
                    onYKeyChanged:resetZoom()
                    onXKeyChanged:resetZoom()
                }
                /*@full*/
                PeaqPane {
                    Layout.fillWidth:true;Layout.fillHeight:true;visible:work.mode===11
                    blind:work.session.round;metrics:blind?({}):work.result.peaq||({});advanced:blind?({}):work.result.peaqAdvanced||({})
                    modelIndex:work.gradeIndex;calibration:work.calibration
                    onModelEdited:i=>work.gradeIndex=i
                    onLevelEdited:n=>work.calibration=n
                }
                /*@end*/
                Line {Layout.fillWidth:true;visible:detail.visible}
                Txt {
                    id:detail;Layout.fillWidth:true;Layout.leftMargin:11;Layout.rightMargin:9;Layout.preferredHeight:30
                    visible:work.measured && !work.session.round
                    readonly property bool weak:!!work.result.automatic && work.result.alignmentReliable===false
                    color:weak?Ui.amber:Ui.muted;size:11
                    text:/*@full*/work.mode===11?("GstPEAQ · "+Ui.t("研究性估计，未经标准符合性认证","Research estimate, no conformance claim")+"   ·   "+Ui.fmt(work.result.peaq?.fullScaleSpl,1)+" dB SPL   ·   48 kHz"):/*@end*/
                         weak?Ui.t("有效对齐点不足。请检查漂移图，或关闭自动对齐并手动输入。","Weak alignment. Check the drift plot or set delay manually."):
                         work.mode===9 && work.calibration!==work.auditory.fullScaleSpl?Ui.t("已更改参考声压级，点击计算对比更新掩蔽结果。","Reference SPL changed. Run Compare to update masking."):
                         work.mode===14?(work.result.driftLowPpm===undefined?Ui.t("有效锚点不足，无法估计线性趋势区间。","Insufficient anchors for a trend interval."):
                            Ui.t("线性趋势 ","Linear trend ")+Ui.fmt(work.result.trendPpm,3)+" ppm  ·  95% ≈ ["+Ui.fmt(work.result.driftLowPpm,3)+", "+Ui.fmt(work.result.driftHighPpm,3)+"]  ·  "+Ui.t("覆盖 ","Coverage ")+Ui.fmt(100*work.result.coverage,1)+" %"):
                         work.mode===15?Ui.t("橙色为最大 NMR，峰值时刻 ","Amber shows maximum NMR. Peak at ")+Ui.time(work.auditory.worstTime||0,true)+"   ·   "+Ui.fmt(work.auditory.maxNmr,2)+" dB":
                         work.mode===12?(work.result.residualPeakFrame===undefined?Ui.t("无非零残差","No nonzero residual"):Ui.t("最大残差 ","Peak residual ")+Ui.db(work.result.residualPeak,2)+" dBFS   ·   "+Ui.fmt(work.result.residualPeakTime,6)+" s   ·   "+Ui.t("采样帧 ","Frame ")+work.result.residualPeakFrame+"  "+(work.result.residualPeakChannel===1?"L":"R")):
                         fftChoice.visible && work.transformSize!==work.result.fftSize?Ui.t("FFT 已更改，点击计算对比更新结果。","FFT changed. Run Compare to update."):
                         work.mode===13?("FFT  "+work.result.fftSize+"  ·  "+Ui.fmt(work.result.binHz,2)+" Hz   ·   "+Ui.t("窄于 3 个频点的频带仅供参考","Bands with fewer than three bins have limited resolution")):
                         work.mode===9?("NMR "+Ui.fmt(work.auditory.nmr,2)+" dB   ·   "+Ui.t("超过掩蔽阈值 ","Above mask ")+Ui.fmt(work.auditory.aboveMaskPercent,2)+" %   ·   LSD "+Ui.fmt(work.auditory.weightedLsd,2)+" dB   ·   Bark · "+Ui.fmt(work.auditory.fullScaleSpl,0)+" dB SPL"):
                         work.mode===4?(Ui.t("有效锚点 ","Inliers ")+(work.result.inliers||0)+" / "+(work.result.windowsExamined??work.result.anchors?.length??0)+"   ·   "+Ui.t("线性拟合 RMS ","Linear fit RMS ")+Ui.fmt(work.result.fitErrorSamples,4)+Ui.t(" 采样"," samples")+"   ·   "+(work.result.appliedMode||"")):
                         Ui.fmt(work.result.offsetSamples,5)+Ui.t(" 采样"," samples")+"   ·   "+(work.result.match?(work.result.regional?Ui.t("参考段响度匹配","Excerpt LUFS match"):Ui.t("整曲响度匹配","Track LUFS match")):Ui.t("原始增益","Original gain"))+"   ·   "+Ui.t("残差峰值 ","Residual peak ")+Ui.db(work.result.residualPeak,2)+" dBFS"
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
                Btn {glyph:"list-music";text:work.tight?"":Ui.t("多版本","Versions");tip:Ui.t("批量比较录音和编码版本","Compare recordings and encodings");enabled:!work.session.round;onClicked:work.openBenchmark([])}
                Btn {visible:!work.host?.rightOpen;text:"ABX";glyph:"panel-right";onClicked:{work.host.rightOpen=true;work.host.saveLayout()}}
                Btn {
                    glyph:"download";tip:Ui.t("导出对比、盲听记录或对齐音频","Export comparison, trials or aligned audio")
                    enabled:!work.session.round && (work.measured || work.session.trials>0)
                    onClicked:{
                        const ok=!!work.result.comparedFrames && !App.job.active
                        function save(branch){Ui.shell.saveAs(branch,"wav",{title:Ui.title(work.session.a),ticket:work.result.ticket})}
                        Ui.shell.popup(this,[
                            Ui.shell.act(Ui.t("对比与盲听记录 · JSON","Comparison & ABX · JSON"),"file-text",()=>Ui.shell.saveAs("compare","json")),
                            Ui.shell.act(Ui.t("残差 A − B · 浮点 WAV","Residual A − B · Float WAV"),"audio-lines",()=>save("residual"),"",ok),
                            Ui.shell.act(Ui.t("对齐 A · 浮点 WAV","Aligned A · Float WAV"),"audio-lines",()=>save("alignedA"),"",ok),
                            Ui.shell.act(Ui.t("对齐 B · 浮点 WAV","Aligned B · Float WAV"),"audio-lines",()=>save("alignedB"),"",ok)])
                    }
                }
            }
        }
    }
}

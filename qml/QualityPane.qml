import QtQuick
import QtQuick.Layouts
import QtQuick.Controls
import Auralis

Item {
    id:quality
    property int tab:App.layouts["4"]?.tab||0
    readonly property var s:App.report
    readonly property var details:App.details
    readonly property bool compact:width<770 || height<575
    readonly property bool done:!!s.frames
    Connections {target:Ui.shell;function onSyncLayout(){quality.tab=App.layouts["4"]?.tab||0}}
    function showPanel(name){
        const i=["overview","signal","channels","music","events","dynamics","spatial","extensions","diagnostics"].indexOf(name==="matrix"?"spatial":name)
        if(i<0)return
        tab=i
        if(i===6 && pane.item)pane.item.view=name==="matrix"?1:0
    }
    function status(k,ok,warn,na=false) {return !done||na?Ui.t("未评估","N/A"):k?warn:ok}
    function seek(a,b) {App.selectRange(a,b);App.seek(a);Ui.shell.gotoPage(3)}
    component Assessment:Rectangle {
        id:r
        property string title
        property string note
        property bool flag:false
        property bool error:false
        property bool na:false
        property string value:""
        Layout.fillWidth:true;implicitHeight:quality.compact?44:50;color:"transparent"
        readonly property color colorKey:na?Ui.dim:error?Ui.red:flag?Ui.amber:Ui.green
        Line {anchors.bottom:parent.bottom;width:parent.width}
        RowLayout {
            anchors.fill:parent;spacing:11
            Icon {name:r.na?"minus":r.error?"circle-alert":r.flag?"triangle-alert":"circle-check";ink:r.colorKey;side:16}
            Txt {text:r.title;strong:true;Layout.preferredWidth:quality.compact?101:144;color:Ui.text;size:12}
            Txt {Layout.fillWidth:true;text:r.note;color:r.na?Ui.dim:r.flag||r.error?r.colorKey:Ui.muted;size:12;wrapMode:Text.Wrap;maximumLineCount:2}
            Txt {visible:text!=="";text:r.value;color:r.colorKey;numeric:true;size:11;Layout.maximumWidth:Math.max(84,quality.width*.22)}
        }
    }
    component Metrics:ColumnLayout {
        id:col
        property var rows:[]
        property string title
        Layout.fillWidth:true;Layout.preferredWidth:1;spacing:9
        Section {Layout.fillWidth:true;text:col.title}
        Repeater {
            model:col.rows
            Pair {required property var modelData;Layout.fillWidth:true;label:modelData[0];value:modelData[1];ink:modelData[2]||Ui.text}
        }
    }
    ColumnLayout {
        anchors.fill:parent;spacing:7
        Box {
            Layout.fillWidth:true;Layout.preferredHeight:49
            RowLayout {
                anchors.fill:parent;anchors.leftMargin:13;anchors.rightMargin:9;spacing:10
                Icon {name:"file-chart-column";side:18;ink:Ui.accent}
                Txt {text:Ui.title(App.current);strong:true;color:Ui.ink;Layout.fillWidth:true;size:13}
                Txt {text:Ui.format(App.current);color:Ui.dim;size:11;visible:!quality.compact;Layout.maximumWidth:quality.width*.36}
                Btn {text:quality.compact?"":Ui.t("快照","Snapshot");tip:Ui.t("保存或比较测量快照","Capture or compare measurements");flat:true;glyph:"camera";enabled:!App.compare.round;onClicked:Ui.shell.openDialog("snapshot")}
                Btn {text:Ui.t("分析整曲","Analyze");glyph:"activity";enabled:!App.job.active && !Ui.live(App.current) && !!App.current.type;onClicked:App.analyzeNow(false,true)}
                Btn {primary:true;glyph:"download";text:Ui.t("导出报告","Export report");enabled:quality.done;onClicked:Ui.shell.saveAs("report")}
            }
        }
        StatStrip {
            Layout.fillWidth:true;compact:quality.compact
            values:[[Ui.t("综合响度","Integrated"),Ui.db(quality.s.lufs),"LUFS",Ui.accent],
                    [Ui.t("真峰值","True peak"),Ui.db(quality.s.truePeak,2),"dBTP",quality.s.truePeak>=0?Ui.red:Ui.ink],
                    ["DR Meter · 3 s",Ui.fmt(quality.s.drMeter,1),"dB"],
                    [Ui.t("满幅采样","Full scale"),String(quality.s.clips??"—"),"",quality.s.clips?Ui.red:Ui.green]]
        }
        Box {
            Layout.fillWidth:true;Layout.fillHeight:true
            ColumnLayout {
                anchors.fill:parent;anchors.margins:1;spacing:0
                RowLayout {
                    Layout.fillWidth:true;Layout.margins:8;spacing:4
                    Choice {
                        visible:quality.width<=825;Layout.fillWidth:true;model:sections.model;selectedIndex:quality.tab
                        onActivated:i=>{quality.tab=i;Ui.shell.saveLayout({tab:i})}
                    }
                    Repeater {
                        id:sections
                        model:Ui.en?["Overview","Signal","Channels","Music","Events","Dynamics","Spatial","Plug-ins","Diagnose"]:["质量概览","信号统计","声道","音乐特征","事件","动态","空间","插件","诊断"]
                        Btn {required property string modelData;required property int index;visible:quality.width>825;text:modelData;flat:true;active:index===quality.tab;onClicked:{quality.tab=index;Ui.shell.saveLayout({tab:index})}}
                    }
                    Item{Layout.fillWidth:true}
                    Txt {visible:quality.done && quality.width>945;text:Ui.time(quality.s.length,true)+"  ·  "+Ui.rate(quality.s.rate);numeric:true;size:10;color:Ui.muted;Layout.rightMargin:6}
                }
                Line {Layout.fillWidth:true;color:Ui.rim}
                Item {
                    Layout.fillWidth:true;Layout.fillHeight:true
                    Loader {
                        id:pane
                        anchors.fill:parent;active:quality.done || quality.tab===7
                        sourceComponent:[overview,metrics,channels,music,events,dynamics,spatial,external,diagnosis][quality.tab]
                    }
                    ColumnLayout {
                        visible:!quality.done && quality.tab!==7
                        anchors.centerIn:parent;spacing:12
                        Icon {name:"shield-check";ink:Ui.accent;side:32;Layout.alignment:Qt.AlignHCenter}
                        Txt {text:App.job.active?Ui.jobName(App.job.type)+" · "+App.job.progress+"%":Ui.t("载入本地文件或信号后，运行整曲分析","Load a file or a test signal and run analysis");size:13;color:Ui.muted}
                    }
                }
            }
        }
    }
    Component {id:spatial;SpatialPane {}}
    Component {id:external;AnalyzerPane {}}
    Component {id:diagnosis;Item {DiagnosticsPane {anchors.fill:parent;anchors.margins:11}}}
    Component {
        id:overview
        ScrollColumn {
            spacing:0;inset:15
            Chart {Layout.fillWidth:true;Layout.preferredHeight:Math.max(112,quality.height*.19);kind:"loudnessTimeline";timeAxis:true;allowSelection:false;showPlayhead:true}
            RowLayout {
                Layout.fillWidth:true;Layout.preferredHeight:29
                Rectangle {width:12;height:2;color:Ui.accent}
                Txt {text:Ui.t("瞬时 · 400 ms","Momentary · 400 ms");size:11;color:Ui.muted}
                Rectangle {width:12;height:2;color:Ui.amber;Layout.leftMargin:12}
                Txt {text:Ui.t("短时 · 3 s","Short-term · 3 s");size:11;color:Ui.muted}
                Item {Layout.fillWidth:true}
                Txt {text:"LUFS";numeric:true;size:11;color:Ui.dim}
            }
            Line {Layout.fillWidth:true}
            Assessment {title:Ui.t("数字削波","Clipping");error:quality.s.clips>0;note:quality.status(error,Ui.t("未检测到满幅采样","No full-scale samples"),Ui.t("发现满幅采样，请检查波形","Inspect full-scale runs in the waveform"));value:String(quality.s.clips)}
            Assessment {title:Ui.t("直流偏移","DC offset");flag:!!quality.s.dcWarning;note:quality.status(flag,Ui.t("两个声道均低于 0.1% FS","Both channels below 0.1% FS"),Ui.t("偏移超过 0.1% FS","DC exceeds 0.1% FS"));value:Ui.fmt(Math.max(Math.abs(quality.s.dcL),Math.abs(quality.s.dcR))*100,4)+" %"}
            Assessment {title:Ui.t("声道平衡","Balance");flag:!!quality.s.imbalance;na:App.current.channels===1;note:quality.status(flag,Ui.t("左右电平差在 3 dB 内","RMS difference within 3 dB"),Ui.t("左右电平差超过 3 dB","Channel RMS difference exceeds 3 dB"),na);value:Ui.unit(quality.s.balance,"dB")}
            Assessment {title:Ui.t("相位与声道","Phase");flag:!!quality.s.phaseWarning || !!quality.s.dualMono;na:App.current.channels===1;note:na?"Mono":quality.s.phaseWarning?Ui.t("两声道显著负相关","Strong negative correlation"):quality.s.dualMono?Ui.t("声道接近重复，可能是双单声道","Possible dual mono"):Ui.t("未见明显反相","No strong phase opposition");value:Ui.fmt(quality.s.correlation,4)}
            Assessment {title:Ui.t("频带边界","Bandwidth");flag:quality.s.cutoff>0;note:quality.status(flag,Ui.t("未检测到明显陡降","No abrupt upper cutoff detected"),Ui.t("高频能量陡降，建议检查声谱","Steep cutoff. Inspect the spectrogram."));value:Ui.freq(quality.s.cutoff||quality.s.highEdge)}
            Assessment {title:Ui.t("音源线索","Source clues");flag:!!quality.s.suspectLossy || !!quality.s.suspectUpsample;na:App.current.type==="tone";note:na?Ui.t("合成测试信号，不评估编码来源","Generated signal excluded"):quality.s.suspectUpsample?Ui.t("疑似升采样，需进一步验证","Possible upsampling. Verify source."):quality.s.suspectLossy?Ui.t("疑似有损来源，需进一步验证","Possible lossy source. Verify history."):Ui.t("未发现明显的频带受限线索","No marked bandwidth clue")}
            Assessment {title:Ui.t("动态压缩","Compression");flag:!!quality.s.compressed;note:quality.status(flag,Ui.t("未触发高响度低峰均比提示","No high-loudness, low-crest alert"),Ui.t("高响度、低峰均比，可能经过较强压缩","High loudness and low crest factor"));value:Ui.unit(quality.s.crest,"dB")}
            Assessment {title:Ui.t("解码状态","Decoder");error:quality.s.decodeErrors>0;note:quality.status(error,Ui.t("扫描时未报告解码异常","No decoder incident reported"),Ui.t("解码器报告异常","Decoder incidents found"));value:String(quality.s.decodeErrors||0)}
        }
    }
    Component {
        id:dynamics
        ScrollColumn {
            spacing:10;inset:16
            GridLayout {
                Layout.fillWidth:true;columns:quality.compact?2:3;columnSpacing:10;rowSpacing:9
                Repeater {
                    model:[
                        ["DR Meter · 3 s", "drMeter","dB",Ui.t("3 秒块次高采样峰值减高能量块的正弦校准 RMS","Second highest block sample peak minus sine-calibrated RMS of the loudest blocks")],
                        [Ui.t("RMS 百分位跨度","RMS Percentile Range"),"rmsPercentileRange","dB",Ui.t("非静音 100 ms 块的 P95 − P10","P95 minus P10 of active 100 ms blocks")],
                        [Ui.t("LRA · 响度范围","LRA · Loudness range"),"lra","LU","EBU Tech 3342"],
                        [Ui.t("峰均比","Crest factor"),"crest","dB",Ui.t("采样峰值减整段 RMS","Sample peak minus RMS")],
                        ["PLR","plr","dB",Ui.t("真峰值减综合响度","True peak minus integrated loudness")],
                        [Ui.t("PSR · 最小值","PSR · Minimum"),"psr","dB",Ui.t("同一 3 秒窗的真峰值减短时响度","True peak minus short-term loudness in a 3 s window")]
                    ]
                    Rectangle {
                        id:reading;required property var modelData
                        Layout.fillWidth:true;Layout.preferredWidth:1;Layout.preferredHeight:78
                        color:Ui.base;radius:5;border.color:Ui.hair
                        ColumnLayout {
                            anchors.fill:parent;anchors.margins:11;spacing:3
                            Txt {text:reading.modelData[0];Layout.fillWidth:true;color:Ui.muted}
                            Txt {text:Ui.unit(quality.s[reading.modelData[1]],reading.modelData[2]);size:19;numeric:true;strong:true;color:Ui.ink;Layout.fillWidth:true}
                        }
                        HoverHandler {id:hot}
                        Tip {visible:hot.hovered;text:reading.modelData[3]}
                    }
                }
            }
            RowLayout {
                Layout.fillWidth:true
                Section {Layout.fillWidth:true;text:Ui.t("短时峰响比","Peak to short-term loudness");glyph:"chart-line";hint:"PSR  ·  dB"}
                Btn {visible:quality.s.psrMinEnd!==undefined;glyph:"scan-line";flat:true;text:Ui.t("定位最低值","Locate minimum")
                    onClicked:quality.seek(Math.max(0,quality.s.psrMinEnd-3),quality.s.psrMinEnd)}
            }
            Chart {Layout.fillWidth:true;Layout.preferredHeight:Math.max(160,quality.height*.24);kind:"psrTimeline";timeAxis:true;allowSelection:false;showPlayhead:true}
            RowLayout {
                Layout.fillWidth:true;spacing:16
                Pair {Layout.fillWidth:true;label:Ui.t("最高 PSR","Max PSR");value:Ui.unit(quality.s.psrMax,"dB")}
                Pair {Layout.fillWidth:true;label:Ui.t("3 秒整块数","Complete DR blocks");value:String(quality.s.drBlocks??"—")}
            }
            RowLayout {
                Layout.fillWidth:true;spacing:16
                Pair {Layout.fillWidth:true;label:"RMS · P10";value:Ui.unit(quality.s.rmsP10,"dBFS")}
                Pair {Layout.fillWidth:true;label:"RMS · P95";value:Ui.unit(quality.s.rmsP95,"dBFS")}
            }
            Txt {visible:quality.s.drMeter===undefined;Layout.fillWidth:true;color:Ui.amber;text:Ui.t("DR Meter 需要至少两个有信号的完整 3 秒块。","DR Meter requires two complete 3 s blocks containing signal.")}
        }
    }
    Component {
        id:metrics
        ScrollColumn {
            spacing:12
            RowLayout {
                Layout.fillWidth:true;spacing:24
                Metrics {title:Ui.t("幅度与响度","Level & loudness")
                    rows:[[Ui.t("采样峰值","Peak"),Ui.unit(quality.s.peak,"dBFS")],["RMS",Ui.unit(quality.s.rms,"dBFS")],[Ui.t("峰均比","Crest factor"),Ui.unit(quality.s.crest,"dB")],["LRA",Ui.unit(quality.s.lra,"LU")],["PLR",Ui.unit(quality.s.plr,"dB")],[Ui.t("最大瞬时","Max momentary"),Ui.unit(quality.s.maxMoment,"LUFS")],[Ui.t("最大短时","Max short-term"),Ui.unit(quality.s.maxShort,"LUFS")],[Ui.t("噪声底估计","Floor est."),Ui.unit(quality.s.noiseFloor,"dBFS")],[Ui.t("非零位估计","Used bits"),Ui.unit(quality.s.quantBits,"bit",0)]]}
                Metrics {title:Ui.t("时频特征","Spectral features")
                    rows:[[Ui.t("质心","Centroid"),Ui.freq(quality.s.centroid)],[Ui.t("带宽","Bandwidth"),Ui.freq(quality.s.bandwidth)],["85% "+Ui.t("滚降","roll-off"),Ui.freq(quality.s.rolloff)],["95% "+Ui.t("滚降","roll-off"),Ui.freq(quality.s.roll95)],[Ui.t("平坦度","Flatness"),Ui.fmt(quality.s.flatness,6)],[Ui.t("通量","Flux"),Ui.fmt(quality.s.spectralFlux,5)],[Ui.t("首部静音","Start silence"),Ui.unit(quality.s.leading,"s",4)],[Ui.t("尾部静音","End silence"),Ui.unit(quality.s.trailing,"s",4)],[Ui.t("采样帧数","Frames"),String(quality.s.frames)]]}
            }
            Line {Layout.fillWidth:true}
            Section {Layout.fillWidth:true;text:Ui.t("长期功率谱密度","Power spectral density");glyph:"chart-line";hint:"dBFS / Hz"}
            Chart {Layout.fillWidth:true;Layout.preferredHeight:208;kind:"psd"}
        }
    }
    Component {
        id:channels
        ScrollColumn {
            spacing:10
            Repeater {
                model:quality.s.channelInfo||[]
                ColumnLayout {
                    required property var modelData
                    Layout.fillWidth:true
                    Section {Layout.fillWidth:true;text:"CH "+modelData.channel;hint:(modelData.drMeter===undefined?"":"DR Meter  "+Ui.unit(modelData.drMeter,"dB")+"    ·    ")+"TP  "+Ui.unit(modelData.truePeak,"dBTP",2)}
                    Level {Layout.fillWidth:true;channel:"";db:modelData.peak;rms:modelData.rms;tall:true}
                    RowLayout {
                        Layout.fillWidth:true;spacing:18
                        Pair {Layout.fillWidth:true;label:"RMS";value:Ui.unit(modelData.rms,"dBFS")}
                        Pair {Layout.fillWidth:true;label:"DC";value:Ui.fmt(modelData.dc,6)}
                        Pair {Layout.fillWidth:true;label:Ui.t("满幅","Clips");value:String(modelData.clips)}
                    }
                    Line {Layout.fillWidth:true;Layout.topMargin:5}
                }
            }
            Correlation {Layout.fillWidth:true;value:quality.s.correlation||0}
            Pair {Layout.fillWidth:true;label:Ui.t("左右延迟 · 起始片段","Inter-channel lag · opening");value:Ui.unit(quality.s.delayMs,"ms",4)+"  /  "+quality.s.delaySamples}
            Pair {Layout.fillWidth:true;label:Ui.t("立体声宽度","Width");value:Ui.unit(quality.s.width,"%",1)}
            Pair {Layout.fillWidth:true;label:"Mid / Side";value:Ui.db(quality.s.mid)+" / "+Ui.db(quality.s.side)+" dBFS"}
            Chart {Layout.fillWidth:true;Layout.preferredHeight:165;kind:"crosscorr"}
        }
    }
    Component {
        id:music
        ScrollColumn {
            spacing:9
            StatStrip {
                Layout.fillWidth:true;compact:true
                values:[[Ui.t("估计速度","Tempo"),Ui.fmt(quality.s.bpm,1),"BPM",Ui.accent],[Ui.t("调性","Key"),quality.s.key||"—",""],
                        [Ui.t("起音密度","Onset rate"),Ui.fmt(quality.s.onsetsPerSec,2),"/s"],[Ui.t("节拍置信度","Beat confidence"),quality.s.beatConfidence?Ui.fmt(quality.s.beatConfidence*100,0):"—","%"]]
            }
            Section {Layout.fillWidth:true;text:Ui.t("十二音级能量","Chroma profile");glyph:"music"}
            Chart {Layout.fillWidth:true;Layout.preferredHeight:154;kind:"chroma"}
            Section {Layout.fillWidth:true;text:Ui.t("和弦时间轴 · 估计","Estimated chord timeline");glyph:"clock";hint:(quality.details.chords||[]).length+" "+Ui.t("段","regions")}
            ListView {
                Layout.fillWidth:true;Layout.preferredHeight:68;clip:true;orientation:ListView.Horizontal;spacing:3
                model:quality.details.chords||[]
                ScrollBar.horizontal:ScrollBar{height:5}
                delegate:Btn {
                    required property var modelData
                    implicitWidth:Ui.clamp((modelData.to-modelData.from)*50,72,180);implicitHeight:54
                    text:modelData.label+"\n"+Ui.time(modelData.from);active:App.position>=modelData.from && App.position<modelData.to
                    onClicked:{App.seek(modelData.from);App.selectRange(modelData.from,modelData.to)}
                }
            }
            RowLayout {
                Layout.fillWidth:true;spacing:16
                ColumnLayout {Layout.fillWidth:true;Layout.preferredWidth:1
                    Section {Layout.fillWidth:true;text:Ui.t("自相似矩阵","Self-similarity")}
                    Chart {Layout.fillWidth:true;Layout.preferredHeight:210;kind:"similarity"}
                }
                ColumnLayout {Layout.fillWidth:true;Layout.preferredWidth:1
                    Section {Layout.fillWidth:true;text:"MFCC"}
                    Chart {Layout.fillWidth:true;Layout.preferredHeight:210;kind:"mfcc"}
                }
            }
            Txt {Layout.fillWidth:true;wrapMode:Text.Wrap;elide:Text.ElideNone;color:Ui.muted;text:Ui.t("结果基于起音、频谱峰和音级模板。短片段、噪声、非调性材料可能无法可靠估计。","Estimates use onsets, spectral peaks and pitch-class templates. Short clips, noise and atonal material may yield unreliable results.")}
        }
    }
    Component {
        id:events
        ColumnLayout {
            spacing:0
            property int selected:0
            readonly property var entries:[quality.details.clips||[],quality.details.silence||[],quality.details.sections||[],quality.details.onsets||[],quality.details.beats||[]]
            RowLayout {
                Layout.margins:11;Layout.fillWidth:true
                Choice {Layout.preferredWidth:185;model:[Ui.t("满幅区间","Full-scale regions"),Ui.t("静音区间","Silent regions"),Ui.t("结构变化候选","Section changes"),Ui.t("起音","Onsets"),Ui.t("节拍","Beats")];onActivated:i=>parent.parent.selected=i}
                Txt {text:(parent.parent.entries[parent.parent.selected]||[]).length+Ui.t(" 个事件"," events");color:Ui.muted;size:11}
            }
            ListView {
                id:eventlist
                Layout.fillHeight:true;Layout.fillWidth:true;clip:true
                model:parent.entries[parent.selected]||[]
                ScrollBar.vertical:ScrollBar{width:7}
                delegate:Btn {
                    required property int index;required property var modelData
                    property real at:typeof modelData==="number"?modelData:(modelData.from??modelData.time??0)
                    property real until:modelData.to??at
                    width:eventlist.width;flat:true;alignLeft:true;corner:0;implicitHeight:36;glyph:"flag"
                    text:(index+1)+"     "+Ui.time(at,true)+(until>at?"   –   "+Ui.time(until,true):"")
                    onClicked:quality.seek(at,until)
                }
                Txt {visible:!eventlist.count;anchors.centerIn:parent;text:Ui.t("未检测到此类事件","No events detected");color:Ui.muted}
            }
        }
    }
}

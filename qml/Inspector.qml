import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import Auralis

Box {
    id:rail
    property int page:Ui.shell?Ui.shell.page:Math.min(4,App.prefs.space)
    readonly property bool live:page===2
    readonly property bool offline:page===3
    readonly property bool compact:width<236
    readonly property bool low:height<(live?815:640)*Ui.scale
    readonly property real fieldWidth:Math.max(101,width*.51)
    readonly property var t:page===0 && Ui.shell?.libraryFocus?Ui.shell.libraryFocus:App.current
    readonly property var s:App.report
    readonly property var m:App.compare.round?{}:page<5 && Ui.shell?.frozen?hold:App.meters
    property var hold:({})
    property int tab:0
    property string focused:""
    Connections {target:Ui.shell;function onFrozenChanged(){if(Ui.shell.frozen)rail.hold=Ui.copy(App.meters)}}
    onPageChanged:{tab=0;scroll.contentY=0}
    readonly property var labels:Ui.en?["File properties","Track details","Analyzer","Measurement","Report","ABX test","Output meters","Test setup"]:["文件属性","曲目信息","仪表参数","测量参数","分析报告","ABX 盲听","输出电平","测量参数"]
    component Hint:Txt {Layout.fillWidth:true;wrapMode:Text.Wrap;elide:Text.ElideNone;color:Ui.muted;size:11;lineHeight:1.3}
    component Opt:FormLine {
        id:op
        property string key
        property var options
        property var values:[]
        Choice {
            Layout.preferredWidth:rail.fieldWidth
            dropWidth:Math.max(width,161)
            model:op.options
            selectedIndex:op.values.length?Ui.first(op.values,App.prefs[op.key]):(App.prefs[op.key]||0)
            onActivated:i=>App.setting(op.key,op.values.length?op.values[i]:i)
        }
    }
    component SwitchLine:FormLine {
        id:l
        property string key
        Toggle {checked:!!App.prefs[l.key];onToggled:App.setting(l.key,checked);tip:l.label}
    }
    component NetworkInfo:ColumnLayout {
        readonly property bool rtp:App.device.packets!==undefined
        Layout.fillWidth:true;spacing:6
        Section {Layout.fillWidth:true;text:Ui.t("网络状态","Stream status");glyph:"radio"}
        Pair {Layout.fillWidth:true;label:Ui.t("连接状态","Connection");value:App.status===0?Ui.t("已停止","Stopped"):App.device.waiting?Ui.t("缓冲中","Buffering"):Ui.t("已连接","Connected");ink:App.status===0?Ui.dim:App.device.waiting?Ui.amber:Ui.green;mono:false}
        Pair {Layout.fillWidth:true;label:Ui.t("源采样率","Source rate");value:Ui.rate(App.device.source?.rate)}
        Pair {Layout.fillWidth:true;label:Ui.t("接收速率","Receive");value:Ui.unit(App.device.kbps,"kbps",1)}
        Pair {Layout.fillWidth:true;label:Ui.t("已解码缓冲","Buffered");value:Ui.unit(App.device.buffered,"ms",0)}
        Pair {Layout.fillWidth:true;label:Ui.t("本机排队时长","Local queue");value:Ui.unit(App.device.localDelay,"ms",1)}
        Pair {Layout.fillWidth:true;label:Ui.t("RTP 丢包率","RTP loss");value:Ui.unit(App.device.loss,"%",2);ink:App.device.lost?Ui.amber:Ui.text}
        Pair {visible:parent.rtp;Layout.fillWidth:true;label:Ui.t("接收 / 丢失","Received / lost");value:String(App.device.packets||0)+" / "+(App.device.lost||0)}
        Pair {visible:parent.rtp;Layout.fillWidth:true;label:Ui.t("迟到 / 无效","Late / invalid");value:String(App.device.late||0)+" / "+(App.device.bad||0)}
        Pair {visible:parent.rtp;Layout.fillWidth:true;label:Ui.t("到达抖动","Jitter");value:Ui.unit(App.device.jitter,"ms",2)}
    }
    component Meters:ColumnLayout {
        id:metersColumn
        Layout.fillWidth:true
        spacing:rail.low?4:7
        Section {Layout.fillWidth:true;text:Ui.t("电平与响度","Levels & loudness");glyph:"chart-column";hint:"dBFS"}
        Repeater {
            model:["L","R"]
            Level {
                required property string modelData
                Layout.fillWidth:true;channel:modelData;tall:true
                db:rail.m["peak"+modelData]??-180;rms:rail.m["rms"+modelData]??-180
            }
        }
        RowLayout {
            Layout.fillWidth:true;Layout.leftMargin:17;Layout.rightMargin:44;Layout.topMargin:-4;spacing:0
            Repeater {model:["−60","−36","−18","−6","0"];Txt{required property string modelData;required property int index;text:modelData;numeric:true;size:9;color:Ui.dim;Layout.fillWidth:index!==4;horizontalAlignment:Text.AlignLeft}}
        }
        Line {Layout.fillWidth:true;Layout.topMargin:3}
        GridLayout {
            Layout.fillWidth:true;columns:2;rowSpacing:rail.low?7:12;columnSpacing:9
            Repeater {
                model:[{name:Ui.t("综合响度","Integrated"),key:"lufs",unit:"LUFS"},{name:Ui.t("真峰值","True peak"),key:"truePeak",unit:"dBTP"},
                       {name:Ui.t("短时响度","Short-term"),key:"shortTerm",unit:"LUFS"},{name:Ui.t("响度范围","Range"),key:"lra",unit:"LU"}]
                delegate:ColumnLayout {
                    required property var modelData
                    Layout.fillWidth:true;Layout.preferredWidth:1;spacing:2
                    Txt {text:modelData.name;size:11;color:Ui.muted}
                    RowLayout {spacing:5
                        Txt {text:modelData.key==="lra" && !(rail.m.lra>=0)?"—":Ui.db(rail.m[modelData.key]);size:rail.compact?16:19;numeric:true;color:modelData.key==="lufs"?Ui.accent:modelData.key==="truePeak" && rail.m.truePeak>=0?Ui.red:Ui.ink}
                        Txt {Layout.alignment:Qt.AlignBottom;Layout.bottomMargin:2;text:modelData.unit;size:10;numeric:true;color:Ui.dim}
                    }
                }
            }
        }
        Line {Layout.fillWidth:true;Layout.topMargin:4}
        Pair {Layout.fillWidth:true;label:Ui.t("峰均比","Crest factor");value:Ui.unit(rail.m.crest,"dB",1)}
        Pair {Layout.fillWidth:true;label:"PLR";value:Ui.unit(rail.m.plr,"dB",1);tip:Ui.t("真峰值减综合响度","True peak minus integrated loudness")}
        Pair {Layout.fillWidth:true;label:"PSR · 3 s";value:Ui.unit(rail.m.psr,"dB",1);tip:Ui.t("3 秒真峰值减同窗短时响度","True peak minus short-term loudness over the same 3 s")}
        Pair {Layout.fillWidth:true;label:Ui.t("削波计数","Clips");value:rail.m.clips===undefined?"—":String(rail.m.clips);ink:rail.m.clips?Ui.red:Ui.green}
        Pair {Layout.fillWidth:true;label:Ui.t("立体声宽度","Stereo width");value:Ui.unit(rail.m.width,"%",1)}
        Pair {Layout.fillWidth:true;label:Ui.t("左右平衡","Balance");value:Ui.unit(rail.m.balance,"dB",1)}
    }
    ColumnLayout {
        anchors.fill:parent;anchors.margins:1;spacing:0
        Rectangle {
            Layout.fillWidth:true;Layout.preferredHeight:41;color:Ui.head
            RowLayout {
                anchors.fill:parent;anchors.leftMargin:13;anchors.rightMargin:6;spacing:7
                Icon {name:rail.live||rail.offline?"sliders-horizontal":rail.page===5?"headphones":rail.page===6?"chart-column":"file-chart-column";side:15;ink:Ui.accent}
                Txt {text:rail.labels[rail.page];size:13;color:Ui.ink;strong:true;Layout.fillWidth:true}
                Btn {
                    visible:rail.live;glyph:"settings-2";iconSize:15;implicitWidth:26;implicitHeight:26;flat:true
                    tip:Ui.t("更多仪表设置","More instrument settings")
                    onClicked:Ui.shell.openSettings(2)
                }
                Btn {
                    glyph:rail.live?"rotate-ccw":"settings-2";iconSize:14;implicitWidth:25;implicitHeight:25;flat:true
                    tip:rail.live?Ui.t("恢复仪表参数","Reset instruments"):Ui.t("设置","Settings")
                    onClicked:if(rail.live) App.resetSettings("analysis");else Ui.shell.openSettings(rail.offline?2:rail.page===6?1:0)
                }
            }
        }
        Line {Layout.fillWidth:true}
        ScrollColumn {
            id:scroll;Layout.fillHeight:true;Layout.fillWidth:true;inset:rail.compact?10:13;spacing:rail.low?6:9
            Loader {
                Layout.fillWidth:true;Layout.preferredHeight:item?item.implicitHeight:1
                sourceComponent:[fileInfo,fileInfo,liveInfo,offlineInfo,qualityInfo,compareInfo,dspInfo,toolsInfo][rail.page]
            }
        }
    }
    Component {
        id:liveInfo
        ColumnLayout {
            spacing:rail.low?4:8
            Opt {label:Ui.t("FFT 点数","FFT size");key:"fft";values:Ui.fftSizes;options:Ui.choices(values)}
            Opt {label:Ui.t("窗函数","Window");key:"window";options:Ui.windows}
            Opt {label:Ui.t("声道","Channel");key:"channel";options:Ui.channels}
            FormLine {
                label:Ui.t("频率轴","Frequency")
                RowLayout {
                    Layout.preferredWidth:rail.fieldWidth;spacing:2
                    Repeater {model:[Ui.t("对数","Log"),Ui.t("线性","Linear")]
                        Btn {required property int index;required property string modelData;text:modelData;active:App.prefs.log===(index===0);Layout.fillWidth:true;Layout.preferredWidth:1;implicitHeight:27;fontSize:11;onClicked:App.setting("log",index===0)}
                    }
                }
            }
            Opt {label:Ui.t("动态范围","Range");key:"floor";values:[-60,-72,-84,-96,-108,-120,-144,-168];options:values.map(x=>-x+" dB")}
            FormLine {label:Ui.t("平滑","Smoothing")
                Slide {Layout.preferredWidth:Math.max(40,rail.fieldWidth-61);compact:true;from:0;to:600;stepSize:10;value:App.prefs.smooth;onMoved:App.setting("smooth",value)}
                Txt {Layout.preferredWidth:52;horizontalAlignment:Text.AlignRight;text:Math.round(App.prefs.smooth)+" ms";numeric:true;size:11;color:Ui.accent}
            }
            SwitchLine {label:Ui.t("峰值保持","Peak hold");key:"hold"}
            Opt {label:Ui.t("色谱","Palette");key:"palette";options:Ui.palettes}
            Opt {label:Ui.t("叠加曲线","Overlay");key:"overlay";options:[Ui.t("关闭","Off"),Ui.t("右声道","Right"),Ui.t("处理前","Pre-DSP")]}
            Line {Layout.fillWidth:true;color:Ui.rim;Layout.topMargin:3}
            Meters {}
        }
    }
    Component {
        id:fileInfo
        ColumnLayout {
            spacing:7
            Txt {text:Ui.title(rail.t);size:15;strong:true;Layout.fillWidth:true;color:Ui.ink;wrapMode:Text.Wrap;maximumLineCount:3}
            Txt {text:Ui.artist(rail.t);Layout.fillWidth:true;size:12;color:Ui.muted;visible:!Ui.live(rail.t)}
            NetworkInfo {visible:rail.t.type==="stream"}
            RowLayout {
                visible:rail.t.type==="file"
                spacing:0
                Repeater {
                    model:5
                    Btn {required property int index;flat:true;glyph:"star";iconSize:16;implicitWidth:24;implicitHeight:24;filled:(rail.t.rating||0)>index;ink:filled?Ui.amber:Ui.dim;onClicked:App.library.rate(rail.t.id,rail.t.rating===index+1?0:index+1)}
                }
            }
            Line {Layout.fillWidth:true;Layout.topMargin:6}
            Repeater {
                model:[["album",Ui.t("专辑","Album")],["genre",Ui.t("流派","Genre")],["date",Ui.t("年份","Year")],["composer",Ui.t("作曲者","Composer")],["publisher",Ui.t("发行商","Publisher")],["disc",Ui.t("盘号","Disc")],["track",Ui.t("音轨","Track")],["encoder",Ui.t("编码器","Encoder")]]
                Pair {required property var modelData;visible:!!rail.t[modelData[0]];Layout.fillWidth:true;label:modelData[1];value:rail.t[modelData[0]]||"";mono:false}
            }
            /*@full*/Btn {visible:rail.t.type==="file";glyph:"split";text:Ui.t("音源分离","Separate stems");Layout.fillWidth:true;onClicked:Ui.shell.openAi(rail.t,2)}/*@end*/
            Btn {visible:rail.t.type==="file";glyph:"info";text:Ui.t("歌曲信息","Track information");Layout.fillWidth:true;onClicked:Ui.shell.openDetails(rail.t)}
            Btn {visible:rail.page!==1 && rail.t.type==="file";glyph:"file-text";text:Ui.t("导入歌词","Import lyrics");Layout.fillWidth:true;onClicked:Ui.shell.openLyrics(rail.t)}
            Btn {visible:rail.t.type==="file";glyph:"image";text:Ui.t("管理封面","Choose artwork");Layout.fillWidth:true;onClicked:Ui.shell.openDialog("artwork",{"ids":[rail.t.id],"entry":rail.t})}
            Btn {visible:rail.t.type==="file" && !rail.t.cue && !rail.t.sacdTrack;glyph:"tags";text:Ui.t("编辑标签","Edit tags");Layout.fillWidth:true;onClicked:Ui.shell.openDialog("tags",{"ids":[rail.t.id],"entry":rail.t})}
            Line {Layout.fillWidth:true;Layout.topMargin:7}
            Section {Layout.fillWidth:true;text:Ui.t("技术信息","Technical details");glyph:"binary"}
            Pair {Layout.fillWidth:true;label:Ui.t("编码","Codec");value:rail.t.codec||rail.t.format||"—"}
            Pair {Layout.fillWidth:true;label:Ui.t("采样率","Sample rate");value:Ui.rate(rail.t.dsdRate||rail.t.rate)}
            Pair {Layout.fillWidth:true;label:Ui.t("位深","Bit depth");value:rail.t.bits?rail.t.bits+" bit":"—"}
            Pair {Layout.fillWidth:true;label:Ui.t("声道","Channels");value:String(rail.t.layout||rail.t.channels||"—")}
            Pair {Layout.fillWidth:true;label:Ui.t("码率","Bit rate");value:rail.t.kbps?rail.t.kbps+" kbps":"—"}
            Pair {Layout.fillWidth:true;label:Ui.t("时长","Duration");value:Ui.time(rail.t.duration,true)}
            Pair {Layout.fillWidth:true;label:Ui.t("播放次数","Play count");value:String(rail.t.plays||0)}
            Pair {Layout.fillWidth:true;label:Ui.t("收听时间","Listened");value:Ui.time(rail.t.listened||0)}
            Btn {visible:rail.t.type==="file";glyph:"folder-open";text:Ui.t("在文件夹中显示","Show in folder");Layout.fillWidth:true;onClicked:App.reveal(rail.t.path)}
        }
    }
    Component {
        id:offlineInfo
        ColumnLayout {
            spacing:7
            Opt {label:Ui.t("FFT 点数","FFT size");key:"analysisFft";values:Ui.fftSizes;options:Ui.choices(values)}
            Opt {label:Ui.t("窗函数","Window");key:"analysisWindow";options:Ui.windows}
            Opt {label:Ui.t("重叠率","Overlap");key:"overlap";values:[1,2,4,8];options:["0%","50%","75%","87.5%"]}
            Opt {label:Ui.t("测量声道","Channel");key:"analysisChannel";options:Ui.channels}
            Pair {Layout.fillWidth:true;label:"Δf";value:Ui.unit(rail.s.binHz,"Hz",3)}
            Pair {Layout.fillWidth:true;label:"Δt";value:Ui.unit(rail.s.hopMs,"ms",3)}
            Line {Layout.fillWidth:true}
            Section {Layout.fillWidth:true;text:Ui.t("频带能量","Band energy");glyph:"chart-column"}
            FormLine {label:Ui.t("下限","Low");Num {Layout.preferredWidth:rail.fieldWidth;value:App.prefs.low;minimum:0;maximum:(rail.t.rate||48000)/2-1;decimals:0;suffix:"Hz";onEdited:n=>App.setting("low",n)}}
            FormLine {label:Ui.t("上限","High");Num {Layout.preferredWidth:rail.fieldWidth;value:App.prefs.high||((rail.t.rate||48000)/2);minimum:1;maximum:(rail.t.rate||48000)/2;decimals:0;suffix:"Hz";onEdited:n=>App.setting("high",n)}}
            Pair {Layout.fillWidth:true;label:Ui.t("能量占比","Share");value:Ui.unit(rail.s.bandShare,"%",2);ink:Ui.accent}
            Pair {Layout.fillWidth:true;label:Ui.t("频带 RMS","Band RMS");value:Ui.unit(rail.s.bandDb,"dB",2)}
            Line {Layout.fillWidth:true}
            Section {Layout.fillWidth:true;text:Ui.t("时间选区","Selection");glyph:"scan-line"}
            Pair {Layout.fillWidth:true;label:Ui.t("起点","Start");value:Ui.time(App.from,true)}
            Pair {Layout.fillWidth:true;label:Ui.t("终点","End");value:Ui.time(App.to,true)}
            Pair {Layout.fillWidth:true;label:Ui.t("采样帧数","Frames");value:String(Math.round((App.to-App.from)*(rail.t.rate||0)))}
            Btn {Layout.fillWidth:true;primary:true;glyph:"activity";text:Ui.t("测量选区","Measure selection");enabled:App.to>App.from && !App.job.active;onClicked:App.analyzeNow(true,true)}
            Repeater {
                model:App.region.frames?[["rms","RMS","dBFS"],["truePeak",Ui.t("真峰值","True peak"),"dBTP"],["lufs",Ui.t("响度","Loudness"),"LUFS"],["bandShare",Ui.t("频带占比","Band share"),"%"],["clips",Ui.t("削波","Clips"),""]]:[]
                Pair {required property var modelData;Layout.fillWidth:true;label:modelData[1];value:Ui.unit(App.region[modelData[0]],modelData[2],modelData[0]==="clips"?0:2);ink:Ui.accent}
            }
            Btn {visible:!!App.region.frames;text:Ui.t("导出选区报告","Selection report");glyph:"download";Layout.fillWidth:true;onClicked:Ui.shell.saveAs("region")}
            Btn {Layout.fillWidth:true;text:Ui.t("标记区域测量","Marked ranges");glyph:"bookmark";onClicked:Ui.shell.markedRanges()}
        }
    }

    Component {
        id:qualityInfo
        ColumnLayout {
            spacing:9
            Section {Layout.fillWidth:true;text:Ui.t("报告导出","Export");glyph:"file-down"}
            Repeater {
                model:["html","pdf","json","csv","svg"]
                Btn {
                    required property string modelData
                    Layout.fillWidth:true;alignLeft:true;glyph:modelData==="csv"?"file-spreadsheet":modelData==="json"?"file-json":modelData==="svg"?"chart-line":"file-text"
                    text:modelData.toUpperCase()+"   "+(modelData==="svg"?Ui.t("平均频谱","Mean spectrum"):modelData==="csv" || modelData==="json"?Ui.t("测量数据","Measurement data"):Ui.t("分析报告","Report"))
                    enabled:!!rail.s.frames;onClicked:Ui.shell.saveAs("report",modelData)
                }
            }
            Line {Layout.fillWidth:true}
            Section {Layout.fillWidth:true;text:Ui.t("批量任务","Batch jobs");glyph:"layers"}
            Btn {Layout.fillWidth:true;text:Ui.t("分析当前队列","Analyze queue");glyph:"list-music";enabled:!App.job.active;onClicked:App.analyzeBatch(false)}
            Btn {Layout.fillWidth:true;text:Ui.t("分析筛选结果","Analyze filtered library");glyph:"library";enabled:!App.job.active && App.library.count>0;onClicked:App.analyzeBatch(true)}
            Btn {Layout.fillWidth:true;text:Ui.t("导出媒体库 CSV","Export library CSV");glyph:"file-spreadsheet";tip:Ui.t("含播放次数和评分","Includes play counts and ratings");enabled:App.library.count>0 && !App.job.active;onClicked:Ui.shell.saveAs("library","csv",{title:"Auralis",activity:true})}
            Btn {Layout.fillWidth:true;text:Ui.t("多文件汇总报告","Multi-file report");glyph:"file-chart-column";enabled:App.library.count>0;onClicked:Ui.shell.saveAs("group")}
            Hint {visible:App.job.type==="batch";text:(App.job.workers||1)+Ui.t(" 路并行  ·  "," workers  ·  ")+(App.job.progress||0)+"%\n"+(App.job.item||"")}
            Line {Layout.fillWidth:true}
            Btn {glyph:"badge-check";text:Ui.t("精度验证","Accuracy results");Layout.fillWidth:true;onClicked:Ui.shell.openAccuracy()}
        }
    }
    Component {
        id:compareInfo
        ColumnLayout {
            spacing:10
            Btn {
                Layout.fillWidth:true;text:App.compare.round?Ui.t("试听 X","Listen to X"):Ui.t("开始新一轮","Start new trial")
                enabled:!!App.compare.a.type && !!App.compare.b.type && App.job.type!=="compare"
                primary:true;glyph:"headphones";onClicked:if(App.compare.round)App.listen("X");else App.blindAction("start")
            }
            RowLayout {
                Layout.fillWidth:true
                Repeater {model:["A","B"];Btn {required property string modelData;Layout.fillWidth:true;text:"X = "+modelData;enabled:App.compare.round;onClicked:App.blindAction(modelData)}}
            }
            Btn {visible:App.compare.round;flat:true;Layout.fillWidth:true;text:Ui.t("放弃本轮","Discard trial");onClicked:App.blindAction("abort")}
            Line {Layout.fillWidth:true}
            Section {Layout.fillWidth:true;text:Ui.t("试验统计","Trial statistics");glyph:"chart-column"}
            Pair {Layout.fillWidth:true;label:Ui.t("答对 / 总数","Correct / total");value:App.compare.correct+" / "+App.compare.trials;ink:Ui.accent}
            Pair {Layout.fillWidth:true;label:Ui.t("正确率","Accuracy");value:App.compare.trials?Ui.fmt(100*App.compare.correct/App.compare.trials,1)+" %":"—"}
            Pair {Layout.fillWidth:true;label:Ui.t("单侧 p 值","One-sided p");value:App.compare.trials?Number(App.compare.probability).toPrecision(5):"—";ink:App.compare.probability<.05?Ui.green:Ui.text}
            Pair {visible:App.compare.trials>0;Layout.fillWidth:true;label:Ui.t("95% 区间","95% CI");value:Ui.fmt(100*App.compare.statistics.wilsonLow,1)+" – "+Ui.fmt(100*App.compare.statistics.wilsonHigh,1)+" %"}
            Hint {visible:App.compare.trials>0;text:App.compare.statistics.significant05?Ui.t("单侧检验达到显著水平 (α = 0.05)。","Significant at α = 0.05, one-sided."):Ui.t("尚未达到显著水平 (α = 0.05)。","Not significant at α = 0.05.")}
            Hint {text:Ui.t("预先确定试验次数。反复查看 p 值并提前停止会改变统计解释。","Choose the number of trials before starting. Stopping early based on p changes its interpretation.")}
            RowLayout {
                Layout.fillWidth:true
                Btn {Layout.fillWidth:true;glyph:"download";text:"JSON";onClicked:Ui.shell.saveAs("compare","json")}
                Btn {Layout.fillWidth:true;glyph:"rotate-ccw";text:Ui.t("重置","Reset");onClicked:App.blindAction("reset")}
            }
            Repeater {
                model:App.compare.log.slice(0,12)
                Pair {required property var modelData;Layout.fillWidth:true;label:"#"+modelData.trial+"  ·  X = "+modelData.actual;value:modelData.answer+"    "+(modelData.correct?"✓":"×");ink:modelData.correct?Ui.green:Ui.red}
            }
        }
    }
    Component {
        id:dspInfo
        ColumnLayout {
            spacing:8
            Opt {label:Ui.t("测量点","Meter tap");key:"tap";options:Ui.taps}
            Opt {label:Ui.t("叠加","Overlay");key:"overlay";options:[Ui.t("关闭","Off"),"R",Ui.t("原始","Source")]}
            Pair {Layout.fillWidth:true;label:Ui.t("增益衰减","Reduction");value:Ui.unit(App.device.reduction,"dB",2);ink:Ui.amber}
            Meters {}
            Line {Layout.fillWidth:true;Layout.topMargin:8}
            Section {Layout.fillWidth:true;text:Ui.t("速度与音高","Speed & pitch");glyph:"gauge"}
            FormLine {label:Ui.t("播放速度","Speed");Num {Layout.preferredWidth:rail.fieldWidth;value:App.prefs.speed;minimum:.5;maximum:2;step:.05;decimals:2;suffix:"×";onEdited:n=>App.setting("speed",n)}}
            FormLine {label:Ui.t("移调","Pitch");Num {Layout.preferredWidth:rail.fieldWidth;value:App.prefs.pitch;minimum:-12;maximum:12;step:1;decimals:1;suffix:"st";onEdited:n=>App.setting("pitch",n)}}
            Btn {Layout.fillWidth:true;glyph:"file-down";text:Ui.t("导出处理后音频","Render processed audio");onClicked:Ui.shell.openDialog("render")}
        }
    }
    Component {
        id:toolsInfo
        ColumnLayout {
            spacing:9
            Section {Layout.fillWidth:true;glyph:"mic";text:Ui.t("设备与信号","Signal & devices")}
            Btn {Layout.fillWidth:true;glyph:"mic";text:Ui.t("麦克风与系统回环","Input & loopback");onClicked:Ui.shell.openDialog("input")}
            Btn {Layout.fillWidth:true;glyph:"radio";text:Ui.t("网络音频流","Network stream");onClicked:Ui.shell.openDialog("stream")}
            Btn {Layout.fillWidth:true;glyph:"speaker";text:Ui.t("输出设置","Output settings");onClicked:Ui.shell.openSettings(1)}
            Line {Layout.fillWidth:true}
            Pair {Layout.fillWidth:true;label:Ui.t("输入","Source");value:Ui.title(rail.t);mono:false}
            Pair {Layout.fillWidth:true;label:Ui.t("信号峰值","Signal peak");value:Ui.unit(rail.m.peak,"dBFS",2)}
            Pair {Layout.fillWidth:true;label:Ui.t("主频率","Peak bin");value:Ui.freq(rail.m.dominant)}
            Pair {Layout.fillWidth:true;label:Ui.t("相关系数","Correlation");value:Ui.fmt(rail.m.correlation,4)}
            Pair {Layout.fillWidth:true;label:Ui.t("输入采样率","Input rate");value:Ui.rate(rail.m.rate)}
            Pair {Layout.fillWidth:true;label:Ui.t("缓冲区","Buffer");value:Ui.unit(App.device.bufferMs,"ms",1)}
            NetworkInfo {visible:rail.t.type==="stream"}
            Pair {Layout.fillWidth:true;label:Ui.t("缓冲欠载","Underruns");value:String(App.device.underruns||0)}
            Line {Layout.fillWidth:true}
            Section {Layout.fillWidth:true;glyph:"triangle-alert";text:Ui.t("测量注意事项","Measurement notes")}
            Hint {text:Ui.t("THD / IMD 需已知信号，SPL 需声级计校准。","Use known tones for THD / IMD and a calibrated meter for SPL.")}
        }
    }
}


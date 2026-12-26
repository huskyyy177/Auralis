import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import Auralis
Item {
    id:work
    readonly property var host:Window.window
    readonly property var g:App.generator
    readonly property var resultData:App.measurement
    readonly property bool has:!!resultData.frames
    readonly property bool narrow:width<820
    readonly property bool tight:width<660
    readonly property var rates:[32000,44100,48000,88200,96000,176400,192000,352800,384000]
    readonly property var methods:Ui.en?["Single tone · THD+N","Two tones · IMD","Impulse · RT60 / ETC","Transfer · R / L"]:["单音 · THD+N","双音 · IMD","脉冲 · RT60 / ETC","双通道传递函数 · R / L"]
    readonly property var channels:Ui.channels.slice(1)
    readonly property var graphs:Ui.en?["Magnitude","Phase","Group delay","Decay · EDC / ETC"]:["幅频响应","相频响应","群延迟","能量衰减 · EDC / ETC"]
    readonly property bool hasFreq:(g.kind>=1 && g.kind<=4) || (g.kind>=8 && g.kind<=10)
    readonly property int hz:generatorInput?g.rate:App.current.rate||48000
    property int method:App.layouts["7"]?.method??0
    property int channel:0
    property bool generatorInput:true
    property real baseFreq:997
    property real secondFreq:18000
    property real start:0
    property real span:3
    property real calibration:App.layouts["7"]?.calibration??94
    property bool calibrated:App.layouts["7"]?.calibrated??false
    property int graph:0
    property bool asTable:false
    function set(k,n){App.setGenerator(k,n)}
    function save(){work.host.saveLayout({method:method,calibrated:calibrated,calibration:calibration})}
    function choose(k) {
        set("kind",k)
        if(k===1 || k===10 || k===11 || k===13) method=k===1?0:k===10?1:k===11?2:3
        if(k===8 || k===9) {set("freq",20);set("end",Math.min(20000,g.rate*.46))}
        if(k===10){set("freq",Math.min(g.rate*.37,18000));set("end",Math.min(g.rate*.4,19000))}
        if(k===1)set("freq",997)
        if(g.route===4 && (k<5 || k>7))set("route",0)
        save()
    }
    function measure(){
        graph=method===2?3:0;asTable=false
        App.measure({type:method,useGenerator:generatorInput,channel:channel+1,
            freq:generatorInput?g.freq:baseFreq,end:generatorInput?g.end:secondFreq,from:start,duration:span,
            calibrated:calibrated,splOffset:calibration})
    }
    Connections {
        target:work.host
        function onSyncLayout(){const x=App.layouts["7"]||{};work.method=x.method??0;work.calibrated=x.calibrated??false;work.calibration=x.calibration??94}
    }
    RowLayout {
        anchors.fill:parent;spacing:6
        Box {
            Layout.preferredWidth:work.tight?190:work.narrow?222:260;Layout.fillHeight:true
            ColumnLayout {
                anchors.fill:parent;anchors.margins:1;spacing:0
                RowLayout {
                    Layout.fillWidth:true;Layout.preferredHeight:43;Layout.leftMargin:12;Layout.rightMargin:7;spacing:7
                    Icon {name:"waves";side:15;ink:Ui.accent}
                    Txt {text:Ui.t("信号发生器","Generator");color:Ui.ink;strong:true;size:14;Layout.fillWidth:true}
                    Btn {glyph:"rotate-ccw";iconSize:15;flat:true;tip:Ui.t("恢复默认信号","Reset generator");onClicked:{App.resetSettings("generator");work.method=0}}
                }
                Line {Layout.fillWidth:true}
                ScrollColumn {
                    Layout.fillWidth:true;Layout.fillHeight:true;inset:work.tight?9:13;spacing:10
                    Choice {
                        model:{let locale=Ui.en;return App.signalLabels()}
                        selectedIndex:work.g.kind;Layout.fillWidth:true;onActivated:i=>work.choose(i)
                    }
                    FormLine {
                        label:Ui.t("采样率",work.tight?"Rate":"Sample rate")
                        Choice {
                            Layout.preferredWidth:work.tight?101:114;model:work.rates.map(r=>Ui.rate(r));mono:true;selectedIndex:Ui.first(work.rates,work.g.rate)
                            onActivated:i=>{let r=work.rates[i];work.set("rate",r);if(work.g.freq>r*.49)work.set("freq",r*.45);if(work.g.end>r*.49)work.set("end",r*.48)}
                        }
                    }
                    FormLine {
                        label:Ui.t("时长","Duration")
                        Num {value:work.g.seconds;minimum:.1;maximum:3600;decimals:2;suffix:"s";onEdited:n=>work.set("seconds",n)}
                    }
                    FormLine {
                        label:work.g.kind===10?"f₁":work.g.kind===8 || work.g.kind===9?Ui.t("起始频率","Start"):Ui.t("频率",work.tight?"Freq.":"Frequency");visible:work.hasFreq
                        Num {Layout.preferredWidth:110;value:work.g.freq;minimum:.1;maximum:work.g.rate*.49;step:1;decimals:2;suffix:"Hz";onEdited:n=>work.set("freq",n)}
                    }
                    FormLine {
                        visible:work.g.kind>=8 && work.g.kind<=10;label:work.g.kind===10?"f₂":Ui.t("截止频率","End")
                        Num {Layout.preferredWidth:110;value:work.g.end;minimum:.1;maximum:work.g.rate*.49;step:1;decimals:2;suffix:"Hz";onEdited:n=>work.set("end",n)}
                    }
                    FormLine {
                        visible:work.g.kind===12;label:Ui.t("周期","Period")
                        Num {value:work.g.period;minimum:.001;maximum:3600;decimals:3;suffix:"s";onEdited:n=>work.set("period",n)}
                    }
                    FormLine {
                        visible:work.hasFreq || work.g.kind===14;label:Ui.t("右声道相位","R phase")
                        Num {value:work.g.phase;minimum:-180;maximum:180;suffix:"°";onEdited:n=>work.set("phase",n)}
                    }
                    Choice {
                        Layout.fillWidth:true
                        model:[Ui.t("双声道","Dual channel"),Ui.t("仅左声道","Left only"),Ui.t("仅右声道","Right only"),Ui.t("右声道反相","Invert right")].concat(work.g.kind>=5 && work.g.kind<=7?[Ui.t("独立噪声","Independent noise")]:[])
                        selectedIndex:work.g.route;onActivated:i=>work.set("route",i)
                    }
                    Line {Layout.fillWidth:true;Layout.topMargin:3}
                    FormLine {
                        label:Ui.t("电平上限","Level")
                        Num {Layout.preferredWidth:102;value:work.g.level;minimum:-120;maximum:0;step:.5;suffix:"dBFS";onEdited:n=>work.set("level",n)}
                    }
                    Slide {Layout.fillWidth:true;Layout.topMargin:-6;from:-96;to:0;stepSize:.5;value:Math.max(-96,work.g.level);tint:work.g.level>-12?Ui.amber:Ui.accent;onMoved:work.set("level",value)}
                    Txt {text:Ui.t("播放前请先降低监听音量，连续测试音可能损伤听力和设备。","Lower monitor volume before playback. Test signals can damage hearing and equipment.");color:Ui.amber;lineHeight:1.3;wrapMode:Text.Wrap;Layout.fillWidth:true;size:11}
                    Btn {text:Ui.t("载入到队列","Load into queue");glyph:"list-plus";Layout.fillWidth:true;onClicked:App.loadSignal(-1,false)}
                    Btn {text:Ui.t("载入并播放","Load and play");glyph:"play";Layout.fillWidth:true;onClicked:App.loadSignal(-1,true)}
                    Line {Layout.fillWidth:true;Layout.topMargin:3}
                    Section {text:Ui.t("声压校准","SPL calibration");glyph:"gauge";Layout.fillWidth:true}
                    FormLine {
                        label:Ui.t("使用已知偏移","Apply offset")
                        Toggle {checked:work.calibrated;onToggled:{work.calibrated=checked;work.save()}}
                    }
                    FormLine {
                        visible:work.calibrated;label:Ui.t("偏移量","Offset")
                        Num {value:work.calibration;minimum:-60;maximum:240;suffix:"dB";onEdited:n=>{work.calibration=n;work.save()}}
                    }
                    Txt {visible:work.calibrated;text:Ui.t("偏移量 = 参考声级计的读数 − 同段数字 RMS。","Offset = reference SPL reading − digital RMS for the same interval.");color:Ui.muted;lineHeight:1.3;wrapMode:Text.Wrap;Layout.fillWidth:true;size:11}
                }
            }
        }
        ColumnLayout {
            Layout.fillWidth:true;Layout.fillHeight:true;spacing:6
            Box {
                Layout.fillWidth:true;Layout.preferredHeight:form.implicitHeight+21
                ColumnLayout {
                    id:form;anchors.left:parent.left;anchors.right:parent.right;anchors.top:parent.top;anchors.margins:work.tight?7:11;spacing:8
                    RowLayout {
                        Layout.fillWidth:true;spacing:5
                        Choice {Layout.fillWidth:true;Layout.preferredWidth:175;model:work.methods;dropWidth:220;selectedIndex:work.method;onActivated:i=>{work.method=i;work.save()}}
                        Btn {glyph:"activity";text:work.tight?"":Ui.t("运行测量","Run");tip:Ui.t("运行测量","Run measurement");enabled:!App.job.active && (work.generatorInput || (!!App.current.type && !Ui.live(App.current)));primary:true;onClicked:work.measure()}
                        Btn {glyph:"download";tip:Ui.t("导出测量结果 JSON","Export measurement JSON");enabled:work.has;onClicked:Ui.shell.saveAs("measure","json")}
                    }
                    RowLayout {
                        Layout.fillWidth:true;spacing:5
                        Choice {
                            Layout.fillWidth:true;Layout.preferredWidth:140;model:[Ui.t("信号发生器","Generator"),Ui.t("当前音频","Current track")]
                            selectedIndex:work.generatorInput?0:1;onActivated:i=>{work.generatorInput=i===0;work.start=0}
                        }
                        Choice {visible:work.method!==3;model:work.channels;selectedIndex:work.channel;Layout.preferredWidth:work.tight?82:101;onActivated:i=>work.channel=i}
                        Txt {visible:work.method===3;text:"R / L";numeric:true;size:11;color:Ui.muted}
                        Btn {flat:true;visible:!work.generatorInput;glyph:"scan-line";enabled:App.from<App.to;tip:Ui.t("使用选区，最长 15 秒","Use selection, up to 15 s");onClicked:{work.start=App.from;work.span=Ui.clamp(App.to-App.from,.05,15)}}
                    }
                    GridLayout {
                        Layout.fillWidth:true;columns:work.tight || work.narrow && !work.generatorInput && work.method<2?2:4;columnSpacing:5;rowSpacing:6
                        FormLine {
                            label:Ui.t("起点","Start")
                            Num {Layout.preferredWidth:work.tight?77:91;value:work.start;minimum:0;maximum:Math.max(0,(work.generatorInput?work.g.seconds:App.duration)-.05);decimals:3;suffix:"s";onEdited:n=>work.start=n}
                        }
                        FormLine {
                            label:Ui.t("时长","Length")
                            Num {Layout.preferredWidth:work.tight?69:79;value:work.span;minimum:.05;maximum:15;decimals:2;step:.5;suffix:"s";onEdited:n=>work.span=n}
                        }
                        FormLine {
                            visible:!work.generatorInput && work.method<2;label:"f₁"
                            Num {Layout.preferredWidth:93;value:work.baseFreq;minimum:1;maximum:work.hz*.49;decimals:2;suffix:"Hz";onEdited:n=>work.baseFreq=n}
                        }
                        FormLine {
                            visible:!work.generatorInput && work.method===1;label:"f₂"
                            Num {Layout.preferredWidth:93;value:work.secondFreq;minimum:1;maximum:work.hz*.49;decimals:2;suffix:"Hz";onEdited:n=>work.secondFreq=n}
                        }
                    }
                    Txt {
                        Layout.fillWidth:true;wrapMode:Text.Wrap;size:11
                        readonly property bool warn:work.generatorInput && ((work.method===0 && work.g.kind!==1) || (work.method===1 && work.g.kind!==10) || (work.method===2 && work.g.kind!==11))
                        visible:warn || work.method>=2 || !work.generatorInput
                        color:warn?Ui.amber:Ui.muted
                        text:warn?Ui.t("当前信号和测量方法不匹配，请检查波形和参考频率。","Signal and method differ. Check waveform and reference frequencies."):
                             work.method===3?Ui.t("左声道为参考，右声道为响应。建议使用宽带信号。","Left is the reference, right is the response. Use a broadband signal."):
                             work.method===2?Ui.t("使用脉冲响应文件。衰减范围不足时不报告 RT60。","Use a measured impulse response. RT60 requires sufficient decay."):
                             Ui.title(App.current)
                    }
                }
            }
            StatStrip {
                visible:work.has;compact:true;Layout.fillWidth:true
                values:work.resultData.type<2?[[work.resultData.type===1?"IMD":"THD",Ui.db(work.resultData.distortionDb,2),"dB",Ui.accent],["SINAD",Ui.fmt(work.resultData.sinad,2),"dB"],["SNR",Ui.fmt(work.resultData.snr,2),"dB",Ui.green]]:
                       work.resultData.type===2?[[Ui.t("到达时间","Arrival"),Ui.fmt(work.resultData.arrivalMs,3),"ms",Ui.accent],["RT60",work.resultData.rt60>0?Ui.fmt(work.resultData.rt60,3):"—","s"],[Ui.t("峰值","Peak"),Ui.db(work.resultData.peak,1),"dBFS"]]:
                       [[Ui.t("相对延迟","Delay"),Ui.fmt(work.resultData.delayMs,3),"ms",Ui.accent],[Ui.t("互相关","Correlation"),Ui.fmt(work.resultData.correlation,4),""],["R / L",Ui.db(work.resultData.ratioDb,2),"dB"]]
            }
            Box {
                id:result;Layout.fillWidth:true;Layout.fillHeight:true
                ColumnLayout {
                    anchors.fill:parent;anchors.margins:1;spacing:0
                    RowLayout {
                        Layout.fillWidth:true;Layout.preferredHeight:39;Layout.leftMargin:11;Layout.rightMargin:6;spacing:6
                        Txt {Layout.fillWidth:true;text:work.has?work.methods[work.resultData.type]:Ui.t("输入监视","Input monitor");color:Ui.ink;strong:true}
                        Txt {visible:work.has && !work.narrow;text:Ui.rate(work.resultData.rate)+"  ·  "+(work.resultData.frames||0)+" samples";numeric:true;size:10;color:Ui.muted}
                        Btn {glyph:"camera";flat:true;iconSize:14;tip:Ui.t("保存图片","Save plot");onClicked:Ui.shell.snapshot(result)}
                    }
                    Line {Layout.fillWidth:true}
                    Chart {visible:!work.has;kind:"spectrum";Layout.fillWidth:true;Layout.fillHeight:true}
                    Loader {
                        visible:work.has;active:visible
                        Layout.fillWidth:true;Layout.fillHeight:true;Layout.preferredWidth:1;Layout.preferredHeight:1
                        sourceComponent:work.resultData.type<2?tones:transfer
                    }
                    Line {Layout.fillWidth:true;visible:work.has}
                    Txt {
                        visible:work.has;Layout.fillWidth:true;Layout.leftMargin:10;Layout.rightMargin:8;Layout.preferredHeight:29;size:10;color:Ui.muted
                        text:(work.resultData.title||"")+"  ·  RMS "+Ui.db(work.resultData.rms,2)+" dBFS"+(work.resultData.calibrated?"  ·  "+Ui.fmt(work.resultData.spl,1)+" dB SPL":"")
                    }
                }
            }
        }
    }
    Component {
        id:tones
        ScrollColumn {
            inset:11;spacing:7
            Txt {
                visible:work.resultData.verifiedLevel===false
                Layout.fillWidth:true;color:Ui.amber;wrapMode:Text.Wrap
                text:Ui.t("参考分量较弱，请检查输入和频率。","Weak reference tone. Check the source and frequencies.")
            }
            GridLayout {
                Layout.fillWidth:true;columns:work.narrow?1:2;columnSpacing:22;rowSpacing:4
                Pair {Layout.fillWidth:true;label:"f₁ · "+Ui.freq(work.resultData.frequency);value:Ui.unit(work.resultData.level,"dBFS",3);ink:Ui.accent}
                Pair {Layout.fillWidth:true;label:work.resultData.type===1?"f₂ · "+Ui.freq(work.resultData.frequency2):Ui.t("相位","Phase");value:work.resultData.type===1?Ui.unit(work.resultData.level2,"dBFS",3):Ui.fmt(work.resultData.phase,3)+"°"}
                Pair {Layout.fillWidth:true;label:work.resultData.type===1?"IMD":"THD";value:Ui.fmt(work.resultData.distortion,7)+" %"}
                Pair {Layout.fillWidth:true;label:work.resultData.type===1?"IMD+N":"THD+N";value:Ui.fmt(work.resultData.thdn,7)+" %"}
            }
            Line {Layout.fillWidth:true}
            Section {Layout.fillWidth:true;text:work.resultData.type===1?Ui.t("互调分量","Intermodulation products"):Ui.t("谐波分量","Harmonics");hint:"dBFS     /     dBc"}
            Repeater {
                model:work.resultData.components||[]
                RowLayout {
                    id:harmonic
                    required property var modelData
                    required property int index
                    Layout.fillWidth:true;spacing:8
                    Txt {visible:!work.tight;Layout.preferredWidth:32;text:(work.resultData.type===0?"H"+(harmonic.index+2):"IM"+(harmonic.index+1));color:Ui.dim;size:11;numeric:true}
                    Txt {text:Ui.fmt(harmonic.modelData.frequency,1)+" Hz";size:11;numeric:true;Layout.preferredWidth:85}
                    Rectangle {
                        Layout.fillWidth:true;Layout.preferredHeight:7;color:Ui.rim;radius:1
                        Rectangle {height:parent.height;width:Ui.clamp((harmonic.modelData.dbc+180)/180,0,1)*parent.width;color:harmonic.modelData.dbc>-40?Ui.amber:Ui.accent;radius:1}
                    }
                    Txt {Layout.preferredWidth:62;text:Ui.db(harmonic.modelData.db,2);color:Ui.muted;size:11;numeric:true;horizontalAlignment:Text.AlignRight}
                    Txt {Layout.preferredWidth:62;text:Ui.db(harmonic.modelData.dbc,2);size:11;numeric:true;horizontalAlignment:Text.AlignRight}
                }
            }
        }
    }
    Component {
        id:transfer
        ColumnLayout {
            spacing:0
            RowLayout {
                Layout.fillWidth:true;Layout.leftMargin:5;Layout.rightMargin:5;Layout.preferredHeight:37
                Choice {flat:true;Layout.fillWidth:true;Layout.preferredWidth:110;model:work.resultData.type===2?work.graphs:work.graphs.slice(0,3);selectedIndex:work.graph;onActivated:i=>work.graph=i}
                Txt {visible:work.graph===3 && !work.tight;color:Ui.accent;size:11;text:"━ EDC"}
                Txt {visible:work.graph===3 && !work.tight;color:Ui.amber;size:11;text:"━ ETC"}
                Btn {flat:true;glyph:work.asTable?"chart-line":"table-2";active:work.asTable;tip:Ui.t("图表 / 表格","Graph / table");onClicked:work.asTable=!work.asTable}
            }
            Line {Layout.fillWidth:true}
            Chart {
                visible:!work.asTable;Layout.fillWidth:true;Layout.fillHeight:true
                kind:["testGain","testPhase","testDelay","testDecay"][work.graph]
                emptyText:Ui.t("没有足够的参考频率数据","Insufficient reference spectrum")
            }
            ListView {
                id:table
                visible:work.asTable;Layout.fillWidth:true;Layout.fillHeight:true;clip:true
                model:(work.graph===3?work.resultData.decay:work.resultData.response)||[]
                ScrollBar.vertical:ScrollBar {width:6}
                headerPositioning:ListView.OverlayHeader
                header:Rectangle {
                    width:table.width;height:28;z:1;color:Ui.head
                    RowLayout {
                        anchors.fill:parent;spacing:0
                        Repeater {
                            model:work.graph===3?["ms","EDC · dB","ETC · dB"]:["Hz","dB","°","ms"]
                            Txt {required property string modelData;Layout.fillWidth:true;Layout.preferredWidth:1;horizontalAlignment:Text.AlignHCenter;size:11;color:Ui.muted;text:modelData}
                        }
                    }
                }
                delegate:Rectangle {
                    id:rec;required property int index;required property var modelData
                    width:table.width;height:26;color:rec.index%2?Ui.base:Ui.panel
                    RowLayout {
                        anchors.fill:parent;spacing:0
                        Repeater {
                            model:work.graph===3?["time","db","etc"]:["hz","db","phase","delay"]
                            Txt {
                                required property string modelData
                                Layout.fillWidth:true;Layout.preferredWidth:1;size:11;numeric:true;horizontalAlignment:Text.AlignHCenter
                                text:Ui.fmt(rec.modelData[modelData]*(modelData==="time"?1000:1),modelData==="delay"?3:2)
                            }
                        }
                    }
                }
            }
        }
    }
}

import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import QtQuick.Dialogs
import Auralis
Item {
    id:work
    readonly property var host:Window.window
    readonly property var g:App.generator
    readonly property var resultData:App.measurement
    readonly property bool has:!!resultData.frames || !!resultData.points
    readonly property bool narrow:width<820
    readonly property bool tight:width<660
    readonly property var rates:[32000,44100,48000,88200,96000,176400,192000,352800,384000]
    readonly property var methods:Ui.en?["Single tone · THD+N","Two tones · IMD","Impulse · RT60 / ETC","Transfer · R / L","Reference sweep → IR","Response file · PEQ","Room sweep · ESS"]:["单音 · THD+N","双音 · IMD","脉冲 · RT60 / ETC","双通道传递函数 · R / L","参考信号反卷积 · IR","导入频响 · 参数 EQ","房间扫频测量 · ESS"]
    readonly property var channels:Ui.channels.slice(1)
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
    property bool predict:false
    property real roomX:5
    property real roomY:4
    property real roomZ:2.7
    property real temperature:20
    property real arrival:-1
    property real upperHz:500
    property real boost:0
    property real tilt:0
    property int maxBands:8
    property bool headphone:true
    property string measuredPath:""
    property string targetPath:""
    property bool choosingTarget:false
    property int harmonics:12
    property int bandMode:0
    property real lowHz:20
    property real highHz:20000
    property string interfacePath:""
    property bool interfaceAdd:false
    FileDialog {
        id:interfacePicker
        title:Ui.t("声卡与回环校准曲线","Interface loopback calibration")
        nameFilters:["Hz / dB (*.txt *.cal *.frd *.csv *.tsv)"]
        onAccepted:work.interfacePath=App.localPath(selectedFile.toString())
    }
    property string micPath:""
    property bool micAdd:false
    FileDialog {
        id:micPicker
        title:Ui.t("麦克风校准曲线","Microphone calibration")
        nameFilters:["Hz / dB (*.txt *.cal *.frd *.csv *.tsv)"]
        onAccepted:work.micPath=App.localPath(selectedFile.toString())
    }
    FileDialog {
        id:curvePicker
        title:work.choosingTarget?Ui.t("选择目标频响","Target frequency response"):Ui.t("选择实测频响","Measured frequency response")
        nameFilters:["Hz / dB (*.txt *.cal *.frd *.csv *.tsv)"]
        onAccepted:{if(work.choosingTarget)work.targetPath=App.localPath(selectedFile.toString());else work.measuredPath=App.localPath(selectedFile.toString())}
    }
    function syncResult(){
        const d=resultData,p=d.settings||({})
        if(!has || d.type===undefined || !sweep)return
        method=d.type
        generatorInput=!!p.useGenerator;channel=Math.max(0,(d.channel??1)-1)
        start=p.from??0;span=p.duration??3
        baseFreq=d.frequency??997;secondFreq=d.frequency2??18000
        calibrated=!!p.calibrated;calibration=p.splOffset??94
        predict=!!(p.lengthM && p.widthM && p.heightM)
        roomX=p.lengthM??5;roomY=p.widthM??4;roomZ=p.heightM??2.7
        temperature=p.temperatureC??20;arrival=p.arrivalMs??-1
        upperHz=d.eqMaxHz??p.eqMaxHz??500;boost=d.eqMaxBoost??p.maxBoost??0;tilt=d.eqTargetTilt??p.targetTilt??0
        maxBands=d.eqBandLimit??p.bands??8
        if(d.type===5)headphone=d.eqProfile==="headphone"
        if(d.type>=2 && d.type!==5){micPath=p.micPath??"";micAdd=p.micCurve==="correction"}
        if(d.type>=2 && d.type!==5){interfacePath=p.interfacePath??"";interfaceAdd=p.interfaceCurve==="correction"}
        if(d.type<2) {
            harmonics=p.harmonics??12
            lowHz=p.bandLowHz??20;highHz=p.bandHighHz??20000
            bandMode=!d.bandLimited?0:(lowHz===20 && highHz===20000?1:2)
        }
        if(d.type===6)sweep.restore(p)
    }
    Connections {target:App;function onMeasurementChanged(){Qt.callLater(work.syncResult)}}
    function showPanel(name){
        if(!has || resultData.type<2 || !resultLoader.item)return
        syncResult()
        if(resultLoader.item.choices.some(c=>c[0]===name))resultLoader.item.mode=name
    }
    function chooseMethod(i) {
        method=i
        if(i>=2)generatorInput=false
        if(i===5){upperHz=headphone?12000:500;boost=headphone?4:0}
        else {upperHz=500;boost=0}
        save()
    }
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
        let settings={type:method,useGenerator:generatorInput,channel:channel+1,
            freq:generatorInput?g.freq:baseFreq,end:generatorInput?g.end:secondFreq,from:start,duration:span,
            calibrated:calibrated,splOffset:calibration,eqMaxHz:upperHz,maxBoost:boost,targetTilt:tilt,bands:maxBands}
        if(method<2) {
            settings.harmonics=harmonics
            if(bandMode)Object.assign(settings,{bandLowHz:bandMode===1?20:lowHz,bandHighHz:bandMode===1?20000:highHz})
        }
        if(interfacePath && method>=2 && method!==5)Object.assign(settings,{interfacePath:interfacePath,interfaceCurve:interfaceAdd?"correction":"response"})
        if(predict)Object.assign(settings,{lengthM:roomX,widthM:roomY,heightM:roomZ,temperatureC:temperature})
        if(arrival>=0)settings.arrivalMs=arrival
        if(micPath && method>=2 && method!==5)Object.assign(settings,{micPath:micPath,micCurve:micAdd?"correction":"response"})
        if(method===6){
            delete settings.arrivalMs
            Object.assign(settings,sweep.options,{useGenerator:false,calibrated:false})
            App.measure(settings)
        }
        else if(method===5){settings.headphones=headphone;App.fitResponse(measuredPath,targetPath,settings)}
        else App.measure(settings)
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
                    Txt {text:work.method>=2?Ui.t("测量与校正","Setup & EQ"):Ui.t("信号发生器","Generator");color:Ui.ink;strong:true;size:14;Layout.fillWidth:true}
                    Btn {glyph:"rotate-ccw";iconSize:15;flat:true;tip:Ui.t("恢复默认信号","Reset generator");onClicked:{App.resetSettings("generator");work.method=0}}
                }
                Line {Layout.fillWidth:true}
                ScrollColumn {
                    Layout.fillWidth:true;Layout.fillHeight:true;inset:work.tight?9:13;spacing:10
                    ColumnLayout {
                        visible:work.method>=2;Layout.fillWidth:true;spacing:7
                        Section {Layout.fillWidth:true;text:Ui.t("均衡目标","EQ target");glyph:"sliders-vertical"}
                        Choice {
                            visible:work.method===5;Layout.fillWidth:true;model:Ui.en?["Headphones","Room"]:["耳机频响校正","房间校正"]
                            selectedIndex:work.headphone?0:1;onActivated:i=>{work.headphone=i===0;work.upperHz=i===0?12000:500;work.boost=i===0?4:0}
                        }
                        FormLine {
                            label:Ui.t("最高频率","Max Hz")
                            Num {value:work.upperHz;minimum:50;maximum:24000;step:50;decimals:0;suffix:"Hz";onEdited:n=>work.upperHz=n}
                        }
                        FormLine {
                            label:Ui.t("单带提升","Boost / band")
                            Num {value:work.boost;minimum:0;maximum:6;step:.5;suffix:"dB";onEdited:n=>work.boost=n}
                        }
                        FormLine {
                            label:Ui.t("目标斜率","Tilt")
                            Num {value:work.tilt;minimum:-6;maximum:6;step:.5;suffix:"dB/oct";onEdited:n=>work.tilt=n}
                        }
                        FormLine {
                            label:Ui.t("最多滤波器","Filters")
                            Num {value:work.maxBands;minimum:1;maximum:16;step:1;decimals:0;onEdited:n=>work.maxBands=n}
                        }
                        RowLayout {
                            visible:work.method!==5;Layout.fillWidth:true;spacing:4
                            Btn {
                                Layout.fillWidth:true;flat:true;glyph:"mic"
                                text:Ui.t("麦克风校准","Mic calibration")
                                tip:work.micPath||Ui.t("载入相对频响或补偿曲线","Load relative response or correction")
                                onClicked:micPicker.open()
                            }
                            Btn {visible:!!work.micPath;flat:true;glyph:"x";onClicked:work.micPath=""}
                        }
                        Choice {
                            Layout.fillWidth:true;visible:work.method!==5 && !!work.micPath
                            model:Ui.en?["Subtract response","Add correction"]:["减去麦克风频响","加上修正值"]
                            selectedIndex:work.micAdd?1:0;onActivated:i=>work.micAdd=i===1
                        }
                        Txt {
                            visible:work.method!==5 && !!work.micPath;Layout.fillWidth:true;size:11
                            color:Ui.accent;elide:Text.ElideMiddle;text:work.micPath
                        }
                        RowLayout {
                            visible:work.method!==5;Layout.fillWidth:true;spacing:4
                            Btn {
                                Layout.fillWidth:true;flat:true;glyph:"audio-lines";text:Ui.t("声卡校准","I/O calibration")
                                tip:work.interfacePath||Ui.t("载入回环实测响应或修正曲线","Load relative loopback or correction curve")
                                onClicked:interfacePicker.open()
                            }
                            Btn {visible:!!work.interfacePath;flat:true;glyph:"x";onClicked:work.interfacePath=""}
                        }
                        Choice {
                            Layout.fillWidth:true;visible:work.method!==5 && !!work.interfacePath
                            model:Ui.en?["Subtract response","Add correction"]:["减去声卡频响","加上修正值"]
                            selectedIndex:work.interfaceAdd?1:0;onActivated:i=>work.interfaceAdd=i===1
                        }
                        Txt {
                            visible:work.method!==5 && !!work.interfacePath;Layout.fillWidth:true;size:11
                            color:Ui.accent;elide:Text.ElideMiddle;text:work.interfacePath
                        }
                        Btn {
                            visible:work.method===3 && !!work.resultData.loopbackReady;Layout.fillWidth:true;flat:true;glyph:"download"
                            text:Ui.t("导出回环校准曲线","Save loopback CSV")
                            tip:Ui.t("仅在宽带线路回环录音上使用。原始 R/L 幅度以 1 kHz 附近为基准。","Use broadband line loopback recordings. Raw R/L relative to the 1 kHz region.")
                            onClicked:Ui.shell.saveAs("loopback","csv")
                        }
                        FormLine {
                            label:Ui.t("预测房间模态","Predict modes");visible:work.method!==5
                            Toggle {checked:work.predict;onToggled:work.predict=checked}
                        }
                        Repeater {
                            model:["roomX","roomY","roomZ","temperature"]
                            FormLine {
                                id:dimField
                                required property int index
                                required property string modelData
                                visible:work.predict && work.method!==5
                                label:(Ui.en?["Length","Width","Height","Temp."]:["长","宽","高","温度"])[index]
                                Num {
                                    value:work[dimField.modelData];minimum:dimField.index===3?-20:1;maximum:dimField.index>=2?50:100
                                    step:.1;decimals:2;suffix:dimField.index===3?"°C":"m";onEdited:n=>work[dimField.modelData]=n
                                }
                            }
                        }
                        FormLine {
                            visible:work.method===2 || work.method===4;label:Ui.t("手动起点","Set arrival")
                            Toggle {checked:work.arrival>=0;onToggled:work.arrival=checked?0:-1}
                        }
                        FormLine {
                            visible:(work.method===2 || work.method===4) && work.arrival>=0;label:Ui.t("直达声","Arrival")
                            Num {value:Math.max(work.arrival,0);minimum:0;maximum:work.span*1000;step:.1;decimals:3;suffix:"ms";onEdited:n=>work.arrival=n}
                        }
                        Txt {
                            Layout.fillWidth:true;wrapMode:Text.Wrap;color:Ui.muted;size:11
                            text:Ui.t("在结果中选择“均衡前后”查看曲线和应用 PEQ。房间建议优先削峰，避免填补深陷。","Select EQ preview to inspect and apply the fit. Prefer cutting peaks to boosting room nulls.")
                        }
                        Line {Layout.fillWidth:true}
                        Section {visible:work.method!==5;Layout.fillWidth:true;text:Ui.t("信号发生器","Generator");glyph:"waves"}
                    }
                    ColumnLayout {
                        visible:work.method!==5;Layout.fillWidth:true;spacing:10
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
                    ColumnLayout {
                        visible:work.method<2;Layout.fillWidth:true;spacing:7
                        Section {text:Ui.t("残差测量频带","Residual band");glyph:"activity";Layout.fillWidth:true}
                        Choice {Layout.fillWidth:true;model:[Ui.t("全带宽 · 除直流","Full band · DC removed"),"20 Hz – 20 kHz",Ui.t("自定义频带","Custom band")];selectedIndex:work.bandMode;onActivated:i=>work.bandMode=i}
                        FormLine {visible:work.bandMode===2;label:Ui.t("下限","Low")
                            Num {value:work.lowHz;minimum:0;maximum:work.hz*.5;decimals:1;suffix:"Hz";onEdited:n=>work.lowHz=n}
                        }
                        FormLine {visible:work.bandMode===2;label:Ui.t("上限","High")
                            Num {value:work.highHz;minimum:1;maximum:work.hz*.5;decimals:1;step:100;suffix:"Hz";onEdited:n=>work.highHz=n}
                        }
                        FormLine {visible:work.method===0;label:Ui.t("最高谐波","Last H")
                            Num {value:work.harmonics;minimum:2;maximum:32;decimals:0;onEdited:n=>work.harmonics=n}
                        }
                    }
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
        }
        ColumnLayout {
            Layout.fillWidth:true;Layout.fillHeight:true;spacing:6
            Box {
                Layout.fillWidth:true;Layout.preferredHeight:form.implicitHeight+21
                ColumnLayout {
                    id:form;anchors.left:parent.left;anchors.right:parent.right;anchors.top:parent.top;anchors.margins:work.tight?7:11;spacing:8
                    RowLayout {
                        Layout.fillWidth:true;spacing:5
                        Choice {Layout.fillWidth:true;Layout.preferredWidth:175;model:work.methods;dropWidth:220;selectedIndex:work.method;onActivated:i=>work.chooseMethod(i)}
                        Btn {
                            readonly property bool capture:work.method===6 && sweep.hardware
                            glyph:capture?"mic":"activity"
                            text:capture?Ui.t("发声并测量","Play & measure"):work.tight?"":Ui.t("运行测量","Run")
                            tip:capture?Ui.t("2 秒后播放扫频并采集","Play and capture after 2 seconds"):Ui.t("运行测量","Run measurement")
                            enabled:!App.job.active && (work.method===6?sweep.ready:work.method===5?(!!work.measuredPath || !!work.resultData.response?.length):work.generatorInput || (!!App.current.type && !Ui.live(App.current)))
                            primary:true;onClicked:work.measure()
                        }
                        Btn {visible:!!work.resultData.impulseReady;glyph:"audio-waveform";flat:true;tip:Ui.t("导出单声道脉冲响应 · 浮点 WAV","Export mono impulse response · float WAV");enabled:!App.job.active;onClicked:Ui.shell.saveAs("impulse","wav",{title:work.resultData.title,ticket:work.resultData.ticket})}
                        Btn {glyph:"download";tip:Ui.t("导出测量结果 JSON","Export measurement JSON");enabled:work.has;onClicked:Ui.shell.saveAs("measure","json")}
                    }
                    SweepControls {id:sweep;Layout.fillWidth:true;visible:work.method===6}
                    Repeater {
                        model:work.method===5?2:0
                        RowLayout {
                            id:pathLine
                            required property int index
                            readonly property string sourcePath:index?work.targetPath:work.measuredPath
                            Layout.fillWidth:true;spacing:6
                            Btn {glyph:"folder-open";text:pathLine.index?Ui.t("目标曲线","Target"):Ui.t("实测曲线","Measured");onClicked:{work.choosingTarget=!!pathLine.index;curvePicker.open()}}
                            Txt {text:pathLine.sourcePath || (pathLine.index?Ui.t("默认平直","Flat target"):Ui.t("使用上次测量","Use last response"));Layout.fillWidth:true;elide:Text.ElideMiddle;color:Ui.muted;size:11}
                            Btn {glyph:"x";flat:true;visible:!!pathLine.sourcePath;onClicked:{if(pathLine.index)work.targetPath="";else work.measuredPath=""}}
                        }
                    }
                    RowLayout {
                        visible:work.method<5
                        Layout.fillWidth:true;spacing:5
                        Choice {
                            Layout.fillWidth:true;Layout.preferredWidth:140;model:[Ui.t("信号发生器","Generator"),Ui.t("当前音频","Current track")]
                            selectedIndex:work.generatorInput?0:1;onActivated:i=>{work.generatorInput=i===0;work.start=0}
                        }
                        Choice {visible:work.method!==3 && work.method!==4;model:work.channels;selectedIndex:work.channel;Layout.preferredWidth:work.tight?82:101;onActivated:i=>work.channel=i}
                        Txt {visible:work.method===3 || work.method===4;text:"R / L";numeric:true;size:11;color:Ui.muted}
                        Btn {flat:true;visible:!work.generatorInput;glyph:"scan-line";enabled:App.from<App.to;tip:Ui.t("使用选区，最长 30 秒","Use selection, up to 30 s");onClicked:{work.start=App.from;work.span=Ui.clamp(App.to-App.from,.05,30)}}
                    }
                    GridLayout {
                        visible:work.method<5;Layout.fillWidth:true;columns:work.tight || work.narrow && !work.generatorInput && work.method<2?2:4;columnSpacing:5;rowSpacing:6
                        FormLine {
                            label:Ui.t("起点","Start")
                            Num {Layout.preferredWidth:work.tight?77:91;value:work.start;minimum:0;maximum:Math.max(0,(work.generatorInput?work.g.seconds:App.duration)-.05);decimals:3;suffix:"s";onEdited:n=>work.start=n}
                        }
                        FormLine {
                            label:Ui.t("时长","Length")
                            Num {Layout.preferredWidth:work.tight?69:79;value:work.span;minimum:.05;maximum:30;decimals:2;step:.5;suffix:"s";onEdited:n=>work.span=n}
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
                        visible:work.method!==6 && (warn || work.method>=2 || !work.generatorInput)
                        color:warn?Ui.amber:Ui.muted
                        text:warn?Ui.t("当前信号和测量方法不匹配，请检查波形和参考频率。","Signal and method differ. Check waveform and reference frequencies."):
                             work.method===5?Ui.t("导入 Hz、dB 两列数据，支持 CSV、TSV 和空格分隔格式。","Load frequency in Hz and level in dB. CSV, TSV and space-delimited files are supported."):
                             work.method===4?Ui.t("左声道为宽带激励，右声道为同步录音。取反卷积前半段作为脉冲响应。","Left is the broadband excitation and right is the synchronized recording. The first half of the deconvolution is used as the IR."):
                             work.method===3?Ui.t("左声道为参考，右声道为响应。建议使用宽带信号。","Left is the reference, right is the response. Use a broadband signal."):
                             work.method===2?Ui.t("使用脉冲响应文件。衰减范围不足时不报告 RT60。","Use a measured impulse response. RT60 requires sufficient decay."):
                             Ui.title(App.current)
                    }
                }
            }
            StatStrip {
                visible:work.has;compact:true;Layout.fillWidth:true
                values:work.resultData.type<2?[[work.resultData.type===1?"IMD":"THD",Ui.db(work.resultData.distortionDb,2),"dB",Ui.accent],["SINAD",Ui.fmt(work.resultData.sinad,2),"dB"],["SNR",Ui.fmt(work.resultData.snr,2),"dB",Ui.green]]:
                       work.resultData.type===5?[["RMS",Ui.fmt(work.resultData.eqBefore,2),"dB"],[Ui.t("预测","Predicted"),Ui.fmt(work.resultData.eqAfter,2),"dB",Ui.green],["PEQ",work.resultData.eqBands?.length||0,""]]:
                       work.resultData.type===6?[[Ui.t("时钟差","Clock skew"),Ui.fmt(work.resultData.sweep?.clockPpm,2),"ppm",Ui.accent],["RT60",Ui.fmt(work.resultData.rt60,3),"s"],["SNR",Ui.fmt(work.resultData.sweep?.snrDb,1),"dB"]]:
                       work.resultData.type!==3?[[Ui.t("到达时间","Arrival"),Ui.fmt(work.resultData.arrivalMs,3),"ms",Ui.accent],["RT60",work.resultData.rt60>0?Ui.fmt(work.resultData.rt60,3):"—","s"],["EDT",Ui.fmt(work.resultData.edt,3),"s"]]:
                       [[Ui.t("相对延迟","Delay"),Ui.fmt(work.resultData.delayMs,3),"ms",Ui.accent],[Ui.t("互相关","Correlation"),Ui.fmt(work.resultData.correlation,4),""],["R / L",Ui.db(work.resultData.ratioDb,2),"dB"]]
            }
            Box {
                id:result;Layout.fillWidth:true;Layout.fillHeight:true
                ColumnLayout {
                    anchors.fill:parent;anchors.margins:1;spacing:0
                    RowLayout {
                        Layout.fillWidth:true;Layout.preferredHeight:39;Layout.leftMargin:11;Layout.rightMargin:6;spacing:6
                        Txt {Layout.fillWidth:true;text:work.has?work.methods[work.resultData.type]:Ui.t("输入监视","Input monitor");color:Ui.ink;strong:true}
                        Txt {visible:work.has && !work.narrow;text:Ui.rate(work.resultData.rate)+"  ·  "+(work.resultData.points?work.resultData.points+" points":(work.resultData.frames||0)+" samples");numeric:true;size:10;color:Ui.muted}
                        Btn {glyph:"camera";flat:true;iconSize:14;tip:Ui.t("保存图片","Save plot");onClicked:Ui.shell.snapshot(result)}
                    }
                    Line {Layout.fillWidth:true}
                    Chart {visible:!work.has;kind:"spectrum";Layout.fillWidth:true;Layout.fillHeight:true}
                    Loader {
                        id:resultLoader;visible:work.has;active:visible
                        Layout.fillWidth:true;Layout.fillHeight:true;Layout.preferredWidth:1;Layout.preferredHeight:1
                        sourceComponent:work.resultData.type<2?tones:transfer
                    }
                    Line {Layout.fillWidth:true;visible:work.has}
                    Txt {
                        visible:work.has;Layout.fillWidth:true;Layout.leftMargin:10;Layout.rightMargin:8;Layout.preferredHeight:29;size:10;color:Ui.muted
                        text:work.resultData.type===6?Ui.t("同步信号相关 ","Pilot correlation ")+Ui.fmt(work.resultData.sweep?.pilot1Correlation,3)+" / "+Ui.fmt(work.resultData.sweep?.pilot2Correlation,3)+Ui.t("    ·    IR 含 50 ms 前置时间","    ·    50 ms IR pre-roll"):
                            work.resultData.type===5?(work.resultData.title||"")+"  ·  "+work.resultData.eqProfile:(work.resultData.title||"")+"  ·  RMS "+Ui.db(work.resultData.rms,2)+" dBFS"+(work.resultData.calibrated?"  ·  "+Ui.fmt(work.resultData.spl,1)+" dB SPL":"")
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
            Txt {
                visible:!!work.resultData.clipSamples;Layout.fillWidth:true;wrapMode:Text.Wrap;color:Ui.amber
                text:Ui.t("触及满幅的采样点数为 ","Samples at full scale  ")+(work.resultData.clipSamples||0)
            }
            Txt {
                Layout.fillWidth:true;color:Ui.muted;wrapMode:Text.Wrap;size:11
                text:(work.resultData.measurementBandHz||[]).map(h=>Ui.freq(h)).join(" – ")+Ui.t("  ·  直流与分量联合拟合  ·  参考功率占比 ","  ·  Joint fit with DC  ·  Tone power ")+Ui.fmt(100*(work.resultData.toneFraction||0),3)+" %"
            }
            GridLayout {
                Layout.fillWidth:true;columns:work.narrow?1:2;columnSpacing:22;rowSpacing:4
                Pair {Layout.fillWidth:true;label:"f₁ · "+Ui.freq(work.resultData.frequency);value:Ui.unit(work.resultData.level,"dBFS",3);ink:Ui.accent}
                Pair {Layout.fillWidth:true;label:work.resultData.type===1?"f₂ · "+Ui.freq(work.resultData.frequency2):Ui.t("相位","Phase");value:work.resultData.type===1?Ui.unit(work.resultData.level2,"dBFS",3):Ui.fmt(work.resultData.phase,3)+"°"}
                Pair {Layout.fillWidth:true;label:work.resultData.type===1?"IMD":"THD";value:Ui.fmt(work.resultData.distortion,7)+" %"}
                Pair {Layout.fillWidth:true;label:Ui.t("残差 / 信号","Residual / signal");value:Ui.unit(work.resultData.thdnDb,"dB",3)}
                Pair {Layout.fillWidth:true;label:Ui.t("全带 SINAD","Full SINAD");value:Ui.unit(work.resultData.fullBandSinad,"dB",3)}
                Pair {Layout.fillWidth:true;label:Ui.t("噪声","Noise");value:Ui.unit(work.resultData.noiseDbfs,"dBFS",3)}
                Pair {Layout.fillWidth:true;label:work.resultData.type===1?"IMD+N":"THD+N";value:Ui.fmt(work.resultData.thdn,7)+" %"}
            }
            Line {Layout.fillWidth:true}
            Section {Layout.fillWidth:true;text:work.resultData.type===1?Ui.t("互调分量","Intermodulation products"):Ui.t("谐波分量","Harmonics");hint:"dBFS     /     dBc"}
            Repeater {
                model:work.resultData.components||[]
                RowLayout {
                    id:harmonic
                    opacity:modelData.inBand===false?.45:1
                    required property var modelData
                    required property int index
                    Layout.fillWidth:true;spacing:8
                    Txt {visible:!work.narrow;Layout.preferredWidth:61;text:Ui.fmt(harmonic.modelData.phase,1)+"°";color:Ui.muted;numeric:true;size:10}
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
    Component {id:transfer;ResponsePane {}}
}

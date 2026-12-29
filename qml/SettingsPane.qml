import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import Auralis

Sheet {
    id:prefs;objectName:"generalSettings"
    property var host:Ui.shell
    property int section:0
    heading:Ui.en?"Settings":"设置"
    glyph:"settings"
    width:Math.min(830,Overlay.overlay.width-50)
    height:Math.min(/*@full*/prefs.section===8?763:/*@end*/665,Overlay.overlay.height-48)
    readonly property var names:Ui.en?["General","Audio output","Instruments","Library & cache","Guide & shortcuts","Diagnostics","About","DSD / SACD"/*@full*/,"AI control · MCP"/*@end*/]:["常规","音频输出","分析仪表","媒体库与缓存","使用说明与快捷键","诊断信息","关于","DSD / SACD"/*@full*/,"AI 控制 · MCP"/*@end*/]
    readonly property var icons:["sliders-horizontal","headphones","audio-lines","database","keyboard","cpu","info","disc-3"/*@full*/,"plug-zap"/*@end*/]
    component Desc:Txt {Layout.fillWidth:true;color:Ui.muted;wrapMode:Text.Wrap;elide:Text.ElideNone;lineHeight:1.4;size:12}
    component Divider:Line {Layout.fillWidth:true;Layout.topMargin:7;Layout.bottomMargin:4}
    component Pick:FormLine {
        id:pick
        property string key
        property var values:[]
        property var options
        property int controlWidth:215
        Choice {
            Layout.preferredWidth:pick.controlWidth
            model:pick.options
            dropWidth:Math.max(235,width)
            selectedIndex:pick.values.length?Ui.first(pick.values,App.prefs[pick.key]):Number(App.prefs[pick.key]||0)
            onActivated:i=>App.setting(pick.key,pick.values.length?pick.values[i]:i)
        }
    }
    component SwitchRow:FormLine {
        id:row
        property string key
        Toggle {checked:!!App.prefs[row.key];onToggled:App.setting(row.key,checked);tip:row.label}
    }
    component Heading:Txt {strong:true;size:14;color:Ui.ink;Layout.fillWidth:true;Layout.bottomMargin:3;Layout.topMargin:2}
    RowLayout {
        anchors.fill:parent;spacing:0
        Rectangle {
            Layout.preferredWidth:192;Layout.fillHeight:true;color:Ui.base
            ColumnLayout {
                anchors.fill:parent;anchors.margins:10;spacing:4
                Repeater {
                    model:[0,1,7,2,3,/*@full*/8,/*@end*/4,5,6]
                    Btn {
                        required property int index;required property string modelData
                        Layout.fillWidth:true;Layout.preferredHeight:37
                        alignLeft:true;text:prefs.names[Number(modelData)];glyph:prefs.icons[Number(modelData)];flat:true;active:prefs.section===Number(modelData)
                        onClicked:prefs.section=Number(modelData)
                    }
                }
                Item {Layout.fillHeight:true}
                Btn {
                    glyph:"languages";text:Ui.en?"简体中文":"English";flat:true;alignLeft:true;Layout.fillWidth:true
                    onClicked:App.setting("language",Ui.en?"zh":"en")
                }
                Line {Layout.fillWidth:true}
                Txt {text:Qt.application.name+"   "+App.version;size:11;numeric:true;color:Ui.dim;Layout.leftMargin:8;Layout.topMargin:8;Layout.bottomMargin:4}
            }
        }
        Line {vertical:true;Layout.fillHeight:true;color:Ui.rim}
        ColumnLayout {
            Layout.fillWidth:true;Layout.fillHeight:true;spacing:0
            ScrollColumn {
                id:scroll;Layout.fillWidth:true;Layout.fillHeight:true;inset:23
                Loader {
                    id:current
                    Layout.fillWidth:true;Layout.preferredHeight:item?item.implicitHeight:1
                    sourceComponent:[general,audio,analyzer,catalog,guide,diagnostics,about,dsdSettings/*@full*/,mcpSettings/*@end*/][prefs.section]
                    onLoaded:scroll.contentY=0
                }
            }
            Line {Layout.fillWidth:true;color:Ui.rim}
            RowLayout {
                Layout.fillWidth:true;Layout.preferredHeight:55;Layout.leftMargin:22;Layout.rightMargin:16
                Icon {name:"check";ink:Ui.green;side:15}
                Txt {text:prefs.section===8?Ui.t("附加权限仅本次运行有效","Extra permissions reset on restart"):prefs.section===7?Ui.t("直通仅限本次运行","Passthrough is session-only"):Ui.t("已自动保存","Saved automatically");size:11;color:Ui.muted;Layout.fillWidth:true}
                Btn {text:Ui.t("完成","Done");primary:true;Layout.preferredWidth:87;onClicked:prefs.close()}
            }
        }
    }
    Component {
        id:general
        ColumnLayout {
            spacing:10
            Heading {text:Ui.t("语言与外观","Language & appearance")}
            FormLine {
                label:Ui.t("界面语言   /   Language","Language   /   界面语言")
                RowLayout {
                    spacing:5
                    Btn {objectName:"zhSwitch";text:"简体中文";active:!Ui.en;Layout.preferredWidth:105;onClicked:App.setting("language","zh")}
                    Btn {objectName:"enSwitch";text:"English";active:Ui.en;Layout.preferredWidth:105;onClicked:App.setting("language","en")}
                }
            }
            Pick {label:Ui.t("主题","Theme");key:"theme";options:[Ui.t("深色","Dark"),Ui.t("浅色","Light"),Ui.t("纯黑","Black")]}
            SwitchRow {label:Ui.t("高对比度","High contrast");key:"highContrast"}
            FormLine {
                visible:!Ui.contrast
                label:Ui.t("强调色","Accent color")
                Repeater {
                    model:["#62c9d4","#61d2a0","#7facfa","#bc99eb","#ebbb79"]
                    delegate:AbstractButton {
                        id:colorBtn
                        required property string modelData
                        implicitWidth:26;implicitHeight:26
                        onClicked:App.setting("accent",modelData)
                        background:Rectangle {color:colorBtn.modelData;radius:4;Icon {visible:App.prefs.accent===colorBtn.modelData;name:"check";side:16;anchors.centerIn:parent;ink:"#10171a"}}
                    }
                }
                Field {mono:true;Layout.preferredWidth:84;text:App.prefs.accent;maximumLength:7;onEditingFinished:{if(/^#[\da-fA-F]{6}$/.test(text))App.setting("accent",text);text=App.prefs.accent}}
            }
            /*@full*/Pick {label:Ui.t("本地 AI 推理","Local inference");key:"aiBackend";options:[Ui.t("自动","Automatic"),"CPU","DirectML","CUDA"]}/*@end*/
            Pick {label:Ui.t("文本大小","Text size");key:"textScale";values:[.92,1,1.08,1.16];options:["92%","100%","108%","116%"]}
            Divider {}
            Heading {text:Ui.t("播放行为","Playback behavior")}
            SwitchRow {label:Ui.t("启动时恢复上次播放位置","Restore position at startup");key:"restore"}
            SwitchRow {label:Ui.t("打开音频后自动播放","Play on open");key:"autoplay"}
            SwitchRow {label:Ui.t("打开歌曲时进入沉浸播放页","Open immersive player with songs");key:"openPlayer"}
            Pick {label:Ui.t("封面样式","Artwork style");key:"playerArt";options:[Ui.t("黑胶唱片","Vinyl"),Ui.t("专辑封面","Album sleeve")]}
            SwitchRow {label:Ui.t("播放时旋转唱片","Spin vinyl during playback");key:"spinCover"}
            SwitchRow {label:Ui.t("用封面配色渲染背景","Use artwork colors in the background");key:"artBackdrop"}
            SwitchRow {label:Ui.t("Windows 系统媒体控制与曲目信息","Windows media controls and track info");key:"mediaKeys"}
            SwitchRow {label:Ui.t("启用全局快捷键","Register global shortcuts");key:"hotkeys"}
            Pick {label:Ui.t("播放顺序","Play order");key:"mode";options:Ui.modes}
            Pick {label:Ui.t("曲目衔接","Track transition");key:"crossfade";values:[0,1,2,3,5,8];options:[Ui.t("无缝衔接","Gapless"),"1 s","2 s","3 s","5 s","8 s"]}
            Desc {visible:App.prefs.crossfade>0;text:Ui.t("交叉淡化适用于正常速度与音调下的共享立体声本地 PCM。按较短曲长和预缓冲调整，独占、直通、循环片段与对比试听保持原路径。","Crossfade uses shared stereo PCM files at normal speed and pitch. Short tracks and buffer availability limit the overlap. Exclusive, pass-through, loop and A/B paths are unchanged.")}
            Divider {}
            FormLine {label:Ui.t("当前工作区布局","Current workspace")
                Btn {text:Ui.t("恢复默认布局","Restore layout");glyph:"rotate-ccw";onClicked:prefs.host.resetLayout()}
            }
        }
    }
    Component {
        id:audio
        ColumnLayout {
            id:audioPage
            readonly property bool asio:App.prefs.device.startsWith("asio:")
            spacing:9
            Heading {text:Ui.t("Windows 音频设备","Windows audio device")}
            RowLayout {
                Layout.fillWidth:true
                Choice {
                    id:output
                    Layout.fillWidth:true;Layout.preferredHeight:33
                    readonly property int chosen:App.outputs.findIndex(d=>d.id===App.prefs.device)
                    readonly property bool missing:!!App.prefs.device && chosen<0
                    model:[Ui.t("系统默认输出","System default output")].concat(App.outputs.map(d=>d.name)).concat(missing?[Ui.t("已保存的设备 · 离线","Saved endpoint · offline")]:[])
                    selectedIndex:missing?App.outputs.length+1:chosen+1
                    onActivated:i=>{if(i<=App.outputs.length)App.setting("device",i>0?App.outputs[i-1].id:"")}
                }
                Btn {glyph:"refresh-cw";tip:Ui.t("重新枚举","Refresh devices");onClicked:App.refreshDevices()}
            }
            Desc {visible:App.prefs.device!=="" && !App.outputs.some(d=>d.id===App.prefs.device);color:Ui.amber;text:Ui.t("已保存的设备不可用，请选择其他输出。","Saved device unavailable. Select another output.")}
            Pick {visible:!audioPage.asio;label:Ui.t("输出方式","Output mode");key:"exclusive";options:[Ui.t("WASAPI 共享","WASAPI shared"),Ui.t("WASAPI 独占","WASAPI exclusive")];values:[false,true]}
            Pick {visible:App.prefs.exclusive || audioPage.asio;label:Ui.t("输出采样率","Output sample rate");key:"outRate";values:[0,44100,48000,88200,96000,176400,192000,352800,384000];options:values.map(x=>x?Ui.rate(x):Ui.t("跟随音源","Follow source"))}
            Pick {visible:App.prefs.exclusive && !audioPage.asio;label:Ui.t("独占有效位深","Exclusive bit depth");key:"outBits";values:[0,16,24,32];options:[Ui.t("自动协商","Auto negotiate"),"16 bit","24 bit","32 bit"]}
            SwitchRow {visible:App.prefs.exclusive && !audioPage.asio;label:Ui.t("优先使用整数 PCM 直通","Prefer integer PCM pass-through");key:"exactPcm"}
            Desc {visible:App.prefs.exclusive && !audioPage.asio && App.prefs.exactPcm;text:Ui.t("本地双声道整数音频，采样率一致、输出位深充足、无增益或处理时直通，跳过抖动。不会自动提升音量。请先降低外部设备音量，再调整软件音量。","Stereo integer files pass through without dither at the same rate, sufficient depth and unity gain with processing off. Volume never increases automatically. Lower external volume before changing software gain.")}
            Pick {visible:!audioPage.asio;label:Ui.t("请求缓冲时长","Requested buffer");key:"buffer";values:[10,20,30,50,80,100,150,200,300];options:Ui.choices(values," ms")}
            Pick {visible:audioPage.asio;label:Ui.t("ASIO 缓冲帧数","ASIO buffer frames");key:"asioFrames";values:[0,32,64,128,256,512,1024,2048,4096];options:values.map(x=>x?String(x):Ui.t("驱动默认值","Driver default"))}
            FormLine {visible:audioPage.asio;label:Ui.t("ASIO 起始输出声道","First ASIO output channel")
                Num {value:App.prefs.asioOut+1;minimum:1;maximum:256;decimals:0;onEdited:n=>App.setting("asioOut",n-1)}
            }
            Desc {visible:audioPage.asio || App.prefs.exclusive;text:audioPage.asio?Ui.t("使用驱动提供的 PCM 格式。声道从 1 开始编号，缓冲大小须由驱动支持。","Uses driver PCM. Channel numbering starts at 1. Choose a buffer size supported by the driver."):App.prefs.exclusive?Ui.t("独占输出会占用设备。若设备不支持选定格式，播放将停止并报告错误。","Exclusive playback reserves the device and stops with an error if the requested format is unsupported."):Ui.t("共享模式采用 Windows 混音格式，实际缓冲时长由设备决定。","Shared mode uses the Windows mix format. The actual buffer duration depends on the endpoint.")}
            Pick {label:Ui.t("网络启动预缓冲","Stream startup buffer");key:"streamBuffer";values:[20,40,80,120,200,350,500,800];options:Ui.choices(values," ms")}
            SwitchRow {visible:!audioPage.asio && App.prefs.device==="" && !App.prefs.exclusive;label:Ui.t("播放时跟随系统默认输出切换","Follow default output while playing");key:"deviceFollow"}
            SwitchRow {visible:!audioPage.asio && !!App.prefs.device && !App.prefs.exclusive;label:Ui.t("原设备在 90 秒内重连时继续播放本地 PCM","Resume local PCM if this device returns within 90 s");key:"resumeEndpoint"}
            Desc {visible:!audioPage.asio && !!App.prefs.device && !App.prefs.exclusive && App.prefs.resumeEndpoint;text:Ui.t("仅限断开时正在播放的共享模式本地 PCM，重连后会发声。暂停、停止、换曲、独占、DSD 和对比试听均不自动恢复。","Audible restart is limited to previously playing shared-mode local PCM on this same device. Pause, stop, track changes, exclusive output, DSD and comparisons do not auto-resume.")}
            SwitchRow {label:Ui.t("设备支持时保留 5.1 / 7.1 声道","Preserve 5.1 / 7.1 where supported");key:"multichannel"}
            SwitchRow {label:Ui.t("整型输出启用 TPDF 抖动","TPDF dither for integer output");key:"dither"}
            Divider {}
            Heading {text:Ui.t("采样率转换与增益","Resampling & gain")}
            Pick {label:Ui.t("重采样器","Resampler");key:"resampler";options:["SWResample",Ui.t("SoXR · 高质量 24 bit","SoXR · High 24 bit"),Ui.t("SoXR · 高精度 33 bit","SoXR · Very high 33 bit")]}
            FormLine {label:Ui.t("SoXR 通带","SoXR passband");visible:App.prefs.resampler>0
                Num {Layout.preferredWidth:110;value:100*App.prefs.cutoff;suffix:"%";minimum:80;maximum:99.5;decimals:1;step:.1;onEdited:n=>App.setting("cutoff",n/100)}
            }
            Pick {label:Ui.t("响度归一化","Normalization");key:"normalization";options:[Ui.t("关闭","Off"),Ui.t("ReplayGain · 音轨","ReplayGain · Track"),Ui.t("ReplayGain · 专辑","ReplayGain · Album"),Ui.t("分析响度 · LUFS","Measured LUFS")]}
            FormLine {label:Ui.t("目标综合响度","Target loudness");visible:App.prefs.normalization===3
                Num {Layout.preferredWidth:110;value:App.prefs.target;suffix:"LUFS";minimum:-30;maximum:-8;decimals:1;onEdited:n=>App.setting("target",n)}
            }
            SwitchRow {label:Ui.t("依据已知峰值限制归一化增益","Cap gain using known peaks");key:"avoidClip"}
            Desc {visible:App.prefs.normalization!==0;text:Ui.t("ReplayGain 需要对应标签。LUFS 归一化使用已缓存的整曲分析值，在下次播放时生效。","ReplayGain requires track or album tags. LUFS uses a full-track measurement on the next playback start.")}
            Btn {text:Ui.t("重置输出参数","Reset output settings");glyph:"rotate-ccw";onClicked:App.resetSettings("audio")}
        }
    }
    Component {
        id:dsdSettings
        ColumnLayout {
            id:dsdPage
            readonly property string device:App.prefs.device||""
            readonly property bool asio:device.startsWith("asio:")
            readonly property var output:App.outputs.find(d=>d.id===device)
            readonly property bool ready:device!=="" && !!output && (asio || !!App.prefs.exclusive)
            readonly property string format:asio?"Native DSD · ASIO":"DoP · WASAPI"
            spacing:10
            Heading {text:Ui.t("DSD 播放","DSD playback")}
            FormLine {
                label:Ui.t("播放方式","Playback mode")
                Btn {text:Ui.t("转为 PCM","Convert to PCM");active:App.dsdMode===0;onClicked:App.armDsd(0,"")}
                Btn {
                    text:dsdPage.format;glyph:"shield-check";active:App.dsdMode!==0
                    enabled:dsdPage.ready
                    onClicked:if(!active){arm.current=dsdPage.device;arm.open()}
                }
            }
            RowLayout {
                Layout.fillWidth:true
                Icon {name:"headphones";side:16;ink:Ui.muted}
                Txt {Layout.fillWidth:true;text:dsdPage.output?.name||Ui.t("系统默认输出","System default output");color:Ui.text}
                Btn {text:Ui.t("音频输出","Audio output");glyph:"chevron-right";flat:true;onClicked:prefs.section=1}
            }
            Desc {visible:!dsdPage.ready;text:Ui.t("直通需在「音频输出」中指定支持 DoP 的 WASAPI 独占设备或原生 DSD 的 ASIO 驱动。","For passthrough, select a DoP-capable WASAPI exclusive device or a Native DSD ASIO driver in Audio output.")}
            Desc {visible:App.dsdMode!==0;color:Ui.amber;text:Ui.t("直通时请在 DAC 上调节音量。软件增益、实时仪表、变速和 DSP 已旁路。","Use the DAC volume control. Software gain, live meters, speed and DSP are bypassed during passthrough.")}
            Divider {}
            Heading {text:Ui.t("DSD 转 PCM","DSD to PCM")}
            Pick {label:Ui.t("转换采样率","PCM sample rate");key:"dsdPcmRate";values:[88200,176400,352800];options:values.map(x=>Ui.rate(x))}
            Pick {label:Ui.t("低通滤波器","Low-pass filter");key:"dsdLowpass";values:[30000,40000,50000,70000];options:values.map(x=>Ui.rate(x))}
            FormLine {
                label:Ui.t("转换增益","Conversion gain")
                Num {Layout.preferredWidth:116;value:App.prefs.dsdGain;minimum:-6;maximum:6;step:.5;decimals:1;suffix:"dB";onEdited:n=>App.setting("dsdGain",n)}
            }
            Desc {visible:App.prefs.dsdLowpass>App.prefs.dsdPcmRate*.38;text:Ui.t("为防止混叠，此采样率下的截止频率限制为 ","Cutoff limited to avoid aliasing at this rate · ")+Ui.rate(App.prefs.dsdPcmRate*.38)}
            Desc {text:Ui.t("离线分析、A/B 对比与音频导出始终使用以上 PCM 转换参数。","Offline analysis, A/B comparison and audio export always use these PCM settings.")}
            Divider {}
            Heading {text:"DSF   ·   DSDIFF   ·   SACD ISO"}
            Desc {text:Ui.t("支持 DSD64 至 DSD512。无加密 SACD 镜像按分区和轨号导入。","DSD64 through DSD512. Unencrypted SACD images are imported by area and track.")}
            Sheet {
                id:arm;objectName:"armDsdPopup"
                property string current:""
                glyph:"triangle-alert";heading:Ui.t("启用 DSD 直通","Enable DSD passthrough")
                width:Math.min(522,prefs.width-36);height:Ui.scale>1?322:296
                ColumnLayout {
                    anchors.fill:parent;anchors.margins:20;spacing:11
                    Txt {Layout.fillWidth:true;size:14;strong:true;color:Ui.ink;text:dsdPage.format}
                    Txt {Layout.fillWidth:true;text:dsdPage.output?.name||"";color:Ui.text}
                    Desc {color:Ui.amber;text:Ui.t("不兼容的设备可能发出强噪声。请先降低外部音量，并确认所选 DAC 和驱动支持此模式。软件音量滑块不会衰减 DSD 信号。","An incompatible device can emit loud noise. Lower the hardware volume and verify support on this DAC and driver. The software volume slider cannot attenuate DSD.")}
                    Item {Layout.fillHeight:true}
                    RowLayout {
                        Layout.fillWidth:true
                        Item {Layout.fillWidth:true}
                        Btn {text:Ui.t("取消","Cancel");onClicked:arm.close()}
                        Btn {primary:true;enabled:dsdPage.ready && dsdPage.device===arm.current;text:Ui.t("已确认设备支持，启用","Confirm support and enable");onClicked:{App.armDsd(dsdPage.asio?2:1,arm.current);arm.close()}}
                    }
                }
            }
        }
    }
    Component {
        id:analyzer
        ColumnLayout {
            spacing:9
            Heading {text:Ui.t("实时仪表","Live instruments")}
            Pick {label:Ui.t("分析信号位置","Analysis tap");key:"tap";options:Ui.taps}
            Pick {label:Ui.t("刷新上限","Refresh limit");key:"fps";values:[10,15,20,24,30,45,60,75,90];options:Ui.choices(values," fps")}
            Pick {label:Ui.t("平均模式","Averaging");key:"average";options:[Ui.t("振幅","Amplitude"),Ui.t("功率","Power"),Ui.t("分贝","Decibels")]}
            FormLine {label:Ui.t("保持衰减 · 0 为无限保持","Peak decay · 0 holds indefinitely")
                Num {value:App.prefs.decay;minimum:0;maximum:60;step:.5;decimals:1;suffix:"dB/s";Layout.preferredWidth:113;onEdited:n=>App.setting("decay",n)}
            }
            SwitchRow {label:Ui.t("自动设置频率范围","Automatic frequency bounds");key:"autoScale"}
            RowLayout {
                visible:!App.prefs.autoScale;Layout.fillWidth:true
                Txt {text:Ui.t("频率下限与上限","Frequency bounds");Layout.fillWidth:true}
                Num {value:App.prefs.minHz;minimum:1;maximum:App.prefs.maxHz-1;decimals:0;suffix:"Hz";onEdited:n=>App.setting("minHz",n)}
                Num {value:App.prefs.maxHz;minimum:App.prefs.minHz+1;maximum:192000;decimals:0;suffix:"Hz";onEdited:n=>App.setting("maxHz",n)}
            }
            Pick {label:Ui.t("声谱图时间跨度","Spectrogram history");key:"historySec";values:[2,4,6,8,10,12,16,20];options:Ui.choices(values," s")}
            Pick {label:Ui.t("倍频程分辨率","Octave resolution");key:"octaves";values:[1,3,6,12];options:["1/1","1/3","1/6","1/12"]}
            Pick {label:Ui.t("示波器时基","Oscilloscope time span");key:"scopeMs";values:[1,2,5,10,15,20,22,30,50,80,100];options:Ui.choices(values," ms")}
            Pick {label:Ui.t("示波器垂直增益","Scope amplitude");key:"meterZoom";values:[.5,1,2,4,8,16];options:Ui.choices(values,"×")}
            SwitchRow {label:Ui.t("在左声道过零上升沿触发","Trigger on left rising zero crossing");key:"trigger"}
            SwitchRow {label:Ui.t("显示十字测量光标","Show crosshair");key:"crosshair"}
            SwitchRow {label:Ui.t("显示频谱参考线","Show reference line");key:"showRef"}
            FormLine {label:Ui.t("参考电平","Reference level");visible:App.prefs.showRef
                Num {value:App.prefs.refLine;minimum:-150;maximum:6;decimals:1;suffix:"dB";onEdited:n=>App.setting("refLine",n)}
            }
            Btn {text:Ui.t("恢复仪表默认值","Restore analyzer defaults");glyph:"rotate-ccw";onClicked:App.resetSettings("analysis")}
        }
    }

    Component {
        id:catalog
        ColumnLayout {
            spacing:10
            Heading {text:Ui.t("媒体库与文件监控","Library & folder monitoring")}
            SwitchRow {label:Ui.t("监控添加的文件夹","Watch imported folders");key:"watch"}
            Repeater {
                model:App.library.roots
                RowLayout {
                    required property string modelData
                    Layout.fillWidth:true
                    Icon {name:"folder";side:15}
                    Txt {Layout.fillWidth:true;text:modelData;elide:Text.ElideMiddle;size:11}
                    Btn {glyph:"x";tip:Ui.t("停止监控该目录","Stop watching folder");flat:true;onClicked:App.library.stopWatching(modelData)}
                }
            }
            RowLayout {
                Btn {text:Ui.t("添加目录","Add folder");glyph:"folder-plus";onClicked:Ui.shell.openFolder(0)}
                Btn {text:Ui.t("增量更新","Rescan");glyph:"refresh-cw";enabled:App.library.roots.length>0;onClicked:App.library.rescans()}
            }
            Divider{}
            Heading {text:Ui.t("离线分析","Offline analysis")}
            SwitchRow {label:Ui.t("载入本地音频后自动分析","Analyze local tracks on load");key:"autoAnalyze"}
            Pick {label:Ui.t("并行分析文件数","Parallel batch files");key:"batchWorkers";values:[0,1,2,3,4];options:[Ui.t("自动","Automatic"),"1","2","3","4"]}
            Pick {label:Ui.t("批量任务优先级","Batch priority");key:"batchPriority";options:Ui.en?["Background","Normal"]:["后台","正常"]}
            SwitchRow {label:Ui.t("保留整曲分析缓存","Keep full-track analysis cache");key:"cache"}
            FormLine {label:Ui.t("静音检测阈值","Silence threshold")
                Num {value:App.prefs.silentDb;minimum:-100;maximum:-20;decimals:1;suffix:"dBFS";Layout.preferredWidth:116;onEdited:n=>App.setting("silentDb",n)}
            }
            Btn {text:Ui.t("清除分析缓存","Clear analysis cache");glyph:"trash-2";onClicked:App.clearCache()}
            Divider {}
            Heading {text:Ui.t("本地数据","Local data")}
            Desc {text:App.dataDir}
            Btn {text:Ui.t("打开数据目录","Show data folder");glyph:"folder-open";onClicked:App.reveal(App.dataDir)}
        }
    }
    Component {
        id:guide
        ColumnLayout {
            spacing:9
            RowLayout {
                Layout.fillWidth:true
                Heading {text:Ui.t("快速开始","Quick start")}
                Btn {glyph:"book-open";text:Ui.t("工作站手册","User guide")+"  ·  F1";onClicked:{prefs.close();Ui.shell.openHandbook()}}
            }
            Desc {text:Ui.t("打开文件或把音乐拖到窗口。单击队列项目载入，双击播放。分析图表会显示真实信号，停止时可查看片段预览。","Open a file or drop audio onto the window. Click a queue item to load it, or double-click to play. When stopped, a short preview shows the decoded signal.")}
            Desc {text:Ui.t("实时仪表标题可切换视图，拖动标题左侧的手柄交换位置。滚轮缩放图表，右键拖动平移，右键单击重置。离线视图中拖动波形可测量或导出选区。","Use instrument titles to change views. Drag the handle beside a title to swap views. Scroll to zoom, right-drag to pan and right-click to reset. Drag over the offline waveform to measure or render a selection.")}
            Divider {}
            Heading {text:Ui.t("键盘快捷键","Keyboard shortcuts")}
            Repeater {
                model:[["Ctrl+O",Ui.t("打开文件","Open")],["Ctrl+Shift+O",Ui.t("扫描目录","Scan folder")],["Space / S",Ui.t("播放暂停 / 停止","Play or pause / stop")],
                ["Ctrl+← / →",Ui.t("上一首 / 下一首","Previous / next")],["← / →",Ui.t("前后移动 5 秒","Seek 5 seconds")],["[   ]",Ui.t("设置循环起止点","Set loop points")],
                ["Ctrl+G",Ui.t("精确定位","Precise seek")],["M",Ui.t("添加标记","Add marker")],["F / F5",Ui.t("冻结仪表 / 分析整曲","Freeze meters / analyze track")],
                ["Ctrl+B",Ui.t("切换 DSP 旁路","Bypass DSP")],["Ctrl+E",Ui.t("导出音频","Render audio")],["Ctrl+S",Ui.t("保存工程","Save project")],
                ["Alt+I",Ui.t("曲目详情","Track details")]/*@full*/,["Ctrl+K",Ui.t("本地 AI","Local AI")]/*@end*/,
                ["Alt+1 … 5",Ui.t("切换主工作区","Switch workspace")],["Alt+6 / 7 / 8",Ui.t("对比 / DSP / 测量独立窗口","Compare / DSP / measurement windows")],["Ctrl+1 / 2",Ui.t("显示两侧面板","Toggle side panes")],["F11",Ui.t("切换全屏","Full screen")],["Ctrl+,",Ui.t("设置","Settings")]]
                Pair {required property var modelData;Layout.fillWidth:true;label:modelData[1];value:modelData[0];ink:Ui.accent}
            }
        }
    }
    Component {
        id:diagnostics
        ColumnLayout {
            id:info
            spacing:9
            property var runtime:App.diagnostics
            Timer {interval:1050;running:prefs.visible;repeat:true;onTriggered:info.runtime=App.diagnostics}
            RowLayout {
                Layout.fillWidth:true
                Heading {text:Ui.t("本地崩溃报告","Local crash reports")+"  ·  "+Maintenance.crashes.length}
                Btn {text:Ui.t("查看目录","Open folder");glyph:"folder-open";flat:true;onClicked:Maintenance.showCrashes()}
            }
            Desc {text:Ui.t("最多保留 20 份报告，只记录组件、版本、时间、异常码和模块偏移。不会自动上传。","Up to 20 local reports. Records version, time, component, exception code and module offset. No automatic uploads.")}
            Repeater {
                model:Maintenance.crashes.slice(0,4)
                RowLayout {
                    required property int index;required property var modelData
                    Layout.fillWidth:true
                    Txt {text:modelData.utc+"  ·  "+modelData.component+"  ·  "+(modelData.code||modelData.kind);size:11;numeric:true;Layout.fillWidth:true}
                    Btn {text:Ui.t("复制","Copy");glyph:"copy";flat:true;onClicked:{App.copyText(Maintenance.report(parent.index));App.showMessage(Ui.t("已复制报告","Report copied"))}}
                }
            }
            Divider {}
            Heading {text:Ui.t("运行环境","Runtime")}
            Pair {Layout.fillWidth:true;label:Ui.t("系统","Operating system");value:info.runtime.os;mono:false}
            Pair {Layout.fillWidth:true;label:"Qt";value:info.runtime.qt}
            Pair {Layout.fillWidth:true;label:Ui.t("处理器与线程","CPU & threads");value:info.runtime.cpu+"  ·  "+info.runtime.threads}
            Pair {Layout.fillWidth:true;label:Ui.t("渲染后端","Graphics");value:info.runtime.graphics}
            Pair {Layout.fillWidth:true;label:"FFmpeg";value:info.runtime.av}
            Pair {Layout.fillWidth:true;label:Ui.t("FFT 引擎","FFT backend");value:info.runtime.fft}
            Pair {Layout.fillWidth:true;label:"Highway SIMD";value:info.runtime.simd;ink:Ui.accent}
            Pair {Layout.fillWidth:true;label:Ui.t("进程 CPU / 工作集","CPU / working set");value:Ui.unit(info.runtime.processCpu,"%",1)+"   ·   "+Ui.unit(info.runtime.memory,"MiB",1)}
            Pair {Layout.fillWidth:true;label:Ui.t("仪表计算 / 刷新间隔","Meter compute / refresh");value:Ui.unit(App.meters.computeMs,"ms",2)+"   ·   "+Ui.unit(App.meters.refreshMs,"ms",0)}
            Pair {Layout.fillWidth:true;label:Ui.t("后台线程","Active workers");value:String(info.runtime.workers)}
            Pair {Layout.fillWidth:true;label:"SQLite FTS5";value:info.runtime.fts?"ON":"OFF";ink:info.runtime.fts?Ui.green:Ui.amber}
            Pair {Layout.fillWidth:true;label:Ui.t("媒体库条目","Tracks indexed");value:String(App.library.total)}
            Divider {}
            Heading {text:Ui.t("设备信息","Endpoint info")}
            Desc {text:App.device.name||Ui.t("暂无活动输出","No render endpoint")}
            Pair {Layout.fillWidth:true;label:Ui.t("播放端点 / 采集端点","Render / capture");value:App.outputs.length+" / "+App.inputs.length}
            Pair {Layout.fillWidth:true;label:Ui.t("混音与输出格式","Mix / output");value:Ui.rate(App.device.rate)+"  ·  "+(App.device.bits||"—")+" bit  ·  "+(App.device.channels||"—")+" ch"}
            Pair {Layout.fillWidth:true;label:Ui.t("分析丢弃块","Dropped analysis blocks");value:String(info.runtime.drops)}
            Pair {Layout.fillWidth:true;label:Ui.t("欠载事件","Underruns");value:String(App.device.underruns||0)}
            Pair {Layout.fillWidth:true;label:Ui.t("设备缓冲时长","Endpoint buffer");value:Ui.unit(App.device.bufferMs,"ms",2)}
            Pair {Layout.fillWidth:true;label:Ui.t("设备时钟位置","Device clock · frames");value:String(App.device.clockFrames??"—")}
            Pair {Layout.fillWidth:true;label:Ui.t("驱动报告延迟","Reported latency");value:Ui.unit(App.device.driverLatency,"ms",2)}
            Pair {visible:!!App.device.asio;Layout.fillWidth:true;label:Ui.t("驱动帧数 / 异常计数","Driver frames / xruns");value:String(App.device.driverFrames||"—")+" / "+(App.device.driverDrops||0)}
            Pair {Layout.fillWidth:true;label:Ui.t("解码预缓冲","Decoded ahead");value:Ui.unit(App.device.buffered,"ms",1)}
            Btn {text:Ui.t("查看日志文件","Reveal log file");glyph:"file-text";onClicked:App.reveal(App.dataDir+"/auralis.log")}
        }
    }
    /*@full*/
    Component {
        id:mcpSettings
        ColumnLayout {
            spacing:9
            FormLine {
                label:Ui.t("允许当前用户通过 MCP 连接","Allow local MCP connections")
                Txt {text:Mcp.enabled?Mcp.clients+Ui.t(" 个连接"," connected"):Ui.t("已关闭","Off");size:11;color:Mcp.enabled?Ui.accent:Ui.muted}
                Toggle {checked:Mcp.enabled;onToggled:Mcp.enable(checked)}
            }
            Desc {text:Ui.t("向同一 Windows 用户的本机程序开放曲库、选区、测量与 AI 分析。连接的 AI 客户端可能把读取到的结果发送给它的模型提供商。","Local clients running as your Windows user can read the library, set selections and run analyses. AI clients may send results to their model provider.")}
            Txt {visible:!!Mcp.latest;Layout.fillWidth:true;numeric:true;color:Ui.accent;size:11;text:Mcp.latest}
            Divider {}
            Heading {text:Ui.t("本次运行的附加权限","Additional permissions for this session")}
            Repeater {
                model:["import","export","dsp","playback","capture","extensions"]
                FormLine {
                    required property int index
                    required property string modelData
                    enabled:Mcp.enabled;opacity:enabled?1:.55
                    label:(Ui.en?["Import local audio files","Write to MCP Exports","Edit DSP and trusted effect parameters","Start playback and ABX monitoring","Start microphone or system capture","Run user-registered analysis plug-ins"]:
                        ["导入本机音频文件","写入 MCP Exports 目录","修改 DSP 与已信任插件的参数","启动播放和 ABX 试听","启动麦克风或系统回环采集","运行用户已注册的分析插件"])[index]
                    Toggle {checked:!!Mcp.grants[parent.modelData];onToggled:Mcp.grant(parent.modelData,checked)}
                }
            }
            Divider {}
            Heading {text:Ui.t("连接 AI 客户端","Connect an AI client")}
            Choice {
                id:connectionMode;Layout.fillWidth:true;selectedIndex:0
                model:Ui.en?["Current window · stdio","Independent analysis · stdio"]:["连接当前窗口 · stdio","独立后台分析 · stdio"]
            }
            Desc {text:connectionMode.currentIndex===0?Ui.t("启用上方开关，复制配置到客户端并重启连接。分析会反映在当前窗口。","Enable the switch above. Paste the configuration into your client and reconnect to work in this window."):
                  Ui.t("独立模式使用单独的曲库。允许本机文件导入、导出与 DSP 编辑，禁用播放和采集。","Standalone mode uses its own library and permits local imports, exports and DSP editing. Playback and capture are disabled.")}
            Txt {Layout.fillWidth:true;text:Mcp.program;numeric:true;size:11;elide:Text.ElideMiddle}
            RowLayout {
                Layout.fillWidth:true
                Repeater {
                    model:["Codex · TOML","MCP · JSON"]
                    Btn {
                        required property string modelData
                        required property int index
                        Layout.fillWidth:true;glyph:"copy";text:modelData
                        onClicked:{App.copyText(Mcp.configuration(index===0,connectionMode.currentIndex===1));App.showMessage(Ui.t("已复制 MCP 配置","MCP settings copied"))}
                    }
                }
            }
        }
    }
    /*@end*/
    Component {
        id:about
        ColumnLayout {
            spacing:13
            RowLayout {
                spacing:15;Layout.topMargin:4;Layout.bottomMargin:10
                Image {Layout.preferredWidth:64;Layout.preferredHeight:64;source:"qrc:/assets/brand.png"}
                ColumnLayout {
                    Txt {text:Qt.application.name;font.family:Ui.latin;strong:true;size:26;color:Ui.ink}
                    Txt {text:Ui.t("音频播放与分析工作站","Audio Playback & Analysis Workstation");size:13;color:Ui.muted}
                }
            }
            Pair {Layout.fillWidth:true;label:Ui.t("版本","Version");value:App.version+"  ·  Windows x64"}
            Divider {}
            Heading {text:Ui.t("版本更新","Software updates")}
            FormLine {
                label:Ui.t("每天自动检查 GitHub 正式发布","Check GitHub Releases daily")
                Toggle {checked:Maintenance.automatic;onToggled:Maintenance.automatic=checked}
            }
            RowLayout {
                Layout.fillWidth:true
                Btn {enabled:!Maintenance.update.checking;glyph:"refresh-cw";text:Ui.t("检查更新","Check for updates");onClicked:Maintenance.check()}
                Btn {text:Maintenance.update.available?Ui.t("获取新版本","Get update"):"GitHub Releases";primary:!!Maintenance.update.available;onClicked:Maintenance.releases()}
                Item {Layout.fillWidth:true}
            }
            Desc {
                readonly property var u:Maintenance.update
                color:u.error?Ui.amber:u.available?Ui.accent:Ui.muted
                text:u.checking?Ui.t("正在连接 GitHub…","Checking GitHub…"):u.error?Ui.t("检查失败 · ","Check failed · ")+u.error:
                    u.empty?Ui.t("项目暂未提供公开正式版本。","No public stable release is available."):u.tag?
                    (u.available?Ui.t("新版本 ","New version "):Ui.t("当前版本已是最新。GitHub 正式版 ","Up to date. GitHub release "))+u.tag:
                    Ui.t("仅查询 huskyyy177/Auralis 的公开版本。手动选择下载安装，不上传曲库或日志。","Checks public releases of huskyyy177/Auralis. You choose when to download and install. No library or log uploads.")
            }
            Txt {visible:!!Maintenance.update.checked;Layout.fillWidth:true;size:11;color:Ui.dim;text:Ui.t("上次检查  ","Last check  ")+(Maintenance.update.checked||"")}
            Divider {}
            Heading {text:Ui.t("引擎与第三方组件","Engine & components")}
            Desc {
                text:"C++20   ·   Qt "+App.diagnostics.qt+"   ·   Qt Quick Scene Graph\nWASAPI   ·   ASIO   ·   VST3   ·   CLAP\n"
                /*@full*/
                    +"ONNX Runtime   ·   CUDA   ·   DirectML   ·   Northlight CLAP   ·   MERT\n"
                    +"HTDemucs   ·   BS-RoFormer   ·   Basic Pitch   ·   RMVPE   ·   Whisper\n"
                /*@end*/
                    +"FFmpeg 8.1   ·   SoXR   ·   SoundTouch   ·   TagLib\n"
                    +"FFTW3   ·   libebur128   ·   "/*@full*/+"GstPEAQ   ·   "/*@end*/+"Eigen   ·   Google Highway\n"
                    +"SQLite FTS5   ·   Zstandard   ·   spdlog   ·   fmt   ·   Lucide"
            }
            Desc {
                text: /*@full*/Ui.t("HTDemucs 与 MERT 模型仅供非商业使用。","HTDemucs and MERT weights are non-commercial. ")+/*@end*/
                    Ui.t("FFTW3 与 ASIO SDK 使用 GPL 许可。分发或闭源商用前请核对授权。许可证与来源见程序目录中的 licenses。","FFTW3 and ASIO SDK use GPL terms. Review licensing for distribution or proprietary use. See licenses for notices and sources.")
            }
        }
    }
}


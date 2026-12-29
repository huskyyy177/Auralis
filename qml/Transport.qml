import QtQuick
import QtQuick.Layouts
import QtQuick.Controls
import Auralis

Rectangle {
    id:bar
    color:Ui.panel
    readonly property bool compact:width<1300
    readonly property bool empty:!App.current.type
    readonly property bool sourceLive:Ui.live(App.current)
    readonly property string stateText: App.device.waiting && App.status===1?Ui.t("缓冲中","Buffering"):App.status===1?(App.device.capture?Ui.t("采集中","Capturing"):Ui.t("播放中","Playing")):App.status===2?Ui.t("已暂停","Paused"):Ui.t("就绪","Ready")
    readonly property real progress: App.duration>0 ? Ui.clamp(App.position/App.duration,0,1) : 0
    readonly property string title:Ui.title(App.current)
    function modeMenu(anchor) {
        let w=Ui.shell,items=[]
        for(let i=0;i<4;i++)items.push(w.act(Ui.modes[i],App.prefs.mode===i?"check":["list-ordered","repeat","repeat-1","shuffle"][i],()=>App.setting("mode",i)))
        w.popup(anchor,items)
    }
    function loopMenu(anchor) {
        let w=Ui.shell
        w.popup(anchor,[
            w.act(Ui.t("设置 A 点","Set A"),"flag",()=>App.setLoop(App.position,App.loopB,false),"["),
            w.act(Ui.t("设置 B 点并循环","Set B & loop"),"repeat",()=>App.setLoop(App.loopA<0?0:App.loopA,App.position,true),"]"),
            w.act(Ui.t("循环所选区间","Loop selection"),"scan-line",()=>App.setLoop(App.from,App.to,true),"",App.to>App.from),
            w.act(Ui.t("编辑区间…","Edit range…"),"pen-line",()=>w.openDialog("loop")),
            w.act(App.looping?Ui.t("停用区间循环","Disable A–B loop"):Ui.t("启用区间循环","Enable A–B loop"),"power",()=>App.setLoop(App.loopA,App.loopB,!App.looping),"",App.loopA>=0 && App.loopB>App.loopA),
            w.act(Ui.t("清除 A / B","Clear A / B"),"x",()=>App.setLoop(-1,-1,false))])
    }
    Line {width:parent.width;color:Ui.rim}
    RowLayout {
        anchors.fill:parent;anchors.leftMargin:14;anchors.rightMargin:15;anchors.bottomMargin:25;spacing:bar.compact?8:13
        RowLayout {
            Layout.preferredWidth:bar.compact?177:226;Layout.maximumWidth:bar.compact?177:226;spacing:11
            Rectangle {
                Layout.preferredWidth:43;Layout.preferredHeight:43;radius:5;color:Ui.tint;clip:true
                Icon {name:App.current.type==="capture"?"mic":App.current.type==="tone"?"audio-waveform":"music-2";ink:Ui.accent;side:23;anchors.centerIn:parent}
                Image {visible:source!=="";source:App.artUrl(App.current);asynchronous:true;anchors.fill:parent;sourceSize.width:96;sourceSize.height:96;fillMode:Image.PreserveAspectCrop}
                MouseArea {anchors.fill:parent;cursorShape:Qt.PointingHandCursor;onClicked:Ui.shell.openListening();hoverEnabled:true;Tip{visible:parent.containsMouse;text:Ui.t("沉浸播放","Immersive player")+"  Alt+2"}}
            }
            ColumnLayout {
                spacing:4;Layout.fillWidth:true
                Txt {text:bar.title;color:Ui.ink;size:13;strong:true;Layout.fillWidth:true;TapHandler{onTapped:Ui.shell.openListening()}HoverHandler{id:titleHover;cursorShape:Qt.PointingHandCursor}Tip{visible:titleHover.hovered;text:bar.title}}
                Txt {text:App.current.artist || App.current.format || "Auralis";size:11;color:Ui.muted;Layout.fillWidth:true}
            }
        }
        Btn {flat:true;visible:!bar.compact && App.current.type==="file";glyph:"heart";filled:!!App.current.liked;ink:filled?Ui.red:Ui.muted;onClicked:App.library.like(App.current.id,!filled);tip:filled?Ui.t("取消喜欢","Unlike"):Ui.t("喜欢","Like")}
        Line {vertical:true;Layout.preferredHeight:32;color:Ui.rim}
        RowLayout {
            spacing:bar.compact?1:4
            Btn {flat:true;glyph:"shuffle";iconSize:17;tip:Ui.t("随机播放","Shuffle");active:App.prefs.mode===3;onClicked:App.setting("mode",active?0:3)}
            Btn {flat:true;glyph:"skip-back";filled:true;iconSize:17;tip:Ui.t("上一首","Previous");onClicked:App.next(-1)}
            Btn {primary:true;glyph:App.status===1?"pause":"play";filled:true;iconSize:20;corner:20;implicitWidth:40;implicitHeight:40;tip:Ui.t("播放 / 暂停","Play / pause")+"  Space";onClicked:App.toggle()}
            Btn {flat:true;glyph:"skip-forward";filled:true;iconSize:17;tip:Ui.t("下一首","Next");onClicked:App.next(1)}
            Btn {flat:true;glyph:"square";filled:true;iconSize:15;tip:Ui.t("停止","Stop")+"  S";onClicked:App.stop()}
            Btn {flat:true;glyph:App.prefs.mode===2?"repeat-1":"repeat";active:App.prefs.mode===1 || App.prefs.mode===2;tip:Ui.modes[App.prefs.mode];onClicked:bar.modeMenu(this)}
        }
        ColumnLayout {
            Layout.fillWidth:true;Layout.minimumWidth:190;spacing:4
            Item {
                id:scrub;Layout.fillWidth:true;Layout.preferredHeight:bar.height<105?28:33;clip:true
                Rectangle {anchors.fill:parent;color:Ui.base;radius:3}
                SignalPlot {kind:"mini";anchors.fill:parent;anchors.margins:2;visible:!bar.sourceLive}
                SignalPlot {kind:"tiny";anchors.fill:parent;anchors.margins:1;visible:bar.sourceLive}
                Rectangle {visible:!bar.sourceLive;anchors.verticalCenter:parent.verticalCenter;width:parent.width;height:1;color:Ui.alpha(Ui.accent,.38)}
                Rectangle {height:parent.height;width:parent.width*bar.progress;color:Ui.alpha(Ui.accent,.14)}
                Rectangle {visible:App.loopA>=0 && App.loopB>App.loopA && App.duration>0;x:App.loopA/Math.max(1e-9,App.duration)*parent.width;height:parent.height;width:(App.loopB-App.loopA)/Math.max(1e-9,App.duration)*parent.width;color:Ui.alpha(Ui.amber,.17);border.color:Ui.alpha(Ui.amber,.5)}
                Repeater {
                    model:App.markers
                    Rectangle {
                        required property var modelData
                        width:1; height:parent.height;color:Ui.amber;x:modelData.from/Math.max(1e-9,App.duration)*parent.width
                    }
                }
                Rectangle {x:parent.width*bar.progress;height:parent.height;width:2;color:Ui.accent;visible:!bar.sourceLive}
                Rectangle {x:scrubber.mouseX;visible:scrubber.containsMouse;width:1;height:parent.height;color:Ui.ink}
                MouseArea {
                    id:scrubber;anchors.fill:parent;enabled:!bar.sourceLive && App.duration>0;hoverEnabled:true
                    cursorShape:Qt.PointingHandCursor
                    acceptedButtons:Qt.LeftButton|Qt.RightButton
                    property real at:Ui.clamp(mouseX/width,0,1)*App.duration
                    onReleased:event=>{if(event.button===Qt.RightButton)Ui.shell.openDialog("position");else App.seek(at)}
                    Tip {x:Ui.clamp(scrubber.mouseX-45,0,scrubber.width-width);visible:scrubber.containsMouse && scrubber.enabled;text:Ui.time(scrubber.at,true);delay:120}
                }
            }
            RowLayout {
                Layout.fillWidth:true
                Txt {text:Ui.time(App.position,true);size:11;numeric:true;color:Ui.accent;MouseArea {anchors.fill:parent;onClicked:Ui.shell.openDialog("position")}}
                Item{Layout.fillWidth:true}
                Txt {text:App.compare.listening?"A/B   "+App.compare.branch:bar.sourceLive?"LIVE":Ui.format(App.current);color:Ui.dim;size:10;numeric:!bar.sourceLive;Layout.maximumWidth:scrub.width-145}
                Item {Layout.fillWidth:true}
                Txt {text:bar.sourceLive?"":Ui.time(App.duration,true);size:11;numeric:true;color:Ui.muted}
            }
        }
        Btn {text:"A–B";tip:Ui.t("区间循环","Loop range");active:App.looping;flat:!App.looping;enabled:App.duration>0;implicitWidth:43;onClicked:bar.loopMenu(this)}
        Btn {glyph:"bookmark-plus";flat:true;tip:Ui.t("添加标记","Add marker")+"  M";enabled:!bar.empty && !bar.sourceLive;visible:!bar.compact;onClicked:Ui.shell.openDialog("marker")}
        Btn {visible:!Ui.dsdActive;text:Ui.fmt(App.prefs.speed,2)+"×";active:App.prefs.speed!==1 || App.prefs.pitch!==0;flat:true;implicitWidth:51;tip:Ui.t("变速与变调","Speed and pitch");onClicked:Ui.shell.openDialog("speed")}
        Line {vertical:true;Layout.preferredHeight:28;color:Ui.rim}
        RowLayout {
            spacing:5
            Btn {flat:true;glyph:App.prefs.mute || !Ui.dsdActive && App.prefs.volume<=-80?"volume-x":"volume-2";iconSize:18;ink:App.prefs.mute?Ui.amber:Ui.text;tip:Ui.t("静音","Mute");onClicked:App.setting("mute",!App.prefs.mute)}
            Slide {id:volume;visible:!Ui.dsdActive;Layout.preferredWidth:bar.compact?76:99;from:-80;to:0;stepSize:.5;value:App.prefs.volume;tint:App.prefs.mute?Ui.dim:Ui.accent;onMoved:App.setting("volume",value)}
            Btn {visible:Ui.dsdActive;glyph:"shield-check";ink:Ui.amber;flat:true;text:Ui.dsdOutput+" · DAC";tip:Ui.t("请在 DAC 上调节音量","Adjust volume on the DAC");onClicked:Ui.shell.openSettings(7)}
            Txt {visible:!Ui.dsdActive;Layout.preferredWidth:58;text:(App.prefs.mute || App.prefs.volume<=-80?"−∞":Ui.db(App.prefs.volume))+" dB";size:11;numeric:true;color:Ui.text;horizontalAlignment:Text.AlignRight}
        }
    }
    Rectangle {
        anchors.bottom:parent.bottom;width:parent.width;height:25;color:Ui.base
        Line {width:parent.width;color:Ui.hair}
        RowLayout {
            anchors.fill:parent;anchors.leftMargin:15;anchors.rightMargin:13;spacing:9
            Rectangle {width:6;height:6;radius:3;color:App.status===1?Ui.green:App.status===2?Ui.amber:Ui.dim}
            Txt {text:bar.stateText;size:11;color:Ui.muted}
            Line {vertical:true;Layout.preferredHeight:11;color:Ui.rim}
            Txt {text:App.device.name||Ui.t("无输出设备","No output device");size:11;color:Ui.dim;Layout.maximumWidth:bar.width*.33}
            Txt {text:App.device.rate?Ui.rate(App.device.rate)+"  "+(App.device.bits||"")+" bit"+(App.device.float?" FP":""):"";size:10;numeric:true;color:Ui.muted}
            Btn {
                implicitHeight:19;flat:true;glyph:"sliders-vertical";iconSize:12;fontSize:10
                visible:!Ui.dsdActive;text:App.dsp.bypass?Ui.t("DSP 旁路","DSP bypass"):"DSP "+Ui.t("开启","on")
                ink:App.dsp.bypass?Ui.dim:Ui.accent;onClicked:App.changeDsp("bypass",!App.dsp.bypass)
                tip:Ui.t("整体旁路","Bypass DSP")+"  Ctrl+B"
            }
            Item {Layout.fillWidth:true}
            RowLayout {
                visible:!!App.job.active;spacing:5
                Txt {text:Ui.jobName(App.job.type)+(App.job.total?" "+App.job.number+"/"+App.job.total:"");size:11;color:Ui.accent}
                Rectangle {Layout.preferredWidth:78;Layout.preferredHeight:4;radius:2;color:Ui.rim;Rectangle{height:4;radius:2;width:parent.width*(App.job.progress||0)/100;color:Ui.accent}}
                Txt {text:(App.job.progress||0)+"%";numeric:true;size:10}
                Btn {visible:App.job.type!=="sweep";glyph:App.job.paused?"play":"pause";iconSize:12;implicitWidth:21;implicitHeight:19;flat:true;tip:Ui.t("暂停 / 继续任务","Pause / resume job");onClicked:App.pauseJob()}
                Btn {glyph:"x";iconSize:12;implicitWidth:21;implicitHeight:19;flat:true;tip:Ui.t("取消任务","Cancel job");onClicked:App.cancelJob()}
            }
            Txt {visible:App.library.importing;text:App.library.importPercent<0?Ui.t("正在扫描…","Scanning…"):Ui.t("写入媒体库 ","Indexing ")+App.library.importPercent+"%";color:Ui.amber;size:11}
            Btn {visible:App.library.importing;glyph:"x";implicitWidth:21;implicitHeight:19;flat:true;iconSize:13;onClicked:App.library.cancelScan()}
            Txt {visible:!Ui.dsdActive && !App.job.active && !App.library.importing;text:"FFT "+App.prefs.fft+"   ·   Δf "+Ui.fmt((App.meters.rate||App.current.rate||48000)/App.prefs.fft,2)+" Hz";size:10;numeric:true;color:Ui.dim}
            Line {vertical:true;Layout.preferredHeight:11;color:Ui.rim}
            Txt {text:App.device.bufferMs!==undefined?Ui.fmt(App.device.bufferMs,0)+" ms":App.prefs.buffer+" ms";size:10;numeric:true;color:Ui.muted}
            Txt {visible:!Ui.dsdActive;text:App.status===1?Ui.fmt(1000/(App.meters.refreshMs||1000/App.prefs.fps),0)+" fps":App.prefs.fps+" fps";size:10;numeric:true;color:Ui.dim}
        }
    }
}

import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import Auralis

Item {
    id:work
    readonly property var host:Window.window
    readonly property var cfg:App.dsp
    readonly property var order:cfg.order || Ui.moduleKeys
    readonly property var shapes:Ui.en?["Peak","High-pass","Low-pass","Band-pass","Notch","Low shelf","High shelf","All-pass"]:["峰值","高通","低通","带通","陷波","低架","高架","全通"]
    readonly property var matrixNames:Ui.en?["Stereo","Mono · Mid","Swap L/R","Left solo","Right solo","Side solo","Mute R","Mute L","Mid / Side"]:["立体声","单声道 · Mid","交换 L/R","独奏左声道","独奏右声道","独奏 Side","静音右声道","静音左声道","Mid / Side 编码"]
    readonly property bool narrow:width<785
    readonly property bool tight:width<660
    readonly property real rate:App.device.dsdMode?App.prefs.dsdPcmRate:(App.device.rate||App.current.rate||48000)
    readonly property real maxHz:Math.min(96000,.49*(work.rate))
    property string key:App.layouts["6"]?.module||"eq"
    property string presetName:""
    property bool automating:false
    property bool studying:false
    property bool profiling:false
    property int dragging:-1
    property int destination:-1
    readonly property int selected:order.indexOf(key)
    Component {id:vstComponent;EffectPane {}}
    function selectModule(name) {key=name;work.host.saveLayout({module:key})}
    function set(key,x) {App.changeDsp(key,x)}
    function snapshots(anchor) {
        const w=Ui.shell
        const options=[]
        for(const letter of ["A","B"]) {
            const saved=App.dspSnapshots.includes(letter)
            if(letter==="B")options.push({})
            options.push(w.act((saved?Ui.t("覆盖快照 ","Replace snapshot "):Ui.t("存为快照 ","Capture snapshot "))+letter,"camera",()=>App.preset("store",letter)))
            options.push(w.act(Ui.t("切换到快照 ","Recall snapshot ")+letter,"layers",()=>{App.preset("recall",letter);work.presetName=""},"",saved))
        }
        w.popup(anchor,options)
    }
    function moveTo(i,j) {
        if(i===j || i<0 || j<0 || i>=order.length || j>=order.length)return
        let a=Ui.copy(order)
        a.splice(j,0,a.splice(i,1)[0])
        set("order",a)
        chain.positionViewAtIndex(j,ListView.Contain)
    }
    function band(i,n) {
        let a=Ui.copy(cfg.gains);a[i]=Math.round(n*10)/10;set("gains",a)
    }
    function editPeak(i,k,n) {
        let a=Ui.copy(cfg.peaks)
        if(i>=0 && i<a.length) {
            if(k==="delete")a.splice(i,1)
            else a[i][k]=n
        } else if(i===-1 && a.length<16)a.push({on:true,hz:1000,q:1,db:0,shape:0})
        set("peaks",a)
    }
    function withGain(i){return i===0 || i===5 || i===6}
    function presetMenu(button){
        let actions=App.presets.map(name=>Ui.shell.act(name,"sliders-horizontal",()=>{App.preset("load",name);work.presetName=name}))
        if(App.presets.includes(work.presetName))actions.push({},Ui.shell.act(Ui.t("删除预设 ","Remove preset ")+work.presetName,"trash-2",()=>{App.preset("remove",work.presetName);work.presetName=""}))
        actions.push({},Ui.shell.act(Ui.t("载入 JSON…","Load JSON…"),"upload",()=>Ui.shell.pick("dsp")),Ui.shell.act(Ui.t("导出 JSON…","Export JSON…"),"download",()=>Ui.shell.saveAs("dsp","json")))
        Ui.shell.popup(button,actions)
    }
    Connections {target:work.host;function onSyncLayout(){work.key=App.layouts["6"]?.module||"eq"}}
    ColumnLayout {
        anchors.fill:parent;spacing:6
        Box {
            Layout.fillWidth:true;Layout.preferredHeight:49
            RowLayout {
                anchors.fill:parent;anchors.leftMargin:11;anchors.rightMargin:9;spacing:6
                Btn {
                    glyph:work.cfg.bypass?"power-off":"power";active:!work.cfg.bypass
                    text:work.cfg.bypass?Ui.t("整体旁路","Bypassed"):Ui.t("处理链开启","DSP active")
                    ink:work.cfg.bypass?Ui.amber:Ui.green
                    tip:Ui.t("切换整体旁路  ·  Ctrl+B","Toggle bypass  ·  Ctrl+B")
                    onClicked:work.set("bypass",!work.cfg.bypass)
                }
                Txt {text:Ui.t("已启用 ","Enabled ")+work.order.filter(k=>work.cfg[k]).length+" / "+work.order.length;visible:work.width>1030;size:11;color:Ui.muted;Layout.leftMargin:6}
                Item {Layout.fillWidth:true}
                Btn {glyph:"camera";text:work.tight?"":"A/B";tip:Ui.t("处理链快照 · 仅本次运行","DSP snapshots · current session");onClicked:work.snapshots(this)}
                Btn {glyph:"chart-spline";active:work.automating;text:work.width<945?"":Ui.t("自动化","Automation");tip:Ui.t("内置参数自动化","Built-in parameter automation");onClicked:{work.studying=false;work.profiling=false;work.automating=!work.automating}}
                Btn {glyph:"gauge";active:work.profiling;text:work.width<900?"":Ui.t("实时性能","Performance");tip:Ui.t("实时性能与缓冲统计","Live performance & buffers");onClicked:{work.automating=false;work.studying=false;work.profiling=!work.profiling}}
                Btn {glyph:"activity";active:work.studying;text:work.tight?"":Ui.t("节点分析","Nodes");tip:Ui.t("同步分析处理链的各级信号","Analyze synchronized DSP stages");onClicked:{work.automating=false;work.profiling=false;work.studying=!work.studying}}
                Btn {glyph:"layers";text:work.presetName||Ui.t("预设","Presets");Layout.maximumWidth:work.tight?84:135;onClicked:work.presetMenu(this)}
                Btn {glyph:"save";text:work.tight?"":Ui.t("另存预设","Save preset");tip:Ui.t("保存预设…","Save preset…");onClicked:Ui.shell.openDialog("preset")}
                Btn {glyph:"rotate-ccw";flat:true;tip:Ui.t("恢复默认处理链","Reset DSP");onClicked:{App.resetDsp();work.presetName=""}}
                Btn {glyph:"file-down";text:work.narrow?"":Ui.t("导出音频","Render");tip:Ui.t("导出音频","Render audio");onClicked:Ui.shell.openDialog("render")}
            }
        }
        Loader {active:work.automating;visible:active;Layout.fillWidth:true;Layout.fillHeight:true;sourceComponent:Component {EnvelopePane {initial:work.key}}}
        Loader {active:work.studying;visible:active;Layout.fillWidth:true;Layout.fillHeight:true;sourceComponent:Component {NodesPane {}}}
        Loader {active:work.profiling;visible:active;Layout.fillWidth:true;Layout.fillHeight:true;source:"PerformancePane.qml"}
        RowLayout {
            visible:!work.studying && !work.profiling && !work.automating
            Layout.fillWidth:true;Layout.fillHeight:true;spacing:6
            Box {
                id:rack
                Layout.preferredWidth:work.tight?156:work.narrow?174:208;Layout.fillHeight:true
                ColumnLayout {
                    anchors.fill:parent;anchors.margins:1;spacing:0
                    RowLayout {
                        Layout.fillWidth:true;Layout.leftMargin:12;Layout.rightMargin:6;Layout.preferredHeight:40;spacing:2
                        Txt {text:Ui.t("处理顺序","Signal flow");strong:true;color:Ui.ink;Layout.fillWidth:true}
                        Btn {glyph:"arrow-up";flat:true;iconSize:14;implicitWidth:24;enabled:work.selected>0;tip:Ui.t("上移","Move up");onClicked:work.moveTo(work.selected,work.selected-1)}
                        Btn {glyph:"arrow-down";flat:true;iconSize:14;implicitWidth:24;enabled:work.selected<work.order.length-1;tip:Ui.t("下移","Move down");onClicked:work.moveTo(work.selected,work.selected+1)}
                    }
                    Line {Layout.fillWidth:true}
                    ListView {
                        id:chain;Layout.fillWidth:true;Layout.fillHeight:true;clip:true
                        model:work.order.length;currentIndex:work.selected
                        readonly property int cell:Ui.clamp(Math.floor(height/Math.max(1,count)),33,44)
                        boundsBehavior:Flickable.StopAtBounds
                        ScrollBar.vertical: ScrollBar {width:5}
                        Timer {
                            interval:75;repeat:true;running:work.dragging>=0
                            onTriggered:{
                                if(work.destination>=0 && work.destination!==work.dragging)
                                    chain.positionViewAtIndex(work.destination,ListView.Contain)
                            }
                        }
                        delegate:Rectangle {
                            id:row
                            required property int index
                            readonly property string code:work.order[index]||""
                            readonly property bool chosen:work.key===code
                            width:ListView.view.width;height:chain.cell
                            color:chosen?Ui.tint:rowHover.hovered?Ui.hover:"transparent"
                            opacity:work.dragging===index ? .6 : 1
                            HoverHandler {id:rowHover}
                            MouseArea {anchors.fill:parent;onClicked:work.selectModule(row.code)}
                            Rectangle {width:3;height:parent.height;color:row.chosen?Ui.accent:"transparent"}
                            RowLayout {
                                anchors.fill:parent;anchors.leftMargin:5;anchors.rightMargin:9;spacing:4
                                Item {
                                    Layout.preferredWidth:19;Layout.fillHeight:true
                                    Icon {name:"grip-vertical";anchors.centerIn:parent;side:14;ink:drag.containsMouse?Ui.ink:Ui.dim}
                                    MouseArea {
                                        id:drag;anchors.fill:parent;hoverEnabled:true;preventStealing:true
                                        Tip {visible:drag.containsMouse && !drag.pressed;text:Ui.t("拖动调整顺序","Drag to reorder")}
                                        cursorShape:pressed?Qt.ClosedHandCursor:Qt.OpenHandCursor
                                        onPressed:{work.selectModule(row.code);work.dragging=row.index;work.destination=row.index}
                                        onPositionChanged:if(pressed)work.destination=Ui.clamp(Math.floor(mapToItem(chain.contentItem,mouseX,mouseY).y/chain.cell),0,chain.count-1)
                                        onReleased:{let i=work.dragging,j=work.destination;work.dragging=-1;work.destination=-1;work.moveTo(i,j)}
                                        onCanceled:{work.dragging=-1;work.destination=-1}
                                    }
                                }
                                Txt {visible:!work.narrow;text:("0"+(row.index+1)).slice(-2);color:Ui.dim;numeric:true;size:10;Layout.rightMargin:4}
                                Txt {
                                    text:Ui.moduleName(row.code);Layout.fillWidth:true;size:work.narrow?11:12;strong:row.chosen
                                    color:row.chosen?Ui.accent:work.cfg[row.code]?Ui.ink:Ui.muted
                                    Tip {visible:rowHover.hovered && parent.truncated;text:parent.text}
                                }
                                Toggle {small:true;checked:!!work.cfg[row.code];tip:Ui.moduleName(row.code);onToggled:work.set(row.code,checked)}
                            }
                            Rectangle {height:2;width:parent.width;y:work.dragging<row.index?parent.height-2:0;color:Ui.accent;visible:work.destination===row.index && work.dragging!==row.index}
                        }
                    }
                }
            }
            ColumnLayout {
                Layout.fillWidth:true;Layout.fillHeight:true;spacing:6
                Box {
                    id:response;Layout.fillWidth:true;Layout.preferredHeight:Ui.clamp(Math.round(work.height*.36),145,370)
                    ColumnLayout {
                        anchors.fill:parent;anchors.margins:1;spacing:0
                        RowLayout {
                            Layout.fillWidth:true;Layout.leftMargin:12;Layout.rightMargin:6;Layout.preferredHeight:36;spacing:7
                            Icon {name:"chart-spline";side:15;ink:Ui.accent}
                            Txt {text:Ui.t("滤波响应预览","Filter response");strong:true;color:Ui.ink;Layout.fillWidth:true}
                            Txt {visible:!work.tight;text:Ui.rate(work.rate);color:Ui.muted;numeric:true;size:11}
                            Btn {glyph:"camera";tip:Ui.t("保存曲线","Save plot");flat:true;iconSize:14;implicitWidth:26;onClicked:Ui.shell.snapshot(response)}
                        }
                        Line {Layout.fillWidth:true}
                        Chart {kind:"eq";Layout.fillWidth:true;Layout.fillHeight:true}
                    }
                }
                Box {
                    id:editor;Layout.fillWidth:true;Layout.fillHeight:true
                    ColumnLayout {
                        anchors.fill:parent;anchors.margins:1;spacing:0
                        RowLayout {
                            Layout.fillWidth:true;Layout.leftMargin:12;Layout.rightMargin:11;Layout.preferredHeight:42;spacing:8
                            Txt {text:Ui.moduleName(work.key);strong:true;size:14;color:Ui.ink;Layout.fillWidth:true}
                            Txt {visible:!work.tight;text:work.cfg[work.key]?Ui.t("启用","Enabled"):Ui.t("旁路","Bypassed");size:11;color:Ui.muted}
                            Toggle {checked:!!work.cfg[work.key];tip:Ui.moduleName(work.key);onToggled:work.set(work.key,checked)}
                        }
                        Line {Layout.fillWidth:true}
                        Loader {
                            Layout.fillWidth:true;Layout.fillHeight:true;Layout.preferredHeight:1;Layout.preferredWidth:1
                            sourceComponent:work.key==="eq"?graphic:work.key==="peq"?parametric:work.key==="vst"?vstComponent:other
                        }
                    }
                }
            }
        }
    }
    Component {
        id:graphic
        ColumnLayout {
            spacing:7
            RowLayout {
                Layout.fillWidth:true;Layout.leftMargin:11;Layout.rightMargin:10;Layout.topMargin:7;spacing:5
                Repeater {
                    model:[10,15,31]
                    Btn {required property int modelData;text:modelData+Ui.t(" 段"," bands");fontSize:11;active:work.cfg.bands===modelData;implicitHeight:26;onClicked:if(!active)work.set("bands",modelData)}
                }
                Item {Layout.fillWidth:true}
                Btn {glyph:"rotate-ccw";text:work.narrow?"":Ui.t("归零","Flat");flat:true;tip:Ui.t("重置所有频段","Reset bands");onClicked:work.set("gains",Array(work.cfg.bands).fill(0))}
            }
            Flickable {
                id:faders;Layout.fillWidth:true;Layout.fillHeight:true;Layout.leftMargin:6;Layout.rightMargin:6;Layout.bottomMargin:6
                clip:true;boundsBehavior:Flickable.StopAtBounds
                readonly property var hz:App.frequencies(work.cfg.bands)
                readonly property real cellWidth:Math.max(38,(width-2)/hz.length)
                contentWidth:cellWidth*hz.length;contentHeight:Math.max(123,height)
                ScrollBar.horizontal:ScrollBar {height:6}
                ScrollBar.vertical:ScrollBar {width:5}
                Row {
                    height:faders.contentHeight-9
                    Repeater {
                        model:faders.hz.length
                        ColumnLayout {
                            id:bandColumn
                            required property int index
                            readonly property real hz:faders.hz[index]||0
                            readonly property real decibels:work.cfg.gains[index]||0
                            width:faders.cellWidth;height:parent.height;spacing:1
                            opacity:hz>=work.maxHz?.4:1
                            Txt {
                                Layout.fillWidth:true;Layout.preferredHeight:20;horizontalAlignment:Text.AlignHCenter;size:10;numeric:true
                                text:Ui.fmt(bandColumn.decibels,1);color:bandColumn.decibels>0?Ui.amber:bandColumn.decibels<0?Ui.accent:Ui.muted
                            }
                            Item {
                                Layout.fillHeight:true;Layout.fillWidth:true
                                Repeater {model:7;Rectangle {required property int index;width:parent.width-4;x:2;height:1;y:Math.round(8+index*(parent.height-16)/6);color:index===3?Ui.dim:Ui.hair}}
                                Slide {
                                    orientation:Qt.Vertical;from:-18;to:18;stepSize:.1;zero:0;anchors.centerIn:parent;height:parent.height
                                    value:bandColumn.decibels;onMoved:work.band(bandColumn.index,value);enabled:bandColumn.hz<work.maxHz
                                    Tip {visible:parent.hovered || parent.pressed;text:Ui.freq(bandColumn.hz)+"   "+Ui.fmt(bandColumn.decibels,1)+" dB"}
                                }
                            }
                            Btn {
                                Layout.alignment:Qt.AlignHCenter;implicitWidth:Math.min(55,bandColumn.width);implicitHeight:23;flat:true; fontSize:10
                                text:bandColumn.hz>=1000?Number((bandColumn.hz/1000).toFixed(2))+"k":bandColumn.hz.toString()
                                tip:Ui.t("点击归零","Reset to zero");onClicked:work.band(bandColumn.index,0)
                            }
                        }
                    }
                }
            }
        }
    }
    Component {
        id:parametric
        ScrollColumn {
            id:peq;inset:10;spacing:5
            readonly property bool wrap:width<490
            Repeater {
                model:work.cfg.peaks.length
                Rectangle {
                    id:part
                    required property int index
                    readonly property var p:work.cfg.peaks[index]||{}
                    Layout.fillWidth:true;Layout.preferredHeight:peq.wrap?77:43
                    color:Ui.base;radius:4
                    GridLayout {
                        anchors.fill:parent;anchors.margins:6;columns:peq.wrap?1:2;columnSpacing:6;rowSpacing:4
                        RowLayout {
                            Layout.fillWidth:true;spacing:5
                            Txt {text:""+(part.index+1);size:10;color:Ui.dim;numeric:true;Layout.preferredWidth:16;horizontalAlignment:Text.AlignHCenter}
                            Toggle {small:true;checked:!!part.p.on;onToggled:work.editPeak(part.index,"on",checked)}
                            Choice {Layout.fillWidth:true;Layout.preferredWidth:88;Layout.minimumWidth:68;model:work.shapes;selectedIndex:part.p.shape||0;fontSize:11;dropWidth:130;onActivated:i=>work.editPeak(part.index,"shape",i)}
                            Btn {visible:peq.wrap;glyph:"x";flat:true;iconSize:14;tip:Ui.t("删除频段","Remove band");onClicked:work.editPeak(part.index,"delete",0)}
                        }
                        RowLayout {
                            Layout.fillWidth:true;spacing:4
                            Num {Layout.fillWidth:true;Layout.preferredWidth:96;value:part.p.hz||0;minimum:5;maximum:work.maxHz;decimals:1;step:10;suffix:"Hz";onEdited:n=>work.editPeak(part.index,"hz",n)}
                            Num {Layout.fillWidth:true;Layout.preferredWidth:80;enabled:work.withGain(part.p.shape);value:part.p.db||0;minimum:-24;maximum:24;step:.1;suffix:"dB";onEdited:n=>work.editPeak(part.index,"db",n)}
                            Num {Layout.fillWidth:true;Layout.preferredWidth:75;value:part.p.q||1;minimum:.1;maximum:30;decimals:2;step:.05;suffix:"Q";onEdited:n=>work.editPeak(part.index,"q",n)}
                            Btn {visible:!peq.wrap;glyph:"x";flat:true;iconSize:13;implicitWidth:23;tip:Ui.t("删除频段","Remove band");onClicked:work.editPeak(part.index,"delete",0)}
                        }
                    }
                }
            }
            Btn {glyph:"plus";Layout.fillWidth:true;enabled:work.cfg.peaks.length<16;text:Ui.t("添加频段","Add band")+"   "+work.cfg.peaks.length+" / 16";onClicked:work.editPeak(-1,"",0)}
        }
    }
    component Param: RowLayout {
        id:pr
        property string propertyKey
        property string label
        property string suffix:"dB"
        property real lo:-36
        property real hi:24
        property int digits:1
        property real step:.1
        property bool logarithmic:false
        property real v:work.cfg[propertyKey]||0
        Layout.fillWidth:true;spacing:8
        Txt {Layout.preferredWidth:work.narrow?78:112;text:pr.label+(work.cfg.envelopes?.[pr.propertyKey]?.length?"  •":"");color:work.cfg.envelopes?.[pr.propertyKey]?.length?Ui.accent:Ui.text;size:12}
        Slide {
            Layout.fillWidth:true;Layout.preferredWidth:90
            from:pr.logarithmic?Math.log(pr.lo):pr.lo;to:pr.logarithmic?Math.log(pr.hi):pr.hi
            zero:from<0 && to>0?0:from;value:pr.logarithmic?Math.log(Math.max(pr.lo,pr.v)):pr.v
            stepSize:pr.logarithmic?0:pr.step
            onMoved:work.set(pr.propertyKey,Number((pr.logarithmic?Math.exp(value):value).toFixed(pr.digits)))
        }
        Num {
            Layout.preferredWidth:pr.hi>10000?105:89;decimals:pr.digits;suffix:pr.suffix
            minimum:pr.lo;maximum:pr.hi;value:pr.v;step:pr.step;onEdited:n=>work.set(pr.propertyKey,n)
        }
    }
    Component {
        id:other
        ScrollColumn {
            inset:15;spacing:13
            Btn {
                visible:App.envelopeParams.some(p=>p.module===work.key && !!work.cfg.envelopes?.[p.key]?.length)
                Layout.fillWidth:true;glyph:"chart-spline";active:true
                text:Ui.t("带圆点的参数由时间曲线控制 · 编辑","Dotted values follow automation · Edit")
                onClicked:work.automating=true
            }
            Param {visible:work.key==="gain";label:Ui.t("前级增益","Gain");propertyKey:"preamp"}
            FormLine {
                visible:work.key==="filter";label:Ui.t("滤波器类型","Filter type")
                Choice {model:work.shapes;selectedIndex:work.cfg.filterType;Layout.preferredWidth:155;onActivated:i=>work.set("filterType",i)}
            }
            Param {visible:work.key==="filter";label:Ui.t("频率","Frequency");propertyKey:"frequency";lo:5;hi:work.maxHz;suffix:"Hz";logarithmic:true;step:1}
            Param {visible:work.key==="filter";label:Ui.t("品质因数","Q factor");propertyKey:"q";lo:.1;hi:30;digits:3;step:.01;suffix:"Q";logarithmic:true}
            Param {visible:work.key==="filter" && work.withGain(work.cfg.filterType);label:Ui.t("增益","Gain");propertyKey:"filterDb";lo:-24;hi:24}
            FormLine {
                visible:work.key==="fir";label:Ui.t("滤波器类型","Filter type")
                Choice {model:[Ui.t("低通","Low-pass"),Ui.t("高通","High-pass")];selectedIndex:work.cfg.firHigh?1:0;onActivated:i=>work.set("firHigh",i===1)}
            }
            Param {visible:work.key==="fir";label:Ui.t("截止频率","Cutoff");propertyKey:"firHz";lo:5;hi:work.maxHz;suffix:"Hz";logarithmic:true;step:1}
            RowLayout {
                visible:work.key==="ir";Layout.fillWidth:true
                Field {Layout.fillWidth:true;readOnly:true;text:work.cfg.impulse;placeholderText:Ui.t("选择脉冲响应文件…","Select impulse response…");fontSize:11;onTextChanged:cursorPosition=text.length}
                Btn {glyph:"folder-open";text:Ui.t("载入 IR","Load IR");onClicked:Ui.shell.pick("ir")}
            }
            Param {visible:work.key==="ir";label:Ui.t("湿声比例","Wet mix");propertyKey:"mix";lo:0;hi:100;suffix:"%";step:1;digits:0}
            Param {visible:work.key==="gate";label:Ui.t("噪声门限","Gate");propertyKey:"gateDb";lo:-100;hi:-5}
            Param {visible:work.key==="compress";label:Ui.t("压缩门限","Threshold");propertyKey:"threshold";lo:-80;hi:0}
            Param {visible:work.key==="compress";label:Ui.t("压缩比","Ratio");propertyKey:"ratio";lo:1;hi:40;suffix:"∶1"}
            Param {visible:work.key==="expand";label:Ui.t("扩展门限","Threshold");propertyKey:"expandDb";lo:-90;hi:-1}
            Param {visible:work.key==="expand";label:Ui.t("扩展比","Ratio");propertyKey:"expandRatio";lo:1;hi:8;suffix:"∶1"}
            Param {visible:["expand","compress"].includes(work.key);label:Ui.t("启动时间","Attack");propertyKey:"attack";lo:.1;hi:500;logarithmic:true;suffix:"ms"}
            Param {visible:["expand","compress","gate"].includes(work.key);label:Ui.t("释放时间","Release");propertyKey:"release";lo:2;hi:3000;logarithmic:true;digits:0;step:1;suffix:"ms"}
            Param {visible:work.key==="compress";label:Ui.t("增益补偿","Makeup");propertyKey:"makeup";lo:-12;hi:24}
            FormLine {
                visible:work.key==="stereo";label:Ui.t("声道路由","Channel routing")
                Choice {model:work.matrixNames;selectedIndex:work.cfg.matrix;Layout.preferredWidth:171;onActivated:i=>work.set("matrix",i)}
            }
            Param {visible:work.key==="stereo";label:Ui.t("左右平衡","Balance");propertyKey:"balance";lo:-100;hi:100;suffix:"%";step:1;digits:0}
            Param {visible:work.key==="stereo";label:Ui.t("立体声宽度","Width");propertyKey:"width";lo:0;hi:250;suffix:"%";step:1;digits:0}
            Param {visible:work.key==="cross";label:Ui.t("交叉馈送","Crossfeed");propertyKey:"feed";lo:0;hi:60;suffix:"%"}
            Param {visible:work.key==="cross";label:Ui.t("低通频率","Low-pass");propertyKey:"feedHz";lo:30;hi:10000;logarithmic:true;step:1;digits:0;suffix:"Hz"}
            Param {visible:work.key==="delay";label:Ui.t("左声道","Left");propertyKey:"leftMs";lo:0;hi:500;digits:3;step:.01;suffix:"ms"}
            Param {visible:work.key==="delay";label:Ui.t("右声道","Right");propertyKey:"rightMs";lo:0;hi:500;digits:3;step:.01;suffix:"ms"}
            FormLine {visible:work.key==="polarity";label:Ui.t("左声道极性反转","Invert left polarity");Toggle {checked:work.cfg.flipL;onToggled:work.set("flipL",checked)}}
            FormLine {visible:work.key==="polarity";label:Ui.t("右声道极性反转","Invert right polarity");Toggle {checked:work.cfg.flipR;onToggled:work.set("flipR",checked)}}
            Param {visible:work.key==="limit";label:Ui.t("峰值上限","Ceiling");propertyKey:"ceiling";lo:-30;hi:0;suffix:"dBFS"}
            Param {visible:work.key==="limit";label:Ui.t("释放时间","Release");propertyKey:"limRelease";lo:2;hi:2000;logarithmic:true;digits:0;step:1;suffix:"ms"}
            Txt {
                visible:text.length>0;Layout.fillWidth:true;size:11;wrapMode:Text.Wrap;color:work.key==="limit"?Ui.amber:Ui.muted;lineHeight:1.35
                text:({
                    "dc":Ui.t("10 Hz 二阶高通，Q = 0.707","10 Hz second-order high-pass, Q = 0.707"),
                    "fir":Ui.t("255 抽头 Blackman 窗，群延迟 127 帧。","255-tap Blackman window with 127 frames of group delay."),
                    "ir":Ui.t("按输出采样率读取文件的前 65,536 帧，分块卷积。高能量 IR 会按声道衰减。","Uses the first 65,536 resampled frames with partitioned convolution. High-energy IRs are attenuated per channel."),
                    "gate":Ui.t("启动时间为 1 ms，释放时间与压缩器和扩展器共享。","Fixed 1 ms attack. Release is shared with the compressor and expander."),
                    "compress":Ui.t("双声道联动峰值检测。启动、释放时间也用于扩展器。","Linked peak detector. Attack and release are shared with the expander."),
                    "expand":Ui.t("向下扩展。启动、释放时间与压缩器共享。","Downward expansion. Attack and release are shared with the compressor."),
                    "stereo":Ui.t("Mid = (L + R) / 2，Side = (L − R) / 2。平衡参数衰减对侧的信号。","Mid = (L + R) / 2, Side = (L − R) / 2. Balance attenuates the opposite channel."),
                    "delay":Ui.t("精度为一个输出采样帧。","Resolution is one output sample frame."),
                    "limit":Ui.t("采样峰值限制，不能保证重建真峰值低于上限。","Limits sample peaks. Reconstructed true peaks may exceed the ceiling.")
                })[work.key]||""
            }
        }
    }
}

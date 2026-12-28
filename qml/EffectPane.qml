import QtQuick
import QtQuick.Layouts
import QtQuick.Controls
import QtQuick.Dialogs
import Auralis

Item {
    id:panel
    readonly property var chain:App.dsp.effects||[]
    property int index:0
    property int expected:-1
    readonly property var current:chain[index]||{}
    readonly property var meta:current.meta||{}
    readonly property var parameters:meta.controls||[]
    readonly property var values:App.dsp.vstParams?.[current.key]||{}
    readonly property var lanes:App.dsp.automation?.[current.key]||{}
    readonly property bool loaded:!!meta.path && App.trustedEffect(meta.path)
    readonly property bool tight:width<578
    readonly property int delay:chain.reduce((sum,x)=>sum+(x.on?x.meta.latency:0),0)
    readonly property var runtime:App.status && current.key?(App.device.effectStatus?.[current.key]||({})):({})
    onChainChanged:{
        if(expected>=0 && chain.length>expected){index=expected;expected=-1}
        else if(index>=chain.length)index=Math.max(0,chain.length-1)
    }
    function adjust(p,x) {
        x=Ui.clamp(x,0,1)
        App.pluginValue(index,p.id,p.steps>0?Math.round(x*p.steps)/p.steps:x)
    }
    function move(to) {App.effect("move",index,{to:to});index=to}
    function insert(url) {
        if(chain.length>=8)return
        expected=chain.length
        App.pickEffect(url)
    }
    function browse() {catalog.open()}
    function options(anchor) {
        const w=Ui.shell,n=index
        w.popup(anchor,[
            w.act(Ui.t("重新载入","Reload"),"refresh-cw",()=>App.effect("reload",n,{})),
            w.act(Ui.t("保存插件状态","Capture plugin state"),"save",()=>App.effect("save",n,{}),"",loaded),
            w.act(Ui.t("清除插件状态","Clear saved state"),"rotate-ccw",()=>App.effect("clearState",n,{}),"",!!current.state),
            w.act(Ui.t("重置参数","Reset parameters"),"sliders-horizontal",()=>App.pluginValue(n,"",0),"",loaded),
            {},w.act(Ui.t("移除插件","Remove plugin"),"trash-2",()=>App.effect("remove",n,{}))])
    }
    FileDialog {
        id:effectFile;title:Ui.t("选择受信任的效果器","Choose a trusted effect")
        nameFilters:["VST3 / CLAP (*.vst3 *.clap)","VST3 (*.vst3)","CLAP (*.clap)"]
        onAccepted:panel.insert(selectedFile.toString())
    }
    FolderDialog {
        id:effectFolder;title:Ui.t("选择 .vst3 插件包","Choose a .vst3 bundle")
        onAccepted:panel.insert(selectedFolder.toString())
    }
    FolderDialog {
        id:scan;title:Ui.t("选择受信任的插件目录","Select a trusted plugin folder")
        onAccepted:App.scanEffects(selectedFolder.toString())
    }
    Sheet {
        id:catalog;heading:Ui.t("扫描本地插件","Scan local plugins");glyph:"scan-search"
        width:680;height:495
        ColumnLayout {
            anchors.fill:parent;anchors.margins:17;spacing:10
            RowLayout {
                Layout.fillWidth:true
                Btn {glyph:"folder-open";text:Ui.t("选择目录并扫描","Choose folder and scan");enabled:!App.vstLoading;onClicked:scan.open()}
                Btn {glyph:"square";visible:App.vstLoading;onClicked:App.pickEffect("");text:Ui.t("停止","Cancel")}
                Item {Layout.fillWidth:true}
                Txt {text:App.vstLoading?Ui.t("扫描中…","Scanning…"):String(App.plugins.length)+"   VST3 / CLAP";color:Ui.muted}
            }
            Txt {Layout.fillWidth:true;color:Ui.amber;wrapMode:Text.Wrap;elide:Text.ElideNone;text:Ui.t("只扫描受信任的目录。扫描会运行其中的插件，权限与当前用户相同。","Scan only trusted folders. Scanning runs modules with your user permissions.")}
            ListView {
                id:found;Layout.fillWidth:true;Layout.fillHeight:true;clip:true;spacing:3;model:App.plugins
                ScrollBar.vertical:ScrollBar {width:5}
                delegate:Rectangle {
                    id:entry
                    required property var modelData
                    width:found.width-7;height:55;radius:4;color:Ui.base
                    RowLayout {
                        anchors.fill:parent;anchors.margins:7;spacing:9
                        Icon {name:entry.modelData.error?"circle-alert":"plug";ink:entry.modelData.error?Ui.amber:Ui.accent}
                        ColumnLayout {
                            Layout.fillWidth:true;spacing:2
                            Txt {text:entry.modelData.name+"   ·   "+entry.modelData.format;Layout.fillWidth:true;strong:true;color:Ui.ink}
                            Txt {text:entry.modelData.error || entry.modelData.path;Layout.fillWidth:true;elide:Text.ElideMiddle;color:entry.modelData.error?Ui.amber:Ui.muted;size:11}
                        }
                        Btn {text:Ui.t("添加","Add");glyph:"plus";enabled:!entry.modelData.error && panel.chain.length<8;onClicked:{catalog.close();panel.insert(entry.modelData.path)}}
                    }
                }
            }
        }
    }
    Sheet {
        id:automation;glyph:"chart-spline"
        property var param:({})
        property var points:[]
        property real at:0
        property real val:0
        property string slotId:""
        heading:Ui.t("参数自动化","Automation")+"    ·    "+(param.name||"")
        width:625;height:478
        function show(p) {
            param=p;slotId=panel.current.key
            points=Ui.copy(panel.lanes[p.id]||[])
            at=App.position;val=panel.values[p.id]??p.initial
            open()
        }
        function add() {
            let a=points.filter(p=>Math.abs(p.time-at)>.0005)
            let v=param.steps>0?Math.round(val*param.steps)/param.steps:val
            a.push({time:at,value:v})
            points=a.sort((x,y)=>x.time-y.time)
        }
        ColumnLayout {
            anchors.fill:parent;anchors.margins:16;spacing:11
            RowLayout {
                Layout.fillWidth:true
                Txt {text:Ui.t("曲目时间","Track time")}
                Num {Layout.preferredWidth:116;minimum:0;maximum:86400;decimals:3;value:automation.at;suffix:"s";onEdited:n=>automation.at=n}
                Btn {glyph:"crosshair";tip:Ui.t("使用播放位置","Use playhead");onClicked:automation.at=App.position}
                Item {Layout.fillWidth:true}
                Txt {text:Ui.t("参数值","Value")}
                Num {Layout.preferredWidth:90;minimum:0;maximum:100;decimals:2;value:automation.val*100;suffix:"%";onEdited:n=>automation.val=n/100}
                Btn {primary:true;glyph:"plus";enabled:automation.points.length<256;text:Ui.t("写入点","Set point");onClicked:automation.add()}
            }
            ListView {
                id:pointsView;Layout.fillWidth:true;Layout.fillHeight:true;clip:true;model:automation.points;spacing:3
                ScrollBar.vertical:ScrollBar {width:5}
                delegate:Rectangle {
                    id:pt
                    required property var modelData;required property int index
                    width:pointsView.width-8;height:40;radius:3;color:Ui.base
                    RowLayout {
                        anchors.fill:parent;anchors.leftMargin:12;anchors.rightMargin:6;spacing:13
                        Txt {text:Ui.time(pt.modelData.time,true);numeric:true;Layout.preferredWidth:106}
                        Rectangle {Layout.fillWidth:true;height:4;radius:2;color:Ui.ctrl;Rectangle {width:parent.width*pt.modelData.value;height:4;radius:2;color:Ui.accent}}
                        Txt {text:Ui.fmt(pt.modelData.value*100,2)+"%";numeric:true;Layout.preferredWidth:65;horizontalAlignment:Text.AlignRight}
                        Btn {flat:true;glyph:"pencil";onClicked:{automation.at=pt.modelData.time;automation.val=pt.modelData.value}}
                        Btn {flat:true;glyph:"x";onClicked:automation.points=automation.points.filter((_,i)=>i!==pt.index)}
                    }
                }
                Txt {visible:!pointsView.count;anchors.centerIn:parent;color:Ui.muted;text:Ui.t("添加两个时间点可生成线性过渡","Add two points to create a linear ramp")}
            }
            RowLayout {
                Layout.fillWidth:true
                Btn {flat:true;glyph:"trash-2";text:Ui.t("清空","Clear");onClicked:automation.points=[]}
                Txt {text:Ui.t("线性插值","Linear interpolation")+"    ·    "+automation.points.length+" / 256";Layout.fillWidth:true;color:Ui.muted}
                Btn {text:Ui.t("取消","Cancel");onClicked:automation.close()}
                Btn {primary:true;implicitWidth:88;text:Ui.t("应用","Apply");enabled:panel.current.key===automation.slotId;onClicked:{App.effect("curve",panel.index,{id:automation.param.id,points:automation.points});automation.close()}}
            }
        }
    }
    ColumnLayout {
        anchors.fill:parent;anchors.margins:10;spacing:6
        RowLayout {
            Layout.fillWidth:true;spacing:5
            Btn {glyph:"plus";text:Ui.t("插件","Plugin");enabled:panel.chain.length<8 && !App.vstLoading;onClicked:effectFile.open()}
            Btn {glyph:"folder-open";text:panel.tight?"":Ui.t("插件包","Bundle");tip:Ui.t("选择 .vst3 文件夹","Choose a .vst3 folder");enabled:panel.chain.length<8 && !App.vstLoading;onClicked:effectFolder.open()}
            Btn {glyph:"scan-search";text:panel.tight?"":Ui.t("扫描","Scan");tip:Ui.t("扫描插件目录","Scan plugin folder");onClicked:panel.browse()}
            Item {Layout.fillWidth:true}
            Txt {color:Ui.muted;size:11;text:App.vstLoading?Ui.t("载入中…","Opening…"):panel.chain.length+" / 8"}
            Txt {visible:panel.chain.length>0;numeric:true;color:Ui.accent;size:11;text:"PDC    "+(App.status && App.device.pluginLatency!==undefined?App.device.pluginLatency:panel.delay)+" smp"}
        }
        Line {Layout.fillWidth:true}
        RowLayout {
            visible:panel.chain.length>0;Layout.fillWidth:true;spacing:5
            Choice {
                Layout.fillWidth:true;dropWidth:Math.max(270,width)
                model:panel.chain.map((x,i)=>(i+1)+"    "+x.meta.name+(x.on?"":Ui.t("    [旁路]","    [Off]")))
                selectedIndex:panel.index
                onActivated:i=>panel.index=i
            }
            Btn {glyph:"arrow-up";flat:true;enabled:panel.index>0;tip:Ui.t("前移","Move earlier");onClicked:panel.move(panel.index-1)}
            Btn {glyph:"arrow-down";flat:true;enabled:panel.index+1<panel.chain.length;tip:Ui.t("后移","Move later");onClicked:panel.move(panel.index+1)}
            Toggle {checked:!!panel.current.on;enabled:panel.loaded && !App.vstLoading;tip:Ui.t("启用当前插件","Enable plugin");onToggled:App.effect(checked?"enable":"disable",panel.index,{})}
            Btn {glyph:"ellipsis";flat:true;tip:Ui.t("状态与参数","State and parameters");onClicked:panel.options(this)}
        }
        RowLayout {
            Layout.fillWidth:true;visible:!!panel.meta.name
            Txt {
                Layout.fillWidth:true;size:11;color:panel.current.error?Ui.amber:Ui.muted
                text:panel.current.error || (panel.runtime.recovering?Ui.t("保持延迟旁路，正在恢复…","Restoring with delay-matched bypass…"):
                    [panel.meta.format,panel.meta.vendor,(panel.meta.channels||2)+" ch",(panel.runtime.latency??panel.meta.latency??0)+" smp",
                     panel.runtime.recoveries?Ui.t("已恢复 ","Restored × ")+panel.runtime.recoveries:"",panel.current.state?Ui.t("状态已保存","State saved"):""].filter(Boolean).join("   ·   "))
                HoverHandler {id:hv}
                Tip {visible:hv.hovered;text:panel.meta.path||""}
            }
            Btn {visible:!panel.loaded||!!panel.current.error;text:Ui.t("重新载入","Reload");glyph:"refresh-cw";onClicked:App.effect("reload",panel.index,{})}
        }
        Txt {
            visible:!panel.loaded && !App.vstLoading;Layout.fillWidth:true;wrapMode:Text.Wrap;elide:Text.ElideNone;color:panel.meta.name?Ui.amber:Ui.muted;size:12
            text:panel.meta.name?Ui.t("确认插件来自受信任的路径后重新载入","Reload only if you trust the plugin path")+"    "+(panel.meta.path||""):
                Ui.t("仅添加受信任的 64 位 VST3 或 CLAP 插件。独立进程具有当前用户的权限。","Add trusted x64 VST3 or CLAP plugins only. Their processes run with your user permissions.")
        }
        ListView {
            id:params;Layout.fillWidth:true;Layout.fillHeight:true;clip:true
            reuseItems:true;boundsBehavior:Flickable.StopAtBounds;model:panel.loaded?panel.parameters.length:0
            ScrollBar.vertical:ScrollBar {width:5}
            delegate:RowLayout {
                id:control
                required property int index
                readonly property var info:panel.parameters[index]||({})
                readonly property real normalized:panel.values[info.id]??info.initial??0
                readonly property bool automated:!!panel.lanes[info.id]?.length
                width:params.width-8;height:36;spacing:5
                Txt {
                    Layout.preferredWidth:Math.min(165,control.width*.29);text:control.info.name||("ID "+control.info.id);size:12
                    HoverHandler {id:desc}
                    Tip {visible:desc.hovered;text:parent.text}
                }
                Slide {
                    Layout.fillWidth:true;from:0;to:1;stepSize:control.info.steps>0?1/control.info.steps:.0001
                    enabled:!control.automated;value:control.normalized;onMoved:panel.adjust(control.info,value)
                }
                Num {
                    Layout.preferredWidth:77;minimum:0;maximum:100;decimals:2;suffix:"%"
                    enabled:!control.automated;value:control.normalized*100;onEdited:n=>panel.adjust(control.info,n/100)
                }
                Btn {glyph:"chart-spline";iconSize:15;implicitWidth:27;flat:true;active:control.automated;tip:Ui.t("参数自动化","Parameter automation");onClicked:automation.show(control.info)}
                Btn {glyph:"rotate-ccw";iconSize:13;implicitWidth:26;flat:true;enabled:!control.automated;tip:Ui.t("恢复初值","Reset");onClicked:panel.adjust(control.info,control.info.initial)}
            }
            Txt {visible:panel.loaded&&!params.count;text:Ui.t("插件未公开可调参数","No editable parameters exposed");anchors.centerIn:parent;color:Ui.muted}
        }
    }
}

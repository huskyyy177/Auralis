import QtQuick
import QtQuick.Controls
import QtQuick.Dialogs
import QtQuick.Layouts
import Auralis
ScrollColumn {
    id:pane
    readonly property var plugins:App.extensions
    readonly property var current:plugins[selected]||({})
    readonly property var readings:App.extension
    property int selected:0
    property var parameters:({})
    property bool region:App.to>App.from
    property var pending:({})
    property string problem:""
    onSelectedChanged:{parameters=({});problem=""}
    FileDialog {
        id:choose
        nameFilters:["Auralis (analyzer.json *.json)"]
        title:Ui.t("选择分析插件清单","Choose an analyzer manifest")
        onAccepted:{
            pane.pending=App.inspectAnalyzer(selectedFile.toString())
            if(pane.pending.error)pane.problem=pane.pending.error
            else consent.open()
        }
    }
    Sheet {
        id:consent
        width:Math.min(520,(Overlay.overlay?.width||568)-48);height:286
        heading:Ui.t("允许本机分析插件","Allow a local analyzer")
        glyph:"triangle-alert"
        ColumnLayout {
            anchors.fill:parent;anchors.margins:17;spacing:9
            Txt {text:(pane.pending.name||"")+"   "+(pane.pending.version||"");strong:true;Layout.fillWidth:true;size:14}
            Txt {text:pane.pending.file||"";Layout.fillWidth:true;wrapMode:Text.WrapAnywhere;maximumLineCount:3;numeric:true;size:11}
            Txt {
                Layout.fillWidth:true;wrapMode:Text.Wrap;elide:Text.ElideNone;color:Ui.amber
                text:Ui.t("仅注册来源可信的程序。它以当前用户身份运行，可接收音频采样并访问本机文件。同名插件会被替换。","Only register trusted programs. This process runs as your user, receives PCM and can access local files. It replaces any plug-in with the same ID.")
            }
            Item {Layout.fillHeight:true}
            RowLayout {
                Item {Layout.fillWidth:true}
                Btn {text:Ui.t("取消","Cancel");onClicked:consent.close()}
                Btn {text:Ui.t("信任并注册","Trust and register");primary:true;onClicked:{
                    App.registerAnalyzer(pane.pending);pane.selected=Math.max(0,App.extensions.findIndex(m=>m.id===pane.pending.id))
                    pane.parameters=({});pane.problem="";consent.close()
                }}
            }
        }
    }
    RowLayout {
        Layout.fillWidth:true
        Section {Layout.fillWidth:true;text:Ui.t("分析插件","Analysis plug-ins");hint:"PCM · SDK v1"}
        Btn {flat:true;glyph:"folder-open";text:"SDK";tip:Ui.t("打开 SDK 和示例源代码","Open SDK and example source");onClicked:App.openSdk()}
        Btn {flat:true;glyph:"plus";text:Ui.t("注册插件","Register");onClicked:choose.open()}
    }
    RowLayout {
        Layout.fillWidth:true
        Choice {Layout.fillWidth:true;model:pane.plugins.map(m=>Ui.en?m.name:m.zhName);selectedIndex:pane.selected;onActivated:i=>pane.selected=i}
        Btn {
            visible:!!pane.current.id && !pane.current.bundled;flat:true;glyph:"trash-2"
            tip:Ui.t("取消注册，保留文件","Unregister and keep the files")
            onClicked:{App.unregisterAnalyzer(pane.current.id);pane.selected=0}
        }
        Choice {Layout.preferredWidth:135;model:[Ui.t("整曲","Full track"),Ui.t("当前选区","Selection")];selectedIndex:pane.region?1:0;onActivated:i=>pane.region=i===1}
        Btn {
            primary:true;glyph:"play";text:Ui.t("运行","Run")
            enabled:!!pane.current.id && !App.job.active && !!App.current.type && !Ui.live(App.current) && !App.compare.round && (!pane.region || App.to>App.from)
            onClicked:{
                const job=App.runAnalyzer(pane.current.id,{parameters:pane.parameters,from:pane.region?App.from:0,duration:pane.region?App.to-App.from:0})
                pane.problem=job.error||""
            }
        }
    }
    Txt {Layout.fillWidth:true;text:(pane.current.id||"")+"  ·  "+(pane.current.version||"")+"  ·  "+(pane.current.bundled?Ui.t("随附示例","Bundled example"):pane.current.file||"");numeric:true;size:11;color:Ui.muted;elide:Text.ElideMiddle}
    GridLayout {
        Layout.fillWidth:true;columns:pane.width<510?1:2;columnSpacing:20;rowSpacing:5
        Repeater {
            model:pane.current.parameters||[]
            FormLine {
                id:field;required property var modelData
                Layout.preferredWidth:1;label:Ui.en?modelData.label:modelData.zhLabel
                Num {
                    Layout.preferredWidth:122;minimum:field.modelData.min;maximum:field.modelData.max
                    value:pane.parameters[field.modelData.id]??field.modelData.default
                    decimals:3;suffix:field.modelData.unit
                    onEdited:n=>{let p=Ui.copy(pane.parameters);p[field.modelData.id]=n;pane.parameters=p}
                }
            }
        }
    }
    Txt {visible:!!text;Layout.fillWidth:true;wrapMode:Text.Wrap;elide:Text.ElideNone;text:pane.problem;color:Ui.amber}
    Line {Layout.fillWidth:true}
    RowLayout {
        visible:!!pane.readings.frames;Layout.fillWidth:true
        Section {Layout.fillWidth:true;text:pane.readings.name||"";hint:Ui.time(pane.readings.from,true)+" – "+Ui.time(pane.readings.to,true)+"   ·   "+(pane.readings.channels||0)+" CH"}
        Btn {text:"JSON";glyph:"download";flat:true;onClicked:Ui.shell.saveAs("extension","json")}
    }
    MetricTable {
        visible:!!pane.readings.metrics?.length;model:pane.readings.metrics||[]
        Layout.fillWidth:true;Layout.preferredHeight:Math.max(100,Math.min(255,(count+1)*rowHeight+6))
        columns:["name","value","unit"];titles:[Ui.t("指标","Metric"),Ui.t("结果","Value"),Ui.t("单位","Unit")];decimals:5
    }
    Section {visible:!!pane.readings.series?.length;text:pane.readings.label||"";Layout.fillWidth:true;hint:pane.readings.unit||""}
    Trace {
        visible:!!pane.readings.series?.length;Layout.fillWidth:true;Layout.preferredHeight:206
        rows:pane.readings.series||[];xKey:pane.readings.axis||"time";xUnit:xKey==="hz"?"Hz":"s";yKey:"value"
        second:rows[0]?.second===undefined?"":"second";unit:pane.readings.unit||""
    }
}

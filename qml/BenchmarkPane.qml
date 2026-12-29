import QtQuick
import QtQuick.Layouts
import QtQuick.Controls
import Auralis

Box {
    id:pane
    readonly property var report:App.compare.round?({}):App.benchmark
    readonly property var rows:report.entries||[]
    readonly property var metrics:["nullDepth","nmr","weightedLsd"/*@full*/,"basicOdg","advancedOdg"/*@end*/]
    readonly property var labels:[Ui.t("抵消深度","Null depth"),"Bark NMR",Ui.t("加权谱距离","Weighted LSD")/*@full*/,"Basic ODG","Advanced ODG"/*@end*/]
    readonly property bool narrow:width<715
    property int metric:Math.max(0,metrics.indexOf(report.metric||"nullDepth"))
    property bool flexible:report.settings?.drift==="nonlinear"
    property bool match:report.settings?.match??true
    property bool invert:report.settings?.polarity==="correct"
    property int table:0
    property int picked:0
    property var ids:[]
    property var names:[]
    property int reference:0
    readonly property bool running:App.job.type==="benchmark"
    signal back()
    function prepare(list) {
        ids=Array.from(new Set(list))
        names=ids.map(uid=>Ui.title(App.library.entry(uid)))
        reference=0
    }
    function queue() {
        let list=[]
        for(let i=0;i<App.queueCount;++i) {
            let item=App.queueItem(i)
            if(item.type==="file" && item.id && !list.includes(item.id))list.push(item.id)
            if(list.length>65)break
        }
        prepare(list)
    }
    function issue(key) {
        return ({alignment:Ui.t("对齐证据不足","Weak alignment"),overlap:Ui.t("重叠不足 95%","Overlap below 95%"),
            metric:Ui.t("缺少读数","Metric unavailable"),silence:Ui.t("接近静音","Near silence"),decode:Ui.t("无法读取","Decode failed")})[key]||""
    }
    function run() {
        const uid=ids[reference]
        const options={match:match,drift:flexible?"nonlinear":"linear",polarity:invert?"correct":"detect",metric:metrics[metric]/*@full*/,peaq:"both"/*@end*/}
        App.runBenchmark([uid].concat(ids.filter(x=>x!==uid)),options)
    }
    function followReport() {
        const data=App.benchmark
        if(!data.reference)return
        const list=[data.reference.id].concat(data.entries.map(row=>row.id))
        if(ids.length===list.length && list.every(id=>ids.includes(id)))reference=ids.indexOf(list[0])
        else prepare(list)
        metric=Math.max(0,metrics.indexOf(data.metric))
        flexible=data.settings?.drift==="nonlinear"
        match=data.settings?.match??true
        invert=data.settings?.polarity==="correct"
        picked=0
    }
    Component.onCompleted:followReport()
    Connections {target:App;function onBenchmarkChanged(){pane.followReport()}}
    ColumnLayout {
        anchors.fill:parent;anchors.margins:13;spacing:9
        RowLayout {
            Layout.fillWidth:true
            Btn {flat:true;glyph:"arrow-left";text:"A/B";onClicked:pane.back()}
            Section {Layout.fillWidth:true;text:Ui.t("多版本与时钟比较","Versions & clocks");hint:pane.narrow?"":Ui.t("共同参考","Common reference")}
            Btn {glyph:"list-music";text:Ui.t("使用队列","Use queue");enabled:!pane.running;onClicked:pane.queue()}
            Btn {glyph:"play";text:Ui.t("开始比较","Compare");primary:true;enabled:!App.job.active && pane.ids.length>=2 && pane.ids.length<=65 && !App.compare.round;onClicked:pane.run()}
        }
        RowLayout {
            Layout.fillWidth:true;enabled:!pane.running
            Txt {text:Ui.t("参考","Reference");color:Ui.muted}
            Choice {model:pane.names;Layout.fillWidth:true;Layout.preferredWidth:145;selectedIndex:pane.reference;onActivated:i=>pane.reference=i}
            Txt {text:Math.max(0,pane.ids.length-1)+Ui.t(" 个版本"," versions");numeric:true}
            Choice {model:pane.labels;Layout.preferredWidth:148;selectedIndex:pane.metric;onActivated:i=>pane.metric=i}
        }
        RowLayout {
            Layout.fillWidth:true;enabled:!pane.running
            Btn {flat:true;text:Ui.t("响度匹配","Match LUFS");active:pane.match;onClicked:pane.match=!pane.match}
            Btn {flat:true;text:Ui.t("非线性漂移","Nonlinear drift");active:pane.flexible;onClicked:pane.flexible=!pane.flexible}
            Btn {flat:true;text:Ui.t("校正反相","Correct polarity");active:pane.invert;onClicked:pane.invert=!pane.invert}
            Item {Layout.fillWidth:true}
            Txt {text:pane.metrics[pane.metric].endsWith("Odg") || pane.metric===0?Ui.t("较高优先","Higher first"):Ui.t("较低优先","Lower first");size:11;color:Ui.muted}
        }
        Txt {
            visible:pane.ids.length<2 || pane.ids.length>65 || pane.running
            Layout.fillWidth:true;wrapMode:Text.Wrap;color:Ui.amber
            text:pane.running?Ui.jobName("benchmark")+"  "+(App.job.number||1)+" / "+App.job.total+"  ·  "+App.job.progress+" %":
                Ui.t("在媒体库多选同一录音的不同版本，或使用队列中的 2 至 65 首本地曲目。","Select related recordings in the library or use a queue with 2 to 65 local tracks.")
        }
        Line {Layout.fillWidth:true}
        RowLayout {
            visible:!!pane.rows.length;Layout.fillWidth:true
            Txt {text:(pane.report.reference?.title??"")+"   ·   "+Ui.rate(pane.report.rate)+"   ·   "+(pane.labels[pane.metrics.indexOf(pane.report.metric)]||"");Layout.fillWidth:true;strong:true}
            Txt {text:(pane.report.ranked||0)+Ui.t(" 参与排名"," ranked")+"   "+(pane.report.excluded||0)+Ui.t(" 排除"," excluded");size:11;color:Ui.muted}
            Btn {flat:true;glyph:"download";text:"CSV";onClicked:Ui.shell.saveAs("benchmark","csv",{ticket:pane.report.ticket})}
            Btn {flat:true;text:"JSON";onClicked:Ui.shell.saveAs("benchmark","json",{ticket:pane.report.ticket})}
        }
        RowLayout {
            visible:!!pane.rows.length;Layout.fillWidth:true
            Choice {model:[Ui.t("排名与差分","Ranking & null"),Ui.t("时钟趋势","Clock trends"),Ui.t("掩蔽误差","Masking")/*@full*/,Ui.t("感知模型","Perceptual models")/*@end*/];Layout.preferredWidth:165;selectedIndex:pane.table;onActivated:i=>pane.table=i}
            Item {Layout.fillWidth:true}
            Txt {text:[Ui.t("以对齐后的参考为准","Aligned reference"),Ui.t("线性趋势与近似 95% 区间","Linear trend and approximate 95% interval"),Ui.t("按时间定位最大掩蔽误差","Time of peak masked error")/*@full*/,Ui.t("研究性估计，未经标准认证","Research estimates only")/*@end*/][pane.table];color:Ui.muted;size:11}
        }
        ListView {
            id:list
            Layout.fillWidth:true;Layout.fillHeight:true;clip:true;model:pane.rows
            ScrollBar.vertical:ScrollBar {}
            boundsBehavior:Flickable.StopAtBounds
            readonly property var keys:[["nullDepth","residual","correlation"],["trendPpm","driftLowPpm","driftHighPpm"],["nmr","weightedLsd","worstTime"]/*@full*/,["basicOdg","advancedOdg","nmr"]/*@end*/][pane.table]
            readonly property var labels:[[Ui.t("深度 dB","Null dB"),Ui.t("残差 dBFS","Null dBFS"),Ui.t("相关","Corr.")],["ppm",Ui.t("下限","Low"),Ui.t("上限","High")],["NMR dB","LSD dB",Ui.t("时刻","Time")]/*@full*/,["Basic","Advanced","NMR dB"]/*@end*/][pane.table]
            headerPositioning:ListView.OverlayHeader
            header:Rectangle {
                width:list.width;height:pane.rows.length?32:0;color:Ui.head;z:2;visible:height>0
                RowLayout {
                    anchors.fill:parent;anchors.margins:4
                    Txt {text:"#";size:11;Layout.preferredWidth:29;color:Ui.muted}
                    Txt {text:Ui.t("被测版本","Candidate");Layout.fillWidth:true;color:Ui.muted;size:11}
                    Repeater {model:list.labels;Txt {required property string modelData;text:modelData;size:11;color:Ui.muted;Layout.preferredWidth:Math.min(105,list.width*.154);horizontalAlignment:Text.AlignHCenter}}
                }
            }
            delegate:Rectangle {
                id:entry
                required property var modelData
                required property int index
                width:list.width;height:54;color:pane.picked===index?Ui.tint:index%2?Ui.panel:Ui.base
                TapHandler {onTapped:pane.picked=entry.index}
                RowLayout {
                    anchors.fill:parent;anchors.margins:4
                    Txt {text:entry.modelData.rank??"—";Layout.preferredWidth:29;numeric:true;color:Ui.accent;strong:true}
                    ColumnLayout {
                        Layout.fillWidth:true;spacing:2
                        Txt {Layout.fillWidth:true;text:entry.modelData.title||"—";strong:true}
                        Txt {Layout.fillWidth:true;size:10;color:entry.modelData.eligible?Ui.muted:Ui.amber;text:(entry.modelData.codec||"")+"   "+(entry.modelData.eligible?Ui.rate(entry.modelData.inputRate)+"  ·  "+Ui.fmt(100*(entry.modelData.coverage||0),1)+" %":pane.issue(entry.modelData.reason))}
                    }
                    Repeater {
                        model:list.keys
                        Txt {required property string modelData;readonly property var val:entry.modelData[modelData];text:modelData==="worstTime" && val!==undefined?Ui.time(val,true):Ui.fmt(val,3);numeric:true;Layout.preferredWidth:Math.min(105,list.width*.154);horizontalAlignment:Text.AlignHCenter;size:11}
                    }
                }
            }
        }
        RowLayout {
            Layout.fillWidth:true;visible:!!pane.rows.length
            Txt {
                Layout.fillWidth:true;wrapMode:Text.Wrap;size:11;color:Ui.muted
                text:Ui.t("时钟来自录音对齐。弱对齐、低重叠和缺少读数的结果不排名。","Clock estimates use recorded audio. Weak alignment, short overlap and missing values are excluded.")
            }
            Btn {
                text:Ui.t("载入所选 A/B","Load A/B");glyph:"arrow-left-right"
                enabled:!App.job.active && !App.compare.round && !!pane.rows[pane.picked] && !!App.library.entry(pane.report.reference?.id||"").type && !!App.library.entry(pane.rows[pane.picked]?.id||"").type
                onClicked:{App.enqueue(pane.report.reference.id,5);App.enqueue(pane.rows[pane.picked].id,6);pane.back()}
            }
        }
    }
}

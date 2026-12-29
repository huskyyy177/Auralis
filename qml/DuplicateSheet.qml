import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import Auralis
Sheet {
    id:sheet
    glyph:"scan-search";heading:Ui.t("按声音查找重复录音","Find matching recordings")
    width:Math.max(420,Math.min(770,Ui.shell.width-52));height:Math.min(628,Ui.shell.height-70)
    property var ids:[]
    property real threshold:.84
    readonly property var report:App.compare.round?({}):App.duplicates
    readonly property bool running:App.job.type==="duplicates"
    readonly property var pairs:report.pairs||[]
    Connections {target:App;function onCompareChanged(){if(App.compare.round)sheet.close()}}
    function showFor(list){if(!App.compare.round){ids=list;open()}}
    ColumnLayout {
        anchors.fill:parent;anchors.margins:17;spacing:10
        RowLayout {
            Layout.fillWidth:true
            Txt {text:sheet.ids.length+Ui.t(" 首曲目"," tracks");strong:true;color:Ui.ink;Layout.fillWidth:true}
            Txt {text:Ui.t("最低相关性","Min. correlation");size:11;color:Ui.muted}
            Num {value:sheet.threshold;minimum:.7;maximum:.99;step:.01;decimals:2;onEdited:n=>sheet.threshold=n;Layout.preferredWidth:91}
            Btn {
                text:sheet.running?Ui.t("取消","Cancel"):Ui.t("开始查找","Scan")
                primary:!sheet.running;glyph:sheet.running?"x":"scan-search"
                enabled:sheet.running || (!App.job.active && !App.compare.round && sheet.ids.length>=2 && sheet.ids.length<=4096)
                onClicked:if(sheet.running)App.cancelJob();else App.runDuplicates(sheet.ids,{minimum:sheet.threshold})
            }
        }
        Txt {Layout.fillWidth:true;wrapMode:Text.Wrap;color:Ui.muted;size:11
            text:Ui.t("从筛选结果或多选列表取 2 至 4096 首本地曲目，比较时长相差 2 秒以内的录音。三个位置至少两处匹配，仍需试听确认。","Select or filter 2 to 4096 tracks. Durations must differ by at most 2 s. Matches at two of three positions are candidates for listening review.")}
        Line {Layout.fillWidth:true}
        RowLayout {
            Layout.fillWidth:true;visible:!!sheet.report.ticket || sheet.running
            Txt {
                Layout.fillWidth:true;strong:true;color:Ui.accent
                text:sheet.running?Ui.jobName("duplicates")+"   "+App.job.progress+" %":
                    Ui.t("上次结果  ","Last scan  ")+sheet.pairs.length+Ui.t(" 对候选"," pairs")+"   ·   "+sheet.report.compared+Ui.t(" 次比较"," comparisons")+"   ·   "+(sheet.report.skipped||0)+Ui.t(" 首跳过"," skipped")
            }
            Btn {flat:true;glyph:"download";text:"JSON";enabled:!!sheet.report.ticket && !sheet.running;onClicked:Ui.shell.saveAs("duplicates","json")}
        }
        Txt {visible:!!sheet.report.truncated;Layout.fillWidth:true;wrapMode:Text.Wrap;color:Ui.amber;text:Ui.t("结果已截断，请缩小范围继续。","Partial results. Narrow the set to continue.")}
        ListView {
            Layout.fillWidth:true;Layout.fillHeight:true;clip:true;model:sheet.pairs
            boundsBehavior:Flickable.StopAtBounds
            ScrollBar.vertical:ScrollBar {}
            delegate:Rectangle {
                id:entry
                required property var modelData
                required property int index
                width:ListView.view.width;height:102;color:index%2?Ui.panel:Ui.base
                RowLayout {
                    anchors.fill:parent;anchors.margins:9;spacing:12
                    ColumnLayout {
                        Layout.fillWidth:true;spacing:3
                        Repeater {
                            model:[entry.modelData.a,entry.modelData.b]
                            ColumnLayout {
                                id:item;required property string modelData;required property int index
                                readonly property var track:App.library.entry(modelData)
                                Layout.fillWidth:true;spacing:1
                                Txt {Layout.fillWidth:true;strong:true;color:item.index?Ui.amber:Ui.accent;text:(item.index?"B     ":"A     ")+Ui.title(item.track)}
                                Txt {Layout.fillWidth:true;elide:Text.ElideMiddle;size:10;color:Ui.muted;text:item.track.path||Ui.t("已移出媒体库","Removed from library")}
                            }
                        }
                    }
                    ColumnLayout {
                        Layout.preferredWidth:108;spacing:4
                        Txt {text:"|ρ|  "+Ui.fmt(entry.modelData.correlation,4);strong:true;numeric:true}
                        Txt {text:Ui.fmt(entry.modelData.offsetMs,2)+" ms";numeric:true;color:Ui.muted;size:11}
                        Txt {text:entry.modelData.matchingWindows+"/3  ·  "+(entry.modelData.inverted?Ui.t("反相","Inverted"):Ui.t("同相","Normal"));color:Ui.muted;size:11}
                    }
                    Btn {
                        glyph:"arrow-left-right";text:"A/B"
                        enabled:!!App.library.entry(entry.modelData.a).type && !!App.library.entry(entry.modelData.b).type && !App.compare.round
                        onClicked:{
                            App.enqueue(entry.modelData.a,5);App.enqueue(entry.modelData.b,6);sheet.close()
                            Ui.shell.gotoPage(5)
                            const tool=Ui.shell.tools.find(t=>t && t.page===5)
                            if(tool)tool.showPair()
                        }
                    }
                }
            }
            Txt {visible:!sheet.pairs.length && !sheet.running;anchors.centerIn:parent;color:Ui.muted;text:sheet.report.ticket?Ui.t("没有满足条件的录音对","No matching recordings"):Ui.t("只查找候选，原文件保持不变","This scan leaves your files untouched.")}
        }
    }
}

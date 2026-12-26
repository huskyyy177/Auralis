import QtQuick
import QtQuick.Layouts
import QtQuick.Controls
import Auralis

Sheet {
    id:sheet
    width:Math.min(870,Overlay.overlay.width-40)
    height:Math.min(580,Overlay.overlay.height-52)
    heading:Ui.t("标记区域测量","Marked ranges")
    glyph:"bookmark"
    readonly property var entries:App.markers.map((r,i)=>Object.assign({row:i},r)).filter(r=>r.to>r.from)
    readonly property int measured:entries.filter(r=>r.metrics?.frames).length
    ColumnLayout {
        anchors.fill:parent;anchors.margins:16;spacing:11
        RowLayout {
            Layout.fillWidth:true;spacing:7
            Txt {Layout.fillWidth:true;strong:true;color:Ui.ink;size:13;text:Ui.title(App.current)}
            Txt {text:sheet.measured+" / "+sheet.entries.length+Ui.t(" 段已测量"," measured");color:Ui.muted}
            Btn {glyph:"bookmark-plus";text:Ui.t("添加选区","Add selection");enabled:App.to>App.from;onClicked:Ui.shell.openDialog("marker")}
            Btn {glyph:"activity";text:App.job.type==="markers"?App.job.progress+" %":Ui.t("测量所有区域","Measure all");primary:true;enabled:!App.job.active && sheet.entries.length>0;onClicked:App.measureMarkers()}
        }
        Box {
            Layout.fillWidth:true;Layout.fillHeight:true;color:Ui.base;border.color:Ui.rim
            ColumnLayout {
                anchors.fill:parent;anchors.margins:1;spacing:0
                Rectangle {
                    Layout.fillWidth:true;Layout.preferredHeight:32;color:Ui.ctrl
                    RowLayout {
                        anchors.fill:parent;anchors.leftMargin:13;anchors.rightMargin:42;spacing:10
                        Txt {text:Ui.t("区域 / 时间","Region / time");Layout.fillWidth:true;color:Ui.muted;size:11}
                        Repeater {model:["LUFS-I","dBTP","RMS","RPR",Ui.t("满幅","Clips")];Txt {required property string modelData;Layout.preferredWidth:78;text:modelData;size:11;color:Ui.muted;horizontalAlignment:Text.AlignRight}}
                    }
                }
                ListView {
                    id:list;Layout.fillWidth:true;Layout.fillHeight:true;clip:true
                    model:sheet.entries;ScrollBar.vertical:ScrollBar {width:5}
                    delegate:Rectangle {
                        id:row
                        required property var modelData;required property int index
                        width:list.width;height:52;color:pointer.containsMouse?Ui.hover:index%2?Ui.panel:Ui.base
                        MouseArea {
                            id:pointer;anchors.fill:parent;hoverEnabled:true
                            onClicked:{App.selectRange(row.modelData.from,row.modelData.to);App.seek(row.modelData.from);sheet.close()}
                        }
                        RowLayout {
                            anchors.fill:parent;anchors.leftMargin:13;anchors.rightMargin:7;spacing:10
                            ColumnLayout {
                                Layout.fillWidth:true;spacing:2
                                Txt {Layout.fillWidth:true;text:row.modelData.label;color:Ui.ink;strong:true}
                                Txt {Layout.fillWidth:true;text:Ui.time(row.modelData.from,true)+" – "+Ui.time(row.modelData.to,true);color:Ui.muted;size:10;numeric:true}
                            }
                            Repeater {
                                model:["lufs","truePeak","rms","rmsPercentileRange","clips"]
                                Txt {
                                    required property string modelData
                                    readonly property var reading:row.modelData.metrics?.[modelData]
                                    Layout.preferredWidth:78;horizontalAlignment:Text.AlignRight;numeric:true
                                    text:Ui.db(reading,modelData==="clips"?0:2)
                                    color:modelData==="clips" && reading>0?Ui.red:modelData==="lufs"?Ui.accent:Ui.text
                                }
                            }
                            Btn {glyph:"x";iconSize:13;flat:true;implicitWidth:25;tip:Ui.t("移除标记","Remove marker");enabled:App.job.type!=="markers";onClicked:App.deleteMark(row.modelData.row)}
                        }
                    }
                    Txt {visible:list.count===0;anchors.centerIn:parent;color:Ui.muted;text:Ui.t("先在波形上拖出选区，按 M 保存，再添加其他区域。","Drag across the waveform and press M to save each range.")}
                }
            }
        }
        RowLayout {
            Layout.fillWidth:true
            Btn {text:Ui.t("导出报告","Export report");glyph:"download";enabled:sheet.measured>0;onClicked:Ui.shell.saveAs("markers")}
            Btn {text:Ui.t("关闭","Close");onClicked:sheet.close()}
        }
    }
}

import QtQuick
import QtQuick.Layouts
import QtQuick.Controls
import Auralis

Item {
    id:player
    property int tab:App.lyrics.length?0:1
    readonly property real offset:App.current.lyricOffset||0
    readonly property var track:App.current
    readonly property int line:{
        let l=App.lyrics
        if(!l.length || l[l.length-1].time<0)return -1
        let at=App.position+offset,lo=0,hi=l.length
        while(lo<hi){let k=(lo+hi)>>1;if(l[k].time<=at)lo=k+1;else hi=k}
        return lo>0 && l[lo-1].end!==undefined && at>=l[lo-1].end?-1:lo-1
    }
    function follow() {if(line>=0 && tab===0 && !lines.moving)lines.positionViewAtIndex(line,ListView.Center)}
    onLineChanged:follow()
    onTabChanged:Qt.callLater(follow)
    readonly property string trackId:track.id||""
    readonly property int lyricRevision:track.lyricRev||0
    onTrackIdChanged:Qt.callLater(function(){
        if(player.tab<2)player.tab=App.lyrics.length?0:1
        progressPlot.resetZoom()
        player.follow()
    })
    onLyricRevisionChanged:Qt.callLater(function(){
        if(App.lyrics.length && player.track.lyricName)player.tab=0
        player.follow()
    })
    ColumnLayout {
        anchors.fill:parent;spacing:7
        Box {
            Layout.fillWidth:true;Layout.preferredHeight:Ui.clamp(player.height*.31,138,240)
            RowLayout {
                anchors.fill:parent;anchors.margins:16;spacing:18
                Artwork {Layout.preferredWidth:Ui.clamp(player.height*.31,138,240)-32;Layout.fillHeight:true;entry:player.track;glyphSize:Math.min(66,width*.4);showLabel:true
                    MouseArea {anchors.fill:parent;enabled:player.track.type==="file";cursorShape:Qt.PointingHandCursor;onClicked:Ui.shell.openDialog("artwork",{entry:player.track,ids:[player.track.id]})}
                }
                ColumnLayout {
                    Layout.fillWidth:true;spacing:6
                    RowLayout {
                        spacing:7
                        Rectangle {width:6;height:6;radius:4;color:App.status===1?Ui.green:Ui.dim}
                        Txt {text:App.status===1 && App.device.waiting?Ui.t("缓冲中","Buffering"):App.status===1?Ui.t("正在播放","Playing"):App.status===2?Ui.t("暂停","Paused"):Ui.t("已载入","Loaded");color:Ui.muted;size:11}
                        Txt {text:App.current.cue?"CUE  ·  "+(App.current.track||""):"";numeric:true;size:11;color:Ui.amber}
                    }
                    Txt {text:Ui.title(player.track);size:player.width>770?24:19;strong:true;color:Ui.ink;Layout.fillWidth:true}
                    Txt {visible:player.track.type==="stream";Layout.fillWidth:true;text:(App.device.source?.codec||player.track.format)+"   ·   "+Ui.rate(App.device.source?.rate)+"   ·   "+Ui.unit(App.device.kbps,"kbps",0)+"   ·   "+Ui.unit(App.device.localDelay,"ms",0);size:12;color:Ui.accent;numeric:true}
                    Txt {visible:player.track.type!=="stream";text:Ui.artist(player.track)+(player.track.album?"  /  "+player.track.album:"");size:13;color:Ui.text;Layout.fillWidth:true}
                    Txt {text:Ui.format(player.track);numeric:true;color:Ui.muted;size:11;Layout.fillWidth:true;visible:player.height>540}
                    RowLayout {
                        Layout.topMargin:4;spacing:6;visible:player.height>565
                        Btn {glyph:"chart-area";text:Ui.t("离线分析","Analyze");enabled:!Ui.live(player.track);onClicked:Ui.shell.gotoPage(3)}
                        Btn {glyph:"shield-check";text:Ui.t("质量报告","Quality");enabled:!Ui.live(player.track);onClicked:Ui.shell.gotoPage(4)}
                        Btn {glyph:"bookmark-plus";flat:true;tip:Ui.t("添加标记","Add marker");onClicked:Ui.shell.openDialog("marker")}
                        Btn {glyph:"info";flat:true;visible:player.track.type==="file";tip:Ui.t("歌曲信息","Track information");text:player.width>660?Ui.t("歌曲信息","Details"):"";onClicked:Ui.shell.openDetails(player.track)}
                    }
                }
            }
        }
        Box {
            Layout.fillWidth:true;Layout.fillHeight:true
            ColumnLayout {
                anchors.fill:parent;anchors.margins:1;spacing:0
                RowLayout {
                    Layout.fillWidth:true;Layout.margins:7;spacing:4
                    Repeater {
                        model:[Ui.t("歌词","Lyrics"),Ui.t("信号","Signal"),Ui.t("标记","Markers"),Ui.t("播放队列","Queue")]
                        Btn {required property int index;required property string modelData;flat:true;active:player.tab===index;text:modelData;implicitHeight:27;onClicked:player.tab=index}
                    }
                    Item {Layout.fillWidth:true}
                    Btn {visible:player.track.type==="file" && (player.tab!==0 || !!App.lyrics.length);glyph:"file-text";text:player.width>((Ui.en?410:385)+(player.tab===2?70:player.tab===0?35:0))*Ui.scale?Ui.t("导入歌词","Import lyrics"):"";tip:Ui.t("导入歌词","Import lyrics");onClicked:{player.tab=0;Ui.shell.openLyrics(player.track)}}
                    /*@full*/Btn {visible:player.track.type==="file" && player.tab===0;glyph:"languages";tip:Ui.t("AI 转录字幕","Transcribe with Whisper");flat:true;onClicked:Ui.shell.openAi(player.track,5)}/*@end*/
                    Btn {visible:player.tab===2;glyph:"bookmark-plus";text:player.width>490*Ui.scale?Ui.t("添加","Add"):"";tip:Ui.t("添加标记","Add marker");onClicked:Ui.shell.openDialog("marker")}
                }
                Line {Layout.fillWidth:true}
                RowLayout {
                    visible:player.tab===0 && player.track.type==="file" && !!App.lyrics.length
                    Layout.fillWidth:true;Layout.leftMargin:14;Layout.rightMargin:12;Layout.topMargin:5;spacing:7
                    Txt {Layout.fillWidth:true;text:player.track.lyricName||player.track.sidecar||Ui.t("内嵌歌词","Embedded lyrics");color:Ui.muted;size:11}
                    Btn {flat:true;visible:!!player.track.lyricName;glyph:"rotate-ccw";text:Ui.t("恢复自动","Use automatic");onClicked:App.clearLyrics(player.track.id)}
                    Txt {text:Ui.t("时间偏移","Offset")}
                    Num {value:player.offset;minimum:-30;maximum:30;decimals:2;step:.1;suffix:"s";onEdited:n=>App.setLyricOffset(player.track.id,n)}
                }
                Item {
                    Layout.fillWidth:true;Layout.fillHeight:true
                    ListView {
                        id:lines
                        anchors.fill:parent;clip:true;spacing:6
                        visible:player.tab===0;model:App.lyrics
                        header:Item {height:24}
                        footer:Item {height:24}
                        ScrollBar.vertical:ScrollBar{width:7}
                        delegate:Item {
                            id:lyric
                            required property int index;required property var modelData
                            readonly property bool current:index===player.line
                            width:lines.width;height:lineText.implicitHeight+12
                            Txt {
                                id:lineText
                                width:parent.width-54;anchors.centerIn:parent
                                text:lyric.modelData.text||""
                                color:lyric.current?Ui.accent:Ui.muted
                                size:lyric.current?19:16
                                strong:lyric.current
                                wrapMode:Text.Wrap;elide:Text.ElideNone
                                horizontalAlignment:Text.AlignHCenter
                                visible:!lyric.current || !lyric.modelData.words?.length
                            }
                            Flow {
                                visible:!lineText.visible
                                width:Math.min(parent.width-50,Math.max(lineText.contentWidth+10,0))
                                anchors.centerIn:parent
                                Repeater {model:lyric.current?lyric.modelData.words||[]:[];Txt {required property var modelData;text:modelData.text||"";strong:true;size:19;color:App.position+player.offset>=modelData.time?Ui.accent:Ui.muted}}
                            }
                            MouseArea {anchors.fill:parent;enabled:lyric.modelData.time>=0;cursorShape:Qt.PointingHandCursor;onClicked:App.seek(lyric.modelData.time-player.offset)}
                        }
                        Btn {anchors.centerIn:parent;visible:!lines.count && player.track.type==="file";primary:true;glyph:"file-plus";text:Ui.t("选择歌词文件","Choose a lyrics file");onClicked:Ui.shell.openLyrics(player.track)}
                    }
                    RowLayout {
                        visible:player.tab===1;anchors.fill:parent;spacing:1
                        Chart {Layout.fillHeight:true;Layout.fillWidth:true;kind:"spectrum"}
                        Line {vertical:true;Layout.fillHeight:true}
                        Chart {visible:player.width>690;Layout.preferredWidth:player.width*.36;Layout.fillHeight:true;kind:"scope"}
                    }
                    ListView {
                        id:entries
                        anchors.fill:parent;visible:player.tab===2 || player.tab===3;clip:true
                        model:!visible?0:player.tab===2?App.markers:App.queueCount
                        ScrollBar.vertical:ScrollBar{width:7}
                        delegate:Rectangle {
                            id:entry
                            required property int index;required property var modelData
                            readonly property var entryData:player.tab===2?(modelData||{}):(index<App.queueCount?App.queueItem(index):({}))
                            width:entries.width;height:42;color:hot.containsMouse?Ui.hover:player.tab===3 && index===App.index?Ui.tint:"transparent"
                            MouseArea {
                                id:hot;hoverEnabled:true;anchors.fill:parent
                                onClicked:{
                                    if(player.tab===3)App.choose(entry.index,true)
                                    else {App.seek(entry.entryData.from);App.selectRange(entry.entryData.from,entry.entryData.to)}
                                }
                            }
                            RowLayout {
                                anchors.fill:parent;anchors.leftMargin:13;anchors.rightMargin:13;spacing:12
                                Icon {name:player.tab===2?"bookmark":"file-audio";side:15}
                                Txt {text:player.tab===2?entry.entryData.label||"":Ui.title(entry.entryData);Layout.fillWidth:true}
                                Txt {numeric:true;size:11;text:player.tab===2?Ui.time(entry.entryData.from,true)+(entry.entryData.to>entry.entryData.from?" – "+Ui.time(entry.entryData.to,true):""):Ui.time(entry.entryData.duration)}
                                Btn {visible:player.tab===2;glyph:"x";flat:true;onClicked:App.deleteMark(entry.index)}
                            }
                        }
                        Txt {anchors.centerIn:parent;visible:!entries.count;text:Ui.t("按 M 添加标记","Press M to add a marker");color:Ui.dim}
                    }
                }
            }
        }
        Box {
            Layout.fillWidth:true;Layout.preferredHeight:Math.min(128,player.height*.205)
            Chart {id:progressPlot;anchors.fill:parent;anchors.margins:1;kind:Ui.live(player.track)?"spectrogram":"wave";timeAxis:!Ui.live(player.track)
                onViewRequest:(a,b)=>{viewStart=a;viewEnd=b}
            }
        }
    }
}

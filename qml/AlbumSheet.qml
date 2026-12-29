import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import Auralis

Sheet {
    id:sheet
    objectName:"albumSheet"
    glyph:"album";heading:Ui.t("专辑","Album")
    width:Math.min(730,Ui.shell.width-48);height:Math.min(706,Ui.shell.height-54)
    property var record:({})
    property var release:({})
    readonly property var ids:release.ids||[]
    property bool missing:false
    function showTrack(track) {
        if(!track.album || !track.id || App.compare.round)return
        record=track;release=App.library.album(track.id);missing=false
        if(!ids.length)return
        open()
        Qt.callLater(()=>{songs.positionViewAtIndex(Math.max(0,ids.indexOf(track.id)),ListView.Contain)})
    }
    function play(uid) {
        if(App.playAlbum(record.id,uid)) {
            close()
            if(App.prefs.openPlayer)Ui.shell.openListening()
        } else missing=true
    }
    Connections {
        target:App
        function onCompareChanged(){if(App.compare.round)sheet.close()}
    }
    Connections {
        target:App.library
        function onReloaded(){if(sheet.visible)sheet.release=App.library.album(sheet.record.id)}
    }
    ColumnLayout {
        anchors.fill:parent;anchors.margins:20;spacing:14
        RowLayout {
            Layout.fillWidth:true;Layout.fillHeight:false;Layout.preferredHeight:156;Layout.maximumHeight:156;spacing:21
            Image {
                Layout.preferredWidth:150;Layout.preferredHeight:150;asynchronous:true
                source:sheet.visible?Ui.playerArt("sleeve",sheet.record):""
                sourceSize:Qt.size(384,384);mipmap:true
            }
            ColumnLayout {
                Layout.fillWidth:true;Layout.maximumHeight:156;spacing:7
                Txt {text:sheet.release.name||"";size:23;strong:true;color:Ui.ink;Layout.fillWidth:true}
                Txt {text:sheet.release.artist||Ui.artist(sheet.record);size:14;color:Ui.text;Layout.fillWidth:true}
                Txt {
                    Layout.fillWidth:true;size:12;color:Ui.muted
                    text:[sheet.release.year,sheet.release.discs>1?sheet.release.discs+Ui.t(" 碟"," discs"):"",
                        sheet.ids.length+Ui.t(" 首"," tracks"),Ui.time(sheet.release.duration||0)].filter(Boolean).join("   ·   ")
                }
                Item {Layout.preferredHeight:3}
                RowLayout {
                    spacing:8
                    Btn {primary:true;filled:true;glyph:"play";corner:17;text:Ui.t("播放专辑","Play album");enabled:sheet.ids.length>0;onClicked:sheet.play("")}
                    Btn {glyph:"list-plus";corner:17;text:Ui.t("添加到歌单","Add to playlist");enabled:sheet.ids.length>0;onClicked:Ui.shell.collect(sheet.ids)}
                    Btn {glyph:"library";flat:true;tip:Ui.t("在曲库中查看","Show in library");onClicked:{sheet.close();Ui.shell.browseCollection(2,sheet.record.album)}}
                }
            }
        }
        Line {Layout.fillWidth:true}
        ListView {
            id:songs
            objectName:"albumSongs"
            Layout.fillWidth:true;Layout.fillHeight:true;Layout.minimumHeight:60;clip:true;model:sheet.ids;spacing:2
            boundsBehavior:Flickable.StopAtBounds
            ScrollBar.vertical:ScrollBar {width:6}
            delegate:Rectangle {
                id:row
                required property int index
                required property string modelData
                property var song:App.library.entry(modelData)
                readonly property bool playing:App.current.id===modelData
                readonly property bool unavailable:!song.id || !!song.missing
                readonly property string trackNumber:(song.track||"").toString().split("/")[0]||String(index+1)
                readonly property string discNumber:(song.disc||"1").toString().split("/")[0]
                width:ListView.view.width-8;height:55;radius:7
                color:playing?Ui.tint:over.hovered?Ui.hover:"transparent"
                HoverHandler {id:over;cursorShape:row.unavailable?Qt.ArrowCursor:Qt.PointingHandCursor}
                MouseArea {anchors.fill:parent;enabled:!row.unavailable;onClicked:sheet.play(row.modelData)}
                Connections {
                    target:App.library
                    function onUpdated(id){if(row.modelData===id)row.song=App.library.entry(id)}
                }
                RowLayout {
                    anchors.fill:parent;anchors.leftMargin:5;anchors.rightMargin:12;spacing:12
                    Item {
                        Layout.preferredWidth:sheet.release.discs>1?57:37;Layout.fillHeight:true
                        Txt {
                            anchors.centerIn:parent;visible:!over.hovered && !row.playing;size:12;color:Ui.muted;numeric:true
                            width:parent.width;horizontalAlignment:Text.AlignHCenter
                            text:(sheet.release.discs>1?row.discNumber+" · ":"")+row.trackNumber.padStart(2,"0")
                        }
                        Icon {visible:row.playing || over.hovered;anchors.centerIn:parent;side:17;ink:Ui.accent;name:over.hovered?"play":"audio-lines";filled:over.hovered}
                    }
                    ColumnLayout {
                        Layout.fillWidth:true;spacing:2
                        Txt {Layout.fillWidth:true;strong:true;size:14;color:row.unavailable?Ui.red:row.playing?Ui.accent:Ui.ink;text:Ui.title(row.song)}
                        Txt {Layout.fillWidth:true;size:11;color:Ui.muted;text:row.unavailable?Ui.t("文件缺失","Missing file"):Ui.artist(row.song)}
                    }
                    Btn {
                        glyph:"heart";flat:true;filled:!!row.song.liked;ink:filled?Ui.red:Ui.muted
                        tip:filled?Ui.t("取消喜欢","Unlike"):Ui.t("喜欢","Like")
                        onClicked:App.library.like(row.modelData,!filled)
                    }
                    Txt {text:Ui.time(row.song.duration||0);numeric:true;color:Ui.muted;size:12}
                }
            }
        }
        Txt {
            Layout.fillWidth:true;size:11;color:sheet.missing?Ui.amber:Ui.muted
            text:sheet.missing?Ui.t("暂时无法播放，请检查本地文件。","Cannot play this track. Check the local file."):
                Ui.t("只列出已导入的曲目。点击歌曲从这里开始播放，原队列会保留。","Only imported tracks are listed. Play from any track and keep the previous queue.")
        }
    }
}

import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import Auralis

Sheet {
    id:sheet
    objectName:"playlistSheet"
    glyph:"list-plus"
    heading:Ui.t("添加到歌单","Add to playlist")+"   ·   "+ids.length
    width:Math.min(490,Ui.shell.width-40);height:Math.min(498,Ui.shell.height-60)
    property var ids:[]
    property var choices:[]
    property bool invalid:false
    function pick(tracks) {
        if(App.compare.round || !tracks.length)return
        ids=Array.from(tracks);invalid=false
        name.clear();choices=App.listContents(ids)
        open()
    }
    function add(index) {
        if(index<0 && !name.text.trim())return
        if(App.saveToList(ids,index,name.text))close()
        else invalid=true
    }
    Connections {
        target:App
        function onCompareChanged(){if(App.compare.round)sheet.close()}
        function onQueueChanged(){if(sheet.visible)sheet.choices=App.listContents(sheet.ids)}
    }
    ColumnLayout {
        anchors.fill:parent;anchors.margins:17;spacing:10
        RowLayout {
            Layout.fillWidth:true;spacing:8
            Field {
                id:name;objectName:"playlistTitle"
                Layout.fillWidth:true;maximumLength:120
                placeholderText:Ui.t("新歌单名称","New playlist name")
                onTextChanged:sheet.invalid=false
                onAccepted:sheet.add(-1)
            }
            Btn {primary:true;glyph:"plus";enabled:!!name.text.trim();text:Ui.t("创建并收藏","Create and add");onClicked:sheet.add(-1)}
        }
        Txt {
            Layout.fillWidth:true;size:12;color:sheet.invalid?Ui.amber:Ui.muted
            text:sheet.invalid?Ui.t("请检查名称是否重复或歌曲是否可用","Check for a duplicate name or unavailable tracks"):
                Ui.t("保留当前播放进度，自动跳过已有歌曲。","Playback stays in place. Existing songs are skipped.")
        }
        Line {Layout.fillWidth:true}
        ListView {
            Layout.fillWidth:true;Layout.fillHeight:true;clip:true;spacing:4
            model:sheet.choices;boundsBehavior:Flickable.StopAtBounds
            ScrollBar.vertical:ScrollBar {width:6}
            delegate:AbstractButton {
                id:option
                required property int index
                required property var modelData
                enabled:!modelData.full
                width:ListView.view.width-7;height:59;hoverEnabled:true
                onClicked:sheet.add(index)
                background:Rectangle {radius:7;color:option.hovered || option.visualFocus?Ui.hover:"transparent"}
                contentItem:RowLayout {
                    spacing:12
                    Item {Layout.preferredWidth:1}
                    Icon {name:option.modelData.active?"audio-lines":"list-music";side:20;ink:option.modelData.active?Ui.accent:Ui.muted}
                    ColumnLayout {
                        Layout.fillWidth:true;spacing:3
                        Txt {Layout.fillWidth:true;text:option.modelData.name;color:Ui.ink;strong:true;size:14}
                        Txt {
                            Layout.fillWidth:true;size:11;color:Ui.muted
                            text:option.modelData.count+Ui.t(" 首"," tracks")+(option.modelData.active?Ui.t("   ·   当前队列","   ·   Current queue"):"")
                        }
                    }
                    Txt {text:option.modelData.full?Ui.t("已添加","Added"):option.modelData.present?Ui.t("已有 ","Present ")+option.modelData.present:"";size:11;color:Ui.muted}
                    Icon {name:option.modelData.full?"check":"plus";side:17;ink:option.modelData.full?Ui.muted:Ui.accent}
                    Item {Layout.preferredWidth:5}
                }
            }
        }
        Btn {flat:true;glyph:"list-music";text:Ui.t("管理歌单和队列","Manage playlists and queues");onClicked:{sheet.close();Ui.shell.gotoPage(1);Ui.shell.leftOpen=true}}
    }
}

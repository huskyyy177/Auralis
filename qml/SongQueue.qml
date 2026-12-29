import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import Auralis

ColumnLayout {
    id:queue
    property color ink:Ui.ink
    property color accent:Ui.accent
    property int revision:0
    property int current:App.index
    readonly property int upcoming:App.status && !App.looping?App.plannedNext:App.queuedNext
    property string query:""
    readonly property var matches:{const r=revision;return query?App.queueMatches(query):[]}
    function realIndex(i) {return query?(matches[i]??-1):i}
    function focusSearch(){search.forceActiveFocus();search.selectAll()}
    spacing:10
    function locate() {
        const row=query?matches.indexOf(App.index):App.index
        if(row>=0 && visible)tracks.positionViewAtIndex(row,ListView.Contain)
    }
    onCurrentChanged:Qt.callLater(locate)
    onVisibleChanged:if(visible)Qt.callLater(locate);else search.focus=false
    onQueryChanged:tracks.positionViewAtBeginning()
    Component.onCompleted:Qt.callLater(locate)
    Connections {target:App;function onQueueChanged(){++queue.revision}}
    RowLayout {
        Layout.fillWidth:true;spacing:9
        Btn {
            flat:true;ink:queue.ink;glyph:"chevron-down";alignLeft:true
            text:App.playlists[App.listIndex]||Ui.t("播放队列","Play queue");fontSize:17
            Layout.maximumWidth:Math.max(112,queue.width-221)
            tip:Ui.t("切换歌单或队列","Switch playlist or queue")
            onClicked:{
                const w=Ui.shell
                const entries=App.playlists.map((label,i)=>w.act(label,i===App.listIndex?"check":"list-music",()=>{
                    if(i===App.listIndex)return
                    search.clear();queue.query=""
                    App.listAction("select",i,"")
                    Qt.callLater(queue.locate)
                }))
                entries.push({},w.act(Ui.t("新建队列…","New queue…"),"list-plus",()=>w.openDialog("newList")))
                w.popup(this,entries)
            }
        }
        Txt {text:queue.query?tracks.count+" / "+App.queueCount:App.queueCount;size:13;numeric:true;color:Ui.alpha(queue.ink,.73)}
        Item {Layout.fillWidth:true}
        Btn {flat:true;ink:queue.ink;glyph:"crosshair";tip:Ui.t("当前歌曲","Current song");onClicked:{search.clear();queue.query="";Qt.callLater(queue.locate)}}
        Btn {flat:true;ink:queue.ink;glyph:"file-plus";tip:Ui.t("添加歌曲","Append songs");onClicked:Ui.shell.openFiles(1)}
        Btn {flat:true;ink:queue.ink;glyph:"file-down";enabled:App.queueCount>0;tip:Ui.t("导出列表","Export playlist");onClicked:Ui.shell.saveAs("playlist","m3u8")}
    }
    Field {
        id:search;objectName:"queueSearch";Layout.fillWidth:true;canClear:true;glyph:"search";maximumLength:150
        placeholderText:Ui.t("在队列里找歌曲、歌手或专辑","Search this queue by song, artist or album")
        onTextChanged:filterDelay.restart()
        onAccepted:{
            filterDelay.stop();queue.query=text.trim()
            if(!tracks.count)return
            const row=queue.realIndex(0)
            if(row===App.index)App.play();else App.choose(row,true)
            focus=false
        }
        Keys.onEscapePressed:{if(text)clear();else focus=false}
    }
    Timer {id:filterDelay;interval:120;onTriggered:queue.query=search.text.trim()}
    ListView {
        id:tracks
        Layout.fillWidth:true;Layout.fillHeight:true
        model:queue.query?queue.matches.length:App.queueCount;clip:true;spacing:3
        boundsBehavior:Flickable.StopAtBounds
        ScrollBar.vertical:ScrollBar{width:7}
        delegate:Rectangle {
            id:queueRow
            required property int index
            readonly property int row:queue.realIndex(index)
            readonly property bool selected:row===queue.current
            readonly property var song:{const n=queue.revision;return row<0?({}):App.queueItem(row)}
            readonly property bool hot:hover.hovered || options.hovered
            width:tracks.width-10;height:64;radius:9
            color:Ui.alpha(queue.ink,selected?.14:hot?.085:0)
            HoverHandler {id:hover}
            MouseArea {
                anchors.fill:parent;acceptedButtons:Qt.LeftButton|Qt.RightButton;cursorShape:Qt.PointingHandCursor
                onClicked:m=>{if(m.button===Qt.RightButton)options.menu();else if(queueRow.selected)App.toggle();else App.choose(queueRow.row,true)}
            }
            RowLayout {
                anchors.fill:parent;anchors.leftMargin:11;anchors.rightMargin:8;spacing:12
                Artwork {
                    Layout.preferredWidth:44;Layout.preferredHeight:44;entry:queueRow.song
                    Rectangle {
                        visible:queueRow.hot || queueRow.selected
                        anchors.fill:parent;color:"#7c050913";radius:4
                        Icon {name:queueRow.selected && App.status===1?(queueRow.hot?"pause":"audio-lines"):"play";side:20;ink:"white";filled:name!=="audio-lines";anchors.centerIn:parent}
                    }
                }
                ColumnLayout {
                    Layout.fillWidth:true;spacing:2
                    Txt {Layout.fillWidth:true;text:Ui.title(queueRow.song);color:queueRow.selected?queue.accent:queue.ink;strong:true;size:14}
                    Txt {Layout.fillWidth:true;text:queueRow.song.artist||queueRow.song.format||"";color:Ui.alpha(queue.ink,.72);size:12}
                }
                Txt {visible:!queueRow.hot;text:queue.upcoming===queueRow.row?Ui.t("下一首","Next"):Ui.time(queueRow.song.duration);numeric:queue.upcoming!==queueRow.row;color:Ui.alpha(queue.ink,.74);size:11}
                Btn {visible:queueRow.hot && !queueRow.selected;glyph:"list-start";flat:true;ink:queue.ink;tip:Ui.t("下一首播放","Play next");onClicked:App.playNext(queueRow.row)}
                Btn {
                    id:options;flat:true;ink:Ui.alpha(queue.ink,.86);glyph:"ellipsis"
                    function menu() {
                        const w=Ui.shell,i=queueRow.row
                        w.popup(this,[
                            w.act(Ui.t("下一首播放","Play next"),"list-start",()=>App.playNext(i),"",!queueRow.selected),
                            w.act(Ui.t("添加到歌单…","Add to playlist…"),"list-plus",()=>w.collect([queueRow.song.id]),"",queueRow.song.type==="file"),
                            w.act(Ui.t("上移","Move up"),"move-up",()=>App.move(i,i-1),"",i>0),
                            w.act(Ui.t("下移","Move down"),"move-down",()=>App.move(i,i+1),"",i<App.queueCount-1),
                            w.act(Ui.t("歌曲信息","Track details"),"info",()=>w.openDetails(queueRow.song),"",queueRow.song.type==="file"),
                            w.act(Ui.t("从队列移除","Remove from queue"),"list-minus",()=>App.remove(i))
                        ])
                    }
                    onClicked:menu()
                }
            }
        }
        Txt {anchors.centerIn:parent;visible:!tracks.count;color:queue.ink;text:queue.query?Ui.t("没有匹配的歌曲","No matching songs"):Ui.t("队列为空","Empty queue")}
    }
}

import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import Auralis

Box {
    id:side
    property int tab:0
    property bool showInputs:true
    property bool showSignals: height>590
    readonly property bool tight:height<580
    readonly property var entries:tab===0?App.queueCount:tab===1?App.history:App.markers
    function trackMenu(anchor,i) {
        let w=Ui.shell
        if(tab===2) {w.popup(anchor,[w.act(Ui.t("删除标记","Delete marker"),"trash-2",()=>App.deleteMark(i))]);return}
        if(tab!==0) return
        const track=App.queueItem(i)
        let rows=[
            w.act(Ui.t("播放","Play"),"play",()=>App.choose(i,true)),
            w.act(Ui.t("仅载入","Load without playing"),"file-audio",()=>App.choose(i,false)),
            w.act(Ui.t("下一首播放","Play next"),"list-plus",()=>App.playNext(i),"",i!==App.index),
            w.act(Ui.t("上移","Move up"),"arrow-up",()=>App.move(i,i-1),"",i>0),
            w.act(Ui.t("下移","Move down"),"arrow-down",()=>App.move(i,i+1),"",i<App.queueCount-1),{},
            w.act(Ui.t("指定为对比 A","Assign to A"),"arrow-left",()=>App.slotTrack(0,i),"",!Ui.live(track)),
            w.act(Ui.t("指定为对比 B","Assign to B"),"arrow-right",()=>App.slotTrack(1,i),"",!Ui.live(track))]
        if(track.type==="file")rows.push({},
            w.act(Ui.t("歌曲信息…","Track information…"),"info",()=>w.openDetails(track)),
            w.act(Ui.t("导入歌词…","Import lyrics…"),"file-text",()=>w.openLyrics(track)),
            w.act(Ui.t("提取封面…","Extract artwork…"),"image",()=>w.extractArt(track),"",!!App.artUrl(track)))
        if(track.type==="file") rows.push(w.act(Ui.t("在文件夹中显示","Show in folder"),"folder-open",()=>App.reveal(track.path)))
        rows.push({});rows.push(w.act(Ui.t("从队列移除","Remove from queue"),"x",()=>App.remove(i)))
        w.popup(anchor,rows)
    }
    function listMenu(anchor) {
        let w=Ui.shell
        let rows=[
            w.act(Ui.t("新建队列…","New queue…"),"list-plus",()=>w.openDialog("newList")),
            w.act(Ui.t("重命名队列…","Rename queue…"),"pen-line",()=>w.openDialog("renameList")),
            w.act(Ui.t("添加音频…","Append files…"),"file-plus",()=>w.openFiles(1)),
            w.act(Ui.t("导出列表…","Export playlist…"),"file-down",()=>w.saveAs("playlist","m3u8"))]
        if(App.playlists.length>1) {
            rows.push({})
            for(let i=0;i<App.playlists.length;++i) if(i!==App.listIndex)
                rows.push(w.act(Ui.t("复制到","Copy to")+" "+App.playlists[i],"copy",()=>App.listAction("copy",i,"")))
        }
        rows.push({})
        rows.push(w.act(Ui.t("清空队列","Clear queue"),"list-minus",()=>w.openDialog("clearQueue")))
        rows.push(w.act(Ui.t("删除队列","Delete queue"),"trash-2",()=>w.openDialog("removeList"),"",App.playlists.length>1))
        w.popup(anchor,rows)
    }
    component SourceItem:Btn {
        id:item
        property string suffix:""
        property bool current:false
        property string lead:""
        Layout.fillWidth:true
        Layout.leftMargin:6;Layout.rightMargin:6
        implicitHeight:side.tight?27:31
        flat:true;alignLeft:true
        active:current; iconSize:15
        contentItem:RowLayout {
            spacing:9;Item {Layout.preferredWidth:0}
            Icon {name:item.glyph;side:15;ink:item.current?Ui.accent:Ui.muted}
            Txt {Layout.fillWidth:true;text:item.text;color:item.current?Ui.accent:item.hovered?Ui.ink:Ui.text;size:12}
            Txt {visible:item.suffix!=="";text:item.suffix;size:10;color:Ui.dim;numeric:true}
            Item{Layout.preferredWidth:0}
        }
    }
    component Disclosure:Btn {
        id:fold
        property bool expanded:true
        flat:true;Layout.fillWidth:true;implicitHeight:32;corner:0
        contentItem:RowLayout {
            spacing:7;Item {Layout.preferredWidth:5}
            Txt {text:fold.text;strong:true;size:12;color:Ui.ink;Layout.fillWidth:true}
            Icon {name:fold.expanded?"chevron-down":"chevron-right";side:13}
            Item {Layout.preferredWidth:4}
        }
    }
    ColumnLayout {
        anchors.fill:parent;anchors.margins:1;spacing:0
        RowLayout {
            Layout.fillWidth:true;Layout.margins:10;spacing:6
            Btn {Layout.fillWidth:true;Layout.preferredHeight:32;primary:true;glyph:"folder-open";text:Ui.t("打开音频","Open audio");tip:"Ctrl+O";onClicked:Ui.shell.openFiles(4)}
            Btn {glyph:"folder-plus";implicitWidth:33;implicitHeight:32;tip:Ui.t("添加文件夹","Add folder");onClicked:Ui.shell.openFolder(1)}
            Btn {glyph:"plus";implicitWidth:31;implicitHeight:32;tip:Ui.t("添加到当前队列","Append to queue");onClicked:Ui.shell.openFiles(1)}
        }
        Line {Layout.fillWidth:true}
        RowLayout {
            spacing:0;Layout.fillWidth:true;Layout.leftMargin:6;Layout.rightMargin:6;Layout.preferredHeight:38
            Choice {Layout.fillWidth:true;flat:true;model:App.playlists;selectedIndex:App.listIndex;onActivated:i=>App.listAction("select",i,"")}
            Btn {flat:true;glyph:"ellipsis";tip:Ui.t("管理队列","Manage queues");onClicked:side.listMenu(this)}
        }
        RowLayout {
            Layout.fillWidth:true;Layout.leftMargin:9;Layout.rightMargin:9;Layout.bottomMargin:8;spacing:2
            Repeater {
                model:[Ui.t("队列","Queue"),Ui.t("历史","History"),Ui.t("标记","Marks")]
                delegate:Btn {
                    required property int index;required property string modelData
                    Layout.fillWidth:true;Layout.preferredWidth:1;implicitHeight:26;fontSize:11
                    text:modelData
                    flat:true;active:index===side.tab
                    onClicked:side.tab=index
                }
            }
        }
        Line {Layout.fillWidth:true}
        ListView {
            id:list
            Layout.fillWidth:true;Layout.fillHeight:true;Layout.minimumHeight:45
            model:side.entries
            clip:true;boundsBehavior:Flickable.StopAtBounds
            currentIndex:side.tab===0?App.index:-1
            highlightMoveDuration:0
            ScrollBar.vertical:ScrollBar{width:6}
            delegate:Item {
                id:row
                required property int index;required property var modelData
                readonly property var t:side.tab===0?(index<App.queueCount?App.queueItem(index):({})):(modelData||{})
                readonly property bool current:side.tab===0 && index===App.index
                readonly property bool upNext:side.tab===0 && index===App.queuedNext
                width:list.width;height:side.tight?45:50
                Rectangle {
                    anchors.fill:parent
                    color:row.current?Ui.tint:pointer.containsMouse?Ui.ctrl:"transparent"
                    Rectangle {visible:row.current;width:3;height:parent.height;color:Ui.accent}
                    RowLayout {
                        anchors.fill:parent;anchors.leftMargin:12;anchors.rightMargin:8;spacing:9
                        Item {
                            Layout.preferredWidth:18;Layout.preferredHeight:21
                            Icon {anchors.centerIn:parent;visible:side.tab===2 || row.current || row.upNext;name:row.upNext?"skip-forward":side.tab===2?"bookmark":App.status===1?"audio-lines":App.status===2?"pause":"file-audio";ink:Ui.accent;side:16}
                            Txt {visible:side.tab!==2 && !row.current && !row.upNext;anchors.centerIn:parent;text:(""+(row.index+1)).padStart(2,"0");numeric:true;size:11;color:Ui.dim}
                        }
                        ColumnLayout {
                            Layout.fillWidth:true;spacing:3
                            Txt {Layout.fillWidth:true;text:side.tab===2?row.t.label||"":Ui.title(row.t);size:12;color:row.current?Ui.accent:Ui.ink;strong:row.current}
                            Txt {Layout.fillWidth:true;size:10;color:row.t.missing?Ui.red:Ui.muted;
                                text:side.tab===2?Ui.time(row.t.from,true)+(row.t.to>row.t.from?" – "+Ui.time(row.t.to,true):""):side.tab===1?row.t.playedAt||"":row.t.missing?Ui.t("文件缺失","Missing file"):(row.t.format||"")+(row.t.rate?"  ·  "+Ui.sourceRate(row.t):"")}
                        }
                        Txt {visible:!pointer.containsMouse && !more.hovered && side.tab!==2;text:Ui.live(row.t)?"LIVE":Ui.time(row.t.duration);numeric:true;color:Ui.muted;size:10}
                        Item {visible:(pointer.containsMouse || more.hovered) && side.tab!==1;Layout.preferredWidth:20}
                    }
                }
                MouseArea {
                    id:pointer
                    anchors.fill:parent;hoverEnabled:true;acceptedButtons:Qt.LeftButton|Qt.RightButton
                    onClicked:mouse=>{
                        if(mouse.button===Qt.RightButton)side.trackMenu(more,row.index)
                        else if(side.tab===0 && !row.current) App.choose(row.index,false)
                        else if(side.tab===1)App.playHistory(row.index)
                        else if(side.tab===2) {App.seek(row.t.from);if(row.t.to>row.t.from)App.selectRange(row.t.from,row.t.to)}
                    }
                    onDoubleClicked:mouse=>{if(mouse.button===Qt.LeftButton && side.tab===0){App.play();if(App.prefs.openPlayer)Ui.shell.openListening()}}
                    Tip {visible:pointer.containsMouse && row.t.path!==undefined && row.t.type==="file";text:row.t.path||""}
                }
                Btn {
                    id:more
                    anchors.right:parent.right;anchors.rightMargin:4;anchors.verticalCenter:parent.verticalCenter
                    width:24;height:25;glyph:"ellipsis-vertical";iconSize:14;flat:true
                    opacity:side.tab!==1 && (pointer.containsMouse || hovered)?1:0;enabled:side.tab!==1
                    onClicked:side.trackMenu(this,row.index)
                }
            }
            Column {
                visible:list.count===0 && list.height>68;anchors.centerIn:parent;spacing:8
                Icon {name:side.tab===0?"list-music":side.tab===1?"history":"bookmark";side:22;anchors.horizontalCenter:parent.horizontalCenter;ink:Ui.dim}
                Txt {text:side.tab===0?Ui.t("拖放音频到此处","Drop audio here"):side.tab===1?Ui.t("暂无播放历史","No history yet"):Ui.t("按 M 添加标记","Press M to add a mark");color:Ui.dim;size:11}
            }
        }
        Line {Layout.fillWidth:true}
        RowLayout {
            Layout.fillWidth:true;Layout.leftMargin:12;Layout.rightMargin:7;Layout.preferredHeight:30
            Txt {Layout.fillWidth:true;text:list.count+Ui.t(" 项",list.count===1?" item":" items");size:11;color:Ui.dim}
            Btn {visible:side.tab===1 && list.count>0;flat:true;glyph:"trash-2";iconSize:13;implicitHeight:23;tip:Ui.t("清空历史","Clear history");onClicked:Ui.shell.openDialog("clearHistory")}
            Btn {visible:side.tab!==1;flat:true;glyph:side.tab===2?"bookmark-plus":"list-plus";iconSize:15;implicitHeight:23;tip:side.tab===2?Ui.t("添加标记","New marker"):Ui.t("新建队列","New queue");onClicked:Ui.shell.openDialog(side.tab===2?"marker":"newList")}
        }
        Line {Layout.fillWidth:true;color:Ui.rim}
        Disclosure {text:Ui.t("输入源","Inputs");expanded:side.showInputs;onClicked:side.showInputs=!side.showInputs}
        SourceItem {visible:side.showInputs;text:Ui.t("本地媒体库","Local library");glyph:"library";suffix:String(App.library.total);onClicked:Ui.shell.gotoPage(0)}
        SourceItem {visible:side.showInputs;text:Ui.t("网络音频流","Network stream");glyph:"radio";current:App.current.type==="stream";onClicked:Ui.shell.openDialog("stream")}
        SourceItem {visible:side.showInputs;text:Ui.t("麦克风与回环","Input & loopback");glyph:"mic";current:App.current.type==="capture";onClicked:Ui.shell.openDialog("input")}
        Item {Layout.preferredHeight:side.showInputs?6:0}
        Line {Layout.fillWidth:true;color:Ui.rim}
        Disclosure {text:Ui.t("测试信号","Test signals");expanded:side.showSignals;onClicked:side.showSignals=!side.showSignals}
        Repeater {
            model:App.signalsList
            delegate:SourceItem {
                required property int index;required property var modelData
                visible:side.showSignals && (index<4 || side.height>690)
                text:Ui.title(modelData)
                glyph:index===0?"audio-waveform":index===1?"waves":index===2?"chart-line":index===3?"audio-lines":"activity"
                current:App.current.id===modelData.id
                onClicked:App.loadSignal(index,false)
                onDoubleClicked:App.play()
            }
        }
        SourceItem {
            text:Ui.t("信号发生器","Signal generator");glyph:"sliders-horizontal";suffix:"→";onClicked:Ui.shell.gotoPage(7)
            Layout.bottomMargin:6
        }
    }
}

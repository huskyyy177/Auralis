import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import Auralis

FocusScope {
    id:page
    objectName:"listeningPage"
    property bool queueOpen:false
    property bool lyricsOnly:false
    property bool visualMode:false
    property bool waveform:false
    readonly property bool canVisualize:!!song.type && !App.compare.round && !Ui.dsdActive
    readonly property bool visualizing:canVisualize && (!hasLyrics || visualMode)
    readonly property bool previewNext:working && !queueOpen && !focused && !App.compare.listening &&
        !App.looping && App.plannedNext>=0 && App.plannedNext!==App.index && App.duration>0 &&
        App.duration-App.position<=Math.min(12,App.duration*.35)
    function toggleVisuals(){
        queueOpen=false
        if(searching)closeSearch()
        if(!canVisualize)return
        if(!hasLyrics)waveform=!waveform
        else {lyricsOnly=false;visualMode=!visualMode}
    }
    property bool searching:false
    property var lyricResults:[]
    property int match:0
    readonly property int found:searching && lyricResults.length?(lyricResults[match]??-1):-1
    function searchLyrics(){
        if(!hasLyrics)return
        queueOpen=false;visualMode=false;searching=true
        Qt.callLater(()=>{findLine.forceActiveFocus();findLine.selectAll()})
    }
    function closeSearch(){
        searching=false;findLine.clear();lyricResults=[];match=0;page.forceActiveFocus()
    }
    function result(direction) {
        if(lyricResults.length)match=(match+direction+lyricResults.length)%lyricResults.length
    }
    function jumpToMatch(){
        if(!lyricResults.length)return
        const cue=App.lyrics[found]
        if(cue && cue.time>=0){App.seek(cue.time-offset);closeSearch()}
        else if(cue)roll.locate(found)
    }
    onQueueOpenChanged:if(queueOpen && searching)closeSearch()
    Timer {
        id:searchDelay;interval:110
        onTriggered:{
            page.match=0
            page.lyricResults=page.searching?App.lyricMatches(findLine.text.trim()):[]
        }
    }
    readonly property bool panelActive:tuning.visible
    readonly property var song:App.current
    readonly property bool file:song.type==="file"
    readonly property bool live:Ui.live(song)
    readonly property bool hasLyrics:!!App.lyrics.length && !App.compare.round
    readonly property bool focused:lyricsOnly && hasLyrics && !queueOpen && !visualizing
    readonly property bool shortView:height<775
    readonly property bool small:width<1250 || shortView
    readonly property int inset:Math.round(Ui.clamp(width*.052,32,115))
    readonly property color ink:Ui.contrast?Ui.ink:Ui.light?"#121f2b":"#fafafa"
    readonly property color muted:Ui.alpha(ink,Ui.contrast?.94:.72)
    readonly property color accent:Ui.contrast?Ui.accent:Ui.light?Ui.accent:Ui.mix(Ui.accent,ink,.68)
    readonly property real offset:song.lyricOffset||0
    readonly property bool working:App.status===1 && !App.device.waiting
    readonly property string artist:song.artist||song.album?([song.artist,song.album].filter(Boolean).join("   /   ")):
        file?Ui.artist(song):song.type==="tone"?Ui.t("参考信号","Reference signal"):song.format||""
    readonly property string status:App.status===1 && App.device.blendProgress>0?Ui.t("交叉淡化","Crossfading"):App.status===1?(App.device.waiting?Ui.t("缓冲中","Buffering"):Ui.t("正在播放","Now playing")):
        App.status===2?Ui.t("已暂停","Paused"):Ui.t("待播放","Ready")
    function back() {
        if(searching)closeSearch()
        else if(queueOpen)queueOpen=false
        else if(focused)lyricsOnly=false
        else if(hasLyrics && visualMode)visualMode=false
        else Ui.shell.closeListening()
    }
    function more(anchor) {
        const w=Ui.shell
        const options=[
            w.act(Ui.t("打开音频…","Open audio…"),"folder-open",()=>w.openFiles(4),"Ctrl+O"),
            w.act(Ui.t("歌曲信息…","Track details…"),"info",()=>w.openDetails(song),"Alt+I",file),
            w.act(Ui.t("查看专辑","View album"),"album",()=>w.openAlbum(song),"A",file && !!song.album),
            w.act(Ui.t("添加到歌单…","Add to playlist…"),"list-plus",()=>w.collect([song.id]),"Ctrl+D",file),
            w.act(Ui.t("管理封面…","Artwork…"),"image",()=>w.openDialog("artwork",{entry:song,ids:[song.id]}),"",file),
            w.act(Ui.t("在文件夹中显示","Show in folder"),"folder",()=>App.reveal(song.path),"",file),{},
            w.act(Ui.t("播放工作台","Player workspace"),"audio-lines",()=>w.gotoPage(1),"Ctrl+Alt+2"),
            w.act(Ui.t("离线分析","Offline analysis"),"chart-area",()=>w.gotoPage(3),"Alt+4",!live),
            w.act(Ui.t("信号路径…","Signal path…"),"route",()=>w.openDialog("route")),
            w.act(Ui.t("音频输出…","Audio output…"),"headphones",()=>w.openSettings(1)),
            w.act(Ui.t("停止播放","Stop"),"square",()=>App.stop(),"S"),{},
            w.act(Ui.t("黑胶唱片","Vinyl"),App.prefs.playerArt===0?"check":"disc-3",()=>App.setting("playerArt",0)),
            w.act(Ui.t("方形封面","Album sleeve"),App.prefs.playerArt===1?"check":"album",()=>App.setting("playerArt",1)),
            w.act(Ui.t("旋转唱片","Spin vinyl"),App.prefs.spinCover?"check":"rotate-cw",()=>App.setting("spinCover",!App.prefs.spinCover),"",!App.prefs.playerArt),
            w.act(Ui.t("封面氛围背景","Artwork backdrop"),App.prefs.artBackdrop?"check":"palette",()=>App.setting("artBackdrop",!App.prefs.artBackdrop),"",!Ui.contrast),
            w.act(Ui.t("打开歌曲自动展开","Expand on open"),App.prefs.openPlayer?"check":"expand",()=>App.setting("openPlayer",!App.prefs.openPlayer))
        ]
        w.popup(anchor,options)
    }
    function timerMenu(anchor) {
        const w=Ui.shell
        const opts=[w.act(Ui.t("本曲结束后停止","Stop after this track"),App.sleepSeconds===-1?"check":"circle-stop",()=>App.sleepAfter(-1),"",!!song.type && !live && !App.compare.listening)]
        for(const m of [10,20,30,45,60,90])opts.push(w.act(m+Ui.t(" 分钟后暂停"," min until pause"),"moon",()=>App.sleepAfter(m)))
        opts.push({},w.act(Ui.t("关闭定时","Cancel timer"),"x",()=>App.sleepAfter(0),"",App.sleepSeconds!==0))
        w.popup(anchor,opts)
    }
    function adjust(delta) {
        if(file && hasLyrics)App.setLyricOffset(song.id,Math.round((offset+delta)*100)/100)
    }
    onHasLyricsChanged:if(!hasLyrics)lyricsOnly=false
    Connections {
        target:App
        function onCompareChanged(){if(App.compare.round)page.queueOpen=false}
        function onLyricsChanged(){if(page.searching)page.closeSearch()}
    }
    Shortcut {sequence:"Ctrl+Shift+F";enabled:!Ui.shell.popupActive && page.hasLyrics;onActivated:page.searchLyrics()}
    Shortcut {sequence:"Ctrl+F";enabled:!Ui.shell.popupActive && !App.compare.round;onActivated:{page.queueOpen=true;Qt.callLater(songQueue.focusSearch)}}
    Shortcut {sequence:"L";enabled:!Ui.shell.controlsFocus && !Ui.shell.popupActive && page.hasLyrics;onActivated:{page.queueOpen=false;page.visualMode=false;page.lyricsOnly=!page.lyricsOnly}}
    Shortcut {sequence:"V";enabled:!Ui.shell.controlsFocus && !Ui.shell.popupActive && page.canVisualize;onActivated:page.toggleVisuals()}
    Shortcut {sequence:"A";enabled:!Ui.shell.controlsFocus && !Ui.shell.popupActive && page.file && !!page.song.album && !App.compare.round;onActivated:Ui.shell.openAlbum(page.song)}
    Shortcut {sequence:"Q";enabled:!Ui.shell.controlsFocus && !Ui.shell.popupActive && !App.compare.round;onActivated:page.queueOpen=!page.queueOpen}
    Shortcut {sequence:"Up";enabled:!Ui.shell.controlsFocus && !Ui.shell.popupActive && !Ui.dsdActive;onActivated:App.setting("volume",Math.min(0,App.prefs.volume+1))}
    Shortcut {sequence:"Down";enabled:!Ui.shell.controlsFocus && !Ui.shell.popupActive && !Ui.dsdActive;onActivated:App.setting("volume",Math.max(-80,App.prefs.volume-1))}
    Shortcut {sequence:"Ctrl+Up";enabled:!Ui.shell.popupActive && page.hasLyrics;onActivated:page.adjust(.1)}
    Shortcut {sequence:"Ctrl+Down";enabled:!Ui.shell.popupActive && page.hasLyrics;onActivated:page.adjust(-.1)}
    component KeyButton:Btn {
        flat:true;implicitHeight:38;corner:19;implicitWidth:text?contentItem.implicitWidth+20:38
        iconSize:19
        ink:active? page.accent:hovered?page.ink:Ui.alpha(page.ink,.83)
        back:down?Ui.alpha(page.ink,.17):hovered || active?Ui.alpha(page.ink,.10):"transparent"
    }
    component CollectionLink:Txt {
        required property int groupIndex
        size:page.small?14:16
        color:hot.hovered?page.ink:page.muted
        font.underline:hot.hovered
        visible:!!text
        HoverHandler {id:hot;cursorShape:Qt.PointingHandCursor}
        TapHandler {onTapped:if(parent.groupIndex===2)Ui.shell.openAlbum(page.song);else Ui.shell.browseCollection(parent.groupIndex,parent.text)}
        Tip {visible:hot.hovered;text:(parent.groupIndex===1?Ui.t("查看歌手","Browse artist"):Ui.t("查看专辑","Browse album"))+"   ·   "+parent.text}
    }
    Rectangle {anchors.fill:parent;color:Ui.contrast || Ui.black?Ui.bg:Ui.light?"#e9edf0":"#10151f"}
    Image {
        visible:App.prefs.artBackdrop && !Ui.contrast
        anchors.fill:parent;source:visible?Ui.playerArt("ambient"):""
        sourceSize:Qt.size(96,96)
        asynchronous:true;fillMode:Image.Stretch;retainWhileLoading:true
        opacity:Ui.black?.28:Ui.light?.41:.66
    }
    Rectangle {
        anchors.fill:parent;visible:!Ui.contrast
        gradient:Gradient {
            GradientStop {position:0;color:Ui.light?"#6cf5f6fb":"#6007111c"}
            GradientStop {position:.48;color:Ui.light?"#62f2f6fa":"#6207121c"}
            GradientStop {position:1;color:Ui.light?"#b5f9fcff":"#cd070c13"}
        }
    }
    Rectangle {
        anchors.fill:parent;visible:!Ui.contrast
        gradient:Gradient {
            orientation:Gradient.Horizontal
            GradientStop {position:0;color:"transparent"}
            GradientStop {position:.83;color:Ui.light?"#30f2f6fa":"#34040b16"}
        }
    }
    Item {
        id:body
        anchors.fill:parent
        opacity:0
        Component.onCompleted:enter.start()
        NumberAnimation {id:enter;target:body;property:"opacity";to:1;duration:Ui.contrast?0:250;easing.type:Easing.OutCubic}
        Item {
            id:top
            anchors.top:parent.top;anchors.left:parent.left;anchors.right:parent.right
            height:page.shortView?68:86
            Row {
                anchors.left:parent.left;anchors.leftMargin:page.inset*.55;anchors.verticalCenter:parent.verticalCenter;spacing:16
                KeyButton {
                    glyph:"chevron-down";iconSize:24;back:Ui.alpha(page.ink,hovered?.17:.09)
                    tip:Ui.t("收起播放页","Collapse player")+"  Esc"
                    onClicked:Ui.shell.closeListening()
                }
                Row {
                    anchors.verticalCenter:parent.verticalCenter;spacing:10
                    Image {source:"qrc:/assets/brand.png";sourceSize:Qt.size(64,64);width:23;height:23;anchors.verticalCenter:parent.verticalCenter}
                    Txt {text:Qt.application.name;size:16;strong:true;font.family:Ui.latin;color:page.ink;anchors.verticalCenter:parent.verticalCenter}
                    Rectangle {width:1;height:14;color:Ui.alpha(page.ink,.28);anchors.verticalCenter:parent.verticalCenter}
                    Txt {text:page.status;size:12;color:page.muted;anchors.verticalCenter:parent.verticalCenter}
                }
            }
            Row {
                anchors.right:parent.right;anchors.rightMargin:page.inset*.55;anchors.verticalCenter:parent.verticalCenter;spacing:8
                KeyButton {
                    visible:page.canVisualize;active:page.visualizing && !page.queueOpen
                    glyph:"audio-lines";tip:(page.hasLyrics && page.visualizing?Ui.t("显示歌词","Show lyrics"):
                        !page.hasLyrics && !page.waveform?Ui.t("显示波形","Show waveform"):Ui.t("显示频谱","Show spectrum"))+"  V"
                    onClicked:page.toggleVisuals()
                }
                KeyButton {glyph:"panels-top-left";tip:Ui.t("迷你播放器","Mini player")+"  Ctrl+Shift+M";onClicked:Ui.shell.openMini()}
                KeyButton {glyph:"align-justify";tip:Ui.t("桌面歌词","Desktop lyrics")+"  Ctrl+Shift+L";onClicked:Ui.shell.openMini(true)}
                KeyButton {glyph:Ui.shell.fullScreenMode?"minimize-2":"maximize";tip:Ui.t("全屏","Full screen")+"  F11";onClicked:Ui.shell.toggleFullscreen()}
                KeyButton {glyph:"ellipsis";tip:Ui.t("更多选项","More");onClicked:page.more(this)}
            }
            Txt {
                visible:page.focused;width:Math.max(100,Math.min(parent.width*.43,parent.width-565))
                anchors.centerIn:parent;horizontalAlignment:Text.AlignHCenter
                text:Ui.title(page.song)+"   ·   "+page.artist;size:15;color:page.ink;strong:true
            }
            Rectangle {
                id:upcoming;objectName:"songUpNext"
                anchors.centerIn:parent;height:46;radius:23
                width:Math.max(120,Math.min(385,parent.width-589))
                opacity:page.previewNext && parent.width>790?1:0
                visible:opacity>0 && !!entry.type && !App.compare.round && !page.focused
                Behavior on opacity {NumberAnimation{duration:Ui.contrast?0:210}}
                color:Ui.alpha(page.ink,upNextHover.hovered?.15:.07)
                readonly property var entry:{
                    const rev=songQueue.revision
                    return App.plannedNext>=0 && App.status && !App.compare.round?App.queueItem(App.plannedNext):({})
                }
                RowLayout {
                    anchors.fill:parent;anchors.leftMargin:7;anchors.rightMargin:16;spacing:10
                    Artwork {Layout.preferredWidth:32;Layout.preferredHeight:32;entry:upcoming.entry;radius:5}
                    Txt {text:Ui.t("下一首","Up next");color:page.muted;size:12}
                    Txt {Layout.fillWidth:true;text:Ui.title(upcoming.entry);color:page.ink;strong:true;size:13}
                    Icon {name:"list-music";side:16;ink:page.ink}
                }
                HoverHandler {id:upNextHover;cursorShape:Qt.PointingHandCursor}
                TapHandler {enabled:page.previewNext;onTapped:page.queueOpen=true}
            }
        }
        Item {
            id:stage
            anchors.top:top.bottom;anchors.bottom:controls.top
            anchors.left:parent.left;anchors.right:parent.right
            anchors.leftMargin:page.inset;anchors.rightMargin:page.inset
            Item {
                id:coverArea
                width:parent.width*.47;height:parent.height
                visible:!page.focused
                Column {
                    anchors.centerIn:parent;anchors.verticalCenterOffset:page.shortView?-2:-8
                    width:parent.width;spacing:page.shortView?24:Math.min(46,stage.height*.058)
                    Turntable {
                        id:disc;anchors.horizontalCenter:parent.horizontalCenter
                        width:Math.max(100,Math.min(parent.width*.82,stage.height*.68,stage.height-metadata.height-parent.spacing-28,625))
                        height:width
                        MouseArea {
                            anchors.fill:parent;cursorShape:Qt.PointingHandCursor
                            onClicked:if(!page.song.type)Ui.shell.openFiles(4);else App.toggle()
                            acceptedButtons:Qt.LeftButton
                            hoverEnabled:true
                            Tip {visible:parent.containsMouse;text:Ui.t("播放 / 暂停","Play / pause")+"  Space"}
                        }
                    }
                    Column {
                        id:metadata
                        width:parent.width;spacing:page.shortView?6:9
                        Row {
                            anchors.horizontalCenter:parent.horizontalCenter;spacing:12
                            Txt {
                                width:Math.min(implicitWidth,metadata.width-74);text:Ui.title(page.song)
                                size:page.small?24:31;strong:true;font.weight:Font.Bold;color:page.ink
                                anchors.verticalCenter:parent.verticalCenter
                                HoverHandler {id:overSong;cursorShape:page.file?Qt.PointingHandCursor:Qt.ArrowCursor}
                                TapHandler {enabled:page.file;onTapped:Ui.shell.openDetails(page.song)}
                                Tip {visible:overSong.hovered && parent.truncated;text:parent.text}
                            }
                            KeyButton {
                                visible:page.file;anchors.verticalCenter:parent.verticalCenter
                                glyph:"heart";iconSize:23;filled:!!page.song.liked
                                ink:filled?(Ui.light?"#c63054":"#ff8b9b"):page.muted
                                tip:filled?Ui.t("取消喜欢","Remove from liked songs"):Ui.t("我喜欢","Like song")
                                onClicked:App.library.like(page.song.id,!filled)
                            }
                        }
                        Row {
                            readonly property bool links:page.file && !!(page.song.artist || page.song.album)
                            readonly property bool both:!!(page.song.artist && page.song.album)
                            anchors.horizontalCenter:parent.horizontalCenter;spacing:11
                            CollectionLink {
                                groupIndex:1;text:parent.links?page.song.artist||"":""
                                width:Math.min(implicitWidth,parent.both?metadata.width*.47-16:metadata.width-10)
                            }
                            Txt {visible:parent.links && parent.both;text:"/";color:page.muted;size:page.small?14:16}
                            CollectionLink {
                                groupIndex:2;text:parent.links?page.song.album||"":""
                                width:Math.min(implicitWidth,parent.both?metadata.width*.53-16:metadata.width-10)
                            }
                            Txt {
                                visible:!parent.links;text:page.artist;width:Math.min(implicitWidth,metadata.width-10)
                                size:page.small?14:16;color:page.muted
                            }
                        }
                        Txt {
                            width:parent.width;text:Ui.dsdActive?Ui.dsdOutput+"   ·   "+Ui.sourceRate(page.song):Ui.format(page.song)
                            horizontalAlignment:Text.AlignHCenter;size:11
                            color:Ui.alpha(page.ink,Ui.contrast?.9:.6);visible:!!text
                            MouseArea {anchors.fill:parent;cursorShape:Qt.PointingHandCursor;onClicked:Ui.shell.openDialog("route")}
                        }
                    }
                }
            }
            Item {
                id:right
                anchors.right:parent.right
                anchors.rightMargin:page.focused?(parent.width-width)/2:0
                height:parent.height
                width:page.focused?Math.min(parent.width*.9,1180):parent.width*.52
                SongQueue {
                    id:songQueue
                    anchors.fill:parent;anchors.topMargin:14;anchors.bottomMargin:20;anchors.leftMargin:right.width*.08;anchors.rightMargin:right.width*.05
                    visible:page.queueOpen && !App.compare.round;ink:page.ink;accent:page.accent
                }
                LyricRoll {
                    id:roll
                    foundLine:page.found;showingSearch:page.searching
                    anchors.fill:parent;anchors.topMargin:9;anchors.bottomMargin:lyricTools.height+14
                    visible:page.hasLyrics && !page.queueOpen && !page.visualizing;ink:page.ink;highlight:page.accent
                    centered:page.focused || App.prefs.lyricCenter
                    typeSize:Math.min(App.prefs.lyricSize+(page.focused?5:0),page.small && !page.focused?32:48)
                }
                RowLayout {
                    visible:page.searching && roll.visible
                    anchors.bottom:parent.bottom;anchors.bottomMargin:page.shortView?4:12
                    anchors.left:parent.left;anchors.leftMargin:roll.gutter
                    anchors.right:parent.right;anchors.rightMargin:12;spacing:4
                    Field {
                        id:findLine;objectName:"lyricSearch";glyph:"search";canClear:true;maximumLength:160
                        placeholderText:Ui.t("查找原文或翻译","Find lyrics or translation")
                        Layout.fillWidth:true;Layout.minimumWidth:90
                        onTextChanged:searchDelay.restart()
                        onAccepted:{
                            if(searchDelay.running){searchDelay.stop();page.match=0;page.lyricResults=App.lyricMatches(text.trim())}
                            page.jumpToMatch()
                        }
                        Keys.onEscapePressed:page.closeSearch()
                        Keys.onDownPressed:page.result(1)
                        Keys.onUpPressed:page.result(-1)
                    }
                    Txt {text:(page.found>=0?page.match+1:0)+" / "+page.lyricResults.length;size:11;numeric:true;color:page.muted}
                    KeyButton {glyph:"chevron-up";iconSize:16;enabled:page.lyricResults.length>1;onClicked:page.result(-1);tip:Ui.t("上一个","Previous match")}
                    KeyButton {glyph:"chevron-down";iconSize:16;enabled:page.lyricResults.length>1;onClicked:page.result(1);tip:Ui.t("下一个","Next match")}
                    KeyButton {glyph:"crosshair";iconSize:17;enabled:page.found>=0;tip:Ui.t("定位这句","Go to line")+"  Enter";onClicked:page.jumpToMatch()}
                    KeyButton {glyph:"x";iconSize:16;tip:Ui.t("关闭查找","Close search")+"  Esc";onClicked:page.closeSearch()}
                }
                Row {
                    id:lyricTools
                    anchors.bottom:parent.bottom;anchors.bottomMargin:page.shortView?3:12
                    x:roll.centered?(parent.width-width)*.5:roll.gutter-9;spacing:5
                    visible:roll.visible && !page.searching
                    KeyButton {
                        glyph:page.focused?"columns-2":"expand";iconSize:16
                        tip:(page.focused?Ui.t("显示封面","Show artwork"):Ui.t("歌词独显","Lyrics only"))+"  L"
                        onClicked:page.lyricsOnly=!page.lyricsOnly
                    }
                    KeyButton {glyph:"search";iconSize:16;tip:Ui.t("查找歌词","Find lyrics")+"  Ctrl+Shift+F";onClicked:page.searchLyrics()}
                    KeyButton {glyph:"sliders-horizontal";iconSize:16;tip:Ui.t("歌词设置","Lyrics settings");onClicked:tuning.open()}
                    KeyButton {glyph:"file-text";iconSize:16;tip:Ui.t("导入歌词","Import lyrics");enabled:page.file;onClicked:Ui.shell.openLyrics(page.song)}
                    KeyButton {glyph:"pen-line";iconSize:16;tip:Ui.t("编辑歌词和时间轴","Edit lyrics and timing");enabled:page.file && !App.compare.listening;onClicked:Ui.shell.editLyrics()}
                    KeyButton {glyph:"clipboard-copy";iconSize:16;tip:Ui.t("复制当前行","Copy current line");enabled:Ui.lyricIndex>=0;onClicked:App.copyText(Ui.currentLyric.text||"")}
                    Txt {
                        visible:page.offset!==0 || !roll.timed;anchors.verticalCenter:parent.verticalCenter
                        text:!roll.timed?Ui.t("纯文本","Plain text"):(page.offset>0?"+":"")+Ui.fmt(page.offset,2)+" s"
                        color:page.muted;size:11
                    }
                }
                ColumnLayout {
                    anchors.centerIn:parent
                    visible:(!page.hasLyrics || page.visualizing) && !page.queueOpen
                    width:parent.width*.83;spacing:page.shortView?12:19
                    Txt {
                        visible:!page.canVisualize
                        Layout.fillWidth:true;strong:true;size:page.shortView?22:27;color:page.ink
                        text:App.compare.round?Ui.t("盲听进行中","Blind listening"):Ui.dsdActive?Ui.dsdOutput:Ui.title(page.song)
                        wrapMode:Text.Wrap;elide:Text.ElideNone;maximumLineCount:2
                    }
                    Row {
                        visible:page.visualizing
                        spacing:8;Layout.alignment:Qt.AlignHCenter
                        KeyButton {glyph:"audio-lines";text:Ui.t("频谱","Spectrum");active:!page.waveform;onClicked:page.waveform=false}
                        KeyButton {glyph:"audio-waveform";text:Ui.t("波形","Waveform");active:page.waveform;onClicked:page.waveform=true}
                        KeyButton {visible:page.hasLyrics;glyph:"align-justify";text:Ui.t("歌词","Lyrics");onClicked:page.visualMode=false}
                    }
                    SignalPlot {
                        id:visual;objectName:"songVisualizer"
                        Layout.fillWidth:true;Layout.preferredHeight:Math.max(78,Math.min(295,stage.height*.39))
                        visible:page.visualizing;kind:page.waveform?"tiny":"musicBars"
                        Txt {
                            anchors.centerIn:parent
                            visible:!visual.hasData
                            text:App.device.waiting?Ui.t("缓冲中…","Buffering…"):Ui.t("等待音频信号","Waiting for audio")
                            color:page.muted;size:14
                        }
                    }
                    Txt {
                        visible:page.file && !page.hasLyrics && !App.compare.round
                        Layout.fillWidth:true;wrapMode:Text.Wrap;elide:Text.ElideNone;horizontalAlignment:Text.AlignHCenter
                        color:page.muted;size:13;lineHeight:1.4
                        text:Ui.t("暂无歌词，拖入文件即可同步。","No lyrics yet. Drop a lyric file here to sync.")
                    }
                    RowLayout {
                        visible:!App.compare.round && !page.hasLyrics
                        Layout.alignment:Qt.AlignHCenter;spacing:8
                        Btn {
                            visible:!page.live
                            primary:true;glyph:page.file?"file-text":"folder-open";corner:18;implicitHeight:36
                            text:page.file?Ui.t("导入歌词","Import lyrics"):Ui.t("打开歌曲","Open music")
                            tip:page.file?Ui.t("支持 LRC、TTML、YRC、SRT、VTT 和 TXT","LRC, TTML, YRC, SRT, VTT or TXT"):""
                            onClicked:if(page.file)Ui.shell.openLyrics(page.song);else Ui.shell.openFiles(4)
                        }
                        KeyButton {visible:page.file;glyph:"pen-line";tip:Ui.t("编辑歌词","Edit lyrics");text:page.small?"":tip;enabled:!App.compare.listening;onClicked:Ui.shell.editLyrics()}
                        /*@full*/KeyButton {visible:page.file;glyph:"languages";tip:Ui.t("本地转录","Transcribe");text:page.small?"":tip;onClicked:Ui.shell.openAi(page.song,5)}/*@end*/
                        KeyButton {visible:!!page.song.type && !page.file;glyph:"activity";text:Ui.t("实时分析","Live analysis");onClicked:Ui.shell.gotoPage(2)}
                    }
                }
            }
        }
        Item {
            id:controls
            anchors.bottom:parent.bottom;anchors.left:parent.left;anchors.right:parent.right
            anchors.leftMargin:page.inset;anchors.rightMargin:page.inset
            height:page.shortView?118:Math.min(164,page.height*.17)
            SongProgress {
                id:progress;anchors.left:parent.left;anchors.right:parent.right;anchors.top:parent.top
                ink:page.ink;tint:page.ink
            }
            Item {
                anchors.top:progress.bottom;anchors.left:parent.left;anchors.right:parent.right;anchors.bottom:parent.bottom
                anchors.bottomMargin:page.shortView?12:24
                Row {
                    anchors.left:parent.left;anchors.verticalCenter:parent.verticalCenter;spacing:page.small?4:12
                    KeyButton {
                        glyph:"moon";active:App.sleepSeconds!==0
                        text:App.sleepSeconds===-1?Ui.t("曲末","End"):App.sleepSeconds>0?Ui.time(App.sleepSeconds):""
                        tip:Ui.t("定时关闭","Sleep timer");onClicked:page.timerMenu(this)
                    }
                    KeyButton {
                        visible:!Ui.dsdActive && !page.live;text:Ui.fmt(App.prefs.speed,2)+"×";fontSize:14
                        active:App.prefs.speed!==1 || App.prefs.pitch!==0;tip:Ui.t("变速与变调","Speed and pitch")
                        onClicked:Ui.shell.openDialog("speed")
                    }
                    KeyButton {text:"A–B";fontSize:13;active:App.looping;enabled:App.duration>0;tip:Ui.t("区间循环","Loop range");onClicked:Ui.shell.showLoopMenu(this)}
                    KeyButton {visible:!page.small;glyph:"bookmark-plus";tip:Ui.t("添加标记","Add marker");enabled:App.duration>0;onClicked:Ui.shell.openDialog("marker")}
                }
                Row {
                    anchors.centerIn:parent;spacing:page.small?17:28
                    KeyButton {
                        glyph:"shuffle";active:App.prefs.mode===3;anchors.verticalCenter:parent.verticalCenter
                        tip:Ui.t("随机播放","Shuffle");onClicked:App.setting("mode",active?0:3)
                    }
                    KeyButton {glyph:"skip-back";filled:true;iconSize:26;ink:page.ink;anchors.verticalCenter:parent.verticalCenter;tip:Ui.t("上一首","Previous");onClicked:App.next(-1)}
                    Btn {
                        glyph:App.status===1?"pause":"play";filled:true;iconSize:page.shortView?26:31
                        implicitHeight:page.shortView?56:66;implicitWidth:implicitHeight;corner:height*.5;outline:false
                        ink:Ui.light?"#f4f8fc":"#101925";back:page.ink
                        scale:down?.95:hovered?1.06:1;Behavior on scale{NumberAnimation{duration:140}}
                        tip:Ui.t("播放 / 暂停","Play / pause")+"  Space"
                        onClicked:if(!page.song.type)Ui.shell.openFiles(4);else App.toggle()
                    }
                    KeyButton {glyph:"skip-forward";filled:true;iconSize:26;ink:page.ink;anchors.verticalCenter:parent.verticalCenter;tip:Ui.t("下一首","Next");onClicked:App.next(1)}
                    KeyButton {
                        anchors.verticalCenter:parent.verticalCenter
                        glyph:App.prefs.mode===2?"repeat-1":"repeat";active:App.prefs.mode===1 || App.prefs.mode===2
                        tip:Ui.modes[App.prefs.mode];onClicked:Ui.shell.showModeMenu(this)
                    }
                }
                Row {
                    anchors.right:parent.right;anchors.verticalCenter:parent.verticalCenter;spacing:page.small?5:12
                    KeyButton {
                        glyph:App.prefs.mute || !Ui.dsdActive && App.prefs.volume<=-80?"volume-x":"volume-2"
                        tip:Ui.t("静音","Mute");active:App.prefs.mute;onClicked:App.setting("mute",!App.prefs.mute)
                    }
                    Slide {
                        visible:!Ui.dsdActive;anchors.verticalCenter:parent.verticalCenter
                        width:page.small?77:106;from:-80;to:0;stepSize:.5;compact:true
                        value:App.prefs.volume;tint:App.prefs.mute?page.muted:page.ink
                        onMoved:App.setting("volume",value)
                        Tip {visible:parent.hovered || parent.pressed;text:Ui.db(App.prefs.volume)+" dB";delay:120}
                    }
                    KeyButton {visible:Ui.dsdActive;glyph:"shield-check";text:"DAC";onClicked:Ui.shell.openSettings(7)}
                    KeyButton {
                        visible:!App.compare.round;active:page.queueOpen;glyph:"list-music";text:String(App.queueCount)
                        tip:Ui.t("播放队列","Queue")+"  Q"
                        onClicked:page.queueOpen=!page.queueOpen
                    }
                }
            }
        }
    }
    Sheet {
        id:tuning
        heading:Ui.t("歌词设置","Lyrics settings");glyph:"sliders-horizontal";width:465;height:388
        ColumnLayout {
            anchors.fill:parent;anchors.margins:20;spacing:13
            RowLayout {
                Layout.fillWidth:true;spacing:12
                Txt {text:Ui.t("字号","Font size");Layout.fillWidth:true}
                Slide {from:16;to:42;stepSize:1;Layout.preferredWidth:205;value:App.prefs.lyricSize;onMoved:App.setting("lyricSize",value)}
                Txt {text:App.prefs.lyricSize;numeric:true;Layout.preferredWidth:24}
            }
            FormLine {label:Ui.t("歌词居中","Center lyrics");Toggle {checked:App.prefs.lyricCenter;onToggled:App.setting("lyricCenter",checked)}}
            FormLine {label:Ui.t("显示同时间的译文","Show translations");Toggle {checked:App.prefs.lyricTranslation;onToggled:App.setting("lyricTranslation",checked)}}
            Line {Layout.fillWidth:true}
            RowLayout {
                Layout.fillWidth:true;spacing:6;enabled:roll.timed
                Txt {text:Ui.t("本曲偏移","Track offset");Layout.fillWidth:true}
                Btn {text:Ui.t("延后","Later");glyph:"minus";onClicked:page.adjust(-.1)}
                Num {value:page.offset;minimum:-30;maximum:30;step:.1;decimals:2;suffix:"s";onEdited:n=>App.setLyricOffset(page.song.id,n)}
                Btn {text:Ui.t("提前","Earlier");glyph:"plus";onClicked:page.adjust(.1)}
                Btn {flat:true;glyph:"rotate-ccw";tip:Ui.t("重置","Reset");onClicked:App.setLyricOffset(page.song.id,0)}
            }
            Txt {text:Ui.t("正值让歌词提前显示。Ctrl + ↑ / ↓ 每次微调 0.1 秒。","Positive values show lyrics earlier. Ctrl + ↑ / ↓ adjusts by 0.1 s.");size:11;color:Ui.muted;Layout.fillWidth:true}
            Txt {text:App.lyricSource||Ui.t("内嵌歌词","Embedded lyrics");color:Ui.muted;Layout.fillWidth:true}
            RowLayout {
                Btn {text:Ui.t("导入歌词","Import lyrics");glyph:"file-text";enabled:page.file;onClicked:{tuning.close();Ui.shell.openLyrics(page.song)}}
                Btn {text:Ui.t("恢复自动匹配","Use automatic");visible:!!page.song.lyricName;onClicked:{tuning.close();App.clearLyrics(page.song.id)}}
                Item {Layout.fillWidth:true}
                Btn {primary:true;text:Ui.t("完成","Done");onClicked:tuning.close()}
            }
        }
    }
}

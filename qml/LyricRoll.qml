import QtQuick
import QtQuick.Controls
import Auralis

Item {
    id:roll
    property color ink:Ui.ink
    property color highlight:Ui.accent
    property int typeSize:App.prefs.lyricSize||26
    property bool centered:App.prefs.lyricCenter
    property bool compact:false
    property int foundLine:-1
    property bool showingSearch:false
    function locate(index) {
        if(index<0 || index>=list.count)return
        scroll.stop();resume.stop();browsing=true
        list.positionViewAtIndex(index,ListView.Center)
    }
    function lineMenu(anchor,i) {
        const w=Ui.shell,cue=App.lyrics[i],id=track
        if(!cue || App.compare.round)return
        const start=Math.max(0,cue.time-offset)
        const end=Math.min(App.duration,Math.max(start,(cue.end??App.lyrics[i+1]?.time??(App.duration+offset))-offset))
        const valid=cue.time>=0 && end>start && !App.compare.listening
        const same=()=>id===roll.track && !App.compare.round
        const items=[
            w.act(Ui.t("从这句播放","Play from here"),"play",()=>{if(same()){App.seek(start);App.play();bringBack()}},"",valid),
            w.act(Ui.t("单句循环","Loop this line"),"repeat-1",()=>{if(same()){App.setLoop(start,end,true);bringBack()}},"",valid),
            w.act(Ui.t("将开头设为 A 点","Set start as A"),"flag",()=>{if(same())App.setLoop(start,App.loopB,false)},"",valid),
            w.act(Ui.t("将结尾设为 B 点并循环","Set end as B and loop"),"repeat",()=>{if(same())App.setLoop(App.loopA,end,true)},"",valid && App.loopA>=0 && end>App.loopA),
            w.act(Ui.t("取消区间循环","Clear loop"),"x",()=>{if(same())App.setLoop(-1,-1,false)},"",App.looping),
            {},
            w.act(Ui.t("将这句存为标记","Bookmark this line"),"bookmark-plus",()=>{if(same())App.mark(start,end,cue.text.slice(0,160))},"",valid),
            w.act(Ui.t("复制歌词","Copy line"),"clipboard-copy",()=>App.copyText(cue.text))
        ]
        if(cue.translation)items.push(w.act(Ui.t("复制原文和翻译","Copy with translation"),"copy",()=>App.copyText(cue.text+"\n"+cue.translation)))
        w.popup(anchor,items)
    }
    onFoundLineChanged:if(foundLine>=0)Qt.callLater(locate,foundLine)
    onShowingSearchChanged:if(!showingSearch)bringBack()
    readonly property int line:Ui.lyricIndex
    readonly property int focusLine:{
        const currentOffset=offset,model=App.lyrics
        return line>=0?line:timed && visible?App.lyricAt(App.position,true):-1
    }
    readonly property real offset:App.current.lyricOffset||0
    readonly property bool timed:!!App.lyrics.length && App.lyrics[App.lyrics.length-1].time>=0
    readonly property int pixelSize:Math.round(Ui.px(typeSize))
    readonly property int gutter:compact?26:Math.min(64,width*.108)
    readonly property string track:App.current.id||""
    readonly property bool showTranslation:App.prefs.lyricTranslation
    property bool browsing:false
    property int lastLine:-1
    objectName:compact?"workspaceLyrics":"immersiveLyrics"
    function centerError() {
        const row=list.itemAtIndex(Math.max(0,focusLine>=0?focusLine:lastLine))
        return row?row.y+row.height*.5-list.height*.5-list.contentY:1e6
    }
    function bringBack() {
        resume.stop()
        browsing=false
        follow(true)
    }
    function browse() {
        scroll.stop()
        if(!timed)return
        browsing=true
        if(showingSearch)return
        resume.restart()
    }
    function follow(animate) {
        if(browsing || !visible || !list.count || !timed || list.height<1)return
        const n=Math.max(0,focusLine>=0?focusLine:lastLine)
        if(n>=list.count)return
        let item=list.itemAtIndex(n)
        if(!item || !animate || Math.abs(item.y-list.contentY)>list.height*1.6) {
            scroll.stop()
            list.positionViewAtIndex(n,ListView.Center)
            item=list.itemAtIndex(n)
            animate=false
        }
        if(!item)return
        const target=item.y+item.height*.5-list.height*.5
        scroll.stop()
        if(!animate || Ui.contrast || Math.abs(target-list.contentY)<1)list.contentY=target
        else {
            scroll.from=list.contentY;scroll.to=target
            scroll.duration=Math.round(Ui.clamp(250+Math.abs(target-list.contentY)*1.12,270,560))
            scroll.start()
        }
        lastLine=n
    }
    function align(){if(!browsing && !scroll.running)layoutDelay.restart()}
    Timer {
        id:layoutDelay;interval:44
        onTriggered:{
            if(!roll.timed || !list.count || !roll.visible || roll.browsing || scroll.running)return
            list.forceLayout()
            if(Math.abs(roll.centerError())>1)roll.follow(false)
        }
    }
    function resetPosition() {
        scroll.stop();resume.stop();browsing=false;lastLine=-1
        list.positionViewAtBeginning()
        Qt.callLater(align)
    }
    onTrackChanged:Qt.callLater(resetPosition)
    onFocusLineChanged:if(focusLine>=0)Qt.callLater(follow,true)
    onVisibleChanged:if(visible)Qt.callLater(align)
    onWidthChanged:Qt.callLater(align)
    onHeightChanged:Qt.callLater(align)
    onPixelSizeChanged:Qt.callLater(align)
    onShowTranslationChanged:Qt.callLater(align)
    Connections {target:App;function onLyricsChanged(){Qt.callLater(roll.resetPosition)}}
    Component.onCompleted:Qt.callLater(align)
    Timer {id:resume;interval:4200;onTriggered:if(roll.showingSearch)stop();else if(list.moving || bar.pressed)restart();else roll.bringBack()}
    NumberAnimation {id:scroll;target:list;property:"contentY";easing.type:Easing.OutCubic;onFinished:roll.align()}
    ListView {
        id:list;anchors.fill:parent
        model:App.lyrics
        currentIndex:-1
        onContentHeightChanged:roll.align()
        onContentYChanged:if(!moving && !scroll.running && !roll.browsing)roll.align()
        clip:true
        boundsBehavior:Flickable.StopAtBounds
        topMargin:roll.timed?height*.5:12
        bottomMargin:roll.timed?height*.5:12
        cacheBuffer:Math.max(0,Math.round(height*.7))
        onMovementStarted:roll.browse()
        onMovementEnded:if(roll.browsing)resume.restart()
        ScrollBar.vertical:ScrollBar {
            id:bar;width:7;policy:ScrollBar.AsNeeded
            onPressedChanged:if(pressed)roll.browse()
        }
        delegate:Item {
            id:lyricRow
            required property var modelData
            required property int index
            readonly property bool current:index===roll.line
            readonly property bool words:!!modelData.words?.length
            readonly property real distance:Math.abs((y+height*.5-list.contentY)/Math.max(1,list.height)-.5)
            width:list.width
            height:body.height+Math.round(roll.pixelSize*(roll.compact?.75:1.04))
            onHeightChanged:if(current)Qt.callLater(roll.align)
            onYChanged:if(current)roll.align()
            opacity:current || hit.containsMouse || index===roll.foundLine?1:Ui.contrast?.91:!roll.timed?.81:Math.max(.06,1-Math.pow(distance*1.95,3))*(roll.browsing?.79:.61)
            Behavior on opacity {enabled:!scroll.running && !list.moving;NumberAnimation{duration:160}}
            Rectangle {
                visible:hit.containsMouse || lyricRow.index===roll.foundLine;anchors.fill:parent;anchors.margins:2;radius:10
                color:lyricRow.index===roll.foundLine?Ui.alpha(roll.highlight,.19):Ui.alpha(roll.ink,.065)
            }
            Row {
                visible:hit.containsMouse && lyricRow.modelData.time>=0 && !roll.compact;spacing:2;x:5;anchors.verticalCenter:parent.verticalCenter
                Icon {name:"play";ink:roll.ink;side:10;filled:true;anchors.verticalCenter:parent.verticalCenter}
                Txt {visible:roll.gutter>=50;text:Ui.time(Math.max(0,lyricRow.modelData.time-roll.offset));numeric:true;size:9;color:roll.ink}
            }
            Column {
                id:body
                anchors.verticalCenter:parent.verticalCenter
                x:roll.gutter;width:Math.max(20,parent.width-2*roll.gutter)
                spacing:Math.round(roll.pixelSize*.21)
                transform:Scale {
                    origin.x:roll.centered?body.width/2:0
                    origin.y:body.height*.5
                    xScale:lyricRow.current || !roll.timed || Ui.contrast?1:.91
                    yScale:xScale
                    Behavior on xScale {NumberAnimation{duration:270;easing.type:Easing.OutCubic}}
                }
                Txt {
                    visible:!lyricRow.words;width:parent.width
                    text:lyricRow.modelData.text||"";size:roll.typeSize;strong:true
                    font.weight:lyricRow.current?Font.Bold:Font.DemiBold
                    color:lyricRow.current && (roll.compact || Ui.contrast)?roll.highlight:roll.ink
                    wrapMode:Text.Wrap;elide:Text.ElideNone;lineHeight:1.08
                    horizontalAlignment:roll.centered?Text.AlignHCenter:Text.AlignLeft
                }
                Loader {
                    width:parent.width
                    active:lyricRow.words;visible:active
                    sourceComponent:Component {
                        LyricText {
                            cue:lyricRow.modelData
                            font:Qt.font({family:Ui.font,pixelSize:roll.pixelSize,weight:Font.DemiBold})
                            centered:roll.centered
                            seconds:lyricRow.current?App.position+roll.offset:-1
                            ink:lyricRow.current?Ui.alpha(roll.ink,Ui.contrast?.92:.62):roll.ink
                            sung:roll.highlight
                            Accessible.name:lyricRow.modelData.text||""
                        }
                    }
                }
                Txt {
                    visible:!!text && roll.showTranslation
                    width:parent.width;text:lyricRow.modelData.translation||""
                    size:Math.max(12,Math.round(roll.typeSize*.63))
                    color:Ui.alpha(roll.ink,lyricRow.current?.88:.81)
                    wrapMode:Text.Wrap;elide:Text.ElideNone
                    horizontalAlignment:roll.centered?Text.AlignHCenter:Text.AlignLeft
                }
            }
            MouseArea {
                id:hit;anchors.fill:parent
                Item {id:pointer;visible:false;width:1;height:1}
                hoverEnabled:true
                readonly property bool canSeek:lyricRow.modelData.time>=0 && App.duration>0
                acceptedButtons:canSeek?Qt.LeftButton|Qt.RightButton:Qt.RightButton
                cursorShape:canSeek?Qt.PointingHandCursor:Qt.ArrowCursor
                onClicked:event=>{
                    if(event.button===Qt.RightButton){
                        pointer.x=event.x;pointer.y=event.y
                        roll.lineMenu(pointer,lyricRow.index);return
                    }
                    App.seek(lyricRow.modelData.time-roll.offset);roll.bringBack()
                }
            }
        }
    }
    Btn {
        anchors.right:parent.right;anchors.rightMargin:12;anchors.bottom:parent.bottom;anchors.bottomMargin:7
        visible:roll.browsing && !roll.showingSearch && roll.timed;corner:16
        glyph:"crosshair";text:Ui.t("回到当前歌词","Follow lyrics")
        onClicked:roll.bringBack()
    }
}

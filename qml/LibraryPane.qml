import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import Auralis

Box {
    id:library
    readonly property var groupKeys:["","artist","album","genre","date","composer","publisher","folder","format"]
    readonly property var sortKeys:["added","title","artist","album","date","format","duration","rating","plays","lufs","rmsPercentileRange","bpm","drMeter","lra","plr","psr","discOrder"]
    readonly property bool showingSearch:saved.opened || duplicates.opened
    DuplicateSheet {id:duplicates}
    readonly property bool small:width<780
    readonly property bool narrow:width<650
    property int view:App.layouts["0"]?.view||0
    property bool descending:true
    property var selected:[]
    readonly property var selectionMap:{
        let keys=Object.create(null)
        for(const uid of selected)keys[uid]=true
        return keys
    }
    property string groupValue:""
    property bool similar:false
    property string cursorId:""
    property var focused:({})
    readonly property bool canEdit:selected.length>1 || (selected.length===1 && focused.type==="file" && !focused.cue && !focused.sacdTrack)
    property int groupIndex:0
    property int smartIndex:0
    property int orderIndex:0
    property bool ready:false
    property var folded:[]
    readonly property var branches:{
        const folders=App.library.categories
        if(groupIndex!==7||!folders.length)return []
        return App.library.tree(folded)
    }
    function fold(path) {
        folded=folded.includes(path)?folded.filter(p=>p!==path):folded.concat([path])
    }
    Connections {
        target:App.library
        function onImported(ids,action) {
            if(action!==4 || !ids.length)return
            const id=ids[0],index=App.library.indexOf(id)
            if(index<0){library.selected=[];library.cursorId="";library.focused={};return}
            library.chooseEntry(App.library.entry(id),0)
            Qt.callLater(function(){(library.view===1?grid:table).positionViewAtIndex(App.library.indexOf(id),ListView.Contain)})
        }
        function onChanged() {
            if(!library.selected.length)return
            const rows=App.library.inView(library.selected)
            if(rows.length!==library.selected.length)library.setRows(rows)
        }
        function onUpdated(id){if(library.cursorId===id)library.focused=App.library.entry(id)}
        function onReloaded(){if(library.cursorId)library.focused=App.library.entry(library.cursorId)}
        function onMetricsStored(){if(library.cursorId)library.focused=App.library.entry(library.cursorId)}
    }
    function fields() {
        return {query:search.text.trim(),group:groupIndex,value:groupValue,smart:smartIndex,sort:orderIndex,reverse:descending}
    }
    function describe(p) {
        let pieces=[]
        if(p.query)pieces.push(p.query)
        if(p.smart)pieces.push(smart.model[p.smart])
        if(p.group)pieces.push(p.value||group.model[p.group])
        pieces.push(order.model[p.sort||0]+(p.reverse===false?" ↑":" ↓"))
        return pieces.join("   ·   ")
    }
    function applySearch(p,save=true) {
        ready=false
        groupIndex=Ui.clamp(p.group||0,0,groupKeys.length-1)
        groupValue=p.value||""
        if(view===2 && groupIndex!==7) {
            if(save)view=0
            else {groupIndex=7;groupValue=""}
        }
        smartIndex=Ui.clamp(p.smart||0,0,smart.model.length-1)
        orderIndex=Ui.clamp(p.sort||0,0,sortKeys.length-1)
        descending=p.reverse!==false
        search.text=p.query||""
        debounce.stop()
        ready=true;refresh(save)
    }
    function restoreView() {
        const page=App.layouts["0"]||{}
        view=page.view||0
        applySearch(page.filter||{},false)
    }
    function searches() {saved.open()}
    function refresh(save=true) {
        if(!ready)return
        debounce.stop()
        similar=false
        selected=[];cursorId="";focused=({})
        App.library.filter(search.text,groupKeys[groupIndex],groupValue,smartIndex,sortKeys[orderIndex],descending)
        if(save && Ui.shell && Ui.shell.page===0)Ui.shell.saveLayout({filter:fields(),view:view})
    }
    function selectGroup(n) {groupIndex=n;groupValue="";refresh()}
    function setView(n) {
        view=n
        if(Ui.shell)Ui.shell.saveLayout({view:n})
        if(n===2) selectGroup(7)
    }
    Component.onCompleted:restoreView()
    Connections {target:Ui.shell;function onSyncLayout(){if(Ui.shell.page===0)library.restoreView()}}
    component PlayCoverButton:Btn {
        required property string uid
        property bool small:false
        glyph:"play";filled:true;iconSize:small?15:19
        implicitWidth:36;implicitHeight:36;corner:small?4:18
        ink:small?"white":Ui.onAccent
        back:small?"#98071017":Ui.accent
        opacity:!small || hovered || visualFocus?1:0
        tip:Ui.t("播放歌曲","Play song")
        onClicked:Ui.shell.playSong(uid)
    }
    function setRows(ids) {
        selected=Array.from(ids)
        if(!selectionMap[cursorId])cursorId=selected[0]||""
        focused=cursorId?App.library.entry(cursorId):({})
    }
    function selectVisible() {
        if(debounce.running)refresh()
        setRows(App.library.visibleIds())
        forceActiveFocus()
    }
    function chooseEntry(t,modifiers) {
        forceActiveFocus()
        let id=t.id
        if(modifiers&Qt.ShiftModifier && cursorId) {
            selected=Array.from(App.library.range(cursorId,id))
        } else if(modifiers&Qt.ControlModifier) {
            selected=selectionMap[id]?selected.filter(x=>x!==id):selected.concat([id])
        } else selected=[id]
        cursorId=selectionMap[id]?id:(selected[selected.length-1]||"")
        focused=cursorId===id?t:cursorId?App.library.entry(cursorId):({})
    }
    function exportTracks(ids) {
        const filtered=!ids || !ids.length
        if(filtered && debounce.running)refresh()
        const rows=filtered?App.library.visibleIds():Array.from(ids)
        if(rows.length)Ui.shell.saveAs("library","",{title:Ui.t("歌曲元数据","Track metadata"),ids:rows,filtered:filtered})
    }
    function menu(anchor,t) {
        let w=Ui.shell,actions=[
            w.act(Ui.t("立即播放","Play now"),"play",()=>w.playSong(t.id)),
            w.act(Ui.t("按选择顺序播放","Play selection"),"list-music",()=>{App.queueSelection(selected,2);if(App.prefs.openPlayer)w.openListening()},"",selected.length>1),
            w.act(Ui.t("添加到歌单…","Add to playlist…"),"list-plus",()=>w.collect(selectionMap[t.id]?selected:[t.id]),"",t.type==="file" && !App.compare.round),
            w.act(Ui.t("查看专辑…","View album…"),"album",()=>w.openAlbum(t),"",!!t.album && !App.compare.round),
            w.act(Ui.t("添加到队列","Add to queue"),"list-plus",()=>App.enqueue(t.id,1)),
            w.act(Ui.t("下一首播放","Play next"),"skip-forward",()=>App.enqueue(t.id,3)),
            w.act(Ui.t("载入并分析","Load and analyze"),"chart-area",()=>{App.enqueue(t.id,4);w.gotoPage(3);if(!App.prefs.autoAnalyze)App.analyzeNow(false,false)}),
            w.act(Ui.t("比较所选版本 · 以此为参考","Compare selected · use as reference"),"arrow-left-right",()=>w.compareVersions([t.id].concat(selected.filter(id=>id!==t.id))),"",!!selectionMap[t.id] && selected.length>1 && !App.compare.round),
            w.act(Ui.t("指定为 A","Use as A"),"arrow-left",()=>App.enqueue(t.id,5)),
            w.act(Ui.t("指定为 B","Use as B"),"arrow-right",()=>App.enqueue(t.id,6)),{},
            /*@full*/
            w.act(Ui.t("AI 相似音乐","AI similarity"),"scan-search",()=>w.openAi(t,1),"",t.type==="file"),
            w.act(Ui.t("音符识别…","Extract notes…"),"music-2",()=>w.openAi(t,3),"",t.type==="file"),
            w.act(Ui.t("音源分离…","Separate stems…"),"split",()=>w.openAi(t,2),"",t.type==="file"),
            /*@end*/
            w.act(Ui.t("按音色与节奏查找","Match timbre & tempo"),"audio-lines",()=>{similar=true;App.library.findSimilar(t.id)},"",!!t.metrics?.frames),
            w.act(Ui.t("歌曲信息…","Track information…"),"info",()=>w.openDetails(t),"",t.type==="file"),
            w.act(Ui.t("导入歌词…","Import lyrics…"),"file-text",()=>w.openLyrics(t),"",t.type==="file"),
            w.act(Ui.t("提取封面…","Extract artwork…"),"download",()=>w.extractArt(t),"",!!App.artUrl(t)),
            w.act(Ui.t("导出元数据…","Export metadata…"),"file-spreadsheet",()=>library.exportTracks(selectionMap[t.id]?selected:[t.id]),"",!App.job.active),
            w.act(Ui.t("编辑标签…","Edit tags…"),"tags",()=>w.openDialog("tags",{"ids":selectionMap[t.id]?selected:[t.id],"entry":t}),"",!t.cue && !t.sacdTrack && t.type==="file"),
            w.act(Ui.t("管理封面…","Choose artwork…"),"image",()=>w.openDialog("artwork",{"ids":selectionMap[t.id]?selected:[t.id],"entry":t}),"",t.type==="file"),
            w.act(Ui.t("整理文件…","Organize files…"),"folder-sync",()=>w.organize(selectionMap[t.id]?selected:[t.id]),"",t.type==="file" && !t.cue && !t.sacdTrack),
            w.act(Ui.t("在目录中显示","Show in folder"),"folder-open",()=>App.reveal(t.path),"",t.type==="file"),
            w.act(Ui.t("从媒体库移除","Remove from library"),"trash-2",()=>w.openDialog("forget",{"id":t.id}))]
        w.popup(anchor,actions)
    }
    Sheet {
        id:saved;parent:Overlay.overlay
        heading:Ui.t("智能播放列表","Smart playlists");glyph:"list-filter"
        width:Math.min(565,Overlay.overlay.width-50);height:Math.min(495,Overlay.overlay.height-50)
        property string removal:""
        readonly property string label:name.text.trim()
        readonly property bool overwrite:App.library.searches.includes(label)
        onAboutToShow:{removal="";name.clear();if(debounce.running || library.similar)library.refresh()}
        function store() {
            if(!label)return
            if(App.library.saveSearch(label,library.fields())){name.clear();removal=""}
        }
        ColumnLayout {
            anchors.fill:parent;anchors.margins:17;spacing:9
            RowLayout {
                Layout.fillWidth:true
                Txt {Layout.fillWidth:true;text:library.describe(library.fields());color:Ui.accent;strong:true}
                Txt {text:App.library.count+Ui.t(" 首"," tracks");color:Ui.muted;numeric:true}
                Btn {flat:true;glyph:"rotate-ccw";text:Ui.t("清除条件","Reset filters");onClicked:{library.applySearch({});saved.close()}}
            }
            RowLayout {
                Layout.fillWidth:true
                Field {id:name;Layout.fillWidth:true;placeholderText:Ui.t("列表名称","Playlist name");maximumLength:120;onAccepted:if(!saved.overwrite)saved.store()}
                Btn {glyph:"save";text:saved.overwrite?Ui.t("更新同名列表","Update existing"):Ui.t("保存条件","Save filters");primary:true;enabled:!!saved.label;onClicked:saved.store()}
            }
            Line {Layout.fillWidth:true}
            ListView {
                id:shelves;Layout.fillWidth:true;Layout.fillHeight:true;clip:true
                model:App.library.searches;boundsBehavior:Flickable.StopAtBounds
                ScrollBar.vertical:ScrollBar {width:6}
                delegate:RowLayout {
                    id:rowSearch
                    required property string modelData
                    width:shelves.width-8;height:56;spacing:6
                    readonly property var dataMap:{const items=App.library.searches;return App.library.searchFields(modelData)}
                    ColumnLayout {
                        Layout.fillWidth:true;spacing:3
                        Txt {Layout.fillWidth:true;text:rowSearch.modelData;strong:true;color:Ui.ink}
                        Txt {Layout.fillWidth:true;text:library.describe(rowSearch.dataMap);color:Ui.muted;size:11}
                    }
                    Btn {
                        glyph:"list-music";text:Ui.t("打开","Open")
                        onClicked:{library.applySearch(rowSearch.dataMap);saved.close()}
                    }
                    Btn {
                        glyph:"play";enabled:!App.library.importing;tip:Ui.t("播放当前匹配曲目","Play matching tracks")
                        onClicked:{library.applySearch(rowSearch.dataMap);saved.close();if(App.library.count)App.addFiltered(2)}
                    }
                    Btn {
                        flat:true;glyph:"trash-2";tip:Ui.t("移除智能列表","Remove smart playlist")
                        text:saved.removal===rowSearch.modelData?Ui.t("确认","Confirm"):""
                        onClicked:{
                            if(saved.removal===rowSearch.modelData){App.library.removeSearch(rowSearch.modelData);saved.removal=""}
                            else saved.removal=rowSearch.modelData
                        }
                    }
                }
                Txt {visible:!shelves.count;anchors.centerIn:parent;text:Ui.t("还没有保存的智能列表","No saved smart playlists");color:Ui.dim}
            }
            Line {Layout.fillWidth:true}
        }
    }
    Timer {id:debounce;interval:160;onTriggered:library.refresh()}
    RowLayout {
        anchors.fill:parent;anchors.margins:1;spacing:0
        ColumnLayout {
            Layout.fillWidth:true;Layout.fillHeight:true;spacing:0
            RowLayout {
                Layout.fillWidth:true;Layout.margins:11;spacing:7
                Field {
                    id:search;glyph:"search";canClear:true;Layout.fillWidth:true;Layout.minimumWidth:110
                    placeholderText:library.small?Ui.t("搜索媒体库","Search library"):Ui.t("搜索曲名、艺术家，或输入 drmeter>12 format:flac","Search tracks, artists or drmeter>12 format:flac")
                    onTextChanged:debounce.restart()
                }
                Btn {glyph:"list-filter";tip:Ui.t("保存或打开智能列表","Save or open a smart playlist");active:saved.opened;onClicked:library.searches()}
                Btn {glyph:"file-plus";text:library.narrow?"":Ui.t("导入音频","Import audio");tip:Ui.t("导入音频","Import audio")+"  Ctrl+O";onClicked:Ui.shell.openFiles(4)}
                Btn {glyph:"folder-plus";text:library.small?"":Ui.t("扫描文件夹","Scan folder");tip:Ui.t("添加文件夹到媒体库","Scan folder into library");onClicked:Ui.shell.openFolder(0)}
                Btn {glyph:"refresh-cw";flat:true;enabled:App.library.roots.length>0 && !App.library.importing;tip:Ui.t("增量更新","Rescan watched folders");onClicked:App.library.rescans()}
                Line {vertical:true}
                Repeater {
                    model:["list","layout-grid","folder"]
                    delegate:Btn {required property string modelData;required property int index;glyph:modelData;tip:[Ui.t("详细列表","List"),Ui.t("封面网格","Grid"),Ui.t("目录树","Folders")][index];active:library.view===index;flat:true;onClicked:library.setView(index)}
                }
            }
            RowLayout {
                Layout.fillWidth:true;Layout.leftMargin:11;Layout.rightMargin:11;Layout.bottomMargin:10;spacing:6
                Choice {
                    id:group;Layout.preferredWidth:library.narrow?110:120;dropWidth:145
                    model:Ui.en?["All tracks","Artist","Album","Genre","Year","Composer","Publisher","Folder","Format"]:["全部曲目","艺术家","专辑","流派","年代","作曲者","发行商","目录","格式"]
                    selectedIndex:library.groupIndex
                    onActivated:i=>{if(library.view===2 && i!==7)library.setView(0);library.selectGroup(i)}
                }
                Choice {
                    id:smart;Layout.preferredWidth:library.narrow?140:170;dropWidth:219;hint:displayText
                    model:Ui.en?["Smart filters","Rated 4★+","Lossless formats","High resolution","RPR > 12 dB","Full-scale samples","Bandwidth flags","Possible duplicates","Analyzed","Missing files","Played","Missing artwork","Missing lyrics","Imported lyrics","Embedded artwork","Liked songs"]:["智能筛选","4 星及以上","无损格式","高解析音频","RMS 百分位跨度 > 12 dB","存在满幅采样","疑似频带受限","疑似重复曲目","已分析","文件缺失","播放过的曲目","缺少封面","缺少歌词","手动导入歌词","内嵌封面","我喜欢的音乐"]
                    selectedIndex:library.smartIndex;onActivated:i=>{library.smartIndex=i;library.refresh()}
                }
                Item {Layout.fillWidth:true}
                Icon {visible:!library.small;name:"arrow-up-down";side:14}
                Choice {
                    id:order;flat:true;Layout.preferredWidth:library.small?92:119;dropWidth:145
                    model:Ui.en?["Added","Title","Artist","Album","Year","Format","Duration","Rating","Plays","LUFS","RPR","BPM","DR Meter","LRA","PLR","PSR","Disc / track"]:["添加时间","曲名","艺术家","专辑","年份","格式","时长","评分","播放次数","LUFS","RPR","BPM","DR Meter","LRA","PLR","PSR","碟号 / 曲号"]
                    selectedIndex:library.orderIndex;onActivated:i=>{library.orderIndex=i;library.refresh()}
                }
                Btn {flat:true;glyph:library.descending?"arrow-down":"arrow-up";onClicked:{library.descending=!library.descending;library.refresh()}}
                Btn {
                    glyph:"scan-search";flat:true;text:library.small?"":Ui.t("查重","Matches")
                    tip:Ui.t("按声音查找重复录音","Find duplicates by sound")
                    onClicked:duplicates.showFor(library.selected.length>1?library.selected:App.library.visibleIds())
                }
                Btn {visible:library.similar;glyph:"x";text:library.narrow?"":Ui.t("相似","Similar");tip:Ui.t("退出相似曲目","Exit similar tracks");active:true;onClicked:library.refresh()}
            }
            Line {Layout.fillWidth:true;color:Ui.rim}
            RowLayout {
                Layout.fillWidth:true;Layout.fillHeight:true;spacing:0
                ListView {
                    visible:library.groupIndex>0
                    Layout.preferredWidth:Math.min(202,library.width*.235);Layout.fillHeight:true
                    model:library.groupIndex===7?library.branches.length+1:App.library.categories.length+1
                    clip:true;boundsBehavior:Flickable.StopAtBounds
                    ScrollBar.vertical:ScrollBar{width:6}
                    delegate:Item {
                        id:category
                        required property int index
                        readonly property bool tree:index>0 && library.groupIndex===7
                        readonly property var info:tree?(library.branches[index-1]||({})):({})
                        readonly property string path:index===0?"":tree?info.path||"":App.library.categories[index-1]||""
                        width:ListView.view.width;height:33
                        RowLayout {
                            anchors.fill:parent;anchors.leftMargin:category.tree?Math.min(55,3+(category.info.depth||0)*13):0;spacing:0
                            Item {
                                visible:category.tree;Layout.preferredWidth:20;Layout.fillHeight:true
                                Btn {
                                    visible:!!category.info.children;flat:true;implicitWidth:20;iconSize:13
                                    anchors.centerIn:parent;glyph:category.info.open?"chevron-down":"chevron-right"
                                    onClicked:library.fold(category.path)
                                }
                            }
                            Btn {
                                Layout.fillWidth:true;implicitHeight:33;active:category.path===library.groupValue
                                text:category.index===0?Ui.t("全部","All"):category.tree?category.info.name||"":category.path
                                glyph:category.tree?(active?"folder-open":"folder"):"";iconSize:14
                                tip:category.path;flat:true;alignLeft:true;corner:0
                                onClicked:{library.groupValue=category.path;if(library.groupIndex===2 && category.path){library.orderIndex=16;library.descending=false}library.refresh()}
                            }
                        }
                    }
                }
                Line {vertical:true;visible:library.groupIndex>0;Layout.fillHeight:true;color:Ui.rim}
                Item {
                    id:items
                    Layout.fillWidth:true;Layout.fillHeight:true
                    property bool compact:width<730
                    property bool slim:width<560
                    ColumnLayout {
                        anchors.fill:parent;spacing:0;visible:library.view!==1 && App.library.count>0
                        Rectangle {
                            Layout.fillWidth:true;Layout.preferredHeight:32;color:Ui.head
                            RowLayout {
                                anchors.fill:parent;anchors.leftMargin:12;anchors.rightMargin:9;spacing:9
                                Txt {Layout.preferredWidth:32;text:"#";color:Ui.dim;size:11;horizontalAlignment:Text.AlignHCenter}
                                Txt {Layout.fillWidth:true;text:Ui.t("曲目 / 艺术家","Title / artist");color:Ui.muted;size:11}
                                Txt {visible:!items.compact;Layout.preferredWidth:items.width*.16;text:Ui.t("专辑","Album");color:Ui.muted;size:11}
                                Txt {Layout.preferredWidth:items.slim?51:103;text:Ui.t("格式","Format");color:Ui.muted;size:11}
                                Txt {visible:!items.slim;Layout.preferredWidth:50;text:"LUFS";color:Ui.muted;size:11}
                                Txt {visible:!items.compact;Layout.preferredWidth:41;text:"RPR";color:Ui.muted;size:11}
                                Txt {Layout.preferredWidth:51;text:Ui.t("时长","Time");color:Ui.muted;size:11}
                                Item {visible:!items.slim;Layout.preferredWidth:27}
                                Item {Layout.preferredWidth:24}
                            }
                        }
                        ListView {
                            id:table
                            Layout.fillWidth:true;Layout.fillHeight:true;clip:true;model:visible?App.library:null
                            boundsBehavior:Flickable.StopAtBounds
                            ScrollBar.vertical:ScrollBar{width:6}
                            delegate:Rectangle {
                                id:row
                                required property int index;required property var entry
                                readonly property bool playing:App.current.id===entry.id
                                readonly property bool selected:!!library.selectionMap[entry.id]
                                width:table.width;height:52
                                color:selected?Ui.tint:over.containsMouse?Ui.ctrl:index%2?Ui.alpha(Ui.base,.35):"transparent"
                                MouseArea {
                                    id:over;anchors.fill:parent;hoverEnabled:true;acceptedButtons:Qt.LeftButton|Qt.RightButton
                                    onClicked:event=>{
                                        if(event.button===Qt.RightButton)library.menu(actions,row.entry)
                                        else library.chooseEntry(row.entry,event.modifiers)
                                    }
                                    onDoubleClicked:event=>{if(event.button===Qt.LeftButton)Ui.shell.playSong(row.entry.id)}
                                }
                                RowLayout {
                                    anchors.fill:parent;anchors.leftMargin:12;anchors.rightMargin:9;spacing:9
                                    Artwork {
                                        Layout.preferredWidth:32;Layout.preferredHeight:32;entry:row.entry;glyphSize:17
                                        PlayCoverButton {uid:row.entry.id;anchors.fill:parent;small:true}
                                    }
                                    ColumnLayout {
                                        Layout.fillWidth:true;spacing:2
                                        Txt {Layout.fillWidth:true;text:Ui.title(row.entry);strong:row.playing;color:row.entry.missing?Ui.red:row.playing?Ui.accent:Ui.ink}
                                        Txt {Layout.fillWidth:true;text:Ui.artist(row.entry);size:11;color:Ui.muted}
                                    }
                                    Txt {visible:!items.compact;Layout.preferredWidth:items.width*.16;text:row.entry.album||"—";size:11}
                                    ColumnLayout {
                                        Layout.preferredWidth:items.slim?51:103;spacing:2
                                        Txt {text:row.entry.format||"—";numeric:true;size:11}
                                        Txt {visible:!items.slim;text:Ui.sourceRate(row.entry)+(row.entry.bits?" · "+row.entry.bits+"b":"");color:Ui.dim;numeric:true;size:10}
                                    }
                                    Txt {visible:!items.slim;Layout.preferredWidth:50;text:Ui.db(row.entry.metrics?.lufs);size:11;numeric:true;color:row.entry.metrics?.clips?Ui.red:Ui.text}
                                    Txt {visible:!items.compact;Layout.preferredWidth:41;text:Ui.fmt(row.entry.metrics?.rmsPercentileRange,1);size:11;numeric:true}
                                    Txt {Layout.preferredWidth:51;text:Ui.time(row.entry.duration);size:11;numeric:true}
                                    Btn {
                                        visible:!items.slim;enabled:row.entry.type==="file"
                                        glyph:enabled?"heart":"";filled:!!row.entry.liked;flat:true;ink:filled?Ui.red:Ui.muted
                                        tip:filled?Ui.t("取消喜欢","Unlike"):Ui.t("喜欢","Like")
                                        Layout.preferredWidth:27;iconSize:16;onClicked:App.library.like(row.entry.id,!filled)
                                    }
                                    Btn {id:actions;glyph:"ellipsis";flat:true;Layout.preferredWidth:24;onClicked:library.menu(this,row.entry)}
                                }
                            }
                        }
                    }
                    GridView {
                        id:grid
                        anchors.fill:parent;anchors.margins:7;visible:library.view===1 && App.library.count>0
                        cellWidth:Math.floor(width/Math.max(1,Math.floor(width/151)))
                        cellHeight:cellWidth+46;clip:true;model:visible?App.library:null
                        ScrollBar.vertical:ScrollBar{width:6}
                        delegate:Item {
                            id:card
                            HoverHandler {id:cardHover}
                            required property var entry
                            width:grid.cellWidth;height:grid.cellHeight
                            Rectangle {anchors.fill:parent;anchors.margins:3;radius:4;color:!!library.selectionMap[card.entry.id]?Ui.tint:gridHover.containsMouse?Ui.ctrl:"transparent"}
                            Column {
                                x:10;y:10;width:parent.width-20;spacing:6
                                Artwork {width:parent.width;height:width;entry:card.entry;showLabel:true;glyphSize:44}
                                Txt {width:parent.width;text:Ui.title(card.entry);strong:true;color:Ui.ink}
                                Txt {width:parent.width;text:Ui.artist(card.entry);size:11;color:Ui.muted}
                            }
                            MouseArea {
                                id:gridHover;anchors.fill:parent;hoverEnabled:true;acceptedButtons:Qt.LeftButton|Qt.RightButton
                                onClicked:e=>{if(e.button===Qt.RightButton)library.menu(cardMore,card.entry);else library.chooseEntry(card.entry,e.modifiers)}
                                onDoubleClicked:e=>{if(e.button===Qt.LeftButton)Ui.shell.playSong(card.entry.id)}
                            }
                            PlayCoverButton {uid:card.entry.id;anchors.bottom:parent.bottom;anchors.right:parent.right;anchors.margins:17;anchors.bottomMargin:61;visible:cardHover.hovered || visualFocus}
                            Btn {visible:cardHover.hovered || filled || visualFocus;glyph:"heart";filled:!!card.entry.liked;tip:filled?Ui.t("取消喜欢","Unlike"):Ui.t("喜欢","Like");ink:filled?Ui.red:Ui.ink;width:27;height:26;anchors.left:parent.left;anchors.top:parent.top;anchors.margins:12;onClicked:App.library.like(card.entry.id,!filled)}
                            Btn {id:cardMore;glyph:"ellipsis";width:27;height:26;anchors.right:parent.right;anchors.top:parent.top;anchors.margins:12;onClicked:library.menu(this,card.entry)}
                        }
                    }
                    ColumnLayout {
                        visible:App.library.count===0;anchors.centerIn:parent;spacing:11;width:Math.min(335,parent.width-24)
                        Icon {name:App.library.total?"search":"library";ink:Ui.dim;side:40;Layout.alignment:Qt.AlignHCenter}
                        Txt {text:App.library.importing?Ui.t("扫描中…","Scanning…"):App.library.total?Ui.t("未找到符合条件的曲目","No matching tracks"):Ui.t("将本地音频加入媒体库","Add local audio to your library");size:16;strong:true;color:Ui.ink;Layout.alignment:Qt.AlignHCenter}
                        Txt {visible:!App.library.total && !App.library.importing;text:Ui.t("拖放文件、文件夹或 CUE / M3U 播放列表","Drop files, folders or CUE / M3U playlists");size:12;color:Ui.muted;Layout.alignment:Qt.AlignHCenter}
                        Btn {
                            visible:!App.library.importing
                            text:App.library.total?Ui.t("清除筛选","Clear filters"):Ui.t("选择文件夹","Choose folder")
                            glyph:App.library.total?"rotate-ccw":"folder-plus";primary:true
                            Layout.alignment:Qt.AlignHCenter;Layout.topMargin:6
                            onClicked:if(App.library.total)library.applySearch({});else Ui.shell.openFolder(0)
                        }
                    }
                }
            }
            Line {Layout.fillWidth:true;color:Ui.rim}
            RowLayout {
                Layout.fillWidth:true;Layout.margins:9;spacing:6
                Btn {
                    readonly property int n:library.selected.length
                    readonly property int shown:App.library.count
                    flat:true;glyph:n?"x":"";fontSize:11;iconSize:13;ink:n?Ui.accent:Ui.muted
                    enabled:shown>0 && !debounce.running
                    text:n?Ui.t("已选 ","Selected ")+n:(shown===App.library.total?shown:shown+" / "+App.library.total)+Ui.t(" 首"," tracks")
                    tip:n?Ui.t("取消选择","Clear selection")+"  Esc":Ui.t("选择全部筛选结果","Select filtered tracks")+"  Ctrl+A"
                    onClicked:if(n)library.setRows([]);else library.selectVisible()
                }
                Item {Layout.fillWidth:true}
                Btn {visible:library.canEdit || App.filePlan.running===true;glyph:"folder-sync";text:library.small?"":Ui.t("整理","Organize");tip:Ui.t("重命名、移动或复制文件","Rename, move or copy files");onClicked:Ui.shell.organize(library.selected)}
                Btn {visible:library.canEdit;glyph:"tags";tip:Ui.t("编辑标签","Edit tags");text:library.small?"":tip;onClicked:Ui.shell.openDialog("tags",{ids:library.selected,entry:library.focused})}
                Btn {
                    glyph:"file-spreadsheet";enabled:App.library.count>0 && !App.job.active && !debounce.running
                    text:library.width<(Ui.en?975:860)?"":Ui.t("导出元数据","Export metadata")
                    tip:library.selected.length?Ui.t("导出所选曲目的元数据","Export metadata for selected tracks"):Ui.t("导出筛选结果的元数据","Export metadata for filtered tracks")
                    onClicked:library.exportTracks(library.selected)
                }
                Btn {
                    glyph:"chart-area";enabled:App.library.count>0 && !App.job.active && !debounce.running
                    tip:library.selected.length?Ui.t("分析所选曲目","Analyze selected"):Ui.t("分析筛选结果","Analyze filtered")
                    text:library.narrow?"":tip
                    onClicked:if(library.selected.length)App.batchTracks(library.selected);else App.analyzeBatch(true)
                }
                Btn {glyph:"list-plus";text:library.selected.length?Ui.t("加入队列","Queue"):Ui.t("全部加入","Queue all");enabled:App.library.count>0;onClicked:if(library.selected.length)App.queueSelection(library.selected,1);else App.addFiltered(1)}
                Btn {primary:true;glyph:"play";filled:true;text:library.narrow?"":Ui.t("播放","Play");enabled:App.library.count>0;onClicked:if(library.selected.length>1){App.queueSelection(library.selected,2);if(App.prefs.openPlayer)Ui.shell.openListening()}else if(library.cursorId)Ui.shell.playSong(library.cursorId);else {App.addFiltered(2);if(App.prefs.openPlayer)Ui.shell.openListening()}}
            }
        }
    }
}


import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import QtQuick.Dialogs
import QtCore
import Auralis

ApplicationWindow {
    id: win
    objectName:"main"
    visible:true
    title: Qt.application.name + "   ·   " + Ui.t("音频播放与分析工作站","Audio Playback & Analysis Workstation")
    minimumWidth: Math.min(1110,Screen.desktopAvailableWidth)
    minimumHeight: Math.min(690,Screen.desktopAvailableHeight-40)
    width: Math.max(minimumWidth,Math.min(1580,Math.round(Screen.desktopAvailableWidth*.92)))
    height: Math.max(minimumHeight,Math.min(960,Math.round(Screen.desktopAvailableHeight*.9)))
    color:Ui.bg
    font.family:Ui.font
    font.pixelSize:12
    palette.window:Ui.panel
    palette.windowText:Ui.text
    palette.text:Ui.text
    palette.base:Ui.base
    palette.button:Ui.ctrl
    palette.buttonText:Ui.text
    palette.highlight:Ui.accent
    palette.highlightedText:Ui.onAccent
    palette.mid:Ui.rim
    property int page: App.prefs.space<5?App.prefs.space:2
    property var tools:[]
    property bool compact: width<1330
    property bool narrow: width<1190
    property bool leftOpen:true
    property bool rightOpen:true
    property bool frozen:false
    property bool fullScreenMode:visibility===Window.FullScreen
    property var floating:[]
    property bool leaving:false
    property bool managingWindows:false
    property bool controlsFocus:activeFocusItem && (activeFocusItem instanceof TextInput || activeFocusItem instanceof TextEdit)
    property bool popupActive:playlistChooser.visible || albumBrowser.visible || (listening && !!playerLayer.item?.panelActive) || (!listening && page===0 && !!workspace.item?.showingSearch) || lyricEditor.visible || trackDetails.visible || handbook.visible || accuracyPanel.visible || /*@full*/localAi.visible || /*@end*/settings.visible || dialogs.opened || organizer.visible || actions.opened || chooseFormat.visible || marked.visible
    readonly property var libraryFocus:!listening && page===0 && workspace.item?.focused?.id?workspace.item.focused:null
    readonly property var selectedTrack:libraryFocus||App.current
    property bool restoring:false
    property var pageLayout:App.layouts[String(page)]||{}
    property var importAction:4
    property string loadType:""
    property string saveType:""
    property var saveOptions:({})
    property string saveSuffix:""
    property var saveFilters:[]
    property var pickFilters:[]
    property bool ready:false
    property bool listening:false
    function openListening() {
        if(!active)activate(win)
        notice.close()
        listening=true
        if(playerLayer.item)playerLayer.item.forceActiveFocus()
    }
    function closeListening() {listening=false;workspace.forceActiveFocus()}
    function playSong(uid) {
        if(uid===App.current.id && !App.compare.listening)App.play()
        else App.enqueue(uid,2)
        if(App.prefs.openPlayer)openListening()
    }
    function collect(ids){playlistChooser.pick(ids)}
    function openAlbum(track){albumBrowser.showTrack(track)}
    PlaylistSheet {id:playlistChooser}
    AlbumSheet {id:albumBrowser}
    function editLyrics(){lyricEditor.edit()}
    LyricEditor {id:lyricEditor}
    function showModeMenu(anchor) {transport.modeMenu(anchor)}
    function showLoopMenu(anchor) {transport.loopMenu(anchor)}
    function openMini(captions=false) {
        mini.display(captions)
    }
    Connections {
        target:App.library
        function onImportFinished(action,ids,error,cancelled) {
            if(!cancelled && action===4 && ids.length && App.prefs.openPlayer && App.current.type==="file" && App.current.id===ids[0])
                win.openListening()
        }
    }
    property int menuIndex:-1
    readonly property string audioFilter:Ui.t("音频和列表","Audio and playlists")+" ("+App.extensionsList().map(function(x){return "*."+x}).join(" ")+")"
    readonly property string allFilter:Ui.t("所有文件 (*)","All files (*)")
    signal syncLayout()
    function activeOwner() {return tools.find(t=>t && t.active)||win}
    function activate(w) {
        if(w.visibility===Window.Minimized)w.showNormal()
        else if(!w.visible)w.show()
        w.raise()
        w.requestActivate()
    }
    function gotoPage(i) {
        if(i<0 || i>7)return
        if(i<5) {
            if(listening)closeListening()
            App.setting("space",i)
            if(!active)activate(win)
            return
        }
        let w=tools.find(t=>t && t.page===i)
        if(!w) {
            w=toolFactory.createObject(win,{page:i})
            if(!w)return
            tools=tools.concat([w])
            w.restoreLayout()
        }
        activate(w)
    }
    function browseCollection(group,value) {
        if(!value || App.compare.round)return
        const uid=App.current.id
        gotoPage(0)
        Qt.callLater(()=>{
            if(win.page!==0 || !workspace.item || App.compare.round)return
            workspace.item.applySearch({group:group,value:value,sort:group===2?16:1,reverse:false})
            if(App.library.indexOf(uid)>=0)workspace.item.setRows([uid])
        })
    }
    function reviewFinding(row) {
        if(App.compare.round)return
        const uid=App.current.id
        const a=row.from,b=row.to,kind=row.view
        if(row.scope!=="whole"){App.selectRange(a,b);App.seek(Math.max(0,a-.15))}
        else App.selectRange(0,0)
        gotoPage(3)
        Qt.callLater(()=>{
            if(!workspace.item || win.page!==3 || App.current.id!==uid || !App.duration)return
            workspace.item.kindIndex=Math.max(0,Ui.offlineKinds.indexOf(kind))
            const pad=Math.max(.6,(b-a)*.35)
            workspace.item.view(Math.max(0,(a-pad)/App.duration),Math.min(1,(b+pad)/App.duration))
        })
    }
    function compareVersions(ids) {
        gotoPage(5)
        const tool=tools.find(t=>t && t.page===5)
        if(tool)tool.compareVersions(ids)
    }
    function restoreTools() {
        if(App.prefs.space>=5) {
            const n=App.prefs.space
            App.setting("space",2)
            gotoPage(n)
        }
    }
    function toggleFullscreen() {if(fullScreenMode)showNormal();else showFullScreen()}
    function openFiles(action=4) {importAction=action;files.parentWindow=activeOwner();files.open()}
    function openLyrics(track) {
        if(!track || track.type!=="file")return
        lyricFile.parentWindow=activeOwner()
        lyricFile.trackId=track.id
        lyricFile.currentFolder=App.fileUrl(track.folder||track.path.replace(/\/[^/]*$/,""))
        lyricFile.open()
    }
    function openDetails(track) {if(!active)activate(win);trackDetails.show(track)}
    function extractArt(track) {
        const info=App.pictureInfo(track)
        if(!info.ext){App.showMessage(Ui.t("没有可提取的封面","No supported artwork to extract"));return}
        saveAs("cover",info.ext,{id:track.id,title:track.title,index:track.artIndex||0,file:track.customArt||""})
    }
    function openFolder(action=4) {importAction=action;folders.parentWindow=activeOwner();folders.open()}
    function openHandbook() {if(!active)activate(win);handbook.open()}
    /*@full*/function openAi(t,i) {if(!active)activate(win);localAi.show(t||App.current,i||0)}/*@end*/
    function openAccuracy() {if(!active)activate(win);accuracyPanel.open()}
    function openSettings(i=0) {const w=activeOwner();if(w!==win)w.openSettings(i);else{settings.section=i;settings.open()}}
    function openDialog(kind,args) {const w=activeOwner();if(w!==win)w.openDialog(kind,args);else dialogs.show(kind,args || {})}
    function markedRanges(){marked.open()}
    function organize(ids){if(App.filePlan.running)organizer.open();else organizer.start(ids)}
    function popup(anchor,items) {const w=activeOwner();if(w!==win)w.popup(anchor,items);else actions.show(anchor,items)}
    function act(txt,ic,call,keys,enabled=true) {return {text:txt,icon:ic,run:call,key:keys||"",enabled:enabled}}
    function saveAs(kind,ext,options) {
        saveType=kind
        if(!options && (kind==="spectrum" || kind==="live")) {
            const frame=App.stageLive()
            if(!frame)return
            options={frame:frame}
        }
        saveOptions=options||{}
        const formats={lrc:"LRC (*.lrc)",srt:"SubRip (*.srt)",vtt:"WebVTT (*.vtt)",txt:"Text (*.txt)",/*@full*/mid:"MIDI (*.mid)",/*@end*/jpg:"JPEG (*.jpg *.jpeg)",png:"PNG (*.png)",webp:"WebP (*.webp)",gif:"GIF (*.gif)",bmp:"BMP (*.bmp)",json:"JSON (*.json)",auralis:Ui.t("分析工程 (*.auralis)","Auralis project (*.auralis)"),html:"HTML (*.html)",pdf:"PDF (*.pdf)",csv:"CSV (*.csv)",wav:"WAVE (*.wav)",flac:"FLAC (*.flac)",m4a:"MPEG-4 Audio (*.m4a)",mp3:"MP3 (*.mp3)",opus:"Ogg Opus (*.opus)",ogg:"Ogg Vorbis (*.ogg)",m3u8:"M3U8 (*.m3u8)",svg:"SVG (*.svg)"}
        let types=ext ? [ext] : (kind==="region"||kind==="report")?["html","pdf","csv","json","svg"]:kind==="spectrum"?["csv","svg","json"]:(kind==="meter" || kind==="library")?["csv","json"]:(kind==="markers" || kind==="group")?["pdf","html","csv","json"]:["json"]
        if(types.length>1) {
            if(!active)activate(win)
            chooseFormat.types=types;chooseFormat.open()
            return
        }
        saveFilters=types.map(function(e){return formats[e]})
        saveSuffix=types[0]
        let title=(saveOptions.title||Ui.title(App.current)).replace(/[\\/:*?"<>|]/g,"_")
        saver.parentWindow=activeOwner()
        saver.selectedFile=App.fileUrl(App.localPath(StandardPaths.writableLocation(StandardPaths.DocumentsLocation).toString())+"/"+title+" - "+kind+"."+types[0])
        saver.open()
    }
    function pick(kind,slot=0) {
        loadType=kind
        pickFilters=kind==="project"?["Auralis (*.auralis)"]:kind==="ir"?[audioFilter]:["JSON (*.json)"]
        opener.parentWindow=activeOwner()
        opener.open()
    }
    function saveResult(path) {
        if(saveType==="image" && saveOptions.target) {
            const target=saveOptions.target
            Qt.callLater(function(){target.grabToImage(function(img){App.notifySaved(path,img.saveToFile(App.filePath(path)))})})
        }
        /*@full*/
        else if(saveType==="notes" || saveType==="voice")Ai.saveAnalysis(path,saveType,saveSuffix==="mid")
        else if(saveType==="captions")App.notifySaved(path,Ai.saveCaptions(path,saveSuffix))
        /*@end*/
        else App.exportFile(path,saveType,saveOptions)
        saveOptions={}
    }
    function snapshot(item) {saveAs("image","png",{"target":item})}
    function saveLayout(extra) {
        if(!ready || restoring)return
        let obj=Ui.copy(pageLayout)
        obj.leftOpen=leftOpen;obj.rightOpen=rightOpen
        if(leftOpen)obj.left=Math.round(resource.width)
        if(rightOpen)obj.right=Math.round(inspector.width)
        if(extra)Object.assign(obj,extra)
        App.setLayout(page,obj)
    }
    function restoreLayout() {
        if(!ready)return
        restoring=true
        let obj=App.layouts[String(page)]||{}
        leftOpen=obj.leftOpen!==false
        rightOpen=obj.rightOpen!==false
        resource.SplitView.preferredWidth=Ui.clamp(obj.left || (narrow?195:compact?211:236),178,370)
        inspector.SplitView.preferredWidth=Ui.clamp(obj.right || (narrow?224:compact?242:264),215,410)
        syncLayout()
        restoring=false
    }
    function resetLayout() {
        App.setLayout(page,{})
        restoreLayout()
        if(page===2)restoreWindows()
    }
    function rememberWindows() {
        if(leaving || managingWindows || !ready)return
        let layout=Ui.copy(App.layouts["2"]||{})
        layout.floating=floating.filter(t=>t&&t.visible).map(t=>t.placement())
        App.setLayout(2,layout)
    }
    function scheduleWindows() {if(ready && !leaving && !managingWindows)geometryDelay.restart()}
    Timer {id:geometryDelay;interval:420;onTriggered:win.rememberWindows()}
    function restoreWindows() {
        if(leaving)return
        geometryDelay.stop()
        managingWindows=true
        const list=Ui.copy(App.layouts["2"]?.floating||[])
        let old=floating.slice();floating=[]
        for(let w of old)if(w)w.close()
        if(Array.isArray(list))for(let p of list.slice(0,8)) {
            if(p && Ui.instruments.includes(p.kind))showInstrument(p.kind,p)
        }
        managingWindows=false
    }
    function showInstrument(kind,p) {
        if(floating.length>=8){App.showMessage(Ui.t("最多可打开 8 个浮窗","Up to 8 floating windows"));return false}
        let obj=floatComponent.createObject(win,{"kind":kind})
        if(!obj)return false
        floating=floating.concat([obj])
        obj.positionWindow(p)
        obj.show()
        if(!p)obj.raise()
        scheduleWindows()
        return true
    }
    function dockWindow(obj) {
        gotoPage(2)
        Qt.callLater(function(){
            if(workspace.item && workspace.item.returnWindow && workspace.item.returnWindow(obj.kind))obj.close()
            else App.showMessage(Ui.t("请先留出停靠空间","Make room to dock this meter"))
        })
    }
    function menuItems(i) {
        if(i===0) return [
            act(Ui.t("打开音频文件…","Open audio…"),"file-audio",()=>openFiles(4),"Ctrl+O"),
            act(Ui.t("添加文件夹…","Add folder…"),"folder-plus",()=>openFolder(1),"Ctrl+Shift+O"),
            act(Ui.t("导入歌词…","Import lyrics…"),"file-text",()=>openLyrics(selectedTrack),"",selectedTrack.type==="file"),
            act(Ui.t("提取封面…","Extract artwork…"),"image",()=>extractArt(selectedTrack),"",!!App.artUrl(selectedTrack)),
            act(Ui.t("歌曲信息…","Track information…"),"info",()=>openDetails(selectedTrack),"Alt+I",selectedTrack.type==="file"),
            act(Ui.t("打开网络流…","Open stream…"),"radio",()=>openDialog("stream"),"Ctrl+U"),{},
            act(Ui.t("载入工程…","Open project…"),"folder-open",()=>pick("project")),
            act(Ui.t("保存工程…","Save project…"),"save",()=>saveAs("project","auralis"),"Ctrl+S"),
            act(Ui.t("导出播放列表…","Export playlist…"),"list-music",()=>saveAs("playlist","m3u8")),
            act(Ui.t("导出音频…","Render audio…"),"file-down",()=>openDialog("render"),"Ctrl+E"),{},
            act(Ui.t("退出","Exit"),"x",()=>win.close(),"Alt+F4")]
        if(i===1)return [
            act(Ui.t("资源栏","Sources"),leftOpen?"check":"panel-left",()=>{leftOpen=!leftOpen;saveLayout()},"Ctrl+1"),
            act(Ui.t("属性栏","Inspector"),rightOpen?"check":"panel-right",()=>{rightOpen=!rightOpen;saveLayout()},"Ctrl+2"),
            act(Ui.t("侧栏收起时悬停展开","Reveal hidden sidebars on hover"),pageLayout.autoHide===false?"pin":"check",()=>saveLayout({autoHide:pageLayout.autoHide===false})),
            act(Ui.t("全屏","Full screen"),"maximize",()=>toggleFullscreen(),"F11"),{},
            act(Ui.t("浮动频谱仪","Floating spectrum"),"external-link",()=>showInstrument("spectrum")),
            act(Ui.t("导入布局…","Import layout…"),"upload",()=>pick("layout")),
            act(Ui.t("导出布局…","Export layout…"),"download",()=>saveAs("layout","json")),
            act(Ui.t("恢复当前布局","Reset current layout"),"rotate-ccw",()=>resetLayout())]
        if(i===2)return [
            act(Ui.t("沉浸播放","Immersive player"),"disc-3",()=>openListening(),"Alt+2"),
            act(Ui.t("播放工作台","Player workspace"),"audio-lines",()=>gotoPage(1),"Ctrl+Alt+2"),
            act(Ui.t("迷你播放器","Mini player"),"panels-top-left",()=>openMini(),"Ctrl+Shift+M"),
            act(Ui.t("桌面歌词","Desktop lyrics"),"align-justify",()=>openMini(true),"Ctrl+Shift+L"),{},
            act(Ui.t("播放 / 暂停","Play / pause"),"play",()=>App.toggle(),"Space"),
            act(Ui.t("停止","Stop"),"square",()=>App.stop(),"S"),
            act(Ui.t("上一首","Previous"),"skip-back",()=>App.next(-1),"Ctrl+←"),
            act(Ui.t("下一首","Next"),"skip-forward",()=>App.next(1),"Ctrl+→"),{},
            act(Ui.t("信号路径…","Signal path…"),"route",()=>openDialog("route")),
            act(Ui.t("精确定位…","Go to position…"),"crosshair",()=>openDialog("position"),"Ctrl+G"),
            act(Ui.t("设为 A 点","Set A"),"flag",()=>App.setLoop(App.position,App.loopB,false),"["),
            act(Ui.t("设为 B 点并循环","Set B and loop"),"repeat",()=>App.setLoop(App.loopA<0?0:App.loopA,App.position,true),"]"),
            act(Ui.t("添加标记…","Add marker…"),"bookmark-plus",()=>openDialog("marker"),"M")]
        if(i===3)return [
            /*@full*/
            act(Ui.t("本地 AI 搜索","Local AI search"),"scan-search",()=>openAi(selectedTrack,0),"Ctrl+K"),
            act(Ui.t("音源分离…","Separate stems…"),"split",()=>openAi(selectedTrack,2),"",selectedTrack.type==="file"),
            act(Ui.t("音符识别…","Extract notes…"),"music-2",()=>openAi(selectedTrack,3),"",selectedTrack.type==="file"),{},
            /*@end*/
            act(Ui.t("分析当前音频","Analyze track"),"chart-area",()=>App.analyzeNow(false,true),"F5",!App.job.active),
            act(Ui.t("测量选区","Measure range"),"scan-line",()=>App.analyzeNow(true,true),"",App.to>App.from),
            act(Ui.t("测量快照…","Measurement snapshot…"),"camera",()=>openDialog("snapshot"),"",!App.compare.round),
            act(Ui.t("标记区域测量…","Marked ranges…"),"bookmark",()=>markedRanges()),
            act(Ui.t("批量分析媒体库","Analyze filtered library"),"library",()=>App.analyzeBatch(true)),
            act(Ui.t("冻结实时仪表","Freeze live views"),frozen?"check":"snowflake",()=>frozen=!frozen,"F"),
            act(Ui.t("重置电平","Reset meters"),"refresh-cw",()=>App.resetMeters()),{},
            act(Ui.t("导出分析报告…","Export report…"),"file-chart-column",()=>saveAs("report"),"",App.report.frames>0),
            act(Ui.t("导出频谱…","Export spectrum…"),"chart-line",()=>saveAs("spectrum")),
            act(Ui.t("保存实时快照…","Save snapshot…"),"camera",()=>saveAs("live","json"))]
        if(i===4)return [
            act(Ui.t("DSP 处理链","DSP chain"),"sliders-vertical",()=>gotoPage(6)),
            act(Ui.t("整体旁路","Bypass all"),App.dsp.bypass?"check":"power",()=>App.changeDsp("bypass",!App.dsp.bypass),"Ctrl+B"),
            act(Ui.t("导入预设…","Load preset…"),"upload",()=>pick("dsp")),
            act(Ui.t("导出预设…","Export preset…"),"save",()=>saveAs("dsp","json"))]
        if(i===5)return [
            act(Ui.t("信号发生器","Signal generator"),"waves",()=>gotoPage(7)),
            act(Ui.t("输入与回环…","Inputs & loopback…"),"mic",()=>openDialog("input")),
            act(Ui.t("音频设备…","Audio device…"),"speaker",()=>openSettings(1)),{},
            act(Ui.t("设置…","Settings…"),"settings",()=>openSettings(),"Ctrl+,")]
        return [
            act(Ui.t("工作站手册","User guide"),"book-open",()=>openHandbook(),"F1"),
            act(Ui.t("精度验证","Accuracy results"),"badge-check",()=>openAccuracy()),
            act(Ui.t("键盘快捷键","Keyboard shortcuts"),"keyboard",()=>openSettings(4)),
            act(Ui.t("诊断信息","Diagnostics"),"cpu",()=>openSettings(5)),
            act(Ui.t("关于 Auralis","About Auralis"),"info",()=>openSettings(6))]
    }
    Component.onCompleted:{Ui.shell=win;ready=true;restoreLayout();Qt.callLater(restoreWindows);Qt.callLater(restoreTools)}
    onPageChanged:if(ready)Qt.callLater(restoreLayout)
    onClosing: {
        saveLayout();rememberWindows();leaving=true;mini.close()
        for(let t of tools.slice())if(t)t.close()
        App.persist()
        let windows=floating.slice()
        for(let w of windows)if(w)w.close()
    }
    Connections {
        target:App
        function onMessage(text) {if(win.activeOwner()===win){notice.text=text;notice.open()}}
        function onRequestPage(page) {win.gotoPage(page)}
        function onRequestSettings() {win.openSettings()}
        function onProjectLoaded() {win.listening=false;win.restoreLayout();win.restoreWindows();win.restoreTools()}
    }
    FileDialog {
        id:files;objectName:"audioPicker"
        title:Ui.t("打开音频","Open audio")
        fileMode:FileDialog.OpenFiles
        nameFilters:[win.audioFilter,"MP3 (*.mp3)","FLAC / WAVE (*.flac *.wav *.wave)","DSD / SACD (*.dsf *.dff *.dsd *.iso)",Ui.t("播放列表","Playlists")+" (*.cue *.m3u *.m3u8 *.pls)",win.allFilter]
        onAccepted:App.openUrls(selectedFiles,win.importAction)
    }
    FileDialog {
        id:lyricFile
        property string trackId:""
        fileMode:FileDialog.OpenFile
        title:Ui.t("导入歌词","Import lyrics")
        nameFilters:[Ui.t("歌词和字幕","Lyrics and captions")+" (*.lrc *.ttml *.yrc *.txt *.srt *.vtt)","LRC (*.lrc)","TTML / YRC (*.ttml *.yrc)","TXT (*.txt)","SRT / WebVTT (*.srt *.vtt)"]
        onAccepted:App.importLyrics(trackId,selectedFile)
    }
    TrackDetails {id:trackDetails}
    FolderDialog {id:folders;title:Ui.t("扫描音乐文件夹","Scan music folder");onAccepted:App.openPath(selectedFolder.toString(),win.importAction)}
    FileDialog {
        id:opener;title:Ui.t("载入文件","Load file")
        nameFilters:win.pickFilters;fileMode:FileDialog.OpenFile
        onAccepted:App.importFile(selectedFile.toString(),win.loadType)
    }
    FileDialog {
        id:saver;fileMode:FileDialog.SaveFile;title:Ui.t("另存为","Save as")
        nameFilters:win.saveFilters;defaultSuffix:win.saveSuffix
        onAccepted:win.saveResult(selectedFile.toString())
        onRejected:win.saveOptions=({})
    }
    PopupList {id:actions;parent:Overlay.overlay}
    SettingsPane {id:settings}
    Handbook {id:handbook}
    Accuracy {id:accuracyPanel}
    /*@full*/
    Connections {
        target:Mcp
        function onShowView(page,detail){
            if(page==="ai"){
                const index=["terms","similar","separate","notes","voice","speech","tags"].indexOf(detail)
                win.openAi(App.current,Math.max(0,index))
                if(detail==="queue")Qt.callLater(()=>localAi.showQueue())
                return
            }
            const i=["library","player","live","offline","quality","compare","dsp","measurement"].indexOf(page)
            win.gotoPage(i)
            if(!detail)return
            Qt.callLater(()=>{
                if(i>=5){let tool=win.tools.find(t=>t && t.page===i);if(tool)tool.showPanel(detail)}
                else if(win.page===i && workspace.item) {
                    if(i===4)workspace.item.showPanel(detail)
                    if(i===3)workspace.item.kindIndex=Ui.offlineKinds.indexOf(detail)
                }
            })
        }
    }
    AiStudio {id:localAi}
    /*@end*/
    Dialogs {id:dialogs}
    Organize {id:organizer}
    MarkedRanges {id:marked}
    Sheet {
        id:chooseFormat;objectName:"formatPicker"
        property var types:[]
        heading:win.saveType==="library"&&win.saveOptions.ids?
            (win.saveOptions.filtered?Ui.t("导出筛选结果","Export filtered"):Ui.t("导出所选","Export selection"))+" · "+win.saveOptions.ids.length:
            Ui.t("选择导出格式","Export format")
        glyph:"download"
        width:390;height:82+types.length*45
        ColumnLayout {
            anchors.fill:parent;anchors.margins:15;spacing:5
            Repeater {
                model:chooseFormat.types
                Btn {
                    required property string modelData
                    Layout.fillWidth:true;Layout.fillHeight:true;alignLeft:true
                    glyph:({"pdf":"file-text","html":"globe","csv":"file-spreadsheet","json":"file-json","svg":"chart-line"})[modelData]
                    text:modelData.toUpperCase()+"    "+({"pdf":Ui.t("可打印报告","Printable report"),"html":Ui.t("网页报告","Web report"),"csv":Ui.t("表格数据","Table data"),"json":Ui.t("结构化数据","Structured data"),"svg":Ui.t("矢量频谱","Vector spectrum")})[modelData]
                    onClicked:{let ext=modelData;chooseFormat.close();win.saveAs(win.saveType,ext,win.saveOptions)}
                }
            }
        }
    }
    Component {id:floatComponent;FloatingScope {}}
    Notice {id:notice;bottomSpace:win.page===0?176:116}
    Component {id:toolFactory;ToolWindow{}}
    ColumnLayout {
        visible:!win.listening
        anchors.fill:parent;spacing:0
        Rectangle {
            Layout.fillWidth:true;Layout.preferredHeight:39;color:Ui.panel
            RowLayout {
                anchors.fill:parent;anchors.leftMargin:13;anchors.rightMargin:10;spacing:2
                Image {source:"qrc:/assets/brand.png";sourceSize.width:64;sourceSize.height:64;Layout.preferredWidth:25;Layout.preferredHeight:25}
                Txt {Layout.leftMargin:5;text:Qt.application.name;size:17;strong:true;font.family:Ui.latin;color:Ui.ink}
                Line {vertical:true;color:Ui.rim;Layout.leftMargin:13;Layout.rightMargin:9}
                Repeater {
                    model: Ui.en?["File","View","Playback","Analysis","DSP","Tools","Help"]:["文件","视图","播放","分析","DSP","工具","帮助"]
                    delegate: Btn {
                        required property string modelData;required property int index
                        text:modelData;flat:true;height:27
                        onClicked:win.popup(this,win.menuItems(index))
                    }
                }
                Item {Layout.fillWidth:true}
                Btn {
                    flat:true;glyph:"route";iconSize:16
                    text:Ui.dsdActive?Ui.dsdOutput:App.status && App.device.direct?"PCM":win.width>1290?Ui.t("信号路径","Signal path"):""
                    ink:App.status && App.device.direct?Ui.green:Ui.muted
                    tip:Ui.t("查看实际格式和音频处理","Inspect the audio signal path")
                    onClicked:win.openDialog("route")
                }
                Rectangle {visible:App.device.name!==undefined;width:6;height:6;radius:3;color:App.device.waiting?Ui.amber:Ui.green}
                Btn {
                    flat:true;glyph:App.device.capture?"mic":"headphones";iconSize:15
                    text:win.width<1110*Ui.scale?"":App.device.name?((App.device.asio?"ASIO":App.device.exclusive?"WASAPI EX":"WASAPI")+"   ·   "+Ui.rate(App.device.rate)):Ui.t("选择设备","Choose device")
                    ink:Ui.muted;tip:App.device.name||text;onClicked:win.openSettings(1)
                }
                Line {vertical:true;color:Ui.rim;Layout.leftMargin:6;Layout.rightMargin:7}
                /*@full*/Btn {glyph:"scan-search";text:Ai.state.busy?"AI  "+(Ai.state.progress||0)+"%":"AI";flat:true;ink:Ai.state.busy?Ui.accent:Ui.text;onClicked:win.openAi(win.selectedTrack,Ai.state.busy?({similar:1,separate:2,notes:3,voice:4,speech:5,tags:6})[Ai.state.operation]||0:0);tip:Ui.t("本地搜索和音源分离","Local search & separation")+"  Ctrl+K"}/*@end*/
                Btn {glyph:"settings";text:win.width<1050*Ui.scale?"":Ui.t("设置","Settings");flat:true;onClicked:win.openSettings(0);tip:Ui.t("设置","Settings")+"  Ctrl+,"}
            }
        }
        Line {Layout.fillWidth:true}
        Rectangle {
            Layout.fillWidth:true;Layout.preferredHeight:45;color:Ui.base
            RowLayout {
                anchors.fill:parent;anchors.leftMargin:10;anchors.rightMargin:10;spacing:2
                Repeater {
                    model:Ui.pages
                    delegate:Btn {
                        required property int index
                        required property string modelData
                        glyph:Ui.en && win.width<1120*Ui.scale && index<5?"":Ui.pageIcons[index];text:modelData;iconSize:16
                        flat:true;active:win.page===index
                        back:active?Ui.tint:hovered?Ui.ctrl:"transparent"
                        ink:active?Ui.accent:hovered?Ui.ink:Ui.muted
                        Layout.preferredWidth:implicitWidth+(win.compact?0:6)
                        Layout.preferredHeight:32
                        onClicked:if(index===1)win.openListening();else win.gotoPage(index)
                        Layout.leftMargin:index===5?(win.narrow?8:19):0
                        Rectangle {visible:index===5;anchors.verticalCenter:parent.verticalCenter;x:win.narrow?-5:-11;width:1;height:21;color:Ui.rim}
                        Rectangle {visible:index>=5 && win.tools.some(t=>t && t.page===index);width:4;height:4;radius:2;color:Ui.accent;anchors.horizontalCenter:parent.horizontalCenter;anchors.bottom:parent.bottom}
                        tip:(index>=5?Ui.t("独立窗口","Separate window")+"  ":"")+"Alt+"+(index+1)
                    }
                }
                Item {Layout.fillWidth:true}
                Btn {glyph:"panel-left";iconSize:17;flat:true;ink:win.leftOpen?Ui.text:Ui.dim;tip:Ui.t("资源栏","Sources")+"  Ctrl+1";onClicked:{win.leftOpen=!win.leftOpen;win.saveLayout()}}
                Btn {glyph:"panel-right";iconSize:17;flat:true;ink:win.rightOpen?Ui.text:Ui.dim;tip:Ui.t("属性栏","Inspector")+"  Ctrl+2";onClicked:{win.rightOpen=!win.rightOpen;win.saveLayout()}}
                Btn {glyph:"maximize";iconSize:16;flat:true;tip:Ui.t("全屏","Full screen")+"  F11";onClicked:win.toggleFullscreen()}
            }
        }
        Line {Layout.fillWidth:true;color:Ui.hair}
        SplitView {
            id:split
            Layout.fillWidth:true;Layout.fillHeight:true;Layout.minimumHeight:200
            Layout.margins:8
            onResizingChanged:if(!resizing)win.saveLayout()
            handle:Rectangle {
                implicitWidth:7
                color:SplitHandle.pressed?Ui.tint:Ui.bg
                Rectangle {width:2;height:36;radius:1;anchors.centerIn:parent;color:parent.SplitHandle.hovered?Ui.accent:Ui.rim}
            }
            Sources {
                id:resource
                visible:win.leftOpen
                SplitView.minimumWidth:178;SplitView.maximumWidth:Math.min(370,win.width*.27)
                SplitView.preferredWidth:236
            }
            Loader {
                id:workspace;objectName:"workspace"
                SplitView.fillWidth:true;SplitView.minimumWidth:490
                clip:true
                source:["LibraryPane","PlayerPane","LivePane","OfflinePane","QualityPane"][win.page]+".qml"
            }
            Inspector {
                id:inspector
                visible:win.rightOpen
                SplitView.minimumWidth:215;SplitView.maximumWidth:Math.min(410,win.width*.32)
                SplitView.preferredWidth:264
            }
        }
        Transport {id:transport;Layout.fillWidth:true;Layout.preferredHeight:win.height<760?99:110}
    }
    SidePeek {
        visible:!win.listening && !win.leftOpen && win.pageLayout.autoHide!==false
        y:split.y;height:split.height;anchors.left:parent.left
        panelWidth:Ui.clamp(win.pageLayout.left||236,204,365)
        panel:Component{Sources{}}
        onPin:{win.leftOpen=true;win.saveLayout()}
    }
    SidePeek {
        visible:!win.listening && !win.rightOpen && win.pageLayout.autoHide!==false;rightEdge:true
        y:split.y;height:split.height;anchors.right:parent.right
        panelWidth:Ui.clamp(win.pageLayout.right||264,235,400)
        panel:Component{Inspector{}}
        onPin:{win.rightOpen=true;win.saveLayout()}
    }
    Loader {
        id:playerLayer
        anchors.fill:parent
        active:win.listening
        focus:active
        source:"ListeningPage.qml"
        onLoaded:item.forceActiveFocus()
    }
    MiniPlayer {id:mini}
    DropArea {
        id:drop
        anchors.fill:parent
        property bool lyrics:false
        function isLyrics(urls){return urls.length===1 && /\.(lrc|ttml|yrc|srt|vtt|txt)$/i.test(urls[0].toString())}
        onEntered:event=>lyrics=event.hasUrls && isLyrics(event.urls)
        onDropped: event=>{
            if(!event.hasUrls)return
            if(drop.isLyrics(event.urls))
                App.importLyrics(win.selectedTrack.id||"",event.urls[0])
            else App.openUrls(event.urls,4)
            event.acceptProposedAction()
        }
        Rectangle {
            anchors.fill:parent;anchors.margins:10;radius:8;visible:drop.containsDrag
            color:Ui.alpha(Ui.bg,.9);border.width:2;border.color:Ui.accent
            Column {anchors.centerIn:parent;spacing:15
                Icon {name:drop.lyrics?"file-text":"file-plus";side:52;anchors.horizontalCenter:parent.horizontalCenter;ink:Ui.accent}
                Txt {
                    width:win.width*.75;horizontalAlignment:Text.AlignHCenter
                    text:drop.lyrics?(win.selectedTrack.type==="file"?Ui.t("导入歌词","Import lyrics")+"  ·  "+Ui.title(win.selectedTrack):Ui.t("请先选择本地歌曲","Select a local track first")):Ui.t("松开以打开音频或文件夹","Drop audio files or folders here")
                    size:19;strong:true;color:Ui.ink
                }
            }
        }
    }
    /*@full*/Shortcut {sequence:"Ctrl+K";enabled:!win.popupActive;onActivated:win.openAi(win.selectedTrack,0)}/*@end*/
    Shortcut {sequence:"Alt+I";enabled:!win.popupActive && win.selectedTrack.type==="file";onActivated:win.openDetails(win.selectedTrack)}
    Shortcut {sequence:"Ctrl+O";enabled:!win.popupActive;onActivated:win.openFiles(4)}
    Shortcut {sequence:"Ctrl+Shift+O";enabled:!win.popupActive;onActivated:win.openFolder(1)}
    Shortcut {sequence:"Ctrl+U";enabled:!win.popupActive;onActivated:win.openDialog("stream")}
    Shortcut {sequence:"Ctrl+G";enabled:!win.popupActive;onActivated:win.openDialog("position")}
    Shortcut {sequence:"Ctrl+S";enabled:!win.popupActive;onActivated:win.saveAs("project","auralis")}
    Shortcut {sequence:"Ctrl+E";enabled:!win.popupActive;onActivated:win.openDialog("render")}
    Shortcut {sequence:"Ctrl+,";onActivated:win.openSettings()}
    Shortcut {sequence:"Ctrl+B";onActivated:App.changeDsp("bypass",!App.dsp.bypass)}
    Shortcut {sequence:"Ctrl+1";enabled:!win.listening;onActivated:{win.leftOpen=!win.leftOpen;win.saveLayout()}}
    Shortcut {sequence:"Ctrl+2";enabled:!win.listening;onActivated:{win.rightOpen=!win.rightOpen;win.saveLayout()}}
    Shortcut {sequence:"Ctrl+Alt+2";enabled:!win.popupActive;onActivated:win.gotoPage(1)}
    Shortcut {sequence:"Ctrl+D";enabled:!win.popupActive && !win.controlsFocus && App.current.type==="file" && !App.compare.round;onActivated:win.collect([App.current.id])}
    Shortcut {sequence:"Ctrl+Shift+M";enabled:!win.popupActive;onActivated:win.openMini()}
    Shortcut {sequence:"Ctrl+Shift+L";enabled:!win.popupActive;onActivated:win.openMini(true)}
    Shortcut {sequence:"F1";enabled:!win.popupActive;onActivated:win.openHandbook()}
    Shortcut {sequence:"F5";enabled:!win.popupActive;onActivated:App.analyzeNow(false,true)}
    Shortcut {sequence:"F11";onActivated:win.toggleFullscreen()}
    Shortcut {sequences:["Space","Media Toggle Play Pause"];enabled:!win.controlsFocus && !win.popupActive;onActivated:App.toggle()}
    Shortcut {sequences:["S","Media Stop"];enabled:!win.controlsFocus && !win.popupActive;onActivated:App.stop()}
    Shortcut {sequence:"F";enabled:!win.controlsFocus && !win.popupActive;onActivated:win.frozen=!win.frozen}
    Shortcut {sequence:"M";enabled:!win.controlsFocus && !win.popupActive;onActivated:win.openDialog("marker")}
    Shortcut {sequence:"[";enabled:!win.controlsFocus && !win.popupActive;onActivated:App.setLoop(App.position,App.loopB,false)}
    Shortcut {sequence:"]";enabled:!win.controlsFocus && !win.popupActive;onActivated:App.setLoop(App.loopA<0?0:App.loopA,App.position,true)}
    Shortcut {sequences:["Ctrl+Left","Media Previous"];enabled:!win.controlsFocus;onActivated:App.next(-1)}
    Shortcut {sequences:["Ctrl+Right","Media Next"];enabled:!win.controlsFocus;onActivated:App.next(1)}
    Shortcut {sequence:"Left";enabled:!win.controlsFocus && !win.popupActive;onActivated:App.seek(App.position-5)}
    Shortcut {sequence:"Right";enabled:!win.controlsFocus && !win.popupActive;onActivated:App.seek(App.position+5)}
    Shortcut {
        sequence:"Ctrl+A"
        enabled:!win.listening && win.page===0 && !win.controlsFocus && !win.popupActive && App.library.count>0
        onActivated:workspace.item.selectVisible()
    }
    Shortcut {
        sequence:"Escape"
        readonly property bool selection:win.page===0 && !win.controlsFocus && !!workspace.item?.selected?.length
        enabled:!win.controlsFocus && !win.popupActive && (win.listening || selection || win.fullScreenMode)
        onActivated:if(win.listening)playerLayer.item.back();else if(selection)workspace.item.setRows([]);else win.showNormal()
    }
    Instantiator {
        model:8
        delegate:Shortcut {required property int index;sequence:"Alt+"+(index+1);enabled:!win.popupActive;onActivated:if(index===1)win.openListening();else win.gotoPage(index)}
    }
}

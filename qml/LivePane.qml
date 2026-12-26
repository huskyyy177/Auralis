import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import Auralis
import "Dock.js" as Dock

Item {
    id:desk
    readonly property var defaults:["spectrum","spectrogram","phase","scope","loudness","rta"]
    property var instruments:defaults.slice()
    property int layoutIndex:2
    property int solo:-1
    property int destination:-1
    property string dropMode:""
    property var custom:null
    readonly property var tree:custom||Dock.preset(layoutIndex,instruments,zone.width>840)
    readonly property var geometryMap:Dock.layout(tree,zone.width,zone.height)
    readonly property int count:geometryMap.cells.length
    readonly property bool frozen:Ui.shell ? Ui.shell.frozen : false
    readonly property var layoutNames:Ui.en?["Single","Stacked","Three views","Quad","Six views","Custom"]:["单仪表","上下双视图","三视图","四宫格","六视图","自定义"]
    readonly property var modeNames:({"left":Ui.t("左侧拆分","Split left"),"right":Ui.t("右侧拆分","Split right"),"top":Ui.t("向上拆分","Split above"),"bottom":Ui.t("向下拆分","Split below"),"tab":Ui.t("合并标签","Stack tabs"),"swap":Ui.t("交换仪表","Swap meters")})
    function restore() {
        let obj=Ui.copy(App.layouts["2"]||{})
        instruments=(obj.kinds && obj.kinds.length===6 && obj.kinds.every(s=>Ui.instruments.includes(s)))?obj.kinds:defaults.slice()
        let preset=Number(obj.layout??2)
        layoutIndex=isFinite(preset)?Ui.clamp(Math.round(preset),0,4):2;solo=-1
        custom=Dock.sanitize(obj.dock,Ui.instruments)
    }
    function save() {
        if(Ui.shell)Ui.shell.saveLayout({kinds:instruments,layout:layoutIndex,dock:custom||{}})
    }
    function usePreset(i) {
        if(i===5) {
            if(!custom){custom=Ui.copy(tree);save()}
            return
        }
        let next=instruments.slice()
        geometryMap.cells.slice(0,6).forEach((c,n)=>{next[n]=c.kind})
        instruments=next;layoutIndex=i;solo=-1;custom=null;save()
    }
    function change(i,name) {
        if(!custom) {
            let next=instruments.slice();next[i]=name;instruments=next
        } else {
            let obj=Ui.copy(tree),node=Dock.at(obj,geometryMap.cells[i].path)
            node.tabs[node.active]=name;custom=obj
        }
        save()
    }
    function activate(i,n) {
        let obj=Ui.copy(tree),node=Dock.at(obj,geometryMap.cells[i].path)
        node.active=Ui.clamp(n,0,node.tabs.length-1)
        custom=obj;save()
    }
    function applyTree(obj) {
        const next=Dock.sanitize(obj,Ui.instruments)
        if(!next) {App.showMessage(Ui.t("布局最多容纳 10 个面板","A layout supports up to 10 panels"));return}
        const min=Dock.minimum(next)
        const old=Dock.minimum(tree)
        if((min.w>zone.width+1 && min.w>old.w) || (min.h>zone.height+1 && min.h>old.h)) {
            App.showMessage(Ui.t("此处空间不足，可先隐藏侧栏或合并为标签","Insufficient space. Hide a sidebar or stack tabs."));return
        }
        solo=-1;custom=next;save()
    }
    function addPanel(i,side,kind) {
        let cell=geometryMap.cells[i]
        if(!cell)return
        if(side==="tab" && cell.tabs.length>=12) {App.showMessage(Ui.t("每个面板最多 12 个标签","Maximum of 12 tabs per panel"));return}
        let used=[]
        for(let c of geometryMap.cells)used=used.concat(c.tabs)
        const next=kind||Ui.instruments.find(x=>!used.includes(x))||"spectrum"
        applyTree(Dock.insert(Ui.copy(tree),cell.path,Dock.leaf(next),side))
    }
    function closeTab(i,n) {
        let cell=geometryMap.cells[i]
        if(!cell || (count===1 && cell.tabs.length===1))return
        applyTree(Dock.remove(Ui.copy(tree),cell.path,n>=0?n:cell.active))
    }
    function detach(i) {
        let cell=geometryMap.cells[i]
        if(cell && Ui.shell.showInstrument(cell.kind))closeTab(i,cell.active)
    }
    function returnWindow(kind) {
        let i=solo>=0?solo:0
        if(geometryMap.cells[i].tabs.includes(kind)) {activate(i,geometryMap.cells[i].tabs.indexOf(kind));return true}
        if(geometryMap.cells[i].tabs.length>=12)return false
        let before=tree
        addPanel(i,"tab",kind)
        return tree!==before
    }
    function drag(i,x,y,release) {
        let from=geometryMap.cells[i],to=-1,mode=""
        for(let n=0;n<count;n++) {
            let item=tiles.itemAt(n)
            if(!item || !item.visible)continue
            let p=item.mapFromItem(null,x,y)
            if(item.contains(p)){to=n;mode=Dock.target(geometryMap.cells[n],p);break}
        }
        if(i===to && (from.tabs.length===1 || mode==="tab" || mode==="swap"))mode=""
        if(!release) {destination=mode?to:-1;dropMode=mode;return}
        destination=-1;dropMode=""
        if(to<0) {
            const p=zone.mapFromItem(null,x,y)
            if(!zone.contains(p))detach(i)
            return
        }
        if(!mode)return
        const target=geometryMap.cells[to]
        if(mode==="tab" && target.tabs.length>=12)return
        applyTree(Dock.exchange(Ui.copy(tree),from.path,target.path,mode))
    }
    Component.onCompleted:restore()
    Connections {target:Ui.shell;function onSyncLayout(){desk.restore()}}
    ColumnLayout {
        anchors.fill:parent;spacing:6
        Box {
            Layout.fillWidth:true;Layout.preferredHeight:43
            RowLayout {
                anchors.fill:parent;anchors.leftMargin:12;anchors.rightMargin:6;spacing:6
                Rectangle {width:7;height:7;radius:4;color:desk.frozen?Ui.amber:App.status===1?Ui.green:Ui.accent}
                Txt {
                    text:desk.frozen?Ui.t("仪表冻结","Frozen"):App.status===1?Ui.t("实时分析","Live signal"):App.status===2?Ui.t("播放暂停","Paused"):App.meters.preview?Ui.t("片段预览","Preview"):Ui.t("实时分析","Live analysis")
                    color:desk.frozen?Ui.amber:App.status===1?Ui.green:Ui.accent;strong:true;size:12
                }
                Txt {visible:desk.width>760 && App.meters.preview===true && App.status===0;text:Ui.time(App.meters.previewStart)+" – "+Ui.time(App.meters.previewEnd);color:Ui.dim;numeric:true;size:10}
                Line {vertical:true;Layout.preferredHeight:17;Layout.leftMargin:5;Layout.rightMargin:1;color:Ui.rim}
                Choice {flat:true;model:Ui.taps;selectedIndex:App.prefs.tap;Layout.preferredWidth:Ui.en?117:104;onActivated:i=>App.setting("tap",i)}
                Item {Layout.fillWidth:true}
                Btn {visible:desk.solo>=0;text:Ui.t("还原","Restore");glyph:"minimize-2";flat:true;active:true;onClicked:desk.solo=-1}
                Btn {glyph:desk.frozen?"play":"snowflake";text:desk.width>705?(desk.frozen?Ui.t("恢复","Resume"):Ui.t("冻结","Freeze")):"";active:desk.frozen;flat:true;tip:"F";onClicked:Ui.shell.frozen=!Ui.shell.frozen}
                Btn {glyph:"rotate-ccw";flat:true;iconSize:15;tip:Ui.t("重置电平与峰值","Reset level and peak history");onClicked:App.resetMeters()}
                Line {vertical:true;Layout.preferredHeight:17;color:Ui.rim}
                Btn {glyph:"plus";flat:true;implicitWidth:25;iconSize:15;tip:Ui.t("添加仪表标签","Add meter tab");onClicked:desk.addPanel(Math.max(0,desk.solo),"tab","spectrum")}
                Choice {
                    model:desk.layoutNames;selectedIndex:desk.custom?5:desk.layoutIndex;flat:true
                    Layout.preferredWidth:Ui.en?111:91
                    onActivated:i=>desk.usePreset(i)
                }
                Btn {glyph:"camera";flat:true;tip:Ui.t("保存工作区截图","Save workspace PNG");onClicked:Ui.shell.snapshot(zone)}
            }
        }
        Item {
            id:zone
            Layout.fillWidth:true;Layout.fillHeight:true;clip:true
            Repeater {
                id:tiles;model:desk.count
                Item {
                    id:cell
                    required property int index
                    readonly property var info:desk.geometryMap.cells[index]||({x:0,y:0,w:1,h:1,kind:"spectrum",tabs:[],active:0})
                    x:desk.solo>=0?0:info.x;y:desk.solo>=0?0:info.y
                    width:desk.solo>=0?zone.width:Math.max(1,info.w);height:desk.solo>=0?zone.height:Math.max(1,info.h)
                    clip:true;visible:desk.solo===-1 || desk.solo===index
                    Instrument {
                        anchors.fill:parent;anchors.bottomMargin:tabs.visible?30:0
                        kind:cell.info.kind
                        globalFreeze:desk.frozen
                        maximized:desk.solo===cell.index
                        dragEnabled:!maximized
                        canClose:desk.count>1 || cell.info.tabs.length>1
                        onChooseKind:name=>desk.change(cell.index,name)
                        onExpand:desk.solo=desk.solo===cell.index?-1:cell.index
                        onFloatOut:desk.detach(cell.index)
                        onDragMoved:(x,y)=>desk.drag(cell.index,x,y,false)
                        onDragFinished:(x,y)=>desk.drag(cell.index,x,y,true)
                        onDragCancelled:{desk.destination=-1;desk.dropMode=""}
                        onDockAction:side=>{if(side==="close")desk.closeTab(cell.index,-1);else desk.addPanel(cell.index,side)}
                    }
                    RowLayout {
                        id:tabs
                        anchors.left:parent.left;anchors.right:parent.right;anchors.bottom:parent.bottom
                        height:28;spacing:2;visible:cell.info.tabs.length>1
                        ListView {
                            id:tabList
                            Layout.fillHeight:true;Layout.fillWidth:true;clip:true
                            model:tabs.visible?cell.info.tabs:[]
                            orientation:ListView.Horizontal;spacing:2;currentIndex:cell.info.active
                            highlightMoveDuration:0;boundsBehavior:Flickable.StopAtBounds
                            delegate:Btn {
                                required property int index;required property string modelData
                                height:27;fontSize:11;active:cell.info.active===index
                                flat:true;text:Ui.instrumentNames[Ui.instruments.indexOf(modelData)]||""
                                onClicked:desk.activate(cell.index,index)
                            }
                        }
                        Btn {glyph:"chevron-right";flat:true;implicitWidth:21;iconSize:13;tip:Ui.t("下一标签","Next tab");onClicked:desk.activate(cell.index,(cell.info.active+1)%cell.info.tabs.length)}
                        Btn {glyph:"x";flat:true;implicitWidth:22;iconSize:13;tip:Ui.t("关闭标签","Close tab");onClicked:desk.closeTab(cell.index,-1)}
                    }
                    Rectangle {
                        visible:desk.destination===cell.index
                        x:desk.dropMode==="right"?parent.width*.5:0
                        y:desk.dropMode==="bottom"?parent.height*.5:0
                        width:parent.width*(["left","right"].includes(desk.dropMode)?.5:1)
                        height:parent.height*(["top","bottom"].includes(desk.dropMode)?.5:1)
                        color:Ui.alpha(Ui.accent,.18);border.width:2;border.color:Ui.accent;radius:4
                        Rectangle {
                            anchors.centerIn:parent;color:Ui.accent;radius:3;width:label.implicitWidth+20;height:28
                            Txt {id:label;anchors.centerIn:parent;text:desk.modeNames[desk.dropMode]||"";color:Ui.onAccent;strong:true}
                        }
                    }
                }
            }
            Repeater {
                model:desk.solo<0?desk.geometryMap.bars.length:0
                Rectangle {
                    id:bar;required property int index
                    readonly property var info:desk.geometryMap.bars[index]||({x:0,y:0,w:1,h:1})
                    x:info.x;y:info.y;width:info.w;height:info.h;radius:3
                    color:resize.containsMouse||resize.pressed?Ui.tint:"transparent"
                    Rectangle {
                        anchors.centerIn:parent;radius:1;color:resize.pressed?Ui.accent:Ui.rim
                        width:bar.info.axis==="x"?2:29;height:bar.info.axis==="x"?29:2
                    }
                    MouseArea {
                        id:resize;anchors.fill:parent;hoverEnabled:true;preventStealing:true
                        cursorShape:bar.info.axis==="x"?Qt.SplitHCursor:Qt.SplitVCursor
                        onPositionChanged:if(pressed) {
                            let p=mapToItem(zone,mouseX,mouseY),ref=bar.info
                            let tree=Ui.copy(desk.tree)
                            let pos=(ref.axis==="x"?p.x:p.y)-ref.base-3
                            Dock.at(tree,ref.path).ratio=Ui.clamp(pos,ref.lo,ref.hi)/ref.span
                            desk.custom=tree
                        }
                        onReleased:desk.save()
                        onDoubleClicked:{let obj=Ui.copy(desk.tree);Dock.at(obj,bar.info.path).ratio=.5;desk.custom=obj;desk.save()}
                    }
                }
            }
        }
    }
}

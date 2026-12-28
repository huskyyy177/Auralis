import QtQuick
import QtQuick.Layouts
import QtQuick.Controls
import Auralis

Sheet {
    id:manual;objectName:"guideBook"
    heading:Ui.t("工作站手册","User guide")+"    ·    "+Qt.application.name
    glyph:"book-open"
    width:Math.min(974,Overlay.overlay.width-44)
    height:Math.min(720,Overlay.overlay.height-42)
    property int current:0
    property var sections:[]
    readonly property var filtered:{
        const term=query.text.trim().toLocaleLowerCase()
        return sections.filter(page=>!term || page.all.includes(term))
    }
    readonly property var entry:sections[current]||({})
    readonly property var glyphs:["headphones","library","list-music","speaker","activity","chart-area","shield-check","monitor-speaker","arrow-left-right","sliders-vertical","mic","ruler","waves","file-down","keyboard","cpu"/*@full*/,"scan-search","network"/*@end*/,"refresh-cw","disc-3"]
    function read() {
        const data=App.guide(Ui.en).replace(/\r/g,"").split(/\n## /).slice(1)
        sections=data.map((part,i)=>{
            const split=part.indexOf("\n")
            return {id:i,title:part.slice(0,split),body:part.slice(split+1).trim(),all:part.toLocaleLowerCase()}
        })
        if(current>=sections.length)current=0
        query.clear()
    }
    function choose(i) {
        if(i<0 || i>=sections.length)return
        current=i;reader.contentY=0
        const at=filtered.findIndex(e=>e.id===i)
        if(at>=0)nav.positionViewAtIndex(at,ListView.Contain)
    }
    onAboutToShow:read()
    Connections {
        target:Ui;enabled:manual.visible
        function onEnChanged(){manual.read()}
    }
    RowLayout {
        anchors.fill:parent;spacing:0
        Rectangle {
            color:Ui.base;Layout.preferredWidth:Math.min(manual.width*.34,258);Layout.fillHeight:true
            ColumnLayout {
                anchors.fill:parent;anchors.margins:12;spacing:9
                Field {
                    id:query;objectName:"guideQuery";glyph:"search";canClear:true;Layout.fillWidth:true
                    placeholderText:Ui.t("搜索手册","Search this guide")
                    onTextEdited:Qt.callLater(function(){if(manual.filtered.length)manual.choose(manual.filtered[0].id)})
                    onAccepted:if(manual.filtered.length)manual.choose(manual.filtered[0].id)
                }
                ListView {
                    id:nav;model:manual.filtered;Layout.fillWidth:true;Layout.fillHeight:true
                    boundsBehavior:Flickable.StopAtBounds;clip:true;spacing:3
                    delegate:Btn {
                        required property var modelData
                        width:nav.width-5;height:33;alignLeft:true;flat:true
                        active:manual.current===modelData.id
                        text:modelData.title;glyph:manual.glyphs[modelData.id]||"book-open"
                        onClicked:manual.choose(modelData.id)
                    }
                    ScrollBar.vertical:ScrollBar {width:5}
                    Txt {visible:!nav.count;anchors.centerIn:parent;text:Ui.t("没有匹配的章节","No matching chapters");color:Ui.dim}
                }
                Line {Layout.fillWidth:true}
                Btn {
                    Layout.fillWidth:true;alignLeft:true;flat:true;glyph:"languages"
                    text:Ui.en?"简体中文":"English"
                    onClicked:App.setting("language",Ui.en?"zh":"en")
                }
            }
        }
        Line {vertical:true;Layout.fillHeight:true}
        ColumnLayout {
            Layout.fillWidth:true;Layout.fillHeight:true;spacing:0
            ScrollColumn {
                id:reader;Layout.fillWidth:true;Layout.fillHeight:true
                inset:26;spacing:14
                Txt {Layout.fillWidth:true;size:23;color:Ui.ink;strong:true;text:manual.entry.title||""}
                Repeater {
                    model:(manual.entry.body||"").split(/\n{2,}/)
                    delegate:TextEdit {
                        required property string modelData
                        Layout.fillWidth:true;text:modelData;textFormat:TextEdit.MarkdownText
                        color:modelData.startsWith("### ")?Ui.ink:Ui.text
                        readOnly:true;selectByMouse:true;wrapMode:TextEdit.Wrap
                        selectionColor:Ui.accent;selectedTextColor:Ui.onAccent
                        font.family:Ui.font;font.pixelSize:Ui.px(15)
                    }
                }
            }
            Line {Layout.fillWidth:true}
            RowLayout {
                Layout.fillWidth:true;Layout.margins:12;spacing:8
                Txt {text:(manual.current+1)+"   /   "+manual.sections.length;numeric:true;size:11;color:Ui.dim}
                Item {Layout.fillWidth:true}
                Btn {flat:true;glyph:"chevron-left";enabled:manual.current>0;text:Ui.t("上一节","Previous");onClicked:{query.clear();manual.choose(manual.current-1)}}
                Btn {glyph:"chevron-right";enabled:manual.current<manual.sections.length-1;text:Ui.t("下一节","Next");onClicked:{query.clear();manual.choose(manual.current+1)}}
            }
        }
    }
}

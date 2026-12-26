import QtQuick
import QtQuick.Layouts
import Auralis

ColumnLayout {
    id:hints
    required property var result
    readonly property var groups:result.groups||[]
    readonly property bool music:!["Speech","Noise","Field recording"].includes(groups[0]?.[0]?.en||"")
    readonly property var titles:Ui.en?["Source","Instruments","Style","Mood"]:["声音类型","乐器","风格","情绪"]
    signal search(string caption)
    spacing:4
    RowLayout {
        Layout.fillWidth:true;Layout.margins:8
        Txt {text:Ui.t("建议标签","Suggested labels");strong:true;color:Ui.ink;size:14}
        Txt {text:Ui.t("候选与音频的余弦相似度","Cosine similarity to prompt");color:Ui.muted;Layout.fillWidth:true}
        Btn {glyph:"copy";flat:true;text:Ui.t("复制","Copy");onClicked:App.copyText(hints.groups.slice(0,hints.music?4:1).map((g,i)=>hints.titles[i]+"\t"+g.map(x=>(Ui.en?x.en:x.zh)+"  "+Ui.fmt(x.score,4)).join("\t")).join("\n"))}
    }
    Line {Layout.fillWidth:true}
    Item {Layout.fillHeight:true}
    Repeater {
        model:hints.groups
        RowLayout {
            id:category
            required property int index
            required property var modelData
            visible:category.index===0 || hints.music
            Layout.fillWidth:true;Layout.leftMargin:13;Layout.rightMargin:13;Layout.minimumHeight:47;Layout.preferredHeight:54;Layout.maximumHeight:62
            spacing:9
            Txt {text:hints.titles[category.index];Layout.preferredWidth:106;color:Ui.muted;size:13}
            Repeater {
                model:category.modelData
                Rectangle {
                    id:label
                    required property var modelData
                    required property int index
                    color:tap.hovered?Ui.hover:index===0?Ui.tint:Ui.panel;radius:4
                    Layout.fillWidth:true;Layout.preferredWidth:180;Layout.fillHeight:true
                    HoverHandler {id:tap;cursorShape:Qt.PointingHandCursor}
                    TapHandler {onTapped:hints.search(label.modelData.query)}
                    Tip {visible:tap.hovered;text:Ui.t("按此描述搜索","Search this prompt")+" · "+label.modelData.query}
                    RowLayout {
                        anchors.fill:parent;anchors.margins:11;spacing:7
                        Txt {text:Ui.en?label.modelData.en:label.modelData.zh;Layout.fillWidth:true;strong:label.index===0;color:label.index===0?Ui.accent:Ui.ink}
                        Txt {text:Ui.fmt(label.modelData.score,3);numeric:true;color:Ui.text}
                        Icon {name:"search";side:14;ink:Ui.muted}
                    }
                }
            }
        }
    }
    Item {Layout.fillHeight:true}
}

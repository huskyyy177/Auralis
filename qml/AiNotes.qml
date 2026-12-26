import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import Auralis

ColumnLayout {
    id:view
    required property var info
    readonly property bool canSeek:!!info.id && App.current.id===info.id
    function select(n) {
        if(!canSeek)return
        App.selectRange(n.start,n.end)
        App.seek(n.start)
    }
    spacing:5
    RowLayout {
        Layout.fillWidth:true;Layout.margins:7;spacing:8
        Txt {text:Ui.t("音符","Notes")+"   "+(view.info.count||0);strong:true;color:Ui.ink;size:15}
        Txt {text:(view.info.range||"")+"     "+Ui.time(view.info.from||0,true)+" – "+Ui.time((view.info.from||0)+(view.info.length||0),true);numeric:true;color:Ui.muted;Layout.fillWidth:true}
        Btn {glyph:"download";text:"CSV";onClicked:Ui.shell.saveAs("notes","csv",{title:view.info.title})}
        Btn {glyph:"music-2";primary:true;text:Ui.t("导出 MIDI","Export MIDI");onClicked:Ui.shell.saveAs("notes","mid",{title:view.info.title})}
    }
    component Cell:Txt {color:parent.title?Ui.muted:Ui.text;strong:parent.title;numeric:!parent.title;size:12;Layout.fillWidth:true;Layout.preferredWidth:99}
    component Cells: RowLayout {
        id:cells
        property var row:null
        property bool title:!row
        spacing:8
        Cell {text:cells.title?Ui.t("原曲起点","Source start"):Ui.time(cells.row.start,true)}
        Cell {text:cells.title?Ui.t("终点","End"):Ui.time(cells.row.end,true)}
        Cell {Layout.preferredWidth:80;text:cells.title?Ui.t("时长","Length"):Ui.fmt(cells.row.end-cells.row.start,3)+" s"}
        Cell {Layout.preferredWidth:62;color:cells.title?Ui.muted:Ui.accent;text:cells.title?Ui.t("音名","Name"):cells.row.name||""}
        Cell {Layout.preferredWidth:49;text:cells.title?"MIDI":String(cells.row.midi)}
        Cell {Layout.preferredWidth:78;text:cells.title?Ui.t("估计频率","Est. pitch"):Ui.fmt(cells.row.hz,1)+" Hz"}
        Cell {Layout.preferredWidth:77;text:cells.title?Ui.t("力度","Velocity"):String(cells.row.velocity)}
        Cell {Layout.preferredWidth:76;text:cells.title?Ui.t("激活值","Activation"):Ui.fmt(cells.row.score,3)}
        Item {Layout.preferredWidth:32}
    }
    Cells {Layout.fillWidth:true;Layout.leftMargin:12;Layout.rightMargin:21;Layout.preferredHeight:23}
    Line {Layout.fillWidth:true}
    ListView {
        id:notes;Layout.fillHeight:true;Layout.fillWidth:true;clip:true;boundsBehavior:Flickable.StopAtBounds
        model:view.visible?view.info.count||0:0
        ScrollBar.vertical:ScrollBar{width:7}
        delegate:Rectangle {
            id:entry
            required property int index
            readonly property var n:Ai.note(index)
            width:notes.width-9;height:37
            color:hover.hovered?Ui.hover:view.canSeek && App.position>=n.start && App.position<n.end?Ui.tint:index%2===0?Ui.panel:"transparent"
            HoverHandler {id:hover}
            TapHandler {enabled:view.canSeek;onTapped:view.select(entry.n)}
            Cells {anchors.fill:parent;anchors.leftMargin:12;anchors.rightMargin:12;row:entry.n}
            Btn {visible:view.canSeek;anchors.right:parent.right;anchors.rightMargin:12;anchors.verticalCenter:parent.verticalCenter
                glyph:"crosshair";flat:true;tip:Ui.t("定位并选取","Seek and select");onClicked:view.select(entry.n)}
        }
    }
}

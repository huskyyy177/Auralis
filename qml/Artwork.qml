import QtQuick
import Auralis
Rectangle {
    id:art
    property var entry:({})
    property bool showLabel:false
    property int glyphSize:22
    color:Ui.tint
    radius:4;clip:true
    Icon {anchors.centerIn:parent;visible:!cover.visible;name:art.entry.type==="tone"?"audio-waveform":Ui.live(art.entry)?"radio":"disc-3";side:art.glyphSize;ink:Ui.accent}
    Txt {anchors.bottom:parent.bottom;anchors.bottomMargin:10;anchors.horizontalCenter:parent.horizontalCenter;visible:art.showLabel && !cover.visible;text:art.entry.format||"";color:Ui.muted;size:10;numeric:true}
    Image {
        id:cover
        anchors.fill:parent;fillMode:Image.PreserveAspectCrop
        readonly property int edge:{
            const pixels=Math.max(art.width,art.height)*Math.max(1,Screen.devicePixelRatio)
            return pixels<=96?96:pixels<=192?192:pixels<=320?320:pixels<=512?512:pixels<=768?768:1024
        }
        visible:status===Image.Ready && implicitWidth>1
        source:App.artUrl(art.entry)
        asynchronous:true;sourceSize:Qt.size(edge,edge)
        mipmap:true
    }
}

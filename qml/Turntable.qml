import QtQuick
import Auralis

Item {
    id:deck
    objectName:compact?"miniTurntable":"turntable"
    property bool compact:false
    property bool sleeve:App.prefs.playerArt===1
    readonly property string art:Ui.playerArt(sleeve?"sleeve":"round")
    readonly property bool moving:App.status===1 && !App.device.waiting
    readonly property bool rotating:moving && App.prefs.spinCover && !sleeve && visible && Window.visibility!==Window.Minimized
    readonly property int pixels:Math.ceil(width*Screen.devicePixelRatio/128)*128
    readonly property string trackId:App.current.id||""
    readonly property real angle:label.rotation
    function syncSpin(reset) {
        if(reset || sleeve || !App.prefs.spinCover) {
            spin.stop()
            label.rotation=0
        }
        if(rotating) {
            if(spin.paused)spin.resume()
            else if(!spin.running)spin.start()
        } else if(spin.running && !spin.paused)spin.pause()
    }
    onTrackIdChanged:Qt.callLater(syncSpin,true)
    onRotatingChanged:Qt.callLater(syncSpin,false)
    onSleeveChanged:Qt.callLater(syncSpin,true)
    Component.onCompleted:syncSpin(true)
    Repeater {
        model:deck.compact?0:10
        Rectangle {
            required property int index
            anchors.centerIn:parent;anchors.verticalCenterOffset:deck.width*.043
            width:deck.width*(.94+.017*index);height:width
            radius:deck.sleeve?width*(.03+.009*index):width/2
            color:"#03070e";opacity:Ui.light?.036:.07
        }
    }
    Image {
        visible:!deck.sleeve;anchors.fill:parent
        source:visible?"image://cover/vinyl":""
        sourceSize:Qt.size(deck.pixels,deck.pixels);mipmap:true;asynchronous:true
    }
    Image {
        id:label
        anchors.centerIn:parent
        width:parent.width*(deck.sleeve?1:deck.compact?.83:.67);height:width
        source:deck.art;asynchronous:true;mipmap:true
        sourceSize:Qt.size(deck.pixels,deck.pixels)
        opacity:status===Image.Ready?1:0
        Behavior on opacity {NumberAnimation{duration:280}}
        RotationAnimation {
            id:spin
            target:label;property:"rotation"
            from:0;to:360;duration:26000;loops:Animation.Infinite
        }
        Connections {target:App;function onPrefsChanged(){if(!App.prefs.spinCover)deck.syncSpin(true)}}
    }
    Rectangle {
        visible:!deck.sleeve && !deck.compact
        anchors.centerIn:parent;width:parent.width*.037;height:width;radius:width/2
        color:"#14171b";border.color:"#72f5f0e2";border.width:1
        Rectangle {
            anchors.centerIn:parent;width:parent.width*.54;height:width;radius:width/2
            gradient:Gradient{GradientStop{position:0;color:"#f0e8d9"}GradientStop{position:1;color:"#5b5f67"}}
        }
    }
    Image {
        visible:!deck.sleeve && !deck.compact
        source:visible?"qrc:/assets/tonearm.svg":""
        width:deck.width*.275;height:width*284/188
        x:deck.width*.745;y:-deck.width*.032
        sourceSize:Qt.size(376,568);mipmap:true
        transform:Rotation {
            origin.x:deck.width*.275*137/188;origin.y:deck.width*.275*47/188
            angle:deck.moving?0:-20
            Behavior on angle {NumberAnimation{duration:680;easing.type:Easing.InOutCubic}}
        }
    }
}

import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import Auralis

ColumnLayout {
    id:pane
    objectName:"diagnosisPane"
    readonly property bool compact:width<715
    property var result:({})
    readonly property var filters:result.filters||{}
    readonly property var suggestions:result.instruments||[]
    readonly property bool blind:!!App.compare.round
    readonly property string filterMessage:{
        if(filters.issue)return ({"frequencyRange":Ui.t("频带需位于 0 Hz 至奈奎斯特频率之间。","Use a band between 0 and Nyquist."),
            "timeRange":Ui.t("时间范围与曲目不重叠。","Time range is outside the track."),
            "unit":Ui.t("这个单位与查询的指标不匹配。","Units do not match the selected metric."),
            "noSeries":Ui.t("当前声道或分析缺少所需数据。","This source lacks the requested series.")})[filters.issue]||""
        let list=[events.length+Ui.t(" 条"," hits")+(result.truncated?Ui.t("（已截断）"," (truncated)"):"")]
        if(filters.from!==undefined)list.push(Ui.time(filters.from,true)+" – "+Ui.time(filters.to,true))
        if(filters.lowHz!==undefined)list.push(filters.lowHz+" – "+filters.highHz+" Hz")
        if(filters.operator)list.push(filters.operator+" "+filters.value+" "+filters.unit)
        if(result.interval)list.push("Δt "+Ui.fmt(result.interval,3)+" s")
        return list.join("    ·    ")
    }
    readonly property var events:result.events||[]
    readonly property var tags:result.tags||[]
    spacing:8
    function run() {
        let context={}
        /*@full*/if(!App.compare.round)context=Ai.evidence(App.current.id||"")/*@end*/
        result=App.diagnoseAudio(field.text,context)
        list.positionViewAtBeginning()
    }
    function detail(row) {
        let parts=[]
        if(row.scope==="whole")return Ui.t("全曲统计 · 点击查看全曲","Whole-track statistic · open full view")
        if(row.scope==="meterBlock")parts.push(Ui.t("真峰值计量窗","True-peak window"))
        if(row.estimate)parts.push(row.lowHz+"–"+row.highHz+" Hz")
        if(row.modelScore!==undefined)parts.push(Ui.t("模型分数 ","Model score ")+Ui.fmt(row.modelScore,3))
        if(row.riseDb!==undefined)parts.push(Ui.t("增幅 ","Rise ")+Ui.fmt(row.riseDb,1)+" dB")
        if(row.kind==="noise")parts.push(Ui.t("平坦度 ","Flatness ")+Ui.fmt(row.flatness,3))
        if(row.rmsDbfs!==undefined)parts.push("RMS "+Ui.db(row.rmsDbfs,1)+" dBFS")
        if(row.bassDbfs!==undefined)parts.push("20–150 Hz  "+Ui.db(row.bassDbfs,1)+" dBFS")
        if(row.width!==undefined && !compact)parts.push("W "+Ui.fmt(row.width,1)+"%")
        if(row.pitchHz!==undefined && (row.kind==="pitch" || row.source!=="DSP"))parts.push(Ui.t("基频估计 ","Pitch ")+Ui.fmt(row.pitchHz,1)+" Hz")
        return parts.join("   ·   ")
    }
    Component.onCompleted:run()
    Connections {
        target:App
        function onReportChanged(){Qt.callLater(pane.run)}
        function onCompareChanged(){Qt.callLater(pane.run)}
    }
    /*@full*/Connections {target:Ai;function onResultsChanged(){Qt.callLater(pane.run)}function onDraftChanged(){Qt.callLater(pane.run)}}/*@end*/
    RowLayout {
        Layout.fillWidth:true
        Field {
            id:field;objectName:"diagnosisSearch";glyph:"search";canClear:true;maximumLength:512;Layout.fillWidth:true
            placeholderText:Ui.t("例如 10–30 秒 60–180 Hz 高于 -24 dBFS，或找出所有鼓点增强位置","Try 10–30 s 60–180 Hz above -24 dBFS, or all bass rises")
            onAccepted:pane.run()
            onTextChanged:if(!text.length)pane.run()
        }
        Btn {glyph:"scan-search";text:Ui.t("定位","Find");primary:true;onClicked:pane.run()}
        Btn {
            visible:pane.result.suggestedView==="benchmark" && !pane.blind
            glyph:"arrow-left-right";text:Ui.t("多版本","Versions")
            onClicked:Ui.shell.compareVersions([])
        }
        /*@full*/
        Btn {
            readonly property var choices:({tags:6,voice:4,notes:3,speech:5})
            readonly property var index:choices[pane.result.suggestedView]
            visible:index!==undefined && !pane.blind && App.current.type==="file"
            glyph:"scan-search";text:[null,null,null,Ui.t("音符","Notes"),Ui.t("人声音高","Vocal pitch"),Ui.t("转录","Transcribe"),Ui.t("声音标签","Tags")][index]||""
            onClicked:Ui.shell.openAi(App.current,index)
        }
        /*@end*/
        Btn {glyph:"copy";flat:true;tip:Ui.t("复制本次诊断 JSON","Copy query result as JSON");enabled:!!pane.events.length;onClicked:App.copyText(JSON.stringify(pane.result,null,2))}
    }
    Flow {
        Layout.fillWidth:true;spacing:4
        Repeater {
            model:Ui.en?["Quality","Clipping","Phase","Silence","Noise","Bass","Treble","Pitch","Dynamics","All"]:["质量问题","满幅","相位","静音","噪声","低频","高频","音高","动态","全部"]
            Btn {
                required property string modelData;required property int index
                text:modelData;flat:true;implicitHeight:26;active:index===0?!field.text:field.text===text
                onClicked:{field.text=index===0?"":text;pane.run()}
            }
        }
    }
    /*@full*/
    Txt {
        visible:!pane.blind && (pane.tags.length>0 || !!pane.result.sources?.length) && !pane.suggestions.length
        Layout.fillWidth:true;size:11;color:Ui.accent
        text:(pane.result.sources||[]).join(" / ")+(pane.tags.length?"    "+Ui.t("同曲标签候选 ","Track label candidates ")+pane.tags.map(t=>(Ui.en?t.en:t.zh)+" "+Ui.fmt(t.score,2)).join("   "):"")
    }
    Txt {
        visible:!pane.blind && pane.suggestions.length>0
        Layout.fillWidth:true;size:11;color:Ui.accent;wrapMode:Text.Wrap
        text:Ui.t("同曲乐器候选 · 模型分数  ","Track instrument candidates · model scores  ")+pane.suggestions.map(t=>(Ui.en?t.en:t.zh)+" "+Ui.fmt(t.score,3)).join("    ")
    }
    /*@end*/
    Txt {visible:!pane.blind;Layout.fillWidth:true;color:pane.filters.issue?Ui.amber:Ui.accent;text:pane.filterMessage;size:11;numeric:true}
    Txt {
        Layout.fillWidth:true;size:11;color:Ui.muted;wrapMode:Text.Wrap
        text:pane.result.bandMethod?Ui.t("频带读数为多分辨率声谱图的近似格点峰值，约 0.56 dB 一档，最高显示 0 dBFS。可点击片段精查。","Band peaks use multiresolution display cells, about 0.56 dB per step up to 0 dBFS. Open an event to inspect it."):
            Ui.t("本地关键词与条件筛选，概览每类最多 128 条告警或 64 个活动片段。噪声、音高与瞬态请结合原声判断。","Local rules. Overview retains up to 128 warnings or 64 highlights per category. Review candidates by ear.")
    }
    Line {Layout.fillWidth:true}
    ListView {
        id:list;Layout.fillWidth:true;Layout.fillHeight:true;clip:true;model:pane.blind?[]:pane.events
        boundsBehavior:Flickable.StopAtBounds
        ScrollBar.vertical:ScrollBar {}
        delegate:Rectangle {
            id:line
            required property var modelData
            required property int index
            readonly property var row:modelData
            width:list.width;height:66
            color:hover.hovered?Ui.tint:index%2?Ui.base:Ui.panel
            HoverHandler {id:hover;cursorShape:Qt.PointingHandCursor}
            TapHandler {onTapped:Ui.shell.reviewFinding(line.row)}
            RowLayout {
                anchors.fill:parent;anchors.margins:7;spacing:11
                Rectangle {width:3;Layout.fillHeight:true;radius:2;color:line.row.severity===2?Ui.red:line.row.severity?Ui.amber:Ui.accent}
                ColumnLayout {
                    Layout.preferredWidth:99;spacing:3
                    Txt {text:Ui.time(line.row.from,true);numeric:true;strong:true;color:Ui.ink}
                    Txt {text:Ui.time(line.row.to,true);numeric:true;size:10;color:Ui.dim}
                }
                ColumnLayout {
                    Layout.fillWidth:true;spacing:4
                    Txt {Layout.fillWidth:true;text:(Ui.en?line.row.en:line.row.zh)+"   ·   "+line.row.source;strong:true}
                    Txt {Layout.fillWidth:true;text:pane.detail(line.row);numeric:true;size:10;color:Ui.muted}
                }
                Txt {text:Ui.fmt(line.row.value,line.row.kind==="fullScale"?0:line.row.unit==="ρ"?4:2)+" "+line.row.unit;numeric:true;color:Ui.ink}
                Icon {name:"arrow-right";side:14;ink:Ui.muted}
            }
        }
        Txt {
            visible:pane.blind || (!pane.events.length && !pane.suggestions.length);anchors.centerIn:parent;width:list.width-30;horizontalAlignment:Text.AlignHCenter;wrapMode:Text.Wrap;color:Ui.muted
            text:pane.blind?Ui.t("盲听期间隐藏诊断","Hidden during blind trials"):pane.filters.issue?pane.filterMessage:pane.result.known?Ui.t("未发现匹配的片段。可查看全部活动。","No matching events. Choose All to inspect activity."):Ui.t("未识别关键词。试试上面的筛选项。","Unrecognized query. Try a filter above.")
        }
    }
}

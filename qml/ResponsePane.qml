import QtQuick
import QtQuick.Layouts
import Auralis
ColumnLayout {
    id:pane
    readonly property var readings:App.measurement
    readonly property bool room:readings.type===2 || readings.type===4 || readings.type===6
    readonly property bool imported:readings.type===5
    readonly property bool calibrated:!!readings.micCalibration || !!readings.interfaceCalibration
    readonly property bool tight:width<450
    readonly property var choices:{
        let list=[["db",Ui.t("幅频响应","Magnitude")]]
        if(!imported)list.push(["phase",Ui.t("相位响应","Phase")],["delay",Ui.t("群延迟","Group delay")],
                         ["excessPhase",Ui.t("过剩相位","Excess phase")],["excessDelay",Ui.t("过剩群延迟","Excess group delay")])
        if(room)list.push(["decay",Ui.t("能量衰减 · EDC / ETC","Decay · EDC / ETC")],["metrics",Ui.t("混响与清晰度","Reverberation & clarity")],
                ["octaves",Ui.t("倍频程混响","Octave decay")],["waterfall",Ui.t("衰减瀑布图","Waterfall decay")])
        if(!imported)list.push(["resonances",Ui.t("低频共振峰","Low-frequency peaks")])
        if(readings.modes?.length)list.push(["modes",Ui.t("房间模态预测","Predicted room modes")])
        if(readings.eqPreview?.length)list.push(["eqPreview",Ui.t("均衡前后","EQ preview")],["eqBands",Ui.t("校正滤波器","Correction filters")])
        return list
    }
    property string mode:imported?"eqPreview":room?"decay":"db"
    property bool table:false
    readonly property bool tabular:["metrics","octaves","resonances","modes","eqBands"].includes(mode)
    readonly property bool correction:mode==="eqPreview" || mode==="eqBands"
    readonly property var metricRows:{
        let rows=[],d=readings,f=d.fits||({})
        for(let key of ["edt","t20","t30"]){
            let fit=f[key]||({})
            let why=({noiseFloor:Ui.t("信噪比不足","Low SNR"),short:Ui.t("数据不足","Too short"),
                noDecay:Ui.t("无衰减","No decay"),coverage:Ui.t("区间不完整","Partial fit range"),
                nonlinear:Ui.t("衰减非线性","Nonlinear decay")})[fit.reason]
            rows.push({name:key.toUpperCase()+" · s",v:d[key],note:(why?why+" · ":"")+"R²  "+Ui.fmt(fit.r2,4)})
        }
        rows.push({name:"RT60 · s",v:d.rt60,note:d.rtMethod||Ui.t("范围或拟合不足","Insufficient fit")},
             {name:"C50 · dB",v:d.c50,note:Ui.t("语言清晰度","Speech clarity")},
             {name:"C80 · dB",v:d.c80,note:Ui.t("音乐清晰度","Music clarity")},
             {name:"D50 · %",v:d.d50,note:Ui.t("明晰度","Definition")},
             {name:"Ts · ms",v:d.tsMs,note:Ui.t("时间重心","Centre time")},
             {name:Ui.t("可用范围 · dB","Range · dB"),v:d.usableRangeDb,note:d.noiseCompensated?Ui.t("已扣除底噪","Noise corrected"):Ui.t("直接积分","Direct integration")},
             {name:Ui.t("积分终点 · s","End · s"),v:d.integrationEnd,note:"Schroeder"})
        if(d.schroederHz)rows.push({name:"fₛ · Hz",v:d.schroederHz,note:Ui.t("估算分界频率","Estimated transition")})
        return rows
    }
    readonly property var spec:{
        switch(mode) {
        case "metrics":return [metricRows,["name","v","note"],[Ui.t("指标","Metric"),Ui.t("数值","Value"),Ui.t("说明","Details")]]
        case "octaves":return [readings.octaves,["hz","edt","t20","t30","c50","c80"],["Hz","EDT · s","T20 · s","T30 · s","C50","C80"]]
        case "modes":return [readings.modes,["hz","family","nx","ny","nz","nearestPeakHz"],["Hz",Ui.t("类型","Family"),"x","y","z",Ui.t("实测 Hz","Peak Hz")]]
        case "resonances":return [readings.resonances,["hz","db","prominence","q"],["Hz","dB",Ui.t("突出度 dB","Prom. dB"),"Q"]]
        case "eqBands":return [readings.eqBands,["hz","db","q"],["Hz","dB","Q"]]
        case "eqPreview":return [readings.eqPreview,["hz","measured","target","corrected","eqDb"],["Hz",Ui.t("原始","Input"),Ui.t("目标","Target"),Ui.t("预测","Pred."),"EQ · dB"]]
        case "decay":return [readings.decay,["time","db","etc"],["s","EDC · dB","ETC · dB"]]
        default:if(mode==="db" && calibrated)return [readings.response,["hz","rawDb","micAdjustmentDb","db"],["Hz",Ui.t("原始 dB","Raw dB"),Ui.t("修正量 dB","Δ dB"),Ui.t("校准后 dB","Adjusted dB")]]
            return [readings.response,imported?["hz","db"]:["hz","db","phase","delay","excessPhase","excessDelay"],
                       imported?["Hz","dB"]:["Hz","dB","°","ms","Ex °","Ex ms"]]
        }
    }
    onModeChanged:if(plot)plot.resetZoom()
    onReadingsChanged:{
        mode=imported && readings.eqPreview?.length?"eqPreview":room?"decay":"db"
        table=false
    }
    spacing:0
    RowLayout {
        Layout.fillWidth:true;Layout.leftMargin:5;Layout.rightMargin:5;Layout.preferredHeight:37;spacing:4
        Choice {
            Layout.fillWidth:true;Layout.minimumWidth:90;Layout.preferredWidth:160;dropWidth:218;flat:true
            model:pane.choices.map(x=>x[1])
            selectedIndex:Math.max(0,pane.choices.findIndex(x=>x[0]===pane.mode))
            onActivated:i=>{pane.mode=pane.choices[i][0];pane.table=false;plot.resetZoom()}
        }
        Txt {visible:pane.mode==="decay" && !pane.tight;color:Ui.accent;size:11;text:"━ EDC"}
        Txt {visible:pane.mode==="decay" && !pane.tight;color:Ui.amber;size:11;text:"━ ETC"}
        Txt {visible:pane.mode==="eqPreview" && !pane.tight;color:Ui.accent;size:11;text:Ui.t("原始","Input")}
        Txt {visible:pane.mode==="eqPreview" && !pane.tight;color:Ui.amber;size:11;text:Ui.t("预测","Predicted")}
        Txt {visible:pane.mode==="eqPreview" && !pane.tight;color:Ui.green;size:11;text:Ui.t("目标","Target")}
        Btn {flat:true;visible:!pane.tabular && pane.mode!=="waterfall";glyph:pane.table?"chart-line":"table-2";active:pane.table;tip:Ui.t("图表 / 表格","Graph / table");onClicked:pane.table=!pane.table}
    }
    Line {Layout.fillWidth:true}
    MetricTable {
        Layout.fillWidth:true;Layout.fillHeight:true
        visible:pane.tabular || pane.table
        columns:pane.spec[1];titles:pane.spec[2];model:visible?(pane.spec[0]||[]):[]
        formatter:(key,v,row)=>{
            if(v===undefined || v===null)return "—"
            if(key==="family")return Ui.en?v:({"axial":"轴向","tangential":"切向","oblique":"斜向"})[v]
            return typeof v==="number"?Ui.fmt(v,["nx","ny","nz"].includes(key)?0:3):String(v)
        }
    }
    Trace {
        id:plot;Layout.fillWidth:true;Layout.fillHeight:true
        visible:!pane.tabular && !pane.table && pane.mode!=="waterfall"
        rows:visible?(pane.spec[0]||[]):[]
        xKey:pane.mode==="decay"?"time":"hz";xUnit:pane.mode==="decay"?"s":"Hz"
        yKey:pane.mode==="decay"?"db":pane.mode==="eqPreview"?"measured":pane.mode
        phase:pane.mode==="phase" || pane.mode==="excessPhase"
        second:pane.mode==="decay"?"etc":pane.mode==="eqPreview"?"corrected":pane.mode==="db" && pane.calibrated?"rawDb":""
        third:pane.mode==="eqPreview"?"target":""
        unit:phase?"°":pane.mode.toLowerCase().includes("delay")?"ms":"dB"
        floorValue:phase?-180:pane.mode==="decay"?-90:NaN;ceilingValue:phase?180:pane.mode==="decay"?0:NaN
    }
    Txt {
        visible:pane.mode==="db" && pane.calibrated
        Layout.fillWidth:true;Layout.leftMargin:7;Layout.rightMargin:7;size:11
        color:Ui.amber;text:Ui.t("橙色为原始频响，仅校准幅度","Amber shows raw response. Magnitude calibration only.")+"  ·  "+[pane.readings.micCalibration?.name,pane.readings.interfaceCalibration?.name].filter(Boolean).join(" + ")
    }
    DecayWaterfall {
        Layout.fillWidth:true;Layout.fillHeight:true;visible:pane.mode==="waterfall"
        readings:visible?pane.readings:({})
    }
    RowLayout {
        Layout.fillWidth:true;Layout.preferredHeight:36;Layout.leftMargin:7;Layout.rightMargin:7;spacing:5;visible:pane.correction
        Txt {Layout.fillWidth:true;numeric:true;color:Ui.muted;size:10;text:"RMS "+Ui.fmt(pane.readings.eqBefore,2)+" → "+Ui.fmt(pane.readings.eqAfter,2)+" dB"+(pane.tight?"":"    ·    "+Ui.t("前级 ","Preamp ")+Ui.fmt(pane.readings.eqPreamp,1)+" dB")}
        Btn {flat:true;glyph:"rotate-ccw";visible:App.canUndoEq;tip:Ui.t("撤销均衡校正","Undo EQ");onClicked:App.applyCorrection(true)}
        Btn {glyph:"sliders-vertical";enabled:!!pane.readings.eqBands?.length;text:Ui.t("写入 PEQ","Apply PEQ");tip:Ui.t("替换当前参数均衡器并预留增益余量，可撤销","Replace current PEQ with headroom. Undo available.");onClicked:App.applyCorrection(false)}
    }
}

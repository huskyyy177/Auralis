import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import Auralis

Box {
    id:pane
    readonly property var stats:App.compare.round?({}):App.performance
    readonly property var stages:stats.stages||[]
    readonly property bool ready:!!stats.frames && !App.compare.round
    readonly property bool running:App.profiling && App.status===1 && !Ui.dsdActive && !App.compare.round
    property int view:0
    property int chart:0
    property bool own:!App.profiling
    readonly property bool narrow:width<795
    Component.onCompleted:{own=!App.profiling;if(own && !App.compare.round)App.profile(true,false)}
    Component.onDestruction:if(own && App.profiling)App.profile(false,false)
    component Hint:Txt {Layout.fillWidth:true;wrapMode:Text.Wrap;elide:Text.ElideNone;size:11;color:Ui.muted;lineHeight:1.35}
    ScrollColumn {
        anchors.fill:parent;spacing:10
        RowLayout {
            Layout.fillWidth:true
            Section {Layout.fillWidth:true;glyph:"gauge";text:Ui.t("实时性能","Live performance");hint:pane.ready && !pane.narrow?Ui.rate(pane.stats.rate)+"   "+pane.stats.channels+" CH":""}
            Btn {
                text:App.profiling?Ui.t("冻结","Freeze"):Ui.t("开始监测","Start")
                glyph:App.profiling?"snowflake":"play";enabled:!App.compare.round
                onClicked:App.profile(!App.profiling,false)
            }
            Btn {glyph:"rotate-ccw";flat:true;tip:Ui.t("重置采样窗口","Reset profiling window");onClicked:App.profile(App.profiling,true)}
            Btn {glyph:"download";flat:true;text:"JSON";enabled:pane.ready;onClicked:Ui.shell.saveAs("performance","json")}
        }
        Hint {
            visible:!pane.ready || !pane.running
            color:Ui.amber
            text:App.compare.round?Ui.t("盲听时停用性能监测。","Profiling is disabled during blind trials."):
                Ui.dsdActive?Ui.t("DSD 直通不经过 PCM 节点。","DSD passthrough skips the PCM graph."):
                !pane.running?(pane.ready?Ui.t("已保留最近一次读数。","Last snapshot retained."):Ui.t("播放 PCM 音频或启动采集后开始记录。","Start PCM playback or capture to measure.")):
                Ui.t("正在收集音频块…","Collecting audio blocks…")
        }
        StatStrip {
            Layout.fillWidth:true;compact:true
            values:[
                [Ui.t("音频线程 CPU","Thread CPU"),Ui.fmt(pane.stats.threadCpu,1),"%"],
                [Ui.t("处理占用","Time budget"),Ui.fmt(pane.stats.budgetPercent,2),"%",pane.stats.budgetPercent>=90?Ui.red:Ui.accent],
                [Ui.t("块耗时 P95","Block P95"),Ui.fmt(pane.stats.p95Us,1),"µs"],
                [Ui.t("超时块","Over budget"),Ui.fmt(pane.stats.budgetMisses,0),"",pane.stats.budgetMisses>0?Ui.amber:Ui.ink],
                [Ui.t("设备时钟","Clock"),Ui.fmt(pane.stats.clockPpm,1),"ppm"]
            ]
        }
        RowLayout {
            Layout.fillWidth:true
            Txt {Layout.fillWidth:true;strong:true;color:Ui.ink;text:Ui.t("当前信号链","Active chain")}
            Choice {model:Ui.en?["Time & cycles","Input / output","Plugin latency"]:["耗时与 CPU 周期","输入 / 输出电平","插件延迟"];selectedIndex:pane.view;onActivated:i=>pane.view=i;Layout.preferredWidth:168}
        }
        MetricTable {
            Layout.fillWidth:true;Layout.preferredHeight:Math.max(98,Math.min(295,(count+1)*rowHeight+5))
            model:pane.stages
            columns:pane.view===0?["name","budgetPercent","cpuShare","cyclesPerFrame","averageUs","p50Us","p95Us","maxUs"]:
                pane.view===1?["name","inPeak","inRms","peak","rms","clips","nonFinite"]:["name","latencySamples","minLatency","maxLatency"]
            titles:pane.view===0?[Ui.t("节点","Node"),Ui.t("占用 %","Budget %"),Ui.t("周期 %","Cycles %"),"cy/fr","µs avg","P50","P95","Max"]:
                pane.view===1?[Ui.t("节点","Node"),"In peak","In RMS","Out peak","Out RMS","FS","NaN/Inf"]:[Ui.t("节点","Node"),"PDC",Ui.t("最小采样","Min smp"),Ui.t("最大采样","Max smp")]
            formatter:(k,v,o)=>k==="name"?Ui.nodeName(v):Ui.fmt(v,pane.view===2 || k==="clips" || k==="nonFinite"?0:2)
        }
        Hint {
            text:pane.view===0?Ui.t("占用为耗时与音频时长之比，含等待。周期 % 是音频线程在该块中分给节点的 CPU 周期比例，cy/fr 为每帧周期数。P50、P95 为直方图估计，单位 µs。","Budget includes waits. Cycles % is the share of render-thread cycles in a block, cy/fr is cycles per audio frame. P50 and P95 are histogram estimates in µs."):
                pane.view===1?Ui.t("峰值和 RMS 为 dBFS，FS 统计达到满幅的样本，NaN/Inf 为非有限值。最后一级之后还有音量调节。","Peak and RMS in dBFS. FS counts full-scale samples. NaN/Inf counts non-finite values. Volume follows the chain."):
                Ui.t("PDC 为当前累计插件延迟。最小和最大值取自本次采样窗口，不含刻意加入的声道延时。","PDC is cumulative reported plugin delay. Window extrema exclude intentional channel delays.")
        }
        RowLayout {
            Layout.fillWidth:true;spacing:8
            Choice {Layout.preferredWidth:192;model:Ui.en?["Load & thread CPU","Output peak & RMS","Device clock","Block P95 & max"]:["处理占用 / 线程 CPU","输出峰值 / RMS","设备时钟","块耗时 P95 / 最大"];selectedIndex:pane.chart;onActivated:i=>{pane.chart=i;trace.resetZoom()}}
            Item {Layout.fillWidth:true}
            Txt {text:pane.ready?Ui.fmt(pane.stats.seconds,2)+" s   ·   "+pane.stats.blocks+Ui.t(" 块"," blocks")+"   ·   "+pane.stats.blockMin+"–"+pane.stats.blockMax+" fr":"";size:11;color:Ui.muted;numeric:true}
        }
        Trace {
            id:trace;Layout.fillWidth:true;Layout.preferredHeight:185
            rows:pane.stats.timeline||[];xKey:"time";xUnit:"s"
            yKey:["budgetPercent","peak","clockPpm","p95Us"][pane.chart]
            second:["threadCpu","rms","","maxUs"][pane.chart]
            unit:["%","dBFS","ppm","µs"][pane.chart]
            floorValue:pane.chart===0 || pane.chart===3?0:NaN
            emptyText:pane.chart===2?Ui.t("需要至少 3 秒连续时钟位置","Needs ≥ 3 seconds of continuous clock positions"):Ui.t("等待数据","Waiting for data")
        }
        Section {Layout.fillWidth:true;text:Ui.t("设备与缓冲","Device & buffers");hint:pane.stats.device||""}
        GridLayout {
            Layout.fillWidth:true;columns:pane.narrow?2:3;rowSpacing:7;columnSpacing:19
            Repeater {
                model:[
                    [Ui.t("供数中断","Starvation"),"underruns"],[Ui.t("驱动欠载","Driver underrun"),"driverUnderruns"],
                    [Ui.t("驱动溢出","Driver overrun"),"driverOverruns"],[Ui.t("采集不连续","Capture gap"),"discontinuities"],
                    [Ui.t("驱动重同步","Driver resync"),"driverResyncs"],[Ui.t("仪表丢块","Meter drops"),"meterDrops"],
                    [Ui.t("满幅样本","Full scale"),"fullScaleTotal"],[Ui.t("节点异常值","Invalid at nodes"),"invalidTotal"],
                    [Ui.t("设备缓存","Device buffer"),"bufferMs","ms"],[Ui.t("时钟拟合","Clock span"),"clockFitSeconds","s"],
                    [Ui.t("拟合残差","Fit RMS"),"clockJitterMs","ms"],[Ui.t("插件延迟","Plugin delay"),"pluginLatency","smp"]]
                RowLayout {
                    id:stat;required property var modelData
                    Layout.fillWidth:true;Layout.preferredWidth:1
                    Txt {text:stat.modelData[0];Layout.fillWidth:true;color:Ui.muted;size:11}
                    Txt {numeric:true;size:11;text:Ui.fmt(pane.stats[stat.modelData[1]],stat.modelData[2] && stat.modelData[2]!=="smp"?2:0)+(stat.modelData[2]?" "+stat.modelData[2]:"");color:!stat.modelData[2] && pane.stats[stat.modelData[1]]>0?Ui.amber:Ui.ink}
                }
            }
        }
        Hint {
            text:Ui.t("线程 CPU 取自 Windows 线程计时，不含独立插件进程。设备时钟用位置对系统计时器拟合，ASIO 使用回调帧计数，受调度波动影响。仪表丢块不代表断音。横线表示设备没有报告或样本不足。","Thread CPU excludes external hosts. Clock estimates regress device positions against the system timer. ASIO callback counts include scheduling jitter. Meter drops do not imply audio loss. Dashes mean unavailable or insufficient data.")
        }
    }
}

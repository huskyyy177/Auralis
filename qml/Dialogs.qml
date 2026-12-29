import QtQuick
import QtQuick.Layouts
import QtQuick.Controls
import QtQuick.Dialogs
import Auralis
Sheet {
    id:dialog
    property string mode:""
    property var args:({})
    property string problem:""
    readonly property var titles:{
        "snapshot":Ui.t("测量快照","Measurement snapshot"),
        "route":Ui.t("信号路径","Signal path"),
        "artwork":Ui.t("管理封面","Choose artwork"),"stream":Ui.t("打开网络音频流","Open a network stream"),"input":Ui.t("音频输入与回环","Capture & loopback"),
        "position":Ui.t("精确定位","Go to position"),"loop":Ui.t("编辑循环区间","Edit loop"),
        "range":Ui.t("精确选区","Exact selection"),"marker":Ui.t("标记与区域注释","Mark or annotate"),
        "newList":Ui.t("新建队列","New queue"),"renameList":Ui.t("重命名队列","Rename queue"),
        "clearQueue":Ui.t("清空当前队列","Clear queue"),"removeList":Ui.t("删除当前队列","Delete queue"),
        "clearHistory":Ui.t("清空播放历史","Clear history"),"tags":Ui.t("编辑元数据","Edit metadata"),
        "speed":Ui.t("独立变速和变调","Speed & pitch"),"render":Ui.t("导出音频","Render audio"),
        "preset":Ui.t("保存 DSP 预设","Save DSP preset"),"forget":Ui.t("从媒体库移除","Remove from library")
    }
    width:mode==="snapshot"?Math.min(788,Overlay.overlay.width-32):mode==="tags" || mode==="route"?575:490
    height:Math.min(Overlay.overlay.height-40,(content.item?content.item.implicitHeight:130)+155+(problem?30:0))
    heading:titles[mode]||""
    glyph:mode==="snapshot"?"camera":mode==="route"?"route":mode==="stream"?"radio":mode==="tags"?"tags":mode==="input"?"mic":mode==="render"?"file-down":mode==="marker"?"bookmark":"settings-2"
    function show(kind,options) {
        content.active=false;problem="";mode=kind;args=options||{};content.active=true;open()
    }
    function submit() {
        if(content.item && content.item.submit()!==false)close()
    }
    onClosed:content.active=false
    component Note:Txt {Layout.fillWidth:true;size:12;color:Ui.muted;wrapMode:Text.Wrap;elide:Text.ElideNone;lineHeight:1.35}
    component Selector:Choice {Layout.preferredWidth:234}
    ColumnLayout {
        anchors.fill:parent;anchors.margins:19;spacing:12
        Loader {
            id:content;active:false
            Layout.fillWidth:true;Layout.fillHeight:true
            sourceComponent:({
                "snapshot":snapshot,"route":route,"stream":network,"input":capture,"position":seek,"loop":range,"range":range,"marker":mark,
                "artwork":artwork,"tags":tags,"render":render,"speed":speed,"newList":name,"renameList":name,"preset":name
            })[dialog.mode] || confirm
        }
        Txt {Layout.fillWidth:true;visible:dialog.problem!=="";color:Ui.red;text:dialog.problem}
        Line {Layout.fillWidth:true}
        RowLayout {
            Layout.fillWidth:true
            Item {Layout.fillWidth:true}
            Btn {visible:dialog.mode==="route";text:Ui.t("音频设置","Audio settings");glyph:"settings";flat:true;onClicked:{dialog.close();Ui.shell.openSettings(1)}}
            Btn {visible:dialog.mode!=="route" && dialog.mode!=="snapshot";text:Ui.t("取消","Cancel");flat:true;Layout.preferredWidth:90;onClicked:dialog.close()}
            Btn {
                primary:true
                text:dialog.mode==="render"?Ui.t("选择位置…","Save as…"):dialog.mode==="tags"?Ui.t("写入文件","Write tags"):dialog.mode==="input"?Ui.t("开始采集","Capture"):Ui.t("确定","OK")
                Layout.minimumWidth:91
                onClicked:dialog.submit()
            }
        }
    }
    Component {id:route;SignalPath {}}
    Component {id:snapshot;ReportSnapshot {}}
    Component {
        id:network
        ColumnLayout {
            spacing:12
            Field {id:url;Layout.fillWidth:true;mono:true;placeholderText:"https://…   /   udp://0.0.0.0:7355";selectByMouse:true;onAccepted:dialog.submit()}
            FormLine {label:Ui.t("数据格式","Format")
                Selector {
                    id:format
                    readonly property bool rtp:/^rtp:\/\//i.test(url.text.trim())
                    model:[Ui.t("自动识别","Auto detect"),rtp?"RTP · L16 · Mono":"PCM · S16LE · Mono",rtp?"RTP · L16 · Stereo":"PCM · S16LE · Stereo"].concat(rtp?["RTP · L24 · Mono","RTP · L24 · Stereo"]:[])
                }
            }
            FormLine {visible:format.currentIndex>0;label:Ui.t("采样率","Sample rate");Selector {id:rate;model:["8000","16000","22050","24000","32000","44100","48000","88200","96000","176400","192000"];selectedIndex:6}}
            FormLine {label:Ui.t("启动预缓冲","Startup buffer")
                Selector {
                    id:prebuffer;property var values:[20,40,80,120,200,350,500,800]
                    model:Ui.choices(values," ms")
                    selectedIndex:Ui.first(values,App.prefs.streamBuffer)
                }
            }
            Note {visible:format.rtp && format.currentIndex>0;text:Ui.t("示例 rtp://0.0.0.0:5004。L16 / L24 使用网络字节序及动态负载 96–127。L16 另支持 44.1 kHz 静态负载 10 / 11。","Example rtp://0.0.0.0:5004. L16 / L24 use network byte order and dynamic types 96–127. L16 also supports static types 10 / 11 at 44.1 kHz.")}
            Note {text:Ui.t("支持 HTTP(S)、Icecast、TCP、UDP 和 RTP。接收 SDRX 的裸 PCM 时，请与发送端保持采样率、位深和声道数一致。地址会保存到本地会话，请勿填写敏感凭据。","Supports HTTP(S), Icecast, TCP, UDP and RTP. For SDRX raw PCM, match the rate, sample type and channel count. Addresses are retained locally. Omit sensitive credentials.")}
            function submit() {
                if(!/^(https?|rtp|udp|tcp|icecast):\/\//i.test(url.text.trim())){dialog.problem=Ui.t("请输入有效的音频地址","Enter a stream URL");return false}
                App.setting("streamBuffer",prebuffer.values[prebuffer.currentIndex])
                App.openStream(url.text,format.currentIndex?Number(rate.currentText):0,format.currentIndex%2?1:2,format.rtp && format.currentIndex>=3?24:16)
            }
        }
    }
    Component {
        id:capture
        ColumnLayout {
            spacing:12
            property var modes:[Ui.t("麦克风 / 线路输入","Microphone / line input"),Ui.t("Windows 系统回环","Windows loopback")]
            property var devices:source.currentIndex===1?App.outputs.filter(d=>!d.asio):App.inputs
            FormLine {label:Ui.t("信号类型","Source")
                Selector {id:source;model:parent.parent.modes;onActivated:device.currentIndex=0}
            }
            Choice {id:device;Layout.fillWidth:true;model:parent.devices.map(d=>d.name);selectedIndex:0}
            FormLine {visible:!!parent.devices[device.currentIndex]?.asio;label:Ui.t("起始输入声道","First input channel")
                Num {value:App.prefs.asioIn+1;minimum:1;maximum:256;decimals:0;onEdited:n=>App.setting("asioIn",n-1)}
            }
            Note {text:Ui.t("输入仅送往分析仪，不进行扬声器监听。单击停止即可释放设备。","Captured samples go only to the analyzers. Stop playback to release the endpoint.")}
            function submit() {
                if(!devices.length){dialog.problem=Ui.t("没有可用设备","No active endpoint");return false}
                App.capture(source.currentIndex===1,devices[device.currentIndex].id);Ui.shell.gotoPage(2)
            }
        }
    }
    Component {
        id:seek
        ColumnLayout {
            spacing:12
            property int hz:App.current.rate||48000
            property real position:App.position
            FormLine {label:Ui.t("时间","Time");Field {id:positionText;text:Ui.time(parent.parent.position,true);Layout.preferredWidth:230;mono:true;onTextEdited:{
                let p=text.split(":").reduce((a,v)=>a*60+Number(v),0);if(isFinite(p))frameNum.text=String(Math.round(p*(App.current.rate||48000)))
            }}}
            FormLine {label:Ui.t("采样帧","Sample frame")
                Field {id:frameNum;text:String(Math.round(App.position*(App.current.rate||48000)));mono:true;Layout.preferredWidth:230;onTextEdited:positionText.text=Ui.time(Number(text)/(App.current.rate||48000),true)}
            }
            Note {text:"0 — "+Math.round(App.duration*hz)+"   ·   "+Ui.rate(hz)}
            function submit(){let frame=Number(frameNum.text);if(!isFinite(frame) || frame<0 || frame>App.duration*hz+.5){dialog.problem=Ui.t("位置超出范围","Position out of range");return false}App.seek(Math.round(frame)/hz)}
        }
    }
    Component {
        id:range
        ColumnLayout {
            spacing:12
            property int hz:App.current.rate||48000
            property real a:dialog.mode==="loop"&&App.loopA>=0?App.loopA:App.from
            property real b:dialog.mode==="loop"&&App.loopB>0?App.loopB:App.to>0?App.to:App.duration
            FormLine {label:Ui.t("单位","Units")
                Selector {id:units;model:[Ui.t("秒","Seconds"),Ui.t("采样帧","Frames")]}
            }
            FormLine {label:Ui.t("起点","Start")
                Field {id:aField;mono:true;Layout.preferredWidth:234;text:units.currentIndex?String(Math.round(parent.parent.a*parent.parent.hz)):Ui.fmt(parent.parent.a,7)}
            }
            FormLine {label:Ui.t("终点（不含）","End (exclusive)")
                Field {id:bField;mono:true;Layout.preferredWidth:234;text:units.currentIndex?String(Math.round(parent.parent.b*parent.parent.hz)):Ui.fmt(parent.parent.b,7)}
            }
            Note {text:Ui.rate(hz)+"  ·  "+Ui.time(App.duration,true)}
            function submit(){
                let start=Number(aField.text)/(units.currentIndex?hz:1),end=Number(bField.text)/(units.currentIndex?hz:1)
                if(!isFinite(start+end) || start<0 || end<=start || end>App.duration+.5/hz){dialog.problem=Ui.t("请检查起止位置","Check the start and end values");return false}
                if(dialog.mode==="loop")App.setLoop(start,end,true)
                else App.selectRange(start,end)
            }
        }
    }
    Component {
        id:mark
        ColumnLayout {
            spacing:10
            Field {id:markName;Layout.fillWidth:true;placeholderText:Ui.t("标记名称或注释","Marker name or annotation");onAccepted:dialog.submit()}
            FormLine {label:Ui.t("标记对象","Target")
                Selector {id:target;model:App.to>App.from?[Ui.t("播放位置","Playhead"),Ui.t("当前选区","Selection")]:[Ui.t("播放位置","Playhead")];selectedIndex:App.to>App.from?1:0}
            }
            Note {text:target.currentIndex?Ui.time(App.from,true)+" — "+Ui.time(App.to,true):Ui.time(App.position,true)}
            function submit(){App.mark(target.currentIndex?App.from:App.position,target.currentIndex?App.to:App.position,markName.text)}
        }
    }
    Component {
        id:name
        ColumnLayout {
            Field {id:newName;Layout.fillWidth:true;placeholderText:Ui.t("名称","Name");text:dialog.mode==="renameList"?App.playlists[App.listIndex]:"";onAccepted:dialog.submit();maximumLength:120}
            function submit(){
                if(!newName.text.trim()){dialog.problem=Ui.t("名称不能为空","Name is required");return false}
                if(dialog.mode==="preset")App.preset("save",newName.text)
                else App.listAction(dialog.mode==="newList"?"add":"rename",App.listIndex,newName.text)
            }
        }
    }
    Component {
        id:confirm
        ColumnLayout {
            Note {text:Ui.t("此操作仅影响本地列表或记录，原始音频文件会保留。","This changes local lists or records. Audio files are kept.")}
            function submit() {
                if(dialog.mode==="clearQueue")App.clearQueue()
                if(dialog.mode==="removeList")App.listAction("remove",App.listIndex,"")
                if(dialog.mode==="clearHistory")App.clearHistory()
                if(dialog.mode==="forget")App.library.forget(dialog.args.id)
            }
        }
    }
    Component {
        id:speed
        ColumnLayout {
            property real tempo:App.prefs.speed
            property real semitones:App.prefs.pitch
            spacing:12
            FormLine {label:Ui.t("速度","Speed")
                Slide {id:tempoSlider;Layout.preferredWidth:215;from:.5;to:2;stepSize:.01;value:parent.parent.tempo;zero:1}
                Txt {text:Ui.fmt(tempoSlider.value,2)+"×";numeric:true;color:Ui.accent;Layout.preferredWidth:60}
            }
            FormLine {label:Ui.t("移调","Pitch")
                Slide {id:pitchSlider;Layout.preferredWidth:215;from:-12;to:12;stepSize:.1;value:parent.parent.semitones;zero:0}
                Txt {text:Ui.fmt(pitchSlider.value,1)+" st";numeric:true;color:Ui.accent;Layout.preferredWidth:60}
            }
            Btn {text:Ui.t("恢复原速与原调","Reset speed and pitch");flat:true;glyph:"rotate-ccw";onClicked:{tempoSlider.value=1;pitchSlider.value=0}}
            function submit(){App.setting("speed",tempoSlider.value);App.setting("pitch",pitchSlider.value)}
        }
    }
    Component {
        id:render
        ColumnLayout {
            id:exporter
            readonly property var formats:["wav","flac","alac","aac","mp3","opus","vorbis"]
            readonly property string codec:App.prefs.audioCodec
            readonly property int code:Ui.first(formats,codec)
            readonly property bool lossless:code<=2
            readonly property var rates:code===5?[48000]:code===3?[32000,44100,48000,88200,96000]:code>3?[32000,44100,48000]:[32000,44100,48000,88200,96000,176400,192000,352800,384000]
            readonly property int sourceRate:App.current.rate || 48000
            readonly property int autoRate:code===5?48000:lossless?(code===1?Math.min(384000,sourceRate):sourceRate):rates.includes(sourceRate)?sourceRate:(sourceRate%44100===0 || 44100%sourceRate===0?44100:48000)
            readonly property int rate:rates.includes(App.prefs.audioRate)?App.prefs.audioRate:autoRate
            readonly property var depths:code===0?[16,24,32]:[16,24]
            readonly property var speeds:code===6 && rate===32000?[96,128,160,192,224,256]:[96,128,160,192,224,256,320]
            spacing:10
            FormLine {label:Ui.t("渲染区域","Range");Selector {id:region;model:App.to>App.from?[Ui.t("整曲","Entire track"),Ui.t("当前选区","Selection")]:[Ui.t("整曲","Entire track")];selectedIndex:App.to>App.from?1:0}}
            FormLine {label:Ui.t("立体声格式","Stereo format")
                Selector {
                    model:["WAV · PCM / Float","FLAC", "ALAC · M4A","AAC · M4A","MP3 · LAME","Opus · Ogg","Vorbis · Ogg"]
                    selectedIndex:exporter.code
                    onActivated:i=>App.setting("audioCodec",exporter.formats[i])
                }
            }
            FormLine {label:Ui.t("采样率","Sample rate")
                Selector {
                    enabled:exporter.code!==5
                    model:[Ui.t("自动","Auto")+"  ·  "+Ui.rate(exporter.autoRate)].concat(exporter.rates.map(x=>Ui.rate(x)))
                    selectedIndex:exporter.rates.indexOf(App.prefs.audioRate)+1
                    onActivated:i=>App.setting("audioRate",i>0?exporter.rates[i-1]:0)
                }
            }
            FormLine {label:Ui.t("位深","Depth");visible:exporter.lossless
                Selector {
                    model:exporter.depths.map(x=>x===32?"32 bit float":x+" bit PCM")
                    selectedIndex:App.prefs.audioBits===16?0:exporter.code===0 && App.prefs.audioBits===32?2:1
                    onActivated:i=>App.setting("audioBits",exporter.depths[i])
                }
            }
            FormLine {label:Ui.t("目标码率","Target bitrate");visible:!exporter.lossless
                Selector {
                    model:Ui.choices(exporter.speeds," kbps");selectedIndex:Ui.first(exporter.speeds,Math.min(App.prefs.audioKbps,exporter.speeds[exporter.speeds.length-1]))
                    onActivated:i=>App.setting("audioKbps",exporter.speeds[i])
                }
            }
            FormLine {label:Ui.t("包含当前 DSP","Use active DSP");Toggle{id:effects;checked:!App.dsp.bypass;enabled:!App.dsp.bypass}}
            Note {text:Ui.t("保留变速变调，忽略监听音量与响度归一化。除 WAV 外复制基本标签。","Applies speed and pitch, excluding monitor gain and normalization. Copies basic tags except for WAV.")}
            Note {color:Ui.accent;text:(exporter.sourceRate!==exporter.rate?Ui.rate(exporter.sourceRate)+"  →  ":"")+Ui.rate(exporter.rate)+"    ·    "+Ui.time((region.currentIndex===1?App.to-App.from:App.duration)/App.prefs.speed,true)+(exporter.lossless && App.prefs.dither && !(exporter.code===0 && App.prefs.audioBits===32)?"    ·    TPDF":"")}
            function submit(){
                if(!App.current.type || Ui.live(App.current) || App.current.type==="blind"){dialog.problem=Ui.t("请选择本地音频或测试信号","Choose a local file or test signal");return false}
                Ui.shell.saveAs("audio",["wav","flac","m4a","m4a","mp3","opus","ogg"][code],{"codec":codec,"selection":region.currentIndex===1,"dsp":effects.checked,"rate":rate,"kbps":Math.min(App.prefs.audioKbps,speeds[speeds.length-1])})
            }
        }
    }
    Component {
        id:artwork
        ColumnLayout {
            id:cover
            spacing:11
            readonly property var entry:dialog.args.entry||({})
            property int index:entry.artIndex||0
            property string file:entry.customArt||""
            readonly property var preview:Object.assign({},entry,{artIndex:index,customArt:file})
            FileDialog {
                id:browser;nameFilters:["Image (*.jpg *.jpeg *.png *.webp *.bmp)"]
                onAccepted:cover.file=App.localPath(selectedFile.toString())
            }
            Artwork {Layout.preferredWidth:198;Layout.preferredHeight:198;Layout.alignment:Qt.AlignHCenter;entry:cover.preview;glyphSize:60}
            RowLayout {
                Layout.fillWidth:true
                Btn {glyph:"chevron-left";enabled:cover.index>0;onClicked:{cover.file="";cover.index--}}
                Txt {
                    Layout.fillWidth:true;horizontalAlignment:Text.AlignHCenter
                    text:cover.file?cover.file.split("/").pop():cover.index<0?Ui.t("目录封面","Folder artwork"):cover.entry.pictures?Ui.t("内嵌封面 ","Embedded ")+(cover.index+1)+" / "+cover.entry.pictures:Ui.t("自动选择","Automatic")
                }
                Btn {glyph:"chevron-right";enabled:cover.index+1<(cover.entry.pictures||0);onClicked:{cover.file="";cover.index++}}
            }
            RowLayout {
                Layout.fillWidth:true
                Btn {Layout.fillWidth:true;text:Ui.t("恢复自动","Automatic");onClicked:{cover.file="";cover.index=0}}
                Btn {Layout.fillWidth:true;text:Ui.t("目录封面","Folder art");enabled:!!cover.entry.art;onClicked:{cover.file="";cover.index=-1}}
                Btn {Layout.fillWidth:true;glyph:"image";text:Ui.t("外部图片…","Browse…");onClicked:browser.open()}
            }
            RowLayout {
                Layout.fillWidth:true
                Txt {Layout.fillWidth:true;text:Ui.pictureLabel(App.pictureInfo(cover.preview));color:Ui.muted}
                Btn {text:Ui.t("提取原图…","Extract original…");glyph:"download";enabled:!!App.pictureInfo(cover.preview).ext;onClicked:Ui.shell.extractArt(cover.preview)}
            }
            function submit(){App.library.setArtwork(dialog.args.ids,index,file)}
        }
    }
    Component {
        id:tags
        ColumnLayout {
            spacing:8
            property bool batch:(dialog.args.ids||[]).length>1
            property var fields:({})
            Note {text:Ui.t("仅修改已编辑的字段。确认后将写入原始文件。","Only edited fields will change. Confirming writes the selected files.")+"  ·  "+(dialog.args.ids||[]).length}
            Repeater {
                model:[["title",Ui.t("曲名","Title")],["artist",Ui.t("艺术家","Artist")],["album",Ui.t("专辑","Album")],["genre",Ui.t("流派","Genre")],["date",Ui.t("年份","Year")],["composer",Ui.t("作曲者","Composer")],["track",Ui.t("音轨","Track")],["comment",Ui.t("注释","Comment")]]
                FormLine {
                    required property var modelData
                    label:modelData[1]
                    Field {Layout.preferredWidth:355;text:content.item?.batch?"":((dialog.args.entry||{})[modelData[0]]||"");onTextEdited:content.item.fields[modelData[0]]=text}
                }
            }
            RowLayout {
                Layout.fillWidth:true
                Field {id:key;Layout.preferredWidth:152;placeholderText:Ui.t("自定义字段名","Custom tag")}
                Field {id:value;Layout.fillWidth:true;placeholderText:Ui.t("内容","Value")}
            }
            function submit(){
                if(key.text.trim())fields[key.text.trim()]=value.text
                if(!Object.keys(fields).length)return
                if(dialog.args.ids.includes(App.current.id))App.stop()
                App.library.edit(dialog.args.ids,fields)
            }
        }
    }
}


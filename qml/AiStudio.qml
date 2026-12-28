import QtQuick
import QtQuick.Controls
import QtQuick.Dialogs
import QtQuick.Layouts
import Auralis

Sheet {
    id:panel
    objectName:"aiSheet"
    heading:Ui.t("本地音乐分析","Local music analysis")+"   ·   AI"
    glyph:"scan-search"
    width:Math.min(970,Overlay.overlay.width-42);height:Math.min(736,Overlay.overlay.height-42)
    property int page:0
    property var track:({})
    property string folder:""
    property bool four:false
    property bool roformer:false
    property bool chooseMert:false
    readonly property bool cpuOnly:page===5
    property string submitError:""
    readonly property bool musicIndex:page===1 && chooseMert
    readonly property string modelName:musicIndex?"MERT":"CLAP"
    readonly property int indexed:(musicIndex?s.mertCount:s.indexed)||0
    readonly property bool hasTags:page===6 && !busy && Ai.hints.id===track.id && !!Ai.hints.groups?.length
    readonly property var draft:Ai.draft
    readonly property bool hasSpeech:page===5 && !busy && draft.id===track.id && !!draft.segments?.length
    readonly property var speechCodes:["","zh","en","ja","ko","fr","de","es","it","ru","pt"]
    property real voiceGate:.03
    readonly property var voice:Ai.voice
    readonly property bool hasVoice:page===4 && !busy && voice.id===track.id && !!voice.count
    property bool selection:false
    property real threshold:.3
    property int minimum:128
    readonly property var notes:Ai.notes
    readonly property bool hasNotes:page===3 && !busy && !!notes.count && notes.id===track.id
    readonly property bool hasStems:page===2 && !busy && !!output.folder && output.id===track.id
    readonly property var s:Ai.state
    readonly property bool busy:!!s.busy
    readonly property bool source:track.type==="file" && !track.missing && !!track.id
    readonly property bool rangeAvailable:source && track.id===App.current.id && App.to>App.from
    readonly property bool searchReady:(musicIndex?Ai.models.mert:Ai.models.search) && s.total>0
    readonly property var output:Ai.exports
    readonly property var lastSearch:Ai.searches[page===0?"terms":musicIndex?"mert":"clap"]||{}
    readonly property bool showResults:page<2 && !busy && !!lastSearch.hits &&
        (page===0?lastSearch.query===words.text.trim():lastSearch.id===track.id)
    onMusicIndexChanged:indexedOnly.checked=false
    onPageChanged:if(visible && page<2 && !busy)Ai.refreshCount()
    function show(t,i) {
        track=t||{}
        page=i
        selection=rangeAvailable
        Ai.refreshCount()
        open()
        if(page===0)Qt.callLater(()=>words.forceActiveFocus())
    }
    function showQueue(){queueSheet.open()}
    function run(op) {
        submitError=""
        const result=Ai.run(op,{queue:true,vramMiB:App.prefs.aiVram,precision:["auto","fp32","fp16"][App.prefs.aiPrecision],
                   chunkSeconds:App.prefs.aiChunk,overlapPercent:App.prefs.aiOverlap,id:track.id||"",mert:musicIndex,query:words.text,language:speechCodes[languageBox.currentIndex]||"",compute:App.prefs.aiBackend,folder:folder,four:four,roformer:roformer,voiceGate:voiceGate,threshold:threshold,minimum:minimum,indexedOnly:indexedOnly.checked && indexed>0,
                   dsdPcmRate:App.prefs.dsdPcmRate,dsdLowpass:App.prefs.dsdLowpass,dsdGain:App.prefs.dsdGain,
                   from:selection && rangeAvailable?App.from:0,length:selection && rangeAvailable?App.to-App.from:0})
        if(result.error)submitError=result.error
        else if(result.queued)queueSheet.open()
    }
    AiQueue {
        id:queueSheet
        onRecalled:record=>{
            panel.chooseMert=!!record.mert;panel.roformer=!!record.roformer
            panel.track=App.library.entry(record.id||"")
            if(record.operation==="terms")words.text=record.query||""
            panel.page=({similar:1,separate:2,notes:3,voice:4,speech:5,tags:6})[record.operation]||0
        }
    }
    function button(label) {return busy?Ui.t("加入队列","Queue"):label}
    function play(t) {App.enqueue(t.id,2)}
    function stemName(key) {
        return ({vocals:Ui.t("人声","Vocals"),accompaniment:Ui.t("伴奏","Accompaniment"),
            drums:Ui.t("鼓","Drums"),bass:Ui.t("贝斯","Bass"),other:Ui.t("其他乐器","Other")})[key]||""
    }
    FolderDialog {id:choose;title:Ui.t("选择导出位置","Select an output folder");onAccepted:panel.folder=App.localPath(selectedFolder.toString())}
    Sheet {
        id:clearIndex
        width:Math.min(472,panel.width-24);height:215
        heading:Ui.t("清除 AI 索引","Clear AI index");glyph:"trash-2"
        ColumnLayout {
            anchors.fill:parent;anchors.margins:18;spacing:15
            Txt {Layout.fillWidth:true;wrapMode:Text.Wrap;text:Ui.t("清除本机 %1 特征，保留音乐文件、媒体库与分析报告。下次使用时会重新建立索引。","Clear the local %1 index and keep media, library entries and reports. This index rebuilds on the next search.").arg(panel.modelName)}
            Item {Layout.fillHeight:true}
            RowLayout {
                Item {Layout.fillWidth:true}
                Btn {text:Ui.t("取消","Cancel");onClicked:clearIndex.close()}
                Btn {text:Ui.t("清除索引","Clear index");danger:true;enabled:!panel.busy;onClicked:{clearIndex.close();indexedOnly.checked=false;panel.run("clearIndex")}}
            }
        }
    }
    ColumnLayout {
        anchors.fill:parent;anchors.margins:17;spacing:12
        RowLayout {
            Layout.fillWidth:true;spacing:4
            Repeater {
                model:Ui.en?["Text search","Similar music","Stems","Notes","Pitch","Transcribe","Labels"]:["文字搜索","相似音乐","音源分离","音符识别","音高跟踪","语音转录","声音标签"]
                Btn {
                    required property int index;required property string modelData
                    active:panel.page===index;flat:true;glyph:(Ui.scale>1.08 || Ui.en || panel.width<880) && !active?"":["search","audio-lines","split","music-2","activity","languages","tags"][index];text:modelData
                    onClicked:panel.page=index
                }
            }
            Item {Layout.fillWidth:true}
            Choice {
                visible:!panel.cpuOnly;Layout.preferredWidth:115;dropWidth:220
                selectedIndex:App.prefs.aiBackend
                model:[Ui.t("自动","Automatic"),"CPU","DirectML","CUDA"]
                onActivated:i=>App.setting("aiBackend",i)
                Tip {visible:parent.hovered && !!Ai.models.gpu;text:Ai.models.gpu||""}
            }
        }
        Line {Layout.fillWidth:true}
        RowLayout {
            visible:panel.page===0;Layout.fillWidth:true;spacing:9
            Field {
                id:words;objectName:"aiWords";Layout.fillWidth:true;glyph:"search";canClear:true;maximumLength:512
                Layout.preferredHeight:38;fontSize:14
                placeholderText:Ui.t("描述想听的音乐，例如「轻快的钢琴和弦乐」","Describe a sound, e.g. gentle piano with strings")
                onAccepted:if(find.enabled)panel.run("terms")
            }
            Btn {id:find;primary:true;glyph:"search";text:panel.button(Ui.t("搜索音乐","Search music"));Layout.preferredHeight:38;enabled:panel.searchReady && words.text.trim()!=="";onClicked:panel.run("terms")}
        }
        RowLayout {
            visible:panel.page!==0;Layout.fillWidth:true;spacing:12
            Artwork {entry:panel.track;Layout.preferredHeight:58;Layout.preferredWidth:58}
            ColumnLayout {
                Layout.fillWidth:true;spacing:5
                Txt {Layout.fillWidth:true;text:panel.source?Ui.title(panel.track):Ui.t("请先选中本地歌曲","Select a local track");strong:true;size:16;color:Ui.ink}
                Txt {Layout.fillWidth:true;text:panel.source?[panel.track.artist,Ui.format(panel.track),Ui.time(panel.track.duration)].filter(Boolean).join("    ·    "):"";color:Ui.muted}
            }
            Btn {visible:App.current.type==="file" && panel.track.id!==App.current.id;text:Ui.t("使用当前曲目","Use current track");onClicked:{panel.track=App.current;panel.selection=panel.rangeAvailable}}
            Btn {visible:panel.page===6;primary:true;glyph:"tags";text:panel.button(Ui.t("推荐声音标签","Suggest labels"));enabled:panel.source && Ai.models.search;onClicked:panel.run("tags")}
            Choice {visible:panel.page===1;Layout.preferredWidth:133;dropWidth:185
                model:["CLAP","MERT"];selectedIndex:panel.chooseMert?1:0;onActivated:i=>panel.chooseMert=i===1}
            Btn {visible:panel.page===1;primary:true;glyph:"audio-lines";text:panel.button(Ui.t("查找相似音乐","Find similar tracks"));enabled:panel.source && panel.searchReady;onClicked:panel.run("similar")}
        }
        RowLayout {
            visible:panel.page<2;Layout.fillWidth:true;spacing:8
            Txt {color:Ui.muted;text:panel.modelName+"   ·   "+Ui.t("已索引 ","Indexed ")+panel.indexed+" / "+(panel.s.total||0);Layout.fillWidth:true}
            Txt {visible:panel.showResults && tracks.count>0;text:Ui.t("余弦相似度","Cosine similarity");color:Ui.muted;size:11}
            Toggle {id:indexedOnly;small:true;enabled:panel.indexed>0;tip:Ui.t("仅搜索已建索引的歌曲","Search indexed tracks only")}
            Txt {text:Ui.t("只搜已索引","Indexed only");color:Ui.text}
            Btn {glyph:"trash-2";flat:true;tip:Ui.t("清除本地 AI 索引","Clear local AI index");enabled:!panel.busy && panel.indexed>0;onClicked:clearIndex.open()}
            Btn {glyph:"database";flat:true;text:panel.button(Ui.t("更新索引","Update index"));enabled:panel.searchReady;onClicked:panel.run("index")}
        }
        RowLayout {
            visible:panel.page===3 || panel.page===4 || panel.page===5;Layout.fillWidth:true;spacing:10
            Choice {
                visible:panel.rangeAvailable;Layout.preferredWidth:183
                model:[Ui.t("整曲","Entire track"),Ui.t("选区 ","Range ")+Ui.time(App.to-App.from,true)]
                selectedIndex:panel.selection?1:0;onActivated:i=>panel.selection=i===1
            }
            Txt {visible:panel.page===5;text:Ui.t("语言","Language");color:Ui.muted}
            Choice {id:languageBox;visible:panel.page===5;Layout.preferredWidth:171
                selectedIndex:0;model:[Ui.t("自动检测","Auto-detect"),"中文","English","日本語","한국어","Français","Deutsch","Español","Italiano","Русский","Português"]}
            Txt {visible:panel.page===4;text:Ui.t("有声阈值","Voicing threshold");color:Ui.muted}
            Num {visible:panel.page===4;Layout.preferredWidth:90;value:panel.voiceGate;minimum:.01;maximum:.99;decimals:2;step:.01;onEdited:n=>panel.voiceGate=n}
            Txt {visible:panel.page===3;text:Ui.t("音符阈值","Threshold");color:Ui.muted}
            Num {visible:panel.page===3;Layout.preferredWidth:78;value:panel.threshold;minimum:.1;maximum:.85;decimals:2;step:.05;onEdited:n=>panel.threshold=n}
            Txt {visible:panel.page===3;text:Ui.t("最短时长","Minimum length");color:Ui.muted}
            Num {visible:panel.page===3;Layout.preferredWidth:90;value:panel.minimum;minimum:30;maximum:1200;decimals:0;step:10;suffix:"ms";onEdited:n=>panel.minimum=n}
            Item {Layout.fillWidth:true}
            Btn {visible:panel.page===5;primary:true;glyph:"languages";text:panel.button(Ui.t("转录语音","Transcribe"));enabled:panel.source && Ai.models.speech;onClicked:panel.run("speech")}
            Btn {visible:panel.page===4;primary:true;glyph:"activity";text:panel.button(Ui.t("跟踪基频","Track pitch"));enabled:panel.source && Ai.models.voice;onClicked:panel.run("voice")}
            Btn {visible:panel.page===3;primary:true;glyph:"music-2";text:panel.button(Ui.t("识别音符","Extract notes"));enabled:panel.source && Ai.models.notes;onClicked:panel.run("notes")}
        }
        ColumnLayout {
            visible:panel.page===2;Layout.fillWidth:true;spacing:10
            RowLayout {
                Layout.fillWidth:true
                Choice {
                    model:["HTDemucs","BS-RoFormer"]
                    Layout.preferredWidth:164;selectedIndex:panel.roformer?1:0
                    onActivated:i=>{panel.roformer=i===1;if(panel.roformer)panel.four=false}
                }
                Choice {
                    model:Ui.en?["Vocals and accompaniment","Drums, bass, other and vocals"]:["人声与伴奏 · 2 轨","鼓、贝斯、其他乐器与人声 · 4 轨"]
                    Layout.preferredWidth:Ui.en?278:240;selectedIndex:panel.four?1:0
                    enabled:!panel.roformer;onActivated:i=>panel.four=i===1
                }
                Choice {
                    visible:panel.rangeAvailable;Layout.preferredWidth:172
                    model:[Ui.t("整曲","Entire track"),Ui.t("选区 ","Range ")+Ui.time(App.to-App.from,true)]
                    selectedIndex:panel.selection?1:0;onActivated:i=>panel.selection=i===1
                }
                Item {Layout.fillWidth:true}
                Txt {text:"WAV 32f   ·   44.1 kHz";color:Ui.muted}
            }
            RowLayout {
                Layout.fillWidth:true
                Field {readOnly:true;Layout.fillWidth:true;text:panel.folder;placeholderText:Ui.t("选择输出文件夹","Select an output folder")}
                Btn {glyph:"folder-open";text:Ui.t("浏览","Browse");onClicked:choose.open()}
                Btn {primary:true;glyph:"split";text:panel.button(Ui.t("开始分离","Separate"));enabled:(panel.roformer?Ai.models.roformer:Ai.models.separation) && panel.source && !!panel.folder;onClicked:panel.run("separate")}
            }
        }
        Rectangle {
            Layout.fillWidth:true;Layout.fillHeight:true;radius:5;color:Ui.base;border.color:Ui.hair
            ListView {
                id:tracks;visible:panel.page<2 && panel.showResults
                anchors.fill:parent;anchors.margins:5;clip:true;spacing:3;model:visible?(panel.lastSearch.hits||[]):[]
                ScrollBar.vertical:ScrollBar {width:6}
                delegate:Rectangle {
                    id:hit
                    required property int index;required property var modelData
                    readonly property var song:App.library.entry(modelData.id)
                    color:hv.hovered?Ui.hover:index%2?Ui.panel:"transparent";radius:4
                    width:tracks.width-7;height:64
                    HoverHandler {id:hv}
                    TapHandler {onDoubleTapped:panel.play(hit.song)}
                    RowLayout {
                        anchors.fill:parent;anchors.margins:8;spacing:10
                        Txt {text:String(hit.index+1);color:Ui.dim;numeric:true;Layout.preferredWidth:29;horizontalAlignment:Text.AlignHCenter}
                        Artwork {entry:hit.song;Layout.preferredHeight:45;Layout.preferredWidth:45}
                        ColumnLayout {
                            Layout.fillWidth:true;spacing:4
                            Txt {text:Ui.title(hit.song);strong:true;color:Ui.ink;Layout.fillWidth:true;size:14}
                            Txt {text:[hit.song.artist,hit.song.album,hit.song.format,Ui.time(hit.song.duration)].filter(Boolean).join("   ·   ");color:Ui.muted;Layout.fillWidth:true}
                        }
                        Txt {numeric:true;text:Ui.fmt(hit.modelData.score,4);color:Ui.accent;size:13;Layout.rightMargin:13}
                        Btn {glyph:"play";filled:true;flat:true;tip:Ui.t("播放","Play");onClicked:panel.play(hit.song)}
                        Btn {glyph:"list-plus";flat:true;tip:Ui.t("加入队列","Append");onClicked:App.enqueue(hit.song.id,1)}
                        Btn {glyph:"audio-lines";flat:true;tip:Ui.t("以此曲查找相似音乐","Find tracks like this");onClicked:{panel.track=hit.song;panel.page=1;panel.run("similar")}}
                        Btn {glyph:"split";flat:true;tip:Ui.t("分离音轨","Separate stems");onClicked:{panel.track=hit.song;panel.page=2;panel.selection=false}}
                    }
                }
            }
            AiHints {visible:panel.hasTags;anchors.fill:parent;anchors.margins:6;result:Ai.hints
                onSearch:q=>{panel.page=0;words.text=q;words.forceActiveFocus()}}
            AiCaptions {visible:panel.hasSpeech;anchors.fill:parent;anchors.margins:5;draft:panel.draft
                onApplied:if(canSeek){panel.close();Ui.shell.gotoPage(1)}}
            AiPitch {visible:panel.hasVoice;anchors.fill:parent;anchors.margins:5;info:panel.voice}
            AiNotes {visible:panel.hasNotes;anchors.fill:parent;anchors.margins:5;info:panel.notes}
            ScrollColumn {
                anchors.fill:parent;visible:panel.hasStems;inset:16;spacing:8
                RowLayout {
                    Layout.fillWidth:true
                    Txt {text:(panel.output.model||"")+"    ·    "+(panel.output.source||"")+"   ·   "+Ui.time(panel.output.frames/44100,true);color:Ui.ink;strong:true;Layout.fillWidth:true}
                    Btn {glyph:"list-plus";flat:true;text:Ui.t("全部加入队列","Append all");onClicked:App.openFiles(panel.output.stems.map(x=>x.path),1)}
                }
                Repeater {
                    model:panel.output.stems||[]
                    Rectangle {
                        id:stem;required property var modelData
                        Layout.fillWidth:true;implicitHeight:50;radius:4;color:Ui.panel
                        RowLayout {
                            anchors.fill:parent;anchors.margins:9;spacing:11
                            Icon {name:stem.modelData.key==="vocals"?"mic":"audio-lines";ink:Ui.accent}
                            Txt {text:panel.stemName(stem.modelData.key);strong:true;Layout.preferredWidth:124;color:Ui.ink}
                            Txt {text:stem.modelData.path.split("/").pop();color:Ui.muted;Layout.fillWidth:true}
                            Btn {glyph:"play";text:Ui.t("试听","Listen");onClicked:App.openPath(stem.modelData.path,2)}
                            Btn {glyph:"folder-open";tip:Ui.t("在文件夹中显示","Show in folder");flat:true;onClicked:App.reveal(stem.modelData.path)}
                        }
                    }
                }
                Txt {Layout.fillWidth:true;text:panel.output.folder||"";color:Ui.muted;elide:Text.ElideMiddle}
            }
            ColumnLayout {
                visible:!panel.busy && (panel.page<2?tracks.count===0:!panel.hasStems && !panel.hasNotes && !panel.hasVoice && !panel.hasSpeech && !panel.hasTags)
                anchors.centerIn:parent;width:parent.width*.84;spacing:11
                Icon {name:["scan-search","audio-lines","split","music-2","activity","languages","tags"][panel.page];side:30;ink:Ui.accent;Layout.alignment:Qt.AlignHCenter}
                Txt {
                    Layout.fillWidth:true;color:Ui.text;size:14;horizontalAlignment:Text.AlignHCenter;wrapMode:Text.Wrap
                    text:panel.page===6?Ui.t("比较声音类型、乐器、风格与情绪候选","Compare source, instrument, style and mood candidates"):
                         panel.page===5?!Ai.models.speech?Ui.t("未找到 Whisper 模型","Whisper models unavailable"):
                         panel.draft.id && panel.draft.id===panel.track.id?Ui.t("未检测到清晰语音","No clear speech detected"):Ui.t("生成可编辑的字幕草稿。歌曲建议先分离人声。","Create an editable transcript. For songs, separate the vocals first."):
                         panel.page===4?!Ai.models.voice?Ui.t("未找到 RMVPE 模型","RMVPE models unavailable"):Ui.t("跟踪人声基频，滚轮缩放曲线","Track vocal pitch and scroll to zoom"):
                         panel.page===3?!Ai.models.notes?Ui.t("未找到 Basic Pitch 模型","Basic Pitch model unavailable"):
                         panel.notes.id===panel.track.id && panel.notes.id?Ui.t("未检测到音符，可降低阈值或缩短最短时长","No notes found. Try a lower threshold or minimum length."):
                         Ui.t("识别复音音高和起止时间，可导出 MIDI 与 CSV","Detect polyphonic notes and timing for MIDI or CSV export"):
                         panel.page===2?!(panel.roformer?Ai.models.roformer:Ai.models.separation)?Ui.t("缺少所选分离模型","Selected separation model unavailable"):panel.roformer?Ui.t("自动分块与重叠拼接，可在「资源与队列」调整显存和精度。","Adjust memory, precision and overlap in Resources & queue."):Ui.t("分离完成后可在这里试听各音轨","Listen to each stem here after separation"):
                         panel.musicIndex && !Ai.models.mert?Ui.t("未找到 MERT 模型","MERT model unavailable"):
                         !panel.musicIndex && !Ai.models.search?Ui.t("缺少 CLAP 模型或词表","CLAP models or tokenizer missing"):
                         !panel.searchReady?Ui.t("请先导入本地音频","Import local tracks first"):panel.showResults?Ui.t("没有其他匹配的曲目","No other tracks to display"):
                         panel.indexed<panel.s.total?Ui.t("首次检索会为未索引的曲目提取特征","The first search will index tracks without embeddings"):
                         panel.page===1?Ui.t("按声音相似度排列其他曲目","Rank the other tracks by sound similarity"):Ui.t("输入乐器、风格、情绪或声音描述","Describe instruments, style, mood or sound")
                }
            }
            ColumnLayout {
                visible:panel.busy;anchors.centerIn:parent;width:parent.width*.7;spacing:14
                Txt {Layout.fillWidth:true;strong:true;size:15;color:Ui.ink;horizontalAlignment:Text.AlignHCenter;text:(panel.s.operation==="tags"?Ui.t("正在分析声音特征","Comparing label candidates"):panel.s.operation==="speech"?Ui.t("正在转录语音","Transcribing speech"):panel.s.operation==="voice"?Ui.t("正在跟踪人声基频","Tracking vocal pitch"):panel.s.operation==="notes"?Ui.t("正在识别音符","Extracting notes"):panel.s.operation==="separate"?Ui.t("正在分离音轨","Separating stems"):Ui.t("正在分析曲库","Analyzing library"))+"    "+(panel.s.progress||0)+" %"}
                Rectangle {Layout.fillWidth:true;height:5;radius:3;color:Ui.ctrl;Rectangle {width:parent.width*(panel.s.progress||0)/100;height:parent.height;color:Ui.accent;radius:3}}
                RowLayout {
                    Layout.alignment:Qt.AlignHCenter
                    Btn {glyph:panel.s.paused?"play":"pause";text:panel.s.paused?Ui.t("继续","Resume"):Ui.t("暂停","Pause");onClicked:Ai.pause()}
                    Btn {glyph:"x";text:Ui.t("取消","Cancel");onClicked:Ai.cancel()}
                }
            }
        }
        Txt {visible:!!text;Layout.fillWidth:true;color:Ui.amber;wrapMode:Text.Wrap;maximumLineCount:3;text:panel.submitError||panel.s.error||panel.s.detail||panel.s.fallback||""}
        RowLayout {
            Layout.fillWidth:true
            Btn {glyph:"cpu";flat:true;text:Ui.t("资源与队列","Resources & queue")+(Ai.queued.length?"  "+Ai.queued.length:"");onClicked:queueSheet.open()}
            Line {Layout.preferredWidth:1;Layout.preferredHeight:16;color:Ui.rim}
            Txt {
                Layout.fillWidth:true;size:11;color:Ui.muted
                readonly property bool currentResult:panel.page===(({similar:1,separate:2,notes:3,voice:4,speech:5,tags:6,index:panel.s.mert?1:0})[panel.s.operation]||0)
                    && (panel.page===0 || panel.s.id===panel.track.id)
                    && (panel.page!==1 || panel.musicIndex===!!panel.s.mert)
                    && (panel.page!==2 || panel.roformer===(panel.output.model==="BS-RoFormer"))
                text:currentResult && panel.s.cancelled?Ui.t("任务已取消","Cancelled"):currentResult && panel.s.backend?
                    (panel.s.audioBackend||panel.s.backend)+"    ·    "+Ui.fmt(panel.s.ms/1000,2)+" s":
                    panel.cpuOnly || App.prefs.aiBackend===1 || panel.page===3 && !App.prefs.aiBackend?"CPU":
                    App.prefs.aiBackend===3 || (!App.prefs.aiBackend && Ai.models.cuda)?
                        (Ai.models.cuda?"CUDA · "+Ai.models.cudaGpu:Ui.t("CUDA 不可用，将使用 CPU","CUDA unavailable, using CPU")):
                        (Ai.models.gpu?"DirectML · "+Ai.models.gpu:"CPU")
                HoverHandler {id:gpuHover}
                Tip {visible:gpuHover.hovered && !!panel.s.fallback;text:panel.s.fallback||""}
            }
            Txt {color:Ui.muted;size:11;text:panel.musicIndex?"MERT v1    ·    CC BY-NC 4.0":panel.page===5?"Whisper base    ·    INT8":panel.page===4?"RMVPE    ·    MIT / Apache 2.0":panel.page===3?"Basic Pitch    ·    Apache 2.0":panel.page===2?panel.roformer?"BS-RoFormer    ·    ep317":"HTDemucs    ·    CC BY-NC 4.0":"Northlight CLAP    ·    Apache 2.0"}
        }
    }
}

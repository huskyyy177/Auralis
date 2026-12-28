import QtQuick
import QtQuick.Layouts
import QtQuick.Controls
import Auralis

Sheet {
    id:sheet;objectName:"trackInfoSheet"
    property var track:({})
    property int section:0
    readonly property var pic:visible?App.pictureInfo(track):({})
    readonly property var analysis:track.id===App.current.id && App.report.frames?App.report:(track.metrics||{})
    heading:Ui.t("歌曲信息","Track information")
    glyph:"file-audio"
    width:Math.min(850,Overlay.overlay.width-36)
    height:Math.min(626,Overlay.overlay.height-40)
    function show(t) {
        if(!t || t.type!=="file")return
        track=t
        section=0
        open()
    }
    function refresh() {
        if(!visible)return
        let item=App.library.entry(track.id)
        if(item.id)track=item
    }
    Connections {
        target:App.library
        function onUpdated(id){if(id===sheet.track.id)sheet.refresh()}
        function onReloaded(){sheet.refresh()}
        function onMetricsStored(){sheet.refresh()}
    }
    function present(d,n){return d && d[n]!==undefined && d[n]!==null && String(d[n]).length}
    function rowsFor(t,s) {
        let rows=[]
        function row(zh,en,val){if(val!==undefined && val!==null && String(val).trim()!=="")rows.push([Ui.t(zh,en),String(val)])}
        function add(k,zh,en){if(present(t,k))row(zh,en,t[k])}
        function part(k){return t[k] && t[k+"Total"] && !String(t[k]).includes("/")?t[k]+" / "+t[k+"Total"]:t[k]}
        if(s===0){
            add("title","曲名","Title");add("subtitle","副标题","Subtitle");add("artist","艺术家","Artist")
            add("album","专辑","Album");add("album_artist","专辑艺术家","Album artist")
            row("盘号","Disc",part("disc"));row("曲号","Track",part("track"));add("discTitle","分盘名称","Disc title")
            add("date","发行日期","Release date");add("originalDate","首发日期","Original release")
            add("genre","流派","Genre");add("mood","情绪","Mood");add("language","语言","Language")
            add("composer","作曲","Composer");add("lyricist","作词","Lyricist");add("arranger","编曲","Arranger")
            add("conductor","指挥","Conductor");add("performer","演奏","Performer");add("producer","制作人","Producer")
            add("remixer","混音","Remixer");add("engineer","录音师","Engineer");add("work","作品","Work")
            add("movement","乐章","Movement");add("movementNumber","乐章序号","Movement no.");add("grouping","分组","Grouping")
            add("publisher","发行商","Label");add("copyright","版权","Copyright");add("isrc","ISRC","ISRC")
            add("barcode","条形码","Barcode");add("catalogNumber","目录编号","Catalog no.")
            add("tagBpm","速度标签","BPM tag");add("tagKey","调性标签","Key tag")
            add("encoder","编码器","Encoder");add("encodedBy","编码者","Encoded by");add("tagFormat","标签格式","Tag format")
            row("歌词","Lyrics",t.lyricName||t.sidecar||(t.lyrics?Ui.t("内嵌歌词","Embedded lyrics"):""))
            if(t.pictures)row("内嵌封面","Embedded artwork",t.pictures)
            add("comment","注释","Comment")
        } else if(s===1) {
            row("文件位置","File",t.path);row("文件大小","File size",Ui.bytes(t.bytes)+"  ·  "+t.bytes+" B")
            row("修改时间","Modified",Qt.formatDateTime(new Date(Number(t.stamp)),"yyyy-MM-dd hh:mm:ss"))
            row("时长","Duration",Ui.time(t.duration,true));add("format","格式","Format");add("container","封装","Container")
            add("codecName","编码","Codec");add("mpeg","MPEG","MPEG");add("profile","编码规格","Profile")
            if(t.compression)row("压缩方式","Compression",t.compression==="lossless"?Ui.t("无损","Lossless"):Ui.t("有损","Lossy"))
            if(t.dsdRate){
                row("DSD 速率","DSD rate","DSD"+t.dsdSpeed+"  ·  "+t.dsdRate+" Hz")
                row("位序","Bit order",t.bitOrder)
                if(t.sacdTrack)row("SACD 分区","SACD area",t.sacdArea===1?Ui.t("立体声","Stereo"):Ui.t("多声道","Multichannel"))
                row("PCM 转换","PCM conversion",Ui.rate(App.prefs.dsdPcmRate))
            } else if(t.rate)row("采样率","Sample rate",t.rate+" Hz")
            if(t.bits)row("位深","Bit depth",t.bits+" bit")
            if(t.kbps)row("码率","Bit rate",t.kbps+" kbps")
            add("channels","声道数","Channels");add("layout","声道布局","Layout");add("channelMode","声道模式","Channel mode")
            add("audioStreams","音频流","Audio streams");add("frameSize","每帧采样数","Samples / frame")
            add("mpegFrames","MPEG 帧","MPEG frames");add("seekHeader","定位头","Seek header")
            add("packets","封装帧数","Container frames");add("priming","编码前延迟","Initial padding");add("padding","尾部填充","End padding")
            add("chapters","章节","Chapters");add("tagFormat","标签格式","Tag format")
            if(t.tagBytes)row("标签大小","Tag size",Ui.bytes(t.tagBytes))
            add("replaygain_track_gain","曲目增益","Track gain");add("replaygain_track_peak","曲目峰值","Track peak")
            add("replaygain_album_gain","专辑增益","Album gain");add("replaygain_album_peak","专辑峰值","Album peak")
            for(let i=0;i<(t.artwork||[]).length;i++)row("封面 "+(i+1),"Image "+(i+1),[t.artwork[i].kind,Ui.pictureLabel(t.artwork[i])].filter(Boolean).join("  ·  "))
        } else if(s===2) {
            let m=analysis
            function metric(key,zh,en,unit,n) {if(present(m,key) && isFinite(m[key]) && m[key]>-175)row(zh,en,Ui.fmt(m[key],n||2)+" "+unit)}
            metric("bpm","速度估计","Estimated tempo","BPM",1);row("调性估计","Estimated key",m.key)
            metric("lufs","综合响度","Integrated loudness","LUFS");metric("truePeak","真峰值","True peak","dBTP")
            metric("peak","采样峰值","Sample peak","dBFS");metric("rms","有效值","RMS","dBFS")
            metric("lra","响度范围","LRA","LU");metric("crest","峰均比","Crest factor","dB")
            metric("plr","全曲峰响比","PLR","dB");metric("psr","最小短时峰响比","Min PSR","dB")
            metric("rmsPercentileRange","RMS 百分位跨度","RMS percentile range","dB");metric("drMeter","DR Meter","DR Meter","dB")
            metric("correlation","相关系数","Correlation","",3)
        } else {
            for(let k of Object.keys(t.tags||{}).sort())row(k,k,t.tags[k])
        }
        return rows
    }
    readonly property var rows:visible?rowsFor(track,section):[]
    onSectionChanged:scroll.positionViewAtBeginning()
    ColumnLayout {
        anchors.fill:parent;anchors.margins:18;spacing:14
        RowLayout {
            Layout.fillWidth:true;Layout.fillHeight:true;spacing:20
            ColumnLayout {
                Layout.preferredWidth:218;Layout.maximumWidth:218;Layout.fillHeight:true;spacing:8
                Artwork {
                    Layout.fillWidth:true;Layout.preferredHeight:218;entry:sheet.track;glyphSize:68
                    MouseArea {anchors.fill:parent;cursorShape:Qt.PointingHandCursor
                        onClicked:{sheet.close();Ui.shell.openDialog("artwork",{entry:sheet.track,ids:[sheet.track.id]})}}
                }
                Txt {Layout.fillWidth:true;visible:!!text;text:Ui.pictureLabel(sheet.pic);size:11;color:Ui.muted}
                Txt {Layout.fillWidth:true;text:Ui.title(sheet.track);strong:true;size:17;color:Ui.ink;wrapMode:Text.Wrap;maximumLineCount:2}
                Txt {Layout.fillWidth:true;text:sheet.track.artist||"";visible:!!text;size:13}
                Item {Layout.fillHeight:true}
                Btn {Layout.fillWidth:true;glyph:"download";text:Ui.t("提取原图","Extract original");enabled:!!sheet.pic.ext;onClicked:Ui.shell.extractArt(sheet.track)}
                RowLayout {
                    Layout.fillWidth:true;spacing:6
                    Btn {Layout.fillWidth:true;glyph:"image";text:Ui.t("封面","Artwork");onClicked:{sheet.close();Ui.shell.openDialog("artwork",{entry:sheet.track,ids:[sheet.track.id]})}}
                    Btn {Layout.fillWidth:true;glyph:"file-text";text:Ui.t("歌词","Lyrics");onClicked:Ui.shell.openLyrics(sheet.track)}
                }
            }
            Line {vertical:true;Layout.fillHeight:true}
            ColumnLayout {
                Layout.fillWidth:true;Layout.fillHeight:true;spacing:7
                RowLayout {
                    Layout.fillWidth:true;spacing:3
                    Repeater {
                        model:Ui.en?["Song","Audio file","Analysis","All tags"]:["歌曲","音频文件","分析结果","全部标签"]
                        Btn {required property int index;required property string modelData;flat:true;active:sheet.section===index;text:modelData;onClicked:sheet.section=index}
                    }
                    Item {Layout.fillWidth:true}
                    Btn {glyph:"copy";flat:true;tip:Ui.t("复制本页","Copy this page");enabled:!!sheet.rows.length;onClicked:App.copyText(sheet.rows.map(r=>r[0]+"\t"+r[1]).join("\n"))}
                }
                Line {Layout.fillWidth:true}
                ListView {
                    id:scroll;Layout.fillWidth:true;Layout.fillHeight:true;clip:true
                    boundsBehavior:Flickable.StopAtBounds
                    model:sheet.rows
                    ScrollBar.vertical:ScrollBar {width:7}
                    delegate:Item {
                        id:r
                        required property var modelData
                        width:scroll.width;height:Math.max(33,Math.max(label.implicitHeight,value.implicitHeight)+15)
                        Txt {id:label;x:1;y:7;width:142;wrapMode:Text.Wrap;elide:Text.ElideNone;text:r.modelData[0];color:Ui.muted}
                        TextEdit {
                            id:value;readOnly:true;selectByMouse:true;textFormat:TextEdit.PlainText;wrapMode:TextEdit.Wrap
                            x:152;y:7;width:Math.max(20,parent.width-x-15);text:r.modelData[1]
                            font.family:Ui.font;font.pixelSize:Ui.px(13);color:Ui.ink;selectionColor:Ui.accent;selectedTextColor:Ui.onAccent
                        }
                        Line {width:parent.width-11;anchors.bottom:parent.bottom}
                    }
                    ColumnLayout {
                        anchors.centerIn:parent;visible:!scroll.count
                        Txt {text:sheet.section===2?Ui.t("暂无整曲分析","No track analysis"):Ui.t("无标签","No tags");color:Ui.muted}
                        Btn {visible:sheet.section===2;glyph:"chart-area";enabled:!App.job.active;text:Ui.t("分析歌曲","Analyze track");onClicked:{App.analyzeTrack(sheet.track.id)}}
                    }
                }
            }
        }
        Line {Layout.fillWidth:true}
        RowLayout {
            Layout.fillWidth:true
            Btn {text:Ui.t("打开目录","Show in folder");glyph:"folder-open";flat:true;onClicked:App.reveal(sheet.track.path)}
            /*@full*/Btn {flat:true;glyph:"scan-search";text:Ui.t("声音标签","AI labels");tip:Ui.t("声音标签","AI labels");onClicked:{sheet.close();Ui.shell.openAi(sheet.track,6)}}/*@end*/
            Item {Layout.fillWidth:true}
            Btn {text:Ui.t("编辑标签","Edit tags");glyph:"tags";visible:!sheet.track.cue && !sheet.track.sacdTrack;onClicked:{sheet.close();Ui.shell.openDialog("tags",{entry:sheet.track,ids:[sheet.track.id]})}}
            Btn {text:Ui.t("导出 JSON","Export JSON");glyph:"file-json";onClicked:Ui.shell.saveAs("metadata","json",{id:sheet.track.id,title:sheet.track.title})}
            Btn {text:Ui.t("完成","Done");Layout.minimumWidth:76;primary:true;onClicked:sheet.close()}
        }
    }
}

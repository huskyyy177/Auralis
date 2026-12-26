# Auralis 1.1.0

Windows x64 · C++20 · Qt 6.8 Quick / QML

Auralis 是一台本地音乐播放与音频分析工作站。主窗口用于浏览、播放和分析。音频对比、DSP 与测量工具可以各开一个独立窗口，放在不同屏幕上。

[中文手册](docs/Guide.zh.md) · [English guide](docs/Guide.en.md) · [交互式精度报告](docs/Accuracy.html) · [测量条件](docs/Accuracy.md) · [工程与验证记录](docs/Engineering.md) · [模型与组件授权](assets/licenses/SOURCES.md)

## 开始使用

打开运行目录里的 **Auralis.exe**。请保留同目录的 DLL、qml、platforms、sqldrivers、models 等文件夹。AuralisVst.exe 是按需启动的插件宿主。运行时无需另装 Qt、Python、Visual Studio 或 FFmpeg 命令行。

1. 首次打开会静默预览合成参考信号。先调低硬件音量，按 **Ctrl+O** 选一首或多首歌，也可以把音频或目录拖入窗口。空格控制播放与暂停。
2. 按 **Ctrl+,** 打开「设置 → 常规」，选择简体中文或 English，可单独启用**高对比度**、修改主题和字号。设置自动保存。按 **F1** 搜索手册。
3. 按 **Alt+I** 看歌曲信息。点击封面可选择图片并提取原图。「正在播放 → 歌词」可导入 LRC、TXT、SRT 或 VTT，也可直接拖入一个歌词文件。手动歌词保存在本地库。媒体库可以筛出缺少封面或歌词的歌曲。按 Ctrl 或 Shift 多选分析，点表格图标可导出所选歌曲或筛选结果的元数据和测量值。
4. 按 **F5** 计算整曲。离线分析中拖动波形选时段，在 STFT 上按住 Shift 框选频带。质量评估中可读到各项动态指标，使用「帮助 → 精度验证」查看测试条件与实测值。
5. 按 **Ctrl+K** 打开本地 AI。选中歌曲可查找相似音乐、分轨、识别音符、跟踪音高、转录语音或查看声音标签。使用试听设备前请先确认音量。

![Auralis 实时分析工作区与合成参考信号](docs/Auralis.png)

## English quick start

Run **Auralis.exe** with all subfolders in place. The first launch displays a synthetic reference without starting playback. Lower the hardware volume before listening. Press **Ctrl+,** and choose **常规 → 界面语言 → English**. General settings include a high-contrast switch and text sizing. Press **F1** for the searchable guide.

**Ctrl+O** opens local files. **Alt+I** shows metadata, artwork and measured values. Use the spreadsheet icon in the Library to export the selection or filtered list as CSV or JSON. Drop one lyric file on the main window or import it on the Lyrics tab. Press **F5** to measure the track. **Alt+6**, **Alt+7** and **Alt+8** open Compare, DSP and Measurement as separate windows. **Ctrl+K** opens local AI and **Help → Accuracy results** shows the recorded measurements. Choose **Full report** for the [offline report in English](docs/Accuracy.html#en).

## 工作区与窗口

| 快捷键 | 入口 | 常用功能 |
|---|---|---|
| Alt+1 | 媒体库 | 目录扫描与监视、封面、目录树、标签、智能列表、批量整理 |
| Alt+2 | 正在播放 | 队列、歌词与偏移、标记、定位、A–B、变速变调、历史 |
| Alt+3 | 实时分析 | 20 种仪表、三处取样、冻结、标签、拆分、浮动与导出 |
| Alt+4 | 离线分析 | 波形、STFT 局部细化、CQT、小波、Mel、PSD、PSR 曲线、频带与分段报告 |
| Alt+5 | 质量评估 | 响度、真峰值、动态范围、满幅与静音事件、声道统计、带宽与量化线索 |
| Alt+6 | 音频对比窗口 | 拖入 A/B、延迟对齐、响度匹配、差分声谱、Null Test、ABX |
| Alt+7 | DSP 窗口 | 16 个可排序模块、均衡、FIR、卷积、动态、矩阵、最多 8 个 VST3 / CLAP 效果器 |
| Alt+8 | 测量工具窗口 | 信号发生器、单音与双音失真、脉冲衰减、传输响应、延迟与电平校准 |

## 测量如何解读

**RMS Percentile Range** 为非静音 100 ms RMS 的 P95 减 P10。旧版的 dr 只迁移到这一项。**DR Meter · Auralis 3 s v1** 逐声道比较完整 3 秒块的次高峰值与能量最高 20% 块的正弦校准 RMS，然后对声道分贝取平均。该实现不保证与商业 TT DR Meter 等价。LRA、Crest Factor、PLR 和滚动 3 秒 PSR 分开显示。

[完整报告](docs/Accuracy.html) 可在浏览器中独立打开、按指标查看偏差和容差、展开原始记录并导出 CSV 或 JSON。[精度记录](docs/Accuracy.md) 汇总 **108 项**已完成的数字路径检查，包含 [37 条 ITU](docs/accuracy/itu.json)、[60 条 EBU](docs/accuracy/ebu.json) 与 [11 项软件基准](docs/accuracy/bench.json)。这些记录均达到对应判据，适用条件和版本列在报告里。另列整数直通、FFT、延迟、DSD 与插件的工程检查。未接受机构认证。带宽、有效位数、来源、BPM、调性及和弦属于估计。THD+N 和 SINAD 应以已知激励测量。

## 音频与数据

- 默认使用 WASAPI 共享、系统默认设备、软件增益 −12 dB、DSP 总旁路。独占整数直通要求相同采样率、足够位深、无处理及单位增益。切到 0 dB 前先降低外部音量。
- DSF、DSDIFF 和可读的未加密 SACD ISO 默认转换到 PCM。DSD64 至 DSD512 可选 88.2、176.4 或 352.8 kHz 转换，调节截止频率和增益。DoP 需要兼容的双声道 WASAPI 独占整数设备，Native DSD 需要兼容的 ASIO 驱动。**普通声卡请保持 PCM。** 直通旁路软件增益，使用 DAC 音量。每次启动必须重新确认设备。
- 输入支持 CUE、M3U/M3U8、PLS、HTTP(S)、电台、TCP / UDP PCM、RTP L16、麦克风、系统回环与 ASIO 输入。网络地址可能写入会话和工程，请避免包含凭据。
- **Ctrl+S** 保存引用源文件的工程，**Ctrl+E** 导出立体声 WAV、FLAC、ALAC、AAC、MP3、Opus 或 Vorbis。其他页面可导出 HTML、PDF、CSV、JSON、PNG、SVG 或 M3U8。时间选区作用于音频渲染，频带框选只用于测量。
- 数据默认保存在 `%LOCALAPPDATA%\Auralis\Auralis`。library.sqlite3 存媒体、手动歌词和会话，ai.sqlite3 存本地特征，cache 存分析缓存，auralis.log 存诊断信息。可通过环境变量 `AURALIS_DATA_DIR` 指定独立的绝对路径。普通试听和分析保留原文件。写标签、重命名与移动文件会修改源文件或其位置。

## 本地 AI

| 功能 | 引擎 | 用法 |
|---|---|---|
| 文字搜索、声音标签 | Northlight CLAP | 用中文或英文描述音乐，按余弦相似度排序。标签为候选建议 |
| 相似音乐 | CLAP / MERT-v1-95M | 可用两套独立索引。首次检索补齐未分析项，可选只搜已索引曲目 |
| 音源分离 | HTDemucs、BS-RoFormer ep317 | 整曲或选区，导出人声与伴奏，HTDemucs 还可分为鼓、贝斯、其他乐器与人声 |
| 音符识别 | Basic Pitch + 频谱峰值细化 | 复音事件、MIDI、含原曲和选区时间的 CSV |
| 音高跟踪 | RMVPE | 10 ms 帧，基频曲线、显著度、有声帧和 CSV |
| 语音转录 | Whisper base | 可校订的字幕草稿，支持 LRC / SRT / VTT / TXT，确认后可用作歌词 |

应用通过 ONNX Runtime 在本机推理，自动选择 CPU 或 DirectML。模型按需加载，后台任务可以暂停或取消。BS-RoFormer 固定在 CPU 上运行，需预留 8 GiB 可用内存，优先尝试默认的 HTDemucs。AI 结果可有漏检或误识别，发布前请核对内容与使用权。

**许可提示**　HTDemucs 和 MERT 权重采用 CC BY-NC 4.0，仅限非商业用途。FFTW 与 ASIO 接口采用 GPL 选项。第三方效果器以当前用户权限运行，只选择可信任的插件。请在商业使用或公开分发前逐项核对授权、源码和再分发义务。

## 源码构建与边界

采用 Visual Studio 2022 x64 C++ 工具链、Windows SDK、Qt 6.8.3 MSVC x64、Qt Shader Tools、CMake 与 Ninja。在源码根目录执行

```powershell
.\tools\build.ps1 -Qt 'D:\Qt\6.8.3\msvc2022_64' -Deploy
```

源码和依赖在本工作区，模型仅保留一份，位于运行目录的 models。构建脚本保留该目录。发行目录为 x64 Release，开发检查入口和自制插件样例只供开发构建。未做长时间压力测试、真实独占 DAC / 原生 DSD / ASIO 回读、实体 SACD 专辑兼容性或第三方商业插件矩阵测试。详见[工程与验证记录](docs/Engineering.md)。

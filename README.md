# Auralis 1.3.0

Windows x64 · C++20 · Qt 6.8 Quick / QML

Auralis 是一款本地音乐播放器和音频分析工作站。双击歌曲，封面随黑胶唱片转动，歌词随时间滚动。点某一句就能从那里开始听，右键还能循环这一句。收起播放页，回到原来的曲库、选区或仪表。

![沉浸播放页，黑胶唱片、逐词高亮、双语歌词与播放控制](docs/screens/listening.png)

## 选择版本

在 [GitHub Releases](https://github.com/huskyyy177/Auralis/releases) 查看已发布版本。以下为 1.3.0 的便携包文件名。

| 版本 | 文件 | 用途 |
|---|---|---|
| **Lite 轻量版** | `Auralis-1.3.0-Lite-win-x64.zip` | 音乐播放、时频与响度分析、诊断、查重、对比、ABX、DSP、声学测量和 EQ |
| **完整版** | `Auralis-1.3.0-win-x64.zip` | 在 Lite 基础上增加本地 AI 模型、CPU / DirectML 推理、MCP 和 PEAQ |
| CUDA 13 扩展 | `Auralis-1.3.0-CUDA13-win-x64.zip` | 仅供完整版选装，需兼容的 NVIDIA 驱动 |

听歌和常规测量选 **Lite** 即可。完整解压后运行 `AuralisLite\AuralisLite.exe` 或 `Auralis\Auralis.exe`。两版各自保存设置和曲库，请将它们放在不同目录，避免混用同名 DLL。

[中文手册](docs/Guide.zh.md) · [English quick start](#english-quick-start) · [English guide](docs/Guide.en.md) · [两版差异](docs/Lite.md) · [MCP 接入](docs/MCP.md) · [分析插件 SDK](sdk/README.md) · [1.3 验证记录](docs/Validation-1.3.md) · [历史精度报告](docs/Accuracy.html) · [工程记录](docs/Engineering.md) · [授权](assets/licenses/SOURCES.md)

## 1.3 听歌指南

| 想做什么 | 操作 |
|---|---|
| 打开歌曲 | **Ctrl+O** 载入。媒体库双击或点封面的播放按钮直接播放。点底栏封面或按 **Alt+2** 展开，**Esc** 收起，**F11** 全屏 |
| 切换画面 | 右上角「更多」切换黑胶与方形封面、旋转、封面氛围背景及自动展开。**L** 切换歌词独显，**V** 看频谱或波形 |
| 跟唱或练习 | 将同名歌词放在歌曲旁，或拖入歌词文件。支持逐词、译文、点击定位、右键单句循环或跨句 A–B。**Ctrl+Shift+F** 查原文和译文，**Ctrl+↑ / ↓** 每次校正 0.1 秒 |
| 自己做时间轴 | 点击歌词旁的笔，**Ctrl+Enter** 打行时间，**Ctrl+Shift+Enter** 打词时间。可预览、撤销、保存到库或另存 LRC |
| 边工作边听 | **Ctrl+Shift+M** 打开迷你播放器，**Ctrl+Shift+L** 打开桌面歌词。锁定后可点击穿透，在主窗口再按同一快捷键解锁 |
| 接着听 | 点爱心收藏，点歌手浏览曲库。**A** 打开专辑，按碟号和曲号从任意一首开始听。**Ctrl+D** 将当前歌曲加入歌单。**Q** 展开队列，**Ctrl+F** 在队列中搜索，可插队、调整顺序。月亮按钮设置定时暂停或曲末停止 |
| 切歌和音质 | 默认无缝衔接。在设置 → 常规 → 曲目衔接中可选 1、2、3、5 或 8 秒交叉淡化，限满足条件的本地共享立体声 PCM。**Ctrl+Alt+2** 进入原播放工作台 |

[10 秒播放实录 · 静音](docs/screens/playing.mp4) · [专辑曲序](docs/screens/album.png) · [收藏到歌单](docs/screens/playlist.png) · [歌词与时间轴](docs/screens/lyrics-editor.png) · [纯音乐视图](docs/screens/visualizer.png) · [桌面歌词](docs/screens/desktop-lyrics.png)

## 1.3 分析与测量

- **DSP 性能**　按 Alt+7 查看各节点处理耗时、P50 / P95、音频周期占用、插件报告延迟、峰值、RMS、异常样本和设备时钟趋势。可以保存 JSON。内置参数支持时间包络和 A/B 快照，任意两个活动节点可对比增益、残差、相位和相干度。
- **诊断与定位**　F5 分析后，在质量评估中输入「1–3 秒 RMS 高于 -24 dBFS」或「所有鼓点增强位置」。点结果查看对应时段。离线图增加多分辨率 STFT、声道相关性、宽度、相位分布及三频段活动。完整版可以对照同曲已有的模型证据。
- **多录音与版本比较**　以一份录音为共同参考，估计相对时钟偏差、局部漂移和拟合区间。按抵消深度、Bark NMR 或加权谱距离排名，可导出 JSON / CSV。完整版还可同时计算 GstPEAQ Basic 和 Advanced。模型给出研究性估计，上游未达到全部 ITU-R BS.1387-1 符合性容差。
- **已知激励测量**　单音和双音支持拟合基波、谐波和互调，选择分析频带，读取 THD、THD+N、SINAD 和噪声。声卡回环与麦克风校准可独立应用，保留原始频响。
- **媒体库与输出**　多选歌曲按录音内容查找疑似重复项，逐对试听，不自动移除文件。网络输入增加 RTP L24。固定 WASAPI 共享设备断开时可保留播放位置，按需允许原设备重新连接后继续播放。

![DSP 性能面板，节点负载、输入输出读数与音频时钟](docs/screens/performance.png)

[参数包络](docs/screens/automation.png) · [音频诊断](docs/screens/diagnostics.png) · [多分辨率 STFT](docs/screens/multiresolution.png) · [时钟漂移](docs/screens/recorder.png) · [残差定位](docs/screens/timeline.png) · [PEAQ](docs/screens/peaq.png) · [瀑布图](docs/screens/waterfall.png) · [EQ 预测](docs/screens/eqPreview.png) · [多声道矩阵](docs/screens/matrix.png) · [DSP 节点](docs/screens/nodes.png)

## 安装和运行

`Auralis-1.3.0-win-x64.zip` 主包已含 CPU、DirectML、所有本地模型、MCP 和分析 SDK。解压到独立目录运行。需要 NVIDIA 加速时，把同版 `Auralis-1.3.0-CUDA13-win-x64.zip` 解压到主包所在的同一父目录，合并为 `Auralis\cuda`。保留主程序旁边的 DirectML 版 onnxruntime.dll。不要用 CUDA 目录中的同名文件覆盖它。安装支持 CUDA 13 的 NVIDIA 驱动后重启 Auralis。使用打包的运行库无需另装 CUDA Toolkit。

## 开始使用

请保留主程序旁的 DLL、qml、platforms、sqldrivers 等文件夹，完整版还需要 models。两版按需启动效果器进程 AuralisVst.exe。只有完整版提供推理进程 AuralisGpu.exe。运行时无需另装 Qt、Python、Visual Studio 或 FFmpeg 命令行。

1. 首次打开会静默预览合成参考信号。先调低硬件音量，按 **Ctrl+O** 选一首或多首歌，也可以把音频或目录拖入窗口。空格控制播放与暂停。
2. 按 **Ctrl+,** 打开「设置 → 常规」，选择简体中文或 English，可单独启用**高对比度**、修改主题和字号。设置自动保存。按 **F1** 搜索手册。
3. 按 **Alt+I** 看歌曲信息。点击封面可选择图片并提取原图。在播放页可导入 TTML、YRC、LRC、SRT、VTT 或 TXT，也可直接拖入一个歌词文件。手动歌词保存在本地库。媒体库可以筛出缺少封面或歌词的歌曲。按 Ctrl 或 Shift 多选分析，点表格图标可导出所选歌曲或筛选结果的元数据和测量值。
4. 按 **F5** 计算整曲。离线分析中拖动波形选时段，在 STFT 上按住 Shift 框选频带。质量评估中可读到各项动态指标，使用「帮助 → 精度验证」查看测试条件与实测值。
5. 完整版可按 **Ctrl+K** 打开本地 AI。选中歌曲可查找相似音乐、分轨、识别音符、跟踪音高、转录语音或查看声音标签。使用试听设备前请先确认音量。

![Auralis 实时分析工作区与合成参考信号](docs/Auralis.png)

## 让 AI 控制分析（完整版）

按 **Ctrl+, → AI 控制 · MCP**，选择「连接当前窗口」或「独立后台分析」，复制 Codex 或通用客户端配置。也可以在程序目录用以下命令输出当前安装位置的配置。

```powershell
.\AuralisMcp.exe --standalone --config codex
.\AuralisMcp.exe --config json
```

独立模式使用单独的曲库，可静默分析本地文件，禁用播放和采集。桌面模式在设置中启用，额外权限逐项授予。先让 AI 调用 `auralis_status`，再指定文件、时间范围和分析需求。完整手册列出 [31 个工具与调用顺序](docs/MCP.md)。本地程序可读取音频样本，请只连接可信客户端。外部客户端可能会将结果发送到其服务商。

## English quick start

Choose [Lite or Full](https://github.com/huskyyy177/Auralis/releases). Both include the vinyl player, synced lyrics, DSP, diagnostics, comparisons, measurements and EQ. Full also includes local AI, MCP and PEAQ. Extract the entire folder and run **AuralisLite.exe** or **Auralis.exe**. The two editions use separate libraries and settings by default.

Full includes CPU and DirectML inference. Merge the optional matching CUDA 13 add-on into the same parent folder for a compatible NVIDIA driver. Use **Settings → AI control · MCP** to copy client settings. See the [MCP guide](docs/MCP.md#english-quick-start) for a silent standalone engine or desktop control. The first launch displays a synthetic reference without starting playback. Lower the hardware volume before listening. Press **Ctrl+,** and choose **常规 → 界面语言 → English**. General settings include a high-contrast switch and text sizing. Press **F1** for the searchable guide.

**Ctrl+O** loads local files. Press **Alt+2** for Now Playing, **L** for lyrics only, **V** for spectrum or waveform, **A** for the album, **Ctrl+D** to add to a playlist, **Q** for the queue, **Ctrl+Shift+F** to search lyrics, **Ctrl+Shift+M** for the mini player or **Ctrl+Shift+L** for desktop lyrics. Press **Esc** to return and **Ctrl+Alt+2** for the player workspace. **Alt+I** shows metadata, artwork and measured values. Use the spreadsheet icon in the Library to export the selection or filtered list as CSV or JSON. Drop one lyric file on the main window or import it on the Lyrics tab. Press **F5** to measure the track. **Alt+6**, **Alt+7** and **Alt+8** open Compare, DSP and Measurement as separate windows. **Ctrl+K** opens local AI in Full. **Help → Accuracy results** shows the recorded measurements. Choose **Full report** for the [offline report in English](docs/Accuracy.html#en).

## 工作区与窗口

| 快捷键 | 入口 | 常用功能 |
|---|---|---|
| Alt+1 | 媒体库 | 目录扫描与监视、封面、目录树、标签、智能列表、批量整理 |
| Alt+2 | 正在播放 | 旋转封面、双语歌词、频谱、队列、定时和歌词编辑 |
| Ctrl+Alt+2 | 播放工作台 | 歌词与偏移、标记、定位、A–B、变速变调、历史 |
| Alt+3 | 实时分析 | 20 种仪表、处理节点取样、冻结、标签、拆分、浮动与导出 |
| Alt+4 | 离线分析 | 波形、多分辨率 STFT 与局部细化、CQT、小波、Mel、PSD、PSR 曲线、频带与分段报告 |
| Alt+5 | 质量评估 | 条件诊断、响度、真峰值、动态范围、满幅与静音事件、多声道与空间统计、分析插件、带宽与量化线索 |
| Alt+6 | 音频对比窗口 | 多版本排名、亚采样与漂移补偿、差分、相位、群延迟、Bark 掩蔽、ABX、PEAQ（完整版） |
| Alt+7 | DSP 窗口 | 性能、参数包络、同步节点、均衡、FIR、卷积、动态、矩阵、最多 8 个 VST3 / CLAP 效果器 |
| Alt+8 | 测量工具窗口 | 信号发生器、失真、脉冲与扫频、衰减瀑布、传递函数、参数 EQ |

## 测量如何解读

**RMS Percentile Range** 为非静音 100 ms RMS 的 P95 减 P10。旧版的 dr 只迁移到这一项。**DR Meter · Auralis 3 s v1** 逐声道比较完整 3 秒块的次高峰值与能量最高 20% 块的正弦校准 RMS，然后对声道分贝取平均。该实现不保证与商业 TT DR Meter 等价。LRA、Crest Factor、PLR 和滚动 3 秒 PSR 分开显示。

[1.3 定向验证](docs/Validation-1.3.md) 按算法、数字链路和物理链路列出本次结果与未验证项。[1.2 记录](docs/Validation-1.2.md) 保留此前的对齐、插件、声学、感知、时频、GPU 和 MCP 测量条件。历史[完整报告](docs/Accuracy.html) 可在浏览器中独立打开、按指标查看偏差和容差、展开原始记录并导出 CSV 或 JSON。[精度记录](docs/Accuracy.md) 汇总 **108 项**已完成的数字路径检查，包含 [37 条 ITU](docs/accuracy/itu.json)、[60 条 EBU](docs/accuracy/ebu.json) 与 [11 项软件基准](docs/accuracy/bench.json)。这些记录均达到对应判据，适用条件和版本列在报告里。另列整数直通、FFT、延迟、DSD 与插件的工程检查。未接受机构认证。带宽、有效位数、来源、BPM、调性及和弦属于估计。THD+N 和 SINAD 应以已知激励测量。

## 音频与数据

- 默认使用 WASAPI 共享、系统默认设备、软件增益 −12 dB、DSP 总旁路。独占整数直通要求相同采样率、足够位深、无处理及单位增益。切到 0 dB 前先降低外部音量。
- DSF、DSDIFF 和可读的未加密 SACD ISO 默认转换到 PCM。DSD64 至 DSD512 可选 88.2、176.4 或 352.8 kHz 转换，调节截止频率和增益。DoP 需要兼容的双声道 WASAPI 独占整数设备，Native DSD 需要兼容的 ASIO 驱动。**普通声卡请保持 PCM。** 直通旁路软件增益，使用 DAC 音量。每次启动必须重新确认设备。
- 输入支持 CUE、M3U/M3U8、PLS、HTTP(S)、电台、TCP / UDP PCM、RTP L16 / L24、麦克风、系统回环与 ASIO 输入。网络地址可能写入会话和工程，请避免包含凭据。
- **Ctrl+S** 保存引用源文件的工程，**Ctrl+E** 导出立体声 WAV、FLAC、ALAC、AAC、MP3、Opus 或 Vorbis。其他页面可导出 HTML、PDF、CSV、JSON、PNG、SVG 或 M3U8。时间选区作用于音频渲染，频带框选只用于测量。
- 完整版默认使用 `%LOCALAPPDATA%\Auralis\Auralis`，Lite 使用 `%LOCALAPPDATA%\Auralis\Auralis Lite`。library.sqlite3 存媒体、手动歌词和会话，cache 存分析缓存，auralis.log 存诊断信息。完整版另有 ai.sqlite3 存模型特征。可通过环境变量 `AURALIS_DATA_DIR` 为每版指定独立的绝对路径。普通试听和分析保留原文件。写标签、重命名与移动文件会修改源文件或其位置。

## 本地 AI（完整版）

| 功能 | 引擎 | 用法 |
|---|---|---|
| 文字搜索、声音标签 | Northlight CLAP | 用中文或英文描述音乐，按余弦相似度排序。标签为候选建议 |
| 相似音乐 | CLAP / MERT-v1-95M | 可用两套独立索引。首次检索补齐未分析项，可选只搜已索引曲目 |
| 音源分离 | HTDemucs、BS-RoFormer ep317 | 整曲或选区，导出人声与伴奏，HTDemucs 还可分为鼓、贝斯、其他乐器与人声 |
| 音符识别 | Basic Pitch + 频谱峰值细化 | 复音事件、MIDI、含原曲和选区时间的 CSV |
| 音高跟踪 | RMVPE | 10 ms 帧，基频曲线、显著度、有声帧和 CSV |
| 语音转录 | Whisper base | 可校订的字幕草稿，支持 LRC / SRT / VTT / TXT，确认后可用作歌词 |

应用通过 ONNX Runtime 在本机推理，按模型和可用资源选择 CUDA、DirectML 或 CPU。BS-RoFormer 可选 2、4、8 秒或自动分块，支持混合 FP16 和 5%–75% 重叠。显存预算基于分配器控制和占用监测，驱动可能短时超出预算。队列支持优先级、暂停、恢复和取消，一次运行一个模型任务。AI 结果可有漏检或误识别，发布前请核对内容与使用权。

**许可提示**　HTDemucs 和 MERT 权重采用 CC BY-NC 4.0，仅限非商业用途。FFTW 与 ASIO 接口采用 GPL 选项。第三方效果器以当前用户权限运行，只选择可信任的插件。请在商业使用或公开分发前逐项核对授权、源码和再分发义务。

## 源码构建与边界

Lite 构建使用独立音频运行库，参阅 [Lite 编译步骤](docs/Lite.md#从源码构建-lite)。两版均采用 Visual Studio 2022 x64 C++ 工具链、Windows SDK、Qt 6.8.3 MSVC x64、Qt Shader Tools、CMake 与 Ninja。构建完整版时先将同版主包内的 `Auralis\models` 放到源码根目录下相同路径，再执行

```powershell
.\tools\build.ps1 -Qt 'D:\Qt\6.8.3\msvc2022_64' -Deploy
```

模型位于运行目录的 models，构建脚本保留该目录。可选 CUDA 组件单独放入 cuda 子目录。发行目录为 x64 Release，附带独立的分析插件示例、MCP 客户端示例和 GstPEAQ 可重建源码。自制 VST3 / CLAP 故障夹具与开发检查入口只在开发构建中启用。本次使用合成信号、静音共享输出和本机回环检查数字路径。未做长时间压力测试、真实独占 DAC / 原生 DSD / ASIO 回读、实体 SACD 专辑兼容性或第三方商业插件矩阵测试。详见[工程与验证记录](docs/Engineering.md)。

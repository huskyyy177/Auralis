# Auralis Lite 1.3.0

**Windows x64** · `Auralis-1.3.0-Lite-win-x64.zip` · [已发布版本](https://github.com/huskyyy177/Auralis/releases) · [验证记录](Validation-1.3.md)

只需要播放、分析、对比、调音和声学测量时，选择 Lite 即可。将整个 ZIP 解压到可写目录，运行 `AuralisLite\AuralisLite.exe`。无需安装 Python、Qt、FFmpeg、AI 模型或 CUDA。保留 EXE 旁的 DLL 和子目录。

按 **Ctrl+O** 打开音频，**F5** 计算整曲。**Alt+6**、**Alt+7** 和 **Alt+8** 分别打开音频对比、DSP 和测量窗口。**F1** 打开随包的 18 章中英文手册。首次显示合成参考信号，默认静音。播放、直通或现场扫频前请先调低硬件音量。

按 **Alt+2** 进入播放页。黑胶、方形封面、双语逐词歌词、打点编辑、歌词查找、喜欢、队列、交叉淡化和桌面歌词在 Lite 中均可使用。**A** 打开专辑，**Ctrl+D** 将当前歌曲加入歌单，**V** 切换频谱和波形，**L** 歌词独显，**Q** 显示队列。按 **Ctrl+Alt+2** 打开播放工作台。

![两版共有的沉浸播放页](screens/listening.png)

## 选择版本

| 功能 | Lite | 完整版 |
|---|---|---|
| 入口 | `AuralisLite.exe` | `Auralis.exe` |
| 按声音查重、自动诊断、多版本与时钟、DSP 性能和参数包络 | 支持 | 支持 |
| 曲库、歌词、封面、播放、标签和导出 | 支持 | 支持 |
| 实时仪表、时频分析、响度、真峰、动态、空间音频 | 支持 | 支持 |
| 亚采样对齐、时钟漂移、极性、差分、相位与群延迟、ABX | 支持 | 支持 |
| 声学测量、房间模态、参数 EQ、DSP、VST3 / CLAP、分析 SDK | 支持 | 支持 |
| 相似检索 | MFCC、速度与峰均比 | 另有 CLAP 和 MERT 模型 |
| 感知评价 | Bark 掩蔽、NMR、加权对数谱距离 | 另有 PEAQ Basic / Advanced 研究估计 |
| 文字找歌、声音标签、分轨、模型音符与音高识别、语音转录 | 无 | 支持 |
| AI 控制、MCP 桥接进程和后台分析服务 | 无 | [31 个 MCP 工具](MCP.md) |
| 推理运行库 | 无 | 内含 CPU 和 DirectML，可选 CUDA 13 |

Lite 移除了神经网络评分和模型推理。常规节奏、调性、和弦和频谱峰值分析使用信号处理算法，可以继续使用。CLAP 效果器采用音频插件协议，和声音检索模型是两项独立功能。两版都可加载外部插件，请只安装可信组件。

Lite 的音频运行库按音频用途编译。导出支持 WAV、FLAC、ALAC、AAC、MP3、Opus 和 Vorbis。WebP 封面使用单独的解码器。部分罕见格式和容器的兼容范围可能和完整版不同。

## 两版共存

| | Lite | 完整版 |
|---|---|---|
| 启动文件 | `AuralisLite\AuralisLite.exe` | `Auralis\Auralis.exe` |
| 默认数据目录 | `%LOCALAPPDATA%\Auralis\Auralis Lite` | `%LOCALAPPDATA%\Auralis\Auralis` |

两个目录可以放在同一父目录中。保留独立的运行库，避免混用同名 DLL。各版分别保存曲库、设置、缓存和播放位置。要交换工作，可按 **Ctrl+S** 保存工程，在另一版中打开。工程引用原始音频，请保留源文件。若手动设置了 `AURALIS_DATA_DIR`，每版应使用不同的绝对路径。

CUDA 13 扩展只适用于完整版。需要本地模型或 MCP 时，请单独安装完整版。无需往 Lite 文件夹中添加任何模型或推理组件。

## 从源码构建 Lite

以下步骤供开发者使用。运行发行包可跳过本节。桌面程序沿用[完整版开发环境](Engineering.md#编译)，需要 MSVC 2022 x64、Windows SDK、Qt 6.8.3 MSVC x64、Qt Shader Tools、CMake 和 Ninja。音频 DLL 使用独立工具链。

1. 安装 Python 3.14 或更高版本以读取 `.tar.zst`，以及 Git Bash 或 MSYS2、MinGW-w64 UCRT64 GCC 与 binutils、NASM、pkgconf。确认 Bash 中的 `gcc`、`objdump`、`nasm`、`pkgconf`、`cmake`、`ninja` 可用。发行构建使用 GCC 16.2。
2. 在仓库根目录打开 PowerShell，根据本机位置调整 Bash 和 Qt 路径。首条命令下载音频库构建输入，第二条命令的数值表示并行编译任务数。

```powershell
python -B -X utf8 tools/lite-codecs.py
& 'D:\Git\bin\bash.exe' tools/lite-codecs.sh 16
.\tools\build.ps1 -Lite -Deploy -Qt 'D:\Qt\6.8.3\msvc2022_64'
python -B -X utf8 tools/package.py --lite
```

音频组件位于 `.build/lite-codecs/runtime`，应用编译目录为 `.build/lite`，部署到 `AuralisLite\`。打包脚本会拒绝模型、推理库、额外的程序、数据库、开发输出或已经存在的同名 ZIP。构建 Lite 不需要准备完整版运行目录或模型。

### 音频库来源与编译选项

| 组件 | 版本与来源 |
|---|---|
| FFmpeg | [8.1.4 源码](https://ffmpeg.org/releases/ffmpeg-8.1.4.tar.xz)，启用 LGPL v3 选项。共享 avformat、avcodec、avutil、swresample |
| SoXR | [0.1.3 源码](https://deb.debian.org/debian/pool/main/libs/libsoxr/libsoxr_0.1.3.orig.tar.xz)，含 PFFFT，关闭 OpenMP |
| 音频、图像及压缩库 | [MSYS2 UCRT64](https://repo.msys2.org/mingw/ucrt64/) 的 libogg 1.3.6、libvorbis 1.3.7、Opus 1.6.1、LAME 3.100、libwebp 1.6.0、zlib 1.4 |
| 构建工具 | [MSYS2](https://repo.msys2.org/msys/x86_64/) 的 GNU Make 4.4.1，仅用于编译 |

参阅 [Python 输入清单](https://github.com/huskyyy177/Auralis/blob/main/tools/lite-codecs.py) 和 [FFmpeg 构建参数](https://github.com/huskyyy177/Auralis/blob/main/tools/lite-codecs.sh)。Qt、FFTW、ASIO、音频依赖等各自受上游条款约束。随包 `licenses` 目录含组件说明和许可，FFTW 与 ASIO 使用 GPL 选项。

### 编译边界

`-Lite` 启用 `AURALIS_LITE=ON`。CMake 在编译前排除推理、模型任务、MCP 与 PEAQ 源码及其依赖。`tools/lite-ui.py` 生成独立的 QML、快捷键和双语手册，遇到未标记的完整版入口时终止构建。`tools/deploy-lite.py` 从单独的 Qt 暂存目录选取运行组件，保留 Basic 样式、对话框、图像、SQLite、网络、SDK 和许可。完整源码树与便携包的体积不同。

## English quick start

Find the Lite package for Windows x64 on [Releases](https://github.com/huskyyy177/Auralis/releases). Extract the entire folder and run **AuralisLite.exe**. Press **Ctrl+,** to select English under 常规 → 界面语言. Use **Ctrl+O** to open audio, **Alt+2** for the vinyl player and synced lyrics, **F5** to analyze it and **F1** to read the Lite guide. The Lite and full editions keep separate libraries and settings by default.

Lite retains playback, signal analysis, time alignment, drift compensation, ABX, auditory masking, room measurements, EQ, effects and the analyzer SDK. It omits AI models, inference, PEAQ and MCP. For these features, install the full edition in its own folder. The CUDA add-on works only with the full edition.

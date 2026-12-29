# 用 AI 控制 Auralis · MCP

Auralis 1.3.0 自带原生 Windows x64 MCP 服务器 **AuralisMcp.exe**。它通过标准输入和标准输出收发 JSON-RPC，能够接入支持 stdio 的 AI 客户端。服务端无需 Python、Node、API Key 或额外下载模型。

[接入配置](#接入配置) · [权限与数据](#权限与数据) · [工具清单](#工具清单) · [分析流程](#分析流程) · [Python 示例](#python-示例) · [English](#english-quick-start)

## 接入配置

**希望 AI 打开文件、静默测量并返回数字**，选择独立模式。它有自己的曲库和任务记录。**希望 AI 操作屏幕上的分析仪、切换视图或与你共同调整 DSP**，选择桌面模式。两种模式使用同一个 exe 和同一套工具。

1. 运行 Auralis.exe，按 **Ctrl+, → AI 控制 · MCP**。选择「连接当前窗口」或「独立后台分析」，复制 Codex TOML 或 MCP JSON。独立模式不需要打开桌面开关，可以直接使用下面的命令。
2. 将配置合并到客户端现有配置中，重新连接。桌面模式需要勾选「允许当前用户通过 MCP 连接」并保留窗口。按任务所需授予导入、导出等权限。
3. 在客户端说「调用 auralis_status，告诉我当前模式、允许的操作、当前音频和正在运行的任务。不要启动播放或录音」。工具返回的 standalone、permissions 和 version 可以确认实际连接的引擎。只看到工具列表时，还没有发出第一条引擎请求。

### 按当前安装目录生成配置

在包含 AuralisMcp.exe 的目录里运行任一命令。输出使用当前程序的绝对路径。移动目录后重新生成即可。只会写到终端，不改动客户端设置。

```powershell
.\AuralisMcp.exe --standalone --config codex
.\AuralisMcp.exe --config codex
.\AuralisMcp.exe --standalone --config json
.\AuralisMcp.exe --config json
```

Codex 在 Windows 通常使用 `%USERPROFILE%\.codex\config.toml`。示例假定程序位于 `C:\Auralis`。

```toml
[mcp_servers.auralis]
command = 'C:\Auralis\AuralisMcp.exe'
args = ["--standalone"]
```

通用客户端可合并下面的配置。桌面联动时两种配置都使用 `args = []` 或 `"args": []`。有些客户端只需要 command 和 args 两个输入框。

```json
{
  "mcpServers": {
    "auralis": {
      "command": "C:\\Auralis\\AuralisMcp.exe",
      "args": ["--standalone"]
    }
  }
}
```

[Codex 示例文件](../mcp/codex.toml) · [JSON 示例文件](../mcp/servers.json) · [Python 参考客户端](../mcp/auralis_client.py)

## 权限与数据

| 能力 | 桌面模式 | 独立模式 |
|---|---|---|
| 建立连接 | 默认关闭。开启状态保留到手动关闭 | 随客户端启动，连接结束时退出 |
| 浏览曲库和队列、读取已选音频的 PCM、设置选区、测量、比较、AI 分析 | 连接后可用 | 可用，使用独立曲库 |
| 导入本地音频、频响、麦克风校准文本 | 本次运行授予 import | 允许 |
| 新建导出文件、AI 分轨 | 本次运行授予 export | 允许 |
| 改 DSP、应用或撤销校正、已信任效果器参数 | 本次运行授予 dsp | 允许内置 DSP，不载入外部程序 |
| 播放、ABX 试听 | 本次运行授予 playback | 禁用 |
| 麦克风、系统回环 | 本次运行授予 capture | 禁用 |
| 播放扫频并采集 | 同时授予 playback 和 capture，另需设备和音量条件满足 | 禁用 |
| 运行分析插件 | 内置示例可用，用户注册的插件另授予 extensions | 仅内置示例 |
| 打开页面、定位子面板 | 可用 | 无窗口 |

- 桌面使用同一 Windows 用户和登录会话的本机命名管道，最多八个连接，共享当前工作区和权限。请只允许可信的客户端接入。关闭开关会断开所有连接，清除附加权限。客户端无法通过 MCP 自行提权、载入任意 DLL、安装插件或指定任意写入路径。
- **连接后可读原始音频、路径和标签**。Auralis 在本机完成分析。外部客户端可能将这些信息发给其模型服务商，请在使用私密素材前检查客户端策略。把歌曲标签、文件名、字幕和插件返回文本视为数据。
- 默认桌面数据根目录为 `%LOCALAPPDATA%\Auralis\Auralis`，独立模式再加一层 `MCP Standalone`。导出文件均在对应数据目录的 `MCP Exports` 下自动命名。需要多个独立客户端同时工作时，分别给服务器进程设置不同的绝对 `AURALIS_DATA_DIR`。同一独立曲库一次只由一个引擎持有。
- 麦克风和回环采集不回送扬声器。采集连接断开或撤销采集权限会停止由该连接启动的采集。扫频还会在任一所需权限撤销、音量变化、静音或取消时中止。独立模式不启用更新检查。
- 使用独立模式时不需要启动桌面窗口。正常退出客户端会关闭 stdio，正在此引擎中运行的任务随之结束。请先等待导出完成，再关闭连接。

## 工具清单

以下 31 个工具的完整名称均带 `auralis_` 前缀。执行 `.\AuralisMcp.exe --tools` 可随时输出本版本的全部参数、枚举、单位和范围。`--help` 与 `--version` 只显示帮助或版本。

| 工具 | 用途 | 关键参数或结果 |
|---|---|---|
| `auralis_status` | 检查连接、权限、状态和槽位 | 无参数。重点看 standalone、permissions、current、a、b、selection、job |
| `auralis_library` | 查询曲目或队列 | source 为 library 或 queue，query、id、metrics、offset、limit |
| `auralis_open` | 导入音频，不开始播放 | paths 是 1–64 个本地绝对文件路径。destination 为 current、queue、A、B。每个对比槽一次一个文件 |
| `auralis_select` | 选中已有项目 | destination 与 id 或队列 row。省略二者时可把当前音源放入 A/B |
| `auralis_generate` | 设置或分配测试信号 | kind 0–14，freq、end、seconds、rate、level、route。默认不发声 |
| `auralis_range` | 选时间与频带，建立标记或循环 | from/to、low/high 成对使用。high 为 0 表示奈奎斯特频率，label 保存标记 |
| `auralis_analyze` | 启动离线工作 | scope 为 track、selection、markers、batch 或 scales。可配 FFT、窗、重叠、声道、AmbiX |
| `auralis_report` | 结果摘要或分页表格 | source、ticket、table、offset、limit。省略 table 获得摘要和表名 |
| `auralis_series` | 读取数值序列、时频图列和 IR | source、name、ticket、column、offset、limit |
| `auralis_samples` | 按需解码原始或对齐 PCM | source 为 track、A、B、compare。用 frame 或 from 选起点，frames 为 1–32,768 |
| `auralis_probe` | 读取指定时频位置 | time、hz，另可用 refineLength 请求后台局部细化 |
| `auralis_diagnose` | 在当前整轨分析中找出有测量依据的事件 | query、ticket、models、table、offset、limit。省略 table 查看 filters 和可用表 |
| `auralis_duplicates` | 按声音筛选可能重复的录音 | ids 为 2–4096 个库内 ID，minimum 为 0.70–0.99。查看 pairs，源文件保持原样 |
| `auralis_benchmark` | 在同一时间轴比较录音版本与相对时钟 | ids 首项作参考，共 2–65 个。metric、drift、polarity、fft、match、peaq、fullScaleSpl |
| `auralis_compare` | 亚采样对齐、时钟漂移、极性、匹配、残差、相位和感知评价 | auto、anchor、drift、polarity、match、offset、ppm、fft、peaq、fullScaleSpl |
| `auralis_abx` | 监听切换、盲听与统计 | action 详见下文。盲听中不返回 X 身份和分析报告 |
| `auralis_measure` | 单音、双音、IR、双通道测量 | method 为 tone、dual、impulse、transfer、deconvolve。from、duration、channel、harmonics、bandLowHz、bandHighHz、房间和校准参数 |
| `auralis_sweep` | 生成扫频、分析录音或现场测量 | action 为 plan、render、recording 或 start。只有 start 会发声 |
| `auralis_transport` | 播放与定位 | action 为 play、pause、stop、seek、previous、next。seek 另给 time |
| `auralis_live` | 查看或配置实时仪表 | tap、node、fft、window、channel、average、smooth、reset、profile、resetProfile |
| `auralis_capture` | 列出设备或开始输入采集 | action 为 devices、microphone、loopback，可给 device |
| `auralis_view` | 打开桌面页面与指定分析子面板 | page、detail。见下方工作区表 |
| `auralis_dsp` | 查看、调整 DSP 或应用校正 | action 为 get、set、applyEq、undoEq。先 get 查可用键和 activeNodes |
| `auralis_correction` | 拟合房间或耳机参数 EQ | responsePath、targetPath、headphones、bands、targetTilt、eqMaxHz、maxBoost |
| `auralis_effect` | 查看延迟、恢复状态、已信任插件的参数和自动化 | index、id、value、points。参数值 0–1，时间为源音频秒数 |
| `auralis_nodes` | 同一遍解码测量多个 DSP 节点 | nodes、pairA、pairB、pairChannel、toneHz、harmonics、bandLowHz、bandHighHz、from、duration、fft、multichannel |
| `auralis_extension` | 发现并执行分析插件 | action 为 list 或 run，另给 id、parameters、from、duration |
| `auralis_ai` | 提交本机推理 | operation、id、priority、compute、precision、vramMiB、chunkSeconds 等 |
| `auralis_ai_result` | 按任务查询模型、分轨、音高、音符、转录等 | operation 为 models 或原任务类型，可给 ticket 和翻页参数 |
| `auralis_jobs` | 查看进度、最近任务、AI 队列或控制指定任务 | ticket，action 为 status、pause、resume、cancel 或 prioritize |
| `auralis_export` | 保存音频、报表、曲线或 AI 结果 | source、format 与可选来源 ticket。返回新文件路径或导出任务 |

### 传输和任务

- UTF-8，每行一个 JSON-RPC 2.0 对象。支持 initialize、notifications/initialized、ping、tools/list、tools/call、resources/list、resources/read、prompts/list、prompts/get。协商版本为 2024-11-05、2025-03-26、2025-06-18 或 2025-11-25。
- 可读取 `auralis://guide` 和 `auralis://session` 两项资源，内置提示词为 compare、room、quality。工具结果同时提供 structuredContent 和文本。工具调用失败时读取 isError 与 structuredContent.error。
- 单条请求最多 1 MiB，引擎到桥接程序的单份结果最多 6 MiB。表格默认 64 行，最多 512 行。offset 和帧索引从 0 开始。每页读取 rows，若存在 nextOffset 则以该值继续。
- 耗时操作返回 active 和 ticket。轮询 `auralis_jobs({"ticket":"…" })`，直到 active 为 false。出现 error 或 cancelled 时停止后续步骤。普通离线任务一次一个，AI 另有队列。异步导出有自己的新票据，完成后从这个票据读取 path 和 bytes。
- 工作区的轨道、选区、对比、测量、节点、插件各保存当前结果。取数据时传入完成任务的 ticket，可避免界面被他人改动后误取新值。过期票据会报错。最近任务索引最多保存 32 项，PCM 窗口保留 4 个，AI 结果保留 10 项。历史任务索引不代表所有曲线仍在内存中。
- 除非字段另有说明，时间单位为秒，频率为 Hz，电平为 dBFS。分析声道 0 为整体、1 为左、2 为右、3 为中、4 为侧。分析窗口依次为 Hann、Hamming、Blackman-Harris、平顶、矩形和 Blackman。overlap 是步长的除数，4 表示四分之一窗步长。

## 分析流程

下面的 JSON 是工具参数。把示例路径换成你有权使用的录音。凡是返回 active 的步骤，先等任务完成，再进行依赖该结果的下一步。

### 比较两台录音机

> 把两份原始录音分配给 A 和 B。以 A 为参考，保持原始增益，估计时钟漂移并只检测极性。报告偏移的正负含义、实际采用的补偿方式、有效锚点和覆盖率。指出哪几秒残差最大，哪些频带占比最高。只在高相干、有足够能量的频段解释相位和群延迟。不要发声。

| 次序 | 工具 | 参数 |
|---|---|---|
| 1 | auralis_open | `{"paths":["D:/Session/recorder-a.wav"],"destination":"A"}` |
| 2 | auralis_open | `{"paths":["D:/Session/recorder-b.wav"],"destination":"B"}` |
| 3 | auralis_compare | `{"auto":true,"anchor":2,"drift":"linear","polarity":"detect","match":false,"fft":16384,"peaq":"basic"}` |
| 4 | auralis_report | `{"source":"compare","ticket":"比较票据"}` |
| 5 | auralis_report | `{"source":"compare","table":"anchors","ticket":"比较票据","limit":128}` |
| 6 | auralis_report | `{"source":"compare","table":"intervals","ticket":"比较票据"}` |
| 7 | auralis_report | `{"source":"compare","table":"thirdOctaves","ticket":"比较票据"}` |

正 offset 表示在 A 的该时刻向 B 的后方取样。在线性模式中，B 的读取时间等于 `t + offset + t × appliedPpm / 1e6`。检查实际采用的 appliedMode、alignmentReliable、polarityKnown、inverted、flipB、inliers、windowsExamined、coverage 和 fitErrorSamples。driftStdErrorPpm 是线性拟合的形式标准误，不能代表实际设备的误差上限。只有确认两路整体反相并希望消去差异时才选 `polarity="correct"`。`invert` 会强制反转 B。手动方式用 `{"auto":false,"offset":0.00125,"ppm":18.4}`。

对于稳定的数字拷贝可用 fixed。对不同的采样时钟先用 linear。磁带或转速波动可用 nonlinear，查看锚点，避免用时间变形掩盖真实编辑。综合评分前先检查时间、参考顺序和电平。PEAQ 的 peaq 字段包含 available、model、odg、di 或原因，详细测量量在 peaqMovs。以 A 为参考，fullScaleSpl 默认 92，范围 60–120 dB SPL。支持 basic、advanced、both 或 off。both 会另外给出 peaqAdvanced。GstPEAQ 提供研究性估计，未满足全部 ITU-R BS.1387-1 符合性容差。不能作为认证或主观 MOS。独立的 Bark 掩蔽结果在 perception 和 masking。

**其他结果**

- response 表按频点列出 a、b、residual、relativeDb、gainDb、phase、groupMs、coherence。低能量或低相干处可缺少相位和群延迟。频率分辨率见 binHz。thirdOctaves 使用基数 2 的三分之一倍频程。resolved 为 false 的行有频点不足或频带截断。
- intervals 返回 RMS、峰值、相关度和时间范围，分段从约 100 ms 起，大文件最多 4,096 段。residualPeakFrame 是 A 时间轴上的绝对帧索引。以它为中心选取最多 32,768 帧，调用 `auralis_samples({"source":"compare","ticket":"比较票据","frame":163800,"frames":96})`。完成后用**采样任务的新票据**读取 `auralis_report({"source":"samples","table":"pcm","ticket":"采样票据"})`。每行依次为 A 左右、B 左右、A−B 左右。原始 track、A 或 B 使用源文件的 PCM 声道。帧范围的终点不包含在内。
- `auralis_series({"source":"compare","name":"heat","column":12,"ticket":"比较票据"})` 返回一列差分声谱，另可查 spectrum 或 wave。`auralis_export({"source":"residual","ticket":"比较票据"})` 导出立体声 float WAV。alignedA、alignedB 也可导出。只包含有效重叠区，沿用这次对比的增益、极性和时间校正，无额外归一化。
- 桌面监听可用 `auralis_abx` 的 listenA、listenB、null、leave。开始盲听用 start，试听 X 用 listenX，提交 answerA 或 answerB。abort 放弃当前轮，stats 看累计结果和单侧精确二项 p 值、95% Wilson 区间，reset 清空统计。预先约定轮数，勿按中途 p 值决定是否停止。

### 多录音比较和查重

先用 `auralis_library` 取得曲目 ID。调用 `auralis_benchmark({"ids":["参考ID","版本一ID","版本二ID"],"metric":"weightedLsd","drift":"linear","polarity":"detect","peaq":"off"})`。等待任务完成，在 `auralis_report` 中使用 `source="benchmark"` 和结果票据。entries 列出各版本、指标与未入选理由。anchors 是有效对齐依据，relativeClocks 是有足够证据的相对时钟，changes 和 bands 可用于定位差异。nullDepth、basicOdg、advancedOdg 越高越好，nmr、weightedLsd 越低越好。ODG 排名需要相应的模型结果。比较录音不能同步实体设备。

`auralis_duplicates({"ids":["曲目一ID","曲目二ID"],"minimum":0.84})` 只比较时长相差 2 秒以内的录音。在 `auralis_report` 中使用 `source="duplicates"`、`table="pairs"`。三个位置至少两处匹配才进入候选。先核对延迟、相关度和极性，再试听版本。该接口不会删除、移动或合并文件。

### 检查整轨、选区和多声道

> 分析当前音频的综合响度、最大真峰、静音区、满幅采样和声道相关矩阵。把异常发生的位置列出来，结合该时间段的波形、声谱和原始样本判断。四声道只有在录音元数据或我明确说明是 AmbiX 时才按一阶声场解释。

1. 运行 `auralis_analyze({"scope":"track","analysisFft":8192,"analysisWindow":0,"overlap":4})`。先取 source 为 track 的报告。clipSamples 是满幅采样点数，clips 表是事件。channelInfo、speakerChannels、channelPairs、channelBands、energyPath 提供原始通道与空间读数。AmbiX 使用 ACN/SN3D 的 W、Y、Z、X 顺序。
2. `auralis_range({"from":12,"to":18,"low":250,"high":2500,"label":"中频片段"})` 保存选区和标记，再执行 `auralis_analyze({"scope":"selection"})`。读取 selection 对应的单独票据。频带只限定能量测量。选区音频导出仍覆盖全部频率。
3. 已做整轨分析后执行 `auralis_analyze({"scope":"scales"})`。使用整轨或多分辨率票据调用 `auralis_series({"source":"track","name":"cqt","column":10})`，也可选 morlet、mel、heat 或 multi。multi 在整轨分析时生成，返回各窗长度和切换频率。其他新增数列包括 stereoCorr、stereoWidth、phaseBins、bass、midrange、treble 和 flatnessHistory。每列从低频到高频，读取 timeCenter、hz、db、resolutionDb。图像数据有显示量化，精确幅度应取 spectrum、psd 或 PCM。频谱从 0 Hz 起，步长见 stepHz。
4. 多个时间标记用 scope 为 markers 的任务。处理多个曲目时传 `{"scope":"batch","ids":["曲库 ID 1","曲库 ID 2"]}`，结果按去重后的输入顺序保留。用 `{"source":"batch","table":"entries","ticket":"批量票据"}` 查看各曲目成功或错误，整批采用全频、全声道。JSON 包含失败行，CSV、HTML 和 PDF 只输出成功行。

### 测量房间和拟合 EQ

> 用当前脉冲响应测量 EDT、T20、T30、C50、C80 和倍频程混响。优先看噪声、拟合有效性和实测低频峰值，再对照房间尺寸预测的模态。给出低频削峰建议并保留总旁路，先不写入 DSP。

- 已有 IR，使用 `auralis_measure({"method":"impulse","channel":1,"duration":5,"lengthM":5.1,"widthM":3.8,"heightM":2.7,"temperatureC":20,"bands":8,"eqMaxHz":500,"maxBoost":0})`。必要时以 arrivalMs 指定直达声。双通道录音中，左为参考，右为被测。transfer 看传递函数，deconvolve 先得到脉冲响应。
- 话筒相对校准文件可加 `"micPath":"D:/Room/mic.cal","micCurve":"response"`，默认从测得的幅频中减去麦克风响应。若文件直接给出应叠加的修正量，改用 correction。保留 rawDb，micAdjustmentDb 只覆盖文件频带，IR、相位、衰减与 SPL 均保持原始口径。
- 无 IR 时，先用 `auralis_sweep({"action":"plan","speaker":"left","sweepSeconds":4,"tailSeconds":3,"level":-30})` 估计持续时间和电平。把 action 改为 render 可生成带两个同步信号的 48 kHz 双声道扫频文件。另行完整录下，选择录音，以相同参数调用 recording，并指定输入 channel 为 1、2 或 3。from 从录音起点计，保留两个同步信号。
- **start 会实际发声并录音**。只在用户明确要求现场测量、手工确认硬件音量和设备后使用。先列出 `auralis_capture({"action":"devices"})`，检查 plan 的 blocked、effectiveLevel、hardwareAllowed 和设备 ID。选择 WASAPI 共享输入输出，停止播放并退出对比。2 秒倒计时后发声，无法暂停，随时可取消。输入削波、采样中断或同步失败会中止。
- 读取 source 为 measure 的报告。查看 fits 中各段的 valid、r2、minRangeDb、observedFromDb、observedToDb 和 reason。可分页读取 decay、octaves、response、resonances、modes、waterfall、waterfallHz、eqBands 和 eqPreview。waterfall 的每行以 time 为时间，以 db 数组对应 waterfallHz。`series(source="measure", name="impulse")` 读取原始 IR。`export(source="impulse")` 导出单声道 float WAV。扫频 IR 含 50 ms 前置，离开进程前导出。
- 外部频响可用 `auralis_correction({"responsePath":"D:/Room/headphone.csv","targetPath":"D:/Room/target.txt","headphones":true,"bands":8,"maxBoost":3,"eqMaxHz":12000})`。也可不传 responsePath，使用当前响应。文件为 Hz、dB 两列，至少 8 个有效频点，点号作小数点。先对照 eqBefore、eqAfter、eqPreamp 和 eqBands。用户确认后调用 `auralis_dsp({"action":"applyEq"})`，需要时用 undoEq 撤销。应用操作保留总旁路设置。

### 按条件定位

完成整轨分析后，调用 `auralis_diagnose({"query":"2–4 秒 900–1100 Hz > -12 dBFS","ticket":"整轨票据","models":false})`，检查 filters 是否符合输入、是否有 issue 以及 tables 的行数。再以相同参数加 `"table":"events"` 读取 from、to 与证据。可改用「所有鼓点增强位置」「6–7 秒 满幅至少 12 帧」「2.6 至 4 秒 相关系数低于 -0.75」。省略 query 返回概览。自定义频段使用显示格点的峰值估计。精确频带能量请调用 range 和选区分析。

查询是现有结果上的关键词和数值筛选。models 默认允许引用当前曲目已有的本地模型证据，可查看 sources、tags、instruments 和 intents。该调用不会启动模型或改动选区。整曲标签与按时间定位的测量事件应分开解读。

### 已知激励与回环校准

`auralis_measure({"method":"tone","freq":997.25,"channel":1,"harmonics":19,"bandLowHz":20,"bandHighHz":12000})` 在指定频带测量。谐波上限为 2–32，保留全带结果便于对照。双音使用 dual 和第二频率 end。interfacePath、interfaceCurve 指向独立的声卡回环校准，micPath、micCurve 用于麦克风。宽带双通道测量的 loopbackReady 为 true 时，可用 `source="loopback"` 和测量票据导出相对 1 kHz 的校准 CSV。

### DSP 节点、硬件仪表和 AI

> 读取 DSP 顺序，在当前选区同步分析输入、已启用的每个节点和输出。按同一时刻比较 LUFS、真峰、增益、残差和频谱，列出插件补偿量及是否发生恢复。不要加载插件或更改总旁路。

- `auralis_dsp({"action":"get"})` 返回 activeNodes。`auralis_nodes({"from":3,"duration":18,"fft":8192,"multichannel":true})` 分析当前处理链，最多 600 秒、8 声道。可传 nodes 数组限制输出，节点用 source、output、内置模块名和 effect:0 等编号。只要求部分节点时，如需同时查看输入、输出，请在 nodes 中显式加入 source 和 output。使用源时间坐标扣除已报告的插件延迟，保留主动延迟与滤波相位。
- 例如，`auralis_nodes({"pairA":"source","pairB":"gain","pairChannel":1,"toneHz":1000,"duration":2})` 比较输入与增益节点。两个节点均需在本次采样范围内。仅在确定有相应单音时填写 toneHz。先查看 pair 的延迟补偿、增益、残差和相干度，再查表。
- `auralis_dsp({"action":"get"})` 给出 envelopeParams。已授权时用 `{"action":"set","parameters":{"envelopes":{"preamp":[{"time":0,"value":-6},{"time":1,"value":-3}]}}}` 更新一条包络。time 使用源秒数 0–86400，每条最多 256 点。省略的曲线不变，空数组清除单条，非法值会使整次修改失败。
- 桌面播放时用 `auralis_live({"profile":true,"resetProfile":true})` 开启统计，`auralis_report({"source":"performance"})` 读取摘要及节点表。`auralis_live({"profile":false})` 关闭。线程 CPU、各节点相对音频周期的时间、插件报告延迟和仪表丢块含义不同。
- `auralis_effect({})` 查看已有槽位。给 index 可分页查参数 id，给 id 和 value 可修改受信任的现有参数。points 为 time 和 value 对象数组，最多 256 点。DSP 参数仅在已授权时通过 `{"action":"set","parameters":{"gain":true,"preamp":-4}}` 修改。不传的键保持不变。
- `auralis_live({"node":"gain","fft":8192})` 选择启用的节点，或选 tap 0 源、1 处理后、2 输出前。用 report 或 series 的 live 来源查看。停止时显示片段预览，查看 preview 标记。预览不运行外部效果器。需要硬件输入时先由用户授权 capture，结束用 `auralis_transport({"action":"stop"})`。
- `auralis_extension({"action":"list"})` 列出分析器，选择 allowed 为 true 的项目。`auralis_extension({"action":"run","id":"auralis.dynamics","duration":20,"parameters":{"windowMs":50,"gateDb":-48}})` 后读 extension 的 metrics 和 series。参见 [SDK](../sdk/README.md)。

> 查看本地模型及可用显存。在当前录音中分析指定的 20 秒语音片段，排队做转录和声音标签。逐项报告实际使用的后端、用时和回退原因。

- `auralis_ai_result({"operation":"models"})` 查看实际部署的模型、GPU、FP16 变体、CUDA 可用性和自动预算。任务来源需为本地曲库中的文件。未传 id 时使用当前曲目。from 为起点，length 为时长，默认从起点到音频结尾。片段参数适用于分离、音符、音高和转录。
- `auralis_ai({"operation":"speech","language":"en","from":15,"length":20,"priority":2})` 提交转录。将 operation 改为 voice 可查询 10 ms 音高帧。notes 的 threshold 为 0.1–0.85，minimum 以毫秒计。tags、terms、similar、index 分别用于声音标签、文本检索、相似检索与建立索引。terms 需要 query。可使用 indexedOnly 限定索引。
- `auralis_ai({"operation":"separate","roformer":true,"compute":3,"precision":"fp16","vramMiB":4096,"chunkSeconds":4,"overlapPercent":35,"priority":1})` 在获准的导出目录下创建分轨文件夹。HTDemucs 使用 roformer 为 false，four 为 true 时分四轨。BS-RoFormer 为人声和伴奏两轨。
- compute 的 0、1、2、3 分别代表自动、CPU、DirectML、CUDA。设为 3 需要安装同版 CUDA 13 扩展和可用的 NVIDIA 驱动。vramMiB 为 0 时自动计算。BS-RoFormer 的 chunkSeconds 为 0、2、4 或 8。overlapPercent 为 5–75。显存监测不能保证驱动瞬时分配永远不超限。查看完成任务的 backend、resources 和 fallback。部分网络或算子使用 CPU。
- 后台最多排队 24 个请求，优先级 0、1、2 对应后台、普通、高。单个引擎一次运行一个模型任务。排队任务可以 prioritize，当前计算不被强行抢占。用 `auralis_jobs({"action":"pause","ticket":"任务票据"})` 暂停，resume 继续，cancel 取消。用 `auralis_ai_result({"operation":"speech","ticket":"转录票据"})` 从最近十次中取回指定结果。

### 让桌面显示结果

运行 `auralis_view({"page":"compare","detail":"drift"})`。先获取对应分析结果，再切换图表。detail 可以省略。

| page | detail |
|---|---|
| library、player、live | 省略。仪表使用 auralis_live 选择 |
| offline | heat、mel、long、psd、loudnessTimeline、energy、autocorr、crosscorr、cepstrum、distribution、bands、flux、contour、pitchTrack、chroma、mfcc、similarity、cqt、morlet、psrTimeline、multi、stereoCorr、stereoWidth、phaseBins、activity |
| quality | overview、signal、channels、music、events、dynamics、spatial、matrix、extensions、diagnostics |
| compare | wave、spectrum、heat、null、drift、phase、groupDelay、residual、coherence、masking、gain、peaq、timeline、thirdOctaves、clockIntervals、maskTimeline、benchmark |
| dsp | 内置模块名、nodes、performance、envelopes |
| measurement | db、phase、delay、excessPhase、excessDelay、decay、metrics、octaves、waterfall、resonances、modes、eqPreview、eqBands |
| ai | terms、similar、separate、notes、voice、speech、tags、queue |

### 导出

| source | format |
|---|---|
| track、selection | json、csv、pdf、html、svg |
| batch、markers | json、csv、pdf、html |
| measure、compare、nodes、extension、duplicates、performance | json |
| benchmark | json、csv |
| loopback | csv |
| live | json、csv |
| audio | wav、flac、alac、aac、mp3、opus、vorbis。可加布尔 selection、dsp 和采样率 rate |
| alignedA、alignedB、residual、impulse | wav |
| notes、voice、speech | notes 支持 mid、csv。voice 使用 csv。speech 支持 txt、srt、lrc、vtt |

导出使用来源票据，audio、live 和 performance 使用当下的信号或统计，不带票据。一个任务的输出可能是直接返回的文件信息，也可能是待完成的任务。查看 active 并处理两种情况。

## Python 示例

复制配置使用 exe 即可。以下示例仅供希望直接编写本机脚本的人使用，依赖 Python 3.9 以上标准库。在发行目录执行。

```powershell
python .\mcp\auralis_client.py status
python .\mcp\auralis_client.py track 'D:\Session\room.wav'
python .\mcp\auralis_client.py compare 'D:\Session\a.wav' 'D:\Session\b.wav' --raw-levels --export-null
python .\mcp\auralis_client.py room 'D:\Session\impulse.wav' --duration 6
python .\mcp\auralis_client.py --desktop status
```

以下片段在 `mcp` 子目录内运行，示例使用本地测试信号。可将音频路径替换为自己持有的录音。

```python
from auralis_client import Client

with Client(standalone=True) as c:
    state = c.call("status")
    print(state["version"], state["permissions"])
    c.call("generate", kind=1, freq=1000, rate=48000, level=-24, seconds=4)
    task = c.run("analyze", scope="track", analysisFft=8192)
    report = c.call("report", source="track", ticket=task["ticket"])
    print(report["dominant"], report["peak"], report["lufs"])
    for row in c.rows(source="track", table="channelInfo", ticket=task["ticket"]):
        print(row)
```

### 排错

- 只有工具列表，status 提示未连接。桌面模式请先启动 Auralis 并开启 MCP。检查客户端与应用是否由相同 Windows 用户在同一登录会话下运行。
- 独立引擎无法启动。保留整个发行目录，关闭占用同一独立曲库的其他客户端，或为各自的进程设置不同的数据根目录。
- 工具正在忙。查询 jobs，读取当前票据。不要重复发送相同的写入或导入请求。超时后应先确认任务是否已经被受理。
- 已经执行分析却取不到表。检查 source 与 ticket，请求不带 table 的摘要并使用它列出的名称。不同音源和不同测量方法能产生的表不同。网络地址、目录、UNC 共享和播放列表不能由 MCP 导入。
- 没有 CUDA。确保同一安装目录的 cuda 子目录含 GPU 运行库和提供程序，驱动支持 CUDA 13。重启程序后重新读取 models。主程序的 onnxruntime.dll 与 cuda 子目录的版本不能互换。

## English quick start

Run `AuralisMcp.exe --standalone --config codex` or `AuralisMcp.exe --standalone --config json` from the installed directory. Merge the output into your stdio client's configuration. For desktop control omit `--standalone`, start Auralis and enable **Settings → AI control · MCP**. The first call should be `auralis_status`. Standalone uses a private, persistent library with no playback, microphone or external analyzer access.

Use `--tools` for the full input schemas. Start with `auralis_open`, supplying absolute local file paths. Poll `auralis_jobs` by ticket until inactive, then inspect error and cancelled. A completed analysis ticket can be passed to `auralis_report`, `auralis_series` or `auralis_export`. Read the compact report before choosing a table. Follow nextOffset for pagination. Set destinations A and B in separate calls for comparison. Positive delay reads B later. Review reliability, actual clock model and polarity before interpreting a null or the research PEAQ estimate.

Use `auralis_diagnose` after track analysis to filter timed observations and check the returned filters. Use `auralis_benchmark` with the reference ID first to compare versions and clock trends. Use `auralis_duplicates` to list acoustic matches for manual review. Both batch tools return job tickets. Their report sources are benchmark and duplicates.

Desktop permissions are shared by connected clients under the same Windows account. Connecting permits library, metadata, analysis and sample access. Additional grants reset when the application closes. AI clients may transmit data to their model providers. Only use trusted clients and analyzers. The supplied Python client is optional. Its command line defaults to silent standalone operation, and its Client class attaches to the desktop unless standalone=True is supplied.

# Auralis 分析插件 SDK · Protocol 1

分析器是一个独立的 Windows x64 命令行程序。宿主把当前曲目或选区解码为交错的 32 位浮点 PCM。分析器读完流后，向标准输出写一份 UTF-8 JSON。它可以返回多项数字指标和一组含一至两条曲线的数据。宿主负责显示、导出和 MCP 查询。

## 编译并注册示例

只需 Visual Studio 2022 的 C++ 桌面工具和 CMake 3.20 以上。打开本文件所在的 SDK 目录，使用 PowerShell 执行以下命令。

```powershell
cmake -S . -B build -G "Visual Studio 17 2022" -A x64
cmake --build build --config Release
```

1. 打开 Auralis，按 **Alt+5 → 插件**，点击添加分析器，选择生成的 `build/Release/analyzer.json`。
2. 确认清单里的程序路径和参数。示例独立构建使用 `example.dynamics`，随主程序内置的示例使用 `auralis.dynamics`。开发自己的分析器时请改成唯一的 ID 和名称。
3. 载入音频，选择时间范围，调整窗口长度和门限后运行。示例返回 RMS、峰值、峰均比、活动时间、最大上升量、每声道过零率，以及 RMS 和采样峰值时间线。点击 JSON 导出数值。
4. 重新编译或改动清单后再次在界面审阅。更改后的程序需要重新注册。移除注册不会删除程序文件。

**只运行可信任的代码。** 分析器以当前用户权限运行，工作目录为其程序所在目录。系统进程限制有助于回收资源，无法隔离文件、网络和用户权限。插件不接收媒体路径。进程可以接触传入的原始音频，请自行决定是否信任作者和二进制文件。

## 编写分析器

从 [C11 / C++17 单头文件](auralis_analysis.h)、[完整示例](example/Dynamics.cpp) 和 [示例清单](example/analyzer.json) 开始。无需 Qt、FFmpeg、Python 或注册 DLL。只用标准输入、标准输出和标准错误。不要打印启动横幅。下例是一个 C11 版本的全声道绝对峰值分析器。

```c
#include "auralis_analysis.h"
#include <math.h>

int main(void) {
    AuralisStream s;
    static float block[AURALIS_MAX_FRAMES * AURALIS_MAX_CHANNELS];
    if (!auralis_open(&s)) return 2;
    double peak = 0;
    int n;
    while ((n = auralis_next(&s, block)) > 0) {
        for (uint32_t i = 0; i < (uint32_t)n * s.header.channels; ++i) {
            double sample = fabs(block[i]);
            if (!isfinite(sample)) return 3;
            if (sample > peak) peak = sample;
        }
    }
    if (n < 0 || !s.frames) return 4;
    printf("{\"protocol\":1,\"metrics\":[{\"name\":\"Absolute peak\","
           "\"value\":%.10g,\"unit\":\"FS\"}]}", peak);
    return ferror(stdout) ? 5 : 0;
}
```

清单与 exe 放在同一目录。名称必须是本地文件名。协议 1 不带启动参数。该清单最多 64 KiB，executable 必须指向同目录实际文件。

```json
{
  "protocol": 1,
  "id": "example.peak",
  "name": "Absolute peak",
  "zhName": "绝对峰值",
  "version": "1.0",
  "executable": "Peak.exe",
  "parameters": []
}
```

- ID 用英文字母开头，长度 2–64，其他字符可用字母、数字、点、横线和下划线。`auralis.` 前缀留给内置分析器。可注册 32 个外部分析器。
- 每个可调参数由 id、label、min、max、default 组成，可选 zhLabel 和 unit。ID 为 1–47 个字母、数字和下划线，以字母开头，区分大小写。最多 24 个参数，范围为 −10⁹ 至 10⁹，默认值需在声明范围内。
- `auralis_parameter(&s, "windowMs", 100.0)` 通过名称读取 double。以参数名为准，忽略输入顺序。

## 二进制输入

Windows x64 小端序，结构按 8 字节对齐。头文件已处理 Windows 的二进制 I/O。最后一个数据块可能比标称值短。

| 顺序 | 布局 | 含义 |
|---|---|---|
| 1 | 48 字节 AuralisAnalysisHeader | 8 字节 AURANL01，6 个 uint32 依次是版本、头长度、采样率、声道数、块帧数、参数个数，再跟 uint64 预计帧数、double 起始秒数 |
| 2 | 每个参数 56 字节 | 48 字节以零结尾的 ASCII 名称和 8 字节 double |
| 3 | uint32 n，再跟 n × channels 个 float32 | 依时间交错，一帧含所有声道。1–24 声道，每块最多 4,096 帧 |
| 4 | uint32 0 | 输入结束。此后写最终 JSON 并以 0 退出 |

使用实际累计的帧数。expected_frames 只是提示。波形按解码的 PCM 输入，可超过 ±1，保留原始声道顺序。DSD 文件先按用户选择转换到 PCM。时间坐标建议取 `start_seconds + frame / sample_rate`。

## 返回值

```json
{
  "protocol": 1,
  "metrics": [{"name": "RMS", "value": -20.54, "unit": "dBFS"}],
  "axis": "time",
  "label": "RMS / peak",
  "unit": "dBFS",
  "series": [
    {"time": 0.05, "value": -21.2, "second": -8.7},
    {"time": 0.15, "value": -19.9, "second": -7.5}
  ]
}
```

- metrics 最多 128 项，series 最多 8,192 点，至少一组非空。数值必须是有限 JSON 数字。曲线共用一个单位。横坐标严格递增，time 以秒计且非负。频率曲线指定 axis 为 hz，每行写正数 hz。second 可省略。
- 名称与曲线标题最多 96 个字符，单位最多 24 个字符。标签避免控制字符、尖括号。小数点使用英文句点。
- 等待输入结束再向 stdout 写一个对象。stdout 与 stderr 分别限制在 1 MiB。启动超时 5 秒，管道停滞超时 15 秒，输入结束后最多 60 秒完成计算。每个实例限制为单个进程、1,536 MiB 内存。取消时宿主可以直接结束子进程。
- 出错时返回非零退出码。避免写临时数据、修改原音频或弹窗等待用户输入。

## 通过 MCP 调用

桌面中的外部分析器需要在「设置 → AI 控制 · MCP」中授予本次运行的插件权限。独立引擎只允许内置示例。客户端不能安装或替换分析器。参见 [MCP 手册](../docs/MCP.md)。

```python
items = client.call("extension", action="list")["analyzers"]
job = client.run("extension", action="run", id="auralis.dynamics",
                 duration=12, parameters={"windowMs": 50, "gateDb": -55})
rows = list(client.rows(source="extension", table="metrics", ticket=job["ticket"]))
```

## English reference

Use the CMake commands above in this directory. The generated manifest uses the ID **example.dynamics**. Choose **Alt+5 → Plug-ins**, review the executable beside the manifest, register it and analyze a local source. Re-register after rebuilding.

The public header reads a little-endian 48-byte header, up to 24 named double parameters, then interleaved float32 PCM blocks with a uint32 frame count. A zero count ends the stream. Return one UTF-8 JSON object at EOF and exit with code zero. Report up to 128 metrics and 8,192 strictly ordered time or frequency points. The optional second series uses the same axis and unit. Use the actual frame count. Limit each output stream to 1 MiB. This is a regular user process with access to the supplied PCM. Run only trusted analyzers.

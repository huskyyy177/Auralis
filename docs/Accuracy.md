# Auralis 测量精度与适用范围

[交互式精度报告](Accuracy.html) · [English report](Accuracy.html#en) · [1.2.0 新功能的独立测量记录](Validation-1.2.md)

下列为既有数字路径的历史记录，原始数据及测量日期保留不变。1.2.0 新增功能另表记录，未将历史检查计作本次重测。

测量日期为 2026-12-26。Windows x64、MSVC 14.44、Release。下表来自离线数字信号路径，覆盖 97 条标准测试信号与 11 项独立的软件检查。**108 项均满足各自判据**。未参加机构认证，未覆盖测试集中全部文件。结果不能外推成每一种输入格式、声卡或外部电路的误差上界。

在软件里打开「帮助 → 精度验证」，按文件名或指标筛选。选中任一行，可查看条件或复制 JSON。原始记录保留了当时开发构建的版本字符串 1.0.0。ITU 与软件基准记录生成后，最大瞬时响度的扫描步长又作了细化。EBU 记录采用细化后的实现。ITU 的判据只涉及综合响度。这里只汇总已做的独立测量，不把它们表述成最终安装包逐项重跑。

| 原始数据 | 通过 | 依据 |
| --- | ---: | --- |
| [itu.json](accuracy/itu.json) | 37 / 37 | ITU-R BS.2217-2 中的 02–30、41–48 |
| [ebu.json](accuracy/ebu.json) | 60 / 60 | EBU Loudness Test Set v05，Tech 3341 与 3342 的下列计量信号 |
| [bench.json](accuracy/bench.json) | 11 / 11 | 4 个正弦、1 个谐波、3 个重采样、Null、ABX、动态阶梯 |
| [工程与验证记录](Engineering.md) | 单独记录 | 整数直通、整数延迟、FFT、实时管线等来自前期测试，不计入 108 项 |

## 1. 参考资料与取样范围

- [ITU-R BS.2217-2 报告](https://www.itu.int/pub/R-REP-BS.2217-2-2016) 与 [ITU 原始测试文件目录](https://www.itu.int/oth/R1102000001/en)。使用 48 kHz、16 bit PCM，覆盖 1、2、6、8、10、12、24 声道。未使用第 31–40 号节目素材。
- [EBU Loudness Test Set](https://tech.ebu.ch/publications/ebu_loudness_test_set) v05，2016-03-30。[测试集镜像](https://github.com/maxwalley/EBULoudnessTestSetV5/releases/tag/EBU_Loudness_Test_Set_v5) 中仅取下表所列的计量信号。未分发音频。编号与判据可对照 [libebur128 v1.2.6 的参考测试](https://github.com/jiixyj/libebur128/blob/v1.2.6/test/tests.c)。
- [测试源码](../tests/Accuracy.cpp) 通过与应用相同的 Reader、Loudness、分析、对比和测量函数直接读文件或合成信号，全程无声卡回放。结果中的 delta 或 errorLU 等于实测减目标。JSON 还记录了部分附带读数，判据只针对对应的测量项。

## 2. 响度与真峰值

| 测量 | 编号 | 条数 | 接受范围 | 实测偏差 |
| --- | --- | ---: | --- | --- |
| ITU 综合响度 | 02–30、41–48 | 37 | 有限数值 ±0.1 LU，纯 LFE 无有效响度 | 有限值最大绝对误差 0.048445 LU，2 条纯 LFE 均无有效响度 |
| EBU 综合响度 | 3341 #1–6，#6 含两种布局 | 7 | ±0.1 LU | 最大绝对误差 0.046445 LU |
| EBU 最大短时响度 S | 3341 #10 | 20 | ±0.1 LU | 最大绝对误差 0.066260 LU |
| EBU 最大瞬时响度 M | 3341 #13 | 20 | ±0.1 LU | 最大绝对误差 0.006402 LU |
| EBU True Peak | 3341 #15–23 | 9 | −0.4 至 +0.2 dB | −0.181438 至 +0.014896 dB |
| EBU LRA | 3342 #1–4 | 4 | ±1 LU | 最大绝对误差 0.004936 LU |

ITU 中误差最大的有限读数出现在绝对门限附近，目标 −69.5 LUFS，实测 −69.45155548 LUFS。第 11 和 24 项为纯 LFE，原始数据用 −180 表示没有有限的读数，界面显示 −∞。二者不参加数值误差统计。

保留声道布局，LFE 不计入 K 加权综合响度。离线综合响度和 LRA 使用 libebur128 的完整统计，实时模式使用定长直方图。每 100 ms 更新一次 M、S 和 PSR 历史。采样率能被 100 整除时，离线最大 M 还按 10 ms 步长扫描 400 ms 滑动窗。聚合 True Peak 读数在响度取值结束后送入 32 帧零样本，收集插值滤波器尾部，不把补零计入节目时长或响度。实时采样、显示舍入以及段落的边界条件可能使读数有微小差异。

## 3. 正弦幅值与 THD+N

已知基频，左声道，单精度样本输入，双精度最小二乘拟合正余弦与直流项。峰值幅度以满刻度为 0 dBFS。非加权矩形窗，带宽从直流以上到奈奎斯特频率，不包含直流。THD+N 表示去掉直流和拟合基波后的残差 RMS 相对基波 RMS 的分贝值。与频率未知、有频漂、经过带限或 A 加权的测量应分开解读。

| 采样率 | 频率 | 初相 | 时长 | 目标 dBFS | 幅值偏差 dB | 理想输入 THD+N dB |
| ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| 48 kHz | 1 000 Hz | 0° | 1 s | −1 | −1.1921 × 10⁻⁷ | −156.6573 |
| 44.1 kHz | 613.125 Hz | 31.2° | 0.85 s | −22.5 | 0 | −150.8663 |
| 96 kHz | 12 345.67 Hz | −47° | 0.5 s | −48.03 | +1.2207 × 10⁻⁶ | −152.1572 |
| 48 kHz | 83.25 Hz | 127° | 2 s | −83.5 | 0 | −151.2245 |

4 项幅值误差限均为 ±0.01 dB。上表的理想信号残差只描述该软件路径与给定激励的数值底限。独立谐波检查使用 48 kHz、1 秒，1 kHz 基波峰值 0.5，2 kHz 谐波峰值 0.00005，直流偏移 0.001。理论 H2 为 −80 dBc，实测 THD 与 THD+N 均为 −79.9998398 dB，误差约 0.0001602 dB。

## 4. 重采样滤波器

双声道分别在相邻奇偶位置放置单位脉冲。按实际文件读取路径从 96 kHz 转为 48 kHz。交织两相响应，在 96 kHz 对应的时间尺度做 65 536 点双精度 FFT，直流归一化，网格间距 1.46484375 Hz。通带纹波为 20–20 000 Hz 网格上幅频最大值减最小值，最小阻带衰减取 26–48 kHz 最强泄漏的相反数。20–26 kHz 过渡带不计。判据为直流增益与 1 的差小于 0.001，纹波小于 0.02 dB，衰减大于 65 dB。

| 路径 | cutoff | 纹波 dB | 最小阻带衰减 dB |
| --- | ---: | ---: | ---: |
| SWR 64 | 0.970 | 0.0002936535 | 92.9668 |
| SoXR 24 | 0.955 | 2.2541 × 10⁻⁷ | 148.1519 |
| SoXR 33 | 0.955 | 1.3759 × 10⁻⁷ | 151.0499 |

该数值包含浮点读回限制。其他变换比、截止频率、内部精度和输出量化可能得到不同结果。

## 5. 整数、频谱与对比

| 项目 | 检查方式 | 结果 |
| --- | --- | --- |
| 整数直通 | 前期 16 / 24 / 32 bit PCM 构造数据，逐样本对照，涵盖 91 347 帧和采样率改变时回退 | 直通数字样本一致，未做实际 DAC 回读 |
| 延迟对齐 | 前期 48 kHz，人工延迟 5 ms | 找到 240 帧，误差 0 帧 |
| FFT | 前期 512 点、4 种声道模式含短帧补零，逐频点对照直接双精度 DFT | 最大线性幅值误差 4.52 × 10⁻⁸ |
| Null Test | 同一组 44.1 kHz 双声道白噪声，55 125 帧，不对齐、不匹配增益 | 线性残差峰值与 RMS 均精确为 0 |
| ABX 分支 | 与试听共用选取函数，固定测试种子 638221，4 096 次 | A 2 095 次，B 2 001 次，相邻分支变化 2 019 次。A 次数与变化次数距 2 048 均小于 128 |
| ABX 统计 | 固定 16 试次答对 13 次，原假设下成功率 0.5，单侧二项上尾 | 理论 697 / 65 536 = 0.0106353759765625，绝对误差小于 10⁻¹² |

ABX 的抽样检查可发现明显的固定分支、偏斜或交替错误，不能证明随机序列在所有条件下都独立。试听前应固定试次数。按中途出现的 p 值停止试验会改变统计解释。

## 6. 动态指标与计量口径

| 指标 | 导出字段 | 定义 |
| --- | --- | --- |
| RMS Percentile Range | rmsPercentileRange | 每 100 ms 对选定声道的样本平方取总平均、开根再转 dBFS。仅保留块 RMS 高于静音阈值的块，P95 减 P10，单位 dB。含末尾非空短块，最多 500 000 个有效块。分位索引取 round((N−1) × p) |
| LRA | lra | EBU Tech 3342 的门控短时响度分布范围，单位 LU |
| Crest Factor | crest | 选定范围的最大绝对采样峰值与全范围 RMS 的分贝差 |
| PLR | plr | 同一范围真峰值 dBTP 减综合响度 LUFS-I |
| PSR | psr | 3 秒滚动窗口内真峰值 dBTP 减同窗短时响度 LUFS-S。每 100 ms 取值，摘要显示最低有效值，同时保留最大值、最低值窗口终点及有效窗数 |
| DR Meter | drMeter | Auralis 3 s v1 算法，逐声道计算后平均，单位 dB |

**DR Meter · Auralis 3 s v1** 将范围按 3 秒分为不重叠的完整块，舍弃不满 3 秒的尾段。对每个声道和每块，记正弦校准能量为 E = 2 × Σx² / N，峰值为 P = max(|x|)。设完整块数为 B，取能量最高的 ceil(B/5) 块，令 R = sqrt(mean(E))。P₂ 取所有块峰值中的第二大值，并列按独立块计。声道结果为 20 log₁₀(P₂ / R)。至少需要两个有信号的完整块，P₂ 与 R 必须都大于 10⁻⁹。取有效声道分贝读数的算术平均，不取整。该名称表明分块统计法，未声明与 TT DR Meter 或任何商业计量器等价。

**阶梯对照** 使用 48 kHz 双声道 30 秒，10 块峰值依次为 0.05 至 0.50，步进 0.05。右声道为左声道的一半。各 100 ms 内，1 kHz 正弦占前 25 ms，其余置零。RMS 百分位跨度理论值 13.97940009 dB，实测 13.97940063 dB。DR Meter 理论值 5.53896431 dB，实测 5.53896411 dB。两项绝对误差均小于 10⁻⁵ dB。得到 271 个 PSR 窗，最低 8.05616 dB。PLR 为 11.76596 dB。PLR 检查算术一致性，PSR 检查窗口数和合理范围，均未作独立机构认证。

缓存升级时旧版 dr 字段只迁移到 rmsPercentileRange。缺少足够输入时读数显示为横线，不能把缺失值解释成 0 dB。分析一段歌曲时，区间长度、声道模式和静音阈值都可能影响比较结果。


## 7. DSD 软件路径的补充测量

这一节使用[单独的源代码](../tests/DsdChecks.cpp)与自行构造的数据。它独立于上面的 108 项，不计为 ITU 或 EBU 测试。未向普通声卡播放 DoP 载波。

合成双声道反相信号，时长 200 ms，1 kHz，峰值 0.25，经一位调制写入 DSF。解码后去掉头尾各 40 ms，以左声道的 20 log₁₀(√(2 × mean(x²))) 作为等效正弦幅值。理论目标为 −12.04119983 dBFS 加所选增益，判据为绝对误差小于 0.01 dB。耗时覆盖打开、解码和统计这一小段数据，只用于说明开发机上的一次执行情况。

| 一位输入 | PCM 路径 kHz | 低通 kHz | 增益 dB | 输出帧数 | 实测 dBFS | 误差 dB | 耗时 ms |
| --- | --- | ---: | ---: | ---: | ---: | ---: | ---: |
| DSD64 | 88.2 | 30 | 0 | 17 640 | −12.0416565 | −0.000457 | 1.68 |
| DSD128 | 352.8 | 70 | 0 | 70 560 | −12.0404205 | +0.000779 | 3.99 |
| DSD256 | 176.4 | 30 | +6 | 35 280 | −6.0412736 | −0.000074 | 4.01 |
| DSD512 | 176.4 → 48 | 30 | 0 | 9 600 | −12.0412798 | −0.000080 | 9.89 |

四组 DSF 解交织、位序与块尾填充均与期望字节一致。跳至 75 ms 后，连续读取的 111 帧与顺序解码对应位置的最大样本差为 0。更改转换参数将使相应的播放响度匹配信息失效。

| 其他路径 | 检查范围和观察结果 |
| --- | --- |
| DoP | 比较预期 24 位整数载荷，0x05 / 0xFA 标记跨写入连续，静音载荷 0x69，输出设备选择限制符合预期 |
| Native DSD | ASIO 模拟缓冲覆盖 LSB1 / MSB1、环绕、静音和欠载，符合期望字节 |
| DSDIFF 与 DST | DFF 大端位序与定位通过。构造的单段压缩 DST 帧每声道含 4 704 个字节，逐字节比较 0 处不符 |
| SACD ISO | 合成镜像含两条立体声轨和一条多声道轨，检查分区、时间码、跨扇区拼帧与单轨 M3U8 引用 |

这些检查覆盖文件解析、软件转换和模拟输出缓冲。尚未验证实体 SACD 专辑的兼容范围、真实 ASIO 驱动的 DSD 协商或专用 DAC 的输出。单频幅值也不能给出 DSD 滤波器的全带响应。

## English summary

The 108 recorded digital checks met their individual criteria. The set comprises 37 ITU integrated loudness cases, 60 EBU signals including 9 True Peak and 4 LRA cases, and 11 independent software checks. These are selected development measurements. They do not establish certification or bounds for every device. The original JSON retains the build identifier at the time of measurement. The EBU set used a refined maximum momentary loudness scan.

The maximum absolute integrated loudness error for finite targets was 0.048445 LU. True Peak errors ranged from −0.181438 to +0.014896 dB. The largest sine fit amplitude error was 1.2207 × 10⁻⁶ dB under the stated conditions. Identical digital inputs nulled to zero. Section 7 covers separate synthetic DSD checks, with no physical DAC loopback. For per-case values open Help → Accuracy results or follow the three JSON links above.

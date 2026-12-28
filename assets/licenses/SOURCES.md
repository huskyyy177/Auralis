# Auralis 1.2.0 · Third-party components / 第三方组件

本页记录本地 Windows x64 构建直接使用的组件及来源。随附文本保留各项目的版权与许可声明。应用包含 GPL 类依赖，公开分发前需确定整个应用的许可、对应源代码、再链接材料及各上游项目的分发要求。当前目录用于本机运行和开发，未附商业授权、代码签名或面向公众分发的合规结论。

This inventory describes the local Windows x64 build. Upstream copyrights remain with their owners. FFTW and the selected ASIO terms impose copyleft obligations. Before redistribution, review the combined work, corresponding source, relinking and notices, including the transitively linked parts of FFmpeg and Qt. No commercial licenses or redistribution clearance are supplied here.

## Desktop libraries

| Component | Integration and license | Upstream |
|---|---|---|
| Qt 6.8.3 | Shared Qt Core, Gui, Quick, QML, Quick Controls, Dialogs, SQL, SVG, Network and Concurrent. Qt Shader Tools produces the embedded shader packages at build time. Qt private GUI headers provide QRhi access. See LGPL-3.0-only.txt and GPL-3.0-only.txt. | [Qt 6.8.3 source](https://download.qt.io/archive/qt/6.8/6.8.3/single/) · [Qt attribution](https://doc.qt.io/qt-6.8/licenses-used-in-qt.html) |
| SQLite / FTS5 | Qt SQLite driver, public-domain SQLite core | [SQLite](https://sqlite.org/copyright.html) |
| Lucide | Embedded SVG icons. ISC, portions derived from Feather under MIT. See Lucide.txt and Feather.txt. | [Lucide](https://github.com/lucide-icons/lucide) · [Feather](https://github.com/feathericons/feather) |
| Microsoft Visual C++ 2022 | App-local MSVC 14.44 runtime libraries, subject to Microsoft's terms. Windows SDK and Direct3D are platform dependencies. | [Microsoft runtime redistribution](https://learn.microsoft.com/cpp/windows/redistributing-visual-cpp-files) |

## Audio, metadata and effects

| Component | Integration and license | Upstream |
|---|---|---|
| FFmpeg 8.1.4 series | Shared Windows x64 build dated 2026-12-25. The library reports LGPL version 3 or later. Uses avformat-62, avcodec-62, avutil-60, swresample-6 and delay-loaded swscale-9 for WebP artwork. See FFmpeg.txt. | [FFmpeg](https://ffmpeg.org/) · [Windows builds](https://github.com/BtbN/FFmpeg-Builds) · [Legal](https://ffmpeg.org/legal.html) |
| libsoxr | Used by FFmpeg through the SoXR engine in libswresample. LGPL 2.1 or later. See SoXR.txt. | [SoX resampler](https://sourceforge.net/projects/soxr/) |
| LAME, Opus, Vorbis and Ogg | Encoders and containers in the FFmpeg build. See LAME.txt, Opus.txt, Vorbis.txt and Ogg.txt. | [LAME](https://lame.sourceforge.io/) · [Xiph](https://xiph.org/) |
| GstPEAQ 0.6.1 | Martin Holters et al., GNU Library GPL v2 or later. AuralisPeaq.dll is a separately replaceable shared library. Includes the upstream models, a private C adapter and the stereo streaming port. Complete library source, notices, build instructions and COPYING are under third_party/gstpeaq in the main package. Research estimate without a BS.1387 conformance claim. | [GstPEAQ](https://github.com/HSU-ANT/gstpeaq) |
| FFTW 3 | Both DLLs report 3.3.10 with SSE2, AVX and AVX2 code. Single and double precision. GPL or separate commercial license. See fftw3.txt and FFTW-header.txt. | [FFTW](https://www.fftw.org/) · [Licensing](https://www.fftw.org/faq/section1.html) |
| libebur128 1.2.6 | Compiled from source. MIT. See libebur128.txt and queue.txt. | [libebur128](https://github.com/jiixyj/libebur128) |
| TagLib 2.1.1, utfcpp | Shared TagLib built from included source. LGPL or MPL. utfcpp under Boost Software License. See TagLib.txt and utfcpp.txt. | [TagLib](https://github.com/taglib/taglib) · [utfcpp](https://github.com/nemtrif/utfcpp) |
| SoundTouch 2.3.3 | Shared library built from included source. See SoundTouch.txt. | [SoundTouch](https://www.surina.net/soundtouch/) |
| Steinberg ASIO SDK interfaces 2.3 | Headers compiled into the workstation under the GPL v3 option. See ASIO.txt and GPL-3.0-only.txt. | [Steinberg](https://www.steinberg.net/asiosdk) |
| DST decoder | The single-segment decoder in src/Dst.cpp adapts Peter Ross's 2014 FFmpeg decoder for bounded input and raw DSD output. LGPL 2.1 or later. See FFmpeg.txt. | [FFmpeg dstdec.c](https://github.com/FFmpeg/FFmpeg/blob/master/libavcodec/dstdec.c) |
| CLAP 1.2.6 | MIT audio plug-in API headers, used by AuralisVst.exe. See CLAP.txt. | [Free Audio CLAP](https://github.com/free-audio/clap) |
| Steinberg VST 3 interfaces | MIT interface headers for the separate effect host. See VST3.txt. No third-party effect or driver is included. | [VST 3 pluginterfaces](https://github.com/steinbergmedia/vst3_pluginterfaces) |

ASIO and VST are trademarks of Steinberg Media Technologies GmbH. Auralis is independent of Steinberg.

## Math, cache and logging

| Component | Integration and license | Upstream |
|---|---|---|
| Eigen 3.4.0 | Header-only, EIGEN_MPL2_ONLY. See Eigen.txt. | [Eigen](https://gitlab.com/libeigen/eigen) |
| Highway 1.4.0 | Shared runtime and per-target kernels. See highway.txt. | [Highway](https://github.com/google/highway) |
| Zstandard 1.5.7 | Shared runtime. See zstd.txt. | [Zstandard](https://github.com/facebook/zstd) |
| spdlog 1.17.0 and fmt 12.2.1 | Shared runtimes. See spdlog.txt and fmt.txt. | [spdlog](https://github.com/gabime/spdlog) · [fmt](https://github.com/fmtlib/fmt) |

The FFmpeg build uses shared libraries with version 3 features, libsoxr, libmp3lame, libopus, libvorbis, libwebp and Schannel. Its full configuration is available through avcodec_configuration(). This application does not invoke the FFmpeg command-line programs. The presence of a codec or library in that upstream build does not imply a corresponding application feature.

## Local inference runtimes

The full edition includes the following inference components. Auralis Lite excludes inference, all bundled model weights, MCP and GstPEAQ. The [Lite guide](https://github.com/huskyyy177/Auralis/blob/v1.2.0/docs/Lite.md) documents its audio-only FFmpeg build, separate WebP decoder and component sources.

| Component | Integration and notices | Upstream |
| --- | --- | --- |
| ONNX Runtime GPU 1.32.0 for CUDA 13 | Optional Windows x64 onnxruntime-win-x64-gpu_cuda13-1.32.0 provider binaries. MIT. Only the GPU worker loads the CUDA variant. Includes cuda/ort-LICENSE.txt and cuda/ort-ThirdPartyNotices.txt. | [Microsoft v1.32.0](https://github.com/microsoft/onnxruntime/releases/tag/v1.32.0) |
| NVIDIA CUDA Toolkit 13.4 | Optional application runtime components include CUDA Runtime, cuBLAS and cuBLASLt, cuFFT, cuRAND, NVRTC and builtins, nvJitLink. NVIDIA terms apply. See cuda/CUDA-EULA.txt and cuda/CUDA-LICENSE.txt. NVIDIA drivers are installed separately. | [NVIDIA CUDA](https://developer.nvidia.com/cuda-toolkit) · [License terms](https://docs.nvidia.com/cuda/eula/) |
| NVIDIA cuDNN 9.29.0.40 | Optional Windows x64 runtime DLLs from nvidia-cudnn-cu13. NVIDIA software license. See cuda/nvidia-cudnn-cu13-LICENSE.txt. | [Package source](https://pypi.org/project/nvidia-cudnn-cu13/9.29.0.40/) |
| Microsoft.ML.OnnxRuntime.DirectML 1.24.4 | Native x64 ONNX Runtime, loaded on demand. MIT. See microsoft.ml.onnxruntime.directml-LICENSE and the matching ThirdPartyNotices.txt. | [ONNX Runtime](https://github.com/microsoft/onnxruntime) · [NuGet](https://www.nuget.org/packages/Microsoft.ML.OnnxRuntime.DirectML/1.24.4) |
| Microsoft.AI.DirectML 1.15.4 | Native x64 DirectML.dll. Refer to microsoft.ai.directml-LICENSE.txt, microsoft.ai.directml-LICENSE-CODE.txt and microsoft.ai.directml-ThirdPartyNotices.txt for their respective terms. | [DirectML](https://github.com/microsoft/DirectML) · [NuGet](https://www.nuget.org/packages/Microsoft.AI.DirectML/1.15.4) |

## Model files and adaptations

**HTDemucs 与 MERT 权重仅限非商业用途。** 本目录记录模型文件、转换来源及改动。第三方模型发布者的声明、模型框架的开源许可和预训练权重的使用条件可能各不相同。商业使用或再次分发前应向原权利人确认具体权利。

**HTDemucs and MERT weights are restricted to noncommercial use.** See [CC BY-NC 4.0](https://creativecommons.org/licenses/by-nc/4.0/) and CC-BY-NC-4.0.txt. The following inventory distinguishes software, model weights and third-party conversions. Repository metadata alone cannot resolve all underlying rights. Check original weight terms, training assets and content permissions before redistribution or commercial use.

| Model | Files, attribution and changes | Sources |
| --- | --- | --- |
| Northlight multilingual CLAP | Pankaj Garg, 2026. Apache 2.0, see Northlight-CLAP.txt. Quantized audio and text encoders renamed clap-audio.onnx and clap-text.onnx, plus tokenizer.json. Native preprocessing and byte-level BPE in Auralis. The neural model is independent of the CLAP effect interface. | [northlight-ai/clap-htsat-multilingual-onnx](https://huggingface.co/northlight-ai/clap-htsat-multilingual-onnx) |
| HTDemucs v4 | Meta / Facebook Research, ONNX conversion by MrCitron. CC BY-NC 4.0 per the ONNX distribution. The original htdemucs.onnx was adapted to htdemucs-core.onnx. Auralis moves STFT and inverse STFT out of the graph and retains both decoders and the learned weights. See tools/prepare-demucs.py. | [Demucs](https://github.com/facebookresearch/demucs) · [MrCitron/demucs-v4-onnx](https://huggingface.co/MrCitron/demucs-v4-onnx) |
| BS-RoFormer ep317 | viperx checkpoint, model architecture by Phil Wang (MIT, BS-RoFormer.txt), ZFTurbo tooling, xycld ONNX export. Source file bs_roformer_ep317_sdr12.9755_quantized_uint8.onnx. Auralis partitions time attention into 16 independent band groups. The variable-context bs-roformer.onnx and mixed-precision bs-roformer.fp16.onnx support 201, 401 and 801 frames. The FP16 variant expands the distributed quantized weights, with FP32 retained for sensitive operations. It cannot restore information lost to quantization. See tools/prepare-roformer.py and tools/roformer-runtime.py. The ONNX repository lists MIT. Confirm separate checkpoint terms before commercial use. | [xycld/BS-RoFormer-ONNX](https://huggingface.co/xycld/BS-RoFormer-ONNX) · [lucidrains](https://github.com/lucidrains/BS-RoFormer) · [ZFTurbo](https://github.com/ZFTurbo/Music-Source-Separation-Training) |
| Basic Pitch | Spotify AB, 2022. Apache 2.0, Basic-Pitch.txt. Original basic_pitch/saved_models/icassp_2022/nmp.onnx renamed basic-pitch.onnx. Event extraction and peak refinement in C++. | [Spotify Basic Pitch](https://github.com/spotify/basic-pitch) |
| RMVPE | Dream-High / RMVPE, RVC pretrained weights and the Scicom-intl export lineage. Split ONNX files rmvpe_cnn.onnx and rmvpe_gru.onnx from kickvn. See RMVPE.txt for Apache 2.0 and RMVPE-ONNX.txt for the MIT notice. | [RMVPE](https://github.com/Dream-High/RMVPE) · [RVC](https://github.com/RVC-Project/Retrieval-based-Voice-Conversion-WebUI) · [kickvn/rmvpe-onnx](https://huggingface.co/kickvn/rmvpe-onnx) |
| Whisper base multilingual | OpenAI, 2022, MIT (Whisper.txt). ONNX Community conversion lists Apache 2.0. Encoder and merged decoder from onnx/encoder_model_quantized.onnx and onnx/decoder_model_merged_quantized.onnx, plus tokenizer.json and generation_config.json. Renamed whisper-encoder.onnx, whisper-decoder.onnx, whisper-tokenizer.json and whisper-config.json. | [OpenAI Whisper](https://github.com/openai/whisper) · [onnx-community/whisper-base](https://huggingface.co/onnx-community/whisper-base) |
| MERT v1 95M | M-A-P / MERT authors, CC BY-NC 4.0. ONNX conversion from debjan/foo-sonic-mert-v1-95m. The exported mert_v1_95m.onnx is named mert.onnx in this application. Auralis pools and normalizes layer groups for similarity retrieval. | [MERT-v1-95M](https://huggingface.co/m-a-p/MERT-v1-95M) · [ONNX distribution](https://huggingface.co/debjan/foo-sonic-mert-v1-95m) |

The models directory contains inference artifacts only. The runtime does not need Python, does not fetch additional weights and does not send the library or its features to a hosted inference service. Conversion scripts in tools are provided for the two locally adapted graphs.

# AuralisPeaq · Windows streaming port

The numerical models are derived from [GstPEAQ](https://github.com/HSU-ANT/gstpeaq), upstream version 0.6.1, by Martin Holters and the other contributors identified in the original notices. The snapshot was adapted for Auralis on 2026-12-28. The upstream [README](README) discusses accuracy and the original GStreamer interfaces.

## License and scope

The library and the Auralis-specific port in this directory are distributed under the **GNU Library General Public License, version 2 or any later version**, with no warranty. See [COPYING](COPYING) and the original source notices. This directory contains the complete buildable source for the separately linked AuralisPeaq.dll, including its interface, adaptations, reference program and build file. Users may modify and rebuild the library and replace the DLL with an ABI-compatible version. Auralis places no restriction on reverse engineering for debugging such changes.

The original numerical code implements the Basic and Advanced variants of Recommendation ITU-R BS.1387-1. Upstream explicitly reports that results do **not** meet every conformance tolerance. This port makes no additional conformance or certification claim. ODG is an objective difference grade estimated by the model. It does not represent a measured opinion score. Review the reference, level, synchronization and valid model output variables before interpreting a value.

## Changes

- The GStreamer element, plug-in registration, pad negotiation, media adapters, logging machinery and command-line application are excluded. The code only receives samples supplied by the calling application.
- `stream.c` adapts the stereo analysis and MOV accumulation from upstream `gstpeaq.c`. The opaque C interface in [auralis_peaq.h](auralis_peaq.h) accepts two separate interleaved stereo float buffers at 48,000 Hz. It keeps bounded FFT and filter-bank buffers, supports an explicit playback calibration, finishes a partial block by zero-padding, and returns the raw MOVs, DI and ODG. Access to shared numerical state is serialized by a Windows SRW lock. Each stream has one owner.
- `port.h` and `port.c` supply the small subset of the GLib object, property, allocation and real FFT conventions used by these numerical classes, including unnormalized double precision transforms. This is a private adapter for six specific classes. No GLib or GStreamer DLL is required.
- The ear models, level adapter, modulation patterns, MOV implementation, accumulators and neural networks use the upstream algorithms with portability changes for the adapter and the Microsoft C11 compiler. Original copyright and license notices are retained. The standalone `reference.c` target adapts upstream numerical examples for this build.
- The host outside this directory handles file decoding, reference ordering, time alignment, level matching, conversion of both pairs to a common 48 kHz grid and presentation. It withholds grades for unusable input, insufficient duration, invalid MOVs or numerical failures. It does not clip the neural output to its nominal anchors.

## Rebuild or replace

From a Visual Studio 2022 x64 developer prompt in this directory, with CMake 3.20 or newer, run

```powershell
cmake -S . -B build -G "Visual Studio 17 2022" -A x64
cmake --build build --config Release --target AuralisPeaq
```

Exit Auralis and any independent MCP sessions before replacing `AuralisPeaq.dll` next to `Auralis.exe` with `build/Release/AuralisPeaq.dll`. Preserve the four exported function names and the layout in the header. Each stream uses create, one or more add calls, a single finish, then destroy. Finish returns zero for invalid model output. Unavailable MOVs must not be interpreted as zero. The optional target `PeaqReference` builds the numerical reference example.

The Auralis test notes in [Validation-1.2.md](../../docs/Validation-1.2.md) document the numerical and end-to-end checks for this release. These checks cover selected conditions only.

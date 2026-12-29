"""Assemble the model-free edition from its own Qt and audio staging trees."""
from pathlib import Path
import re
import shutil
import sys

ROOT = Path(__file__).resolve().parents[1]
APP = ROOT / "AuralisLite"
BUILD = ROOT / ".build/lite"
STAGE = BUILD / "qt-runtime"
CODECS = ROOT / ".build/lite-codecs/runtime"
STYLES = ("fluentwinui3", "fusion", "imagine", "material", "universal", "windows", "nativestyle")
MODEL_NOTICES = ("basic-pitch", "bs-roformer", "cc-by-nc", "microsoft.ai.", "microsoft.ml.",
                 "northlight-", "rmvpe", "whisper")


def copy_file(source, name):
    out = APP / name
    out.parent.mkdir(parents=True, exist_ok=True)
    shutil.copy2(source, out)


def write(name, text):
    out = APP / name
    out.parent.mkdir(parents=True, exist_ok=True)
    out.write_text(text, encoding="utf-8", newline="\n")


def include_runtime(relative):
    name = relative.name.casefold()
    if name.endswith((".qmltypes", ".pdb", ".lib", ".exp")):
        return False
    if name.startswith("qt6quickcontrols2") and name.removeprefix("qt6quickcontrols2").startswith(STYLES):
        return False
    if relative.as_posix().startswith("qml/QtQuick/Controls/"):
        return relative.parts[3].casefold() not in STYLES
    return not relative.as_posix().startswith(("qml/QtQuick/NativeStyle/", "qml/QtQuick/tooling/"))


def deploy_docs():
    for lang in ("zh", "en"):
        name = f"docs/Guide.{lang}.md"
        copy_file(BUILD / "lite-ui" / name, name)
    copy_file(ROOT / "docs/Accuracy.html", "docs/Accuracy.html")
    copy_file(ROOT / "docs/Validation-1.3.md", "docs/Validation-1.3.md")
    for record in (ROOT / "docs/accuracy").glob("*.json"):
        copy_file(record, Path("docs/accuracy") / record.name)
    for name in ("Accuracy.cpp", "DsdChecks.cpp"):
        copy_file(ROOT / "tests" / name, "tests/" + name)
    remote = "https://github.com/huskyyy177/Auralis/blob/main/docs/"
    accuracy = (ROOT / "docs/Accuracy.md").read_text(encoding="utf-8")
    for file in ("Engineering.md", "Validation-1.2.md"):
        accuracy = accuracy.replace(f"]({file})", f"]({remote}{file})")
    write("docs/Accuracy.md", accuracy)
    copy_file(ROOT / "tools/lite-readme.md.in", "README.md")
    for name in ("auralis_analysis.h", "CMakeLists.txt", "example/Dynamics.cpp", "example/analyzer.json"):
        copy_file(ROOT / "sdk" / name, "sdk/" + name)
    sdk = (ROOT / "sdk/README.md").read_text(encoding="utf-8")
    sdk = sdk.replace("显示、导出和 MCP 查询", "显示和导出")
    sdk = re.sub(r"(?ms)^## 通过 MCP 调用\n.*?(?=^## English reference)", "", sdk)
    write("sdk/README.md", sdk)


def notices():
    for file in (ROOT / "assets/licenses").iterdir():
        if file.is_file() and file.name != "SOURCES.md" and not file.name.casefold().startswith(MODEL_NOTICES):
            copy_file(file, "licenses/" + file.name)
    base = CODECS / "notices"
    for file in base.rglob("*"):
        if file.is_file():
            copy_file(file, Path("licenses/audio") / file.relative_to(base))
    pffft = (CODECS.parent / "soxr-0.1.3-Source/src/pffft.c").read_text(encoding="utf-8")
    start = pffft.index("Copyright (c) 2013")
    end = pffft.index("PFFFT : a Pretty Fast FFT.", start)
    write("licenses/audio/libsoxr/PFFFT.txt", pffft[start:end].rstrip() + "\n")
    text = (ROOT / "assets/licenses/SOURCES.md").read_text(encoding="utf-8").split("## Local inference runtimes")[0]
    text = text.replace("# Auralis ", "# Auralis Lite ", 1)
    text = text.replace("libvorbis, libwebp and Schannel.", "libvorbis and Schannel. "
                        "WebP artwork uses a standalone libwebp decoder. "
                        "SoXR includes PFFFT. See audio/libsoxr/PFFFT.txt.")
    text = re.sub(r"(?m)^\| GstPEAQ .*\n", "", text)
    text = re.sub(r"(?m)^\| FFmpeg .*\n",
        "| FFmpeg 8.1.4 | Audio build for Windows x64, LGPL 3 or later. Uses avformat-62, avcodec-62, "
        "avutil-60 and swresample-6. See audio/FFmpeg-LGPL-3.txt. | "
        "[Source](https://ffmpeg.org/releases/ffmpeg-8.1.4.tar.xz) · "
        "[Build options](https://github.com/huskyyy177/Auralis/blob/main/tools/lite-codecs.sh) |\n"
        "| libwebp 1.6.0 | WebP cover art decoder, BSD. See audio/libwebp/COPYING. | "
        "[Source](https://chromium.googlesource.com/webm/libwebp/) |\n"
        "| zlib & winpthreads | Audio runtime dependencies. See audio/zlib/LICENSE and winpthreads.txt. | "
        "[zlib](https://zlib.net/) · [mingw-w64](https://www.mingw-w64.org/) |\n", text)
    text += "\nAudio library build instructions and upstream package versions are in the " \
            "[Lite build guide](https://github.com/huskyyy177/Auralis/blob/main/docs/Lite.md).\n"
    write("licenses/SOURCES.md", text)


def main():
    if not (APP / "AuralisLite.exe").is_file() or not (STAGE / "Qt6Quick.dll").is_file():
        raise FileNotFoundError("Run tools/build.ps1 -Lite -Deploy first")
    for source in STAGE.rglob("*"):
        if source.is_file() and include_runtime(source.relative_to(STAGE)):
            copy_file(source, source.relative_to(STAGE))
    for file in Path(sys.argv[1]).glob("*.dll"):
        if not file.name.casefold().startswith("vccorlib"):
            copy_file(file, file.name)
    write("qt.conf", "[Paths]\nPrefix=.\nPlugins=.\nQmlImports=qml\n")
    deploy_docs()
    notices()
    for name in (
        "AuralisVst.exe", "analyzers/dynamics/AuralisDynamics.exe", "analyzers/dynamics/analyzer.json",
        "msvcp140_atomic_wait.dll", "platforms/qwindows.dll", "sqldrivers/qsqlite.dll",
        "qt.conf", "qml/QtQuick/Controls/Basic/qmldir", "qml/QtQuick/Dialogs/qmldir",
        "Qt6QuickControls2Basic.dll", "qml/QtCore/qmldir", "Qt6Qml.dll", "tls/qschannelbackend.dll",
        "avformat-62.dll", "avcodec-62.dll", "avutil-60.dll", "swresample-6.dll", "libwebpdecoder-3.dll",
        "licenses/audio/libwebp/COPYING", "licenses/audio/FFmpeg-LGPL-3.txt", "licenses/winpthreads.txt",
        "docs/Accuracy.html", "docs/Validation-1.3.md", "docs/Guide.zh.md", "docs/Guide.en.md", "sdk/auralis_analysis.h"
    ):
        if not (APP / name).is_file():
            raise FileNotFoundError(f"Missing Lite runtime component {name}")


if __name__ == "__main__":
    main()

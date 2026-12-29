"""Package the deployed x64 tree, or use --lite for the independent Lite ZIP.

Run once after build.ps1 -Deploy. Requires Python 3.10+ and no extra packages.
The full edition and CUDA add-on extract under Auralis/. Lite uses AuralisLite/.
"""
import argparse
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path
import re
import stat
from zipfile import ZipFile, ZIP_DEFLATED

ROOT = Path(__file__).resolve().parents[1]
APP = ROOT / "Auralis"
LITE = ROOT / "AuralisLite"
LITE_PROGRAMS = {"AuralisLite.exe", "AuralisVst.exe", "analyzers/dynamics/AuralisDynamics.exe"}
LITE_FILES = LITE_PROGRAMS | {
    "qt.conf", "platforms/qwindows.dll", "sqldrivers/qsqlite.dll", "Qt6QuickControls2Basic.dll",
    "avcodec-62.dll", "avformat-62.dll", "avutil-60.dll", "swresample-6.dll", "libwebpdecoder-3.dll",
    "docs/Guide.zh.md", "docs/Guide.en.md", "docs/Accuracy.html", "docs/Validation-1.3.md", "licenses/SOURCES.md",
    "README.md", "sdk/auralis_analysis.h", "analyzers/dynamics/analyzer.json",
}
PROGRAMS = {
    "Auralis.exe", "AuralisGpu.exe", "AuralisVst.exe", "AuralisMcp.exe",
    "analyzers/dynamics/AuralisDynamics.exe",
}
CORE = PROGRAMS | {
    "qt.conf", "AuralisPeaq.dll", "onnxruntime.dll", "DirectML.dll",
    "platforms/qwindows.dll", "sqldrivers/qsqlite.dll", "docs/MCP.md", "docs/Validation-1.3.md", "README.md",
    "sdk/auralis_analysis.h", "mcp/auralis_client.py", "third_party/gstpeaq/COPYING",
    "models/bs-roformer.onnx", "models/bs-roformer.fp16.onnx",
}
CUDA = {
    "cuda/onnxruntime.dll", "cuda/onnxruntime_providers_cuda.dll",
    "cuda/onnxruntime_providers_shared.dll", "cuda/cudnn64_9.dll", "cuda/cublas64_13.dll",
    "cuda/cudart64_13.dll", "cuda/ort-LICENSE.txt", "cuda/ort-ThirdPartyNotices.txt",
    "cuda/CUDA-EULA.txt", "cuda/CUDA-LICENSE.txt", "cuda/nvidia-cudnn-cu13-LICENSE.txt",
}
PRIVATE = {".log", ".pdb", ".obj", ".exp", ".ilk", ".dmp", ".sqlite", ".sqlite3", ".db",
           ".wav", ".flac", ".mp3", ".bak", ".tmp", ".zip", ".pyc"}


def inventory(folder):
    main, cuda = [], []
    lite = folder == LITE
    programs = LITE_PROGRAMS if lite else PROGRAMS
    for path in sorted(folder.rglob("*")):
        name = path.relative_to(folder).as_posix()
        if path.is_symlink() or getattr(path.stat(), "st_file_attributes", 0) & stat.FILE_ATTRIBUTE_REPARSE_POINT:
            raise ValueError(f"Unexpected link in deployment: {name}")
        if lite and (name.casefold().split("/")[0] in ("mcp", "models", "cuda", "third_party")
                     or path.suffix.casefold() in (".onnx", ".ort", ".safetensors", ".pt")
                     or re.search(r"onnxruntime|directml|peaq|auralismcp|auralisgpu|cublas|cudnn|cudart|swscale", name, re.I)):
            raise ValueError(f"Unexpected full-edition component in Lite: {name}")
        if path.is_dir():
            continue
        if "__pycache__" in path.parts:
            continue
        ext = path.suffix.casefold()
        if (ext in PRIVATE or name.startswith(".") or ".sqlite3-" in name
                or (ext == ".exe" and name not in programs)):
            raise ValueError(f"Unexpected runtime or developer file: {name}")
        (cuda if name.startswith("cuda/") else main).append(name)
    missing = ((LITE_FILES if lite else CORE) - set(main)) | ((CUDA - set(cuda)) if cuda else set())
    if missing:
        raise FileNotFoundError("Incomplete deployment: " + ", ".join(sorted(missing)))
    return main, cuda


def package(entry):
    output, folder, files = entry
    partial = output.with_suffix(".zip.part")
    with partial.open("xb") as stream:
        with ZipFile(stream, "w", compression=ZIP_DEFLATED, compresslevel=9 if folder == LITE else 6) as archive:
            for name in files:
                archive.write(folder / name, folder.name + "/" + name)
    size = partial.stat().st_size
    if size >= 2**31:
        raise ValueError(f"{output.name} exceeds the GitHub release asset limit")
    partial.rename(output)
    print(f"{output.name}   {len(files)} files   {size:,} bytes   {size / 2**20:.1f} MiB", flush=True)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--lite", action="store_true", help="Package only AuralisLite/ after build.ps1 -Lite -Deploy")
    args = parser.parse_args()
    cmake = (ROOT / "CMakeLists.txt").read_text(encoding="utf-8")
    version = re.search(r"project\(Auralis VERSION (\d+\.\d+\.\d+)", cmake).group(1)
    folder = LITE if args.lite else APP
    core, cuda = inventory(folder)
    suffix = "-Lite" if args.lite else ""
    jobs = [(ROOT / f"Auralis-{version}{suffix}-win-x64.zip", folder, core)]
    if cuda:
        jobs.append((ROOT / f"Auralis-{version}-CUDA13-win-x64.zip", folder, cuda))
    for target, _, _ in jobs:
        if target.exists() or target.with_suffix(".zip.part").exists():
            raise FileExistsError(target)
    with ThreadPoolExecutor(max_workers=len(jobs)) as pool:
        list(pool.map(package, jobs))


if __name__ == "__main__":
    main()

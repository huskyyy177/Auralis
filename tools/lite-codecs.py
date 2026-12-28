"""Fetch the upstream sources and build inputs for the Windows x64 Lite audio runtime.

Use Python 3.14+ for tar.zst support. The build remains under .build/lite-codecs
and never replaces the full edition's dependencies or a system installation.
"""
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path
from urllib.request import urlopen
import shutil
import tarfile

ROOT = Path(__file__).resolve().parents[1] / ".build" / "lite-codecs"
FFMPEG = "8.1.4"
PACKAGES = (
    "libogg-1.3.6-1", "libvorbis-1.3.7-3", "opus-1.6.1-2", "lame-3.100-3",
    "libwebp-1.6.0-1", "zlib-1.4-3",
)
URLS = [
    "https://deb.debian.org/debian/pool/main/libs/libsoxr/libsoxr_0.1.3.orig.tar.xz",
    f"https://ffmpeg.org/releases/ffmpeg-{FFMPEG}.tar.xz",
    "https://repo.msys2.org/msys/x86_64/make-4.4.1-3-x86_64.pkg.tar.zst",
    *[f"https://repo.msys2.org/mingw/ucrt64/mingw-w64-ucrt-x86_64-{pkg}-any.pkg.tar.zst"
      for pkg in PACKAGES],
]


def fetch(url):
    name = url.rsplit("/", 1)[1]
    archive = ROOT / "downloads" / name
    if not archive.exists():
        part = archive.with_suffix(".part")
        with urlopen(url, timeout=100) as remote, part.open("wb") as target:
            shutil.copyfileobj(remote, target)
        part.rename(archive)
    return archive


def needed(name):
    if name.startswith(("ffmpeg-", "soxr-", "libsoxr-")):
        return True
    if name == "usr/bin/make.exe":
        return True
    if name.startswith("ucrt64/"):
        return (name.startswith(("ucrt64/include/", "ucrt64/share/licenses/", "ucrt64/lib/pkgconfig/"))
                or name.endswith(".a") and not name.endswith(".dll.a")
                or name.endswith("libwebpdecoder-3.dll"))
    return False


def main():
    (ROOT / "downloads").mkdir(exist_ok=True, parents=True)
    (ROOT / "installed").mkdir(exist_ok=True)
    missing = [url for url in URLS if not (ROOT / "installed" / url.rsplit("/", 1)[1]).exists()]
    with ThreadPoolExecutor(5) as pool:
        for path in pool.map(fetch, missing):
            with tarfile.open(path, "r:*") as archive:
                files = [f for f in archive if f.isfile() and needed(f.name)]
                archive.extractall(ROOT, members=files, filter="data")
            print(path.name, len(files), "files", flush=True)
            (ROOT / "installed" / path.name).touch()


if __name__ == "__main__":
    main()

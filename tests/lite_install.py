"""Launch the deployed Lite application from an empty directory with a system-only PATH.

Run on Windows x64 as python -B tests/lite_install.py AuralisLite .build/lite-session
The new data directory is private. No playback, capture or user library is used.
"""
import ctypes
from ctypes import wintypes
import json
import math
import os
from pathlib import Path
import sqlite3
import struct
import subprocess
import sys
import time
import wave

base, data = (Path(s).resolve() for s in sys.argv[1:])
binfile = base / "AuralisLite.exe"
data.mkdir(parents=True, exist_ok=False)
signal = data / "测试片段 · 3 声道.wav"
rate = 32000
frames = 108641
with wave.open(str(signal), "wb") as w:
    w.setparams((3, 2, rate, frames, "NONE", "not compressed"))
    w.writeframes(b"".join(struct.pack("<hhh", *(round(a * math.sin(math.tau * f * i / rate))
                                                  for a, f in ((7400, 223), (4850, 311), (3500, 563))))
                          for i in range(frames)))

env = {k: v for k, v in os.environ.items()
       if not k.startswith(("AURALIS_", "QT_", "QML", "CUDA", "CUDNN", "QSG_"))}
system = Path(os.environ["SystemRoot"])
env["PATH"] = os.pathsep.join(map(str, (system / "System32", system)))
env["AURALIS_DATA_DIR"] = str(data)
db = data / "library.sqlite3"
user = ctypes.WinDLL("user32", use_last_error=True)
kernel = ctypes.WinDLL("kernel32", use_last_error=True)
psapi = ctypes.WinDLL("psapi", use_last_error=True)
PROC = ctypes.WINFUNCTYPE(wintypes.BOOL, wintypes.HWND, wintypes.LPARAM)
user.EnumWindows.argtypes = [PROC, wintypes.LPARAM]
user.GetWindowThreadProcessId.argtypes = [wintypes.HWND, ctypes.POINTER(wintypes.DWORD)]
user.GetWindowTextW.argtypes = [wintypes.HWND, wintypes.LPWSTR, ctypes.c_int]
user.PostMessageW.argtypes = [wintypes.HWND, wintypes.UINT, wintypes.WPARAM, wintypes.LPARAM]
kernel.OpenProcess.restype = wintypes.HANDLE
kernel.OpenProcess.argtypes = [wintypes.DWORD, wintypes.BOOL, wintypes.DWORD]
kernel.CloseHandle.argtypes = [wintypes.HANDLE]
psapi.EnumProcessModules.argtypes = [wintypes.HANDLE, ctypes.POINTER(wintypes.HMODULE),
                                    wintypes.DWORD, ctypes.POINTER(wintypes.DWORD)]
psapi.GetModuleFileNameExW.argtypes = [wintypes.HANDLE, wintypes.HMODULE, wintypes.LPWSTR, wintypes.DWORD]


def modules(pid):
    h = kernel.OpenProcess(0x410, False, pid)
    if not h:
        raise ctypes.WinError(ctypes.get_last_error())
    try:
        table = (wintypes.HMODULE * 2048)()
        length = wintypes.DWORD()
        assert psapi.EnumProcessModules(h, table, ctypes.sizeof(table), ctypes.byref(length))
        paths = []
        for mod in table[:length.value // ctypes.sizeof(wintypes.HMODULE)]:
            buf = ctypes.create_unicode_buffer(32768)
            if psapi.GetModuleFileNameExW(h, mod, buf, len(buf)):
                paths.append(Path(buf.value).resolve())
        return paths
    finally:
        kernel.CloseHandle(h)


def window(pid):
    found = []

    @PROC
    def visit(handle, param):
        owner = wintypes.DWORD()
        user.GetWindowThreadProcessId(handle, ctypes.byref(owner))
        if owner.value == pid:
            label = ctypes.create_unicode_buffer(512)
            user.GetWindowTextW(handle, label, len(label))
            if label.value.startswith("Auralis Lite"):
                found.append((handle, label.value))
        return True

    user.EnumWindows(visit, 0)
    return found[0] if found else (None, None)


def analysis():
    if db.exists():
        try:
            with sqlite3.connect(db.as_uri() + "?mode=ro", uri=True, timeout=.4) as connection:
                rows = connection.execute("SELECT data FROM media").fetchall()
                for row, in rows:
                    item = json.loads(row)
                    if Path(item["path"]) == signal:
                        return item.get("metrics")
        except sqlite3.OperationalError:
            pass
    return None


proc = subprocess.Popen([binfile, signal], cwd=data, env=env)
try:
    deadline = time.monotonic() + 40
    report = None
    while time.monotonic() < deadline and proc.poll() is None:
        report = analysis()
        if report:
            break
        time.sleep(.25)
    handle, title = window(proc.pid)
    assert handle and report, (proc.poll(), title, report)
    assert (report["frames"], report["channels"], report["rate"]) == (frames, 3, rate), report
    paths = modules(proc.pid)
    portable = [p.name for p in paths if p.is_relative_to(base)]
    assert {"Qt6Quick.dll", "qsqlite.dll", "avformat-62.dll", "avcodec-62.dll",
            "swresample-6.dll", "avutil-60.dll", "qwindows.dll"}.issubset(portable), portable
    for p in paths:
        if p.name.lower().startswith(("qt6", "avcodec-", "avformat-", "swresample-", "avutil-")):
            assert p.is_relative_to(base), p
        assert not p.name.lower().startswith(("onnxruntime", "auralispeaq", "directml", "cudart", "cudnn")), p
    print(title, len(portable), "local modules")
    print({k: report.get(k) for k in ("rate", "frames", "channels", "truePeak", "rms", "lufs")})
    (data / "session.json").write_text(json.dumps({"modules": sorted(portable), "metrics": report},
                                                  ensure_ascii=False, indent=2), encoding="utf-8")
finally:
    if proc.poll() is None:
        handle, _ = window(proc.pid)
        if handle:
            user.PostMessageW(handle, 0x0010, 0, 0)
        try:
            proc.wait(timeout=12)
        except subprocess.TimeoutExpired:
            proc.terminate()
            proc.wait(timeout=5)

log = (data / "auralis.log").read_text(encoding="utf-8")
assert proc.returncode == 0 and "Session closed" in log, log[-1000:]
assert not (data / "ai.sqlite3").exists() and not (data / "mcp.enabled").exists()
assert not any("QML" in line or "qrc:/" in line for line in log.splitlines() if "[warning]" in line), log[-1500:]
print("Lite closed cleanly, no model database or desktop bridge.")

"""Exercise the installed client and CUDA add-on with Windows system directories only.

Python 3.11+. Pass the deployed folder, a new empty workspace and an eight-second
or longer local test signal with pitched events in the first five seconds.
"""
import csv
import json
import os
from pathlib import Path
import subprocess
import sys
import tomllib

install, work, source = (Path(arg).resolve() for arg in sys.argv[1:])
assert source.is_file()
work.mkdir(exist_ok=False, parents=True)
sys.dont_write_bytecode = True
sys.path.insert(0, str(install / "mcp"))
from auralis_client import Client, find_bridge

os.chdir(work)
for name in list(os.environ):
    if name.startswith(("CUDA_PATH", "QML", "QT_", "CUDNN", "AURALIS_")):
        del os.environ[name]
windows = Path(os.environ["SystemRoot"])
os.environ["PATH"] = os.pathsep.join(map(str, (windows / "System32", windows)))
exe = find_bridge()
assert exe == install / "AuralisMcp.exe"

def config(*args):
    return subprocess.check_output([exe, *args], text=True, encoding="utf-8", timeout=15)

standalone = tomllib.loads(config("--standalone", "--config", "codex"))["mcp_servers"]["auralis"]
desktop = json.loads(config("--config", "json"))["mcpServers"]["auralis"]
assert standalone == {"command": str(exe), "args": ["--standalone"]}
assert desktop == {"command": str(exe), "args": []}
tools = json.loads(config("--tools"))
assert len({x["name"] for x in tools}) == len(tools) == 28
record = dict(configs=[standalone, desktop], tools=len(tools))
print(record, flush=True)
with Client(exe, work, standalone=True) as client:
    record["server"] = client.server["serverInfo"]
    client.open(source)
    jobs = []
    for start, duration in [(0.25, 5.25), (6.25, 1.5)]:
        job = client.run("ai", operation="notes", compute=3, threshold=.15,
                         minimum=85, length=duration, **{"from": start})
        print(job, flush=True)
        jobs.append(job)
    record["tasks"] = jobs
    current = client.call("ai_result", operation="notes")
    assert current["ticket"] == jobs[1]["ticket"] and current["from"] == 6.25
    ticket = jobs[0]["ticket"]
    historical = list(client.rows("ai_result", operation="notes", ticket=ticket, limit=3))
    assert historical and all(.25 <= n["start"] < 5.5 for n in historical)
    exported = client.run("export", source="notes", format="csv", ticket=ticket)
    assert exported["sourceTicket"] == ticket
    path = Path(exported["path"])
    assert path.is_relative_to(work) and path.stat().st_size == exported["bytes"]
    with path.open(encoding="utf-8-sig", newline="") as stream:
        events = list(csv.DictReader(stream))
    assert len(events) == len(historical)
    for row, note in zip(events, historical):
        assert int(row["midi"]) == note["midi"] and row["note"] == note["name"]
        for field, key in (("source_start_s", "start"), ("source_end_s", "end"),
                           ("estimated_hz", "hz"), ("note_activation", "score")):
            assert abs(float(row[field]) - note[key]) <= 0.00000051
    record.update(historyRows=len(events), currentRows=current["count"], exported=exported)
    print("history", len(events), "latest", current["count"], "CSV", exported, flush=True)
(work / "deployment.json").write_text(json.dumps(record, ensure_ascii=False, indent=2), encoding="utf-8")
assert all(task["resources"]["provider"] == "CUDA" for task in jobs)

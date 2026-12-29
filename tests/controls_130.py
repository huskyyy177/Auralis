"""Silent private MCP integration. Use the generated insights_130 and versions_130 fixtures."""
from pathlib import Path
import json
import sys
import tempfile

root=Path(__file__).resolve().parents[1]
sys.path.insert(0,str(root/"mcp"))
from auralis_client import Client

fixtures=root/".build"
files=[fixtures/"insights"/"markers.wav"]+[fixtures/"bench"/f"{name}.wav" for name in
    ["reference","recorder_a","recorder_b","louder","unrelated"]]
for f in files:
    assert f.is_file(),f
dest=fixtures/"mcp-130"
dest.mkdir(exist_ok=True)
result={}
errors=[]
def check(key,ok,details):
    result[key]=details
    print(("PASS" if ok else "FAIL"),key,str(details)[:195],flush=True)
    if not ok: errors.append(key)
def run(key,fn):
    try:
        fn()
    except Exception as exc:
        check(key,False,str(exc))
        return False
    return True

def diagnose():
    job=client.run("analyze",scope="track")
    report=client.call("report",source="track")
    ticket=report["ticket"]
    check("peakWindow",abs(report["peakTime"]-6.5)<.0001 and report["truePeakFrom"]<6.501 and report["truePeakTo"]>6.49,
        [report.get(k) for k in ("peakTime","truePeakFrom","truePeakTo","truePeak")])
    for key,query,lo,hi in [
        ("time","00:01.2–00:01.8 RMS above -15 dBFS",1.2,1.8),
        ("band","2-4 秒 900-1100 Hz > -12 dBFS",2.4,3.8),
        ("stereo","2.6 至 4 秒 相关系数低于 -0.75",2.6,3.8),
        ("bass","所有鼓点增强位置",.9,1.2),
        ("clips","6–7 秒 满幅至少 12 帧",6.5,6.5004)]:
        summary=client.call("diagnose",query=query,ticket=ticket)
        events=list(client.rows("diagnose",query=query,table="events",ticket=ticket))
        check(key,bool(events) and (key!="bass" or len(events)==1) and all(lo-.12<=e["from"] and e["to"]<=hi+.12 for e in events),
              [summary["filters"],[(row["kind"],row["from"],row["to"]) for row in events]])
    bad=client.call("diagnose",query="2-5 秒 100-30000 Hz > -12 dBFS")
    check("Nyquist",bad["filters"].get("issue")=="frequencyRange" and bad["tables"].get("events")==0,bad["filters"])
    data=client.call("series",source="track",name="multi",column=round(report['multiColumns']*3/8),ticket=ticket,limit=500)
    apex=max(data["rows"],key=lambda x:x["db"])
    check("multi",len(data["rows"])==432 and abs(apex["hz"]-1000)<45,apex)

def dsp():
    d=client.call("dsp",action="set",parameters={"bypass":False,"limit":False,"preamp":-12,
        "envelopes":{"preamp":[{"time":0,"value":-6},{"time":1,"value":-3}]}})
    check("envelopes",len(d["envelopeParams"])==12 and d["envelopes"]["preamp"][-1]["value"]==-3,
        d["envelopes"])
    rejected=False
    try:
        client.call("dsp",action="set",parameters={"preamp":3,"envelopes":{"preamp":[{"time":1,"value":50}]}})
    except RuntimeError as err:
        rejected="out of range" in str(err)
    unchanged=client.call("dsp",action="get")
    check("atomic",rejected and unchanged["preamp"]==-12,unchanged["preamp"])
    client.run("nodes",pairA="source",pairB="gain",pairChannel=1,toneHz=1000,duration=.7,**{"from":2.7})
    nodes=client.call("report",source="nodes")
    pair=nodes["pair"]
    check("nodePair",pair["a"]=="source" and pair["b"]=="gain" and abs(pair["gainDb"]+3)<.001,pair)
    client.call("dsp",action="set",parameters={"bypass":True,"envelopes":{"preamp":[]}})

def batch():
    client.run("benchmark",ids=ids[1:4],metric="weightedLsd",peaq="off",drift="linear")
    b=client.call("report",source="benchmark")
    clocks=list(client.rows("report",source="benchmark",table="relativeClocks",ticket=b["ticket"]))
    check("benchmark",b["ranked"]==2 and len(clocks)==3,[b["ranked"],[row["ppm"] for row in clocks]])

def duplicates():
    client.run("duplicates",ids=[ids[1],ids[4],ids[5]])
    pairs=list(client.rows("report",source="duplicates",table="pairs"))
    check("duplicates",len(pairs)==1,pairs)

exe=Path(sys.argv[1]) if len(sys.argv)>1 else fixtures/"qa"/"AuralisMcp.exe"
with tempfile.TemporaryDirectory(dir=dest) as folder, Client(exe=exe,data=folder,standalone=True) as client:
    tools=client.request("tools/list")["tools"]
    names=[item["name"] for item in tools]
    status=client.call("status")
    check("silentStandalone",status["standalone"] and not status["permissions"]["playback"] and
        not status["permissions"]["capture"] and {"auralis_benchmark","auralis_duplicates","auralis_diagnose"}.issubset(names),
        [client.server["serverInfo"],len(names)])
    ids=client.run("open",paths=[str(f) for f in files],destination="current")["ids"]
    assert len(ids)==len(files),ids
    run("diagnose",diagnose)
    run("dsp",dsp)
    run("benchmark",batch)
    run("duplicates",duplicates)
    check("silent",client.call("status")["transport"]=="stopped","no audio playback")
(dest/"control-results.json").write_text(json.dumps(result,ensure_ascii=False,indent=2),encoding="utf-8")
if errors: raise SystemExit(errors)

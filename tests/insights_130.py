"""Independent time, phase and frequency markers for the new offline views."""
from pathlib import Path
import sys,json
import numpy as np
from scipy.io.wavfile import write
root = Path(".build/insights")
root.mkdir(parents=True,exist_ok=True)
if "check" not in sys.argv:
    hz=48000
    t=np.arange(8*hz)/hz
    def tone(a,b,f):
        return ((t>=a)&(t<b))*.5*np.sin(2*np.pi*f*t)
    bass=tone(1,2,86)
    mid=tone(2.4,3.8,1000)
    top=tone(4,4.6,10000)
    quiet=np.random.default_rng(411).normal(0,.001,len(t))*((t>=5)&(t<6))
    left=bass+mid+top+quiet
    right=bass-mid+top+quiet
    left[int(6.5*hz):int(6.5*hz)+17]=1
    x=np.column_stack((left,right)).astype('float32')
    path=(root/"markers.wav").absolute()
    write(path,hz,x)
    probes=[dict(time=s,hz=f) for s,f in [(1.5,86),(3.1,1000),(4.3,10000),(1.5,1000),(3.1,86),(4.3,1000)]]
    (root/"run.json").write_text(json.dumps([dict(op="insights",name="timeline",query="定位低频鼓点、反相和噪声",a=str(path),probes=probes)]),encoding="utf-8")
else:
    r=json.loads((root/"results.json").read_text(encoding="utf-8"))["timeline"]
    print(r["probeLevels"])
    kinds=set(row["kind"] for row in r["diagnostics"])
    print(kinds,r["metrics"]["multiWindows"],r["metrics"]["activityHop"])
    assert r["multiHeight"]==432 and r["metrics"]["multiWindows"]==[16384,4096,1024]
    assert min(r["probeLevels"][:3]) > -10 and max(r["probeLevels"][3:]) < -70
    assert (r["stereoCorr"][15],r["stereoCorr"][30])==(1,-1)
    assert r["stereoWidth"][15]==0 and r["stereoWidth"][30]==100
    assert abs(sum(r["phaseBins"])-100)<.01 and sum(r["phaseBins"][35:37])+r["phaseBins"][0]+r["phaseBins"][-1]>98
    assert {"fullScale","silence","negative","noise","bassPeak","treblePeak"}.issubset(kinds)
    assert any(e["value"]==17 and e["from"]==6.5 for e in r["diagnostics"] if e["kind"]=="fullScale")
    assert set(e["kind"] for e in r["hits"]["events"])=={"negative","noise","bass","bassPeak"}
    print("Band, stereo, phase, quality and query evidence OK")

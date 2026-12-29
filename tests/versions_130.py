"""Version ranking, clock relationship and masking time test. No external audio."""
from pathlib import Path
import sys
import json
import numpy as np
from scipy.signal import butter,sosfilt
from scipy.io.wavfile import write
from scipy.ndimage import map_coordinates
root=Path(".build/bench")
root.mkdir(parents=True,exist_ok=True)
if "check" not in sys.argv:
    hz=48000
    rng=np.random.default_rng(411)
    n=hz*12
    x=sosfilt(butter(4,14000,fs=hz,output="sos"),rng.standard_normal((n,2))*.075,axis=0)
    def save(name,data):
        path=(root/(name+".wav")).absolute()
        write(path,hz,data.astype('float32'))
        return str(path)
    def skew(ppm,offset):
        pos=(np.arange(n)-offset)/(1+ppm/1.e6)
        return np.column_stack([map_coordinates(c,[pos],order=5) for c in x.T])
    b=skew(41,36)
    c=skew(-22,127)
    c[6*hz:7*hz]+=rng.normal(0,.028,(hz,2))
    ref=save("reference",x)
    versions=[save("recorder_a",b),save("recorder_b",c),save("unrelated",rng.standard_normal(x.shape)*.1)]
    (root/"run.json").write_text(json.dumps([dict(name="benchmark",op="benchmark",a=ref,versions=versions,options=dict(metric="nullDepth",match=False,peaq="both"))]),encoding="utf-8")
else:
    data=json.loads((root/"results.json").read_text(encoding="utf-8"))["benchmark"]
    a,b,c=data["entries"]
    for row in [a,b,c]:
        print({k:row.get(k) for k in ("id","eligible","rank","reason","trendPpm","driftLowPpm","driftHighPpm","nullDepth","worstTime","basicOdg","advancedOdg")})
    assert data["ranked"]==2 and a["id"]=="1" and b["id"]=="2" and not c["eligible"]
    assert abs(a["trendPpm"]-41)<.1 and abs(b["trendPpm"]+22)<.1
    assert abs(data["relativeClocks"][-1]["ppm"]+63)<.15
    assert 5.94 < b["worstTime"] < 7.03
    assert len(data["anchors"])>=18 and data["changes"] and len(data["bands"])>=50
    assert "basicOdg" in b and "advancedOdg" in b
    print("Batch comparison and clock checks OK")

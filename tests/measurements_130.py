"""Independent test vectors for the 1.3 tone, transfer and calibration estimators."""
from pathlib import Path
import json
import sys
import numpy as np
from scipy.io.wavfile import write

root = Path(".build/metrology")
root.mkdir(parents=True, exist_ok=True)
rate = 48000
if "check" not in sys.argv:
    t = np.arange(70273) / rate
    def sine(f, p=0):
        return np.sin(2 * np.pi * f * t + p)
    def wav(name, l, r):
        path = (root / f"{name}.wav").absolute()
        write(path, rate, np.column_stack((l, r)).astype("float32"))
        return str(path)
    f = 997.25
    tone = .031 + .4 * (sine(f,.4) + .001*sine(2*f,-.2) + .01*sine(17*f,.8))
    test = wav("tone", tone, tone)
    two = .2 * (sine(9000)+sine(11000)+.001*sine(2000))
    dual = wav("dual", two, two)
    reference = np.zeros(48000)
    reference[70] = .25
    loop = wav("loop", reference, np.roll(reference, 48)*.5)
    files = {}
    for kind,db in (("mic",1.25),("interface",2.5)):
        path = (root / (kind+".csv")).absolute()
        path.write_text("Hz,dB\n"+"".join(f"{h},{db}\n" for h in [100,200,400,800,1000,2000,4000,8000]), encoding='utf-8')
        files[kind+"Path"] = str(path)
    cases = [
        dict(name="multitone",op="measure",a=test,options=dict(freq=f,type=0,channel=1,harmonics=19,bandLowHz=20,bandHighHz=12000)),
        dict(name="imd",op="measure",a=dual,options=dict(freq=9000,end=11000,type=1,channel=2)),
        dict(name="wrongBand",op="measure",a=test,options=dict(type=0,freq=f,bandLowHz=1200)),
        dict(name="polarity",op="nodes",a=test,config=dict(bypass=False,gain=True,preamp=-6,polarity=True,flipR=True),
             options=dict(pairA="gain",pairB="polarity",pairChannel=2,toneHz=f,harmonics=19)),
        dict(name="calibration",op="measure",a=loop,options=dict(type=3,interfaceCurve="correction",**files)),
    ]
    (root/"run.json").write_text(json.dumps(cases),encoding="utf-8")
else:
    data = json.loads((root/"results.json").read_text(encoding="utf-8"))
    def close(a,b,tol=1.e-4):
        assert abs(a-b) < tol, (a,b,tol)
    r = data["multitone"]
    close(r["distortion"],.1)
    close(r["sinad"],60,.012)
    close(r["fullBandSinad"],-10*np.log10(.000101),.001)
    close(r["phase"],np.degrees(.4))
    close(r["dc"],.031)
    assert r["components"][15]["inBand"] is False
    close(data["imd"]["distortion"],.1/np.sqrt(2))
    assert "error" in data["wrongBand"]
    r = data["polarity"]
    close(r["pair"]["similarity"],-1)
    close(r["pair"]["nullDb"],20*np.log10(2))
    row = min(r["transfer"],key=lambda p:abs(p["hz"]-997.25))
    close(abs(row["phase"]),180)
    close(row["coherence"],1)
    close(r["stages"][2]["sinad"],-10*np.log10(.000101),.001)
    r=data["calibration"]
    close(r["delayMs"],1)
    raw=20*np.log10(.5)
    for p in r["response"]:
        close(p["rawDb"],raw)
        close(p["db"],raw+(1.25 if 100<=p["hz"]<=8000 else 0))
    print("Measurements OK",data["multitone"]["sinad"],data["multitone"]["fullBandSinad"],r["interfaceCalibration"]["adjustedBins"])

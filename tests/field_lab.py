"""Long recorder alignment, calibrated transfer and ordered batch snapshots."""
import json
from pathlib import Path
import numpy as np
from scipy import signal
from scipy.io import wavfile


def recordings(folder):
    folder.mkdir(exist_ok=False, parents=True)
    hz = 16000
    rng = np.random.default_rng(9987)
    white = rng.standard_normal(hz*1100, dtype=np.float32)
    a = signal.sosfilt(signal.butter(12, .62, output="sos"), white)
    a = (.081*a).astype("float32")
    # Independent Kaiser low-pass polyphase resampler. Add 4,000 ppm clock
    # skew, polarity inversion, 1,029 frames of offset, and an unrelated cut.
    b = -signal.resample_poly(a, 251, 250, window=("kaiser", 11.5))
    b = np.pad(b, (1029, 0))
    b[548*hz:554*hz] = white[548*hz:554*hz]*.05
    wavfile.write(folder/"take-a.wav", hz, a)
    wavfile.write(folder/"take-b.wav", hz, b)
    impulse = np.zeros((96000, 2), "float32")
    impulse[1200, 0] = .25
    impulse[1216, 1] = .5
    wavfile.write(folder/"two-path.wav", 48000, impulse)
    wavfile.write(folder/"cal-reference.wav", hz, a[:hz*3])
    np.savetxt(folder/"probe.cal", np.array([[f, 20*np.log10(2.)] for f in
        [20, 40, 80, 160, 320, 640, 1280, 2560, 5120, 10240, 20480]]))


def evaluate(c, folder, view=None):
    c.open(folder/"take-a.wav", "A")
    c.open(folder/"take-b.wav", "B")
    clock = c.run("compare", drift="linear", match=False, polarity="correct", peaq="off")
    data = c.call("report", source="compare", ticket=clock["ticket"])
    data["anchors"] = list(c.rows(source="compare", table="anchors", ticket=clock["ticket"]))
    (folder/"fit.json").write_text(json.dumps(data, indent=2))
    print("Long recording", {k: data.get(k) for k in ("rate", "duration", "offsetSamples", "inverted",
          "pilotPpm", "appliedPpm", "driftStdErrorPpm", "fitErrorSamples", "inliers", "coverage", "correlation")}, flush=True)
    if view:
        view("compare", "drift", name="recorder", width=1320, height=800)
    ids = c.open(folder/"two-path.wav")["ids"]
    response = c.run("measure", method="transfer", duration=2, micPath=str(folder/"probe.cal"), micCurve="response")
    result = c.call("report", source="measure", ticket=response["ticket"])
    bins = list(c.rows(source="measure", table="response", ticket=response["ticket"]))
    adjusted = [row for row in bins if "micAdjustmentDb" in row]
    error = max(abs(row["db"]) for row in adjusted)
    print("Calibrated response", result["micCalibration"], "magnitude error",error,flush=True)
    if view:
        view("measurement", "db", name="calibrated", width=1240, height=807)
    more = c.open(folder/"cal-reference.wav", "queue")["ids"]
    batch = c.run("analyze", scope="batch", ids=more+ids+more)
    snapshot = c.call("report", source="batch", ticket=batch["ticket"])
    entries = list(c.rows(source="batch", table="entries", ticket=batch["ticket"], limit=1))
    print("Ordered snapshot", [(entry["id"],entry.get("metrics",{}).get("frames")) for entry in entries],flush=True)
    file = c.run("export", source="batch", format="json", ticket=batch["ticket"])
    print("Batch JSON",file,flush=True)
    assert [entry["id"] for entry in entries] == more+ids and snapshot["failed"] == 0
    assert [item["metrics"]["frames"] for item in entries] == [48000, 96000]
    assert json.loads(Path(file["path"]).read_text(encoding="utf-8"))["entries"] == entries
    assert error < 1.e-6 and min(p["rawDb"] for p in adjusted) > 6.
    assert abs(adjusted[160]["delay"] - 16/48) < .00001
    assert len(bins) > len(adjusted) >= 500
    assert data["alignmentReliable"] and data["flipB"] and data["coverage"] > .98
    assert abs(data["appliedPpm"] - 4000.) < .001 and abs(data["offsetSamples"] - 1029.) < .01
    assert data["correlation"] > .99

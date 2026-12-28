"""A sparse defect on exact FFT boundaries plus a tone in one third-octave band."""
import json
from pathlib import Path
import numpy as np
from scipy.io import wavfile


def evaluate(c, root, view=None):
    hz, nfft = 48000, 16384
    n = 336419
    t = np.arange(n) / hz
    x = .037 * np.random.default_rng(16).standard_normal((n, 2), dtype=np.float32)
    y = x.copy()
    # Three exact-sample impulses. Capture both edge windows and a strong
    # right-channel spike placed exactly on the FFT boundary.
    y[0, 0] += .275
    y[10*nfft, 1] -= .61
    y[-1, 0] += .14
    y[:, 0] += .0062 * np.sin(2*np.pi*3150*t) * ((t > 4.2) & (t < 6.1))
    for label, tone in zip("AB", (x, y)):
        path = root/f"{label}.wav"
        wavfile.write(path, hz, tone)
        c.open(path, label)
    task = c.run("compare", auto=False, match=False, fft=nfft, peaq="basic")
    ref = {"source":"compare", "ticket":task["ticket"]}
    result = c.call("report", **ref)
    slices = list(c.rows(**ref, table="intervals"))
    bands = list(c.rows(**ref, table="thirdOctaves"))
    worst = max(slices, key=lambda row:row["peak"])
    main = max(bands, key=lambda row:row["residual"])
    expected = 10*np.log10(np.mean((x.astype(float) - y.astype(float))**2))
    print("RMS (reference, time, frequency)", expected, result["residual"], result["spectralResidualRms"], flush=True)
    print("Worst interval", worst, "Strongest third octave",main,flush=True)
    (root/"result.json").write_text(json.dumps({**result,"intervals":slices,"thirdOctaves":bands},indent=2))
    if view:
        view("compare", "timeline", width=1320,height=810)
        view("compare", "thirdOctaves", width=1208,height=770,language="en")
    assert result["fftSize"] == nfft and result["spectralHop"] == nfft//4
    assert abs(result["residual"]-expected)<1e-5 and abs(result["spectralResidualRms"]-expected)<1e-5
    assert worst["peakFrame"] == result["residualPeakFrame"] == 10*nfft and result["residualPeakChannel"] == 2
    assert slices[0]["peakFrame"] == 0 and slices[-1]["peakFrame"] == n-1
    assert sum(row["frames"] for row in slices) == n
    assert abs(main["hz"]-3150) < 40 and main["resolved"] and main["energyPercent"] > 70
    # Full-band white noise has no usable spectral edge in the Basic
    # bandwidth MOV. This fixture should not produce a made-up ODG.
    assert result["peaq"]["reason"] == "incompleteMov" and "odg" not in result["peaq"]

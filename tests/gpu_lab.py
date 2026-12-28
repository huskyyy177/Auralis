"""Run one 60%-overlapped separation, verify all joins against a known mix."""
import numpy as np
from scipy.io.wavfile import read,write
from pathlib import Path
from mcp_client import Client
import sys,json

work=Path(sys.argv[2]).absolute()
work.mkdir(exist_ok=True,parents=True)
fs=44100
t=np.arange(int(6.123*fs))/fs
s=.15*np.sin(2*np.pi*(165*t+1.5*t*t))*(.4+.6*np.cos(5*t))
s+=.07*np.sin(2*np.pi*440*t)*np.exp(-5*(t%.51))
rng=np.random.default_rng(413)
mix=np.float32(np.stack((s+.005*rng.standard_normal(len(t)),np.roll(s,12)),axis=1))
source=work/'mixture.wav'
write(source,fs,mix)
with Client(sys.argv[1],work,standalone=True) as c:
    models=c.call('ai_result',operation='models')
    print(models,flush=True)
    assert models['cuda'] and models['variableContext']
    ticket=c.wait(c.call('open',paths=[str(source)]))
    launched=c.call('ai',operation='separate',roformer=True,precision='fp16',compute=3,chunkSeconds=4,vramMiB=6144,overlapPercent=60)
    job=c.wait(launched,timeout=420)
    data=c.call('ai_result',operation='separate')
    print(job,data,flush=True)
    (work/'separation.json').write_text(json.dumps(data,indent=2))
    assert data['resources']['provider']=='CUDA' and data['resources']['blocks']==3
    assert data['resources']['vramPeakMiB']<=6144 and data['blockFrames']==4*fs
    vocal,bg=[read(item['path'])[1] for item in data['stems']]
    err=np.max(abs(vocal.astype(float)+bg-mix))
    print('Frames',len(vocal),'Reconstruction error',err,'Vocal RMS',np.sqrt(np.mean(vocal**2)))
    assert np.isfinite(vocal).all() and len(vocal)==len(mix) and err<1.e-6

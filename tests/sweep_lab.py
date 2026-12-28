"""An external sweep recording with clock skew, a known early reflection and
an exponential diffuse field. No audio devices are activated by this test.
"""
from pathlib import Path
import numpy as np
from scipy import signal
from scipy.io.wavfile import read,write
import json
import sys
from mcp_client import Client

def experiment(c,root):
    def run(op,**params):return c.wait(c.call(op,**params))
    settings=dict(sweepSeconds=3.5,tailSeconds=2.2,speaker='right',channel=2,level=-26)
    plan=c.call('sweep',action='plan',**settings)
    assert not plan['hardwareAllowed']
    print('Duration',plan['duration'])
    drive=run('sweep',action='render',**settings)
    fs,stereo=read(drive['path'])
    assert drive['frames']==len(stereo) and np.max(np.abs(stereo[:,0]))==0 and fs==48000
    t=np.arange(66000)/fs
    rng=np.random.default_rng(152892)
    ir=.0021*rng.normal(size=len(t))*np.exp(-np.log(1.e3)*t/.735)
    ir[:314]=0
    ir[0]=-.52;ir[857]=-.21;ir[1892]=.079
    # Recorder nominal rate 44.1 kHz. Actual ratio 1.0001 (100 ppm).
    room=signal.fftconvolve(stereo[:,1],ir)[:len(stereo)]
    slow=signal.resample_poly(room,10001,10000,window=('kaiser',12.))
    slow=signal.resample_poly(slow,147,160,window=('kaiser',14.))
    slow=np.pad(slow,(17256,419))+rng.normal(0,1.3e-7,len(slow)+17675)
    captured=root/'模拟录音.wav'
    write(captured,44100,np.column_stack([np.zeros_like(slow),slow]).astype('float32'))
    run('open',paths=[str(captured)])
    job=run('sweep',action='recording',widthM=3.12,lengthM=5.24,heightM=2.8,temperatureC=23,eqMaxHz=700,bands=10,**settings)
    info=c.call('report',source='measure',ticket=job['ticket'])
    (root/'recovery.json').write_text(json.dumps(info,indent=2))
    print('Sweep',info['sweep'])
    print({k:info.get(k) for k in ('rt60','edt','t20','t30','c50','c80','irFrames','arrivalSample','peakSample')})
    irfile=run('export',source='impulse',ticket=job['ticket'])
    rate,h=read(irfile['path'])
    i=int(np.argmax(np.abs(h)))
    echo=int(np.argmax(np.abs(h[i+819:i+899])))+819
    print('Direct, reflection, ratio',i,echo,float(h[i+echo]/h[i]))
    assert rate==48000 and h.ndim==1 and h.dtype==np.float32
    assert len(h)==info['irFrames']==irfile['frames']
    query=c.call('series',source='measure',name='impulse',ticket=job['ticket'],offset=i-7,limit=15)
    assert np.array_equal(query['rows'],h[i-7:i+8])
    assert abs(info['sweep']['clockPpm']-100)<.3 and info['sweep']['inverted']
    assert abs(i-2400)<=2 and echo==857
    assert abs(h[i+echo]/h[i]-.21/.52)<.06
    assert info['sweep']['snrDb']>42
if __name__=='__main__':
    root=Path(sys.argv[2]).absolute()
    root.mkdir(exist_ok=False,parents=True)
    with Client(sys.argv[1],root,standalone=True) as c:experiment(c,root)

"""Independent decay, stereo deconvolution and PEQ exercises through MCP."""
from pathlib import Path
import math
import sys
import numpy as np
from scipy import signal
from scipy.io.wavfile import write
from mcp_client import Client

root=Path(sys.argv[2]).absolute()
root.mkdir(parents=True,exist_ok=True)
fs=48000
with Client(sys.argv[1],root,standalone=True) as client:
    def call(op,**args):
        return client.wait(client.call(op,**args))
    def measure(name,x,method,**options):
        dest=root/(name+'.wav')
        write(dest,fs,x.astype('float32'))
        imported=call('open',paths=[str(dest)])
        assert imported['ids']
        job=call('measure',method=method,duration=len(x)/fs,**options)
        return call('report',source='measure',ticket=job['ticket'])
    t=np.arange(2*fs)/fs
    signal1=.25*np.exp(-math.log(1000.)*t/.86)*np.where((np.arange(len(t))%2)==0,1.,-1.)
    # Use random signs while keeping a known squared exponential decay.
    rng=np.random.default_rng(12881)
    signal1*=rng.choice([-1.,1.],len(t))
    room=measure('已知混响',np.pad(signal1,(137,0)),'impulse',lengthM=5,widthM=3.8,heightM=2.7)
    print({k:room.get(k) for k in ['arrivalSample','edt','t20','t30','rt60','c50','c80','tsMs','d50','tables']})
    assert room['arrivalSample']==137 and max(abs(room[k]-.86) for k in ('edt','t20','t30','rt60'))<.00015
    for ms in (50,80):
        expected=10.*math.log10(math.expm1(ms*.001*math.log(1.e6)/.86))
        assert abs(room['c'+str(ms)]-expected)<1.e-4
    first=call('report',source='measure',table='modes',limit=1)['rows'][0]
    assert first['family']=='axial' and abs(first['hz']-34.342)<.001
    drive=np.zeros(2**17)
    drive[:fs]=signal.chirp(t[:fs],f0=20,f1=20000,t1=1.,method='logarithmic')*.6
    impulse=np.zeros(8192);impulse[71]=.55;impulse[1031]=.15
    recorded=signal.fftconvolve(drive,impulse)[:len(drive)]
    result=measure('sweep',np.column_stack((drive,recorded)),'deconvolve')
    print('Deconvolution',result.get('arrivalSample'),'samples, room estimate',result.get('rt60'))
    assert abs(result['arrivalSample']-71)<=1 and not result.get('rt60')
    data=root/'headphones.csv'
    target=root/'target.tsv'
    f=np.geomspace(20,20000,320)
    goal=-1.1*np.log2(f/1000.)
    measured=goal+89+8*np.exp(-np.log2(f/225)**2/.25)-5*np.exp(-np.log2(f/3100)**2/.6)
    np.savetxt(data,np.column_stack([f,measured]),delimiter=',')
    np.savetxt(target,np.column_stack([f,goal]),delimiter='\t')
    task=call('correction',responsePath=str(data),targetPath=str(target),headphones=True,maxBoost=4,bands=8)
    summary=call('report',source='measure',ticket=task['ticket'])
    print('EQ',summary['eqBefore'],summary['eqAfter'],summary['eqPreamp'],summary['tables']['eqBands'])
    assert summary['eqAfter']<summary['eqBefore']*.5 and summary['eqPreamp']<0
    applied=call('dsp',action='applyEq')
    assert all(-10<=x['db']<=4 for x in applied['peaks'])
    assert call('dsp',action='undoEq')['bypass']==applied['bypass']

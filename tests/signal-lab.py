"""Independent generator for --lab, with continuously resampled reference noise.
Usage from source root: python tests/signal-lab.py path/to/directory
Requires numpy and scipy for generating the fixtures only.
"""
import json
from pathlib import Path
import sys
import numpy as np
from scipy import signal
from scipy.io.wavfile import write
from scipy.ndimage import map_coordinates

root=Path(sys.argv[1]).absolute()
root.mkdir(parents=True,exist_ok=True)
rng=np.random.default_rng(90736)
rate=48000
def wave(name,x,hz=rate):
    p=root/(name+'.wav')
    write(p,hz,x.astype('float32'))
    return str(p)

def recipe(name,items):
    (root/(name+'.json')).write_text(json.dumps(items),encoding='utf-8')

def noise(n):
    x=rng.normal(0,.085,(n,2))
    return signal.sosfilt(signal.butter(10,15000,fs=rate,output='sos'),x,axis=0)

def warped(x,delay,ppm,swing=0.,period=5.,speed=1.):
    # Solve B(t + delay(t)) = A(t). Independent interpolator at 8x rate.
    y=np.arange(round(len(x)*speed))/speed
    t=y.copy()
    for _ in range(5):
        t=(y-delay-swing*np.sin(t*2*np.pi/(period*rate)))/(1+ppm/1.e6)
    return np.column_stack([map_coordinates(signal.resample_poly(src,8,1,window=('kaiser',12.)),[8*t],order=5) for src in x.T])

x=noise(rate*10)
a=wave('reference',x)
b=wave('inverted-clock',-warped(x,173.37,83.75))
c=wave('wow',warped(x,-63.62,-49.,1.8,4.8))
d=wave('rate',warped(x,-9.275,0.,speed=44100/48000),44100)
e=wave('transfer',.5*np.pad(x[:-7],((7,0),(0,0))))
z=wave('zero',np.zeros((rate,2)))
recipe('alignment',[
    dict(name='clock',op='compare',a=a,b=b,options={'polarity':'correct','match':False}),
    dict(name='rate',op='compare',a=a,b=d,options={'drift':'fixed','match':False}),
    dict(name='silent',op='compare',a=z,b=z,options={'match':False}),
    dict(name='transfer',op='compare',a=a,b=e,options={'auto':False,'match':False}),
    dict(name='abx',op='abx',correct=15,trials=20)])
recipe('nonlinear',[dict(name='wow',op='compare',a=a,b=c,options={'drift':'nonlinear','match':False})])

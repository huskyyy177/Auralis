"""GstPEAQ 0.6.1 upstream Basic examples, streamed through the MCP server.
A separate non-48 kHz chirp/noise test exercises Advanced mode.
"""
import json
import math
from pathlib import Path
import sys
import numpy as np
from scipy.io.wavfile import write
from scipy import signal
from mcp_client import Client

root=Path(sys.argv[2]).absolute()
root.mkdir(parents=True,exist_ok=False)
with Client(sys.argv[1],root,standalone=True) as c:
    def run(op,**params):return c.wait(c.call(op,**params))
    def compare(name,fs,x,y,model):
        for slot,wave in [('A',x),('B',y)]:
            if slot=='B' and x is y:
                c.call('select',id=uid,destination=slot)
                continue
            path=root/(name+'-'+slot+'.wav')
            write(path,fs,wave.astype('float32'))
            uid=run('open',paths=[str(path)],destination=slot)['ids'][0]
        job=run('compare',auto=False,offset=0,match=False,peaq=model)
        opts=dict(source='compare',ticket=job['ticket'])
        m=c.call('report',**opts)
        m['movs']=c.call('report',**opts,table='peaqMovs')['rows']
        print(name,m['peaq'],flush=True)
        (root/(name+'.json')).write_text(json.dumps(m,indent=2))
        return m['peaq']
    # GstPEAQ src/runtest-1.0.sh. 128 blocks, 1024 samples/block, volume 0.8.
    phases=[]
    phase=0.
    for i in range(128*1024):
        phase+=2*math.pi*440/48000
        if phase>=2*math.pi:phase-=2*math.pi
        phases.append(phase)
    p=np.asarray(phases)
    sine=.8*np.sin(p)
    saw=np.where(p<math.pi,p,p-2*math.pi)*(.8/math.pi)
    tri=np.where(p<math.pi*.5,p,np.where(p<math.pi*1.5,math.pi-p,p-2*math.pi))*(1.6/math.pi)
    a=compare('sine',48000,sine,sine,'basic')
    b=compare('saw-triangle',48000,saw,tri,'basic')
    fs=44100
    t=np.arange(172139)/fs
    rng=np.random.default_rng(349761)
    x=.035*rng.normal(size=(len(t),2))
    x=signal.sosfilt(signal.butter(6,14800,fs=fs,output='sos'),x,axis=0)
    x+=.19*np.sin(2*math.pi*(170*t+1370*t**2))[:,None]*np.column_stack((np.sin(t*7)**2,np.cos(t*7)**2))
    y=signal.sosfiltfilt(signal.butter(5,5900,fs=fs,output='sos'),x,axis=0)
    y+=.003*rng.normal(size=x.shape)
    d=compare('band-limited',fs,x,y,'advanced')
    assert all(v.get('available') for v in [a,b,d])
    assert abs(a['odg']-.171)<.00051 and abs(b['odg']+2.007)<.00051
    assert -3.98<=d['odg']<0 and d['filterbankFrames']==math.ceil(d['frames']/192)
    assert abs(d['frames']-len(t)*48000/fs)<1.

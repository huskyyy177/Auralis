"""Known channel covariance and first-order AmbiX direction via stdio MCP."""
from pathlib import Path
import math
import sys
import numpy as np
from scipy.io.wavfile import write
from mcp_client import Client

root=Path(sys.argv[2]).absolute()
root.mkdir(parents=True,exist_ok=True)
fs=48000
with Client(sys.argv[1],root,standalone=True) as c:
    def exercise(name,x,ambix=False):
        wav=root/(name+'.wav')
        write(wav,fs,np.float32(x))
        c.wait(c.call('open',paths=[str(wav)]))
        ticket=c.wait(c.call('analyze',ambix=ambix,analysisChannel=0))['ticket']
        data=c.call('report',source='track',ticket=ticket)
        print(name,data['spatial'])
        return data['spatial']
    t=np.arange(2*fs)/fs
    a,b,d=[.2*np.sin(t*q*2*np.pi) for q in (500,1000,63)]
    s=exercise('six',np.column_stack([a,-a,b,d*.5,a*.5,b*.5]))
    pairs=c.call('report',table='channelPairs')['rows']
    assert len(pairs)==15 and abs(pairs[0]['correlation']+1)<1.e-6
    assert abs(s['lfePercent']-100./15)<.0001 and abs(s['surroundPercent']-200./15)<.0001
    assert c.call('report',table='speakerChannels')['rows'][3]['lfe']
    sp=c.call('report',table='channelBands')['rows']
    assert max([p for p in sp if p['channel']==3],key=lambda p:p['bandPercent'])['hz']==1000
    ang,el=np.deg2rad([48.,18.])
    s=exercise('foa',np.column_stack([a,a*math.sin(ang)*math.cos(el),a*math.sin(el),a*math.cos(ang)*math.cos(el)]),True)
    assert abs(s['azimuthDeg']-48.)<.0001 and abs(s['elevationDeg']-18.)<.0001 and s['diffuseness']<.0001
    assert len(c.call('report',table='energyPath')['rows'])==20

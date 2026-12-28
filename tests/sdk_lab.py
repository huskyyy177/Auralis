"""End-to-end C plug-in protocol with six PCM channels and fractional time range."""
import sys,json
from pathlib import Path
import numpy as np
from scipy.io.wavfile import read
from mcp_client import Client
wav=Path(sys.argv[3]).absolute()
fs,pcm=read(wav)
with Client(sys.argv[1],sys.argv[2],standalone=True) as c:
    plugins=c.call('extension',action='list')['analyzers']
    print(plugins)
    assert plugins[0]['allowed'] and plugins[0]['id']=='auralis.dynamics'
    c.wait(c.call('open',paths=[str(wav)]))
    run=lambda **kwargs:c.call('extension',action='run',id=plugins[0]['id'],**kwargs)
    try:run(parameters={'windowMs':4})
    except RuntimeError as err:print('Expected rejection',err)
    else:raise AssertionError
    job=c.wait(run(parameters={'windowMs':33.,'gateDb':-40},**{'from':.325,'duration':1.234}))
    report=c.call('report',source='extension',ticket=job['ticket'])
    metrics={r['name']:r['value'] for r in c.call('report',source='extension',table='metrics')['rows']}
    print(report,metrics)
    path=c.call('export',source='extension')['path']
    exported=json.loads(Path(path).read_text('utf-8'))
    signal=pcm[round(.325*fs):round(1.559*fs)].astype(float)
    expected=10*np.log10(np.mean(signal**2))
    assert report['channels']==6 and report['frames']==len(signal)
    assert abs(metrics['RMS']-expected)<1.e-5 and metrics['Active time']==100
    assert len(exported['series'])==38 and abs(exported['series'][0]['time']-.3415)<1.e-6

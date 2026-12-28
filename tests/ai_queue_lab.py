"""Queue priority, hold/cancel, CPU budget fallback and a vocal test mixture."""
from pathlib import Path
import numpy as np
from scipy.io.wavfile import read,write
from scipy.signal import resample_poly
import sys,time,json
from mcp_client import Client
root=Path(sys.argv[2]).absolute()
root.mkdir(parents=True,exist_ok=True)
fs,voice=read(sys.argv[3])
voice=resample_poly(voice.astype(float),44100,fs)
voice*=.45/max(abs(voice))
n=8*44100
voice=np.pad(voice,(0,max(0,n-len(voice))))[:n]
t=np.arange(n)/44100
accomp=np.zeros(n)
for f in (110,165,220,329.63,440):
    accomp+=.027*np.sin(2*np.pi*f*t)*np.exp(-2.*(t%.81))
mix=np.float32(np.column_stack([voice+accomp,voice+np.roll(accomp,57)]))
source=root/'voice and synth.wav'
write(source,44100,mix)
with Client(sys.argv[1],root,standalone=True) as c:
    c.wait(c.call('open',paths=[str(source)]))
    cpu=c.call('ai',operation='separate',compute=3,roformer=True,chunkSeconds=2,vramMiB=256,length=1.6)
    speech=c.call('ai',operation='speech',language='en',length=3,priority=0)
    c.call('jobs',action='pause',ticket=speech['ticket'])
    discard=c.call('ai',operation='tags')
    notes=c.call('ai',operation='notes',compute=2,length=2.2)
    full=c.call('ai',operation='separate',roformer=True,priority=0,precision='auto',compute=0)
    c.call('jobs',ticket=discard['ticket'],action='cancel')
    c.call('jobs',ticket=full['ticket'],action='prioritize')
    waiting=c.call('jobs')['queued']
    print('queue',[(i['operation'],i['priority'],i['paused']) for i in waiting],flush=True)
    assert [i['ticket'] for i in waiting]==[full['ticket'],notes['ticket'],speech['ticket']]
    assert c.call('jobs',ticket=discard['ticket'])['cancelled']
    states=[]
    for req in (cpu,full,notes,speech):
        if req==speech:c.call('jobs',ticket=req['ticket'],action='resume')
        try:state=c.wait(req,timeout=420)
        except RuntimeError as err:
            print(err,flush=True)
            states.append(err.args[0])
            continue
        states.append(state)
        print(req['operation'],state.get('resources'),state.get('fallback'),state.get('ms'),flush=True)
    (root/'results.json').write_text(json.dumps(states,indent=2))
    for j,key in ((0,cpu['ticket']),(1,full['ticket'])):
        if states[j].get('error'):continue
        info=c.call('ai_result',operation='separate',ticket=key)
        v=read(info['stems'][0]['path'])[1][:,0]
        ref=voice[:len(v)]
        snr=10*np.log10(np.sum(ref**2)/np.sum((v-ref)**2))
        baseline=10*np.log10(np.sum(ref**2)/np.sum(accomp[:len(v)]**2))
        print('speech corr',np.corrcoef(ref,v)[0,1],'SNR before/after',baseline,snr,flush=True)
        assert info['ticket']==key and len(v)==info['frames']
    if not states[3].get('error'):
        caps=c.call('ai_result',operation='speech',ticket=speech['ticket'])['rows']
        print('transcript',str(caps)[:190])
    assert not any(i.get('error') for i in states)
    assert states[0]['resources']['provider']=='CPU' and states[0]['fallback']
    assert states[1]['resources']['provider']=='CUDA' and states[1]['resources']['blocks']==1
    assert states[2]['resources']['provider']=='DirectML'

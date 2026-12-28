"""An internal tap and a phase inversion, in the same MCP session."""
from pathlib import Path
import math
import sys
import time
import json
from mcp_client import Client

with Client(sys.argv[1],sys.argv[2],standalone=True) as c:
    c.call("generate",kind=1,freq=750,seconds=4,rate=48000,level=-18)
    dsp=c.call("dsp",action="set",parameters=dict(bypass=False,preamp=-6.,eq=False,polarity=True,flipL=True,flipR=True,limit=False))
    assert dsp['activeNodes']==['gain','polarity']
    start=c.call('nodes',**{'from':.126,'duration':1.7,'fft':8192,'nodes':['source','gain','output']})
    ticket=c.wait(start)['ticket']
    rows=c.call('report',source='nodes',table='stages',ticket=ticket)['rows']
    print([(r["name"],r["frames"],r["peakHz"],r["rms"]) for r in rows])
    assert [r['name'] for r in rows]==['source','gain','output']
    assert all(r['frames']==81600 and r['peakHz']==750 for r in rows)
    assert abs(rows[1]['gainDb']+6)<1.e-5 and abs(rows[2]['similarity']+1)<1.e-7
    path=c.call('export',source='nodes',format='json')['path']
    doc=json.loads(Path(path).read_text('utf-8'))
    best=max(doc['spectrum'],key=lambda r:r['source'])
    assert doc['ticket']==ticket and abs(best['gain']-best['source']+6)<1.e-5
    print(best, len(doc['timeline']),path)
    c.call('live',node='gain',fft=8192,smooth=0)
    until=time.monotonic()+5.
    while time.monotonic()<until:
        v=c.call('live')
        if v['meters'].get('rate'):break
        time.sleep(.1)
    print(v['settings'],str(v['meters'])[:340])
    tap=c.call('series',source='live',name='spectrum',offset=128,limit=1)
    assert v['settings']['tapNode']=='gain' and abs(tap['rows'][0]+24.)<.08,tap

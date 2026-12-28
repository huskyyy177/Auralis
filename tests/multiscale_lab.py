"""Confirm FFT, constant-Q, Morlet and Mel column units via MCP."""
import sys
import time
from mcp_client import Client
with Client(sys.argv[1],sys.argv[2],standalone=True) as c:
    c.call("generate",kind=1,rate=96000,seconds=13.42,freq=440,level=-12)
    c.wait(c.call('analyze',analysisFft=16384))
    t=time.monotonic()
    c.wait(c.call('analyze',scope='scales'))
    print('CQT & Morlet including IPC and polling',round(time.monotonic()-t,3),'s')
    for kind in ['cqt','morlet','heat','mel']:
        page=c.call('series',name=kind,column=83,limit=512)
        row=max(page['rows'],key=lambda x:x['db'])
        print(kind,page['timeCenter'],row,page['resolutionDb'])
        assert abs(row['hz']-440)<(20 if kind=='mel' else 6)
        if kind in ('cqt','morlet'):assert abs(row['db']+12)<.1

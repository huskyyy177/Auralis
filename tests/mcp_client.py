"""Protocol integration cases use the same Python client as the release."""
from pathlib import Path
import sys

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "mcp"))
from auralis_client import Client


def protocol_check(exe,workspace):
    with Client(exe,workspace,standalone=True) as c:
        print(c.server['serverInfo'])
        inventory=c.request('tools/list')['tools']
        assert len({t['name'] for t in inventory})==len(inventory)
        print(len(inventory),'tools',len(c.request('resources/list')['resources']),'resources',
              len(c.request('prompts/list')['prompts']),'prompts')
        assert c.request('ping')=={}
        assert c.call('status')['standalone']
        for op,args in [('transport',dict(action='play')),('open',dict(paths=['https://example.org/1.wav'])),
                        ('analyze',dict(analysisFft=777)),('dsp',dict(action='set',parameters={'impulse':'x'}))]:
            try:c.call(op,**args)
            except RuntimeError as err:print('Expected rejection',err)
            else:raise AssertionError(op)
        t=c.call('generate',kind=10,freq=375,end=1875,seconds=4,rate=48000,level=-14)
        print(t)
        c.call('range',**{'from':.375,'to':2.875,'low':300,'high':450,'label':'对比范围 · 低频'})
        ticket=c.wait(c.call('analyze',scope='selection',analysisFft=8192))['ticket']
        summary=c.call('report',source='selection',ticket=ticket)
        assert summary['frames']==120000 and summary['rate']==48000
        assert c.call('report',source='markers',table='markers')['rows'][0]['label']=='对比范围 · 低频'
        band=c.call('series',source='selection',name='spectrum',offset=60,limit=9)
        assert band['rows'].index(max(band['rows']))==4
        print('selection',summary['frames'],'frames, bin',64,band['rows'][4],'dBFS')
        exported=c.call('export',source='selection',format='csv')
        assert Path(exported['path']).stat().st_size>10000
        print('CSV bytes',exported['bytes'])

if __name__=='__main__':
    protocol_check(*sys.argv[1:])

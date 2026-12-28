"""Private QA desktop, real MCP client and native Qt scene graph captures."""
from pathlib import Path
import sys,json,time,subprocess,os
from mcp_client import Client
root=Path(sys.argv[1]).absolute()
root.mkdir(parents=True,exist_ok=False)
(root/'surface-qa').touch()
env=os.environ.copy()
env['AURALIS_DATA_DIR']=str(root)
bin=Path('.build/qa').absolute()
log=(root/'desktop.log').open('wb')
p=subprocess.Popen([str(bin/'Auralis.exe'),'--inspect','studioLab'],env=env,stderr=log,
    stdout=log,creationflags=subprocess.CREATE_NO_WINDOW)
def wait_file(leaf):
    start=time.monotonic()
    while not (root/leaf).exists():
        if p.poll() is not None:raise RuntimeError(('desktop quit',p.returncode))
        if time.monotonic()-start>22:raise TimeoutError(leaf)
        time.sleep(.04)
def surface(name,**kwargs):
    (root/'qa.json').write_text(json.dumps(dict(name=name,**kwargs)))
    wait_file(name+'.json')
    result=json.loads((root/(name+'.json')).read_text())
    print(name,result.get('update') if name=='about' else result.get('image'),flush=True)
    return result
try:
    wait_file('ready')
    with Client(bin/'AuralisMcp.exe',root) as c:
        def run(op,**kwargs):return c.wait(c.call(op,**kwargs))
        def view(page,detail,name=None,**kwargs):
            c.call('view',page=page,detail=detail)
            return surface(name or detail,tool=dict(compare=5,dsp=6,measurement=7).get(page,0),**kwargs)
        def select(wav,dest='current'):return run('open',paths=[str(Path(wav).absolute())],destination=dest)
        assert not c.call('status')['standalone']
        surface('check',action='maintenance',skip=True,delay=70)
        surface('mcp',action='settings',section=8)
        surface('diagnostics',action='settings',section=5)
        surface('about',action='settings',section=6,delay=1050)
        surface('main',action='close',skip=True,delay=160)
        select('.build/spatial-data/six.wav')
        run('analyze',analysisFft=8192,overlap=2)
        view('quality','matrix')
        run('extension',action='run',id='auralis.dynamics',parameters={'windowMs':57,'gateDb':-60})
        view('quality','extensions')
        select('.build/lab/reference.wav','A')
        select('.build/lab/inverted-clock.wav','B')
        job=run('compare',drift='linear',match=True,polarity='correct',fullScaleSpl=93)
        report=c.call('report',source='compare',ticket=job['ticket'])
        (root/'compare.json').write_text(json.dumps(report,indent=2))
        print({k:report.get(k) for k in ('offsetSamples','ppm','appliedPpm','correlation','nullDepth','tables')})
        view('compare','drift')
        view('compare','masking',language='en',width=1004,height=675)
        view('compare','groupDelay',language='zh',width=1210,height=804)
        select('.build/room/已知混响.wav')
        run('measure',method='impulse',duration=1.5,temperatureC=24,widthM=3.3,lengthM=5.1,heightM=2.8)
        view('measurement','waterfall')
        view('measurement','octaves',width=991,height=653)
        run('correction',responsePath=str(Path('.build/room/headphones.csv').absolute()),bands=6,headphones=True,maxBoost=3.5,targetTilt=-.4)
        view('measurement','eqPreview',width=1250,height=780)
        c.call('dsp',action='applyEq')
        c.call('dsp',action='set',parameters=dict(bypass=False,dc=True,compress=True))
        select('.build/queue-data/voice and synth.wav')
        run('nodes',duration=7.4,fft=8192)
        view('dsp','nodes')
        surface('tools',action='closeTools',skip=True,delay=260)
        view('ai','queue')
        print('Finished native UI inspection')
finally:
    if p.poll() is None:
        (root/'qa.json').write_text(json.dumps(dict(action='end')))
        try:p.wait(timeout=10)
        except subprocess.TimeoutExpired:p.kill()
    log.close()

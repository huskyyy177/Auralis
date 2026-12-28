"""One analytic stereo pair, known time law and isolated right-channel error.
Exercise MCP sample access, residual spectrogram and float WAV on the same pair.
"""
from pathlib import Path
import sys
import numpy as np
from scipy.io.wavfile import read, write
from mcp_client import Client

root=Path(sys.argv[2]).absolute()
root.mkdir(parents=True,exist_ok=False)
fs=88200
p=np.arange(138739)
a_time=p/fs
b_time=(p-27.875)/(1+96.e-6)/fs
def source(t):
    return np.column_stack((.08*np.sin(2*np.pi*(775*t+1240*t*t))+.15*np.sin(2*np.pi*8613.28125*t),
                            .21*np.sin(2*np.pi*(399*t+295*t*t))))
def residual(t):
    return -.006*np.sin(2*np.pi*4134.375*t)
x=source(a_time)
y=source(b_time)
y[:,1]-=residual(b_time)
y*=-1
write(root/'chirps.wav',fs,x.astype('float32'))
write(root/'clock.wav',fs,y.astype('float32'))

with Client(sys.argv[1],root,standalone=True) as c:
    def run(op,**params):return c.wait(c.call(op,**params))
    for label,file in [('A','chirps'),('B','clock')]:
        run('open',paths=[str(root/(file+'.wav'))],destination=label)
    ticket=run('compare',auto=False,offset=27.875/fs,ppm=96,polarity='invert',match=False)['ticket']
    result=c.call('report',source='compare',ticket=ticket)
    print('Overlap',result['comparedFrames'],'masking bands',result['tables']['masking'])
    first=round(fs*result['begin'])
    k=32315
    probe=run('samples',source='compare',ticket=ticket,frame=k,frames=6144)
    data=c.call('report',source='samples',table='pcm',ticket=probe['ticket'],offset=3832,limit=400)
    assert data['nextOffset']==4232 and data['columns']==['aL','aR','bL','bR','deltaL','deltaR']
    r=np.array(data['rows'])
    at=k+data['offset']
    assert np.max(np.abs(r[:,4]))<1.e-6
    assert np.max(np.abs(r[:,5]-residual(a_time[at:at+len(r)])))<1.e-6
    assert np.max(np.abs(r[:,:2]-x[at:at+len(r)]))<3.e-8
    block=c.call('series',source='compare',name='wave',limit=1,ticket=ticket)
    assert len(block['columns'])==len(block['rows'][0])==12
    bin192=c.call('series',source='compare',name='spectrum',offset=192,limit=1,ticket=ticket)['rows'][0]
    heat=c.call('series',source='compare',name='heat',column=5,limit=320,ticket=ticket)
    strongest=max(heat['rows'],key=lambda item:item['db'])
    print('Bin & heat',bin192,strongest)
    assert abs(bin192['hz']-4134.375)<1.e-6 and abs(strongest['hz']/bin192['hz']-1.)<.015
    saved=run('export',source='residual',ticket=ticket)
    rate,z=read(saved['path'])
    assert rate==fs and len(z)==saved['frames']==result['comparedFrames'] and z.dtype==np.float32
    assert saved['bytes']==8*len(z)+44 and saved['sourceTicket']==ticket
    assert np.array_equal(z[at-first:at-first+len(r)],r[:,4:])
    print('Max error in delta WAV',np.max(np.abs(z[:,1]-residual(a_time[first:first+len(z)]))))
    assert np.max(np.abs(z[:,1]-residual(a_time[first:first+len(z)])))<1.e-6
    # Short 5.1 window, with a different octave in each channel. Its spectral
    # window ends inside a decoder block and must still represent all channels.
    hz=192000
    frequencies=[500.,1000.,2000.,4000.,8000.,16000.]
    raw=np.column_stack([.02*(i+1)*np.sin(2*np.pi*f*np.arange(3384)/hz) for i,f in enumerate(frequencies)]).astype('float32')
    write(root/'short-six.wav',hz,raw)
    run('open',paths=[str(root/'short-six.wav')])
    q=run('samples',source='track',frames=100,frame=3311)
    rawpage=c.call('report',source='samples',table='pcm',limit=100,ticket=q['ticket'])
    assert np.array_equal(rawpage['rows'],raw[3311:])
    report=run('analyze',analysisFft=2048)
    bands=c.call('report',source='track',table='channelBands',ticket=report['ticket'],limit=128)['rows']
    peaks=[max([r for r in bands if r['channel']==ch],key=lambda r:r['bandPercent']) for ch in range(1,7)]
    print('Band peaks',[(r['name'],r['hz'],round(r['bandPercent'],3)) for r in peaks])
    assert [r['hz'] for r in peaks]==frequencies
    try:c.call('export',source='alignedB',ticket=probe['ticket'])
    except RuntimeError as err:assert 'ticket' in str(err)
    else:raise AssertionError('Mismatched ticket accepted')

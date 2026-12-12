"""Compare actual game camera readings with the independent engine event trace."""
import json
import math
import sys
from pathlib import Path

def read(path):
    return json.loads(path.read_text(encoding='utf-8-sig'))

def check(path):
    observations = read(path / 'readings.json')
    trace = read(path / 'trace.json')['activityEvents']
    states = {v['label']:v for v in observations if 'label' in v}
    caps = next(v['result'] for v in observations if v.get('params',{}).get('action')=='capabilities')
    host = caps['devbenchBuild']
    for label, state in states.items():
        assert state['host'] == host and state['controls'] and not state['held'], label
    for v in observations:
        if 'result' in v:
            assert v['result']['ok'], v.get('params')
            if 'pid' in caps:
                assert v['result']['pid']==caps['pid']
            else:
                assert 'pid' not in v['result'] and v['result']['devbenchBuild']==host
    def camera(label):
        return states[label]['camera']
    def delta(a,b,k):
        return math.degrees(math.remainder(camera(b)[k] - camera(a)[k],2*math.pi))
    yaw=delta('before-look','look-x','camYaw')
    pitch=delta('look-x','look-y','camPitch')
    assert abs(yaw)>2 and abs(pitch)>1,(yaw,pitch)
    assert abs(delta('before-look','look-inverse','camYaw'))<1.5
    assert abs(delta('before-look','look-inverse','camPitch'))<1.5
    zoom=[camera(k)['thirdPersonState']['currentZoomOffset'] for k in ('before-wheel','wheel--3','wheel-3')]
    assert zoom[1]>zoom[0]+0.1 and abs(zoom[2]-zoom[0])<0.01,zoom
    events=[e for e in trace if e.get('device')=='mouse']
    look=[e for e in events if e.get('userEvent')=='Look']
    assert len(look)>=3
    assert sum(e.get('userEvent')=='Zoom Out' for e in events)>=3
    assert sum(e.get('userEvent')=='Zoom In' for e in events)>=3
    assert 'TweenMenu' in states['tab-to-tween']['menus']
    assert 'InventoryMenu' in states['click-inventory']['menus']
    summary={'host':host, 'keyboardReady':states['loaded']['keyboard'], 'controlsReady':caps['ready'],
             'yawDegrees':round(yaw,2),'pitchDegrees':round(pitch,2),'zoom':[round(z,4) for z in zoom],
             'lookRecords':len(look),'finalHeld':observations[-1].get('result',{}).get('held')}
    if host==14100:
        assert not states['loaded']['keyboard']
        assert camera('pov-F')['pov']=='first' and camera('third-restored')['pov']=='third'
        assert abs(delta('pov-F','first-look','camYaw'))>2 and abs(delta('pov-F','first-look','camPitch'))>1
        assert all(any(e.get('userEvent')==k for e in events) for k in ('NextPage','PrevPage'))
        assert len([v for v in observations if 'bridge' in v])==2
        assert any('wsl' in v for v in observations)
        assert any(e.get('userEvent')=='Strafe Right' for e in trace)
        assert any(e.get('userEvent')=='Forward' for e in trace)
        if 'pid' in caps:
            positions=[v['result']['state']['player']['position'] for v in observations if 'state' in v.get('result',{})]
            assert max(math.dist(positions[0],p) for p in positions)>20
        else:
            assert max(v.get('distanceFromStart',0) for v in observations)>20
        drag=next(e['frame'] for e in events if e.get('userEvent')=='Click' and e['state']=='down')
        end=next(e['frame'] for e in events if e.get('userEvent')=='Click' and e['state']=='up')
        assert sum(drag<e['frame']<end and e.get('userEvent')=='Cursor' for e in events)>=8
    elif host==14000:
        assert states['loaded']['keyboard']
        moves = [v['results'] for v in observations if v.get('inventory')][-3:]
        assert len(moves)==3 and all(v[:2]==[920,250] for v in moves)
        assert [v[-2:] for v in moves]==[[5,0],[11,6],[5,0]]
        assert 'TweenMenu' in states['native-tab']['menus'] and 'TweenMenu' not in states['native-closed']['menus']
        up=next(i for i,v in enumerate(observations) if v.get('params',{}).get('key')=='w')
        assert observations[up]['result']['held']==[17] and observations[up+1]['result']['held']==[]
        reset=next(i for i,v in enumerate(observations) if v.get('params',{}).get('action')=='releaseAll')
        assert observations[reset-1]['result']['held']==[42] and observations[reset]['result']['held']==[]
        assert any('wsl' in v for v in observations)
        summary['scroll']=[v[-1] for v in moves]
    else:
        raise ValueError('This test fixture covers 14000/14100')
    assert summary['finalHeld']==[]
    print(json.dumps(summary,ensure_ascii=False))

if __name__=='__main__':
    if not __debug__:
        raise SystemExit('Run without -O')
    fixtures=Path(__file__).resolve().parent / 'fixtures'
    for arg in sys.argv[1:] or [fixtures/'140', fixtures/'141']:
        check(Path(arg))

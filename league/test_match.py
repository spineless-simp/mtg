"""Exercise the same SDL decision panel and HTTP adapter used by the launcher."""
from pathlib import Path
import os, subprocess, tempfile, time
import launch
from test_native import Group


def run(folder):
    group=Group(folder)
    try:
        group.start()
        group.automatic(1,('commander',True))
        last=0
        seen=set()
        paid=False
        checked=False
        for step in range(400):
            v=group.wait_for(0,lambda v:v.get('engine') in ('Ready','Finished') and v['sequence']>last)
            last=v['sequence']
            if v['engine']=='Finished':
                assert v['result'] and 'SELECT' in seen
                print('PASS native Commander finish',v['result'],last-1,'responses',sorted(seen),flush=True)
                return
            q=v['prompt']
            typ=q['type']
            seen.add(typ)
            idx=0
            if step==0:
                for i,seat in enumerate(v['seats']):
                    assert seat['commanders']==[dict(seat=i,ordinal=0,plays=0,tax=0,damage=[])]
                group.send(0,'key v')  # Expanded actions for indexed input.
                group.send(0,'click 1410 535')
                if os.getenv('COMMANDER_CAPTURE'):
                    group.send(0,'capture '+os.environ['COMMANDER_CAPTURE'])
                group.send(0,'click 1550 535')
                group.send(0,'click 1410 535')
                group.send(0,'previewDisconnect')
                group.send(0,'read')
                group.start()
                time.sleep(.15)
                group.send(0,'click 1100 34')
                restored=group.wait_for(0,lambda p:p.get('prompt') is not None)
                assert restored==v
                print('PASS native reconnect across server restart with pending choice',flush=True)
            if typ=='ASK' and 'ulligan' in q['message']:idx=1
            if typ=='SELECT' and not paid and 'Play spells' in q['message']:
                idx=next((j for j,name in enumerate(q['options']) if name.startswith('Rat Colony')),0)
                if not idx:
                    idx=next((j for j,name in enumerate(q['options']) if name.startswith('Swamp') and q['links'][j] in {c['id'] for c in v['hand']}),0)
                if os.getenv('CAPTURE'):
                    group.send(0,'capture '+os.environ['CAPTURE'])
            if typ=='PLAY_MANA':
                if not checked and any(c['tapped'] for c in v['seats'][0]['board']):
                    group.send(0,'read')
                    time.sleep(.25)
                    group.send(0,'tapCheck')
                    for width in (1280,2000,1600):
                        assert abs(group.send(0,'scale '+str(width))['scale']-width/1600)<.001
                        if os.getenv('CAPTURE'):
                            group.send(0,'capture '+os.environ['CAPTURE']+f'.{width}.png')
                    checked=True
                    print('PASS rigid tap, rotated hit test, readable payment actions, 80/125/100% resize',flush=True)
                paid=True
                idx=next((j for j,s in enumerate(q['options']) if s.startswith('Spend')),0)
            if idx>=6:
                for _ in range(idx//6):group.send(0,'click 1530 430')
            group.send(0,'click 1330 '+str(166+(idx%6)*43))
        raise AssertionError('result missing')
    finally:
        if group.provider:group.provider.close()
        for p,_ in group.windows:
            p.stdin.close()
            p.wait(timeout=5)
        launch.stop(group.server)


if __name__=='__main__':
    with tempfile.TemporaryDirectory() as tmp:
        flags=subprocess.check_output(['pkg-config','--libs','--cflags','sdl3','sdl3-ttf','libcurl','jsoncpp'],text=True).split()
        subprocess.run(['g++','-std=c++20',launch.HERE/'native_driver.cpp','-o',Path(tmp)/'driver',*flags,'-pthread'],check=True)
        run(Path(tmp))

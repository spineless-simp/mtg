"""Play a land and cast a creature by pointer, using real payment prompts."""
import os, subprocess, tempfile, time
from pathlib import Path
from test_native import Group
import launch

def run(folder):
    g=Group(folder)
    try:
        g.start()
        from unittest.mock import patch
        # Fixed shuffle only in this automated regression test.
        with patch('engine.secrets.randbits',return_value=5):
            g.automatic(1,('tabletop',False))
        def send(op='read'):return g.send(0,op)
        def wait(test):
            return g.wait_for(0,lambda v: v.get('engine')=='Ready' and 'prompt' in v and test(v))
        def next_prompt(v):
            return wait(lambda p:p['sequence']>v['sequence'])
        def capture(name):
            if prefix:=os.getenv('CAPTURE'):
                time.sleep(.3)
                send('capture '+prefix+name+'.png')
        def pointer(id, dest=None):
            send()
            time.sleep(.24)
            x,y=send()['positions'][id]
            send(f'drag {x} {y} {dest}' if dest else f'click {x} {y}')
        v=wait(lambda v:v['prompt']['type']=='ASK')
        assert all(not p['board'] and p['life']==20 for p in v['seats'])
        send('key f')
        wait(lambda p:p['priority']['full'])
        capture('keep')
        send('click 855 327')
        v=next_prompt(v)
        assert all(not p['board'] for p in v['seats']) and v['active']==0
        assert 'responseUntil' not in v and len(v['hand'])==7
        def advance(v,test):
            for _ in range(90):
                if test(v):return v
                if v['prompt']['type']=='ASK' and 'Pass anyway' in v['prompt']['message']:
                    send('click 1330 166')
                    v=next_prompt(v)
                    continue
                assert v['prompt']['options'][0] in ('Pass priority','Done'),v['prompt']
                send('key d' if v['priority']['pass'] else 'key r')
                v=next_prompt(v)
            raise AssertionError('step not reached')
        def main(v):return v['active']==0 and 'precombat main' in v['phase']
        def card(v,name):return next(c['id'] for c in v['hand'] if c['name']==name)
        def play(v,id):
            pointer(id,'600 500')
            return next_prompt(v)
        assert v['phase']=='upkeep'
        pointer(card(v,'Swamp'),'650 480')
        time.sleep(.2)
        assert send()['view']['sequence']==v['sequence']
        opening={c['id'] for c in v['hand']}
        send('key d')
        v=next_prompt(v)
        assert v['phase']=='draw step' and len(v['hand'])==8
        assert set(send()['drawn']) == {c['id'] for c in v['hand']} - opening
        capture('draw')
        land=card(v,'Swamp')
        pointer(land,'1500 650')
        time.sleep(.2)
        assert send()['view']['sequence']==v['sequence']
        # No extra pass between drawing and dragging the land.
        draw_sequence=v['sequence']
        pointer(land,'650 480')
        v=wait(lambda p:p['sequence']>=draw_sequence+2)
        assert main(v) and len(v['hand'])==7
        capture('land')
        print('PASS upkeep waits, draw step land drag enters Main 1 with the exact Swamp',flush=True)
        assert [c['id'] for c in v['seats'][0]['board']]==[land]
        v=advance(v,lambda v:v['active']!=0)
        assert 'responseUntil' not in v
        pointer(land)
        v=next_prompt(v)
        assert v['seats'][0]['mana']['B']==1
        v=play(v,card(v,'Dark Ritual'))
        assert v['stack'] and 'responseUntil' not in v and v['priority']['pass']
        capture('stack')
        send('repeat _')
        time.sleep(.25)
        assert send()['view']['sequence']==v['sequence']
        send('key _')
        v=next_prompt(v)
        assert not v['stack'] and v['seats'][0]['mana']['B']==3
        v=advance(v,lambda p:p['active']==0 and p['phase']=='draw step')
        assert land in send()['untapped']
        assert not next(c for c in v['seats'][0]['board'] if c['id']==land)['tapped']
        assert all(e['seat']==0 for e in v['plays'] if e['kind']=='draw')
        print('PASS native exact draw identity, untap cue and orientation',flush=True)
        land2=card(v,'Swamp')
        draw_sequence=v['sequence']
        pointer(land2)
        v=wait(lambda p:p['sequence']>=draw_sequence+2)
        assert main(v) and any(c['id']==land2 for c in v['seats'][0]['board'])
        for i,source in enumerate((land2,land),1):
            pointer(source)
            v=next_prompt(v)
            assert v['seats'][0]['mana']['B']==i
            assert any(c['id']==source and c['tapped'] for c in v['seats'][0]['board'])
        # Untap by clicking the tapped Swamp directly, then tap again and test [U].
        pointer(land)
        v=next_prompt(v)
        assert v['seats'][0]['mana']['B']==1
        assert any(c['id']==land and not c['tapped'] for c in v['seats'][0]['board'])
        pointer(land)
        v=next_prompt(v)
        assert v['seats'][0]['mana']['B']==2
        assert any(c['id']==land and c['tapped'] for c in v['seats'][0]['board'])
        send('key u')
        v=next_prompt(v)
        assert v['seats'][0]['mana']['B']==1
        assert any(c['id']==land and not c['tapped'] for c in v['seats'][0]['board'])
        pointer(land)
        v=next_prompt(v)
        assert v['seats'][0]['mana']['B']==2
        capture('tapped')
        creature=next(c['id'] for c in v['hand'] if c['name'] in ('Walking Corpse','Child of Night','Vampire Interloper'))
        before=v['sequence']
        v=play(v,creature)
        assert v['sequence']==before+1 and v['prompt']['type']=='SELECT' and v['stack']
        assert v['seats'][0]['mana']['B']==0
        assert not any(o.startswith('Untap ') for o in v['prompt']['options'])
        send('click 980 320')
        v=next_prompt(v)
        assert any(c['id']==creature for c in v['seats'][0]['board'])
        capture('played')
        print('PASS empty start, invalid drop, untimed instant, repeat ignored, two pre-tapped Swamps, direct cast and resolution')
        return True
    finally:
        if g.provider:g.provider.close()
        for p,_ in g.windows:
            p.stdin.close()
            p.wait(timeout=5)
        launch.stop(g.server)

if __name__=='__main__':
    import shutil
    with tempfile.TemporaryDirectory() as tmp:
        exe=Path(tmp)/'driver'
        flags=subprocess.check_output(['pkg-config','--libs','--cflags','sdl3','sdl3-ttf','libcurl','jsoncpp'],text=True).split()
        subprocess.run(['g++','-std=c++20',launch.HERE/'native_driver.cpp','-o',exe,*flags,'-pthread'],check=True)
        run(Path(tmp))

"""Drive the actual solo priority playtest via the native SDL event loop."""
from pathlib import Path
import os
import subprocess
import tempfile
import time
import launch
from test_native import Group


def run(folder, combat=False):
    g = Group(folder)
    try:
        g.start()
        g.automatic(1, ('priority', False))
        def send(op='read'):
            return g.send(0, op)
        def wait(predicate):
            return g.wait_for(0, lambda v: v.get('engine') == 'Ready' and 'prompt' in v and predicate(v))
        def act(v, command):
            send(command)
            return wait(lambda w: w['sequence'] > v['sequence'])
        def use(v, name, cards, drag=False):
            cid = next(c['id'] for c in cards if c['name'] == name and c['id'] in v['prompt']['links'])
            time.sleep(.3)
            x, y = send()['positions'][cid]
            return act(v, f'drag {x} {y} 480 490' if drag else f'click {x} {y}')
        def capture(label):
            if prefix := os.getenv('CAPTURE'):
                send(f'capture {prefix}{label}.png')
        v = wait(lambda w: w['prompt']['type'] == 'ASK')
        if not combat:
            send('click 255 47')
            wait(lambda w: 'upkeep' in w['priority']['stops'])
        v = act(v, 'click 855 327')
        assert v['phase'] == ('precombat main step' if combat else 'upkeep')
        send('click 625 47')
        v = wait(lambda w: 'blockers' in w['priority']['stops'])
        if combat:
            rat = next(c for c in v['seats'][0]['board'] if c['name'] == 'Rat Colony')
            time.sleep(.25)
            x, y = send()['positions'][rat['id']]
            send(f'drag {x} {y} 310 170')
            v = wait(lambda w: w['combat'] and w['prompt'].get('options', [None])[0] == 'Done')
            v = act(v, 'key r')
            assert v['priority']['point'] == 'blockers' and v['priority']['pass'], v['prompt']
            assert not v['priority']['stops'] and v['combat'][0]['blockers']
            capture('blocks')
            print('PASS native Main 1 drag-to-attack, auto-pass empty steps, bot blocks, requested priority before damage')
            return
        v = act(v, 'click 290 17')
        assert v['phase'] == 'precombat main step'
        capture('main')
        v = use(v, 'Dark Ritual', v['hand'], True)
        assert v['prompt']['type'] == 'PLAY_MANA'
        send('key _')
        time.sleep(.2)
        assert send()['view']['sequence'] == v['sequence']
        v = use(v, 'Swamp', v['seats'][0]['board'])
        assert [c['controller'] for c in v['stack']] == [1, 0] and v['priority']['pass']
        capture('response')
        v = act(v, 'key p')
        assert not v['stack'] and v['seats'][0]['mana']['B'] == 3
        assert 'blockers' in v['priority']['stops']
        print('PASS native one-use stop, Go to Main 1, direct Ritual, payment guard, bot response and Pass these')
    finally:
        if g.provider:
            g.provider.close()
        for proc, _ in g.windows:
            proc.stdin.close()
            proc.wait(timeout=5)
        launch.stop(g.server)


if __name__ == '__main__':
    with tempfile.TemporaryDirectory() as tmp:
        flags = subprocess.check_output(['pkg-config','--libs','--cflags','sdl3','sdl3-ttf','libcurl','jsoncpp'],text=True).split()
        subprocess.run(['g++','-std=c++20',launch.HERE/'native_driver.cpp','-o',Path(tmp)/'driver',*flags,'-pthread'],check=True)
        run(Path(tmp))
        with tempfile.TemporaryDirectory() as other:
            (Path(other)/'driver').symlink_to(Path(tmp)/'driver')
            run(Path(other), combat=True)

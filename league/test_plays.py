"""Real solo game over TLS, including turns completed between UI frames."""
import os
from pathlib import Path
import subprocess
import tempfile
import time
from unittest.mock import patch

import launch
from test_native import Group


def exercise(folder):
    group = Group(folder)
    try:
        group.start()
        with patch('engine.secrets.randbits', return_value=4):
            group.automatic(1, ('tabletop', False))

        def send(op='read'):
            return group.send(0, op)

        def advance(v, op):
            send(op)
            return group.wait_for(0, lambda p: p.get('sequence', 0) > v['sequence']
                                  and p.get('engine') == 'Ready' and 'prompt' in p)

        v = group.wait_for(0, lambda p: 'prompt' in p)
        opening = {c['id'] for c in v['hand']}
        v = advance(v, 'click 855 327')
        assert len(v['hand']) == 8 and v['phase'] == 'precombat main step'
        assert set(send()['drawn']) == {c['id'] for c in v['hand']} - opening
        time.sleep(.35)
        swamp = next(c['id'] for c in v['hand'] if c['name'] == 'Swamp' and c['id'] in opening)
        x, y = send()['positions'][swamp]
        v = advance(v, f'click {x} {y}')
        assert len(v['hand']) == 7
        send('key e')
        acting = group.wait_for(0, lambda p: p.get('actor', 0) >= 1 and p.get('engine') == 'Resolving'
                                and 'prompt' not in p)
        bot_turn = acting['turn']
        send('key h')
        held = group.wait_for(0, lambda p: p.get('engine') == 'Ready' and 'prompt' in p)
        assert held['turn'] == bot_turn and held['priority']['ack'].startswith('hold:'), held
        op = 'key _' if held['stack'] else 'key e'
        v = advance(held, op)
        while v['turn'] % 3 != 1 or v['phase'] == 'upkeep':
            v = advance(v, 'key _' if v['stack'] else 'key e')
        plays = [e for e in v['plays'] if e['seat'] != 0]
        assert [e['kind'] for e in plays[:2]] == ['land', 'cast'], plays
        assert plays[0]['card']['name'] == 'Swamp' and plays[0]['seat'] == plays[1]['seat']
        assert send()['playCount'] >= 2
        send('click 1380 535')
        assert send()['playPaused']
        time.sleep(2.1)
        assert send()['playCount'] >= 2
        send('click 1460 535')
        assert send()['playPaused']
        if prefix := os.getenv('CAPTURE'):
            send('capture '+prefix+'opponent.png')
        assert v['priority']['pass']
        after = advance(v, 'key _')
        assert after['sequence'] > v['sequence']
        send('click 1545 535')
        assert send()['playCount'] == 0
        print('PASS assisted draw, ordered bot land and cast, Pause/Next/Skip and live pass during playback')
    finally:
        if group.provider:
            group.provider.close()
        for proc, _ in group.windows:
            proc.stdin.close()
            proc.wait(timeout=5)
        launch.stop(group.server)


if __name__ == '__main__':
    with tempfile.TemporaryDirectory() as tmp:
        flags = subprocess.check_output(['pkg-config','--libs','--cflags','sdl3','sdl3-ttf','libcurl','jsoncpp'],text=True).split()
        subprocess.run(['g++','-std=c++20',launch.HERE/'native_driver.cpp','-o',Path(tmp)/'driver',*flags,'-pthread'],check=True)
        exercise(Path(tmp))

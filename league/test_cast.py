"""Exercise manual mana payment and commander casting via the native SDL panel."""
from pathlib import Path
import os, shutil, subprocess, tempfile
import launch
from test_native import Group


def run(folder, attempt=1):
    group = Group(folder)
    capture = os.getenv('CAPTURE')
    try:
        group.start()
        group.automatic(1, ('commander', True))
        last = 0
        played_land = False
        cast_started = False
        saw_mana = False
        captured_pay = False
        saw_stack = False
        for _ in range(400):
            v = group.wait_for(0, lambda v: v.get('engine') in ('Ready', 'Finished') and v['sequence'] > last)
            last = v['sequence']
            if v['engine'] == 'Finished':
                raise AssertionError(f"unexpected game finish: {v.get('result')}")
            if saw_stack and not v['stack']:
                assert any((c.get('name') or '').startswith('Seizan') for c in v['seats'][0]['board']), v['seats'][0]['board']
                assert v['seats'][0]['commanders'][0]['tax'] == 2, v['seats'][0]['commanders']
                if capture:
                    group.send(0, f'capture {capture}-resolved.png')
                print('PASS native Commander cast', flush=True)
                return True
            q = v['prompt']
            typ = q['type']
            idx = 0
            if typ == 'ASK' and 'ulligan' in q['message']:
                group.send(0,'key v')  # Expanded actions for indexed input.
                group.send(0,'key f')
                group.wait_for(0,lambda v:v['priority']['full'])
                idx = 1
            elif typ == 'SELECT' and saw_mana and not saw_stack:
                assert any((c.get('name') or '').startswith('Seizan') for c in v['stack']), v['stack']
                if capture:
                    group.send(0, f'capture {capture}-stack.png')
                saw_stack = True
            elif typ == 'SELECT' and not cast_started and 'Play spells' in q['message']:
                if not played_land:
                    hand_ids = {c['id'] for c in v['hand']}
                    swamp = next(
                        (j for j, name in enumerate(q['options'])
                         if name.startswith('Swamp') and q['links'][j] in hand_ids),
                        None,
                    )
                    if swamp is None:
                        print(f'attempt {attempt}: no Swamp in hand, retrying', flush=True)
                        return False
                    idx = swamp
                    played_land = True
                else:
                    seizan = next((j for j, name in enumerate(q['options']) if name.startswith('Seizan')), None)
                    assert seizan is not None, q['options']
                    idx = seizan
                    cast_started = True
            elif typ == 'PLAY_MANA':
                if capture and not captured_pay and any(c['tapped'] for c in v['seats'][0]['board']):
                    group.send(0, f'capture {capture}-pay.png')
                    captured_pay = True
                saw_mana = True
                idx = next((j for j, s in enumerate(q['options']) if s.startswith('Spend')), None)
                if idx is None:
                    idx = next((j for j, s in enumerate(q['options']) if s.startswith('Swamp')), None)
                assert idx is not None, q['options']
            if idx >= 6:
                for _ in range(idx // 6):
                    group.send(0, 'click 1530 430')
            group.send(0, 'click 1330 ' + str(166 + (idx % 6) * 43))
        raise AssertionError('cast did not complete')
    finally:
        if group.provider:
            group.provider.close()
        for p, _ in group.windows:
            p.stdin.close()
            p.wait(timeout=5)
        launch.stop(group.server)


if __name__ == '__main__':
    with tempfile.TemporaryDirectory() as build:
        flags = subprocess.check_output(['pkg-config', '--libs', '--cflags', 'sdl3', 'sdl3-ttf', 'libcurl', 'jsoncpp'], text=True).split()
        subprocess.run(['g++', '-std=c++20', launch.HERE / 'native_driver.cpp', '-o', Path(build) / 'driver', *flags, '-pthread'], check=True)
        for attempt in range(1, 5):
            with tempfile.TemporaryDirectory() as tmp:
                shutil.copy2(Path(build) / 'driver', Path(tmp) / 'driver')
                if run(Path(tmp), attempt):
                    break
        else:
            raise AssertionError('no Swamp in hand in first main after 4 attempts')

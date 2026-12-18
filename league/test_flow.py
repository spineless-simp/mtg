"""Manual priority and combat steps stay open until the player advances."""
from pathlib import Path
import subprocess
import tempfile
import time
import launch
from test_native import Group





def click_choice(group, idx):
    """Click choice idx in the SDL decision panel, paging if needed."""
    if idx >= 6:
        for _ in range(idx // 6):
            group.send(0, 'click 1530 430')
    group.send(0, f'click 1330 {166 + (idx % 6) * 43}')


def is_own_upkeep_select(v):
    """Return True when v represents seat 0's own upkeep SELECT prompt."""
    q = v.get('prompt') or {}
    if q.get('type') != 'SELECT':
        return False
    msg = (q.get('message') or '').lower()
    if 'play spells' in msg or 'select attackers' in msg:
        return False
    if 'opponent' in msg or 'seat 1' in msg or 'player 1' in msg:
        return False
    for key in ('activeSeat', 'active_seat', 'active', 'activePlayer'):
        val = v.get(key)
        if isinstance(val, int) and not isinstance(val, bool) and val != 0:
            return False
    seats = v.get('seats')
    if isinstance(seats, list) and seats and isinstance(seats[0], dict):
        if seats[0].get('active') is False:
            return False
    step_val = v.get('step') or v.get('phase')
    if isinstance(step_val, str) and step_val:
        return 'upkeep' in step_val.lower()
    if 'upkeep' in msg:
        return True
    return not any(word in msg for word in ('draw', 'main', 'combat', 'end', 'attack', 'block'))


def poll_until(group, min_seq, match_fn, label, timeout=15.0):
    """Poll SDL state conservatively until Ready prompt after min_seq matches."""
    deadline = time.monotonic() + timeout
    while True:
        group.send(0, 'read')
        v = group.wait_for(0, lambda p: p.get('engine') in ('Ready', 'Finished'))
        assert v['engine'] == 'Ready', f'unexpected engine state while waiting for {label}'
        q = v.get('prompt') or {}
        if v['sequence'] > min_seq and match_fn(q):
            return v
        if v['sequence'] > min_seq:
            assert q['options'][0]=='Pass priority', (label,q)
            assert 'responseUntil' not in v
            min_seq=v['sequence']
            click_choice(group,0)
        assert time.monotonic() < deadline, f'timed out waiting for {label}'
        time.sleep(0.1)


def assert_stays_stopped(group, expected_seq, match_fn, label, polls=4):
    """Poll multiple times to verify SDL remains stopped at the expected prompt."""
    for _ in range(polls):
        time.sleep(0.1)
        group.send(0, 'read')
        v = group.wait_for(0, lambda p: p.get('engine') in ('Ready', 'Finished'))
        assert v['engine'] == 'Ready', f'unexpected engine state while polling {label}'
        assert v['sequence'] == expected_seq, f'sequence changed while stopped at {label}'
        assert match_fn(v.get('prompt') or {}), f'prompt changed while stopped at {label}'


def run(folder):
    group = Group(folder)
    try:
        group.start()
        group.automatic(1, ('commander', True))
        last = 0

        v = group.wait_for(0, lambda p: p.get('engine') in ('Ready', 'Finished') and p['sequence'] > last)
        assert v['engine'] == 'Ready'
        last = v['sequence']
        q = v['prompt']
        assert q['type'] == 'ASK' and 'ulligan' in q['message']
        group.send(0,'key v')  # Expanded actions for indexed input.

        group.send(0,'key f')
        group.wait_for(0,lambda v:v['priority']['full'])
        click_choice(group, 1)

        deadline = time.monotonic() + 20.0
        while True:
            assert time.monotonic() < deadline, 'timed out waiting for own upkeep SELECT'
            v = group.wait_for(0, lambda p: p.get('engine') in ('Ready', 'Finished') and p['sequence'] > last)
            last = v['sequence']
            assert v['engine'] == 'Ready'
            if is_own_upkeep_select(v):
                break
            q = v['prompt']
            assert not (q['type'] == 'SELECT' and 'Play spells' in q['message']), 'reached Play spells before own upkeep'
            click_choice(group, 0)

        upkeep_seq = last
        assert 'responseUntil' not in v
        assert_stays_stopped(group, last, lambda q:q['type']=='SELECT','upkeep',polls=52)
        click_choice(group,0)

        is_play_spells = lambda pr: pr.get('type') == 'SELECT' and 'Play spells' in (pr.get('message') or '')
        v = poll_until(group, upkeep_seq, is_play_spells, 'Play spells')
        precombat_seq = v['sequence']
        assert_stays_stopped(group, precombat_seq, is_play_spells, 'Play spells', polls=5)

        options = (v.get('prompt') or {}).get('options') or []
        pass_idx = next((j for j, opt in enumerate(options) if 'pass' in opt.lower()), 0)
        click_choice(group, pass_idx)

        is_attackers = lambda pr: pr.get('type') == 'SELECT' and 'Select attackers' in (pr.get('message') or '')
        v = poll_until(group, precombat_seq, is_attackers, 'Select attackers')
        attackers_seq = v['sequence']
        assert_stays_stopped(group, attackers_seq, is_attackers, 'Select attackers', polls=3)

        click_choice(group, 1)
        target=group.wait_for(0,lambda p:p.get('sequence',0)>attackers_seq and 'prompt' in p)
        if target['prompt']['type']=='PICK_TARGET':
            click_choice(group,0)
            target=poll_until(group,target['sequence'],is_attackers,'finish attacks')
        assert is_attackers(target['prompt']) and target['combat']
        click_choice(group,0)
        main2=poll_until(group,target['sequence'],is_play_spells,'second main')
        assert 'postcombat' in main2['phase']
        print('PASS manual upkeep beyond five seconds, draw, main, attack, combat steps and second main')
    finally:
        if group.provider:
            group.provider.close()
        for p, _ in group.windows:
            p.stdin.close()
            p.wait(timeout=10)
        launch.stop(group.server)


if __name__ == '__main__':
    with tempfile.TemporaryDirectory() as tmp:
        flags = subprocess.check_output(
            ['pkg-config', '--libs', '--cflags', 'sdl3', 'sdl3-ttf', 'libcurl', 'jsoncpp'],
            text=True,
            timeout=30,
        ).split()
        subprocess.run(
            ['g++', '-std=c++20', launch.HERE / 'native_driver.cpp', '-o', Path(tmp) / 'driver', *flags, '-pthread'],
            check=True,
            timeout=60,
        )
        run(Path(tmp))

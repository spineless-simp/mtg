"""Integration test for manual combat drag gestures across three native clients."""
from pathlib import Path
import os
import subprocess
import tempfile
import time
import launch
from test_native import Group


OPPONENT_DROP = (310, 170)


def validate_boards(view):
    """Verify all three seats expose board entries with id, name, tapped, and pt."""
    seats = view.get('seats')
    assert isinstance(seats, list) and len(seats) == 3, 'expected three seats'
    for seat in seats:
        board = seat.get('board')
        assert isinstance(board, list), 'missing seat board'
        for card in board:
            assert {'id', 'name', 'tapped', 'pt'} <= card.keys(), 'missing board card fields'


def drag_cmd(src_pos, dst_pos):
    """Format a driver drag command from two [x, y] coordinates."""
    return f'drag {int(round(src_pos[0]))} {int(round(src_pos[1]))} {int(round(dst_pos[0]))} {int(round(dst_pos[1]))}'


def run(folder):
    """Run a 3-player Commander game and exercise manual attack/block drags."""
    group = Group(folder)
    capture = os.getenv('CAPTURE')
    try:
        group.start()
        group.automatic(3, ('commander', True))
        deadline = time.monotonic() + 60.0
        last_seq = [-1, -1, -1]
        passed_main = False
        attacker_seat = None
        opponent_seat = None
        selected_attackers = []
        blocker_dragged = False
        blocker_id = None
        second_attacker_id = None

        while time.monotonic() < deadline:
            acted = False
            for i in range(3):
                state=group.send(i,'read')
                if not state.get('ready'):
                    continue
                v = state.get('view')
                if not isinstance(v, dict):
                    continue
                engine = v.get('engine')
                if engine == 'Finished':
                    raise AssertionError('unexpected game finish')
                if engine != 'Ready':
                    continue
                q = v.get('prompt')
                if not isinstance(q, dict) or not q.get('type'):
                    continue
                if v.get('actor') != i:
                    continue
                seq = v.get('sequence')
                if not isinstance(seq, int) or seq <= last_seq[i]:
                    continue
                last_seq[i] = seq
                acted = True

                typ = q['type']
                msg = q.get('message') or ''
                if typ == 'PICK_TARGET':
                    continue
                if typ == 'ASK' and 'ulligan' in msg:
                    group.send(i, 'click 1330 209')
                    continue
                if not passed_main and typ == 'SELECT' and 'Play spells' in msg:
                    passed_main = True
                    attacker_seat = i
                    opponent_seat = (i + 1) % 3
                    group.send(i, 'key d')
                    continue

                if typ == 'SELECT' and q['options'][0] == 'Pass priority':
                    group.send(i, 'key d')
                    continue
                if typ == 'SELECT' and ('Select attackers' in msg or 'Select blockers' in msg):
                    time.sleep(.25)
                    state=group.send(i,'read')
                positions = state.get('positions') or {}
                validate_boards(v)

                if typ == 'SELECT' and 'Select attackers' in msg:
                    if attacker_seat is None:
                        attacker_seat = i
                        opponent_seat = (i + 1) % 3
                    assert i == attacker_seat, 'unexpected attacker seat'
                    if len(selected_attackers) < 2:
                        board_ids = {c['id'] for c in v['seats'][i]['board']}
                        already = set(selected_attackers)
                        for grp in v.get('combat') or []:
                            for c in grp.get('attackers') or []:
                                already.add(c['id'])
                        cid = next(
                            (
                                link for link in (q.get('links') or [])
                                if isinstance(link, str)
                                and link in positions
                                and link in board_ids
                                and link not in already
                            ),
                            None,
                        )
                        assert cid is not None, 'no eligible attacker in positions and links'
                        selected_attackers.append(cid)
                        group.send(i, drag_cmd(positions[cid], OPPONENT_DROP))
                    else:
                        combat_attackers = [
                            c['id']
                            for grp in (v.get('combat') or [])
                            if grp.get('defender') == opponent_seat
                            for c in (grp.get('attackers') or [])
                        ]
                        assert len(combat_attackers) == 2 and set(combat_attackers) == set(selected_attackers), (
                            'unexpected declared attackers'
                        )
                        group.send(i, 'key r')
                    continue

                if typ == 'SELECT' and 'Select blockers' in msg:
                    assert i == opponent_seat, 'unexpected defender seat'
                    combat = v.get('combat') or []
                    defender_groups = [grp for grp in combat if grp.get('defender') == i]
                    if not blocker_dragged:
                        combat_attackers = [
                            c['id']
                            for grp in defender_groups
                            for c in (grp.get('attackers') or [])
                        ]
                        assert len(combat_attackers) == 2 and set(combat_attackers) == set(selected_attackers), (
                            'missing attackers for defender'
                        )
                        second_attacker_id = combat_attackers[1]
                        assert second_attacker_id in positions, 'second attacker missing from positions'
                        board_ids = {c['id'] for c in v['seats'][i]['board']}
                        blocker_id = next(
                            (
                                link for link in (q.get('links') or [])
                                if isinstance(link, str) and link in positions and link in board_ids
                            ),
                            None,
                        )
                        assert blocker_id is not None, 'no eligible blocker in positions and links'
                        blocker_dragged = True
                        group.send(i, drag_cmd(positions[blocker_id], positions[second_attacker_id]))
                    else:
                        first_attacker_id = next(aid for aid in selected_attackers if aid != second_attacker_id)
                        assert len(defender_groups) == 2, 'expected two combat groups for defender'
                        blocked = [
                            grp for grp in defender_groups
                            if [c['id'] for c in (grp.get('attackers') or [])] == [second_attacker_id]
                        ]
                        unblocked = [
                            grp for grp in defender_groups
                            if [c['id'] for c in (grp.get('attackers') or [])] == [first_attacker_id]
                        ]
                        assert len(blocked) == 1 and len(unblocked) == 1, 'unexpected combat group split'
                        assert [c['id'] for c in (blocked[0].get('blockers') or [])] == [blocker_id], (
                            'blocker not assigned to second attacker group'
                        )
                        assert (unblocked[0].get('blockers') or []) == [], (
                            'unexpected blocker on first attacker group'
                        )
                        if capture:
                            group.send(i, 'capture ' + capture)
                            group.send(i, 'read')

                        assert blocker_id in q['links']
                        x,y=positions[blocker_id]
                        group.send(i,f'click {x} {y}')
                        undone=group.wait_for(i,lambda p:p.get('sequence',0)>seq and 'prompt' in p)
                        assert all(not g['blockers'] for g in undone['combat'])
                        print('PASS native directed attacks, exact blocker assignment and withdrawal', flush=True)
                        return

            if not acted:
                time.sleep(0.05)

        raise AssertionError('timed out waiting for manual combat gestures')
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

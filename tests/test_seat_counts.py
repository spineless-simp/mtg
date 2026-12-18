"""Run PYTHONPATH=league python3 -B tests/test_seat_counts.py from the root.

Exercise the authenticated service, provider, independent deck order and exact
journal replay. Every room and identity lives in a disposable private directory.
"""
from functools import partial
import os
from pathlib import Path
import tempfile
from unittest.mock import patch

import engine
from launch import Denied
from test_engine import TestTable


def must_reject(f):
    try:
        f()
    except Denied:
        return
    raise AssertionError('Server accepted an invalid answer')


def projections(t, n, humans):
    first = t.wait_ready()
    assert first['engine'] == 'Ready' and len(first['seats']) == n
    assert first['humans'] == humans and 0 <= first['actor'] < humans
    views = [first] + [t.view(i) for i in range(1, humans)]
    for i, v in enumerate(views):
        assert v['me'] == i and v['actor'] == first['actor']
        assert (i == v['actor']) == ('prompt' in v)
        assert not {'seed', 'key', 'hashes', 'journal', 'views', 'plans',
                    'responseUntil', 'decision', 'deck'} & v.keys()
        assert v['rev'] == first['rev'] and v['sequence'] == first['sequence']
        assert len(v['hand']) == v['seats'][i]['hand']
        assert len(v['seats']) == n
        for p in v['seats']:
            assert type(p['hand']) is int and type(p['deck']) is int
            assert p['command'] and len(p['commanders']) == 1
            for zone in ('board', 'command', 'discard', 'exile'):
                for card in p[zone]:
                    if card['down']:
                        assert not card['id'] and not card['text']
        own = {c['id'] for c in v['hand']}
        for j, other in enumerate(views):
            if i != j:
                assert own.isdisjoint(c['id'] for c in other['hand'])
    return views


def play_land(t, n, humans):
    # Find a legal option by the actor's private hand ID. Don't assume the
    # starting player, first draw, or even a land in the initial seven.
    for _ in range(120):
        views = projections(t, n, humans)
        actor = views[0]['actor']
        v = views[actor]
        p = v['prompt']
        index = 0
        if p['type'] == 'ASK' and 'ulligan' in p['message']:
            index = p['options'].index('Keep')
        elif p['type'] == 'PICK_TARGET' and v['active'] == -1:
            targets = p['targetSeats']
            if 0 in targets:
                index = targets.index(0)
        elif p['type'] == 'SELECT' and v['active'] == actor:
            lands = {c['id'] for c in v['hand'] if 'Land' in c['type']}
            idx = next((j for j, name in enumerate(p['options'])
                        if p['links'][j] in lands), None)
            if idx is not None:
                old = len(v['seats'][actor]['board'])
                if humans > 1:
                    must_reject(lambda: t.answer((actor+1) % humans, v, idx))
                t.answer(actor, v, idx)
                must_reject(lambda: t.answer(actor, v, idx))
                after = projections(t, n, humans)
                for seat in after:
                    board = seat['seats'][actor]['board']
                    assert len(board) == old + 1 and any('Land' in c['type'] for c in board)
                    assert seat['sequence'] > v['sequence']
                assert p['links'][idx] not in {c['id'] for c in after[actor]['hand']}
                return after
        t.answer(actor, v, index)
    raise AssertionError('No legal land play reached')


def run(n, humans, starter=None):
    with tempfile.TemporaryDirectory() as d, patch.object(
            engine, 'Provider', partial(engine.Provider, seats=n, starter=starter)):
        t = TestTable(Path(d))
        try:
            t.launch(humans, 'commander', False)
            before = play_land(t, n, humans)
            if starter:
                assert len({p['command'][0]['name'] for p in before[0]['seats']}) == n
                assert 'starter' not in before[0]
            t.provider.proc.kill()
            t.close()
            t.launch(humans, 'commander', False)
            restored = projections(t, n, humans)
            for old, new in zip(before, restored):
                assert dict(old, rev=new['rev']) == new, 'Journal replay changed a projection'
            print(f'PASS {n} seats / {humans} human(s) / {n-humans} bot(s), '
                  'private hands, commander zones, actor-only prompt, legal land, '
                  'stale answer rejected, exact recovery', flush=True)
        finally:
            t.close()


if __name__ == '__main__':
    os.environ.setdefault('HEARTH_BOT_PACE', '0.02')
    for count, people in [(2, 2), (4, 4), (2, 1), (4, 1), (3, 3), (3, 1)]:
        run(count, people)

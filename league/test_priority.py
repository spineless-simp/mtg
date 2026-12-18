"""Three real HTTPS clients and one disposable XMage match per priority proof.

No application clock is advanced here. One test deliberately leaves the server
alone for 30 seconds. The remaining waits are transport watchdogs.
"""
from concurrent.futures import ThreadPoolExecutor
from contextlib import contextmanager
from http.client import HTTPSConnection
import json
from pathlib import Path
import secrets
import tempfile
from threading import Barrier
import time
from unittest.mock import patch

from launch import Denied
from test_engine import TestTable


def choice(v):
    return v['prompt']['type']


def first(v):
    return v['prompt']['options'][0]


def priority(v):
    return choice(v) == 'SELECT' and first(v) == 'Pass priority'


def link(v, ident):
    return v['prompt']['links'].index(ident)


def card(v, name, zone='hand'):
    cards = v['hand'] if zone == 'hand' else v['seats'][v['actor']][zone]
    return next(c for c in cards if c['name'] == name and c['id'] in v['prompt']['links'])


def action(v, mode, point=''):
    private = v['priority']
    return dict(cmd='plan', rev=v['rev'], sequence=v['sequence'],
                context=private['context'], planVersion=private['version'],
                mode=mode, point=point)


def rejects(f):
    try:
        f()
    except Denied:
        return
    raise AssertionError('Stale or invalid request accepted')


class Table(TestTable):
    """Send exactly the decisions a seat can make from its own view."""

    def current(self):
        v = self.wait_ready()
        assert v['engine'] == 'Ready', v.get('result')
        v = self.view(v['actor'])
        assert v['me'] == v['actor'] and 'prompt' in v, (v['phase'], v['sequence'])
        assert 'responseUntil' not in v and not {'journal', 'seed', 'key', 'views'} & v.keys()
        assert priority(v) == v['priority']['pass'], (v['phase'], choice(v), first(v))
        return v

    def choose(self, v, idx=0):
        self.answer(v['actor'], v, idx)
        return self.current()

    def send(self, seat, data):
        return self.call('action', token=self.tokens[seat], room=self.room,
                         request=secrets.token_hex(16), **data)

    def plan(self, seat, mode, point=''):
        return self.send(seat, action(self.view(seat), mode, point))

    def main(self):
        """Keep all hands and leave any early response opportunities explicitly."""
        v = self.current()
        for _ in range(24):
            if v['phase'] == 'precombat main step' and v['active'] == v['actor'] and priority(v):
                return v
            if choice(v) == 'ASK' and 'Mulligan' in v['prompt']['message']:
                v = self.choose(v, v['prompt']['options'].index('Keep'))
            elif choice(v) == 'PICK_TARGET' and v['active'] == -1:
                seats = v['prompt']['targetSeats']
                v = self.choose(v, seats.index(0) if 0 in seats else 0)
            else:
                assert priority(v), (v['phase'], choice(v), first(v))
                v = self.choose(v)
        raise AssertionError('No first main')

    def play(self, v, name):
        assert priority(v)
        return self.choose(v, link(v, card(v, name)['id']))

    def pay(self, v):
        count = 0
        while choice(v) == 'PLAY_MANA':
            assert count < 6
            v = self.choose(v, link(v, card(v, 'Swamp', 'board')['id']))
            count += 1
        return v, count

    def resolve(self, v):
        count = 0
        while v['stack']:
            assert priority(v) and count < 20, (choice(v), first(v))
            v = self.choose(v)
            count += 1
        return v, count

    def concurrent(self, requests):
        # launch.Table.call has a single lock. Give each independent seat a
        # real TLS connection and release both requests from the same snapshot.
        gate = Barrier(len(requests), timeout=10)

        def submit(pair):
            seat, body = pair
            if self.context is None:  # Socket-free runner uses independent DB connections.
                gate.wait()
                return self.send(seat, body)
            conn = HTTPSConnection('127.0.0.1', self.port, context=self.context, timeout=10)
            try:
                conn.connect()
                gate.wait()
                q = dict(v=2, op='action', token=self.tokens[seat], room=self.room,
                         request=secrets.token_hex(16), **body)
                conn.request('POST', '/', json.dumps(q), {'Content-Type': 'application/json'})
                result = json.load(conn.getresponse())
                assert 'error' not in result, result.get('error')
                return result
            finally:
                conn.close()

        with ThreadPoolExecutor(max_workers=len(requests)) as pool:
            return list(pool.map(submit, requests.items()))


@contextmanager
def table(fmt='priority'):
    with tempfile.TemporaryDirectory() as folder:
        t = Table(Path(folder))
        try:
            # Only the isolated automated game uses a fixed shuffle.
            with patch('engine.secrets.randbits', return_value=4):
                t.launch(3, fmt, False)
            yield t
        finally:
            t.close()


def surprise():
    with table() as t:
        v = t.main()
        a = v['actor']
        v, n = t.pay(t.play(v, 'Dark Ritual'))
        b = v['actor']
        assert b != a and n == 1 and priority(v) and len(v['stack']) == 1
        c = 3 - a - b
        stale = action(t.view(c), 'early')
        previous = v
        v = t.choose(v)
        assert v['actor'] == c and len(v['stack']) == 1 and priority(v)
        start = time.monotonic()
        time.sleep(30)
        same = t.current()
        assert time.monotonic() - start >= 30 and v == same
        print('PASS real legal response held for 30s without polling or a deadline', flush=True)
        v, n = t.pay(t.play(v, 'Dark Ritual'))
        assert n == 1 and v['actor'] == a and priority(v) and len(v['stack']) == 2
        assert all(not obj['targets'] for obj in v['stack'])
        rejects(lambda: t.send(c, stale))
        rejects(lambda: t.answer(b, previous, 0))
        v = t.choose(v)
        assert v['actor'] == b and priority(v) and len(v['stack']) == 2
        v = t.play(v, 'Disfigure')
        assert choice(v) == 'PICK_TARGET' and not v['priority']['pass']
        rejects(lambda: t.plan(c, 'early'))
        # Rebuild the JVM from committed choices while the spell is uncommitted.
        t.close()
        t.launch(3, 'priority', False)
        restored = t.current()
        for key in ('sequence', 'phase', 'actor', 'prompt', 'stack', 'hand'):
            assert restored[key] == v[key], key
        target = next(c for c in v['seats'][a]['board'] if c['name'] == 'Rat Colony')
        v, n = t.pay(t.choose(restored, link(restored, target['id'])))
        assert n == 1 and v['actor'] == c and priority(v) and len(v['stack']) == 3
        assert any(obj['targets'] for obj in v['stack'])
        v = t.choose(v)
        assert v['actor'] == a and len(v['stack']) == 3
        v, _ = t.resolve(v)
        assert not any(card_obj['id'] == target['id'] for card_obj in v['seats'][a]['board'])
        rejects(lambda: t.send(c, stale))
        print('PASS A casts, B passes, C responds without targets, A and B get fresh priority, '
              'B targets in response, targeting replay, stale requests rejected', flush=True)


def concurrent_passes(t, v):
    a = v['actor']
    others = [i for i in range(3) if i != a]
    assert t.plan(a, 'keep')['priority']['keep']
    v, n = t.pay(t.play(t.current(), 'Dark Ritual'))
    assert v['actor'] == a and priority(v) and len(v['stack']) == 1 and n == 1
    assert not v['priority']['keep']
    views = [t.view(i) for i in range(3)]
    replies = t.concurrent({i: action(views[i], 'early') for i in others})
    assert all(x['priority']['early'] for x in replies)
    assert t.view(a) == views[a], 'Private plans changed another seat view'
    assert all('prompt' not in t.view(i) for i in others)
    v = t.choose(v)
    assert not v['stack'] and v['actor'] == a and v['seats'][a]['mana']['B'] == 3
    assert all(not t.view(i)['priority']['early'] for i in others)
    rejects(lambda: t.send(others[0], action(views[others[0]], 'early')))
    print('PASS Keep priority and simultaneous private early passes, consumed in engine order', flush=True)
    return v


def tabletop_end_turn():
    """Verify tabletop End Turn advances to the next turn with zero intermediate clicks."""
    with table('tabletop') as t:
        v = t.main()
        a = v['actor']
        others = [i for i in range(3) if i != a]
        assert any(obj['name'] == 'Swamp' and obj['id'] in v['prompt']['links'] for obj in v['hand'])
        v = t.play(v, 'Swamp')
        assert v['actor'] == a and v['active'] == a and priority(v)
        assert v['phase'] == 'precombat main step'
        seq_before = v['sequence']
        for seat in others:
            if t.view(seat)['priority']['go'] != 'turn':
                reply = t.plan(seat, 'go', 'turn')
                assert reply['priority']['go'] == 'turn'
        # Actor plans End Turn last so non-actors already yield the rest of this turn.
        t.plan(a, 'go', 'turn')
        nxt = t.current()
        if choice(nxt) == 'SELECT' and nxt['active'] == a and 'Done' in nxt['prompt']['options']:
            raise AssertionError(
                f'Mandatory no-attack Done offered on End Turn: {nxt["phase"]} {nxt["prompt"]}'
            )
        assert nxt['active'] != a, (nxt['active'], nxt['phase'], choice(nxt), first(nxt))
        assert nxt['turn'] > v['turn']
        assert (nxt['phase'] == 'precombat main step' and nxt['actor'] == nxt['active']
                or any(c['id'] in nxt['prompt']['links'] for c in nxt['hand'])), nxt['prompt']
        assert priority(nxt) and nxt['sequence'] > seq_before
        assert all(t.view(i)['priority']['go'] == '' for i in range(3))
        print('PASS tabletop End Turn reaches next turn with zero intermediate clicks', flush=True)


def _setup_crowded_landfall(t):
    """Build two Surrakar Marauders then play Swamp, returning priority with two landfall triggers."""
    v = concurrent_passes(t, t.main())
    a = v['actor']
    mandatory = 0
    v, n1 = t.pay(t.play(v, 'Surrakar Marauder'))
    mandatory += n1
    v, _ = t.resolve(v)
    v, n2 = t.pay(t.play(v, 'Surrakar Marauder'))
    mandatory += n2
    v, _ = t.resolve(v)
    assert v['actor'] == a and v['phase'] == 'precombat main step' and not v['stack']
    v = t.play(v, 'Swamp')
    # Manual trigger ordering may be offered when two landfall triggers enter together.
    for _ in range(8):
        if priority(v):
            break
        assert v['actor'] == a and choice(v) in ('SELECT', 'PICK_ABILITY', 'ASK'), (
            choice(v), v['prompt']
        )
        v = t.choose(v, 0)
        mandatory += 1
    assert priority(v) and v['actor'] == a and len(v['stack']) == 2
    assert all(not obj['targets'] for obj in v['stack'])
    return v, mandatory


def _full_control_landfall_baseline():
    """Measure sequential full-control pass count and elapsed delay for two landfall triggers."""
    with table() as t:
        v, mandatory = _setup_crowded_landfall(t)
        for seat in range(3):
            assert t.plan(seat, 'full')['priority']['full']
        start = time.monotonic()
        v, passes = t.resolve(v)
        elapsed = time.monotonic() - start
        assert not v['stack'] and passes == 6
        return passes, mandatory, elapsed


def crowded():
    """Prove 'these' resolves two landfall triggers with fewer requests than full-control."""
    with table() as t:
        v, these_mandatory = _setup_crowded_landfall(t)
        a = v['actor']
        others = [i for i in range(3) if i != a]
        requests = 0
        passes = 0
        start = time.monotonic()
        while v['stack']:
            assert priority(v) and requests < 3, (v['phase'], v['actor'], v['priority'])
            t.plan(v['actor'], 'these')
            requests += 1
            v = t.current()
        these_elapsed = time.monotonic() - start
        assert not v['stack'] and v['actor'] == a and v['phase'] == 'precombat main step'
        assert all(not t.view(i)['priority']['these'] for i in range(3))
        assert sum(1 for obj in v['seats'][a]['board'] if obj['name'] == 'Surrakar Marauder') == 2
        assert sum(1 for obj in v['seats'][a]['board'] if obj['name'] == 'Swamp') == 3

    baseline_passes, baseline_mandatory, baseline_elapsed = _full_control_landfall_baseline()
    assert requests < baseline_passes, (requests, baseline_passes)
    assert these_elapsed < 5.0 and baseline_elapsed < 5.0
    print(
        f'PASS crowded landfall these_requests={requests} these_passes={passes} '
        f'baseline_full_passes={baseline_passes} mandatory=({these_mandatory},{baseline_mandatory}) '
        f'elapsed_s=({these_elapsed:.3f},{baseline_elapsed:.3f}) timer_wait_s=0',
        flush=True,
    )


def break_nonactor_go_on_trigger():
    """Prove a new trigger on the stack breaks a non-actor's active End Turn ('go') plan."""
    with table() as t:
        v = t.main()
        a = v['actor']
        b = (a - 1) % 3
        v, _ = t.pay(t.play(v, 'Dark Ritual'))
        v, _ = t.resolve(v)
        v, _ = t.pay(t.play(v, 'Surrakar Marauder'))
        v, _ = t.resolve(v)
        assert v['actor'] == a and v['phase'] == 'precombat main step' and not v['stack']
        assert any(obj['name'] == 'Dark Ritual' for obj in t.view(b)['hand'])
        assert t.plan(b, 'go', 'turn')['priority']['go'] == 'turn'
        v = t.play(v, 'Swamp')
        for _ in range(4):
            if priority(v):
                break
            v = t.choose(v, 0)
        assert priority(v) and v['actor'] == a and len(v['stack']) == 1
        v = t.choose(v)
        assert v['actor'] == b and priority(v) and len(v['stack']) == 1
        assert v['priority']['go'] == ''
        v, _ = t.resolve(v)
        assert not v['stack'] and v['actor'] == a
        print('PASS non-actor go broken when new trigger enters stack', flush=True)


def after_blockers():
    """Prove uninvolved seat C stays quiet until its declare-blockers stop before damage."""
    with table() as t:
        v = t.main()
        a = v['actor']
        b, c = (a - 1) % 3, (a + 1) % 3
        assert any(obj['name'] == 'Dark Ritual' for obj in t.view(c)['hand'])

        before_a = t.view(a)
        before_b = t.view(b)
        before_rev = v['rev']

        r_stop = t.plan(c, 'stop', 'blockers')
        assert 'blockers' in r_stop['priority']['stops']
        r_go = t.plan(c, 'go', 'turn')
        assert r_go['priority']['go'] == 'turn'
        assert 'blockers' in r_go['priority']['stops']

        # Confirm private projections do not alter other seats or bump shared rev.
        assert t.view(a) == before_a
        assert t.view(b) == before_b
        assert t.view(a)['rev'] == before_rev
        assert 'prompt' not in t.view(c)
        assert 'blockers' not in t.view(a)['priority']['stops']
        assert 'blockers' not in t.view(b)['priority']['stops']
        assert t.view(a)['priority']['go'] == '' and t.view(b)['priority']['go'] == ''
        assert 'blockers' in t.view(c)['priority']['stops']
        assert t.view(c)['priority']['go'] == 'turn'

        rat_a = next(obj['id'] for obj in v['seats'][a]['board'] if obj['name'] == 'Rat Colony')
        rat_b = next(obj['id'] for obj in v['seats'][b]['board'] if obj['name'] == 'Rat Colony')

        for _ in range(12):
            assert v['actor'] != c, (v['phase'], choice(v), v['prompt'])
            if v['actor'] == a and choice(v) == 'SELECT' and not priority(v) and rat_a in v['prompt']['links']:
                break
            assert priority(v), (v['phase'], choice(v), v['prompt'])
            v = t.choose(v)
        else:
            raise AssertionError(f'Did not reach declare attackers: {v["phase"]}')

        v = t.choose(v, link(v, rat_a))
        assert v['actor'] == a and v['actor'] != c and choice(v) == 'PICK_TARGET'
        v = t.choose(v, v['prompt']['targetSeats'].index(b))
        assert v['actor'] == a and v['actor'] != c and choice(v) == 'SELECT'
        assert 'Done' in v['prompt']['options']
        v = t.choose(v, v['prompt']['options'].index('Done'))

        for _ in range(12):
            assert v['actor'] != c, (v['phase'], choice(v), v['prompt'])
            if v['actor'] == b and choice(v) == 'SELECT' and not priority(v) and rat_b in v['prompt']['links']:
                break
            assert priority(v), (v['phase'], choice(v), v['prompt'])
            v = t.choose(v)
        else:
            raise AssertionError(f'Did not reach declare blockers: {v["phase"]}')

        v = t.choose(v, link(v, rat_b))
        if choice(v) != 'SELECT' or 'Done' not in v['prompt']['options']:
            assert v['actor'] == b and v['actor'] != c
            target_idx = link(v, rat_a) if rat_a in v['prompt']['links'] else 0
            v = t.choose(v, target_idx)
        assert v['actor'] == b and v['actor'] != c
        assert choice(v) == 'SELECT' and 'Done' in v['prompt']['options']
        v = t.choose(v, v['prompt']['options'].index('Done'))

        for _ in range(8):
            if v['actor'] == c:
                break
            assert priority(v) and v['actor'] in (a, b), (v['actor'], v['phase'], choice(v))
            v = t.choose(v)
        else:
            raise AssertionError('Third seat C did not receive declare blockers stop')

        assert v['actor'] == c and priority(v)
        assert 'block' in v['phase'].lower() and 'damage' not in v['phase'].lower()
        assert any(obj['name'] == 'Dark Ritual' and obj['id'] in v['prompt']['links'] for obj in v['hand'])
        assert v['me'] == c and v['priority']['pass'] is True
        assert 'blockers' not in v['priority']['stops']
        assert 'blockers' not in t.view(a)['priority']['stops']
        assert 'blockers' not in t.view(b)['priority']['stops']
        assert 'prompt' not in t.view(a) and 'prompt' not in t.view(b)
        print('PASS third-seat blockers stop reached before damage with private projections intact', flush=True)


def private_plan_modes_and_context():
    """Verify stop/full/keep toggles, hold/cancel, unchanged rev, and early context persistence."""
    with table() as t:
        v = t.main()
        a = v['actor']
        b, c = (a - 1) % 3, (a + 1) % 3
        rev0 = v['rev']

        assert 'end' in t.plan(b, 'stop', 'end')['priority']['stops']
        assert t.view(a)['rev'] == rev0
        assert 'end' not in t.plan(b, 'stop', 'end')['priority']['stops']
        assert t.view(a)['rev'] == rev0

        assert t.plan(b, 'full')['priority']['full'] is True
        assert t.view(a)['rev'] == rev0
        assert t.plan(b, 'full')['priority']['full'] is False
        assert t.view(a)['rev'] == rev0

        assert t.plan(b, 'hold')['priority']['hold'] is True
        assert t.plan(b, 'cancel')['priority']['hold'] is False
        assert t.view(a)['rev'] == rev0

        assert t.plan(a, 'keep')['priority']['keep'] is True
        assert t.plan(a, 'keep')['priority']['keep'] is False
        assert t.plan(a, 'keep')['priority']['keep'] is True
        assert t.view(a)['rev'] == rev0

        v, n = t.pay(t.play(t.current(), 'Dark Ritual'))
        assert n == 1 and v['actor'] == a and len(v['stack']) == 1
        ctx1 = t.view(c)['priority']['context']
        assert t.plan(b, 'early')['priority']['early'] is True
        v = t.choose(v)
        # B auto-passed via early; C is now priority actor with the same stack context.
        assert v['actor'] == c and len(v['stack']) == 1
        assert t.view(c)['priority']['context'] == ctx1
        v = t.choose(v)
        assert not v['stack'] and v['actor'] == a and v['seats'][a]['mana']['B'] == 3
        print('PASS private plan toggles, hold/cancel, rev isolation, and early context verified', flush=True)


if __name__ == '__main__':
    surprise()
    tabletop_end_turn()
    crowded()
    break_nonactor_go_on_trigger()
    after_blockers()
    private_plan_modes_and_context()
    print('ALL PRIORITY PROOFS PASSED', flush=True)

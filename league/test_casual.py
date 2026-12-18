"""Unit tests for the isolated casual takeback module."""

import json
import unittest

import casual


class Reject(Exception):
    pass


def check(ok, why='Invalid'):
    if not ok:
        raise Reject(why)


def record(state, name, message):
    if message:
        state['log'].append([name, message])


def change(state, p, q):
    cmd = q['cmd']
    if cmd in ('suspend', 'resume'):
        check(state['paused'] == (cmd == 'resume'), 'Already in that state')
        state['paused'] = cmd == 'suspend'
        record(state, p['name'], 'Suspended the table' if state['paused'] else 'Resumed the table')
        return
    check(not state['paused'], 'Table suspended')
    if cmd == 'pass':
        check(state['seats'][state['turn']] is p, 'Only the active player can pass')
        check(len(state['seats']) > 1, 'Waiting for a second player')
        state['turn'] = (state['turn'] + 1) % len(state['seats'])
        record(state, p['name'], 'Passed the turn')
    elif cmd == 'life':
        p['life'] += q['delta']
        check(abs(p['life']) <= 9999, 'Life out of range')
        record(state, p['name'], f"Life now {p['life']}")
    elif cmd == 'token':
        p['tokens'] += q['delta']
        check(0 <= p['tokens'] <= 999, 'Tokens out of range')
        record(state, p['name'], f"Tokens now {p['tokens']}")
    elif cmd == 'draw':
        check(p['deck'], 'Empty deck')
        p['hand'].append(p['deck'].pop())
        record(state, p['name'], 'Drew a card')
    elif cmd in ('counter', 'turn', 'flip'):
        piece = next((b for b in p['board'] if b['id'] == q['id']), None)
        check(piece is not None, 'Select your own permanent')
        if cmd == 'counter':
            piece['count'] += q['delta']
            check(0 <= piece['count'] <= 999, 'Counter out of range')
            record(state, p['name'], 'Added a counter' if q['delta'] > 0 else 'Removed a counter')
        elif cmd == 'turn':
            piece['a'] = 90 - piece['a']
            record(state, p['name'], 'Turned a card')
        else:
            piece['down'] = not piece['down']
            record(state, p['name'], 'Flipped a card')
    else:
        raise Reject('Unknown command')


def make_state(names=('Alice', 'Bob'), life=20, hand=5):
    seats = [
        {
            'name': name,
            'deck': [1, 2, 3],
            'hand': [4, 5],
            'life': life,
            'tokens': 0,
            'board': [],
        }
        for name in names
    ]
    return {
        'seats': seats,
        'turn': 0,
        'paused': False,
        'log': [],
        'casual': {'life': life, 'hand': hand},
    }


def req(cmd, **params):
    base = {
        'v': 1,
        'op': 'action',
        'token': 'secret-token',
        'room': 'room-1',
        'rev': 1,
        'request': 'req-1',
        'cmd': cmd,
    }
    base.update(params)
    return base


class CasualTest(unittest.TestCase):
    def test_projection_defaults(self):
        state = make_state(life=30, hand=6)
        self.assertEqual(
            casual.project(state),
            {'life': 30, 'hand': 6, 'actor': '', 'pending': False, 'approved': [], 'action': ''},
        )

    def test_life_and_token_undo(self):
        state = make_state()
        alice, bob = state['seats']
        casual.apply(state, alice, req('life', delta=-1), change, record, check)
        self.assertEqual(alice['life'], 19)
        self.assertNotIn('token', state['undo'])
        self.assertNotIn('request', state['undo'])
        self.assertEqual(
            casual.project(state),
            {'life': 20, 'hand': 5, 'actor': 'Alice', 'pending': False, 'approved': [], 'action': 'life'},
        )

        casual.apply(state, alice, req('request_undo'), change, record, check)
        self.assertTrue(casual.project(state)['pending'])

        casual.apply(state, bob, req('approve_undo'), change, record, check)
        self.assertEqual(alice['life'], 20)
        self.assertNotIn('undo', state)
        self.assertEqual(casual.project(state)['actor'], '')

        casual.apply(state, bob, req('token', delta=1), change, record, check)
        self.assertEqual(bob['tokens'], 1)
        casual.apply(state, bob, req('request_undo'), change, record, check)
        casual.apply(state, alice, req('approve_undo'), change, record, check)
        self.assertEqual(bob['tokens'], 0)

    def test_pass_three_players_and_approval_rules(self):
        state = make_state(('Alice', 'Bob', 'Cara'))
        alice, bob, cara = state['seats']
        casual.apply(state, alice, req('pass'), change, record, check)
        self.assertEqual(state['turn'], 1)

        casual.apply(state, alice, req('request_undo'), change, record, check)
        with self.assertRaises(Reject):
            casual.apply(state, alice, req('approve_undo'), change, record, check)

        casual.apply(state, bob, req('approve_undo'), change, record, check)
        self.assertEqual(state['turn'], 1)
        self.assertEqual(casual.project(state)['approved'], ['Bob'])

        with self.assertRaises(Reject):
            casual.apply(state, bob, req('approve_undo'), change, record, check)

        casual.apply(state, cara, req('approve_undo'), change, record, check)
        self.assertEqual(state['turn'], 0)
        self.assertFalse(casual.project(state)['pending'])

    def test_counter_and_turn_hide_card_ids(self):
        state = make_state()
        alice, bob = state['seats']
        alice['board'] = [
            {'id': 11, 'x': 100, 'y': 200, 'a': 0, 'down': True, 'count': 0},
            {'id': 22, 'x': 200, 'y': 200, 'a': 0, 'down': True, 'count': 2},
        ]

        casual.apply(state, alice, req('counter', id=22, delta=1), change, record, check)
        self.assertEqual(alice['board'][1]['count'], 3)
        self.assertNotIn('id', state['undo'])
        self.assertNotIn(22, state['undo'].values())
        self.assertEqual(set(casual.project(state)), {'life', 'hand', 'actor', 'pending', 'approved', 'action'})

        casual.apply(state, alice, req('request_undo'), change, record, check)
        casual.apply(state, bob, req('approve_undo'), change, record, check)
        self.assertEqual(alice['board'][1]['count'], 2)

        casual.apply(state, alice, req('turn', id=11), change, record, check)
        self.assertEqual(alice['board'][0]['a'], 90)
        self.assertNotIn('id', state['undo'])
        self.assertNotIn(11, state['undo'].values())

        casual.apply(state, alice, req('request_undo'), change, record, check)
        casual.apply(state, bob, req('approve_undo'), change, record, check)
        self.assertEqual(alice['board'][0]['a'], 0)

    def test_failed_and_non_eligible_actions(self):
        state = make_state()
        alice, bob = state['seats']
        casual.apply(state, alice, req('life', delta=-1), change, record, check)

        with self.assertRaises(Reject):
            casual.apply(state, alice, req('counter', id=99, delta=1), change, record, check)
        self.assertEqual(casual.project(state)['action'], 'life')

        casual.apply(state, bob, req('draw'), change, record, check)
        self.assertEqual(casual.project(state)['action'], '')
        with self.assertRaises(Reject):
            casual.apply(state, alice, req('request_undo'), change, record, check)

    def test_pending_blocks_moves_and_pause_blocks_votes(self):
        state = make_state()
        alice, bob = state['seats']
        casual.apply(state, alice, req('life', delta=-1), change, record, check)
        casual.apply(state, alice, req('request_undo'), change, record, check)

        with self.assertRaises(Reject):
            casual.apply(state, bob, req('draw'), change, record, check)
        with self.assertRaises(Reject):
            casual.apply(state, bob, req('life', delta=1), change, record, check)

        casual.apply(state, bob, req('suspend'), change, record, check)
        self.assertTrue(state['paused'])
        with self.assertRaises(Reject):
            casual.apply(state, bob, req('approve_undo'), change, record, check)
        with self.assertRaises(Reject):
            casual.apply(state, alice, req('reject_undo'), change, record, check)

        casual.apply(state, alice, req('resume'), change, record, check)
        self.assertFalse(state['paused'])
        casual.apply(state, bob, req('approve_undo'), change, record, check)
        self.assertEqual(alice['life'], 20)

    def test_actor_only_request_and_reject_clears(self):
        state = make_state()
        alice, bob = state['seats']
        casual.apply(state, alice, req('life', delta=-1), change, record, check)

        with self.assertRaises(Reject):
            casual.apply(state, bob, req('request_undo'), change, record, check)
        self.assertEqual(casual.project(state)['action'], 'life')

        casual.apply(state, alice, req('request_undo'), change, record, check)
        casual.apply(state, bob, req('reject_undo'), change, record, check)
        self.assertEqual(alice['life'], 19)
        self.assertNotIn('undo', state)
        with self.assertRaises(Reject):
            casual.apply(state, alice, req('request_undo'), change, record, check)

    def test_json_roundtrip(self):
        state = make_state(('Alice', 'Bob', 'Cara'))
        casual.apply(state, state['seats'][0], req('pass'), change, record, check)
        casual.apply(state, state['seats'][0], req('request_undo'), change, record, check)
        casual.apply(state, state['seats'][1], req('approve_undo'), change, record, check)

        state = json.loads(json.dumps(state))
        casual.apply(state, state['seats'][2], req('approve_undo'), change, record, check)
        self.assertEqual(state['turn'], 0)
        projected = json.loads(json.dumps(casual.project(state)))
        self.assertEqual(projected['actor'], '')
        self.assertFalse(projected['pending'])


if __name__ == '__main__':
    unittest.main()

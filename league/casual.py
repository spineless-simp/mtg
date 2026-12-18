"""Consent-based takebacks for manual casual tables."""

ELIGIBLE = frozenset(('life', 'token', 'pass', 'counter', 'turn'))
VOTES = frozenset(('request_undo', 'approve_undo', 'reject_undo'))
META = frozenset(('suspend', 'resume'))


def _seat(state, name):
    return next((s for s in state['seats'] if s['name'] == name), None)


def _snapshot(state, p, cmd):
    if cmd == 'life':
        return p['life']
    if cmd == 'token':
        return p['tokens']
    if cmd == 'pass':
        return state['turn']
    if cmd == 'counter':
        return [b['count'] for b in p['board']]
    if cmd == 'turn':
        return [b['a'] for b in p['board']]
    return None


def _piece_index(board, q, before, field):
    if 'id' in q:
        card_id = q['id']
        idx = next((i for i, b in enumerate(board) if b.get('id') == card_id), None)
        if idx is not None:
            return idx
    return next((i for i, b in enumerate(board) if i < len(before) and b[field] != before[i]), None)


def _build_undo(p, q, cmd, before):
    # Save only the minimal public inverse; never store card IDs or transport fields.
    base = {'actor': p['name'], 'action': cmd, 'pending': False, 'approved': []}
    if cmd == 'life':
        base['delta'] = before - p['life']
    elif cmd == 'token':
        base['delta'] = before - p['tokens']
    elif cmd == 'pass':
        base['turn'] = before
    elif cmd == 'counter':
        idx = _piece_index(p['board'], q, before, 'count')
        if idx is None:
            return None
        base['index'] = idx
        base['delta'] = before[idx] - p['board'][idx]['count']
    elif cmd == 'turn':
        idx = _piece_index(p['board'], q, before, 'a')
        if idx is None:
            return None
        base['index'] = idx
        base['a'] = before[idx]
    return base


def _revert(state, undo, check):
    action = undo['action']
    if action == 'pass':
        turn = undo['turn']
        check(0 <= turn < len(state['seats']), 'Invalid turn')
        state['turn'] = turn
        return
    actor = _seat(state, undo['actor'])
    check(actor is not None, 'Actor unavailable')
    if action == 'life':
        life = actor['life'] + undo['delta']
        check(abs(life) <= 9999, 'Life out of range')
        actor['life'] = life
    elif action == 'token':
        tokens = actor['tokens'] + undo['delta']
        check(0 <= tokens <= 999, 'Tokens out of range')
        actor['tokens'] = tokens
    elif action == 'counter':
        board = actor['board']
        idx = undo['index']
        check(0 <= idx < len(board), 'Card unavailable')
        count = board[idx]['count'] + undo['delta']
        check(0 <= count <= 999, 'Counter out of range')
        board[idx]['count'] = count
    elif action == 'turn':
        board = actor['board']
        idx = undo['index']
        check(0 <= idx < len(board), 'Card unavailable')
        board[idx]['a'] = undo['a']
    else:
        check(False, 'Cannot undo action')


def _handle_vote(state, p, cmd, record, check):
    check(not state.get('paused'), 'Table suspended')
    undo = state.get('undo')
    name = p['name']
    if cmd == 'request_undo':
        check(undo is not None, 'Nothing to undo')
        check(not undo.get('pending'), 'Undo vote already pending')
        check(name == undo['actor'], 'Only the actor can request an undo')
        others = [s['name'] for s in state['seats'] if s['name'] != name]
        if not others:
            _revert(state, undo, check)
            state.pop('undo', None)
            record(state, name, 'Undid the last action')
            return
        undo['pending'] = True
        undo['approved'] = []
        record(state, name, 'Requested an undo')
        return
    check(undo is not None and undo.get('pending'), 'No undo vote pending')
    if cmd == 'reject_undo':
        state.pop('undo', None)
        record(state, name, 'Rejected the undo')
        return
    check(name != undo['actor'], 'Actor cannot approve own undo')
    approved = undo['approved']
    check(name not in approved, 'Already approved')
    others = [s['name'] for s in state['seats'] if s['name'] != undo['actor']]
    if all(other == name or other in approved for other in others):
        _revert(state, undo, check)
        state.pop('undo', None)
        record(state, name, 'Approved the undo')
        record(state, undo['actor'], 'Undid the last action')
        return
    approved.append(name)
    record(state, name, 'Approved the undo')


def apply(state, p, q, change, record, check):
    """Apply a casual-mode action or undo vote to mutable table state."""
    cmd = q.get('cmd')
    check(isinstance(cmd, str) and bool(cmd), 'Invalid command')
    check(_seat(state, p['name']) is not None, 'Seat unavailable')
    if cmd in VOTES:
        _handle_vote(state, p, cmd, record, check)
        return
    if cmd not in META:
        undo = state.get('undo')
        check(not (undo and undo.get('pending')), 'Undo vote pending')
    before = _snapshot(state, p, cmd)
    change(state, p, q)
    if cmd in META:
        return
    if cmd in ELIGIBLE and not any(s.get('choice') for s in state['seats']):
        undo = _build_undo(p, q, cmd, before)
        if undo is not None:
            state['undo'] = undo
        else:
            state.pop('undo', None)
    else:
        state.pop('undo', None)


def project(state):
    """Return public casual settings and undo vote status without secret fields."""
    casual = state.get('casual') or {}
    undo = state.get('undo') or {}
    has_undo = bool(undo)
    return {
        'life': int(casual.get('life', 40)),
        'hand': int(casual.get('hand', 7)),
        'actor': str(undo['actor']) if has_undo else '',
        'pending': bool(undo.get('pending', False)) if has_undo else False,
        'approved': list(undo.get('approved', [])) if has_undo else [],
        'action': str(undo['action']) if has_undo else '',
    }

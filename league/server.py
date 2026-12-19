"""Hearth P2.2 private loopback authority. Run with a dedicated state directory."""
import casual
import ctypes as c
import ctypes.util
import hashlib
import json
import os
from pathlib import Path
import re
import secrets
import sqlite3
import ssl
import subprocess
import sys
import threading
import time
import priority
from contextlib import closing
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer

VERSION = dict(protocol=2, engine='manual-1', deck='numbers-40-v1',
               catalog='numbers-v1', rules='free-1', reward='none-1')
random = secrets.SystemRandom()
def _load_sodium():
    candidates = []
    found = ctypes.util.find_library('sodium')
    if found:
        candidates.append(found)
    candidates.extend(('libsodium.so', 'libsodium.so.26', 'libsodium.so.23'))
    last_err = None
    for name in candidates:
        try:
            return c.CDLL(name)
        except OSError as exc:
            last_err = exc
    raise RuntimeError(
        'libsodium not found. Install it (e.g. "sudo apt install libsodium23" on Debian/Ubuntu '
        'or "sudo pacman -S libsodium" on Arch).'
    ) from last_err


sodium = _load_sodium()
if sodium.sodium_init() < 0:
    raise RuntimeError('Cannot initialize libsodium')
sodium.crypto_pwhash_str_alg.argtypes = [
    c.c_char_p, c.c_char_p, c.c_ulonglong, c.c_ulonglong, c.c_size_t, c.c_int]
sodium.crypto_pwhash_str_verify.argtypes = [c.c_char_p, c.c_char_p, c.c_ulonglong]
auth_lock = threading.Lock()
auth_rate_lock = threading.Lock()
auth_attempts = {}  # ip -> [monotonic timestamps]
AUTH_WINDOW = 60.0
MAX_AUTH_ATTEMPTS = 15
presence_lock = threading.Lock()
presence = {}  # room -> {player_name: last_seen_monotonic}
PRESENCE_TIMEOUT = 6.0
engine_factory = None  # optional callback(state, room) set by launcher
deck_catalog_fn = None  # optional callback() -> list of {id, name, format, source}
deck_preview_fn = None  # optional callback(deck_id) -> dict(id, name, commander, cards)
static_root = None      # optional Path enabling safe GET serving of web/ and assets/
active_providers = {}

STATIC_TYPES = {
    '.html': 'text/html; charset=utf-8',
    '.css': 'text/css; charset=utf-8',
    '.js': 'application/javascript; charset=utf-8',
    '.jpg': 'image/jpeg',
    '.jpeg': 'image/jpeg',
    '.png': 'image/png',
    '.svg': 'image/svg+xml',
    '.wav': 'audio/wav',
    '.ico': 'image/x-icon',
}
provider_lock = threading.Lock()
pending_starts = []
pending_stops = []
failed_starts = {}  # room -> error message from failed engine startup
TERMINAL_ENGINE_STATES = ('Finished', 'Provider stopped', 'Replay mismatch')


def queue_engine_start(room, cap, humans, mode):
    with provider_lock:
        if room in active_providers or room in failed_starts:
            return
        if not any(item[0] == room for item in pending_starts):
            pending_starts.append((room, cap, humans, mode))


def queue_engine_stop(room):
    with provider_lock:
        pending_starts[:] = [item for item in pending_starts if item[0] != room]
        failed_starts.pop(room, None)
        prov = active_providers.pop(room, None)
        if prov is not None:
            pending_stops.append(prov)


def flush_engine_starts():
    with provider_lock:
        stops = list(pending_stops)
        pending_stops.clear()
        todo = list(pending_starts)
        pending_starts.clear()
    for prov in stops:
        try:
            prov.close()
        except Exception:
            pass
    if engine_factory is None:
        return {}
    errors = {}
    for room, cap, humans, mode in todo:
        with provider_lock:
            if room in active_providers or room in failed_starts:
                continue
        try:
            engine_factory(room, cap, humans, mode)
        except Exception as exc:
            err = str(exc) or type(exc).__name__
            with provider_lock:
                failed_starts[room] = err
            errors[room] = err
            print(f'Cannot start engine for room {room}: {err}', flush=True)
    return errors


def _can_restart_engine(state):
    return state['engine'].get('status') not in TERMINAL_ENGINE_STATES


def touch_presence(room, name):
    with presence_lock:
        presence.setdefault(room, {})[name] = time.monotonic()


def drop_presence(room, name):
    with presence_lock:
        if room in presence:
            presence[room].pop(name, None)


def missing_players(state):
    if not state.get('requirePresence'):
        return []
    room = state['room']
    if 'engine' in state:
        required = [p['name'] for p in state['seats'][:state['engine']['humans']]]
    else:
        required = [p['name'] for p in state['seats']]
    if len(required) < state.get('expectedHumans', len(required)):
        return []
    now = time.monotonic()
    with presence_lock:
        seen = presence.get(room, {})
        return [n for n in required if now - seen.get(n, 0.0) >= PRESENCE_TIMEOUT]


def build_lobby_info(state):
    expected = state.get('expectedHumans', state.get('capacity', 2))
    seats = state.get('seats', [])
    if 'engine' in state:
        humans = state['engine']['humans']
        names = [p['name'] for p in seats[:humans]]
    else:
        names = [p['name'] for p in seats]
    missing = set(state.get('missingPlayers', []))
    with presence_lock:
        seen = presence.get(state['room'], {})
        now = time.monotonic()
        roster = []
        choices = state.get('deckChoices', {}) if isinstance(state.get('deckChoices'), dict) else {}
        ready_map = state.get('readyMap', {}) if isinstance(state.get('readyMap'), dict) else {}
        for idx in range(expected):
            if idx < len(names):
                nm = names[idx]
                present = (nm not in missing) and (now - seen.get(nm, 0.0) < PRESENCE_TIMEOUT)
                roster.append(dict(seat=idx, name=nm, present=present, isBot=False,
                                   original=bool(state.get('locked')),
                                   deck=choices.get(nm, ''), ready=bool(ready_map.get(nm))))
            else:
                roster.append(dict(seat=idx, name='', present=False, isBot=False,
                                   original=False, deck='', ready=False))
        # Include bot seats as auto-readied with random decks when capacity > expectedHumans.
        if state.get('menuMode') in ('starter', 'training'):
            cap = state.get('capacity', expected)
            for idx in range(expected, cap):
                roster.append(dict(seat=idx, name=f'Bot {idx + 1}', present=True, isBot=True,
                                   original=False, deck='random', ready=True))
    is_resume = bool(state.get('hasStarted')) or bool(
        'engine' in state and state['engine'].get('hashes')
    )
    need_decks = (state.get('menuMode') == 'starter') and ('engine' not in state)
    all_decks_selected = (not need_decks) or (
        len(names) >= expected and all(bool(choices.get(nm)) for nm in names)
    )
    need_ready = bool(state.get('useLobby')) and ('engine' not in state)
    all_ready = (not need_ready) or (
        len(names) >= expected and all(bool(ready_map.get(nm)) for nm in names)
    )
    return dict(
        invite=state['invite'],
        missingPlayers=state.get('missingPlayers', []),
        waitingForJoin=bool(state.get('waitingForJoin')),
        expectedHumans=expected,
        originalPlayers=names,
        inLobby=bool(state.get('inLobby')),
        allPresent=(not state.get('waitingForJoin')) and (not state.get('missingPlayers')),
        allDecksSelected=all_decks_selected,
        allReady=all_ready,
        deckChoices=choices,
        readyMap=ready_map,
        menuMode=state.get('menuMode', ''),
        isResume=is_resume,
        host=names[0] if names else '',
        roster=roster,
    )


def sync_presence_pause(state):
    if not state.get('requirePresence'):
        return False
    missing = missing_players(state)
    expected = state.get('expectedHumans', state.get('capacity', 2))
    human_count = state['engine']['humans'] if 'engine' in state else len(state['seats'])
    if human_count < expected:
        # Still waiting in lobby for all invited human players to join.
        waiting = [f'player {i + 1}' for i in range(human_count, expected)]
        changed = (not state.get('paused')) or state.get('missingPlayers') != waiting
        if not state.get('paused'):
            state['autoPaused'] = True
        state['paused'] = True
        state['missingPlayers'] = waiting
        state['waitingForJoin'] = True
        if state.get('useLobby'):
            state['inLobby'] = True
        return changed
    state['waitingForJoin'] = False
    state['locked'] = True
    if missing:
        changed = (not state.get('paused')) or state.get('missingPlayers') != missing
        if not state.get('paused'):
            state['autoPaused'] = True
        state['paused'] = True
        state['missingPlayers'] = missing
        if state.get('useLobby') and state.get('hasStarted'):
            state['inLobby'] = True
            changed = True
        return changed
    if state.get('inLobby'):
        # All players present in the lobby: wait for host to click Start / Resume.
        changed = bool(state.get('missingPlayers'))
        state['missingPlayers'] = []
        state['paused'] = True
        return changed
    changed = bool(state.get('missingPlayers')) or (state.get('autoPaused') and state.get('paused'))
    state['missingPlayers'] = []
    if state.get('autoPaused'):
        state['paused'] = False
        state['autoPaused'] = False
    return changed


class Reject(Exception):
    pass


def check(ok, why='Invalid request'):
    if not ok:
        raise Reject(why)


def integer(q, key, lo, hi):
    n = q.get(key)
    check(type(n) is int and lo <= n <= hi)
    return n


def string(q, key, limit=128):
    s = q.get(key)
    check(type(s) is str and 0 < len(s) <= limit)
    s.encode()
    return s


def fields(q, keys):
    check(set(q) == set(keys.split()))


def digest(token):
    return hashlib.sha256(token.encode()).digest()


def authenticate(db, q):
    register = q['op'] == 'register'
    fields(q, 'op v name password invite' if register else 'op v name password')
    name = string(q, 'name', 24)
    check(re.fullmatch('[A-Za-z0-9_-]+', name), 'Use letters, digits, _ or -')
    password = string(q, 'password', 256).encode()
    check(8 <= len(password) <= 256, 'Use 8 to 256 password bytes')
    with auth_lock:
        if register:
            check(secrets.compare_digest(string(q, 'invite').encode(), registration),
                  'Invalid registration code')
            out = c.create_string_buffer(sodium.crypto_pwhash_strbytes())
            check(sodium.crypto_pwhash_str_alg(
                out, password, len(password), sodium.crypto_pwhash_opslimit_interactive(),
                sodium.crypto_pwhash_memlimit_interactive(),
                sodium.crypto_pwhash_alg_argon2id13()) == 0, 'Password service unavailable')
            inserted = db.execute('INSERT OR IGNORE INTO users VALUES (?,?)',
                                  (name, out.value))
            check(inserted.rowcount, 'Name unavailable')
        else:
            row = db.execute('SELECT hash FROM users WHERE name=?', (name,)).fetchone()
            check(row and sodium.crypto_pwhash_str_verify(row[0], password,
                                                        len(password)) == 0,
                  'Invalid credentials')
        token = secrets.token_urlsafe(32)
        db.execute('INSERT INTO sessions VALUES (?,?,?)',
                   (digest(token), name, int(time.time()) + 86400))
        return dict(token=token)


def seat(name, settings=None):
    deck = list(range(1, 41))
    random.shuffle(deck)
    settings = settings or dict(hand=7, life=40)
    n = settings['hand']
    return dict(name=name, deck=deck[n:], hand=deck[:n], life=settings['life'], tokens=0,
                die=0, ping=None, choice=0, board=[], discard=[], reveal=[])


def project(state, name):
    seats = state['seats']
    me = next((i for i, p in enumerate(seats) if p['name'] == name), None)
    check(me is not None, 'Room unavailable')
    view = {k: state[k] for k in ('room', 'rev', 'capacity', 'paused', 'versions')}
    with provider_lock:
        engine_err = failed_starts.get(state['room'])
    if engine_err:
        view['engineError'] = engine_err
    if 'engine' in state:
        e=state['engine']
        result=dict(view,me=me,engine=e['status'],format=e['format'],quick=e['quick'],humans=e['humans'])
        if e['views']:
            # Only the authenticated player's projection crosses the wire.
            if me<len(e['views']):
                result.update(e['views'][me])
            if e['status']!='Ready' or state['paused']:
                result.pop('prompt',None)
        else:
            result.update(seats=[],actor=-1,sequence=0)
        result['prioritySeat']=result.get('priority',-1)
        result['priority']=priority.view(e,me)
        d=e.get('decision',{})
        result['canRespond']=bool(
            result.get('actor')==me and d.get('priority') and d.get('canRespond')
            and result.get('stack') and not state['paused'] and e['status']=='Ready'
        )
        if state['paused']:
            result['priority'].update(open=False, **{'pass':False})
        if state.get('requirePresence'):
            result.update(build_lobby_info(state))
        if 'diceRoll' in state:
            result['diceRoll'] = state['diceRoll']
        return result
    if 'casual' in state:
        view['casual'] = casual.project(state)
    view.update(turn=state['turn'], log=state['log'], me=me, seats=[], hand=seats[me]['hand'], choice=seats[me]['choice'])
    if me == 0 or state.get('requirePresence'):
        view['invite'] = state['invite']
    if state.get('requirePresence'):
        view.update(build_lobby_info(state))
    for i, p in enumerate(seats):
        public = {k: p[k] for k in ('name', 'life', 'tokens', 'die', 'ping',
                                     'discard', 'reveal')}
        public.update(deck=len(p['deck']), hand=len(p['hand']), board=[])
        for piece in p['board']:
            shown = {k: piece[k] for k in ('x', 'y', 'a', 'down', 'count')}
            shown['id'] = piece['id'] if i == me or not piece['down'] else 0
            public['board'].append(shown)
        view['seats'].append(public)
    return view


PARAMS = dict.fromkeys('draw shuffle peek keep bottom suspend resume roll pass'.split(), '')
PARAMS.update(ping='target x y', life='delta', token='delta', place='id x y a down',
              hand='id index', turn='id', flip='id', counter='id delta',
              discard='id', reveal='id')


def change(state, p, q):
    cmd = string(q, 'cmd')
    check(cmd in PARAMS)
    fields(q, 'v op token room rev request cmd ' + PARAMS[cmd])
    if cmd in ('suspend', 'resume'):
        check(state['paused'] == (cmd == 'resume'), 'Already in that state')
        state['paused'] = cmd == 'suspend'
        return
    check(not state['paused'], 'Table suspended')
    check(bool(p['choice']) == (cmd in ('keep', 'bottom')), 'Check pending choice')
    deck, hand, board = p['deck'], p['hand'], p['board']
    if 'delta' in q:
        delta = integer(q, 'delta', -1, 1)
        check(delta)
    if cmd == 'pass':
        check(state['seats'][state['turn']] is p, 'Only the active player can pass')
        check(len(state['seats']) > 1, 'Waiting for a second player')
        state['turn'] = (state['turn'] + 1) % len(state['seats'])
    elif cmd in ('draw', 'peek'):
        check(deck, 'Empty deck')
        if cmd == 'draw':
            hand.append(deck.pop())
        else:
            p['choice'] = deck[-1]
    elif cmd in ('keep', 'bottom'):
        if cmd == 'bottom':
            deck.insert(0, deck.pop())
        p['choice'] = 0
    elif cmd == 'shuffle':
        random.shuffle(deck)
    elif cmd == 'roll':
        p['die'] = random.randint(1, 6)
    elif cmd == 'ping':
        target = integer(q, 'target', -1, len(state['seats']) - 1)
        p['ping'] = None if target == -1 else [
            target, integer(q, 'x', 0, 1280), integer(q, 'y', 0, 800), state['rev'] + 1]
    elif cmd == 'life':
        p['life'] += delta
        check(abs(p['life']) <= 9999)
    elif cmd == 'token':
        p['tokens'] += delta
        check(0 <= p['tokens'] <= 999)
    else:
        card = integer(q, 'id', 1, 40)
        piece = next((b for b in board if b['id'] == card), None)
        if cmd in ('counter', 'turn', 'flip'):
            check(piece, 'Select your own permanent')
            if cmd == 'counter':
                piece['count'] += delta
                check(0 <= piece['count'] <= 999)
            elif cmd == 'turn':
                piece['a'] = 90 - piece['a']
            else:
                piece['down'] = not piece['down']
            return
        if piece:
            board.remove(piece)
        elif card in hand:
            hand.remove(card)
        elif cmd == 'hand' and card in p['discard']:
            p['discard'].remove(card)
        elif cmd == 'hand' and card in p['reveal']:
            p['reveal'].remove(card)
        else:
            raise Reject('Card unavailable')
        if cmd == 'place':
            check(type(q['down']) is bool)
            angle = integer(q, 'a', 0, 90)
            check(angle in (0, 90))
            board.append(dict(id=card, x=integer(q, 'x', 84, 1196),
                              y=integer(q, 'y', 145, 480), down=q['down'],
                              a=angle, count=piece['count'] if piece else 0))
        elif cmd == 'hand':
            hand.insert(integer(q, 'index', 0, 40), card)
        else:
            p[cmd].append(card)


def record(state, name, message):
    # Never interpolate request bodies, private zones, card IDs or decisions.
    if message:
        state['log'].append([name, message])
        state['log'] = state['log'][-80:]


def public_action(state, p, q):
    cmd = q['cmd']
    if 'engine' in state:
        if cmd in ('suspend','resume'):
            if cmd == 'resume' and state.get('requirePresence'):
                miss = missing_players(state)
                check(not miss, 'Waiting for all players: ' + ', '.join(miss))
                check(not state.get('waitingForJoin'), 'Waiting for all players to join')
                state['autoPaused'] = False
            change(state,p,q)
            return True
        if cmd=='pace':
            fields(q,'op v room token request rev cmd ms')
            seat_id=state['seats'].index(p)
            check(0<=seat_id<state['engine']['humans'],'Decision unavailable')
            ms=integer(q,'ms',0,5000)
            state['botPace']=ms/1000.0
            return False
        e=state['engine']
        # Hold/cancel can only revoke permission. Honor them at the next
        # uncommitted opportunity, even if another pass beat the packet.
        revoke=cmd=='plan' and q.get('mode') in ('hold','cancel','stop')
        available=e['status']=='Ready' or (revoke and e['status']=='Resolving')
        check(available and not state['paused'],'Decision unavailable')
        seat_id=state['seats'].index(p)
        check(0<=seat_id<len(e['views']),'Decision unavailable')
        v=e['views'][seat_id]
        priority.ensure(e)
        if cmd=='plan':
            fields(q,'op v room token request rev cmd sequence context planVersion mode point')
            mode=string(q,'mode',16)
            pt=q.get('point')
            check(type(pt) is str and len(pt)<=32,'Invalid point')
            pt.encode()
            if mode not in ('go','stop'):
                check(pt=='','Invalid point')
            d=e.get('decision',{})
            ctx=string(q,'context',128)
            check(revoke or ctx==d.get('context',''),'Stale context')
            plan_ver=integer(q,'planVersion',0,2**31-1)
            current_version=e['plans'][seat_id]['version']
            # A Hold queued immediately behind Go may predate its private
            # acknowledgement. It can only remove authority to pass.
            check(plan_ver==current_version or (mode=='hold' and plan_ver<current_version),
                  'Stale plan version')
            seq=integer(q,'sequence',1,2**31-1)
            if revoke:
                check(seq<=v['sequence'],'Stale decision')
            elif mode=='early':
                check(d['first']<=seq<=v['sequence'] and v['sequence']==len(e['journal'])+1,'Stale decision')
            else:
                check(seq==v['sequence']==len(e['journal'])+1,'Stale decision')
            if priority.plan(e,seat_id,mode,pt,check):
                check(v['actor']==seat_id and 'prompt' in v,'Not your decision')
                e.pop('drawFrom',None)
                e['journal'].append({'seat':seat_id,'sequence':v['sequence'],'index':0})
                e['status']='Resolving'
                return True
            return False
        keys='op v room token request rev cmd sequence index'
        if 'planVersion' in q:
            check(integer(q,'planVersion',0,2**31-1)==e['plans'][seat_id]['version'],'Stale plan version')
            keys+=' planVersion'
        fields(q,keys)
        check(cmd=='answer','Invalid command')
        check(v['actor']==seat_id and 'prompt' in v,'Not your decision')
        seq=integer(q,'sequence',1,2**31-1)
        check(seq==v['sequence']==len(e['journal'])+1,'Stale decision')
        idx=integer(q,'index',0,len(v['prompt']['options'])-1)
        priority.manual(e,seat_id,idx)
        priority.note_answer(e,seat_id,seq,idx)
        e['journal'].append({'seat':seat_id,'sequence':seq,'index':idx})
        e['status']='Resolving'
        return True
    old_hand = len(p['hand'])
    change(state, p, q)
    messages = {
        'draw': 'Drew a card', 'roll': f"Rolled a {p['die']}",
        'life': f"Life now {p['life']}", 'token': f"Tokens now {p['tokens']}",
        'turn': 'Turned a card', 'flip': 'Flipped a card',
        'discard': 'Discarded a card', 'reveal': 'Revealed a card',
        'suspend': 'Suspended the table', 'resume': 'Resumed the table',
        'pass': 'Passed the turn',
    }
    if cmd == 'place' and len(p['hand']) < old_hand:
        messages[cmd] = 'Played face down' if q['down'] else 'Played a card'
    if cmd == 'hand' and len(p['hand']) > old_hand:
        messages[cmd] = 'Returned a card to hand'
    if cmd == 'counter':
        messages[cmd] = 'Added a counter' if q['delta'] > 0 else 'Removed a counter'
    if cmd == 'ping' and p['ping']:
        messages[cmd] = 'Pinged ' + state['seats'][q['target']]['name'][:14]
    record(state, p['name'], messages.get(cmd))


def dispatch(db, q):
    check(type(q) is dict)
    check(type(q.get('v')) is int and q['v'] == VERSION['protocol'],
          'Protocol mismatch. Use Hearth P2.2')
    op = string(q, 'op')
    if op in ('register', 'login'):
        return authenticate(db, q)
    if op not in ('view', 'lobby', 'decks', 'deck_preview'):
        db.execute('BEGIN IMMEDIATE')
    token = digest(string(q, 'token'))
    user = db.execute('SELECT name FROM sessions WHERE id=? AND expires>?',
                      (token, int(time.time()))).fetchone()
    check(user, 'Sign in again')
    name = user[0]
    if op == 'logout':
        db.execute('DELETE FROM sessions WHERE id=?', (token,))
        return dict(ok=True)
    if op == 'decks':
        fields(q, 'v op token')
        if deck_catalog_fn is not None:
            return dict(decks=deck_catalog_fn())
        return dict(decks=[
            dict(id='starter', name='Starter Commander 2022', format='commander', source='server'),
            dict(id='training', name='Rat Colony Training', format='commander', source='server'),
        ])
    if op == 'deck_preview':
        fields(q, 'v op token deckId')
        deck_id = string(q, 'deckId', 96)
        check(deck_preview_fn is not None, 'Deck preview unavailable')
        info = deck_preview_fn(deck_id)
        check(info is not None, 'Deck not found')
        return dict(deck=info)
    if op == 'lobby':
        fields(q, 'v op token')
        rooms = []
        for row, in db.execute('SELECT state FROM rooms JOIN members USING(room) WHERE name=?',
                               (name,)):
            s = json.loads(row)
            sync_presence_pause(s)
            entry = dict(room=s['room'], capacity=s['capacity'],
                         names=[p['name'] for p in s['seats']],
                         paused=bool(s.get('paused')),
                         invite=s.get('invite', ''),
                         mode=s.get('menuMode', 'engine' if 'engine' in s else 'manual'),
                         missing=s.get('missingPlayers', []),
                         waitingForJoin=bool(s.get('waitingForJoin')),
                         expectedHumans=s.get('expectedHumans', s['capacity']),
                         host=s['seats'][0]['name'] if s.get('seats') else '')
            if 'engine' in s:
                entry['status'] = s['engine'].get('status', 'Starting')
                entry['turn'] = s['engine']['views'][0].get('turn', 0) if s['engine'].get('views') else 0
            else:
                entry['status'] = 'Free play'
                entry['turn'] = s.get('turn', 0)
            rooms.append(entry)
        return dict(rooms=rooms)
    if op == 'create':
        settings = None
        require_presence = bool(q.get('requirePresence'))
        expected_humans = None
        menu_mode = None
        if q.get('menuMode') is not None:
            menu_mode = string(q, 'menuMode', 24)
            check(menu_mode in ('starter', 'training', 'manual'), 'Unknown mode')
        if q.get('expectedHumans') is not None:
            expected_humans = integer(q, 'expectedHumans', 1, 4)
        if 'life' in q:
            fields(q, 'v op token capacity life hand')
            settings = dict(life=integer(q,'life',1,99), hand=integer(q,'hand',1,10))
        else:
            allowed = {'v', 'op', 'token', 'capacity'}
            if 'requirePresence' in q: allowed.add('requirePresence')
            if 'expectedHumans' in q: allowed.add('expectedHumans')
            if 'menuMode' in q: allowed.add('menuMode')
            if 'useLobby' in q: allowed.add('useLobby')
            if 'deckId' in q: allowed.add('deckId')
            check(set(q) <= allowed and {'v', 'op', 'token', 'capacity'} <= set(q))
        cap = integer(q, 'capacity', 2, 4)
        if expected_humans is not None:
            check(1 <= expected_humans <= cap, 'Invalid human count')
        room, invite = secrets.token_urlsafe(16), secrets.token_urlsafe(6)
        s = dict(room=room, invite=invite, capacity=cap,
                 turn=0, log=[[name, "Opened the table"]], seats=[seat(name,settings)],
                 versions=VERSION, paused=False, rev=1)
        if 'deckId' in q and q.get('deckId'):
            deck_id = string(q, 'deckId', 96)
            s['deckChoices'] = {name: deck_id}
        if require_presence:
            s['requirePresence'] = True
            s['expectedHumans'] = expected_humans or cap
            s['menuMode'] = menu_mode or 'manual'
            s['autoPaused'] = False
            if bool(q.get('useLobby')) and (s['expectedHumans'] > 1 or s['menuMode'] == 'starter'):
                s['useLobby'] = True
                s['inLobby'] = True
                s['paused'] = True
                s['hasStarted'] = False
            touch_presence(room, name)
            sync_presence_pause(s)
        if settings:
            s['casual'] = settings
            record(s,name,f"Casual · {settings['life']} life · {settings['hand']} cards")
        db.execute('INSERT INTO rooms VALUES (?,?,?)', (room, invite, json.dumps(s)))
        db.execute('INSERT INTO members VALUES (?,?)', (room, name))
        if (require_presence and not s.get('inLobby')
                and menu_mode in ('starter', 'training') and engine_factory is not None):
            if s['expectedHumans'] == 1:
                queue_engine_start(room, cap, 1, menu_mode)
        return project(s, name)
    if op == 'join':
        fields(q, 'v op token invite')
        row = db.execute('SELECT state FROM rooms WHERE invite=?',
                         (string(q, 'invite'),)).fetchone()
    else:
        row = db.execute('SELECT state FROM rooms JOIN members USING(room) WHERE room=? AND name=?',
                         (string(q, 'room'), name)).fetchone()
    check(row, 'Room unavailable')
    s = json.loads(row[0])
    if 'engine' in s:
        allowed_ops = ('view', 'action', 'join', 'leave', 'start_lobby', 'delete_room') if s.get('requirePresence') else ('view', 'action', 'delete_room')
        check(op in allowed_ops, 'Provider seats locked')
        check(s['versions']['protocol']==VERSION['protocol'],'Table version mismatch')
    else:
        check(s['versions']==VERSION,'Table version mismatch')
    # P2.1 rooms keep their seats and cards. Old markers must not chime.
    s.setdefault('turn', 0)
    s.setdefault('log', [])
    for participant in s['seats']:
        participant.pop('point', None)
        participant.setdefault('ping', None)
    room = s['room']
    if op == 'join':
        if any(p['name'] == name for p in s['seats']):
            if s.get('requirePresence'):
                touch_presence(room, name)
                if sync_presence_pause(s):
                    s['rev'] += 1
                    db.execute('UPDATE rooms SET state=? WHERE room=?', (json.dumps(s), room))
                if ('engine' in s and not s.get('inLobby') and engine_factory is not None
                        and room not in active_providers and _can_restart_engine(s)):
                    queue_engine_start(room, s['capacity'], s['expectedHumans'], s.get('menuMode', 'starter'))
            return project(s, name)
        if s.get('locked'):
            raise Reject('Only original players can rejoin this game')
        check(len(s['seats']) < s['capacity'], 'Room full')
        if s.get('requirePresence'):
            check(len(s['seats']) < s.get('expectedHumans', s['capacity']),
                  'Only original players can rejoin this game')
        else:
            check(not s['paused'], 'Table suspended')
        db.execute('INSERT INTO members VALUES (?,?)', (room, name))
        s.pop('undo',None)
        s['seats'].append(seat(name,s.get('casual')))
        record(s, name, 'Joined the table')
        if s.get('requirePresence'):
            touch_presence(room, name)
            sync_presence_pause(s)
            if (not s.get('inLobby') and not s.get('waitingForJoin')
                    and s.get('menuMode') in ('starter', 'training')
                    and 'engine' not in s and engine_factory is not None):
                queue_engine_start(room, s['capacity'], s['expectedHumans'], s['menuMode'])
    elif op == 'select_deck':
        fields(q, 'v op token room deckId')
        check('engine' not in s, 'Game already started')
        deck_id = string(q, 'deckId', 96)
        s.setdefault('deckChoices', {})[name] = deck_id
        s.setdefault('readyMap', {})[name] = False
    elif op == 'ready':
        fields(q, 'v op token room ready')
        check('engine' not in s, 'Game already started')
        want = q.get('ready')
        check(type(want) is bool, 'Invalid ready state')
        if want and s.get('menuMode') == 'starter':
            check(bool((s.get('deckChoices') or {}).get(name)), 'Select a deck before readying up')
        s.setdefault('readyMap', {})[name] = want
    elif op == 'start_lobby':
        fields(q, 'v op token room')
        check(s.get('requirePresence'), 'Lobby not enabled')
        check(name == s['seats'][0]['name'], 'Only the host can start the game')
        touch_presence(room, name)
        sync_presence_pause(s)
        check(not s.get('waitingForJoin'), 'Waiting for all players to join')
        miss = missing_players(s)
        check(not miss, 'Waiting for all players: ' + ', '.join(miss))
        if s.get('menuMode') == 'starter' and 'engine' not in s:
            choices = s.get('deckChoices', {})
            missing_decks = [p['name'] for p in s['seats'] if not choices.get(p['name'])]
            check(not missing_decks, 'Waiting for deck selection: ' + ', '.join(missing_decks))
            ready_map = s.get('readyMap', {})
            not_ready = [p['name'] for p in s['seats'] if not ready_map.get(p['name'])]
            check(not not_ready, 'Waiting for players to ready up: ' + ', '.join(not_ready))
        s['inLobby'] = False
        s['hasStarted'] = True
        s['locked'] = True
        s['paused'] = False
        s['autoPaused'] = False
        if (s.get('menuMode') in ('starter', 'training') and engine_factory is not None
                and ('engine' not in s or (room not in active_providers and _can_restart_engine(s)))):
            queue_engine_start(room, s['capacity'], s['expectedHumans'], s['menuMode'])
    elif op == 'delete_room':
        fields(q, 'v op token room')
        check(s.get('seats') and name == s['seats'][0]['name'],
              'Only the creator can delete this game')
        with presence_lock:
            presence.pop(room, None)
        queue_engine_stop(room)
        db.execute('DELETE FROM receipts WHERE room=?', (room,))
        db.execute('DELETE FROM members WHERE room=?', (room,))
        db.execute('DELETE FROM rooms WHERE room=?', (room,))
        return dict(ok=True, deleted=room)
    elif op == 'leave':
        fields(q, 'v op token room')
        drop_presence(room, name)
        if s.get('requirePresence'):
            was_paused = s.get('paused', False)
            sync_presence_pause(s)
            if not was_paused and s.get('paused'):
                s['autoPaused'] = True
            s['rev'] += 1
            db.execute('UPDATE rooms SET state=? WHERE room=?', (json.dumps(s), room))
        return dict(ok=True)
    elif op == 'action':
        request = string(q, 'request')
        accepted = db.execute('INSERT OR IGNORE INTO receipts VALUES (?,?,?)',
                              (room, name, request))
        check(accepted.rowcount, 'Duplicate request')
        p = next(p for p in s['seats'] if p['name'] == name)
        cmd = string(q,'cmd')
        rev = integer(q, 'rev', 0, 2**63 - 1)
        if 'engine' in s and (cmd == 'pace' or (cmd == 'plan' and q.get('mode') in ('early','hold','cancel','stop'))):
            check(rev <= s['rev'], 'Stale view. Try again')
        else:
            check(rev == s['rev'], 'Stale view. Try again')
        if cmd == 'resume' and s.get('requirePresence'):
            touch_presence(room, name)
            miss = missing_players(s)
            check(not miss, 'Waiting for all players: ' + ', '.join(miss))
            check(not s.get('waitingForJoin'), 'Waiting for all players to join')
            s['autoPaused'] = False
        if s.get('requirePresence'):
            touch_presence(room, name)
            if sync_presence_pause(s) and cmd not in ('suspend', 'resume', 'pace'):
                s['autoPaused'] = bool(s.get('paused'))
                s['rev'] += 1
                db.execute('UPDATE rooms SET state=? WHERE room=?', (json.dumps(s), room))
                return project(s, name)
        if 'casual' in s:
            if cmd in ('request_undo','approve_undo','reject_undo'):
                fields(q,'v op token room rev request cmd')
            casual.apply(s,p,q,public_action,record,check)
        else:
            if public_action(s,p,q) is False:
                db.execute('UPDATE rooms SET state=? WHERE room=?', (json.dumps(s), room))
                return project(s, name)
    else:
        check(op == 'view')
        fields(q, 'v op token room')
        if s.get('requirePresence'):
            touch_presence(room, name)
            was_paused = s.get('paused', False)
            changed = sync_presence_pause(s)
            if not was_paused and s.get('paused') and not s.get('waitingForJoin'):
                s['autoPaused'] = True
            if changed:
                s['rev'] += 1
                db.execute('UPDATE rooms SET state=? WHERE room=?', (json.dumps(s), room))
            if (not s.get('inLobby') and 'engine' not in s and not s.get('waitingForJoin')
                    and s.get('menuMode') in ('starter', 'training')
                    and engine_factory is not None):
                queue_engine_start(room, s['capacity'], s['expectedHumans'], s['menuMode'])
            elif (not s.get('inLobby') and 'engine' in s and engine_factory is not None and room not in active_providers
                    and _can_restart_engine(s)):
                queue_engine_start(room, s['capacity'], s['expectedHumans'], s.get('menuMode', 'starter'))
        return project(s, name)
    s['rev'] += 1
    db.execute('UPDATE rooms SET state=? WHERE room=?', (json.dumps(s), room))
    return project(s, name)


def check_auth_rate(ip):
    now = time.monotonic()
    with auth_rate_lock:
        recent = [t for t in auth_attempts.get(ip, ()) if now - t < AUTH_WINDOW]
        if len(recent) >= MAX_AUTH_ATTEMPTS:
            auth_attempts[ip] = recent
            raise Reject('Too many sign-in attempts. Wait a minute.')
        recent.append(now)
        auth_attempts[ip] = recent


class API(BaseHTTPRequestHandler):
    protocol_version = 'HTTP/1.1'
    disable_nagle_algorithm = True  # Small TLS headers and bodies should arrive together.

    def log_message(self, *args):
        pass  # Never emit client-controlled URLs, token material or private payloads.

    def client_ip(self):
        if getattr(self.server, 'trust_proxy', False):
            fwd = self.headers.get('X-Forwarded-For', '')
            if fwd:
                return fwd.split(',', 1)[0].strip()[:64]
        return self.client_address[0]

    def do_GET(self):
        root = getattr(self.server, 'static_root', None) or static_root
        if root is None:
            self.send_error(404)
            return
        raw_path = self.path.split('?', 1)[0].split('#', 1)[0]
        if '\x00' in raw_path or '\\' in raw_path:
            self.send_error(400)
            return
        rel = 'web/index.html' if raw_path in ('/', '/index.html') else raw_path.lstrip('/')
        if rel in ('styles.css', 'app.js', 'favicon.ico'):
            rel = 'web/' + rel
        if rel.startswith('web/'):
            base = (Path(root) / 'web').resolve()
        elif rel.startswith('assets/table/') or rel.startswith('assets/audio/'):
            base = (Path(root) / 'assets').resolve()
        else:
            self.send_error(404)
            return
        target = (Path(root) / rel).resolve()
        if (not target.is_relative_to(base) or not target.is_file()
                or target.suffix.lower() not in STATIC_TYPES):
            self.send_error(404)
            return
        data = target.read_bytes()
        ctype = STATIC_TYPES[target.suffix.lower()]
        cache = 'max-age=86400' if rel.startswith('assets/') else 'no-cache'
        self.send_response(200)
        self.send_header('Content-Type', ctype)
        self.send_header('X-Content-Type-Options', 'nosniff')
        self.send_header('Cache-Control', cache)
        self.send_header('Content-Length', str(len(data)))
        self.end_headers()
        self.wfile.write(data)

    def do_POST(self):
        try:
            self.close_connection = True
            check(self.path == '/' and 'Transfer-Encoding' not in self.headers)
            check(len(self.headers.get_all('Content-Length', [])) == 1)
            length = int(self.headers['Content-Length'])
            check(0 < length <= 8192)
            body = self.rfile.read(length)
            self.close_connection = self.headers.get('Connection', '').lower() == 'close'
            payload = json.loads(body)
            if isinstance(payload, dict) and payload.get('op') in ('login', 'register'):
                check_auth_rate(self.client_ip())
            with closing(sqlite3.connect(database)) as db, db:
                result = dispatch(db, payload)
            start_errors = flush_engine_starts()
            if isinstance(result, dict) and result.get('room') in start_errors:
                result['engineError'] = start_errors[result['room']]
        except Reject as exc:
            result = dict(error=str(exc))
        except (ValueError, KeyError, RecursionError):
            result = dict(error='Invalid request')
        except sqlite3.Error:
            result = dict(error='Storage unavailable')
        data = json.dumps(result, separators=(',', ':')).encode()
        self.send_response(200)
        self.send_header('Content-Type', 'application/json')
        self.send_header('Cache-Control', 'no-store')
        self.send_header('Content-Length', str(len(data)))
        self.end_headers()
        self.wfile.write(data)


class Server(ThreadingHTTPServer):
    daemon_threads = True
    allow_reuse_address = True
    trust_proxy = False
    context = None

    def finish_request(self, request, address):
        request.settimeout(12)
        try:
            ctx = getattr(self, 'context', None)
            if ctx is not None:
                with ctx.wrap_socket(request, server_side=True) as sock:
                    super().finish_request(sock, address)
            else:
                super().finish_request(request, address)
        except (ssl.SSLError, ConnectionError, TimeoutError):
            pass  # Client went away. A committed transaction still stands.


def initialize(root):
    global database, registration
    root = Path(root)
    root.mkdir(parents=True, exist_ok=True)
    database = root / 'league.sqlite'
    secret = root / 'register'
    if not secret.exists():
        with secret.open('x') as f:
            f.write(secrets.token_urlsafe(24))
    registration = secret.read_bytes().strip()
    cert, key = root / 'cert.pem', root / 'key.pem'
    if not cert.exists() and not key.exists():
        subprocess.run(['openssl', 'req', '-x509', '-newkey', 'ec',
                        '-pkeyopt', 'ec_paramgen_curve:prime256v1', '-nodes',
                        '-days', '365', '-subj', '/CN=Hearth',
                        '-addext', 'subjectAltName=IP:127.0.0.1',
                        '-out', cert, '-keyout', key], check=True, stderr=subprocess.DEVNULL)
    with closing(sqlite3.connect(database)) as db:
        db.executescript("""
            PRAGMA journal_mode=WAL;
            CREATE TABLE IF NOT EXISTS users(name TEXT PRIMARY KEY, hash BLOB);
            CREATE TABLE IF NOT EXISTS sessions(id BLOB PRIMARY KEY, name TEXT, expires INTEGER);
            CREATE TABLE IF NOT EXISTS rooms(room TEXT PRIMARY KEY, invite TEXT UNIQUE, state TEXT);
            CREATE TABLE IF NOT EXISTS members(room TEXT, name TEXT, PRIMARY KEY(room,name));
            CREATE TABLE IF NOT EXISTS receipts(room TEXT, name TEXT, request TEXT,
                                                PRIMARY KEY(room,name,request));
        """)
    return cert, key


if __name__ == '__main__':
    os.umask(0o077)
    cert, key = initialize(sys.argv[1])
    with Server(('127.0.0.1', int(sys.argv[2])), API) as server:
        server.context = ssl.SSLContext(ssl.PROTOCOL_TLS_SERVER)
        server.context.load_cert_chain(cert, key)
        print(server.server_port, flush=True)
        server.serve_forever()

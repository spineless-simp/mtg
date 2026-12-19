"""Local provider supervisor. One JVM per table, with a committed answer journal."""
import hashlib
import json
import os
from pathlib import Path
import re
import secrets
import shutil
import sqlite3
import subprocess
import threading
import tempfile
import time
import priority
import plays
from contextlib import closing

ROOT = Path(__file__).resolve().parents[1]
BUILD = ROOT/'build/P3.10'
LIB = Path(os.getenv('XMAGE_LIB', Path.home()/'.cache/hearth/xmage-1.4.63V2')).resolve()
JAVA_DIR = Path(os.getenv('HEARTH_JAVA_HOME', Path.home()/'.cache/hearth/java-27')).resolve()
MIN_JAVA_MAJOR = 27
VERSION = "xmage-1.4.63V2-hearth-2"


def java_major_version(java_bin):
    """Return the integer major Java version for `java_bin`, or None if unavailable."""
    if not java_bin:
        return None
    try:
        proc = subprocess.run([str(java_bin), '-version'], capture_output=True, text=True, timeout=5)
    except (OSError, subprocess.SubprocessError):
        return None
    out = (proc.stderr or '') + '\n' + (proc.stdout or '')
    match = re.search(r'version "(\d+)(?:\.(\d+))?', out)
    if not match:
        return None
    major = int(match.group(1))
    if major == 1 and match.group(2):
        return int(match.group(2))
    return major


def find_java():
    """Locate a Java runtime, preferring JAVA_BIN, system Java >= 27, or cached JRE 27."""
    env_bin = os.getenv('JAVA_BIN')
    if env_bin and Path(env_bin).is_file() and os.access(env_bin, os.X_OK):
        return str(Path(env_bin))
    cached = JAVA_DIR / 'bin' / 'java'
    sys_java = shutil.which('java')
    if sys_java:
        ver = java_major_version(sys_java)
        if ver is not None and ver >= MIN_JAVA_MAJOR:
            return sys_java
    if cached.is_file() and os.access(cached, os.X_OK):
        return str(cached)
    return sys_java
SCENARIO_ANSWERS = (
    {'seat': 0, 'sequence': 1, 'index': 1},
    {'seat': 0, 'sequence': 2, 'index': 0},
    {'seat': 0, 'sequence': 3, 'index': 0},
)
SCENARIO_STEPS = (
    ('Starting game', 'ASK', 1, 'Keep', True),
    ('upkeep', 'SELECT', 0, 'Pass priority', True),
    ('draw step', 'SELECT', 0, 'Pass priority', True),
    ('precombat main step', 'SELECT', None, None, False),
)


def _is_solo_commander_quick(humans, fmt, quick):
    """Return True if match parameters specify a solo Commander quick game."""
    return not isinstance(humans, bool) and humans == 1 and fmt == 'commander' and quick is True


def _is_valid_hash_list(hashes, count):
    """Return True if hashes is a list of `count` sha256 hex digest strings."""
    return (
        isinstance(hashes, list)
        and len(hashes) == count
        and all(isinstance(h, str) and len(h) == 64 and all(c in '0123456789abcdef' for c in h) for h in hashes)
    )


def _make_checkpoint(e):
    """Build the private opening checkpoint snapshot from step-4 engine state."""
    return {
        'hashes': list(e['hashes'][:4]),
        'journal': [dict(a) for a in e['journal'][:3]],
        'seed': e['seed'],
        'key': e['key'],
        'humans': e['humans'],
        'format': e['format'],
        'quick': e['quick'],
    }


def _rewind_scenario(state, e):
    """Validate scenario checkpoint and rewind state back to the step-4 opening."""
    cp = e.get('checkpoint')
    expected_journal = [dict(a) for a in SCENARIO_ANSWERS]
    if (
        e.get('scenario') is not True
        or not _is_solo_commander_quick(e.get('humans'), e.get('format'), e.get('quick'))
        or ('rules' in state['versions'] and state['versions']['rules'] != 'commander')
        or not isinstance(cp, dict)
        or not _is_solo_commander_quick(cp.get('humans'), cp.get('format'), cp.get('quick'))
        or cp.get('seed') != e.get('seed')
        or cp.get('key') != e.get('key')
        or not _is_valid_hash_list(cp.get('hashes'), 4)
        or cp.get('journal') != expected_journal
        or not isinstance(e.get('hashes'), list)
        or len(e['hashes']) < 4
        or e['hashes'][:4] != cp['hashes']
        or not isinstance(e.get('journal'), list)
        or len(e['journal']) < 3
        or e['journal'][:3] != expected_journal
    ):
        raise RuntimeError('Cannot rewind: missing or invalid scenario opening checkpoint.')
    e['hashes'] = list(cp['hashes'])
    e['journal'] = [dict(a) for a in cp['journal']]
    e['views'] = []
    e['decision'] = {}
    e.pop('drawFrom', None)
    e['plans'] = [dict(priority.new(), full=True) for _ in range(e['humans'])]
    e['status'] = 'Recovering'
    state['paused'] = False


def _sync_hash(e, position, current):
    """Verify an existing hash at position or append current if at the frontier."""
    hashes = e['hashes']
    if position < len(hashes):
        if hashes[position] != current:
            raise ReplayError()
        return False
    if position == len(hashes):
        hashes.append(current)
        return True
    raise ReplayError()


def _validate_scenario_view(position, views):
    """Validate expected prompt structure for scenario opening steps 1-4."""
    if position >= len(SCENARIO_STEPS):
        return
    if not views or not isinstance(views[0], dict):
        raise ReplayError()
    view = views[0]
    phase, kind, opt_idx, opt_label, require_empty_stack = SCENARIO_STEPS[position]
    actor = view.get('actor')
    if isinstance(actor, bool) or actor != 0:
        raise ReplayError()
    if view.get('phase') != phase:
        raise ReplayError()
    prompt = view.get('prompt', {})
    if prompt.get('type') != kind or (require_empty_stack and view.get('stack') != []):
        raise ReplayError()
    if opt_idx is not None:
        options = prompt.get('options', [])
        if opt_idx >= len(options) or options[opt_idx] != opt_label:
            raise ReplayError()


def digest(views):
    return hashlib.sha256(json.dumps(views,sort_keys=True,separators=(',',':')).encode()).hexdigest()


def read(db, room):
    return json.loads(db.execute('SELECT state FROM rooms WHERE room=?',(room,)).fetchone()[0])


def save(db, state):
    state['rev'] += 1
    db.execute('UPDATE rooms SET state=? WHERE room=?',(json.dumps(state),state['room']))


class Provider:
    def __init__(self, folder, room, humans, fmt, quick, scenario=False, rewind=False, *, seats=None, starter=None, starter_lines=None):
        if seats is None:
            seats = 3 if humans == 1 else humans
        if type(seats) is not int or not (2 <= seats <= 4 and 1 <= humans <= seats):
            raise ValueError("Invalid seat count")
        self.folder, self.room = folder, room
        self.db = folder/'league.sqlite'
        self.shutdown = threading.Event()
        self.proc = None
        if not (LIB/'mage-1.4.63.jar').is_file() or not (BUILD/'ids.jar').is_file():
            raise RuntimeError('XMage or bridge missing. See provider/README.md. Free table remains available.')
        java_bin = find_java()
        if not java_bin:
            raise RuntimeError('Java runtime missing (OpenJDK 27 required). Free table remains available.')
        self.java_bin = java_bin
        if (scenario or rewind) and not _is_solo_commander_quick(humans, fmt, quick):
            raise RuntimeError('Scenario mode requires a solo Commander quick game.')
        with closing(sqlite3.connect(self.db)) as db, db:
            db.execute('BEGIN IMMEDIATE')
            state = read(db,room)
            if 'engine' not in state:
                if rewind:
                    raise RuntimeError('Cannot rewind a table that has not been created.')
                engine_state = dict(
                    starter=list(starter_lines) if starter_lines is not None else (Path(starter).read_text().splitlines() if starter else None),
                    direct=True, pace=not scenario and humans < seats, seats=seats, views=[],
                    journal=[dict(a) for a in SCENARIO_ANSWERS] if scenario else [],
                    hashes=[],
                    plans=[dict(priority.new(), full=True) if scenario else priority.new() for _ in range(humans)],
                    decision={},
                    quick=quick,
                    format=fmt,
                    humans=humans,
                    seed=secrets.randbits(63),
                    key=secrets.token_hex(32),
                    status='Starting',
                )
                if scenario:
                    engine_state['scenario'] = True
                state['engine'] = engine_state
                state['versions'].update(engine=VERSION,deck='starter-scd-1' if starter else {'tabletop':'night-2','priority':'priority-1'}.get(fmt,'colony-1'),rules=fmt,catalog='xmage-1.4.63')
            e=state['engine']
            if e.get('seats', 3)!=seats or bool(e.get('scenario'))!=scenario or state['versions']['engine']!=VERSION or (e['humans'],e['format'],e['quick'])!=(humans,fmt,quick):
                raise RuntimeError('Incompatible saved match. Archive it with --reset to start a new game.')
            priority.ensure(e)
            if rewind:
                _rewind_scenario(state, e)
            elif e['status']=='Finished':
                self.thread=None
                return
            else:
                e['status']='Recovering' if e['hashes'] else 'Starting'
            save(db,state)
        self.thread=threading.Thread(target=self.run,daemon=True)
        self.thread.start()

    def close(self):
        self.shutdown.set()
        if self.proc and self.proc.poll() is None:
            self.proc.kill()
        if self.thread:
            self.thread.join(timeout=5)

    def run(self):
        try:
            with tempfile.TemporaryDirectory(dir=self.folder) as work, closing(sqlite3.connect(self.db)) as db:
                e=read(db,self.room)['engine']
                Path(work,'shuffle.seed').write_text(str(e['seed']))
                Path(work,'identities.key').write_bytes(bytes.fromhex(e['key']))
                args=[self.java_bin,'-Xmx900m','-javaagent:'+str(BUILD/'ids.jar'),'-cp',
                      str(BUILD/'java')+os.pathsep+str(LIB/'*'),'Bridge',str(e['humans']),
                      e['format'],'quick' if e['quick'] else 'full','replay']
                if e.get('starter'):
                    Path(work,'decks.txt').write_text('\n'.join(e['starter'])+'\n')
                    args.insert(1, '-Dhearth.starter=true')
                # Existing journals keep their original ordering and action set.
                if e.get('seats', 3) != 3: args.append('seats=' + str(e['seats']))
                if e.get('direct'):args.append('direct')
                if e.get('pace'):args.append('pace')
                self.proc=subprocess.Popen(args,cwd=work,stdin=subprocess.PIPE,stdout=subprocess.PIPE,
                                           stderr=subprocess.DEVNULL,text=True)
                try:
                    self.play(db,e)
                finally:
                    if self.proc.poll() is None:
                        self.proc.kill()
                    self.proc.wait()
                    self.proc.stdout.close()
                    self.proc.stdin.close()
        except Exception as exc:
            if self.shutdown.is_set():
                return
            error='Replay mismatch' if isinstance(exc,ReplayError) else 'Provider stopped'
            print(error+' ('+type(exc).__name__+'). Saved match preserved.',flush=True)
            with closing(sqlite3.connect(self.db)) as db,db:
                db.execute('BEGIN IMMEDIATE')
                state=read(db,self.room)
                state['engine']['status']=error
                save(db,state)

    @staticmethod
    def _interrupted(e, view):
        seat = view['actor']
        if not (0 <= seat < e['humans']):
            return False
        p = e['plans'][seat]
        pt = priority.point(view)
        return bool(p['hold'] or p['full'] or p['ack'] == 'hold:stay'
                    or (pt and p['stops'].get(pt) == view['turn']))

    def play(self,db,prior):
        pace_delay = float(os.getenv('HEARTH_BOT_PACE', '0.75'))
        position=0
        is_scenario=prior.get('scenario') is True
        if is_scenario:
            if not _is_solo_commander_quick(prior.get('humans'),prior.get('format'),prior.get('quick')):
                raise ReplayError()
            if prior.get('journal',[])[:3]!=[dict(a) for a in SCENARIO_ANSWERS]:
                raise ReplayError()
        while not self.shutdown.is_set():
            raw=self.proc.stdout.readline()
            if not raw:
                raise RuntimeError('Engine exited')
            envelope=json.loads(raw)
            views=envelope['views']
            if len(views)!=prior['humans'] or any(v['sequence']!=position+1 for v in views):
                raise ReplayError()
            # Resolve player targets against exact engine links. Keep new display
            # metadata separate from the existing saved-decision hash format.
            seat_links=envelope.pop('seatLinks')
            blocks=envelope.pop('blocks')
            prompt_meta=envelope.pop('promptMeta', None)
            d=envelope.pop('decision',{})
            current=digest(envelope)
            for v in views:
                if 'prompt' in v:
                    q=v['prompt']
                    if blocks:q['blocks']=blocks
                    if isinstance(prompt_meta, dict) and prompt_meta:q['meta']=prompt_meta
                    q['targetSeats']=[seat_links.index(link) if link in seat_links else -1 for link in q['links']]
            d=priority.normalize(views,d)
            if position<len(prior['hashes']) and current!=prior['hashes'][position]:
                raise ReplayError()
            if is_scenario:
                _validate_scenario_view(position,views)
            if position<len(prior['journal']):
                if is_scenario and position>=len(prior['hashes']):
                    # Persist opening hashes as each prepared answer is consumed so interruption recovers safely.
                    with db:
                        db.execute('BEGIN IMMEDIATE')
                        state=read(db,self.room)
                        if _sync_hash(state['engine'],position,current):
                            save(db,state)
                answer=prior['journal'][position]
            else:
                with db:
                    db.execute('BEGIN IMMEDIATE')
                    state=read(db,self.room)
                    e=state['engine']
                    is_new=_sync_hash(e,position,current)
                    priority.ensure(e)
                    priority.prepare(e,views,d,is_new)
                    for seat, view in enumerate(views):
                        prior_view = e['views'][seat] if e['views'] else {}
                        if is_new:
                            plays.collect(prior_view,view,seat,d,e['humans'])
                        else:
                            view['plays']=prior_view.get('plays',[])
                    is_bot = views[0]['actor'] >= e['humans']
                    auto_pass=False
                    auto_mana=None
                    if is_new:
                        auto_pass=priority.arrive(e,views,d) and not state['paused']
                        priority.update_draw(e,views,d,auto_pass)
                        if not auto_pass and not state['paused'] and 'autoMana' in d:
                            actor=views[0]['actor']
                            if 0<=actor<e['humans']:
                                p=e['plans'][actor]
                                if not p['full'] and not p['hold']:
                                    auto_mana=d['autoMana']
                    bot_stack = bool(views[0]['stack']) and views[0]['stack'][0].get('controller', -1) >= e['humans']
                    paced = bool(e.get('pace')) and pace_delay > 0 and (is_bot or (auto_pass and bot_stack))
                    e['views']=views
                    e['decision']=d
                    if 'diceRoll' not in state and views[0].get('active', -1) >= 0:
                        winner = views[0]['active']
                        total_seats = len(views[0].get('seats', [])) or e.get('seats', 3)
                        if 0 <= winner < total_seats:
                            top = secrets.randbelow(5) + 16  # 16..20
                            pool = list(range(1, top))
                            secrets.SystemRandom().shuffle(pool)
                            rolls = []
                            k = 0
                            for s_idx in range(total_seats):
                                if s_idx == winner:
                                    rolls.append(top)
                                else:
                                    rolls.append(pool[k % len(pool)])
                                    k += 1
                            state['diceRoll'] = dict(rolls=rolls, winner=winner)
                    if views[0]['actor']==-1:
                        e['status']='Finished'
                    elif paced:
                        e['status']='Resolving'
                    elif is_bot or auto_pass or auto_mana is not None:
                        idx=auto_mana if auto_mana is not None else 0
                        e['journal'].append({'seat':views[0]['actor'],'sequence':position+1,'index':idx})
                        e['status']='Resolving'
                    else:
                        e['status']='Ready'
                    if is_scenario and position==3 and 'checkpoint' not in e:
                        e['checkpoint']=_make_checkpoint(e)
                    save(db,state)
                    paused=state['paused']
                    entries=e['journal']
                    plan_ver = e['plans'][views[0]['actor']]['version'] if 0 <= views[0]['actor'] < e['humans'] else None
                if e['status']=='Finished':
                    return
                if len(entries)>position and not paused:
                    answer=entries[position]
                elif paced:
                    elapsed = 0.0
                    answer = None
                    while not self.shutdown.wait(0.02):
                        state = read(db, self.room)
                        cur_delay = float(state.get('botPace', pace_delay))
                        e_cur = state['engine']
                        entries = e_cur['journal']
                        if len(entries) > position and not state['paused']:
                            answer = entries[position]
                            break
                        if state['paused']:
                            continue
                        if plan_ver is not None and e_cur['plans'][views[0]['actor']]['version'] != plan_ver and self._interrupted(e_cur, views[0]):
                            with db:
                                db.execute('BEGIN IMMEDIATE')
                                state = read(db, self.room)
                                e_cur = state['engine']
                                if len(e_cur['journal']) <= position and self._interrupted(e_cur, views[0]):
                                    p_cur = e_cur['plans'][views[0]['actor']]
                                    if p_cur['hold']:
                                        p_cur['hold'] = False
                                        p_cur['ack'] = 'hold:' + (priority.point(views[0]) or views[0]['phase'])
                                    e_cur['status'] = 'Ready'
                                    save(db, state)
                                    break
                            continue
                        elapsed += 0.02
                        if elapsed >= cur_delay:
                            with db:
                                db.execute('BEGIN IMMEDIATE')
                                state = read(db, self.room)
                                e_cur = state['engine']
                                entries = e_cur['journal']
                                if len(entries) > position:
                                    answer = entries[position]
                                    break
                                if state['paused']:
                                    continue
                                if plan_ver is not None and e_cur['plans'][views[0]['actor']]['version'] != plan_ver and self._interrupted(e_cur, views[0]):
                                    p_cur = e_cur['plans'][views[0]['actor']]
                                    if p_cur['hold']:
                                        p_cur['hold'] = False
                                        p_cur['ack'] = 'hold:' + (priority.point(views[0]) or views[0]['phase'])
                                    e_cur['status'] = 'Ready'
                                    save(db, state)
                                    break
                                e_cur['journal'].append({'seat': views[0]['actor'], 'sequence': position + 1, 'index': 0})
                                e_cur['status'] = 'Resolving'
                                save(db, state)
                                answer = e_cur['journal'][position]
                            break
                    else:
                        return
                    if answer is None:
                        while not self.shutdown.wait(.018):
                            state=read(db,self.room)
                            entries=state['engine']['journal']
                            if len(entries)>position and not state['paused']:
                                answer=entries[position]
                                break
                        else:
                            return
                else:
                    while not self.shutdown.wait(.018):
                        state=read(db,self.room)
                        entries=state['engine']['journal']
                        if len(entries)>position and not state['paused']:
                            answer=entries[position]
                            break
                    else:
                        return
            position+=1
            if answer['sequence']!=position or answer['seat']!=views[0]['actor']:
                raise ReplayError()
            print(json.dumps(answer),file=self.proc.stdin,flush=True)


class ReplayError(Exception):
    pass

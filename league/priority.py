"""Private, per-seat authorizations. Only the provider may classify legal decisions."""
import hashlib
import json

POINTS = ('upkeep', 'draw', 'main1', 'combat', 'attackers', 'blockers', 'damage', 'main2', 'end', 'turn')
PHASES = {
    'upkeep': 'upkeep', 'draw step': 'draw', 'precombat main step': 'main1',
    'begin combat step': 'combat', 'declare attackers step': 'attackers',
    'declare blockers step': 'blockers', 'first combat damage': 'damage',
    'combat damage step': 'damage', 'postcombat main step': 'main2',
    'end turn step': 'end', 'end step': 'end',
}


def point(v):
    return PHASES.get(v.get('phase'), '')


def position(v):
    pt = point(v)
    if pt:
        return POINTS.index(pt)
    return {'Starting game': -1, 'untap step': -1, 'end of combat step': 6,
            'cleanup step': 8}.get(v.get('phase'))


def new():
    return dict(full=False, keep=False, hold=False, go='', stops={}, these=None,
                early='', repeat='', ack='', version=0, cast=None, mana=False)


def ensure(e):
    if 'plans' not in e:
        e['plans'] = [dict(new(), full=bool(e.get('scenario'))) for _ in range(e['humans'])]
        for key in ('deadline', 'remaining', 'tapWindow'):
            e.pop(key, None)


def normalize(views, d):
    """Fail closed if annotations do not match the actual answer list."""
    actor = views[0]['actor']
    q = views[actor].get('prompt', {}) if 0 <= actor < len(views) else {}
    options = q.get('options', [])
    kinds = d.get('kinds', [])
    d['priority'] = (d.get('priority') is True and q.get('type') == 'SELECT'
                     and options[:1] == ['Pass priority'] and kinds[:1] == ['pass']
                     and len(kinds) == len(options) and isinstance(d.get('optionsKey'), list)
                     and type(d.get('event')) is int)
    stack = views[actor].get('stack', []) if 0 <= actor < len(views) else []
    d['canRespond'] = (
        d['priority']
        and d.get('canRespond') is True
        and bool(stack)
        and any(k in ('cast', 'ability') for k in kinds)
    )
    auto_mana = d.get('autoMana')
    if (type(auto_mana) is int and 0 <= auto_mana < len(options)
            and q.get('type') == 'PLAY_MANA' and len(kinds) == len(options)
            and kinds[auto_mana] == 'mana' and options[auto_mana].startswith('Spend ')):
        d['autoMana'] = auto_mana
    else:
        d.pop('autoMana', None)
    return d


def prepare(e, views, d, is_new):
    """Keep temporary engine choices private and group uninterrupted passes."""
    actor = views[0]['actor']
    old = e.get('decision', {})
    if 0 <= actor < len(e['plans']) and not d['priority'] and e['plans'][actor]['cast']:
        # XMage temporarily moves a spell to the stack before costs/targets
        # are final. Reuse each observer's own last committed board.
        for seat, previous in enumerate(e['views']):
            if seat != actor:
                views[seat] = dict(previous, actor=actor, sequence=views[seat]['sequence'])
                views[seat].pop('prompt', None)
    seq = views[0]['sequence']
    if not is_new and old.get('context'):
        d.update(context=old['context'], first=old['first'])
        return
    passed = (e['journal'] and e['journal'][-1]['index'] == 0
              and old.get('priority') and d['priority'])
    d['first'] = old['first'] if passed else seq
    d['context'] = context(views, d)


def context(views, d):
    # Public board only. Do not commit a hidden hand or another player's options
    # to a fingerprint that could be guessed by enumerating the possible cards.
    v = views[0]
    public = [d['first']]
    if d['priority']:
        public.extend(v[k] for k in ('turn', 'phase', 'active', 'stack', 'combat', 'seats'))
    public.extend([d.get('event'), d.get('draws')])
    return hashlib.sha256(json.dumps(public, sort_keys=True).encode()).hexdigest()


def clear(p):
    p.update(go='', these=None, early='', repeat='', hold=False)


def repeat_key(obj):
    if obj.get('kind') != 'ability' or not obj.get('repeat') or not obj.get('source'):
        return ''
    return json.dumps([obj[k] for k in ('repeat', 'source', 'controller', 'targetIds', 'targets')])


def arrive(e, views, d):
    """Evaluate one new engine prompt exactly once under the journal write lock."""
    v = views[0]
    actor, turn, pos, pt = v['actor'], v['turn'], position(v), point(v)
    if actor < 0:
        return False
    for seat, p in enumerate(e['plans']):
        stack = views[seat]['stack']
        for name, when in list(p['stops'].items()):
            if when < turn or (when == turn and pos is not None and POINTS.index(name) < pos):
                del p['stops'][name]
        if p['early'] and (not d['priority'] or p['early'] != d['context']):
            p.update(early='', ack='early:break')
        if p['these']:
            saved = p['these']
            if (not stack or stack != saved['stack'][-len(stack):]
                    or d.get('event') != saved['event'] or not d['priority']):
                p.update(these=None, ack='these:break')
        if p['go'] and (stack or p['turn'] != turn or d.get('event') != p['event']
                        or (actor == seat and not d['priority'])):
            p.update(go='', ack='go:end' if p['turn'] != turn else 'go:break')
        if d['priority'] and actor != seat:
            p.update(mana=False, cast=None)
    if not d['priority'] or actor >= len(e['plans']):
        return False

    p = e['plans'][actor]
    stack = views[actor]['stack']
    cast, p['cast'] = p['cast'], None
    committed = bool(cast and stack and stack[0].get('source') == cast['source']
                     and stack[0].get('controller') == actor
                     and stack[0].get('id') not in cast['prior'])
    keep = committed and p['keep']
    if committed:
        p.update(mana=False, keep=False)
    reached = p['go'] and pos is not None and pos >= POINTS.index(p['go'])
    if p['hold'] or p['stops'].get(pt) == turn or reached or p['full'] or keep:
        if p['stops'].get(pt) == turn:
            del p['stops'][pt]
            p['ack'] = 'stop:' + pt
        elif p['hold']:
            p['ack'] = 'hold:' + (pt or v['phase'])
        elif reached:
            p['ack'] = 'go:' + pt
        elif keep:
            p['ack'] = 'keep'
        p.update(hold=False, go='', these=None, early='')
        return False
    if cast:
        # Cancellation, an added trigger above the spell, or an unknown source
        # leaves the choice open. Only pass after our own verified transaction.
        p['ack'] = 'cast' if committed else 'cast:check'
        return committed
    if p['mana']:
        return False
    if p['early']:
        p.update(early='', ack='early')
        return True
    if p['these']:
        if set(d['optionsKey']) <= set(p['these']['options']):
            return True
        p.update(these=None, ack='these:break')
        return False
    if p['repeat'] and stack and repeat_key(stack[0]) == p['repeat']:
        p['ack'] = 'repeat'
        return True
    if p['go']:
        return True
    if actor == v['active'] and not stack and pt in ('main1', 'main2'):
        return False
    if not stack:
        return True
    return d.get('quiet') is True


def plan(e, seat, mode, name, check):
    """Return true only when this command also answers the current prompt."""
    p, v, d = e['plans'][seat], e['views'][seat], e['decision']
    stack, actor = v['stack'], v['actor']
    can_pass = seat == actor and d['priority']
    p['version'] += 1
    if mode in ('go', 'stop'):
        pos = position(v)
        check(name in POINTS and pos is not None, 'Unknown destination')
        ahead = POINTS.index(name) > pos
        if mode == 'stop':
            check(name != 'turn', 'Select an individual step')
            if name in p['stops']:
                del p['stops'][name]
                p['ack'] = 'stop:' + name + ':off'
            else:
                p['stops'][name] = max(1, v['turn'] + int(not ahead))
                p['ack'] = 'stop:' + name + ':on'
            return False
        check(not stack and ahead and (can_pass or seat != actor), 'Destination unavailable')
        check(not p['full'], 'Turn off full control first')
        p.update(go=name, turn=v['turn'], event=d['event'], early='', these=None,
                 hold=False, mana=False, ack='go:' + name)
        return can_pass
    if mode in ('cancel', 'hold'):
        clear(p)
        p['hold'] = mode == 'hold' and (not can_pass or e['status'] != 'Ready')
        p['ack'] = 'cancel' if mode == 'cancel' else ('hold:on' if p['hold'] else 'hold:stay')
        return False
    if mode in ('full', 'keep'):
        p[mode] = not p[mode]
        if mode == 'full' and p['full']:
            clear(p)
        p['ack'] = mode + (':on' if p[mode] else ':off')
        return False
    check(stack and d['priority'] and not p['full'], 'No applicable stack decision')
    if mode == 'early':
        check(seat != actor, 'Use Pass for current decision')
        p.update(early=d['context'], ack='early')
        return False
    check(can_pass, 'Not your decision')
    if mode == 'these':
        p.update(these=dict(stack=stack, options=d['optionsKey'], event=d['event']),
                 ack='these', mana=False)
        return True
    if mode == 'repeat':
        key = repeat_key(stack[0])
        check(key, 'Not a known ability')
        if p['repeat'] == key:
            p.update(repeat='', ack='repeat:off')
            return False
        p.update(repeat=key, mana=False, ack='repeat:on')
        return True
    check(False, 'Unknown plan')


def manual(e, seat, index):
    d, p, v = e['decision'], e['plans'][seat], e['views'][seat]
    if not d['priority']:
        return
    kind = d['kinds'][index]
    if kind == 'untap':
        pool = sum(v['seats'][seat]['mana'].values())
        p.update(mana=pool > 1, cast=None, ack='')
    else:
        p.update(mana=kind == 'mana', cast=None, ack='')
    if kind in ('cast', 'ability'):
        p['cast'] = dict(source=v['prompt']['links'][index], prior=[o['id'] for o in v['stack']])


def note_answer(e, seat, sequence, index):
    v, d = e['views'][seat], e['decision']
    e.pop('drawFrom', None)
    if (index == 0 and d['priority'] and point(v) == 'draw'
            and v['active'] == seat and not v['stack']):
        e['drawFrom'] = dict(seat=seat, sequence=sequence, turn=v['turn'], event=d['event'])


def update_draw(e, views, d, auto_pass):
    df = e.get('drawFrom')
    if not df:
        return
    v = views[0]
    if (df['turn'] == v['turn'] and df['seat'] == v['active'] and d['priority']
            and not v['stack'] and df['event'] == d['event']):
        if point(v) == 'draw' and d.get('quiet') and auto_pass:
            return
        if point(v) == 'main1' and v['actor'] == df['seat'] and not auto_pass:
            return
    e.pop('drawFrom', None)


def view(e, seat):
    d = e.get('decision', {})
    p = e['plans'][seat] if 'plans' in e else new()
    v = e['views'][seat] if e['views'] else {}
    out = {k: p[k] for k in ('full', 'keep', 'hold', 'go', 'ack', 'version')}
    out.update(context=d.get('context', ''), point=point(v), stops=list(p['stops']),
               stopTurns=p['stops'], these=bool(p['these']), early=bool(p['early']),
               repeat=json.loads(p['repeat'])[0] if p['repeat'] else '',
               open=e['status'] == 'Ready' and d.get('priority') is True)
    out['pass'] = out['open'] and v.get('actor') == seat
    df = e.get('drawFrom')
    if df and df['seat'] == seat and out['pass'] and point(v) == 'main1':
        out['drawFrom'] = dict(seat=seat, sequence=df['sequence'])
    return out

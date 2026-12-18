"""Bounded, per-view presentation events. Never used to decide a move."""
def collect(previous, view, seat, decision, humans=3):
    events = list(previous.get('plays', ()))
    view['plays'] = events
    if not previous or view['active'] < 0 or view['turn'] < 1:
        return

    def emit(kind, who, card=None, detail=''):
        event = dict(number=events[-1]['number']+1 if events else 1,
                     turn=view['turn'], kind=kind, seat=who, detail=detail)
        if card and card.get('id') and not card.get('down'):
            event['card'] = {k:card.get(k,'') for k in ('id','name','type','cost','pt','text')}
            event['card']['text'] = event['card']['text'][:280]
        events.append(event)

    old, now = previous['seats'], view['seats']
    if view['active'] == seat and view['turn'] != previous['turn']:
        tapped = {c['id'] for c in old[seat]['board'] if c['tapped']}
        for c in now[seat]['board']:
            if c['id'] in tapped and not c['tapped']:
                emit('untap', seat, c)
    # A cancellation can return a card to hand. Require library movement too.
    if old[seat]['deck'] > now[seat]['deck'] and previous['active'] >= 0:
        known = {c['id'] for c in previous['hand']}
        for card in view['hand']:
            if card['id'] not in known:
                emit('draw', seat, card, str(len(view['hand'])))

    # Only use visible objects after priority.prepare has hidden tentative casts.
    # A private cast/payment snapshot must never become a public play.
    resolved = {obj.get('source') for obj in previous['stack'] if obj.get('kind') == 'spell'}
    for who, p in enumerate(now):
        if who == seat:
            continue
        prior = {c['id'] for c in old[who]['board']}
        for c in p['board']:
            if c['id'] and c['id'] not in prior and c['id'] not in resolved:
                emit('land' if 'Land' in c['type'] else 'enter', who, c)

    committed = decision['priority'] or view['actor'] >= humans
    old_stack = {obj['id'] for obj in previous['stack']}
    if decision['priority']:
        for obj in reversed(view['stack']):
            who = obj.get('controller', -1)
            if who >= 0 and who != seat and obj['id'] and obj['id'] not in old_stack:
                emit('cast' if obj.get('kind') == 'spell' else 'ability', who,
                     dict(obj, id=obj.get('source') or obj['id']), ', '.join(obj.get('targets', [])))
    # Wait for committed combat groups, not drag selections or withdrawals.
    if committed and view['combat']:
        for kind, zone in [('attack','attackers'), ('block','blockers')]:
            for group in view['combat']:
                who = view['active'] if kind == 'attack' else group['defender']
                if who < 0 or who == seat:
                    continue
                for c in group[zone]:
                    if any(e['turn']==view['turn'] and e['kind']==kind and
                           e.get('card',{}).get('id')==c['id'] for e in events):
                        continue
                    target = group['defender']
                    detail = ('you' if target == seat else now[target]['name']) if kind == 'attack' and target >= 0 else ', '.join(a['name'] for a in group['attackers'])
                    emit(kind, who, c, detail)
    for who, p in enumerate(now):
        change = p['life'] - old[who]['life']
        if change and (view['active'] != seat or who != seat):
            emit('life', who, detail=f"{change:+d} life   /   {p['life']} left")
    del events[:-48]

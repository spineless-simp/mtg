"""Real engine proofs of tentative-cast privacy and a delayed Hold up."""
from test_priority import action, choice, priority, table


def tentative_cast():
    with table() as t:
        v = t.main()
        caster = v['actor']
        observers = {i: t.view(i) for i in range(3) if i != caster}

        def still_private():
            for seat, old in observers.items():
                current = t.view(seat)
                assert 'prompt' not in current
                for key in ('stack', 'seats', 'hand', 'history', 'combat', 'plays'):
                    assert current[key] == old[key], key

        targeting = t.play(v, 'Disfigure')
        assert choice(targeting) == 'PICK_TARGET'
        still_private()
        t.close()
        t.launch(3, 'priority', False)
        restored = t.current()
        assert targeting['prompt'] == restored['prompt']
        still_private()
        back = t.choose(restored, restored['prompt']['options'].index('Cancel'))
        assert back['actor'] == caster and priority(back) and not back['stack']
        assert back['hand'] == v['hand'] and back['seats'] == v['seats']
        print('PASS private targeting across recovery, cancel restores original choice', flush=True)

        # Delay this packet until the first pass has already committed.
        other = (caster + 1) % 3
        assert t.plan(other, 'hold')['priority']['hold']
        late = action(t.view(caster), 'hold')
        t.plan(caster, 'go', 'turn')
        current = t.current()
        assert current['actor'] != caster
        assert t.send(caster, late)['priority']['hold']
        for _ in range(6):
            if current['actor'] == caster:
                break
            current = t.choose(current)
        assert current['actor'] == caster and priority(current)
        assert current['priority']['ack'] == 'hold:combat'
        assert not current['priority']['hold']
        print('PASS late Hold honored at next legal priority in combat', flush=True)


if __name__ == '__main__':
    tentative_cast()

"""Drive actual HumanPlayer priority windows over the provider's private pipe."""
import json
import os
from pathlib import Path
import select
import subprocess
import tempfile

root = Path(__file__).resolve().parent.parent
jars = Path(os.getenv('XMAGE_LIB',Path.home()/'.cache/hearth/xmage-1.4.63V2'))
classpath = os.pathsep.join([str(root/'build/P3.10/java'),str(jars/'*')])


def play(humans):
    with tempfile.TemporaryDirectory() as tmp, subprocess.Popen(
        ['java','-Xmx850m','-cp',classpath,'Bridge',str(humans),'commander','quick'],
        cwd=tmp, stdin=subprocess.PIPE,stdout=subprocess.PIPE,text=True
    ) as proc:
        try:
            kinds=set()
            for step in range(1,3001):
                assert select.select([proc.stdout],[],[],15)[0], 'decision timeout'
                line=proc.stdout.readline()
                assert line, 'provider stopped before result'
                views=json.loads(line)
                assert len(views)==humans
                actor=views[0]['actor']
                assert views[0]['sequence']==step
                hands=[{c['id'] for c in v['hand']} for v in views]
                for idx,v in enumerate(views):
                    assert ('prompt' in v)==(idx==actor)
                    assert v['actor']==actor and v['sequence']==step
                    payload=json.dumps(v)
                    for other,ids in enumerate(hands):
                        if idx!=other:
                            assert all(card_id not in payload for card_id in ids if card_id)
                if actor==-1:
                    assert views[0]['result'] and len(kinds)>=2
                    assert proc.wait(timeout=8)==0
                    print('PASS',humans,'human inputs,',step-1,'decisions,',sorted(kinds),views[0]['result'])
                    return
                prompt=views[actor]['prompt']
                kinds.add(prompt['type'])
                # Test policy only. Keep, pass priority, decline attacks and blocks.
                index=1 if prompt['type']=='ASK' and 'ulligan' in prompt['message'] else 0
                assert index<len(prompt['options'])
                proc.stdin.write(json.dumps(dict(sequence=step,index=index))+'\n')
                proc.stdin.flush()
            raise AssertionError('no finish')
        finally:
            if proc.poll() is None:
                proc.kill()


def priority_exercise():
    """Check the solo fixture at native XMage granularity, including bot responses."""
    with tempfile.TemporaryDirectory() as tmp:
        Path(tmp, 'shuffle.seed').write_text('47')
        with subprocess.Popen(
            ['java', '-Xmx850m', '-cp', classpath, 'Bridge', '1', 'priority',
             'full', 'replay', 'direct'], cwd=tmp, stdin=subprocess.PIPE,
            stdout=subprocess.PIPE, text=True
        ) as proc:
            def advance(option=None):
                if option is not None:
                    idx = next(i for i, label in enumerate(view['prompt']['options'])
                               if label.startswith(option))
                    print(json.dumps(dict(sequence=view['sequence'], index=idx)),
                          file=proc.stdin, flush=True)
                assert select.select([proc.stdout], [], [], 30)[0], 'provider stalled'
                msg = json.loads(proc.stdout.readline())
                v, d = msg['views'][0], msg['decision']
                assert len(v['prompt']['options']) == len(d['kinds'])
                assert 'decision' not in v and 'optionsKey' not in v
                assert not d['quiet']
                return v, d

            try:
                view, meta = advance()
                view, meta = advance('Keep')
                assert view['phase'] == 'upkeep' and meta['priority']
                view, meta = advance('Pass priority')
                view, meta = advance('Pass priority')
                assert view['phase'] == 'precombat main step'
                original = view['prompt']['links']
                view, meta = advance('Disfigure')
                assert view['prompt']['type'] == 'PICK_TARGET' and not meta['priority']
                view, meta = advance('Cancel')
                assert view['prompt']['links'] == original and not view['stack']
                view, meta = advance('Dark Ritual')
                assert view['prompt']['type'] == 'PLAY_MANA' and not meta['priority']
                view, meta = advance('Swamp')
                assert meta['priority'] and len(view['stack']) == 1
                spell = view['stack'][0]
                event = meta['event']
                view, meta = advance('Pass priority')
                assert meta['priority'] and meta['event'] > event
                assert len(view['stack']) == 2 and view['stack'][1] == spell
                reply = view['stack'][0]
                assert reply['name'] == 'Dark Ritual' and reply['controller'] == 1
                assert not reply['targets'] and reply['id'] != spell['id']
                print('PASS solo response, cast cancellation, order and priority metadata')
            finally:
                proc.kill()


if __name__=='__main__':
    play(1)
    priority_exercise()

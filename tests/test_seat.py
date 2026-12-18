"""Exercise UX2's seat adapter against disposable authenticated TLS rooms.

Run from the repository root with python3 -B tests/test_seat.py.
No command-line secrets, fixture accounts or saved rooms are reused.
"""
import json
import os
from pathlib import Path
import select
import subprocess
import sys
import tempfile
import time

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / 'league'))
import launch


class Room(launch.Table):
    def open_window(self, name, token, room):
        child = subprocess.Popen([self.driver], stdin=subprocess.PIPE,
                                 stdout=subprocess.PIPE, text=True)
        self.windows.append((child, token))
        self.room = room
        print(json.dumps(dict(name=name, token=token, cert=str(self.cert),
                              room=room, port=self.port)), file=child.stdin, flush=True)

    def cmd(self, i, line='read'):
        child = self.windows[i][0]
        print(line, file=child.stdin, flush=True)
        assert select.select([child.stdout], [], [], 6)[0], 'adapter timeout'
        reply = child.stdout.readline()
        assert reply, 'adapter exited unexpectedly'
        return json.loads(reply)

    def wait(self, i, expected, card=0):
        end = time.monotonic() + 35
        while time.monotonic() < end:
            v = self.cmd(i, f'read {card}')
            if all(v.get(key) == value for key, value in expected.items()):
                return v
            time.sleep(.02)
        raise AssertionError(f'seat {i} did not reach {expected}, observed {v}')

    def close(self):
        for child, _ in self.windows:
            child.stdin.close()
            try:
                child.wait(5)
            finally:
                launch.stop(child)
        if self.provider:
            self.provider.close()
        launch.stop(self.server)

    def manual(self, n):
        self.automatic(n)
        for i in range(n):
            self.wait(i, dict(me=i, ready=True, seats=n, hand=7, count=0))
        token = self.windows[0][1]
        card = self.call("view", token=token, room=self.room)["hand"][-1]
        assert self.cmd(0, f'hand {card} 0')['accepted']
        self.wait(0, dict(first=True), card)
        assert self.cmd(0, f'place {card} 1')['accepted']
        self.wait(0, dict(localBoard=1, held=False, visible=True, down=True), card)
        for i in range(1, n):
            self.wait(i, dict(count=1, down=True, visible=False, x=440), card)
        assert self.cmd(0, f'move {card}')['accepted']
        self.wait(1, dict(x=551, angle=90, down=True, visible=False), card)
        assert self.cmd(0, f'turn {card}')['accepted']
        self.wait(0, dict(x=551, angle=0, down=True), card)
        assert self.cmd(0, f'flip {card}')['accepted']
        for i in range(n):
            self.wait(i, dict(x=551, angle=0, down=False, visible=True), card)
        assert self.cmd(0, f'hand {card} 0')['accepted']
        self.wait(0, dict(first=True, count=0), card)
        self.wait(1, dict(visible=False, count=0), card)
        assert self.cmd(0, 'twice')['accepted']
        self.wait(0, dict(hand=9))
        assert self.cmd(0, 'pass')['accepted']
        self.wait(1, dict(turn=1))
        assert self.cmd(1, 'peek')['accepted']
        self.wait(1, dict(choice=True))
        self.wait(0, dict(choice=False, turn=1))
        self.cmd(1, 'toggle')
        self.wait(1, dict(ready=False, offline=True, clean=True))
        assert not self.cmd(1, 'draw')['accepted']
        self.server.kill()
        self.server.wait()
        self.wait(0, dict(ready=False, clean=True))
        self.start()
        self.cmd(1, 'toggle')
        self.wait(1, dict(ready=True, choice=True))
        self.wait(0, dict(ready=True, turn=1, hand=9, choice=False))
        assert self.cmd(1, 'bottom')['accepted']
        self.wait(1, dict(choice=False))
        print(f'PASS {n} manual seats, draw, reorder, hidden move, tap, flip, return, '
              'private choice and hard restart', flush=True)

    def enforced(self, n):
        self.automatic(n, ('commander', False))
        for i in range(n):
            v = self.wait(i, dict(ready=True, engine=True, status='Ready', seats=3))
            assert v['prompt'] == v['isActor']
        raw = self.call('view', token=self.windows[0][1], room=self.room)
        actor = raw['actor']
        v = self.wait(actor, dict(prompt=True, status='Ready'))
        assert self.cmd(actor, 'plan')['accepted']
        self.wait(actor, dict(version=v['version']+1, rev=v['rev']))
        self.cmd(actor, 'toggle')
        self.wait(actor, dict(ready=False, offline=True, clean=True))
        self.cmd(actor, 'toggle')
        self.wait(actor, dict(ready=True, prompt=True, seq=v['seq'],
                              version=v['version']+1))
        prompt = self.call('view', token=self.windows[actor][1], room=self.room)['prompt']
        index = int(prompt['type'] == 'ASK' and 'ulligan' in prompt['message'])
        assert self.cmd(actor, f'answer {index}')['accepted']
        end = time.monotonic() + 35
        while time.monotonic() < end:
            nxt = self.cmd(actor)
            if nxt.get('status') == 'Ready' and nxt.get('seq', 0) > v['seq']:
                break
            time.sleep(.03)
        else:
            raise AssertionError('engine answer did not advance the decision')
        print(f'PASS Commander with {n} human seat(s), private plan without shared '
              'revision change, reconnect, actor-only prompt and live answer', flush=True)


def main():
    os.environ.setdefault('HEARTH_BOT_PACE', '0.02')
    with tempfile.TemporaryDirectory() as temp:
        base = Path(temp)
        driver = base/'seat-driver'
        flags = subprocess.check_output(
            ['pkg-config', '--cflags', '--libs', 'libcurl', 'jsoncpp'], text=True)
        subprocess.run(['g++', '-std=c++20', '-Wall', '-Wextra', '-O2', '-pthread',
                        str(ROOT/'tests/seat_driver.cpp'), '-o', str(driver),
                        *flags.split()], check=True)
        for kind, n in [('manual', 2), ('manual', 3), ('manual', 4),
                        ('enforced', 1), ('enforced', 3)]:
            folder = base/f'{kind}-{n}'
            folder.mkdir(mode=0o700)
            table = Room(folder)
            table.driver = driver
            try:
                table.start()
                getattr(table, kind)(n)
            finally:
                table.close()


if __name__ == '__main__':
    main()

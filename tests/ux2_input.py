"""Live UX2 mouse and keyboard smoke test. Requires an SDL offscreen GL driver.

Run python3 -B tests/ux2_input.py from the project root. The shipping client
has no test hook. Only a disposable source copy receives the input script.
"""
import os
from pathlib import Path
import subprocess
import sys
import tempfile
from unittest.mock import patch
from functools import partial

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / 'league'))
import launch
import engine


class Client(launch.Table):
    def open_window(self, name, token, room):
        # A single observed client. The other manual accounts have already
        # joined via Table.automatic. In Commander they are genuine XMage bots.
        if not self.windows:
            super().open_window(name, token, room)


def build(temp):
    source = (ROOT/'ux/multi.cpp').read_text()
    signature = 'int main(int argc, char **argv)'
    poll = 'while (SDL_PollEvent(&e))'
    if source.count(signature) != 1 or source.count(poll) != 1:
        raise RuntimeError('Review the UX2 client entry point and input loop')
    source = source.replace(signature, '#include "ux2_input.hpp"\n' + signature)
    source = source.replace(poll, 'smoke(room, changed);\n    ' + poll)
    test_source = temp/'client.cpp'
    test_source.write_text(source)
    exe = temp/'hearth'
    flags = subprocess.check_output(
        ['pkg-config', '--cflags', '--libs', 'sdl3', 'sdl3-ttf', 'libcurl',
         'jsoncpp', 'glew', 'libturbojpeg'], text=True).split()
    subprocess.run(['g++', '-std=c++20', '-O1', '-Wall', '-Wextra', '-pthread',
                    '-Iux', '-Itests', str(test_source), '-o', str(exe), *flags],
                   check=True)
    return exe


def run(temp, manual):
    folder = temp / ('manual' if manual else 'commander')
    folder.mkdir(mode=0o700)
    table = Client(folder)
    os.environ['HEARTH_FACES'] = str(Path.home()/'.cache/hearth' /
                                     ('ux1-faces' if manual else 'ux2-faces'))
    try:
        table.start()
        if manual:
            table.automatic(4)
        else:
            table.automatic(1, ('commander', False))
        child = table.windows[0][0]
        if child.wait(timeout=75):
            raise RuntimeError('UX2 client smoke test failed')
    finally:
        for child, _ in table.windows:
            launch.stop(child)
        if table.provider:
            table.provider.close()
        launch.stop(table.server)


if __name__ == '__main__':
    os.chdir(ROOT)
    with tempfile.TemporaryDirectory(prefix='ux2-input-') as d:
        temp = Path(d)
        os.environ.update(XDG_STATE_HOME=d, SDL_VIDEODRIVER='offscreen',
                          SDL_AUDIODRIVER='dummy', HEARTH_BOT_PACE='0.02')
        os.environ.pop('HEARTH_CAPTURE', None)
        launch.CLIENT = build(temp)
        with patch.object(engine, 'Provider', partial(engine.Provider, seats=4)):
            run(temp, True)
            run(temp, False)

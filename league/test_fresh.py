"""Verify both interactive flags with actual shuffles, storage and XMage."""
from contextlib import redirect_stdout
import io
import os
from pathlib import Path
import sys
import tempfile
from unittest.mock import patch
import launch
from test_engine import TestTable


class Opening(TestTable):
    rooms = set()

    def __init__(self, folder):
        super().__init__(folder)
        self.tokens = []

    def wait(self):
        assert self.room not in self.rooms
        self.rooms.add(self.room)
        before = self.wait_ready()
        assert before['format'] == 'tabletop' and not before['quick']
        assert len(before['hand']) == 7 and before['actor'] == 0
        assert all(not seat['board'] and seat['life'] == 20 for seat in before['seats'])
        self.answer(0, before, before['prompt']['options'].index('Keep'))
        after = self.wait_ready()
        assert all(not seat['board'] for seat in after['seats'])
        assert {c['id'] for c in before['hand']} <= {c['id'] for c in after['hand']}
        assert after['phase'] == 'precombat main step' and after['priority']['pass']


if __name__ == '__main__':
    # Bypass the restart control socket and replace the window with an observer.
    # The CLI, archive paths, registration, rules selection and deals are real.
    with tempfile.TemporaryDirectory() as root, patch.dict(os.environ, XDG_STATE_HOME=root), \
            patch.object(launch, 'Table', Opening), patch.object(launch, 'socket'), \
            patch.object(launch, 'supervise', lambda *_: None):
        for flag in ('--priority', '--priority', '--tabletop'):
            with patch.object(sys, 'argv', ['playtest', flag]), redirect_stdout(io.StringIO()) as out:
                launch.run()
            assert 'Check 1' in out.getvalue() and 'UNTAPPED' in out.getvalue()
            print('PASS', flag, 'fresh room, seven retained after Keep, all boards empty through Main 1', flush=True)
        assert len(list((Path(root)/'hearth-p2').glob('priority-*/league.sqlite'))) == 1
        print('PASS relaunch archives the previous match')

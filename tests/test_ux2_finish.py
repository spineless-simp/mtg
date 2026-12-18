"""Run PYTHONPATH=league python3 -B tests/test_ux2_finish.py."""
import os
from functools import partial
from pathlib import Path
import tempfile
from unittest.mock import patch

import engine
from test_engine import TestTable

os.environ['HEARTH_BOT_PACE'] = '0'
for n in (2, 4):
    with tempfile.TemporaryDirectory() as d, patch.object(
            engine, 'Provider', partial(engine.Provider, seats=n)):
        table = TestTable(Path(d))
        try:
            table.launch(1, 'commander', False)
            for k in range(900):
                view = table.wait_ready()
                assert len(view['seats']) == n
                if view['actor'] == -1:
                    assert view['result']
                    print('PASS', n, 'seat solo Commander through result after',
                          k, 'answered decisions', flush=True)
                    break
                prompt = view['prompt']
                keep = prompt['type'] == 'ASK' and 'ulligan' in prompt['message']
                table.answer(0, view, int(keep))
            else:
                raise AssertionError('no finish')
        finally:
            table.close()

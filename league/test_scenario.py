"""Verify the saved practice decision survives play, restart and deliberate rewind."""
from pathlib import Path
import tempfile
from test_engine import TestTable

with tempfile.TemporaryDirectory() as tmp:
    table=TestTable(Path(tmp))
    def open_match(rewind=False):
        table.tokens=[]
        table.start()
        table.automatic(1,('commander',True,True,rewind))
        return table.wait_ready()
    try:
        opening=open_match()
        assert opening['sequence']==4 and opening['phase']=='precombat main step'
        assert all(p['life']==5 and len(p['board'])==6 for p in opening['seats'])
        assert 'hidden' not in opening and opening['actor']==0
        table.answer(0,opening,0)
        after=table.wait_ready()
        assert after['sequence']==5
        table.close()
        resumed=open_match()
        assert resumed==dict(after,rev=resumed['rev'])
        table.close()
        restored=open_match(True)
        assert restored==dict(opening,rev=restored['rev'])
        print('PASS saved first main, resume after choice, rewind to exact original decision')
    finally:
        table.close()

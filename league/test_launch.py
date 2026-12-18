"""Smoke-test the shipping launcher and native client in a disposable state root."""
import contextlib
import io
import os
from pathlib import Path
import sqlite3
import subprocess
import tempfile
import time
from unittest.mock import patch
import launch

def group(base, mode, count, reset=False):
    args = [str(launch.HERE.parent/'playtest'), '--'+mode]
    proc = subprocess.Popen(args + (['--reset'] if reset else []),
                            stdout=subprocess.PIPE, text=True)
    try:
        deadline = time.monotonic()+12
        while time.monotonic() < deadline:
            assert proc.poll() is None
            children = Path(f'/proc/{proc.pid}/task/{proc.pid}/children').read_text().split()
            native = [pid for pid in children if Path(f'/proc/{pid}/exe').resolve()==launch.CLIENT]
            if len(native)==count:
                break
            time.sleep(.08)
        assert len(native)==count
        dbpath=base/mode/'league.sqlite'
        with contextlib.closing(sqlite3.connect(dbpath)) as db:
            assert db.execute('SELECT COUNT(*) FROM members').fetchone()[0]==count
            room=db.execute('SELECT room FROM rooms').fetchone()[0]
        if mode=='three':
            time.sleep(.5)
            subprocess.run(args+['--restart'],check=True,timeout=12,stdout=subprocess.DEVNULL)
            time.sleep(.9)
        for pid in native:
            assert Path(f'/proc/{pid}/exe').resolve()==launch.CLIENT
        return room
    finally:
        proc.terminate()
        proc.wait(timeout=12)

def lobby(base):
    table=launch.Table(base)
    def open_account(answers,secrets):
        # Only capture disposable invitations in memory.
        with patch('builtins.input',side_effect=answers),patch('getpass.getpass',side_effect=secrets),contextlib.redirect_stdout(io.StringIO()) as out:
            table.lobby()
            return out.getvalue()
    try:
        table.start()
        invite=open_account(['r','Acorn','c','2','q'],['test-local-123']).split()[-1]
        open_account(['r','Elm','j','q'],['test-local-456',invite])
        result=open_account(['s','Elm','1','q'],['test-local-456'])
        assert 'Acorn, Elm (2/2)' in result
        assert len(table.windows)==3
        time.sleep(.5)
        assert all(proc.poll() is None for proc,_ in table.windows)
    finally:
        for proc,_ in table.windows:
            launch.stop(proc)
        launch.stop(table.server)

if __name__=='__main__':
    with tempfile.TemporaryDirectory() as tmp:
        os.environ.update(XDG_STATE_HOME=tmp,SDL_VIDEODRIVER='dummy',SDL_AUDIODRIVER='dummy')
        base=Path(tmp)/'hearth-p2'
        for key,n in launch.SIZES.items():
            room=group(base,key,n)
            if key=='three':
                assert room!=group(base,key,n)
                assert room!=group(base,key,n,True)
                assert len(list(base.glob('three-*/league.sqlite')))==2
        print('PASS actual 2/3/4 native launches, same-port restart, fresh games, archived rooms')
        lobby(Path(tmp)/'manual')
        print('PASS lobby registration, private invite, join, login and rejoin with native windows')

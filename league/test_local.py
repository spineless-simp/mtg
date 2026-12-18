"""Socket-free test runner for restricted build environments.

Run python3 league/test_local.py test_priority.py. Uses real dispatch,
transactions, provider and client, but does not verify TLS or TCP.
"""
import json
import os
import runpy
import sqlite3
import subprocess
import sys
import threading
from contextlib import closing
from pathlib import Path
import launch
import server

def start(self):
    self.cert, _ = server.initialize(self.folder)
    self.context = None

def dispatch(body):
    try:
        with closing(sqlite3.connect(server.database)) as db, db:
            return server.dispatch(db, body)
    except server.Reject as e:
        return dict(error=str(e))

def call(self, op, **args):
    result = dispatch(dict(v=2, op=op, **args))
    if 'error' in result:
        raise launch.Denied(result['error'])
    return result

def native(self, name, token, room):
    reader, tx = os.pipe()
    rx, writer = os.pipe()
    proc = subprocess.Popen([self.folder/'driver'], stdin=subprocess.PIPE, stdout=subprocess.PIPE,
                            pass_fds=(tx,rx), text=True, env=dict(os.environ,
                            SDL_VIDEODRIVER='dummy', HEARTH_TEST_TX=str(tx),HEARTH_TEST_RX=str(rx)))
    os.close(tx)
    os.close(rx)
    def serve():
        with os.fdopen(reader) as src, os.fdopen(writer,'w') as dest:
            for line in src:
                print(json.dumps(dispatch(json.loads(line))),file=dest,flush=True)
    threading.Thread(target=serve,daemon=True).start()
    self.windows.append((proc,token))
    proc.stdin.write(json.dumps(dict(name=name,options=str(self.folder/(name+".preferences")),
                     token=token,room=room,cert=str(self.cert),port=self.port))+'\n')
    proc.stdin.flush()

if __name__ == '__main__':
    import test_native
    test_native.Group.open_window = native
    launch.Table.start = start
    launch.Table.call = call
    print('TEST TRANSPORT • direct server dispatch, no network', flush=True)
    for test in sys.argv[1:]:
        runpy.run_path(str(Path(__file__).with_name(test)), run_name='__main__')

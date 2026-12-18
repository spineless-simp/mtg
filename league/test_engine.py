"""Real authenticated decisions and forced JVM + HTTPS service recovery."""
import os
import secrets
import tempfile
import time
from pathlib import Path
from launch import Table,Denied,stop

class TestTable(Table):
    def open_window(self,name,token,room):
        self.tokens.append(token)
        self.room=room

    def launch(self,n,fmt,quick):
        self.tokens=[]
        self.start()
        self.automatic(n,(fmt,quick))

    def view(self,idx=0):
        return self.call('view',token=self.tokens[idx],room=self.room)

    def wait_ready(self):
        end=time.monotonic()+35
        while time.monotonic()<end:
            v=self.view()
            if v['engine'] in ('Ready','Finished'):
                return v
            if v['engine'] not in ('Starting','Resolving','Recovering'):
                raise AssertionError(v['engine'])
            time.sleep(.03)
        raise TimeoutError('No decision')

    def answer(self,i,v,index):
        self.call('action',token=self.tokens[i],room=self.room,request=secrets.token_hex(16),
                  cmd='answer',rev=v['rev'],sequence=v['sequence'],index=index)

    def close(self):
        if self.provider:self.provider.close()
        stop(self.server)


def exercise(n,fmt='commander',quick=True):
    os.environ.setdefault('HEARTH_BOT_PACE', '0.02')
    with tempfile.TemporaryDirectory() as folder:
        t=TestTable(Path(folder))
        try:
            t.launch(n,fmt,quick)
            attackers=set()
            eliminated=False
            previous=0
            for step in range(1,1800):
                first=t.wait_ready()
                assert first['sequence']>previous
                previous=first['sequence']
                actor=first['actor']
                if actor<0:
                    assert first['result']
                    if n==3:assert eliminated and attackers
                    print('PASS',fmt,n,'humans',step-1,'decisions,',first['result'],flush=True)
                    return
                views=[first]+[t.view(i) for i in range(1,n)]
                for i,v in enumerate(views):
                    assert ('prompt' in v)==(actor==i)
                    assert not {'key','seed','hashes','journal','views'} & v.keys()
                    assert all(type(p['hand']) is int for p in v['seats'])
                if step==5:
                    if n>1:
                        try:t.answer((actor+1)%n,first,0)
                        except Denied:pass
                        else:raise AssertionError('Wrong seat accepted')
                    t.provider.proc.kill()
                    t.close()
                    t.launch(n,fmt,quick)
                    t.wait_ready()
                    for i,old in enumerate(views):
                        new=t.view(i)
                        assert dict(old,rev=new['rev'])==new
                    views=[t.view(i) for i in range(n)]
                    print('PASS full process recovery at decision',step,'with',n,'private projections',flush=True)

                v=views[actor]
                prompt=v['prompt']
                idx=int(prompt['type']=='ASK' and 'ulligan' in prompt['message'])
                if n==3:
                    eliminated |= any(p['lost'] for p in v['seats'])
                    if prompt['type']=='SELECT' and 'select attackers' in prompt['message'].lower():
                        chosen={c['id'] for group in v['combat'] for c in group['attackers']}
                        eligible={c['id'] for c in v['seats'][actor]['board']
                                  if c['pt'] and not c['tapped'] and not c['sick']}
                        idx=next((j for j,id in enumerate(prompt['links']) if id in eligible-chosen),0)
                        if idx:attackers.add(actor)
                t.answer(actor,v,idx)
                try:t.answer(actor,v,idx)
                except Denied:pass
                else:raise AssertionError('Replay accepted')
            raise AssertionError('No result')
        finally:t.close()

if __name__=='__main__':
    exercise(1)
    exercise(3)

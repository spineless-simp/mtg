"""Drive real SDL controls and HTTPS in separate processes against a temporary authority."""
import json
import os
from pathlib import Path
import subprocess
import tempfile
import time
import launch

class Group(launch.Table):
    def open_window(self,name,token,room):
        proc=subprocess.Popen([self.folder/'driver'],stdin=subprocess.PIPE,stdout=subprocess.PIPE,
                             text=True,env=dict(os.environ,SDL_VIDEODRIVER='dummy'))
        self.windows.append((proc,token))
        proc.stdin.write(json.dumps(dict(name=name,options=str(self.folder/(name+".preferences")),token=token,room=room,cert=str(self.cert),port=self.port))+'\n')
        proc.stdin.flush()

    def send(self,i,line='read'):
        proc=self.windows[i][0]
        proc.stdin.write(line+'\n')
        proc.stdin.flush()
        return json.loads(proc.stdout.readline())

    def wait_for(self,i,predicate):
        end=time.monotonic()+30
        while time.monotonic()<end:
            state=self.send(i)
            if state['ready'] and predicate(state['view']):
                return state['view']
            time.sleep(.025)
        raise AssertionError(f'seat {i} timed out at revision {state.get("view",{}).get("rev")}')

    def run_test(self):
        self.start()
        self.automatic(3)
        send,wait=self.send,self.wait_for
        views=[wait(i,lambda v:len(v['seats'])==3) for i in range(3)]
        assert [v['me'] for v in views]==[0,1,2]
        assert all(len(v['hand'])==7 for v in views)
        assert [send(i)['wide'] for i in range(3)]==[False,True,True]
        assert not send(2,'click 1532 164')['chimes']
        send(0,'click 540 32')
        send(0,'drag 640 667 403 321')
        visible=wait(0,lambda v:v['seats'][0]['board'])
        card=visible['seats'][0]['board'][0]['id']
        assert card==views[0]['hand'][3]
        for i in (1,2):
            remote=wait(i,lambda v:v['seats'][0]['board'])
            assert remote['seats'][0]['board'][0]['id']==0
            assert send(i,'click 70 100')['watch']==0
            assert not send(i,'click 403 321')['inspect']
        send(0,'click 244 757')
        wait(1,lambda v:v['seats'][0]['board'][0]['id']==card)
        assert send(1,'click 403 321')['inspect']==card
        send(1,'key b');send(1,'key b')
        send(0,'twice')
        wait(1,lambda v:v['seats'][0]['life']==42)
        send(0,'middle 403 321')
        wait(2,lambda v:v['seats'][0]['ping'])
        wait(1,lambda v:v['seats'][0]['ping'])
        assert send(1)['soundBytes']==14400*4 and send(2)['soundBytes']==0
        assert send(1)['ping'] and send(2)['ping']
        assert not send(2,'reload')['chimes']
        assert send(1,'click 1500 115')['wide']
        assert send(2,'click 1350 110')['watch']==-1
        assert not send(2,'click 1370 162')['auto']
        if os.getenv('CAPTURE'):
            time.sleep(.4)
            send(1,'capture '+os.environ['CAPTURE']+'-wide.png')
        send(0,'click 780 777')
        wait(0,lambda v:v['seats'][0]['board'][0]['count']==1)
        if os.getenv('CAPTURE'):
            send(0,'capture '+os.environ['CAPTURE'])
        for i in range(3):
            wait(i,lambda v:v['turn']==i and v['seats'][0]['board'][0]['count']==1)
            send(i,'click 1530 42')
            for j in range(3):
                wait(j,lambda v:v['turn']==(i+1)%3)
                assert send(j)['wide']==(j!=2 and j!=(i+1)%3)
        assert send(2,'click 1380 158')['wide']
        send(2,'middle 409 440')
        other=wait(0,lambda v:v['seats'][2]['ping'])
        assert other['seats'][2]['ping'][0]==0 and other['log'][-1]==['Birch','Pinged Maple']
        print('PASS turn-following, local override, public log, overview ping mapping, chime and mute')
        send(1,'blur')
        send(2,'click 1532 164')
        send(0,'middle 1120 308')
        for i in range(3):
            wait(i,lambda v:v['seats'][0]['ping'][1]==1120)
        assert send(1)['soundBytes']==14400*4
        assert send(2)['soundBytes']==14400*4
        print('PASS persisted mute, focused chime only and deck ping')
        send(0,'click 485 775')
        wait(2,lambda v:v['seats'][0]['reveal']==[card])
        wait(0,lambda v:v['seats'][0]['reveal']==[card])
        assert send(0,'click 1170 444')['zone']==1
        send(0,'click 161 270')
        wait(0,lambda v:card in v['hand'])
        print('PASS three native clients, drag, hidden placement, focus, flip, inspection, rapid life, ping, counter, reveal and return')
        send(0,'click 432 33')
        peek=wait(0,lambda v:v['choice'])
        assert not send(0,'key l')['ready']
        time.sleep(.15)
        send(0,'key l')
        assert wait(0,lambda v:True)==peek
        send(0,'click 1090 25')
        paused=[wait(i,lambda v:v['paused']) for i in range(3)]
        assert [v['choice'] for v in paused]==[peek['choice'],0,0]
        self.start()
        for i in range(3):
            send(i,'key l')
        time.sleep(.2)
        for i in range(3):
            send(i,'key l')
            assert wait(i,lambda v:True)==paused[i]
        send(2,'click 1090 25')
        wait(0,lambda v:not v['paused'])
        send(0,'click 500 622')
        wait(0,lambda v:not v['choice'])
        send(0,'click 217 31')
        wait(0,lambda v:len(v['hand'])==8 and v['hand'][-1]==peek['choice'])
        print('PASS pending private peek, disconnect, suspend, server restart, exact seat views, resume and draw')

if __name__=='__main__':
    with tempfile.TemporaryDirectory() as tmp:
        from test_native import Group as DriverGroup
        group=DriverGroup(Path(tmp))
        flags=subprocess.check_output(['pkg-config','--libs','--cflags','sdl3','sdl3-ttf','libcurl','jsoncpp'],text=True).split()
        subprocess.run(['g++','-std=c++20',launch.HERE/'native_driver.cpp','-o',Path(tmp)/'driver',*flags,'-pthread'],check=True)
        try:
            group.run_test()
        finally:
            for proc,_ in group.windows:
                proc.stdin.close()
                proc.wait(timeout=5)
            launch.stop(group.server)

"""Drive the three native casual seats over real HTTPS."""
import subprocess
import tempfile
from pathlib import Path
import launch
from test_native import Group

def exercise(group):
    group.start()
    group.automatic(3, house=dict(life=25, hand=5))
    wait,send=group.wait_for,group.send
    for i in range(3):
        v=wait(i,lambda v:len(v['seats'])==3)
        assert len(v['hand'])==5 and all(p['life']==25 for p in v['seats'])
        assert 'undo' not in v and v['casual']['life']==25
    send(0,'click 1050 777')
    wait(0,lambda v:v['seats'][0]['tokens']==1)
    send(0,'click 1420 750')
    wait(1,lambda v:v['casual']['pending'])
    send(1,'click 1350 750')
    v=wait(2,lambda v:len(v['casual']['approved'])>=1 and v['seats'][1]['name'] in v['casual']['approved'])
    assert v['seats'][0]['tokens']==1
    send(2,'click 1350 750')
    wait(0,lambda v:not v['casual']['pending'] and v['seats'][0]['tokens']==0)
    send(0,'click 1530 42')
    wait(0,lambda v:v['turn']==1)
    send(0,'click 1420 750')
    wait(1,lambda v:v['casual']['pending'])
    send(1,'click 1500 750')
    wait(0,lambda v:v['turn']==1 and not v['casual']['pending'])
    send(0,'click 1350 110')
    send(0,'click 217 31')
    v=wait(0,lambda v:len(v['hand'])==6)
    assert not v['casual']['actor']
    print('PASS three SDL seats, house settings, unanimous undo, declined undo, draw closes eligibility')

if __name__=='__main__':
    with tempfile.TemporaryDirectory() as tmp:
        group=Group(Path(tmp))
        flags=subprocess.check_output(['pkg-config','--libs','--cflags','sdl3','sdl3-ttf','libcurl','jsoncpp'],text=True).split()
        subprocess.run(['g++','-std=c++20',launch.HERE/'native_driver.cpp','-o',Path(tmp)/'driver',*flags,'-pthread'],check=True)
        try:
            exercise(group)
        finally:
            for proc,_ in group.windows:
                proc.stdin.close()
                proc.wait(timeout=5)
            launch.stop(group.server)

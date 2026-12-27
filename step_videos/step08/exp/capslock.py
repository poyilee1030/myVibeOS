"""長按 Caps Lock：鍵盤每隔一段時間重送 make code。sendkey 模擬不了，改用 QMP 的 input-send-event 連送 4 次「按下」再放開，接著按 a。
用法（repo 根目錄）：python3 step_videos/step08/exp/capslock.py > …/run.out"""
import json, os, re, shutil, socket, subprocess, tempfile, time
R=subprocess.check_output(['git','rev-parse','--show-toplevel'],text=True).strip(); env=dict(os.environ,PATH=os.path.expanduser('~/opt/cross/bin:')+os.environ['PATH'])
def run(name,patch):
    d=tempfile.mkdtemp(); subprocess.run(f'git -C {R} archive 5610584 | tar x -C {d}',shell=True,check=True)
    p=d+'/kernel/keyboard.c'; s=open(p).read()
    if patch: assert patch[0] in s; open(p,'w').write(s.replace(*patch))
    subprocess.run(['make'],cwd=d,env=env,check=True,capture_output=True)
    q=subprocess.Popen(['qemu-system-x86_64','-drive',f'format=raw,file={d}/build/os.img','-display','none','-serial',f'file:{d}/s.log','-qmp',f'unix:{d}/q,server=on,wait=off'])
    try:
        time.sleep(3); c=socket.socket(socket.AF_UNIX); c.connect(d+'/q'); f=c.makefile('rw')
        def cmd(e,**a): f.write(json.dumps(dict(execute=e,arguments=a))+'\n'); f.flush(); f.readline(); time.sleep(.05)
        f.readline(); cmd('qmp_capabilities')
        key=lambda k,down: cmd('input-send-event',events=[dict(type='key',data=dict(down=down,key=dict(type='qcode',data=k)))])
        for k,n in (('caps_lock',4),('a',1),('ret',1)):
            for _ in range(n): key(k,True)
            key(k,False)
        time.sleep(.7)
    finally: q.kill(); q.wait()
    print('==',name); print('\n'.join(l for l in open(d+'/s.log',errors='replace').read().replace('\r','').split('\n') if re.match(r'> |first|kbd: \d',l))); shutil.rmtree(d)
run('repo 的寫法：只在「放開變按下」時翻轉',None)
run('拿掉 capslock_down 的判斷：每個 make 都翻轉',('if (!released && !capslock_down) {','if (!released) {'))

"""Exercise the task retry and adoption of a surviving Guard on a clean account."""
import windows as w
import time, uuid, shutil, subprocess, os
from pathlib import Path

def process(exe):
    # Only match this build by full path.
    path = w.app / (exe+'.exe')
    code = "Get-Process "+exe+" -ErrorAction SilentlyContinue | Where-Object Path -eq '"+str(path).replace("'","''")+"' | Select-Object -ExpandProperty Id"
    ids=subprocess.run(['powershell.exe','-NoProfile','-Command',code],capture_output=True).stdout.split()
    w.require(len(ids)<=1)
    return int(ids[0]) if ids else 0
def crash(pid,exe):
    k=w.c.windll.kernel32
    h=k.OpenProcess(0x1001,False,pid)
    buf=w.c.create_unicode_buffer(32768)
    size=w.c.c_ulong(32768)
    w.require(h and k.QueryFullProcessImageNameW(h,0,buf,w.c.byref(size)))
    w.require(Path(buf.value)==w.app/(exe+'.exe'))
    w.require(k.TerminateProcess(h,9))
    k.CloseHandle(h)

if __name__=='__main__':
    w.require(not w.window() and not w.window('Settings') and not w.installed_task())
    w.require(not w.data.exists() or not any(w.data.iterdir()))
    w.require(not process('Recovery') and not process('Guard'))
    w.sample=w.source/'build/tests/LongSample.exe'
    w.require(w.sample.exists())
    w.primary='qa-'+uuid.uuid4().hex
    w.backup='qa-'+uuid.uuid4().hex
    try:
        w.save(1,1,1)
        original=w.pid()
        supervisor=process('Recovery')
        w.require(original and supervisor and w.installed_task())
        w.log('scheduler started Recovery and Guard')
        crash(supervisor,'Recovery')
        w.log('test Recovery exited with code 9')
        w.until(lambda:process('Recovery') not in (0,supervisor),92)
        w.require(w.pid()==original)
        w.log('new Recovery, original Guard still alive')
        time.sleep(3)
        w.require(process('Recovery') and w.pid()==original)
        crash(original,'Guard')
        w.log('adopted test Guard exited with code 9')
        w.until(lambda:w.pid() and w.pid()!=original,20)
        w.until(w.ready)
        w.log('replacement Recovery restarted Guard; adoption OK')
        w.save(1,1,0)
        w.require(not w.installed_task() and w.guard('query')=='false')
        w.log('task removed, testing one-minute check')
        w.until(lambda:'定时检查 / 重试  UU  进程运行中' in (w.data/'events.log').read_text('utf8'),68)
        w.log('one-minute check OK')
        w.guard('quit')
        w.until(lambda:not w.window())
        w.until(lambda:not process('Recovery'))
        w.log('normal quit, Recovery exited')
    finally:
        if w.installed_task(): w.guard('remove')
        elif w.window(): w.guard('quit')
        w.until(lambda:not w.window())
        if (w.data/'settings.txt').exists() and w.primary in (w.data/'settings.txt').read_text('utf8'):
            dest=w.source/'build/tests'/('supervisor-'+uuid.uuid4().hex)
            dest.mkdir()
            for name in ['events.log','settings.txt','status.json']:
                if (w.data/name).exists():shutil.move(w.data/name,dest/name)
        w.log('cleanup task remaining',w.installed_task())

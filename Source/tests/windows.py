"""Run on a clean Windows test account. Does not disconnect Wi-Fi or use UU."""
from pathlib import Path
from subprocess import check_output, run, Popen, DEVNULL
import os, sys, time, json, ctypes as c, uuid, shutil
import winreg
source = Path(__file__).resolve().parents[1]
app = source/'build/app'
sample = source/'build/tests/GuardSample.exe'
data = Path(os.environ['LOCALAPPDATA'])/'StayOnData'
task = 'StayOn-'+json.loads(check_output(['whoami','/user','/fo','csv','/nh']).decode('mbcs').split(',')[-1].strip())
user = c.windll.user32
user.FindWindowW.restype = c.c_void_p
def window(name='Agent'):
    return user.FindWindowW('StayOn.'+name+'.v1',None)
def log(*a):
    print(time.strftime('%H:%M:%S'),*a,flush=True)
def guard(*args):
    return check_output([app/'Guard.exe',*args],timeout=35).decode()
def status():
    return json.loads(guard('status'))
def until(fn, timeout=10):
    end = time.monotonic()+timeout
    while time.monotonic()<end:
        if fn():return
        time.sleep(.25)
    raise RuntimeError('Timed out: '+str(fn))
def pid():
    n=c.c_ulong()
    user.GetWindowThreadProcessId(c.c_void_p(window()),c.byref(n))
    return n.value
def close_ui():
    if window('Settings'):
        user.PostMessageW(c.c_void_p(window('Settings')),16,0,0)
def installed_task():
    return run(['schtasks','/Query','/TN',task],stdout=DEVNULL,stderr=DEVNULL).returncode==0
def require(condition):
    if not condition: raise RuntimeError('Precondition or check failed')
def ready():
    s=status()
    return s and not s['busy'] and s['last']>0
def save(minutes=10,awake=1,auto=0):
    guard('save',str(sample),primary,str(minutes),str(awake),str(auto),backup)
    until(ready,18)
    require(status()['awake']==bool(awake))
def test():
    log('initial task',guard('query'))
    save(1,1,1)
    xml=check_output(['schtasks','/query','/tn',task,'/xml'])
    xml=xml.decode('utf-16' if b'\0' in xml[:80] else 'mbcs')
    log('task XML', [x.strip() for x in xml.splitlines() if any(k in x for k in ['Policy','Interval','Limit','Type','Level','Count'])])
    require(all(x in xml for x in ['LogonTrigger','InteractiveToken','IgnoreNew','Recovery.exe','PT0S','PT1M']))
    require('HighestAvailable' not in xml)
    require(guard('query')=='true')
    log('task registered, XML verified; awake',status()['awake'])
    require('运行中' in status()['uu'] and '备用' in status()['wifi'])
    first=pid()
    Popen([app/'Recovery.exe']).wait(timeout=5)
    Popen([app/'Guard.exe']).wait(timeout=5)
    require(pid()==first)
    log('single instance OK')
    until(lambda:'收到事件 · UU 进程退出' in (data/'events.log').read_text('utf8'),35)
    log('sample exit event')
    until(lambda:(data/'events.log').read_text('utf8').count('已启动 · 进程运行中')>=2,13)
    log('sample relaunched')
    guard('pause')
    until(lambda:status().get('paused'))
    require(not status()['awake'] and not status()['next'])
    guard('pause')
    until(lambda:ready() and status()['awake'])
    log('pause/resume OK')
    guard('check')
    until(ready)
    save(10,0,0)
    require(guard('query')=='false' and not installed_task() and pid()==first)
    log('autostart off, same Guard, power released')
    save(10,1,0)
    require(pid()==first)
    # Only crash the process that owns our test window, after verifying its path.
    h=c.windll.kernel32.OpenProcess(0x1001,False,first)
    buf=c.create_unicode_buffer(32768)
    size=c.c_ulong(32768)
    require(h and c.windll.kernel32.QueryFullProcessImageNameW(h,0,buf,c.byref(size)))
    require(Path(buf.value)==app/'Guard.exe')
    require(c.windll.kernel32.TerminateProcess(h,9))
    c.windll.kernel32.CloseHandle(h)
    log('test Guard exited with code 9')
    until(lambda:pid() and pid()!=first,20)
    until(ready)
    log('new guard PID; recovery OK')
    require('异常退出后已重新启动' in (data/'events.log').read_text('utf8'))
    user.PostMessageW(c.c_void_p(window()),0x8001,1,0x203)
    until(lambda:window('Settings'))
    hwnd=c.c_void_p(window('Settings'))
    until(lambda:user.IsWindowVisible(hwnd))
    for i in range(20):
        user.PostMessageW(hwnd,0x112,0xF020,0)  # SC_MINIMIZE
        until(lambda:user.IsIconic(hwnd))
        time.sleep(.25)
        require(window('Settings')==hwnd.value and user.IsWindowVisible(hwnd))
        if i==0:
            user.PostMessageW(c.c_void_p(window()),0x8001,1,0x203)
        elif i==1:
            Popen([app/'StayOn.exe']).wait(timeout=5)
        else:
            user.PostMessageW(hwnd,0x112,0xF120,0)  # SC_RESTORE
        until(lambda:not user.IsIconic(hwnd))
        require(window('Settings')==hwnd.value and user.IsWindowVisible(hwnd))
    close_ui()
    until(lambda:not window('Settings'))
    require(window())
    log('tray open, 20 minimize/restore cycles and close to tray OK')
    log('collecting metrics')
    time.sleep(45)
    log('normal quit')
    guard('quit')
    until(lambda:not window())
    time.sleep(91)
    require(not window())
    log('no relaunch after 91s')
if __name__=='__main__':
    require(not window() and not window('Settings') and not installed_task())
    require(not data.exists() or not any(data.iterdir()))
    require(sample.exists())
    primary='qa-'+uuid.uuid4().hex
    backup='qa-'+uuid.uuid4().hex
    networks=json.loads(guard('list'))
    require(all(row['profile'] not in [primary,backup] for row in networks['list']))
    log('WLAN read',len(networks['list']),'rows, current',bool(networks['active']))
    try:
        test()
    finally:
        close_ui()
        if window(): guard('quit')
        if installed_task(): guard('remove')
        if data.exists() and (data/'settings.txt').exists() and primary in (data/'settings.txt').read_text('utf8'):
            dest=source/'build/tests'/('results-'+uuid.uuid4().hex)
            dest.mkdir()
            for name in ['events.log','settings.txt','status.json']:
                if (data/name).exists():shutil.move(data/name,dest/name)
        log('cleanup task remaining',installed_task())

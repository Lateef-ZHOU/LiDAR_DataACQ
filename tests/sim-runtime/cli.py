"""Production executable checks: invalid inputs, real Ctrl+C and cancellation during accumulation.
Run from a developer environment with the Qt and transport DLL directories on PATH.
"""
import argparse, ctypes, json, os, pathlib, subprocess, sys, time
p = argparse.ArgumentParser()
p.add_argument('--exe', required=True); p.add_argument('--out', required=True)
a = p.parse_args(); exe = str(pathlib.Path(a.exe).resolve()); out = pathlib.Path(a.out).resolve()
out.mkdir(parents=True, exist_ok=True)
checks=[]
def check(name, passed):
    checks.append(dict(name=name, passed=bool(passed)))
    print(('PASS ' if passed else 'FAIL ') + name, flush=True)
env = os.environ.copy(); env['QT_QPA_PLATFORM']='offscreen'; env['QT_FORCE_STDERR_LOGGING']='1'
for index, args in enumerate([
    ['--fixedAxis','60','0','--accumulate','0'], ['--config','absent.json','--fixedAxis','60','0'],
    ['--fixedAxis','60'], ['--snakeAxis','60','0','90','180'], ['--wrong'],
]):
    result=subprocess.run([exe,*args],cwd=out,env=env,stdout=subprocess.PIPE,stderr=subprocess.PIPE,timeout=10)
    (out/f'invalid-{index}.log').write_bytes(result.stderr)
    check('invalid request exits without acquisition', result.returncode==1 and not (out/'Rawspec').exists())
(out/'invalid.json').write_text('{"version":1}',encoding='utf8')
result=subprocess.run([exe,'--config','invalid.json','--fixedAxis','60','0'],cwd=out,env=env,stdout=subprocess.PIPE,stderr=subprocess.PIPE,timeout=10)
check('incomplete JSON fails and stays unchanged',result.returncode==1 and (out/'invalid.json').read_text()=='{"version":1}')
result=subprocess.run([exe,'--help'],cwd=out,env=env,stdout=subprocess.PIPE,stderr=subprocess.PIPE,timeout=10)
check('help documents height then azimuth',result.returncode==0 and b'--fixedAxis HEIGHT AZIMUTH' in result.stdout)

def interrupt(proc):
    # 独立辅助进程只接入被测进程的独立控制台，不影响启动测试的终端。
    code='''import ctypes,time,sys
k=ctypes.WinDLL('kernel32',use_last_error=True)
k.FreeConsole()
if not k.AttachConsole(int(sys.argv[1])): raise OSError(ctypes.get_last_error())
k.SetConsoleCtrlHandler(None,True)
if not k.GenerateConsoleCtrlEvent(0,0): raise OSError(ctypes.get_last_error())
time.sleep(.2)
k.FreeConsole()
'''
    subprocess.run([sys.executable,'-c',code,str(proc.pid)],check=True,stdout=subprocess.PIPE,stderr=subprocess.PIPE,timeout=5)

for case, seconds in [('ui-smoke',0),('completed-frame',1),('cancel-window',30)]:
    folder=out/case; folder.mkdir(exist_ok=True)
    startup=subprocess.STARTUPINFO(); startup.dwFlags|=subprocess.STARTF_USESHOWWINDOW; startup.wShowWindow=0
    with (folder/'stdout.log').open('wb') as stdout, (folder/'stderr.log').open('wb') as stderr:
        args=[] if seconds==0 else ['--fixedAxis','60','0','--accumulate',str(seconds),'--settle','2']
        proc=subprocess.Popen([exe,*args],cwd=folder,
            env=env,stdout=stdout,stderr=stderr,creationflags=subprocess.CREATE_NEW_CONSOLE,startupinfo=startup)
        try:
            limit=time.monotonic()+20
            if seconds==0:
                time.sleep(8)
                check('UI smoke does not start acquisition',not list(folder.glob('Rawspec/**/*.bin')))
            elif seconds==1:
                while proc.poll() is None and time.monotonic()<limit:
                    if any(f.stat().st_size==720000 for f in folder.glob('Rawspec/**/*.bin')): break
                    time.sleep(.1)
                check('real headless process writes double spectrum',any(f.stat().st_size==720000 for f in folder.glob('Rawspec/**/*.bin')))
            else:
                time.sleep(6) # 2 s 移动 + 2 s 停稳后，仍处于 30 s 累积窗。
                check('long accumulation has not completed',not list(folder.glob('Rawspec/**/*.bin')))
            check('task keeps event loop responsive',proc.poll() is None)
            start=time.monotonic(); interrupt(proc); proc.wait(timeout=10)
            check('Ctrl+C cancels and exits zero promptly',proc.returncode==0 and time.monotonic()-start<5)
            check('default JSON generated',json.loads((folder/'simulation.json').read_text())['version']==1)
        finally:
            if proc.poll() is None: proc.kill(); proc.wait()
(out/'cli-results.json').write_text(json.dumps(dict(checks=checks,failures=sum(not c['passed'] for c in checks)),indent=2),encoding='utf8')
sys.exit(any(not c['passed'] for c in checks))

"""Run on the Linux Docker host; only remove containers created by this probe."""
import argparse
import datetime
import hashlib
import json
import math
import os
from pathlib import Path
import struct
import subprocess
import time
import uuid


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument('--image', default='lidar-dataacq:1.1.3-sim')
    parser.add_argument('--history-image', required=True)
    parser.add_argument('--out', type=Path, required=True)
    parser.add_argument('--sudo', action='store_true')
    args = parser.parse_args()
    output = args.out.resolve()
    output.mkdir(parents=True, exist_ok=False)
    docker = (['sudo', '-n'] if args.sudo else []) + ['docker']
    checks, products = [], {}
    owner = f'{os.getuid()}:{os.getgid()}'
    prefix = 'lidar-check-' + uuid.uuid4().hex[:10]
    config_template = json.loads((Path(__file__).resolve().parents[2] / 'config/simulation.example.json').read_text())
    config_template['gimbal']['panSpeedDegS'] = config_template['gimbal']['tiltSpeedDegS'] = 120

    def run(*command, timeout=30, required=True):
        result = subprocess.run(docker + list(command), capture_output=True, text=True, timeout=timeout)
        if required and result.returncode:
            raise RuntimeError(f'{command}: {result.stderr}')
        return result

    def check(name, passed):
        checks.append({'name': name, 'passed': bool(passed)})
        print(('PASS ' if passed else 'FAIL ') + name, flush=True)

    def inspect(container):
        return json.loads(run('inspect', container).stdout)[0]

    def mounts(folder):
        return ['--user', owner, '--network', 'none',
                '--mount', f'type=bind,src={folder / "data"},dst=/data',
                '--mount', f'type=bind,src={folder / "input.json"},dst=/config/simulation.json,readonly']

    info = json.loads(run('image', 'inspect', args.image).stdout)[0]
    (output / 'image.json').write_text(json.dumps(info, indent=2))
    check('Linux amd64 image pins Qt 6.11.2', info['Os'] == 'linux' and info['Architecture'] == 'amd64'
          and info['Config']['Labels']['io.lidar.qt.version'] == '6.11.2')
    check('application is exec entrypoint and stop signal is SIGTERM',
          info['Config']['Entrypoint'] == ['/opt/lidar/bin/LiDAR_DataACQ']
          and info['Config']['StopSignal'] == 'SIGTERM')
    help_result = run('run', '--rm', args.image)
    check('default invocation prints CLI help', '--fixedAxis HEIGHT AZIMUTH' in help_result.stdout)
    deps = run('run', '--rm', '--entrypoint', '/usr/bin/ldd', args.image, '/opt/lidar/bin/LiDAR_DataACQ').stdout
    (output / 'dependencies.txt').write_text(deps)
    check('runtime shared libraries resolve without hardware drivers', 'not found' not in deps
          and '/opt/Qt/lib/libQt6Quick.so.6' in deps and not any(x in deps.lower() for x in ('pcap', 'serialport')))
    version = run('run', '--rm', args.image, '--version').stdout.strip()
    check('image contains current application', version == '1.1.3-sim')

    for kind, required_frames in [('fixedAxis', 2), ('cycleAxis', 4), ('snakeAxis', 7), ('cancel-window', 0)]:
        folder = output / kind
        (folder / 'data').mkdir(parents=True)
        config = folder / 'input.json'
        config.write_text(json.dumps(config_template))
        config.chmod(0o444)
        before = hashlib.sha256(config.read_bytes()).hexdigest()
        name = prefix + '-' + kind.lower()
        task = 'fixedAxis' if kind == 'cancel-window' else kind
        axes = ['60', '0'] if task == 'fixedAxis' else ['60', '0', '90', '180', '270']
        accumulation = '30' if kind == 'cancel-window' else '1'
        try:
            run('run', '-d', '--name', name, *mounts(folder), args.image, '--config', '/config/simulation.json',
                '--' + task, *axes, '--accumulate', accumulation, '--settle', '2')
            context = run('exec', name, '/bin/sh', '-c',
                          'readlink /proc/1/exe; test -z "$DISPLAY$WAYLAND_DISPLAY"; test ! -d /dev/dri').stdout.strip()
            check(kind + ' runs as PID 1 without display or GPU', context == '/opt/lidar/bin/LiDAR_DataACQ')
            start_info = inspect(name)
            check(kind + ' uses requested UID and read-only config mount', start_info['Config']['User'] == owner
                  and any(m['Destination'] == '/config/simulation.json' and not m['RW'] for m in start_info['Mounts']))
            deadline = time.monotonic() + 150
            raws, radial, profiles = [], [], []
            if required_frames:
                while time.monotonic() < deadline and inspect(name)['State']['Running']:
                    raws = [p for p in (folder / 'data').glob('Rawspec/**/*.bin') if p.stat().st_size == 720000]
                    radial = list((folder / 'data').glob('Radialwind/**/*.txt'))
                    profiles = list((folder / 'data').glob('Windprofile/*.txt'))
                    if len(raws) >= required_frames and len(radial) >= required_frames and len(profiles) >= (2 if task == 'snakeAxis' else int(task == 'cycleAxis')):
                        break
                    time.sleep(.2)
                check(kind + ' produces complete beams and wind products', len(raws) >= required_frames
                      and len(radial) >= required_frames and len(profiles) >= (2 if task == 'snakeAxis' else int(task == 'cycleAxis')))
                raw_ok = bool(raws)
                for raw in raws:
                    values = struct.unpack('<90000d', raw.read_bytes())
                    raw_ok &= max(values) > 0 and all(math.isfinite(v) and 0 <= v <= 65535 for v in values)
                check(kind + ' spectra are finite little-endian doubles', raw_ok)
                # 数据尚在写入时不要求最后一份完整；已完成束的记录须可读。
                winds = []
                for path in radial:
                    try:
                        value = json.loads(path.read_text())
                        if len(value['Vrsim']) == len(value['CNRsim']) == 450 and value['date']:
                            winds.append(value)
                    except (ValueError, KeyError):
                        pass
                check(kind + ' radial JSON shape is intact', len(winds) >= required_frames)
                profile_ok = True
                for path in profiles:
                    value = json.loads(path.read_text())
                    profile_ok &= bool(value['High']) and all(len(value[k]) == len(value['High']) for k in ('HSpeed', 'HDir', 'VSpeed'))
                    profile_ok &= any(isinstance(v, (float, int)) and math.isfinite(v) for v in value['HSpeed']) and bool(value['Date'])
                check(kind + ' profile JSON shape is intact', profile_ok)
                check(kind + ' output belongs to mounted directory owner', bool(raws) and all(p.stat().st_uid == os.getuid() for p in raws))
            else:
                time.sleep(6)
                check('30 second accumulation is still running without completed spectrum', inspect(name)['State']['Running']
                      and not list((folder / 'data').glob('Rawspec/**/*.bin')))
            started = time.monotonic()
            run('stop', '--timeout', '10', name, timeout=20)
            elapsed = time.monotonic() - started
            stopped = inspect(name)
            logs = run('logs', name)
            (folder / 'container.log').write_text(logs.stdout + logs.stderr)
            (folder / 'inspect.json').write_text(json.dumps(stopped, indent=2))
            until = datetime.datetime.now(datetime.timezone.utc).strftime('%Y-%m-%dT%H:%M:%S.%fZ')
            events = run('events', '--since', start_info['State']['StartedAt'], '--until', until,
                         '--filter', f'container={name}', '--format', '{{json .}}').stdout
            (folder / 'events.jsonl').write_text(events)
            signals = [json.loads(line)['Actor']['Attributes'].get('signal') for line in events.splitlines()
                       if json.loads(line).get('Action') == 'kill']
            check(kind + ' docker stop delivers SIGTERM without SIGKILL', '15' in signals and '9' not in signals)
            check(kind + ' cancellation exits zero promptly', stopped['State']['ExitCode'] == 0
                  and not stopped['State']['OOMKilled'] and elapsed < 5
                  and '任务已取消，退出事件循环' in logs.stdout + logs.stderr)
            check(kind + ' read-only JSON remains unchanged', hashlib.sha256(config.read_bytes()).hexdigest() == before)
            products[kind] = {'raw': len(raws), 'radial': len(radial), 'profile': len(profiles), 'stopSeconds': elapsed}
        except Exception as error:
            check(kind + ': ' + str(error), False)
            logs = run('logs', name, required=False)
            (folder / 'failure.log').write_text(logs.stdout + logs.stderr)
        finally:
            run('rm', '--force', name, required=False)
        if required_frames:
            check(kind + ' data survives container removal', len(list((folder / 'data').glob('Rawspec/**/*.bin'))) >= required_frames)

    invalid = output / 'invalid'
    (invalid / 'data').mkdir(parents=True)
    (invalid / 'input.json').write_text('{"version":1}')
    bad = run('run', '--rm', *mounts(invalid), args.image, '--config', '/config/simulation.json',
              '--fixedAxis', '60', '0', required=False)
    (invalid / 'stderr.log').write_text(bad.stderr)
    check('invalid mounted JSON exits before acquisition', bad.returncode == 1 and not (invalid / 'data/Rawspec').exists())

    history = output / 'history'
    history.mkdir()
    result = run('run', '--rm', '--network', 'none', '--user', owner,
                 '--mount', f'type=bind,src={history},dst=/data', args.history_image, timeout=100, required=False)
    (history / 'container.log').write_text(result.stdout + result.stderr)
    report = history / 'runtime-results.json'
    history_report = json.loads(report.read_text()) if report.exists() else {'failures': -1, 'checks': []}
    check('QML history/configuration probe passes without rendered frames', result.returncode == 0
          and history_report['failures'] == 0 and len(history_report['checks']) == 57)
    summary = {'image': args.image, 'imageId': info['Id'], 'checks': checks, 'products': products,
               'historyChecks': len(history_report['checks']), 'failures': sum(not x['passed'] for x in checks)}
    (output / 'results.json').write_text(json.dumps(summary, ensure_ascii=False, indent=2))
    return bool(summary['failures'])


if __name__ == '__main__':
    raise SystemExit(main())

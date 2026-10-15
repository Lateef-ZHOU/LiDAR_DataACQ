# -*- coding: utf-8 -*-
"""数字样机输出的指标评估：风廓线 vs 匀强真值（随程序包给总体方用，只用标准库）。

用法：python eval_windprofile.py <保存目录> [--speed 10] [--dir 270] [--cnr-min -10] [--gate 60]
对每份 Windprofile/SIM_<会话>.txt：取 Radialwind/<会话>/ 下各束的 CNRsim，各束都 ≥ cnr-min 的门为有效门；
有效门内算水平风速 RMS 误差与风向最大误差（圆周差），与阈值 1 m/s / 10° 比。另核对 Rawspec 大小与 JSON 键名。
"""
import argparse, glob, json, math, os, sys

RAW_BYTES = 450 * 200 * 8
RMS_MAX, DIR_MAX = 1.0, 10.0


def load(path):
    with open(path, encoding='utf-8') as f:
        return json.load(f)  # NaN 字面量 Python 默认接受


def circ(a, b):
    d = abs(a - b) % 360.0
    return min(d, 360.0 - d)


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('root')
    ap.add_argument('--speed', type=float, default=10.0, help='真值水平风速 m/s（匀强）')
    ap.add_argument('--dir', type=float, default=270.0, help='真值风向 °（来向）')
    ap.add_argument('--cnr-min', type=float, default=-10.0)
    ap.add_argument('--gate', type=float, default=60.0, help='门距 m')
    a = ap.parse_args()

    raws = glob.glob(os.path.join(a.root, 'Rawspec', '*', 'SIM_*.bin'))
    bad = [p for p in raws if os.path.getsize(p) != RAW_BYTES]
    print(f'Rawspec 文件 {len(raws)} 个，大小不对的 {len(bad)} 个' + (f'：{bad[:3]}' if bad else ''))
    rws = glob.glob(os.path.join(a.root, 'Radialwind', '*', '*.txt'))
    keys_ok = all({'Vrsim', 'CNRsim', 'date'} <= set(load(p)) for p in rws)
    print(f'Radialwind 文件 {len(rws)} 个，键名 {"齐" if keys_ok else "不齐"}')

    profiles = sorted(glob.glob(os.path.join(a.root, 'Windprofile', 'SIM_*.txt')))
    print(f'Windprofile 文件 {len(profiles)} 个')
    all_ok = bool(profiles) and not bad and keys_ok
    for p in profiles:
        session = os.path.basename(p)[4:-4]
        w = load(p)
        beams = [load(q) for q in sorted(glob.glob(os.path.join(a.root, 'Radialwind', session, '*.txt')))]
        n = len(w['HSpeed'])
        if beams:
            valid = [k for k in range(n) if all(b['CNRsim'][k] >= a.cnr_min for b in beams)]
        else:
            valid = list(range(n))
        reach = next((k for k in range(n) if beams and any(b['CNRsim'][k] < a.cnr_min for b in beams)), n)
        if not valid:
            print(f'  {os.path.basename(p)}：没有有效门  FAIL'); all_ok = False; continue
        rms = math.sqrt(sum((w['HSpeed'][k] - a.speed) ** 2 for k in valid) / len(valid))
        dmax = max(circ(w['HDir'][k], a.dir) for k in valid)
        ok = rms <= RMS_MAX and dmax <= DIR_MAX
        all_ok = all_ok and ok
        print(f'  {os.path.basename(p)}：有效门 {len(valid)}（四束 CNR 都 ≥ {a.cnr_min:g} dB；自近端连续有效到第 {reach - 1} 门、斜距 {reach * a.gate:.0f} m）'
              f'  风速 RMS {rms:.2f} m/s  风向最大 {dmax:.1f}°  {"PASS" if ok else "FAIL"}')
    print('ALL PASS' if all_ok else 'SOME FAIL')
    return 0 if all_ok else 1


if __name__ == '__main__':
    sys.exit(main())

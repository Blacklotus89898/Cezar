#!/usr/bin/env python3
"""Build and run every exercise, then print a scoreboard.

    python3 scripts/grade.py                    # debug build
    python3 scripts/grade.py --mode asan        # sanitizers
    python3 scripts/grade.py --only 03-         # substring filter
    python3 scripts/grade.py --junit report.xml # for CI dashboards

Exit status is non-zero if any exercise fails to build or pass.
"""
import argparse
import re
import subprocess
import sys
import time
import xml.etree.ElementTree as ET
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
RESULT_RE = re.compile(r'^(\d+)/(\d+) tests passed', re.M)
CASE_RE = re.compile(r'^\[ (OK|FAIL) +\] (\S+)', re.M)

# ThreadSanitizer only makes sense where there are threads.
TSAN_MODULES = ('03-concurrency', '07-capstone', '02-cpp-core/ex03_shared_ptr', '05-networking/ex04_epoll_server')


def exercises():
    out = subprocess.run(['make', '-s', 'list'], cwd=ROOT, capture_output=True, text=True, check=True)
    return [line for line in out.stdout.split() if line]


def run(ex, mode, timeout):
    build = subprocess.run(['make', '-s', f'MODE={mode}', 'build', f'EX={ex}'],
                           cwd=ROOT, capture_output=True, text=True)
    if build.returncode != 0:
        return {'status': 'BUILD-ERR', 'passed': 0, 'total': 0, 'log': build.stdout + build.stderr, 'cases': []}
    binary = ROOT / 'build' / mode / ex / 'run_tests'
    env = {'ASAN_OPTIONS': 'detect_leaks=1', 'TSAN_OPTIONS': 'halt_on_error=1',
           'UBSAN_OPTIONS': 'print_stacktrace=1', 'PATH': '/usr/bin:/bin'}
    start = time.time()
    try:
        proc = subprocess.run([str(binary)], cwd=ROOT, capture_output=True, text=True, timeout=timeout, env=env)
    except subprocess.TimeoutExpired as e:
        return {'status': 'TIMEOUT', 'passed': 0, 'total': 0, 'log': (e.stdout or b'').decode(errors='replace') if isinstance(e.stdout, bytes) else (e.stdout or ''), 'cases': []}
    log = proc.stdout + proc.stderr
    m = RESULT_RE.search(proc.stdout)
    passed, total = (int(m.group(1)), int(m.group(2))) if m else (0, 0)
    if proc.returncode == 0:
        status = 'PASS'
    elif m is None:
        status = 'CRASH'
    else:
        status = 'FAIL'
    return {'status': status, 'passed': passed, 'total': total, 'log': log,
            'secs': time.time() - start, 'cases': CASE_RE.findall(proc.stdout)}


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('--mode', default='debug', choices=['debug', 'asan', 'tsan', 'release'])
    ap.add_argument('--only', default='')
    ap.add_argument('--timeout', type=int, default=180)
    ap.add_argument('--junit')
    ap.add_argument('-v', '--verbose', action='store_true', help='print logs of failing exercises')
    args = ap.parse_args()

    selected = [e for e in exercises() if args.only in e]
    if args.mode == 'tsan':
        selected = [e for e in selected if any(t in e for t in TSAN_MODULES)]

    results, bad = {}, 0
    width = max((len(e) for e in selected), default=10)
    print(f'mode={args.mode}\n')
    for ex in selected:
        r = run(ex, args.mode, args.timeout)
        results[ex] = r
        mark = {'PASS': '\033[32mPASS\033[0m'}.get(r['status'], f"\033[31m{r['status']}\033[0m")
        print(f"  {ex:<{width}}  {mark:<14} {r['passed']:>3}/{r['total']:<3}")
        if r['status'] != 'PASS':
            bad += 1
            if args.verbose:
                print('\n'.join('      ' + line for line in r['log'].splitlines()[-40:]))

    done = len(selected) - bad
    print(f'\n{done}/{len(selected)} exercises complete')

    if args.junit:
        suites = ET.Element('testsuites')
        for ex, r in results.items():
            suite = ET.SubElement(suites, 'testsuite', name=ex, tests=str(max(r['total'], 1)))
            if not r['cases']:
                case = ET.SubElement(suite, 'testcase', name='build_and_run')
                if r['status'] != 'PASS':
                    ET.SubElement(case, 'failure', message=r['status']).text = r['log'][-4000:]
            for outcome, name in r['cases']:
                case = ET.SubElement(suite, 'testcase', name=name, classname=ex)
                if outcome == 'FAIL':
                    ET.SubElement(case, 'failure', message='FAIL')
        ET.ElementTree(suites).write(args.junit, encoding='utf-8', xml_declaration=True)

    sys.exit(1 if bad else 0)


if __name__ == '__main__':
    main()

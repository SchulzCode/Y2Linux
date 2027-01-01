#!/usr/bin/env python3
"""Every test that needs neither a finished build nor a player, side by side: the Python tests, the report
receiver's (node) and the documentation check. GitHub runs this on every push (.github/workflows/tools.yml).

A new tests/test_*.py takes part by itself. Left out are the ones listed in tests/needs-build.txt (they read kernel
sources or images; the release check or a person runs them) and the golden suites platform-gate.sh runs.

  tool-tests.py                  everything; prints "TOOLS OK" only when all pass
  tool-tests.py test_sdk …       only these modules
"""
# SPDX-License-Identifier: GPL-2.0-only
import argparse
import concurrent.futures
import os
from pathlib import Path
import re
import shutil
import subprocess
import sys
import time
import unittest

ROOT = Path(__file__).resolve().parents[2]
# platform-gate.sh runs these.
IN_THE_GATE = {f'test_platform_{name}' for name in
               ('differential', 'devices', 'reports', 'observation', 'suspend', 'power_rpc', 'argparse')}
# Long modules whose tests need nothing of each other: each test runs in a process of its own.
SPLIT = {'test_sdk_music', 'test_sdk', 'test_sdk_phone'}
LIMIT_S = 300
SKIPPED = re.compile(r'^OK \(skipped=(\d+)\)$', re.M)


def needs_build():
    lines = (ROOT / 'tests/needs-build.txt').read_text().splitlines()
    return {line.split('#')[0].strip() for line in lines} - {''}


def modules():
    present = {path.stem for path in (ROOT / 'tests').glob('test_*.py')}
    unknown = needs_build() - present
    if unknown:
        raise SystemExit(f'tests/needs-build.txt names tests that are gone: {sorted(unknown)}')
    return sorted(present - needs_build() - IN_THE_GATE)


def names(suite):
    for item in suite:
        if isinstance(item, unittest.TestSuite):
            yield from names(item)
        else:
            yield item.id()


def jobs(chosen):
    """(name, command, folder) of everything to run, the long ones first."""
    python = [sys.executable, '-m', 'unittest']
    found = []
    for module in sorted(chosen, key=lambda name: name not in SPLIT):
        tests = [f'tests.{module}']
        if module in SPLIT:
            tests = list(names(unittest.defaultTestLoader.loadTestsFromName(tests[0])))
        found += [(test, [*python, test], ROOT) for test in tests]
    return found


def run(job):
    name, command, folder = job
    started = time.monotonic()
    environment = dict(os.environ, PYTHONPATH=f'{ROOT}{os.pathsep}{ROOT / "tests"}')
    try:
        result = subprocess.run(command, cwd=folder, env=environment, capture_output=True, text=True,
                                errors='replace', timeout=LIMIT_S)
        failed, output = result.returncode != 0, result.stdout + result.stderr
    except subprocess.TimeoutExpired:
        failed, output = True, f'no end after {LIMIT_S} s'
    return name, failed, output, time.monotonic() - started


def main():
    parser = argparse.ArgumentParser(description=__doc__.split('\n\n')[0])
    parser.add_argument('modules', nargs='*')
    parser.add_argument('--jobs', type=int, default=min(12, (os.cpu_count() or 2) + 2))
    args = parser.parse_args()
    sys.path[:0] = [str(ROOT), str(ROOT / 'tests')]
    work = jobs(args.modules or modules())
    if not args.modules:
        work.append(('documentation', [sys.executable, 'tools/development/check-docs.py'], ROOT))
        if shutil.which('node'):
            work.append(('report receiver', ['node', '--test'], ROOT / 'tools/reports/worker'))
        elif os.environ.get('CI'):
            raise SystemExit('node is missing')
        else:
            print('note: no node here, the report receiver and issue bot tests are left out')
    bad = 0
    with concurrent.futures.ThreadPoolExecutor(args.jobs) as pool:
        results = list(pool.map(run, work))
    for name, failed, output, _ in results:
        if failed:
            bad += 1
            print(f'--- {name}\n' + '\n'.join(output.splitlines()[-40:]))
    # A missing tool or build skips a test; that is not a pass, so name them.
    skipped = [(name, int(found[1])) for name, _, output, _ in results if (found := SKIPPED.search(output))]
    if skipped:
        print('skipped: ' + ', '.join(f'{name.removeprefix("tests.")} ({count})' for name, count in skipped))
    slowest = max(results, key=lambda result: result[3])
    print(f'{len(results)} runs, {bad} failed, the longest {slowest[3]:.0f} s ({slowest[0]})')
    print('TOOLS FAIL' if bad else 'TOOLS OK')
    return 1 if bad else 0


if __name__ == '__main__':
    sys.exit(main())

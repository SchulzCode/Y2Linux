#!/usr/bin/env python3
"""How often the platform's own code still names Reborn's files (docs/design/programs.md): lines of
production Rust with a path of Reborn in a string. The count may only fall; `--update` records a lower one.

What is left are places that read or clean Reborn's files (error reports, resets, free space). Nothing that
starts, stops, sleeps, wakes or updates the player may be among them.
"""
import re
import sys
from pathlib import Path

REPO = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(Path(__file__).parent))
from importlib import import_module  # noqa: E402

quality = import_module('code-quality')
LIMIT = Path(__file__).with_name('reborn-couplings.txt')
PATHS = re.compile(r'"[^"]*(/|\b)reborn(ctl|-bench)?(/|"|\b)[^"]*"')
# These run the player for every program: none at all.
NEUTRAL = ('commands/power', 'commands/suspend', 'commands/session', 'commands/service')
# The boot screen's own files keep their names (initramfs and recovery use them too).
SPLASH = re.compile(r'reborn-splash')


def main():
    found = []
    for _, path in quality.sources([(REPO / 'platform/crates', lambda _: 'platform')]):
        text = path.read_text()
        spans = quality.test_spans(text)
        at = 0
        for number, line in enumerate(text.splitlines(True), 1):
            start, at = at, at + len(line)
            code = line.split('//')[0] if line.lstrip().startswith('//') else line
            if '/' in code and PATHS.search(SPLASH.sub('', code)) and not any(a <= start < b for a, b in spans):
                found.append((path.relative_to(REPO), number, line.strip()))
    wrong = [f for f in found if any(part in str(f[0]) for part in NEUTRAL)]
    limit = int(LIMIT.read_text())
    if '--list' in sys.argv or wrong or len(found) > limit:
        for path, number, line in wrong or found:
            print(f'{path}:{number}: {line}')
    if '--update' in sys.argv:
        LIMIT.write_text(f'{len(found)}\n')
    elif wrong or len(found) > limit:
        print(f'couplings to Reborn: {limit} -> {len(found)}; {len(wrong)} in code that must have none')
        return 1
    print(f'couplings to Reborn: {len(found)}')
    return 0


if __name__ == '__main__':
    sys.exit(main())

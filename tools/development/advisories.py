#!/usr/bin/env python3
"""Security problems known in the Rust libraries of both programs: every library in the two lock files is looked up in
the public advisory database (osv.dev). Prints Markdown; exit 1 when a library has a problem, 0 when none has.

An advisory that does not concern the player goes into advisories-allow.txt with the reason. "Unmaintained" and
"unsound" notices are listed without failing. Not covered: the C programs Buildroot and Alpine bring (kernel, BlueZ,
OpenSSL, FFmpeg, …); those are looked at with the package updates before a release.

usage: advisories.py [LOCK FILE …]
"""
# SPDX-License-Identifier: GPL-2.0-only
import json
from pathlib import Path
import re
import sys
import urllib.request

ROOT = Path(__file__).resolve().parents[2]
LOCKS = [ROOT / 'platform/Cargo.lock', ROOT.parent / 'Y2Reborn/Cargo.lock']
ALLOWED = Path(__file__).with_name('advisories-allow.txt')
API = 'https://api.osv.dev/v1/'
PACKAGE = re.compile(r'\[\[package\]\]\nname = "([^"]+)"\nversion = "([^"]+)"\nsource = ')


def ask(path, body=None):
    request = urllib.request.Request(API + path, body and json.dumps(body).encode(), {'Content-Type': 'application/json'})
    with urllib.request.urlopen(request, timeout=60) as answer:
        return json.load(answer)


def allowed():
    """Advisory number -> why it does not concern the player."""
    lines = [line.partition('#')[0].split(None, 1) for line in ALLOWED.read_text().splitlines()]
    return {line[0]: line[1].strip() for line in lines if len(line) == 2}


def libraries(locks):
    """(name, version) -> the programs that build it in."""
    found = {}
    for lock in locks:
        program = 'Y2Reborn' if 'Y2Reborn' in lock.parts else 'the platform'
        for library in PACKAGE.findall(lock.read_text()):
            found.setdefault(library, []).append(program)
    if not found:
        raise SystemExit('no libraries found in the lock files')
    return found


def notice(advisory):
    """'unmaintained' or 'unsound' for a notice, None for a security problem."""
    kinds = [(affected.get('database_specific') or {}).get('informational') for affected in advisory.get('affected', [])]
    return kinds[0] if kinds and all(kinds) else None


def check(locks, ask=ask):
    """(problems, notices) as Markdown lines."""
    found, accepted = libraries(locks), allowed()
    names = list(found)
    answers = ask('querybatch', {'queries': [
        {'package': {'name': name, 'ecosystem': 'crates.io'}, 'version': version} for name, version in names]})['results']
    problems, notices, seen = [], [], set()
    for (name, version), answer in zip(names, answers, strict=True):
        for number in sorted({entry['id'] for entry in answer.get('vulns', [])}):
            advisory = ask('vulns/' + number)
            # The same problem comes under several numbers.
            numbers = {number, *advisory.get('aliases', [])}
            if advisory.get('withdrawn') or numbers & set(accepted) or numbers & seen:
                continue
            seen |= numbers
            kind = notice(advisory)
            line = (f'- `{name}` {version} (in {" and ".join(found[name, version])}): {advisory.get("summary", "")}, '
                    f'[{number}](https://osv.dev/vulnerability/{number})')
            (notices if kind else problems).append(line + (f' ({kind})' if kind else ''))
    return problems, notices


def main():
    problems, notices = check([Path(name).resolve() for name in sys.argv[1:]] or LOCKS)
    if problems:
        print('Known security problems in libraries we build in:\n\n' + '\n'.join(problems))
        print('\nUpdate the library, or say in `tools/development/advisories-allow.txt` why the player is not concerned.')
    if notices:
        print('\nFor information (no known security problem):\n\n' + '\n'.join(notices))
    return 1 if problems else 0


if __name__ == '__main__':
    sys.exit(main())

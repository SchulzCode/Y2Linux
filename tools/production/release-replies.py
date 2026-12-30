#!/usr/bin/env python3
"""After a release: tell the people who reported a problem that it is fixed, and ask them to try it.

  release-replies.py draft docs/validation/Y2-LINUX-1.0-BETA-10.3.md   writes the replies to out/release-replies/
  (read them, change the text, delete the ones that should not go out)
  release-replies.py post out/release-replies/1.0.0-beta.10.3.md       shows what would be posted
  release-replies.py post … --yes                                      posts them

The issues and what got better come from the report's "In short" table. Nothing is closed; an issue that already has
the reply for this release gets no second one.
"""
# SPDX-License-Identifier: GPL-2.0-only
import argparse
import json
from pathlib import Path
import re
import subprocess
import sys

ROOT = Path(__file__).resolve().parents[2]
OUT = ROOT / 'out/release-replies'
VERSION = re.compile(r'Release `(1\.0\.0-beta\.[\d.]*\d)`')
ISSUE = re.compile(r'https://github\.com/(SchulzCode/(?:Y2Linux|Y2Reborn))/issues/(\d+)')
HEAD = '## '


def gh(*args, text=None):
    return subprocess.run(['gh', *args], input=text, check=True, capture_output=True, text=True).stdout


def fixed(report):
    """(version, [(repository, number, what is better)]) of a release report."""
    version = VERSION.search(report)
    if not version:
        raise SystemExit('the report names no release (Release `1.0.0-beta.…`)')
    table = report.partition('## In short')[2].partition('\n## ')[0]
    rows = []
    for line in table.splitlines():
        cells = [cell.strip() for cell in line.strip().strip('|').split('|')]
        if line.startswith('|') and len(cells) >= 2:
            rows += [(repo, int(number), cells[1]) for repo, number in ISSUE.findall(cells[0])]
    if not rows:
        raise SystemExit('the report\'s "In short" table links no issue')
    return version[1], rows


def reply(version, better):
    return (f'This should be fixed in **Beta {version.partition("-beta.")[2]}**:\n\n> {better}\n\n'
            'You get it with **Settings → System → Software Update**. Could you try it and say here whether it works for '
            'you now? If it still happens, please send an error report from the player (**Settings → System → Error '
            'Reports**) and write its number here.\n\nThank you for reporting it!')


def draft(version, rows, states):
    parts = [f'# Replies for {version}\n\nChange or delete what should not go out as it is. Posted by release-replies.py post.']
    for repo, number, better in rows:
        title, author, state = states[repo, number]
        parts.append(f'{HEAD}{repo}#{number}\n<!-- {title} · by {author} · {state} -->\n\n{reply(version, better)}')
    return '\n\n'.join(parts) + '\n'


def replies(text):
    """(version, [(repository, number, body)]) of a draft file."""
    version = re.match(r'# Replies for (\S+)', text)
    if not version:
        raise SystemExit('not a file of replies')
    found = []
    for part in re.split(rf'^{HEAD}(?=SchulzCode/)', text, flags=re.M)[1:]:
        name, _, body = part.partition('\n')
        repo, _, number = name.strip().partition('#')
        body = re.sub(r'<!--.*?-->', '', body, flags=re.S).strip()
        if repo not in ('SchulzCode/Y2Linux', 'SchulzCode/Y2Reborn') or not number.isdigit() or not body:
            raise SystemExit(f'cannot read the reply "{name.strip()}"')
        found.append((repo, int(number), body))
    return version[1], found


def state(repo, number):
    issue = json.loads(gh('issue', 'view', str(number), '-R', repo, '--json', 'title,author,state'))
    return issue['title'], issue['author']['login'], issue['state'].lower()


def post(version, found, yes):
    mark = f'<!-- fixed-in {version} -->'
    for repo, number, body in found:
        comments = gh('api', '--paginate', f'repos/{repo}/issues/{number}/comments', '--jq', '.[].body')
        if mark in comments:
            print(f'{repo}#{number}: already told')
        elif yes:
            gh('issue', 'comment', str(number), '-R', repo, '--body-file', '-', text=f'{mark}\n{body}')
            print(f'{repo}#{number}: posted')
        else:
            print(f'--- {repo}#{number}\n{body}\n')
    if not yes:
        print('Nothing was posted. Add --yes to post these.')


def main():
    parser = argparse.ArgumentParser(description=__doc__.split('\n\n')[0])
    commands = parser.add_subparsers(dest='command', required=True)
    commands.add_parser('draft').add_argument('report', type=Path)
    posting = commands.add_parser('post')
    posting.add_argument('file', type=Path)
    posting.add_argument('--yes', action='store_true', help='post them (without: only show)')
    args = parser.parse_args()
    if args.command == 'post':
        post(*replies(args.file.read_text()), args.yes)
        return
    version, rows = fixed(args.report.read_text())
    target = OUT / f'{version}.md'
    if target.exists():
        raise SystemExit(f'{target} exists; it may hold your changes')
    OUT.mkdir(parents=True, exist_ok=True)
    target.write_text(draft(version, rows, {(repo, number): state(repo, number) for repo, number, _ in rows}))
    print(f'{len(rows)} replies in {target}')


if __name__ == '__main__':
    sys.exit(main())

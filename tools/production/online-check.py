#!/usr/bin/env python3
"""Is everything players and visitors fetch there and correctly signed? The website, the skin and app stores, the
update index with the release it names, and the receiver of error reports. Reads only; prints one Markdown line per
problem and exits 1 when there is one. Needs Y2Reborn beside this repository (its signature code and the public keys).
"""
# SPDX-License-Identifier: GPL-2.0-only
from concurrent.futures import ThreadPoolExecutor
import hashlib
import json
from pathlib import Path
import sys
import urllib.error
import urllib.request

from cryptography.exceptions import InvalidSignature
from cryptography.hazmat.primitives.asymmetric.ed25519 import Ed25519PublicKey

ROOT = Path(__file__).resolve().parents[2]
REBORN = ROOT.parent / 'Y2Reborn'
SITE = 'https://schulzcode.github.io/Y2Reborn/'
PAGES = ['', 'features/', 'make/', 'skins/', 'skins/submit.html', 'apps/', 'apps/submit.html']
RELEASES = 'https://github.com/SchulzCode/Y2Linux/releases/'
RECEIVER = 'https://reports.schulzcode.dev/v1/report'
TRIES = 3
# The receiver's firewall refuses Python's own name.
AGENT = {'User-Agent': 'y2linux-online-check'}


def fetch(url, head=False):
    """The bytes at `url` (with `head` only whether it is there)."""
    for left in reversed(range(TRIES)):
        try:
            request = urllib.request.Request(url, headers=AGENT, method='HEAD' if head else 'GET')
            with urllib.request.urlopen(request, timeout=60) as answer:
                return answer.read()
        except urllib.error.HTTPError as error:
            if error.code < 500 or not left:
                raise
        except (urllib.error.URLError, TimeoutError):
            if not left:
                raise


def store(kind, fetch=fetch):
    """Every signed file of a store is there and is the signed one, as a player checks it."""
    sys.path[:0] = [str(REBORN / 'tools/skins'), str(REBORN / 'tools/apps')]
    import app_store
    import signing
    import store as skin_store
    base = f'{SITE}{kind}/store/'
    if kind == 'apps':
        catalogue = signing.read(fetch(base + 'catalog.signed'), app_store.public_keys(), app_store.MAGIC)
    else:
        catalogue = signing.read(fetch(base + 'catalog.signed'), skin_store.public_keys())

    def entry(item):
        problems = []
        if hashlib.sha256(fetch(base + item['package'])).hexdigest() != item['sha256']:
            problems.append(f'{kind}: `{item["package"]}` is not the signed file')
        pictures = [picture if isinstance(picture, str) else picture['path'] for picture in item['pictures']]
        for path in (item['zip'], *pictures):
            fetch(base + path, head=True)
        return problems
    with ThreadPoolExecutor(8) as pool:
        return [problem for found in pool.map(entry, catalogue[kind]) for problem in found]


def signed(raw, signature, key_id, trust):
    keys = {key['id']: key['public_key_hex'] for key in trust['keys']
            if key['purpose'] == 'release' and key['status'] == 'active'}
    try:
        Ed25519PublicKey.from_public_bytes(bytes.fromhex(keys[key_id])).verify(signature, raw)
    except (KeyError, InvalidSignature, ValueError):
        return False
    return True


def updates(fetch=fetch):
    """The update index and the manifest it names carry our signature, and the files of that release are there."""
    trust = json.loads((ROOT / 'tools/update/trust.json').read_text())
    latest = RELEASES + 'latest/download/'
    raw = fetch(latest + 'releases.json')
    index = json.loads(raw)
    if not signed(raw, fetch(latest + 'releases.sig'), index['key_id'], trust):
        return ['updates: the signature of `releases.json` is wrong']
    offered = index['latest']
    base = f'{RELEASES}download/{offered["tag"]}/'
    raw = fetch(base + 'manifest.json')
    manifest = json.loads(raw)
    problems = []
    if hashlib.sha256(raw).hexdigest() != offered['manifest_sha256']:
        problems.append(f'updates: the manifest of {offered["tag"]} is not the one the index names')
    if not signed(raw, fetch(base + 'manifest.sig'), manifest['key_id'], trust):
        problems.append(f'updates: the signature of the manifest of {offered["tag"]} is wrong')
    for name in ('rootfs.ext4.gz', 'bootimg.img.gz'):
        fetch(base + name, head=True)
    return problems


def receiver():
    """It takes reports with POST only, so 405 for a plain request means it is there."""
    try:
        fetch(RECEIVER)
    except urllib.error.HTTPError as error:
        return [] if error.code == 405 else [f'error reports: the receiver answers {error.code}']
    return ['error reports: the receiver answers a plain request']


def website():
    for page in PAGES:
        fetch(SITE + page, head=True)
    return []


def guarded(name, check):
    try:
        return check()
    except (OSError, KeyError, ValueError) as error:
        return [f'{name}: {getattr(error, "url", None) or ""} {error}'.replace('  ', ' ')]


def main():
    checks = {'website': website, 'skins': lambda: store('skins'), 'apps': lambda: store('apps'),
              'updates': updates, 'error reports': receiver}
    with ThreadPoolExecutor(len(checks)) as pool:
        problems = [problem for found in pool.map(guarded, *zip(*checks.items())) for problem in found]
    if problems:
        print('Not reachable or not as signed:\n\n' + '\n'.join('- ' + problem for problem in problems))
        return 1
    print('The website, both stores, the update index and the report receiver are there and correctly signed.')
    return 0


if __name__ == '__main__':
    sys.exit(main())

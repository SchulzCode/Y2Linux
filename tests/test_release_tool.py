import hashlib
import os
import tempfile
import unittest
from pathlib import Path
from unittest.mock import patch

from tools.production import release


class ReleaseTool(unittest.TestCase):
    def test_release_notes_mark_what_only_the_github_page_needs(self):
        good = ('**Beta**\n\n## What\'s new\n- x\n\n<!-- github-only -->\n\n## Install from stock\n1. y\n\n'
                '<!-- /github-only -->\n\nBeta software.')
        release.check_notes(good)
        release.check_notes(good.replace('1. y', '1. ' + 'y' * 5000))  # GitHub-only may be long
        template = (Path(__file__).resolve().parents[1] / 'docs/RELEASE-NOTES-TEMPLATE.md').read_text()
        release.check_notes(template.split('```markdown\n', 1)[1].split('\n```', 1)[0])
        for bad in ('**Beta**\n\n## Install from stock',                      # no marker
                    '<!-- github-only -->\n\n## Files',                        # never closed
                    '<!-- /github-only -->\n\n<!-- github-only -->',           # out of order
                    'text <!-- github-only -->\n\n<!-- /github-only -->',      # inside a paragraph
                    good.replace('## What', '## Changes and what'),            # updater hides above it
                    good.replace('- x', '- ' + 'x' * 4000)):                   # past the updater's cut
            with self.assertRaises(SystemExit, msg=bad):
                release.check_notes(bad)

    def test_prune_keeps_the_workspace_and_two_release_outputs(self):
        with tempfile.TemporaryDirectory() as temporary:
            out = Path(temporary) / 'out'
            def folder(name, age, files=()):
                path = out / name
                path.mkdir(parents=True)
                for file, text in files:
                    (path / file).parent.mkdir(parents=True, exist_ok=True)
                    (path / file).write_text(text)
                os.utime(path, (1000 + age, 1000 + age))
                return path
            folder('build', 9, [('buildroot/host/lib/x.pc', f'prefix={out}/power-final-34-build/buildroot\n')])
            for number, age in (('34', 1), ('50', 2), ('51', 3)):
                folder(f'power-final-{number}-build', age)
            for label, age in (('52', 4), ('53', 5), ('54', 6)):
                folder(f'release-{label}', age, [('summary.json', '{}'), ('update/manifest.json', '{}')]
                       + [('published.json', '{}')] * (label != '54'))
            folder('y2linux-1.0.0-beta.2-update', 3, [('manifest.json', '{}')])
            folder('y2linux-platform-v1-power-final-candidate-49', 2)
            folder('release-51-assets', 3)
            for keep in ('deep-sleep-final', 'rea', 'screenshots'):
                folder(keep, 0)
            project = Path(temporary)
            (project / 'tools/build').mkdir(parents=True)
            (project / 'tools/build/inputs.lock.json').write_text('{}')
            (project / 'tools/build/connectivity-host.lock.json').write_text('[]')
            active = 'environment-m5-' + hashlib.sha256(b'{}[]').hexdigest()[:12]
            for name in ('environment', active, 'environment-m5-0123456789ab', 'environment-alpine-retired'):
                (project / '.cache' / name).mkdir(parents=True)
            with patch.object(release, 'OUT', out), patch.object(release, 'WORKSPACE', out / 'build'), \
                    patch.object(release, 'PROJECT', project):
                removed, skipped = release.prune(2)
                # 54 was built but not published: the base stays the published 53.
                self.assertEqual(release.previous_package(out / 'release-55'), out / 'release-53/update')
            left = sorted(path.name for path in out.iterdir())
            self.assertEqual(left, ['build', 'deep-sleep-final', 'power-final-34-build', 'rea',
                                    'release-53', 'release-54', 'screenshots'])
            self.assertIn('power-final-34-build', skipped[0])  # the workspace still uses it
            self.assertEqual(sorted(path.name for path in (project / '.cache').iterdir()), ['environment', active])

    def test_reborn_must_carry_the_same_contract_crate(self):
        with tempfile.TemporaryDirectory() as temporary:
            project, reborn = Path(temporary) / 'Y2Linux', Path(temporary) / 'Y2Reborn'
            crate = project / release.CONTRACT
            (crate / 'src').mkdir(parents=True)
            (crate / 'Cargo.toml').write_text('[package]\nname = "y2p-contract"\n')
            (crate / 'src/lib.rs').write_text('pub const A: u32 = 1;\n')
            (crate / 'target/debug').mkdir(parents=True)
            (crate / 'target/debug/build-output').write_text('ignored')
            with patch.object(release, 'PROJECT', project), patch.object(release, 'REBORN', reborn), \
                    patch.object(release, 'git', lambda repo, *a: 'a' * 40):
                self.assertIn('has no', release.contract_difference())
                release.sync_contract()
                copy = reborn / release.CONTRACT_COPY
                self.assertIsNone(release.contract_difference())
                self.assertFalse((copy / 'target').exists())
                stamp = (copy / release.CONTRACT_STAMP).read_text()
                self.assertIn('y2linux_commit ' + 'a' * 40, stamp)
                self.assertIn('tree_sha256 ' + release.contract_tree(crate), stamp)
                (copy / 'src/lib.rs').write_text('pub const A: u32 = 2;\n')  # edited in Reborn
                self.assertIn('differs', release.contract_difference())
                release.sync_contract()
                (crate / 'src/new.rs').write_text('')  # changed in Y2Linux, not copied yet
                self.assertIn('differs', release.contract_difference())

    def test_source_archives_are_reproducible(self):
        with tempfile.TemporaryDirectory() as temporary:
            root = Path(temporary) / 'legal-info'
            (root / 'sources/zlib-1').mkdir(parents=True)
            (root / 'sources/zlib-1/zlib.tar.gz').write_bytes(b'zlib')
            (root / 'host-sources/m4-1').mkdir(parents=True)
            (root / 'host-sources/m4-1/m4.tar.xz').write_bytes(b'm4')
            digests = []
            for attempt in range(2):
                for path in root.rglob('*'):
                    os.utime(path, (1000 + attempt, 1000 + attempt))
                archive = Path(temporary) / f'third-{attempt}.tar'
                release.deterministic_tar(archive, root, ['sources/zlib-1', 'host-sources'], 1700000000)
                digests.append(hashlib.sha256(archive.read_bytes()).hexdigest())
            self.assertEqual(digests[0], digests[1])
            with release.tarfile.open(archive) as tar:
                names = tar.getnames()
                self.assertEqual(names, sorted(names))
                self.assertIn('legal-info/sources/zlib-1/zlib.tar.gz', names)
                self.assertTrue(all(member.uid == 0 and member.mtime == 1700000000 for member in tar.getmembers()))

    def test_toolchain_library_sources_ship_with_every_release(self):
        # V1 readiness A7: glibc and the GCC runtime come from the prebuilt Bootlin
        # toolchain; the hashes of their sources are pinned with it, not taken from the
        # Buildroot release, which moves on to newer versions.
        from tools.production import toolchain_sources as sources
        _, rows = sources.summary()
        for package, (mirrors, licence) in sources.SOURCES.items():
            algorithm, digest = sources.pinned(rows[package]['SOURCE ARCHIVE'])
            self.assertEqual(len(digest), {'sha256': 64, 'sha512': 128}[algorithm])
            self.assertTrue(mirrors and licence)
        with self.assertRaises(SystemExit):
            sources.pinned('glibc-0.tar.gz')
        text = Path(release.__file__).read_text()
        build = text[text.index('def build('):text.index('def publish(')]
        self.assertLess(build.index('toolchain_sources()'),
                        build.index("sources-buildroot-legal-info.tar'"))
        # publish uploads every asset: a link into an older release would break when github-prune deletes it.
        publish = text[text.index('def publish('):text.index('def main(')]
        self.assertIn("upload = sorted((release / 'assets').iterdir())", publish)
        self.assertNotIn('Sources unchanged', publish)

    def test_github_prune_keeps_the_newest_releases_and_their_sources(self):
        def made(number, body='', assets=()):
            return {'tag_name': f'baseline-{number}', 'name': f'Beta {number}', 'draft': False,
                    'published_at': f'2026-11-{number:02d}T00:00:00Z', 'body': body,
                    'assets': [{'name': name} for name in assets]}
        url = f'https://github.com/{release.REPO}/releases/download'
        link = f'- [`linux-6.18.56.tar.xz`]({url}/baseline-1/linux-6.18.56.tar.xz) (attached to `baseline-1`)'
        releases = [made(1, assets=['linux-6.18.56.tar.xz']), made(2), made(3, link), made(4, link),
                    made(5, assets=['manifest.json'])]
        calls = []
        with patch.object(release, 'github_releases', lambda: sorted(releases, key=lambda r: r['published_at'],
                                                                    reverse=True)), \
                patch.object(release, 'gh', lambda *args: calls.append(args[:2] + args[2:3])):
            self.assertEqual(release.prune_github(3, dry_run=True)[1], ['baseline-1', 'baseline-2'])
            self.assertEqual(calls, [])  # a dry run changes nothing on GitHub
            kept, doomed, moves = release.prune_github(3)
        self.assertEqual(kept, ['baseline-5', 'baseline-4', 'baseline-3'])
        # The kernel source moves to the newest kept release that links it, before baseline-1 goes.
        self.assertEqual(moves, {('baseline-1', 'linux-6.18.56.tar.xz'): 'baseline-4'})
        self.assertEqual(calls, [('release', 'download', 'baseline-1'), ('release', 'upload', 'baseline-4'),
                                 ('release', 'edit', 'baseline-4'), ('release', 'edit', 'baseline-3'),
                                 ('release', 'delete', 'baseline-2'), ('release', 'delete', 'baseline-1')])


if __name__ == '__main__':
    unittest.main()

"""tools/build/prepare.py: a package Alpine's server no longer has comes from the release archive (#196)."""
import hashlib
import io
import json
import tarfile
import tempfile
import unittest
import urllib.error
from pathlib import Path
from unittest.mock import patch

from tools.build import prepare
from tools.production import modernize_buildroot, release


class BuildInputs(unittest.TestCase):
    def setUp(self):
        folder = tempfile.TemporaryDirectory()
        self.addCleanup(folder.cleanup)
        self.project = Path(folder.name)
        (self.project / 'tools/build').mkdir(parents=True)
        self.cache = self.project / '.cache/apks'
        self.cache.mkdir(parents=True)
        self.data = {'kept-1.apk': b'kept', 'gone-1.apk': b'gone'}
        self.items = [dict(name=name, url=f'https://alpine/{name}', sha256=hashlib.sha256(data).hexdigest())
                      for name, data in self.data.items()]
        for name, items in (('inputs', self.items[:1]), ('connectivity-host', self.items[1:])):
            (self.project / f'tools/build/{name}.lock.json').write_text(json.dumps({'apk_packages': items}))
        self.archives = {}
        self.asked = []

    def open(self, url, timeout):
        self.asked.append(url)
        if url == prepare.RELEASES:
            assets = [dict(name=name, browser_download_url=f'https://github/{name}') for name in self.archives]
            return io.BytesIO(json.dumps([{'assets': []}, {'assets': assets}]).encode())
        name = url.rsplit('/', 1)[1]
        if name in self.archives:
            return io.BytesIO(self.archives[name])
        if name == 'kept-1.apk':
            return io.BytesIO(self.data[name])
        raise urllib.error.HTTPError(url, 404, 'Not Found', None, None)

    def fetch(self):
        with patch.object(prepare.urllib.request, 'urlopen', self.open), patch('builtins.print'):
            prepare.fetch_locked(self.project, self.items, self.cache, False)

    def released(self):
        """The archive as a release carries it, made from a full cache that is then emptied."""
        for name, data in self.data.items():
            (self.cache / name).write_bytes(data)
        target = release.build_packages(self.project, 0, self.project)
        self.archives[target.name] = target.read_bytes()
        for name in self.data:
            (self.cache / name).unlink()

    def test_a_missing_package_comes_from_the_release(self):
        self.released()
        self.fetch()
        for name, data in self.data.items():
            self.assertEqual((self.cache / name).read_bytes(), data)
        self.assertEqual(sorted(path.name for path in self.cache.iterdir()), sorted(self.data))
        self.asked.clear()
        self.fetch()
        self.assertEqual(self.asked, [], 'nothing is fetched twice')

    def test_no_release_with_these_locks_is_said_plainly(self):
        with self.assertRaisesRegex(SystemExit, 'no release carries'):
            self.fetch()

    def test_a_package_the_release_changed_is_refused(self):
        self.data['gone-1.apk'] = b'evil'
        name = prepare.packages_name(self.project)
        stream = io.BytesIO()
        with tarfile.open(fileobj=stream, mode='w') as archive:
            info = tarfile.TarInfo('build-packages/gone-1.apk')
            info.size = 4
            archive.addfile(info, io.BytesIO(b'evil'))
        self.archives[name] = stream.getvalue()
        with self.assertRaisesRegex(SystemExit, 'Checksum mismatch'):
            self.fetch()
        self.assertFalse((self.cache / 'gone-1.apk').exists())


class VersionPins(unittest.TestCase):
    def test_a_resumed_build_applies_a_pin_only_once(self):
        with tempfile.TemporaryDirectory() as folder:
            recipe = Path(folder) / 'iperf3.mk'
            recipe.write_text('IPERF3_VERSION = 3.22\n')
            for _ in range(2):
                modernize_buildroot.replace_once(recipe, 'IPERF3_VERSION = 3.22', 'IPERF3_VERSION = 3.22.2')
                self.assertEqual(recipe.read_text(), 'IPERF3_VERSION = 3.22.2\n')
            with self.assertRaises(ValueError):
                modernize_buildroot.replace_once(recipe, 'OTHER_VERSION = 1', 'OTHER_VERSION = 2')


if __name__ == '__main__':
    unittest.main()

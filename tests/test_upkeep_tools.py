"""The tools around a release: replies to reporters, library advisories, the online check, the test on a player."""
import hashlib
import importlib.util
import json
import tempfile
import unittest
from pathlib import Path
from unittest import mock

from cryptography.hazmat.primitives.asymmetric.ed25519 import Ed25519PrivateKey

ROOT = Path(__file__).resolve().parents[1]


def tool(path):
    spec = importlib.util.spec_from_file_location(Path(path).stem.replace('-', '_'), ROOT / path)
    module = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(module)
    return module


replies = tool('tools/production/release-replies.py')
online = tool('tools/production/online-check.py')
advisories = tool('tools/development/advisories.py')
player_test = tool('tools/development/player-test.py')

REPORT = '''# Y2Linux 1.0 Beta 10.3
Release `1.0.0-beta.10.3`, Y2Reborn `1.0.0-beta.10.3`. Previous release: Beta 10.2.1.
## In short
| Report | What is better | Checked |
| --- | --- | --- |
| [Reborn #298](https://github.com/SchulzCode/Y2Reborn/issues/298) | Songs can be deleted | yes |
| [L #1](https://github.com/SchulzCode/Y2Linux/issues/1), [L #2](https://github.com/SchulzCode/Y2Linux/issues/2) | It sleeps | no |
## Later
| [other](https://github.com/SchulzCode/Y2Linux/issues/3) | not fixed | |
'''


class ReleaseReplies(unittest.TestCase):
    def test_from_the_report_to_the_posts(self):
        version, rows = replies.fixed(REPORT)
        self.assertEqual(version, '1.0.0-beta.10.3')
        self.assertEqual([(repo[11:], number) for repo, number, _ in rows], [('Y2Reborn', 298), ('Y2Linux', 1), ('Y2Linux', 2)])
        text = replies.draft(version, rows, {(repo, number): ('A title', 'someone', 'open') for repo, number, _ in rows})
        again, found = replies.replies(text)
        self.assertEqual((again, len(found)), (version, 3))
        self.assertIn('**Beta 10.3**:\n\n> Songs can be deleted', found[0][2])
        self.assertNotIn('A title', found[0][2])  # the note for the maintainer is not posted

    def test_nothing_is_posted_without_yes_or_twice(self):
        calls = []

        def gh(*args, text=None):
            calls.append((args, text))
            return '<!-- fixed-in 1.0.0-beta.10.3 -->\nhello' if 'issues/1/' in args[2] else ''
        found = [('SchulzCode/Y2Linux', 1, 'text'), ('SchulzCode/Y2Linux', 2, 'text')]
        with mock.patch.object(replies, 'gh', gh), mock.patch('builtins.print'):
            replies.post('1.0.0-beta.10.3', found, yes=False)
            self.assertFalse([call for call in calls if 'comment' in call[0]])
            replies.post('1.0.0-beta.10.3', found, yes=True)
        posted = [call for call in calls if 'comment' in call[0]]
        self.assertEqual([call[0][2] for call in posted], ['2'])
        self.assertTrue(posted[0][1].startswith('<!-- fixed-in 1.0.0-beta.10.3 -->'))


class Advisories(unittest.TestCase):
    def test_problems_notices_and_exceptions(self):
        known = {'A-1': {'summary': 'reads too far', 'aliases': ['CVE-1'], 'affected': [{}]},
                 'CVE-1': {'summary': 'reads too far', 'aliases': ['A-1'], 'affected': [{}]},
                 'A-2': {'summary': 'left alone', 'affected': [{'database_specific': {'informational': 'unmaintained'}}]},
                 'A-3': {'summary': 'not for us', 'affected': [{}]}}

        def ask(path, body=None):
            if body is None:
                return known[path.partition('/')[2]]
            self.assertEqual([query['package']['name'] for query in body['queries']], ['one', 'two'])
            return {'results': [{'vulns': [{'id': 'A-1'}, {'id': 'CVE-1'}, {'id': 'A-3'}]}, {'vulns': [{'id': 'A-2'}]}]}
        with tempfile.TemporaryDirectory() as directory:
            lock = Path(directory, 'Cargo.lock')
            lock.write_text('[[package]]\nname = "ours"\nversion = "1.0.0"\n\n' + ''.join(
                f'[[package]]\nname = "{name}"\nversion = "1.0.0"\nsource = "registry"\n\n' for name in ('one', 'two')))
            with mock.patch.object(advisories, 'allowed', lambda: {'A-3': 'why'}):
                problems, notices = advisories.check([lock], ask)
        self.assertEqual((len(problems), len(notices)), (1, 1))
        self.assertIn('`one` 1.0.0', problems[0])
        self.assertIn('(unmaintained)', notices[0])

    def test_every_exception_has_a_reason(self):
        self.assertTrue(all(reason for reason in advisories.allowed().values()))


class OnlineCheck(unittest.TestCase):
    def setUp(self):
        key = Ed25519PrivateKey.generate()
        self.trust = {'keys': [{'id': 'k', 'purpose': 'release', 'status': 'active',
                                'public_key_hex': key.public_key().public_bytes_raw().hex()}]}
        manifest = json.dumps({'key_id': 'k'}).encode()
        index = json.dumps({'key_id': 'k', 'latest': {'tag': 't', 'manifest_sha256': hashlib.sha256(manifest).hexdigest()}}).encode()
        self.files = {'releases.json': index, 'releases.sig': key.sign(index), 'manifest.json': manifest,
                      'manifest.sig': key.sign(manifest), 'rootfs.ext4.gz': b'', 'bootimg.img.gz': b''}

    def updates(self):
        with mock.patch.object(online.json, 'loads', side_effect=[self.trust, *map(json.loads, (
                self.files['releases.json'], self.files['manifest.json']))]):
            return online.updates(lambda url, head=False: self.files[url.rpartition('/')[2]])

    def test_the_update_index_and_its_manifest_are_checked(self):
        self.assertEqual(self.updates(), [])
        self.files['manifest.sig'] = bytes(64)
        self.assertIn('manifest of t is wrong', self.updates()[0])
        self.files['releases.sig'] = bytes(64)
        self.assertIn('`releases.json` is wrong', self.updates()[0])

    def test_a_missing_file_is_a_problem_not_a_crash(self):
        def check():
            raise OSError('gone')
        self.assertEqual(online.guarded('website', check), ['website: gone'])


class FakePlayer:
    """Answers as a player does; `moves` is how fast its song runs."""

    def __init__(self, moves=1.0, xruns=0, slept=1, warns=''):
        self.moves, self.xruns, self.slept, self.warns = moves, xruns, slept, warns
        self.asked, self.time = [], 0.0

    def run(self, command, timeout=60):
        self.asked.append(command)
        if command == 'dmesg':
            return self.warns
        if 'charge_behaviour' in command and command.startswith('cat /sys'):
            return '[auto] inhibit-charge'
        if command.endswith('suspend_stats/success'):
            return str(self.slept if any('setsid' in asked for asked in self.asked) else 0)
        return ''

    def json(self, command):
        self.asked.append(command)
        played = 'rebornctl resume' in self.asked
        return {'y2-platform status system': {'record': {'build_id': 'Y2LINUX-1.0.0-BETA-10.3'}},
                'y2-platform health': {'checks': [{'name': 'sd', 'state': 'OK'}, {'name': 'gps', 'state': 'UNAVAILABLE'}]},
                'y2-platform update status': {'state': 'Acknowledged'}}.get(command) or {
            'audio': {'metrics': dict.fromkeys(player_test.TROUBLE, 0) | {'audio_xruns': self.xruns if played else 0}},
            'playback': {'track_id': 1, 'duration_ms': 200000, 'position_ms': int(self.time * 1000 * self.moves), 'state': 'paused'}}

    def wait(self, seconds=0):
        return 'boot'


class PlayerTest(unittest.TestCase):
    def run_steps(self, player, version='1.0.0-beta.10.3'):
        clock = mock.Mock(monotonic=lambda: player.time, sleep=lambda seconds: setattr(player, 'time', player.time + seconds))
        with mock.patch.object(player_test, 'time', clock):
            return {name: good for name, good, _ in player_test.run(player, version)}

    def test_a_good_player_passes_and_gets_its_song_back(self):
        player = FakePlayer()
        self.assertEqual(self.run_steps(player), {'Start': True, 'Play': True, 'Sleep and wake': True, 'Update': True})
        self.assertIn('rebornctl pause', player.asked)
        self.assertIn('rebornctl seek 0', player.asked)

    def test_what_makes_each_step_fail(self):
        self.assertFalse(self.run_steps(FakePlayer(), version='1.0.0-beta.11')['Start'])
        self.assertFalse(self.run_steps(FakePlayer(warns='CPU0: hard LOCKUP'))['Start'])
        self.assertFalse(self.run_steps(FakePlayer(moves=0.5))['Play'])
        self.assertFalse(self.run_steps(FakePlayer(xruns=2))['Play'])
        self.assertFalse(self.run_steps(FakePlayer(slept=0))['Sleep and wake'])


if __name__ == '__main__':
    unittest.main()

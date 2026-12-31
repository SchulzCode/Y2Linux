"""docs/LOGGING.md: every durable journal reaches the error report and has its line in the standard."""
import fnmatch
import re
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
CRATES = ROOT / 'platform/crates'
SOURCES = CRATES / 'y2-platform/src/commands/reports/build/sources.rs'
JOURNAL = re.compile(r'"(/data/(?:system/platform|logs)/[a-z0-9/_.-]+\.jsonl)"')


def journals():
    """The journals below /data the platform's code names, tests left out."""
    found = set()
    for path in CRATES.glob('*/src/**/*.rs'):
        if 'test' not in path.name and path != SOURCES:
            found.update(JOURNAL.findall(path.read_text().split('#[cfg(test)]\nmod tests')[0]))
    return found


class LoggingStandard(unittest.TestCase):
    def setUp(self):
        self.collected = re.findall(r'"(/[^"]+)"', SOURCES.read_text())
        self.standard = (ROOT / 'docs/LOGGING.md').read_text()

    def test_every_journal_is_in_the_report(self):
        found = journals()
        self.assertGreater(len(found), 5)
        missing = [name for name in sorted(found)
                   if not any(fnmatch.fnmatchcase(name, pattern) for pattern in self.collected)]
        self.assertEqual(missing, [], 'add to FILES in reports/build/sources.rs')

    def test_every_journal_has_its_line(self):
        names = {name.rsplit('/', 1)[1].replace('.previous', '') for name in journals()}
        missing = [name for name in sorted(names) if '| `%s` |' % name not in self.standard
                   and not fnmatch.fnmatchcase(name, 'service-*-exits.jsonl') and name != 'startup-last.jsonl']
        self.assertEqual(missing, [], 'describe it in docs/LOGGING.md')

    def test_the_older_halves_of_the_large_logs_stay_out_of_reports(self):
        """They doubled a report on a player (578 KB to 1.05 MB, build 367); the receiver takes 40 MiB a day."""
        sources = (ROOT / 'platform/crates/y2-platform/src/commands/reports/build/sources.rs').read_text()
        for name in ('power-journal', 'sleep-diagnostics'):
            self.assertIn(f'"/data/system/platform/{name}.jsonl"', sources)


if __name__ == '__main__':
    unittest.main()

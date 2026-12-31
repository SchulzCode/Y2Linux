"""platform-supervise: why a service ended stays on Y2DATA, bounded."""
import json
import re
import subprocess
import tempfile
import unittest
from pathlib import Path

SCRIPT = Path(__file__).resolve().parents[1] / 'buildroot/board/y2/production-overlay/usr/libexec/y2/platform-supervise'


class Keep(unittest.TestCase):
    def keep(self, root, *arguments):
        """Run the script's own `keep` on a folder standing in for the player's root."""
        body = re.search(r'^keep\(\) \{\n.*?^\}\n', SCRIPT.read_text(), re.M | re.S).group(0)
        body = body.replace('/data/', '%s/data/' % root).replace('/run/y2/', '%s/run/' % root)
        subprocess.run(['sh', '-euc', 'name=usb\n' + body + 'keep "$@"', 'keep', *arguments], check=True)

    def test_a_row_for_each_exit_and_the_last_output(self):
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            (root / 'data').mkdir()
            (root / 'run').mkdir()
            (root / 'data/.y2data-schema').write_text('1\n')
            (root / 'run/usb-last.log').write_text('x' * 20000 + 'the reason\n')
            self.keep(root, '139', '1', '12', '340')
            self.keep(root, '1', '2', '3', '350')
            logs = root / 'data/logs/session'
            rows = [json.loads(line) for line in (logs / 'service-usb-exits.jsonl').read_text().splitlines()]
            self.assertEqual([(row['status'], row['attempt'], row['ran_s']) for row in rows], [(139, 1, 12), (1, 2, 3)])
            last = (logs / 'service-usb-last.log').read_text()
            self.assertTrue(last.endswith('the reason\n') and len(last) == 16384)
            (logs / 'service-usb-exits.jsonl').write_text('{}\n' * 11000)
            self.keep(root, '1', '3', '3', '360')
            self.assertEqual(len((logs / 'service-usb-exits.jsonl').read_text().splitlines()), 1)

    def test_nothing_is_written_before_y2data_is_there(self):
        with tempfile.TemporaryDirectory() as directory:
            (Path(directory) / 'data').mkdir()
            self.keep(directory, '1', '1', '1', '1')
            self.assertFalse((Path(directory) / 'data/logs').exists())


if __name__ == '__main__':
    unittest.main()

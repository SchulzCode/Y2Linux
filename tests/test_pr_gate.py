"""The pull request gate (.github/scripts/pr-gate.js): which pull requests may stay open."""
import json
import shutil
import subprocess
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
SCRIPT = ROOT / '.github/scripts/pr-gate.js'


def call(function, *args):
    program = ('const g = require(process.argv[1]);'
               'const args = JSON.parse(process.argv[3]);'
               'console.log(JSON.stringify(g[process.argv[2]](...args)));')
    out = subprocess.run(['node', '-e', program, str(SCRIPT), function, json.dumps(list(args))],
                         check=True, capture_output=True, text=True).stdout
    return json.loads(out)


def decide(**facts):
    base = {'maintainer': False, 'trusted': False, 'prApproved': False, 'approvedIssues': [], 'lines': 100}
    base.update(facts)
    return call('decide', base)


@unittest.skipUnless(shutil.which('node'), 'node is not installed')
class PullRequestGate(unittest.TestCase):
    def test_issue_links_in_the_forms_contributors_write(self):
        self.assertEqual(call('linkedIssues', 'Fixes #12', 'Y2Linux'), ['Y2Linux#12'])
        self.assertEqual(call('linkedIssues', 'Answer a PIN request (Y2Reborn #239)', 'Y2Linux'), ['Y2Reborn#239'])
        self.assertEqual(call('linkedIssues', 'see SchulzCode/Y2Reborn#7 and Y2Linux#8', 'Y2Linux'),
                         ['Y2Reborn#7', 'Y2Linux#8'])
        self.assertEqual(call('linkedIssues', 'https://github.com/SchulzCode/Y2Reborn/issues/226#issuecomment-1',
                              'Y2Linux'), ['Y2Reborn#226'])
        # Other projects' issues and anchors are not this project's.
        self.assertEqual(call('linkedIssues', 'like other/repo#5 or page.html#3', 'Y2Linux'), [])
        self.assertEqual(call('linkedIssues', '', 'Y2Linux'), [])

    def test_recorded_vendored_lock_and_markdown_lines_do_not_count(self):
        files = [
            {'filename': 'platform/src/power.rs', 'additions': 30, 'deletions': 10},
            {'filename': 'tests/platform_goldens/power/case.json', 'additions': 900, 'deletions': 0},
            {'filename': 'platform/vendor/x/lib.rs', 'additions': 5000, 'deletions': 0},
            {'filename': 'platform/Cargo.lock', 'additions': 80, 'deletions': 2},
            {'filename': 'docs/GUIDE.md', 'additions': 600, 'deletions': 0},
            {'filename': 'skins/gallery/skin.json', 'additions': 700, 'deletions': 0},
            {'filename': 'community-skins/ember/skin.json', 'additions': 700, 'deletions': 0},
            {'filename': 'assets/icons/play.svg', 'additions': 90, 'deletions': 0},
        ]
        self.assertEqual(call('countedLines', files), 40)

    def test_a_change_needs_an_approved_issue(self):
        self.assertEqual(decide(), {'pass': False, 'missing': ['issue']})
        self.assertEqual(decide(approvedIssues=['Y2Linux#12']), {'pass': True, 'missing': []})

    def test_a_tiny_change_needs_no_issue(self):
        self.assertTrue(decide(lines=20)['pass'])
        self.assertFalse(decide(lines=21)['pass'])

    def test_a_large_change_is_closed_even_when_approved_or_trusted(self):
        self.assertEqual(decide(approvedIssues=['Y2Linux#12'], lines=401), {'pass': False, 'missing': ['size']})
        self.assertEqual(decide(trusted=True, lines=401), {'pass': False, 'missing': ['size']})
        self.assertEqual(decide(lines=2000), {'pass': False, 'missing': ['issue', 'size']})

    def test_trusted_contributors_need_no_issue(self):
        self.assertTrue(decide(trusted=True)['pass'])

    def test_the_maintainer_and_the_approved_label_pass_everything(self):
        self.assertTrue(decide(maintainer=True, lines=5000)['pass'])
        self.assertTrue(decide(prApproved=True, lines=5000)['pass'])

    def test_the_comment_says_what_is_missing_and_where_the_rules_are(self):
        text = call('comment', ['issue', 'size'], 1815, 'someone')
        self.assertIn('approved', text)
        self.assertIn('1815 lines', text)
        self.assertIn('FEATURE-BASELINE.md', text)
        self.assertIn('CONTRIBUTING.md', text)
        self.assertNotIn('1815 lines', call('comment', ['issue'], 50, 'someone'))

    def test_trusted_list_ignores_comments_and_case(self):
        self.assertEqual(call('trustedLogins', '# who\nSomeOne  # since 2026-12\n\nother\n'), ['someone', 'other'])


if __name__ == '__main__':
    unittest.main()

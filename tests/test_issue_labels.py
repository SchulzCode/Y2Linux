"""The topic label a new issue gets from its title (.github/scripts/issue-labels.js), on real titles of both trackers."""
import json
import shutil
import subprocess
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
SCRIPT = ROOT / '.github/scripts/issue-labels.js'


def node(program, value):
    out = subprocess.run(['node', '-e', program, str(SCRIPT), json.dumps(value)], check=True, capture_output=True,
                         text=True).stdout
    return json.loads(out)


def topics(titles):
    return node('const {topic} = require(process.argv[1]);'
                'console.log(JSON.stringify(JSON.parse(process.argv[2]).map(topic)))', titles)


def given(labels, title):
    """The labels a run adds to a new issue."""
    return node('const {run} = require(process.argv[1]); const issue = JSON.parse(process.argv[2]); let added = [];'
                'const github = {rest: {issues: {addLabels: async (call) => { added = call.labels; }}}};'
                'run({github, context: {repo: {owner: "o", repo: "r"}, payload: {issue}}})'
                '.then(() => console.log(JSON.stringify(added)))',
                {'number': 1, 'title': title, 'labels': [{'name': name} for name in labels]})


@unittest.skipUnless(shutil.which('node'), 'node is not installed')
class IssueLabels(unittest.TestCase):
    def test_a_title_that_names_one_topic(self):
        titles = {
            'The battery drains even when the device is in sleep mode': 'power',
            'Baterry drain on 9.3.71': 'power',
            'Battery charging loop': 'power',
            'Bluetooth rapidly pairing and unpairing': 'sound',
            'Tracks with multiple artists scrobbling incorrectly': 'wifi',
            'HLS Radio Fail to Play': 'wifi',
            'Stuck on \'Preparing Storage\'': 'update',
            'After updating to version Beta 9.3.70, the SD card fails to mount': 'update',
            'Slow Or Laggy: Frame Refresh On Wakeup': 'performance',
            # What it is about counts more than how it runs.
            'Slow Or Laggy: Screen Flicker When Charging (Powered Off)': 'power',
        }
        self.assertEqual(dict(zip(titles, topics(list(titles)))), titles)

    def test_no_label_when_the_title_is_about_something_else_or_two_things(self):
        titles = ['Bluetooth nor wifi works', 'German Language', 'Feature request: Optional battery percentage display',
                  'Vocals Eq in quick menu, for audiobooks', 'Hold center button down on Install Id to make id full screen big',
                  'Rebooting with Wi-Fi off displays the default skin, while my SD-card skin remains marked selected',
                  'App: TuneGrab Player', '']
        self.assertEqual(topics(titles), [None] * len(titles))

    def test_a_topic_someone_chose_stays_alone(self):
        self.assertEqual(given(['bug'], 'Battery charging loop'), ['power'])
        self.assertEqual(given(['wifi'], 'Bluetooth rapidly pairing'), [])
        self.assertEqual(given(['app'], 'App: Battery charging log'), [])


if __name__ == '__main__':
    unittest.main()

"""The duplicate hint for new issues (.github/scripts/similar-issues.js): which earlier issues it shows."""
import json
import shutil
import subprocess
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
SCRIPT = ROOT / '.github/scripts/similar-issues.js'
ANSWERS = ROOT / '.github/scripts/known-answers.js'

# Real titles from the two trackers.
EARLIER = [
    'mini request (it\'s really a small detail, not something truly important)',
    'Battery request',
    'Bluetooth headphone battery bar',
    'Ability to show battery charging status in top status bar on battery icon?',
    'Option for pressing center wheel button wake the device?',
    'Unable to connect to certain WiFi with security newer types (WPA3)',
    'Ability to reorder/customize the Now Playing screen\'s menu?',
    'Scroll wheel audio click - feature request',
    'Feature Request: Video Playback',
    'Feature request - increase font size?',
    'Option to re-order home menu',
]


def similar(title):
    program = ('const h = require(process.argv[1]);'
               'const earlier = JSON.parse(process.argv[3]).map((t, i) => ({title: t, state: i % 2 ? "open" : "closed",'
               ' html_url: "https://example.invalid/" + i}));'
               'const found = h.similar(process.argv[2], earlier);'
               'console.log(JSON.stringify({titles: found.map((i) => i.title), comment: found.length ? h.comment(found) : ""}));')
    out = subprocess.run(['node', '-e', program, str(SCRIPT), title, json.dumps(EARLIER)],
                         check=True, capture_output=True, text=True).stdout
    return json.loads(out)


def node(program, *arguments):
    out = subprocess.run(['node', '-e', program, *arguments], check=True, capture_output=True, text=True).stdout
    return json.loads(out)


def answered(title, body=''):
    """The id of the known answer an issue gets, or None."""
    return node('const k = require(process.argv[1]).answer(process.argv[2], process.argv[3]);'
                'console.log(JSON.stringify(k && k.id));', str(ANSWERS), title, body)


def posted(title, body='', fail=False):
    """The comments the workflow writes for a new issue, with EARLIER as what the search finds (or a search that fails)."""
    return node('const h = require(process.argv[1]); const out = [];'
                'const items = JSON.parse(process.argv[4]).map((t, i) => ({title: t, state: "closed", html_url: "u" + i}));'
                'const search = async () => { if (process.argv[5]) throw new Error("search"); return {data: {items}}; };'
                'const github = {rest: {search: {issuesAndPullRequests: search},'
                ' issues: {createComment: async (c) => out.push(c.body)}}};'
                'const issue = {title: process.argv[2], body: process.argv[3], html_url: "new", number: 1};'
                'h.run({github, context: {payload: {issue}, repo: {owner: "o", repo: "r"}}})'
                '.then(() => console.log(JSON.stringify(out)));',
                str(SCRIPT), title, body, json.dumps(EARLIER), 'fail' if fail else '')


@unittest.skipUnless(shutil.which('node'), 'node is not installed')
class SimilarIssues(unittest.TestCase):
    def test_a_request_asked_before_is_pointed_at_the_earlier_one(self):
        # Pairs that were closed as duplicates by hand (Y2Linux #77 and #79).
        found = similar('Possible to give font/display size customization regardless of skin?')
        self.assertEqual(found['titles'], ['Feature request - increase font size?'])
        self.assertIn('NOT-PLANNED.md', found['comment'])
        self.assertIn('automatic hint', found['comment'])
        self.assertEqual(similar('Option to put link to EQ screen on home page? And re-ordering of home menu items?')['titles'],
                         ['Option to re-order home menu'])
        self.assertEqual(similar('Wake the device with the center wheel button')['titles'],
                         ['Option for pressing center wheel button wake the device?'])
        self.assertEqual(similar('Can\'t connect to WPA3 wifi')['titles'],
                         ['Unable to connect to certain WiFi with security newer types (WPA3)'])
        self.assertEqual(similar('Video playback please')['titles'], ['Feature Request: Video Playback'])

    def test_one_shared_word_or_an_unrelated_title_gets_no_comment(self):
        self.assertEqual(similar('Battery drains heavily on standby')['titles'], [])
        self.assertEqual(similar('Wi-Fi network on channel 13 not visible until router changed to channel 6')['titles'], [])
        self.assertEqual(similar('Dynamic playlists')['titles'], [])
        self.assertEqual(similar('Help')['titles'], [])
        # The same part of the player is not the same request: no hint (a title cannot tell that Y2Linux #109
        # repeats Y2Reborn #72, "mini request"; the list of declined ideas and the tick box are for that).
        self.assertEqual(similar('Possible to have device show current battery percentage/level when it is charging and powered off?')['titles'], [])

    def test_at_most_three_are_shown_best_first(self):
        found = similar('Bluetooth headphone battery bar and battery charging status bar icon')['titles']
        self.assertLessEqual(len(found), 3)
        # Both are wholly inside the new title; the one that shares more words comes first.
        self.assertEqual(found[:2], ['Ability to show battery charging status in top status bar on battery icon?',
                                     'Bluetooth headphone battery bar'])

    def test_common_questions_get_their_answer(self):
        # Real titles of both trackers.
        for title in ('How to easily add music on a Mac?', 'Internal storage not recognized on mac',
                      'Possible to mount storage directly instead of using mtp?',
                      'Internal Storage/Disk On MacBook M2 Problems', 'USB Storage continues to mount as MTP'):
            self.assertEqual(answered(title), 'computer', title)
        self.assertEqual(answered('Copy music from my computer', "It doesn't show in Finder"), 'computer')
        for title in ('App home screen confusion',
                      'Option to show "Apps" as a main menu item (like in earlier 1.0 Beta 9 builds)'):
            self.assertEqual(answered(title), 'apps', title)
        for title in ('How do I make an app?', 'SDK: a function for the clock',
                      'Let apps show selected local MP4s in Y2Reborn’s Videos library without a second copy'):
            self.assertEqual(answered(title), 'making-apps', title)
        for title in ('How do I exit the Game Boy emulator?', 'Cartridge: change the controls', 'Emulator: no volume buttons'):
            self.assertEqual(answered(title), 'cartridge', title)
        for title in ('German Language', 'Idea: a Language setting, starting with Czech'):
            self.assertEqual(answered(title), 'language', title)

    def test_other_problems_get_no_canned_answer(self):
        for title in ('Home-role app disappears from Home/Apps after first use',
                      'Apps copied to Internal Storage via Wi-Fi Share or USB MTP are outside the app search path',
                      'SD card named on a Mac shows "Has errors", and its music leaves the library',
                      'Request: Full flashable build for Community Firmware Archive and macOS support.',
                      'Sleeping mid-USB file transfer breaks connection', 'Micro sd card not reading',
                      'Battery % stays high when the cable is in but nothing charges', 'Battery charging loop', 'Get super hot',
                      'Idea: battery history with drain per mode and time left', 'Playback could not start',
                      'Findings from the stock firmware: Y2 hardware Y2Linux doesn\'t use yet', 'Radio won\'t start playing',
                      'After installing Y2Reborn, battery is too low to power on', 'An app won\'t install', 'Emulator for GBA games', 'Cartridge crashes when I press start', 'Screen flashing in Cover Flow'):
            self.assertIsNone(answered(title), title)
        # The form's own words are not the author's, and a Mac as the computer used says nothing about the subject.
        self.assertIsNone(answered('USB port is broken', '### Computer\n\nMacBook, macOS 26'))
        self.assertIsNone(answered('USB port is loose', '### Finder\n\n_No response_'))

    def test_a_player_that_does_not_start_an_install_and_drain_get_help(self):
        for title in ('Couldn\'t start at "Preparing storage" after first install (Updater CE, from stock 3.2.8)', 'reborn Couldn’t Start on y2 stock software 3.2.4',
                      '"Reborn Couldn\'t Start" innioasis Y2 3.2.0 (Stock fresh flash)   - Y2', "Stuck on 'Preparing Storage'",
                      'Device is bricked after flashing', 'My Y2 won\'t turn on after the update'):
            self.assertEqual(answered(title), 'no-start', title)
        for title in ('Battery drains heavily on standby', 'Battery dying fast sometimes even when device has sat powered off',
                      'The battery drains even when the device is in sleep mode', 'Battery drains super quickly', 'Baterry drain on 9.3.71 and LDAC bug'):
            self.assertEqual(answered(title), 'battery', title)
        for title in ('Flashing fails at 75 %', 'How do I install this?', 'system.img file will not be processed?', 'How to go back to stock'):
            self.assertEqual(answered(title), 'install', title)

    def test_the_form_says_what_a_title_does_not(self):
        form = '### What were you doing?\r\n\r\n{}\r\n\r\n### Does the player start now?\r\n\r\n{}\r\n'
        self.assertEqual(answered('Help please', form.format('First install', 'No, only a logo or a black screen')), 'no-start')
        self.assertEqual(answered('Help please', form.format('First install', 'Yes, normally')), 'install')
        self.assertIsNone(answered('Help please', form.format('Update on the player (Software Update)', 'Yes, normally')))
        self.assertEqual(answered('Help', '### What is wrong?\n\nThe battery drains too fast, It gets hot\n'), 'battery')
        self.assertIsNone(answered('Help', '### What is wrong?\n\nIt gets hot\n'))
        # The questions these rules read are in the forms under these names.
        forms = ROOT / '.github/ISSUE_TEMPLATE'
        for name, words in (('6-update.yml', ('What were you doing?', 'Does the player start now?', 'First install', 'Adding the Wi-Fi',
                                              'Going back to stock', '- No, ')), ('3-power.yml', ('What is wrong?', 'The battery drains too fast'))):
            for word in words:
                self.assertIn(word, (forms / name).read_text())

    def test_reports_that_help_are_not_asked_to_close(self):
        for title in ('Battery drains super quickly', 'Device is bricked after flashing', 'Flashing fails at 75 %'):
            [body] = posted(title)
            self.assertNotIn('please close', body)
            self.assertIn('A person reads every report', body)
            self.assertIn('completely custom system', body)

    def test_one_comment_with_the_answer_and_what_is_similar(self):
        [body] = posted('How to easily add music on a Mac?')
        self.assertIn('Use SD card as a USB drive', body)
        self.assertIn('automatic answer', body)
        self.assertNotIn('look similar', body)
        [body] = posted('Option for the apps on the home menu')
        self.assertIn('App Drawer', body)
        self.assertIn('Option to re-order home menu', body)
        self.assertEqual(posted('Dynamic playlists'), [])
        # An answer needs no search: it is given when the search fails, and for a title of one word.
        self.assertEqual(len(posted('How to easily add music on a Mac?', fail=True)), 1)
        self.assertEqual(len(posted('Translation')), 1)

    def test_the_pages_the_answers_link_to_exist(self):
        text = ANSWERS.read_text()
        for page in ('STORAGE.md', 'WIFI-SHARE.md', 'APPS.md', 'CARTRIDGE.md', 'developer/APP-STANDARD.md', 'developer/APP-GUIDE.md',
                     'developer/SYNC-APPS.md', 'BATTERY.md', 'INSTALL.md', 'ERROR-REPORTS.md', 'RECOVERY-AND-UPDATES.md'):
            self.assertIn(page, text)
            self.assertTrue((ROOT / 'docs' / page).is_file())

    def test_the_workflow_only_comments(self):
        workflow = (ROOT / '.github/workflows/similar-issues.yml').read_text()
        self.assertIn('types: [opened]', workflow)
        self.assertIn('issues: write', workflow)
        self.assertNotIn('pull_request_target', workflow)
        script = SCRIPT.read_text()
        self.assertIn('issues.createComment', script)
        for call in ('issues.update', 'issues.addLabels', 'issues.lock'):
            self.assertNotIn(call, script)


if __name__ == '__main__':
    unittest.main()

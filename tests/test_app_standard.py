"""The hints of `y2app check` and the store from "What makes a good app" (sdk/app_standard.py)."""
import json
import sys
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / 'sdk'))
import app_standard  # noqa: E402


def hints(code='', permissions=(), more=None, **manifest):
    files = {'main.c': code.encode(), **{name: text.encode() for name, text in (more or {}).items()}}
    return ' '.join(app_standard.hints({'id': 'tool', 'name': 'Tool', 'permissions': list(permissions), **manifest}, files))


class AppStandard(unittest.TestCase):
    def test_small_examples_of_the_sdk_need_no_hint(self):
        for name in ('hello', 'metronome', 'reader', 'music-sync'):
            folder = ROOT / 'sdk' / name
            files = {path.name: path.read_bytes() for path in folder.iterdir() if path.is_file()}
            self.assertEqual(app_standard.hints(json.loads(files['manifest.json']), files), [], name)

    def test_an_address_of_the_maker_is_named_but_no_example_or_comment(self):
        self.assertIn('api.ann.dev', hints('const char *server = "https://api.ann.dev/y2";'))
        self.assertEqual(hints('/* https://ann.dev */ // http://ann.dev\nconst char *a = "https://music.example.org", *b = "http://192.168.1.20";'), '')

    def test_an_app_for_one_service_is_asked_about_others(self):
        self.assertIn('"audiobookshelf"', hints(id='audiobookshelf-sync'))
        self.assertEqual(hints(id='complex-numbers', name='Complex Numbers'), '')
        reads = 'void a(void) { y2_json_text(j, "media.title"); y2_json_text(j, "media.author"); }'
        self.assertIn('2 files read JSON', hints(reads, more={'pages.c': reads}))
        self.assertNotIn('JSON', hints(reads, more={'pages.c': 'int x;'}))

    def test_streaming_services_are_named_as_whole_words(self):
        self.assertIn('youtube', hints('const char *a = "YouTube";'))
        self.assertEqual(hints('int notspotifying;'), '')

    def test_permissions_and_what_they_are_for(self):
        self.assertIn('"files" is asked for', hints('int a;', ['files']))
        self.assertEqual(hints('void a(void) { y2_open_file(p, "sd/a"); }', ['files']), '')
        said = hints('void a(void) { y2_music_load(p); y2_music_remove(p, x); }', ['music'])
        self.assertIn('y2_confirm', said)
        self.assertIn('y2_choose_storage', said)

    def test_https_alone_and_going_past_the_sdk(self):
        self.assertIn('only http', hints('int a = strncmp(u, "https://", 8); y2_request(p);', ['network']))
        self.assertNotIn('only http', hints('strncmp(u, "https://", 8); strncmp(u, "http://", 7); y2_request(p);', ['network']))
        self.assertIn('y2_request', hints('void *a = dlopen("libcurl.so.4", 1);'))
        self.assertIn('y2_wait', hints('void a(void) { sleep(1); }'))

    def test_sound_that_stutters_gets_rough_or_is_never_heard(self):
        for call in ('if (y2_sound_write(snd, buf, 1024) < 0) stop();', 'y2_sound_write(snd, make(1), 1024);'):
            self.assertIn('stutter', hints('void a(void) { ' + call + ' }'), call)
            self.assertEqual(hints('void a(void) { int n = 2646 - y2_sound_waiting(snd); ' + call + ' }'), '')
        self.assertEqual(hints('void a(void) { int took = y2_sound_write(snd, buf, 512); at += took; }'), '')
        took = ' int took = y2_sound_write(snd, buf, 512); }'
        self.assertIn('rougher', hints('void a(void) { float time_s = (float)t / SAMPLE_RATE;' + took))
        self.assertEqual(hints('void a(void) { double time_s = (double)t / SAMPLE_RATE; float half = (float)w / 2;' + took), '')
        self.assertIn('y2_play_on', hints('void a(void) { y2_play(snd, s, 9, false, 9, 9); }'))
        self.assertEqual(hints('void a(void) { y2_play(snd, s, 9, false, 9, 9); y2_play_on(snd); }'), '')

    def test_long_functions_and_files_of_the_maker_alone(self):
        long = 'static int walk(int a) {\n' + '    a++;\n' * 130 + '}\n'
        self.assertIn('walk in main.c:1 (132 lines)', hints(long))
        self.assertEqual(hints(more={'vendor/big.c': long + 'int x;\n' * 900}), '')
        self.assertIn('Long files: main.c', hints('int x;\n' * 900))
        self.assertEqual(hints(more={'table.h': 'int x;\n' * 900}), '')

    def test_odd_source_ends_quickly_and_breaks_nothing(self):
        for text in ('{' * 50_000, 'a ' * 50_000, '"' * 9_999, '/*' * 20_000, 'a(' * 30_000, '{y2_sound_write(' * 5_000, 'int f(' + 'a,' * 30_000):
            app_standard.hints({}, {'a.c': text.encode() + b'\xff'})


if __name__ == '__main__':
    unittest.main()

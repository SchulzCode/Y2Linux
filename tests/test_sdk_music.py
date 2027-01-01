"""Adding music from an app: the SDK's part (sdk/c/y2music.c, y2json.c) and the example with its server (sdk/music-sync)."""
import argparse
import hashlib
import http.server
import importlib.machinery
import importlib.util
import json
import os
import shutil
import socket
import struct
import subprocess
import tempfile
import threading
import unittest
from pathlib import Path

SDK = Path(__file__).resolve().parents[1] / 'sdk'


def module(name, path):
    loader = importlib.machinery.SourceFileLoader(name, str(path))
    found = importlib.util.module_from_spec(importlib.util.spec_from_loader(name, loader))
    loader.exec_module(found)
    return found


y2app = module('y2app_music', SDK / 'y2app')
example = module('music_sync_server', SDK / 'music-sync/server.py')
CHECKED = ['-g', '-O1', '-fsanitize=address,undefined', '-fno-sanitize-recover=undefined']
HEAD = '#include "y2program.h"\n#include "y2json.h"\n#include <errno.h>\n#include <stdio.h>\n#include <stdlib.h>\n#include <string.h>\n'

JSON = HEAD + r"""
int main(void) {
    char *text = y2_read(0, NULL);
    y2_json *all = y2_json_read(text);
    printf("%d", all != NULL);
    for (const y2_json *one = y2_json_first(all); one; one = y2_json_next(one)) printf(" %s=%s", y2_json_name(one), y2_json_text(one, ""));
    printf("|%s|%lld|%s\n", y2_json_text(all, "a.b"), (long long)y2_json_number(all, "n"), y2_json_text(all, "a.b.c"));
    y2_json_free(all);
    free(text);
}
"""
NAMES = HEAD + r"""
int main(int count, char **names) {
    for (int i = 1; i < count; i++) { char *n = y2_music_name(names[i]); puts(n); free(n); }
}
"""
ADD = HEAD + r"""
static void list(y2_program *p, const char *storage) {
    y2_music_file *files;
    int count = y2_music_list(p, storage, &files);
    printf("%s %d", storage, count);
    for (int i = 0; i < count; i++) printf(" %s=%lld", files[i].path, (long long)files[i].size);
    puts(count < 0 ? strerror(errno) : "");
    free(files);
}
static int add(y2_program *p, const char *path, int size, int told) {
    char *data = calloc(1, (size_t)size + 1);
    y2_music *m = y2_music_add(p, path, told);
    int bad = !m || y2_music_write(m, data, (size_t)size);
    free(data);
    if (bad) { int error = errno; y2_music_drop(m); return error; }
    return y2_music_keep(m) ? errno : 0;
}
int main(void) {
    y2_program *p = y2_open();
    y2_storage s[2];
    int count = y2_music_storages(p, s);
    for (int i = 0; i < count; i++) printf("%s %d %s; ", s[i].id, s[i].free > 0 && s[i].total >= s[i].free, s[i].problem ? s[i].problem : "good");
    puts("");
    printf("%d %d\n", add(p, "sd/A/B/1 \"x\".mp3", 1, -1) == EINVAL, add(p, "sd/A/B/1.exe", 1, -1) == EINVAL);
    printf("%d %d\n", add(p, "sd/A/B/1.mp3", 200000, 200000), add(p, "internal/2.FLAC", 5, -1));
    printf("%d %d\n", add(p, "sd/A/3.mp3", 5, 6) != 0, add(p, "sd/A/3.mp3", 0, -1) != 0);
    y2_music_drop(y2_music_add(p, "sd/A/4.mp3", 10));
    list(p, "sd"); list(p, "internal"); list(p, "usb");
    printf("%d ", y2_music_remove(p, "sd/A/B/1.mp3"));
    printf("%d\n", y2_music_remove(p, "sd/A/B/1.mp3") && errno == ENOENT);
    list(p, "sd");
    printf("%d\n", add(p, "sd/large.wav", 4 << 20, -1) == ENOSPC);
    y2_close(p);
}
"""
# The same with videos: other functions, another folder and other kinds.
VIDEOS = {'y2_music_add': 'y2_video_add', 'y2_music_list': 'y2_video_list', 'y2_music_remove': 'y2_video_remove', '.mp3': '.mp4', '.FLAC': '.MKV',
          '.wav': '.avi', 'App Music': 'App Videos', 'music network': 'video'}


def for_videos(text):
    for music, video in VIDEOS.items():
        text = text.replace(music, video)
    return text


LOAD = HEAD + r"""
static int calls;
static bool go_on(void *with, int64_t have, int64_t all) { (void)have; (void)all; calls++; return !*(bool *)with; }
int main(int count, char **urls) {
    y2_program *p = y2_open();
    for (int i = 1; i < count; i++) {
        bool stop = strstr(urls[i], "/slow");
        errno = 0;
        int status = y2_music_load(p, urls[i], NULL, "sd/a.mp3", go_on, &stop);
        printf("%d %s\n", status, status < 0 ? strerror(errno) : "-");
    }
    y2_music_file *files;
    printf("%d %d\n", y2_music_list(p, "sd", &files), calls > 0);
    free(files);
    y2_close(p);
}
"""


class Web(http.server.BaseHTTPRequestHandler):
    def do_GET(self):
        kind = 'application/json' if self.path == '/words' else 'audio/mpeg'
        size = 9 << 20                       # more than y2_fetch() takes
        self.send_response(404 if self.path == '/gone' else 200)
        self.send_header('Content-Type', kind)
        if self.path != '/open':
            self.send_header('Content-Length', str(size))
        self.end_headers()
        try:
            for _ in range(9 if self.path != '/short' else 4):
                self.wfile.write(bytes(1 << 20))
                if self.path == '/slow':
                    threading.Event().wait(0.3)
        except ConnectionError:
            pass
        self.close_connection = True

    def log_message(self, *_):
        pass


def serving(test, server):
    threading.Thread(target=server.serve_forever, daemon=True).start()
    test.addCleanup(server.server_close)
    test.addCleanup(server.shutdown)
    return f'127.0.0.1:{server.server_port}'


@unittest.skipUnless(shutil.which('gcc'), 'needs gcc')
class MusicTest(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        held = tempfile.TemporaryDirectory()
        cls.addClassCleanup(held.cleanup)
        cls.objects = Path(held.name)
        jobs = [subprocess.Popen(['gcc', '-std=gnu11', '-Wall', '-Wextra', '-Werror', *CHECKED, '-c', str(SDK / 'c' / name),
                                  '-o', str(cls.objects / f'{name}.o')]) for name in ('y2sim.c', 'y2player.c', *y2app.LIBRARY)]
        if any([job.wait() for job in jobs]):
            raise AssertionError('the library does not compile')

    def setUp(self):
        held = tempfile.TemporaryDirectory()
        self.addCleanup(held.cleanup)
        self.work = Path(held.name)
        for name in ('internal', 'sd'):
            (self.work / 'files' / name).mkdir(parents=True)

    def lines(self, source, *arguments, backend='y2sim.c', given=None, **environment):
        (self.work / 'app.c').write_text(source)
        subprocess.run(['gcc', '-std=gnu11', '-Wall', *CHECKED, f'-I{SDK}/c', str(self.work / 'app.c'),
                        *(str(self.objects / f'{name}.o') for name in (backend, *y2app.LIBRARY)), '-lm', '-o', str(self.work / 'app')], check=True)
        settings = {'Y2_SIM_SCRIPT': 'end', 'ASAN_OPTIONS': 'detect_leaks=0', 'Y2_SIM_FILES': str(self.work / 'files'),
                    'Y2_PROGRAM_ID': 'tool', 'Y2_SIM_PERMISSIONS': 'music network', 'LC_ALL': 'C', 'no_proxy': '*'}
        done = subprocess.run([self.work / 'app', *arguments], cwd=self.work, capture_output=True, input=given, timeout=50,
                              env={**os.environ, **settings, **environment})
        self.assertEqual(done.returncode, 0, done.stderr.decode())
        return done.stdout.decode().splitlines()

    def test_json(self):
        said = self.lines(JSON, given=r'{"a": {"b": "x\"\u00fc\ud83d\ude00\n"}, "n": -12, "t": true, "z":null}'.encode())
        self.assertEqual('\n'.join(said), '1 a= n=-12 t=true z=|x"ü😀\n|-12|')
        self.assertEqual(self.lines(JSON, given=b'[1,"b",2.5]'), ['1 =1 =b =2.5||0|'])
        self.assertEqual(self.lines(JSON, given=b'7'), ['1||0|'])
        for damaged in (b'', b'{', b'{"a"}', b'[1,]', b'"a', b'{"a":1} x', b'"\\u12"', b'nonsense', b'[' * 5000, b'<html>'):
            self.assertEqual(self.lines(JSON, given=damaged), ['0||0|'], damaged)

    def test_names_fit_every_storage(self):
        said = self.lines(NAMES, 'AC/DC: "Live"?', '...And Justice', ' a. ', '', '?', 'ü' * 80, 'a\nb')
        self.assertEqual(said, ['AC-DC- -Live--', 'And Justice', 'a', '_', '-', 'ü' * 50, 'a b'])

    def test_the_simulator_keeps_the_players_rules(self):
        said = self.lines(ADD, Y2_SIM_CARD='full')
        self.assertEqual(said, ['internal 1 good; sd 1 good; ', '1 1', '0 0', '1 1', 'sd 1 sd/A/B/1.mp3=200000',
                                'internal 1 internal/2.FLAC=5', 'usb -1No such device', '0 1', 'sd 0', '1'])
        self.assertTrue((self.work / 'files/internal/App Music/tool/2.FLAC').is_file())
        self.assertEqual(self.lines(ADD, Y2_SIM_CARD='missing')[0], 'internal 1 good; ')
        self.assertIn('sd 1 SD card errors', self.lines(ADD, Y2_SIM_CARD='damaged')[0])
        videos = self.lines(for_videos(ADD), Y2_SIM_CARD='full', Y2_SIM_PERMISSIONS='video')
        self.assertEqual(videos, [for_videos(line) for line in said])
        self.assertTrue((self.work / 'files/internal/App Videos/tool/2.MKV').is_file())
        refused = self.lines(for_videos(ADD))
        self.assertIn('sd -1Permission denied', refused)

    def test_the_battery(self):
        source = HEAD + """int main(void) { y2_program *p = y2_open(); bool on; int full = y2_battery(p, &on); printf("%d %d\\n", full, on); y2_close(p); }"""
        self.assertEqual([self.lines(source, Y2_SIM_BATTERY=said) for said in ('7', '55+')], [['7 0'], ['55 1']])

    def test_loading_leaves_a_whole_file_or_none(self):
        web = 'http://' + serving(self, http.server.ThreadingHTTPServer(('127.0.0.1', 0), Web))
        for path, answer in (('/gone', '404 -'), ('/words', '-1 Bad message'), ('/short', '-1 Input/output error'),
                             ('/slow', '-1 Operation canceled')):
            self.assertEqual(self.lines(LOAD, web + path)[:2], [answer, '0 1'], path)
        for path in ('/whole', '/open'):
            self.assertEqual(self.lines(LOAD, web + path), ['200 -', '1 1'])
            self.assertEqual((self.work / 'files/sd/App Music/tool/a.mp3').stat().st_size, 9 << 20)

    def test_the_player_is_asked_in_its_own_words(self):
        for kind, fit in (('music', str), ('video', for_videos)):
            with self.subTest(kind):
                self.setUp()
                self.ask_the_player(kind, fit)

    def ask_the_player(self, kind, fit):
        """As y2-platform's session answers (its own tests: session/daemon_tests.rs)."""
        listener = socket.socket(socket.AF_UNIX)
        self.addCleanup(listener.close)
        listener.bind(str(self.work / 's'))
        listener.listen()
        heard, there = [], {}

        def receive(ours, asked):
            data = b''
            with ours, ours.makefile('rb') as came:
                while length := struct.unpack('<I', came.read(4) or b'\0\0\0\0')[0]:
                    data += came.read(length)
                    if len(data) > 1 << 20:
                        ours.sendall(b'{"ok":false,"reason":"no_space"}\n')
                        ours.shutdown(socket.SHUT_RDWR)
                        return
                if not data or asked.get('size', len(data)) != len(data):
                    try:
                        ours.sendall(b'{"ok":false,"reason":"not_whole"}\n')
                    except ConnectionError:
                        pass                # dropped by the app
                    return
                there[asked['path']] = len(data)
                ours.sendall(b'{"ok":true}\n')

        def answer(talk):
            asked = json.loads(talk.recv(4096))
            heard.append(asked)
            op, path = asked['op'], asked['path']
            no = {f'{kind}_add': 'bad_name' if '"' in path else f'not_{kind}' if path.endswith('.exe') else None,
                  f'{kind}_list': None if path in ('sd', 'internal') else 'no_such_storage',
                  f'{kind}_remove': None if path in there else 'no_such_file'}.get(op)
            if len(heard) == 2:
                no = 'busy'                  # once; asked again
            if no:
                return talk.sendall(json.dumps({'ok': False, 'reason': no}).encode() + b'\n')
            if op == 'music_storages':
                return talk.sendall(b'{"ok":true,"storages":[{"name":"internal","free":5,"total":9},'
                                    b'{"name":"sd","free":5,"total":9,"problem":"card_has_errors"}]}\n')
            if op == f'{kind}_remove':
                del there[path]
                return talk.sendall(b'{"ok":true}\n')
            ours, theirs = socket.socketpair()
            with theirs:
                socket.send_fds(talk, [b'{"ok":true}\n'], [theirs.fileno()])
            if op == f'{kind}_add':
                return threading.Thread(target=receive, args=(ours, asked), daemon=True).start()
            with ours:
                for name, size in there.items():
                    if name.startswith(path):
                        ours.sendall(json.dumps({'file': name, 'size': size}).encode() + b'\n')
                ours.sendall(b'{"ok":true}\n')

        def session():
            while True:
                try:
                    talk, _ = listener.accept()
                except OSError:
                    return
                with talk:
                    answer(talk)
        threading.Thread(target=session, daemon=True).start()
        # y2_open() needs the player's screen; none of these does.
        source = fit(ADD).replace('y2_open()', 'NULL').replace('    y2_close(p);\n', '')
        said = self.lines(source, backend='y2player.c', Y2_SESSION_SOCKET=str(self.work / 's'))
        self.assertEqual(said, [fit(line) for line in ['internal 1 good; sd 1 SD card errors. Open Settings > Music & Storage > Storage to repair the card.; ', '1 1', '0 0',
                                '1 1', 'sd 1 sd/A/B/1.mp3=200000', 'internal 1 internal/2.FLAC=5', 'usb -1No such device', '0 1',
                                'sd 0', '1']])
        self.assertIn({'op': f'{kind}_add', 'path': fit('sd/A/B/1.mp3'), 'size': 200000}, heard)
        self.assertIn({'op': f'{kind}_add', 'path': fit('internal/2.FLAC')}, heard)


@unittest.skipUnless(shutil.which('gcc'), 'needs gcc')
class SyncTest(unittest.TestCase):
    """The example with its own server, as an owner uses both."""

    @classmethod
    def setUpClass(cls):
        held = tempfile.TemporaryDirectory()
        cls.addClassCleanup(held.cleanup)
        cls.app = Path(held.name) / 'music-sync'
        shutil.copytree(SDK / 'music-sync', cls.app, ignore=shutil.ignore_patterns('build', '__pycache__', 'music-sync'))
        # Built once, with the simulator's own checks; the same program for every test.
        built, compiled = Path(held.name) / 'built', y2app.compile_app

        def compile_once(app, compiler, backend, flags, target, last):
            if not built.exists():
                compiled(app, compiler, backend, flags, built, last)
            shutil.copy(built, target)
        y2app.compile_app = compile_once
        cls.addClassCleanup(setattr, y2app, 'compile_app', compiled)

    def setUp(self):
        held = tempfile.TemporaryDirectory()
        self.addCleanup(held.cleanup)
        self.music, self.files = Path(held.name) / 'music', Path(held.name) / 'files'
        shutil.rmtree(self.app / 'build', ignore_errors=True)
        self.data = self.app / 'build/sim/data'
        self.data.mkdir(parents=True)
        for name in ('internal', 'sd'):
            (self.files / name).mkdir(parents=True)
        for number, name in enumerate(('Ann/First/01 One.flac', 'Ann/First/02 Two.mp3', 'Bob/Zwölf/1-03 Drei.ogg', 'Bob/Zwölf/Extra.wav')):
            path = self.music / name
            path.parent.mkdir(parents=True, exist_ok=True)
            path.write_bytes(bytes([number + 1]) * (300_000 + number))
        (self.music / 'Ann/First/cover.jpg').write_bytes(b'\xff\xd8 a cover')
        (self.music / 'Road.m3u8').write_text('Ann/First/01 One.flac\nBob/Zwölf/1-03 Drei.ogg\n', encoding='utf-8')
        (self.music / 'starred.m3u8').write_text('Ann/First/02 Two.mp3\n')

    def serve(self, **bad_day):
        given = example.options().parse_args([str(self.music), '--password', 'secret', '--port', '0', '--address', '127.0.0.1', '--quiet'])
        for name, value in bad_day.items():
            setattr(given, name, value)
        return 'http://' + serving(self, example.serve(given))

    def logged_in(self, address, chosen=('*starred*', 'Road'), storage='sd'):
        token = hashlib.md5(b'secretsalt').hexdigest()
        (self.data / 'server').write_text(f'{address}\nu=me&t={token}&s=salt\nme')
        ids = [example.an_id((self.music / f'{name}.m3u8').resolve()) if name[0] != '*' else name for name in chosen]
        (self.data / 'chosen').write_text('\n' + ''.join(f'{one}\n' for one in ids))
        (self.data / 'settings').write_text(f'{storage} 0')

    def run_app(self, script, **more):
        shots = self.app / 'build/shots'
        shutil.rmtree(shots, ignore_errors=True)
        y2app.simulate(self.app, script, shots, self.files, **more)
        return {path.stem: path.read_bytes() for path in shots.glob('*.png')}

    def there(self, storage='sd'):
        own = self.files / storage / 'App Music/music-sync'
        return {path.relative_to(own).as_posix(): path.read_bytes() for path in own.rglob('*') if path.is_file()}

    WHOLE = {'Ann/First/01 One.flac', 'Ann/First/02 Two.mp3', 'Ann/First/cover.jpg', 'Bob/Zwölf/03 Drei.ogg',
             'Playlists/Road.m3u8', 'Playlists/Starred Songs.m3u8'}

    def test_a_sync_brings_what_is_chosen_and_then_only_what_changed(self):
        self.logged_in(self.serve())
        self.run_app('select; wait 2500; end')
        there = self.there()
        self.assertEqual(set(there), self.WHOLE)
        self.assertEqual(there['Bob/Zwölf/03 Drei.ogg'], (self.music / 'Bob/Zwölf/1-03 Drei.ogg').read_bytes())
        self.assertEqual(there['Playlists/Road.m3u8'].decode(), '../Ann/First/01 One.flac\n../Bob/Zwölf/03 Drei.ogg\n')
        own = self.files / 'sd/App Music/music-sync'
        before = {path: path.stat().st_mtime_ns for path in own.rglob('*') if path.is_file()}
        # One song is another one now, and one left the playlist.
        (self.music / 'Ann/First/01 One.flac').write_bytes(b'new' * 99)
        (self.music / 'Road.m3u8').write_text('Ann/First/01 One.flac\n')
        self.run_app('select; wait 1500; end')                      # asked, not answered: nothing was changed
        self.assertEqual({path: path.stat().st_mtime_ns for path in own.rglob('*') if path.is_file()}, before)
        self.run_app('select; wait 1500; wheel 1; select; wait 2000; end')
        self.assertEqual(set(self.there()), self.WHOLE - {'Bob/Zwölf/03 Drei.ogg'})
        self.assertFalse((own / 'Bob').exists())
        self.assertEqual(self.there()['Ann/First/01 One.flac'], b'new' * 99)
        two = own / 'Ann/First/02 Two.mp3'
        self.assertEqual(two.stat().st_mtime_ns, before[two])

    def test_a_lost_index_loads_no_song_again(self):
        self.logged_in(self.serve())
        self.run_app('select; wait 2500; end')
        two = self.files / 'sd/App Music/music-sync/Ann/First/02 Two.mp3'
        before = two.stat().st_mtime_ns
        (self.data / 'index').unlink()
        self.run_app('select; wait 2500; end')
        self.assertEqual(two.stat().st_mtime_ns, before)

    def test_bad_days(self):
        self.logged_in(self.serve(break_after=100))                 # every second one ends early: tried again
        self.run_app('select; wait 9000; end')
        self.assertEqual(set(self.there()), self.WHOLE)
        for path in (self.files / 'sd/App Music/music-sync').rglob('*.flac'):
            self.assertEqual(path.stat().st_size, 300_000)

    def test_an_error_of_the_server_is_no_end_and_no_file(self):
        self.logged_in(self.serve(error=1))
        self.run_app('select; wait 3000; end')
        self.assertEqual(set(self.there()), {name for name in self.WHOLE if name.endswith(('.jpg', '.m3u8'))})

    def test_no_server_removes_nothing(self):
        self.logged_in(self.serve())
        self.run_app('select; wait 2500; end')
        self.logged_in('http://127.0.0.1:9')
        self.run_app('select; wait 1500; wheel 1; select; wait 500; end')
        self.assertEqual(set(self.there()), self.WHOLE)

    def test_storages(self):
        self.logged_in(self.serve())
        self.run_app('select; wait 1500; end', card='missing')
        self.assertEqual(self.there('internal'), {})
        self.run_app('select; wait 1500; end', card='damaged')
        self.assertEqual(self.there(), {})
        self.logged_in(self.serve(), storage='internal')
        self.run_app('select; wait 2500; end', card='missing')
        self.assertEqual(set(self.there('internal')), self.WHOLE)

    def test_leaving_in_the_middle_keeps_whole_songs_alone(self):
        self.logged_in(self.serve(slow=150))
        self.run_app('select; wait 1700; back; wait 400; end')
        there = self.there()
        self.assertTrue(set(there) < self.WHOLE, there.keys())
        for name, data in there.items():
            self.assertTrue(len(data) >= 300_000 or not name.endswith(('.flac', '.mp3', '.ogg')), name)

    def songs_asked(self, quality, refuse=False):
        """What a sync asks the server for to load songs, from a server that converts, or refuses downloads."""
        asked = []
        server = example.serve(example.options().parse_args([str(self.music), '--password', 'secret', '--port', '0', '--address', '127.0.0.1', '--quiet']))

        class Asked(server.RequestHandlerClass):
            def do_GET(self):
                what, _, more = self.path.partition('?')
                what = what.rsplit('/', 1)[1]
                if what not in ('stream.view', 'download.view'):
                    return super().do_GET()
                asked.append((what, tuple(part for part in more.split('&') if part.startswith(('format', 'maxBitRate')))))
                no = refuse and what == 'download.view'
                self.send_response(403 if no else 200)
                self.send_header('Content-Type', 'audio/mpeg')
                self.send_header('Content-Length', '3')
                self.end_headers()
                self.wfile.write(b'ID3')

            def log_message(self, *_):
                pass
        server.RequestHandlerClass = Asked
        self.logged_in('http://' + serving(self, server), chosen=('Road',))
        (self.data / 'settings').write_text(f'sd {quality}')
        self.run_app('select; wait 2000; end')
        return asked

    def test_songs_as_mp3_are_converted_by_the_server(self):
        self.assertEqual(self.songs_asked(2), [('stream.view', ('format=mp3', 'maxBitRate=192'))] * 2)
        self.assertIn('Ann/First/01 One.mp3', self.there())

    def test_who_may_not_download_gets_the_same_file_as_a_stream(self):
        self.assertEqual(self.songs_asked(0, refuse=True), [('download.view', ()), ('stream.view', ('format=raw',))] * 2)
        self.assertIn('Ann/First/01 One.flac', self.there())

    def test_from_the_first_start(self):
        """The whole way with the wheel: address, user, password, where to save, what."""
        def typed(text):
            keys, at, steps = 'abcdefghijklmnopqrstuvwxyz0123456789 .,-@/:_', 0, []
            for letter in text:
                steps += [f'wheel {keys.index(letter) - at}', 'select']
                at = keys.index(letter)
            return [*steps, 'play', 'wait 100']
        address = self.serve().removeprefix('http://')
        steps = ['select', *typed(address), *typed('me'), *typed('secret'), 'wait 700', 'select', 'wait 100',
                 'wheel 1', 'select', 'wait 500', 'shot lists', 'wheel 1', 'select', 'back', 'wait 100',     # the playlist
                 'wheel -1', 'select', 'wait 300', 'shot where', 'wheel 1', 'select', 'wait 2500', 'shot done', 'end']
        shots = self.run_app('; '.join(steps))
        self.assertEqual(set(self.there()), self.WHOLE - {'Ann/First/02 Two.mp3', 'Playlists/Starred Songs.m3u8'})
        saved = (self.data / 'server').read_text()
        self.assertTrue(saved.startswith(f'http://{address}\nu=me&t='))
        self.assertNotIn('secret', saved)
        self.assertEqual(len(shots), 3)


if __name__ == '__main__':
    unittest.main()

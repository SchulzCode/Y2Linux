"""The SDK (sdk/): its tool, the simulator, and the player's side of the library against a session of this test."""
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

ROOT = Path(__file__).resolve().parents[1]
SDK = ROOT / 'sdk'
loader = importlib.machinery.SourceFileLoader('y2app', str(SDK / 'y2app'))
y2app = importlib.util.module_from_spec(importlib.util.spec_from_loader('y2app', loader))
loader.exec_module(y2app)

GOOD = {'schema': 1, 'id': 'tool', 'name': 'Tool', 'version': '1', 'api': 2, 'role': 'app', 'exec': 'tool'}
# Calls the library as an app does; its screen is not needed for that.
CLIENT = r'''
#include "y2internal.h"
#include <errno.h>
#include <stdio.h>
#include <unistd.h>
int main(void) {
    char text[64] = "";
    int fd = y2i_storage(NULL, "sd/a \"b\"\\\n.txt");
    ssize_t n = fd < 0 ? 0 : read(fd, text, sizeof(text) - 1);
    printf("%.*s\n", (int)n, text);
    fd = y2i_storage(NULL, "data/secret");
    printf("%d %d\n", fd, errno == EACCES);
    printf("%d ", y2i_volume(NULL, 5));
    printf("%d\n", y2i_output(NULL));
    fd = y2i_listening(NULL);
    printf("%d ", fd >= 0);
    fd = y2i_listening(NULL);
    printf("%d %d\n", fd, errno == ENOENT);
    return 0;
}
'''


def arm_compiler():
    try:
        return y2app.arm_compiler()
    except y2app.Problem:
        return None


def elf(needed='libc.so.6', version='GLIBC_2.4', machine=40, flags=0x5000400):
    """A small ARM program header with one library and one version it needs."""
    strings = b'\0' + needed.encode() + b'\0' + version.encode() + b'\0'
    at, base = 52 + 2 * 32, 0x1000
    needs = struct.pack('<HHIII', 1, 1, 1, 16, 0) + struct.pack('<IHHII', 0, 0, 2, 2 + len(needed), 0)
    entries = [(1, 1), (5, base + at), (0x6FFFFFFE, base + at + len(strings)), (0x6FFFFFFF, 1), (0, 0)]
    dynamic = b''.join(struct.pack('<iI', *e) for e in entries)
    where = at + len(strings) + len(needs)
    size = where + len(dynamic)
    header = b'\x7fELF\x01\x01\x01' + bytes(9) + struct.pack('<HHIIIIIHHHHHH', 3, machine, 1, 0, 52, 0, flags, 52, 32, 2, 0, 0, 0)
    parts = struct.pack('<8I', 1, 0, base, base, size, size, 5, 4096) + \
        struct.pack('<8I', 2, where, base + where, base + where, len(dynamic), len(dynamic), 4, 4)
    return header + parts + strings + needs + dynamic


class ManifestTest(unittest.TestCase):
    def test_a_good_one_has_no_problem_and_each_mistake_is_named(self):
        self.assertEqual(y2app.manifest_problems(GOOD), [])
        self.assertEqual(y2app.manifest_problems({**GOOD, 'permissions': ['sound', 'files']}), [])
        self.assertEqual(y2app.manifest_problems({**GOOD, 'api': 4, 'buttons': 'game'}), [])
        for change, word in [({'id': 'Tool'}, '"id"'), ({'id': '../x'}, '"id"'), ({'name': ''}, '"name"'),
                             ({'api': 6}, '"api"'), ({'api': True}, '"api"'), ({'exec': '../sh'}, '"exec"'), ({'exec': '/bin/sh'}, '"exec"'),
                             ({'permissions': ['root']}, '"permissions"'), ({'permissions': ['sound', 'sound']}, 'twice'),
                             ({'permissions': [[]]}, '"permissions"'), ({'api': 1, 'permissions': ['sound']}, '"api": 2'),
                             ({'permissions': ['music']}, '"api": 3'),
                             ({'buttons': 'game'}, '"api": 4'), ({'api': 4, 'buttons': 'all'}, '"buttons"'),
                             ({'role': 'home'}, 'full_access'), ({'power': 'program'}, 'unknown field'), ({'description': 'x' * 201}, '"description"')]:
            said = y2app.manifest_problems({**GOOD, **change})
            self.assertTrue(any(word in text for text in said), (change, said))
        self.assertTrue(y2app.manifest_problems([]))

    def test_it_agrees_with_the_platform_about_the_interface_and_permissions(self):
        contract = (ROOT / 'platform/crates/y2p-contract/src/programs.rs').read_text()
        self.assertIn(f'pub const API: u32 = {y2app.API};', contract)
        names = contract.split('pub enum Permission {')[1].split('}')[0]
        for permission in y2app.PERMISSIONS:
            self.assertIn(permission.title().replace('_', '') + ',', names)


class ProgramTest(unittest.TestCase):
    def test_only_programs_that_run_on_the_player_pass(self):
        self.assertEqual(y2app.elf_problems(elf()), [])
        for data, word in [(b'#!/bin/sh\n', 'not a program'), (elf(machine=62), 'ARM'), (elf(flags=0x5000200), 'hard float'),
                           (elf(needed='libssl.so.4'), 'libssl.so.4'), (elf(version='GLIBC_2.99'), 'GLIBC_2.99'), (elf()[:130], 'damaged')]:
            said = y2app.elf_problems(data)
            self.assertTrue(any(word in text for text in said), (word, said))

    def test_an_icon_is_a_small_square_picture(self):
        def picture(width, height, more=0):
            return b"\x89PNG\r\n\x1a\n\0\0\0\rIHDR" + struct.pack(">II", width, height) + bytes(more)
        self.assertEqual(y2app.icon_problems(picture(160, 160)), [])
        for wrong in (b"GIF89a", picture(160, 100), picture(48, 48), picture(1024, 1024), picture(160, 160, 256 << 10)):
            self.assertTrue(y2app.icon_problems(wrong))

    def test_links_and_strange_names_refuse_an_app(self):
        with tempfile.TemporaryDirectory() as work:
            app = Path(work)
            (app / 'manifest.json').write_text(json.dumps(GOOD))
            (app / 'tool').write_bytes(elf())
            self.assertEqual(sorted(y2app.check_built(app)[1]), ['manifest.json', 'tool'])
            (app / 'a:b').write_text('')
            self.assertRaisesRegex(y2app.Problem, 'a:b', y2app.check_built, app)
            (app / 'a:b').unlink()
            (app / 'passwd').symlink_to('/etc/passwd')
            self.assertRaisesRegex(y2app.Problem, 'plain file', y2app.check_built, app)

    def test_the_same_files_make_the_same_package(self):
        files = {'manifest.json': b'{}', 'tool': elf()}
        self.assertEqual(y2app.tar_gz(files), y2app.tar_gz(dict(reversed(files.items()))))


@unittest.skipUnless(shutil.which('gcc'), 'needs gcc')
class SimulatorTest(unittest.TestCase):
    def simulated(self, example, script, storages=None, **manifest):
        with tempfile.TemporaryDirectory() as work:
            app = Path(work, 'app')
            shutil.copytree(SDK / example, app, ignore=shutil.ignore_patterns(example, 'build'))
            if manifest:
                about = json.loads((app / 'manifest.json').read_text())
                (app / 'manifest.json').write_text(json.dumps({**about, **manifest}))
            y2app.simulate(app, script, Path(work, 'shots'), storages)
            return {path.stem: path.read_bytes() for path in Path(work, 'shots').iterdir()}

    def test_the_starter_answers_the_wheel(self):
        shots = self.simulated('hello', 'shot a; wheel 3; shot b; wheel -3; shot c; dark; shot d; light; shot e')
        self.assertEqual(shots['a'], shots['c'])
        self.assertEqual(shots['a'], shots['e'])
        self.assertEqual(len({shots['a'], shots['b'], shots['d']}), 3)

    def test_files_stay_in_the_storages_and_need_the_permission(self):
        with tempfile.TemporaryDirectory() as work:
            for name in ('internal', 'sd'):
                Path(work, name).mkdir()
            Path(work, 'sd/a.txt').write_text('Grüße')
            Path(work, 'secret.txt').write_text('no')
            Path(work, 'sd/b.txt').symlink_to('../secret.txt')
            steps = 'wheel 1; select; wait 50; shot list; select; wait 50; shot text; end'
            shots = self.simulated('reader', steps, Path(work))
            denied = self.simulated('reader', steps, Path(work), permissions=[])
        self.assertNotEqual(shots['list'], shots['text'])
        self.assertNotEqual(shots['list'], denied['list'])

    def test_sound_plays_at_the_speed_of_sound(self):
        shots = self.simulated('metronome', 'select; wait 400; shot on; select; shot off; end')
        self.assertNotEqual(shots['on'], shots['off'])

    def test_a_crash_is_told(self):
        with tempfile.TemporaryDirectory() as work:
            app = y2app.new('Crash', Path(work))
            # What AI tools read; the app itself is without them.
            self.assertEqual((app / 'AGENTS.md').read_bytes(), (SDK / 'app-agents.md').read_bytes())
            self.assertEqual((app / 'CLAUDE.md').read_text(), '@AGENTS.md\n')
            (app / 'main.c').write_text('#include <stdlib.h>\nint main(void) { char *a = malloc(1); return a[atoi("7")]; }\n')
            self.assertRaisesRegex(y2app.Problem, 'stopped with an error', y2app.simulate, app, 'end')


@unittest.skipUnless(shutil.which('gcc'), 'needs gcc')
class SessionTest(unittest.TestCase):
    def test_the_library_asks_the_session_and_takes_its_files(self):
        with tempfile.TemporaryDirectory() as work:
            folder, heard = Path(work), []
            (folder / 'client.c').write_text(CLIENT)
            (folder / 'words').write_text('words of a file')
            subprocess.run(['gcc', '-Wall', '-Werror', f'-I{SDK}/c', str(folder / 'client.c'),
                            *(str(SDK / 'c' / name) for name in ('y2player.c', *y2app.LIBRARY)), '-lm', '-o', str(folder / 'client')], check=True)
            listener = socket.socket(socket.AF_UNIX)
            listener.bind(str(folder / 's'))
            listener.listen()

            def session():
                for _ in range(6):
                    talk, _ = listener.accept()
                    with talk:
                        asked = json.loads(talk.recv(4096))
                        heard.append(asked)
                        if asked.get('path', '').startswith('sd/') or asked['op'] == 'listening' and asked not in heard[:-1]:
                            with open(folder / 'words') as words:
                                socket.send_fds(talk, [b'{"ok":true}\n'], [words.fileno()])
                        elif asked['op'] == 'listening':
                            talk.sendall(b'{"ok":false,"reason":"no_history"}\n')
                        elif asked['op'] == 'file':
                            talk.sendall(b'{"ok":false,"reason":"not_allowed"}\n')
                        else:
                            talk.sendall(b'{"ok":true,"volume":45,"output":"speaker"}\n')
            thread = threading.Thread(target=session, daemon=True)
            thread.start()
            done = subprocess.run([folder / 'client'], env={**os.environ, 'Y2_SESSION_SOCKET': str(folder / 's')},
                                  capture_output=True, text=True, timeout=30)
            thread.join(5)
            listener.close()
        self.assertEqual(done.stdout, 'words of a file\n-1 1\n45 2\n1 -1 1\n')
        self.assertEqual(heard, [{'op': 'file', 'path': 'sd/a "b"\\\n.txt'}, {'op': 'file', 'path': 'data/secret'},
                                 {'op': 'volume', 'change': 5}, {'op': 'sound'}, {'op': 'listening'}, {'op': 'listening'}])


@unittest.skipUnless(arm_compiler(), 'needs an ARM compiler (Y2_CC)')
class BuildTest(unittest.TestCase):
    def test_every_example_builds_the_same_twice_and_passes_its_own_check(self):
        for example in ('hello', 'metronome', 'reader', 'news', 'music-sync'):
            with tempfile.TemporaryDirectory() as work:
                made = []
                for place in ('a', 'b'):
                    app = Path(work, place, example)
                    shutil.copytree(SDK / example, app, ignore=shutil.ignore_patterns(example, 'build'))
                    made.append(y2app.tar_gz(y2app.check_built(y2app.build(app))[1]))
                self.assertEqual(made[0], made[1], example)

    def test_cpp_brings_its_own_library(self):
        with tempfile.TemporaryDirectory() as work:
            app = y2app.new('Plus', Path(work))
            (app / 'main.c').unlink()
            (app / 'main.cpp').write_text('#include "y2ui.h"\n#include <string>\nint main() { std::string s = "a"; y2_program *p = y2_open(); '
                                          'if (!p) return 1; y2_message(p, s.c_str(), s.c_str()); y2_close(p); }\n')
            y2app.build(app)


if __name__ == '__main__':
    unittest.main()

"""What was played, for an app: the SDK's part (sdk/c/y2listening.c), the simulator's history, and broken copies."""
import importlib.machinery
import importlib.util
import json
import os
import random
import shutil
import subprocess
import tempfile
import unittest
from pathlib import Path

SDK = Path(__file__).resolve().parents[1] / 'sdk'
loader = importlib.machinery.SourceFileLoader('y2app_listening', str(SDK / 'y2app'))
y2app = importlib.util.module_from_spec(importlib.util.spec_from_loader('y2app_listening', loader))
loader.exec_module(y2app)

ABOUT = {'schema': 1, 'id': 'seen', 'name': 'Seen', 'version': '1', 'api': 5, 'role': 'app', 'exec': 'seen', 'permissions': ['listening']}
# Prints what it reads from each file it is given, or what errno says.
PROGRAM = r'''
#include "y2program.h"
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
int main(int count, char **names) {
    for (int i = 1; i < count; i++) {
        setenv("Y2_SIM_LISTENING", names[i], 1);
        y2_listening *l = y2_listening_read(NULL);
        if (!l) { printf("no: %s\n", strerror(errno)); continue; }
        long long all = 0;
        for (int n = 0; n < l->play_count; n++) all += l->plays[n].at + l->plays[n].heard + (long long)strlen(l->songs[l->plays[n].song].title);
        printf("%d songs, %d plays, %d, %d, %lld\n", l->song_count, l->play_count, l->zone, l->recording, all);
        for (int n = 0; n < l->song_count && l->song_count < 9; n++) {
            const y2_song *s = &l->songs[n];
            printf("%s|%s|%s|%s|%s|%s|%d|%d\n", s->artist, s->title, s->album, s->album_artist, s->genre, s->path, s->year, s->seconds);
        }
        for (int n = 0; n < l->play_count && l->play_count < 9; n++) {
            const y2_played *p = &l->plays[n];
            printf("%d %lld %d %d %d\n", p->song, (long long)p->at, p->zone, p->heard, (int)p->end);
        }
        y2_listening_free(l);
    }
    y2_listening_free(NULL);
    return 0;
}
'''
GOOD = ('y2-listening\t1\t3600\t1\nsong\tAnn;Ben\tOne\tAlbum\tAnn\tJazz\tsd/a b.mp3\t1999\t200\nsong\t\tTwo\t\t\t\t\t0\t0\n'
        'play\t1\t0\t0\t61\t0\nplay\t0\t4102444800\t-3600\t200\t1\nend\n')


@unittest.skipUnless(shutil.which('gcc'), 'needs gcc')
class ListeningTest(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.folder = Path(tempfile.mkdtemp())
        cls.addClassCleanup(shutil.rmtree, cls.folder)
        (cls.folder / 'seen.c').write_text(PROGRAM)
        sources = (SDK / 'c' / name for name in ('y2sim.c', *y2app.LIBRARY))
        subprocess.run(['gcc', '-std=gnu11', '-Wall', '-Wextra', '-Werror', '-g', '-O1', '-fsanitize=address,undefined',
                        '-fno-sanitize-recover=undefined', f'-I{SDK}/c', cls.folder / 'seen.c', *sources, '-lm', '-o', cls.folder / 'seen'], check=True)

    def read(self, *copies, permission='listening'):
        """What the program says about each of these copies; a leak or a wrong access ends it with an error."""
        paths = []
        for n, copy in enumerate(copies):
            paths.append(self.folder / f'copy{n}')
            paths[-1].write_bytes(copy if isinstance(copy, bytes) else copy.encode())
        done = subprocess.run([self.folder / 'seen', *paths], capture_output=True, text=True, errors='replace', timeout=120,
                              env={**os.environ, 'Y2_SIM_PERMISSIONS': permission})
        self.assertEqual(done.returncode, 0, done.stderr)
        return done.stdout

    def test_songs_and_plays_come_as_they_were_written(self):
        said = ('2 songs, 2 plays, 3600, 1, 4102445067\nAnn;Ben|One|Album|Ann|Jazz|sd/a b.mp3|1999|200\n|Two|||||0|0\n'
                '1 0 0 61 0\n0 4102444800 -3600 200 1\n')
        self.assertEqual(self.read(GOOD), said)
        # A newer player may say more, and end a play in a way this SDK doesn't know.
        newer = GOOD.replace('\t3600\t1\n', '\t3600\t1\tmore\n').replace('\t200\nsong', '\t200\tmore\tand more\tand more\nsong')
        newer = newer.replace('\t61\t0\n', '\t61\t7\tmore\n').replace('end\n', 'mark\t1\nend\nnot read\n')
        self.assertEqual(self.read(newer), said)
        self.assertEqual(self.read('y2-listening\t1\t0\t0\nend\n'), '0 songs, 0 plays, 0, 0, 0\n')

    def test_no_permission_no_copy_and_a_damaged_one_are_told_apart(self):
        self.assertIn('Permission denied', self.read(GOOD, permission='files'))
        missing = subprocess.run([self.folder / 'seen', self.folder / 'none'], capture_output=True, text=True,
                                 env={**os.environ, 'Y2_SIM_PERMISSIONS': 'listening'})
        self.assertIn('No such file', missing.stdout)
        broken = ['', '\n', GOOD[:-5], GOOD.replace('\t1\t3600', '\t2\t3600'), GOOD.replace('play\t0', 'play\t2'), GOOD.replace('play\t0', 'play\t-1'),
                  GOOD.replace('4102444800', '99999999999999999999'), GOOD.replace('\t1999', '\tx'), GOOD.replace('\tsd/a b.mp3', ''),
                  GOOD.replace('\t61', '\t'), 'song\t' + GOOD, 'y2-listening\t1\t0\t1\nplay\t0\t0\t0\t0\t0\nend\n', 'y2-listening\t1\t0\t1\nsong\nend\n']
        self.assertEqual(self.read(*broken), 'no: Bad message\n' * len(broken))

    def test_every_cut_and_random_damage_is_survived(self):
        whole, dice = GOOD.encode(), random.Random(3)
        cuts = [whole[:n] for n in range(len(whole) - 4)]
        self.assertEqual(self.read(*cuts), 'no: Bad message\n' * len(cuts))
        damaged = []
        for _ in range(400):
            copy = bytearray(whole)
            for _ in range(dice.randint(1, 6)):
                at = dice.randrange(len(copy))
                copy[at:at + dice.randint(0, 3)] = dice.choice((b'\t', b'\n', b'\0', b'-', b'9' * 12, b'play\t', b'song\t', b'end\n', bytes([dice.randrange(256)])))
            damaged.append(bytes(copy))
        self.read(*damaged)

    def test_the_simulators_history_is_the_same_each_time_and_good(self):
        made = y2app.made_up_history()
        self.assertEqual(made, y2app.made_up_history())
        said = self.read(made).split(', ')
        self.assertEqual(said[0], '120 songs')
        self.assertGreater(int(said[1].split()[0]), 1000)
        paths = {line.split('\t')[6] for line in made.splitlines() if line.startswith('song')}
        self.assertEqual(len(paths), 120)
        self.assertTrue(all(path.startswith('sd/') for path in paths))
        plays = [list(map(int, line.split('\t')[1:])) for line in made.splitlines() if line.startswith('play')]
        self.assertEqual([p[1] for p in plays], sorted(p[1] for p in plays))
        self.assertEqual({p[4] for p in plays}, {0, 1, 2})
        self.assertLess(len({p[0] for p in plays}), 120)

    def test_an_app_in_the_simulator_gets_the_history_it_was_started_with(self):
        app = self.folder / 'app'
        app.mkdir()
        (app / 'manifest.json').write_text(json.dumps(ABOUT))
        (app / 'main.c').write_text('#include "y2program.h"\n#include <stdlib.h>\nint main(int n, char **a) { (void)n; (void)a; y2_listening *l = '
                                    'y2_listening_read(NULL); return !l ? 3 : l->play_count ? 0 : 4; }\n')
        y2app.simulate(app, 'end')
        for asked, code in (('empty', 4), ('none', 3)):
            with self.assertRaisesRegex(y2app.Problem, f'\\({code}\\)'):
                y2app.simulate(app, 'end', listening=asked)
        with self.assertRaisesRegex(y2app.Problem, 'is no file'):
            y2app.simulate(app, 'end', listening='nowhere')
        (app / 'copy').write_text(GOOD)
        y2app.simulate(app, 'end', listening=str(app / 'copy'))

    def test_the_permission_needs_its_interface_and_no_network(self):
        self.assertEqual(y2app.manifest_problems(ABOUT), [])
        self.assertIn('"api": 5', ' '.join(y2app.manifest_problems({**ABOUT, 'api': 4})))
        self.assertIn('go together', ' '.join(y2app.manifest_problems({**ABOUT, 'permissions': ['listening', 'network']})))


if __name__ == '__main__':
    unittest.main()

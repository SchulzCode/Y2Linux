"""The parts of the SDK that talk to the home: the form on the phone, and asking who is near. In the simulator."""
import json
import os
import re
import shutil
import socket
import subprocess
import threading
import unittest
import urllib.error
import urllib.parse
import urllib.request

from tests import test_sdk_music
from tests.test_sdk_music import CHECKED, SDK, serving, y2app

FORM = r"""
#include "y2phone.h"
#include <stdio.h>
int main(void) {
    y2_program *p = y2_open();
    char address[40] = "old \"one\"", user[10] = "", secret[20] = "hidden";
    const y2_field fields[] = {{"Address <b>", "192.168.1.20", false, false, address, sizeof(address)},
                               {"User", NULL, false, true, user, sizeof(user)}, {"Password", NULL, true, false, secret, sizeof(secret)}};
    int said = y2_phone_form(p, "Sign in", fields, 3);
    printf("%d|%s|%s|%s\n", said, address, user, secret);
    y2_close(p);
}
"""
NEAR = r"""
#include "y2program.h"
#include <stdio.h>
static bool take(void *with, const char *from, const char *answer) { (void)with; printf("%s %s\n", from, answer); return false; }
int main(void) { y2_program *p = y2_open(); printf("%d\n", y2_ask_nearby(p, 7359, "who?", 1000, take, NULL)); y2_close(p); }
"""
WHOLE = r"""
#include "y2program.h"
#include <errno.h>
#include <stdio.h>
#include <string.h>
static void look(void *with, const char *data, size_t size) { (void)data; *(int64_t *)with += (int64_t)size; }
static bool whole(void *with) { return *(int64_t *)with == (int64_t)WANTED << 20; }
int main(int count, char **urls) {
    y2_program *p = y2_open();
    int64_t came = 0;
    y2_music_file *files;
    int status = count > 1 ? y2_music_load_checked(p, urls[1], NULL, "sd/a.mp3", &(y2_music_check){.look = look, .whole = whole, .with = &came}) : 0;
    printf("%d %s\n", status, status < 0 ? strerror(errno) : "-");
    printf("%d\n", y2_music_list(p, "sd", &files));
    y2_close(p);
}
"""


@unittest.skipUnless(shutil.which('gcc'), 'needs gcc')
class HomeTest(test_sdk_music.MusicTest):
    """With the library that MusicTest builds, but none of its tests."""

    def started(self, source, script):
        self.lines(source.replace('int main(void) {', 'int main(void) { return 0;', 1))       # builds the tools' way
        (self.work / 'app.c').write_text(source)
        subprocess.run(['gcc', '-std=gnu11', *CHECKED, f'-I{SDK}/c', str(self.work / 'app.c'),
                        *(str(self.objects / f'{name}.o') for name in ('y2sim.c', *y2app.LIBRARY)), '-lm', '-o', str(self.work / 'app')], check=True)
        running = subprocess.Popen([self.work / 'app'], cwd=self.work, text=True, stdout=subprocess.PIPE, stderr=subprocess.PIPE,
                                   env={**os.environ, 'Y2_SIM_SCRIPT': script, 'ASAN_OPTIONS': 'detect_leaks=0', 'Y2_SIM_PERMISSIONS': 'network'})
        self.addCleanup(running.communicate)
        self.addCleanup(running.kill)
        return running

    def test_the_phone_sends_the_form(self):
        running = self.started(FORM, 'wait 15000; end')
        address = re.search(r'on the phone: (\S+)', running.stderr.readline())[1]
        send = lambda form, to=address: urllib.request.urlopen(to, form and urllib.parse.urlencode(form).encode(), timeout=5).read().decode()
        # A browser opens connections it doesn't use.
        idle = [socket.create_connection(urllib.parse.urlsplit(address).netloc.split(':')) for _ in range(3)]
        for wrong in (address[:-1], address + 'x', address.rsplit('/', 1)[0] + '/'):
            with self.assertRaises(urllib.error.HTTPError):
                send(None, wrong)
        page = send(None)
        self.assertIn('Address &#60;b&#62;', page)
        self.assertIn('old &#34;one&#34;', page)
        self.assertNotIn('hidden', page)
        self.assertNotIn('<h1>Sent', send({'f0': 'a', 'f1': ''}))                            # no password
        self.assertNotIn('<h1>Sent', send({'f0': 'a', 'f1': 'longer than it may be', 'f2': 'x'}))
        self.assertIn('<h1>Sent', send({'f0': 'http://ä/?a=b&c', 'f1': '', 'f2': 'p+w %\r\nd'}))
        self.assertEqual(running.stdout.readline(), '0|http://ä/?a=b&c||p+w %d\n')
        for one in idle:
            one.close()

    def test_the_form_can_be_left(self):
        for script, said in (('wait 200; select; wait 100; end', '1'), ('wait 200; back; wait 100; end', '-1'), ('wait 200; end', '-2')):
            self.assertEqual(self.started(FORM, script).stdout.readline().split('|')[0], said)

    def test_who_is_near(self):
        heard = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
        self.addCleanup(heard.close)
        heard.bind(('127.0.0.1', 0))

        def answer():
            question, who = heard.recvfrom(100)
            heard.sendto(json.dumps({'asked': question.decode()}).encode(), who)
        threading.Thread(target=answer, daemon=True).start()
        self.assertEqual(self.lines(NEAR, Y2_SIM_NEARBY=str(heard.getsockname()[1])), ['127.0.0.1 {"asked": "who?"}', '1'])
        self.assertEqual(self.lines(NEAR), ['0'])
        self.assertEqual(self.lines(NEAR, Y2_SIM_PERMISSIONS='music'), ['-1'])

    def test_a_song_is_kept_only_when_it_is_whole(self):
        web = 'http://' + serving(self, test_sdk_music.http.server.ThreadingHTTPServer(('127.0.0.1', 0), test_sdk_music.Web))
        self.assertEqual(self.lines(WHOLE.replace('WANTED', '9'), web + '/open'), ['200 -', '1'])
        (self.work / 'files/sd/App Music/tool/a.mp3').unlink()
        self.assertEqual(self.lines(WHOLE.replace('WANTED', '10'), web + '/open'), ['-1 Bad message', '0'])


for name in dir(test_sdk_music.MusicTest):
    if name.startswith('test_'):
        setattr(HomeTest, name, None)


if __name__ == '__main__':
    unittest.main()

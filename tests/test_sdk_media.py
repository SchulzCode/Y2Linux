"""The SDK's shapes, pictures, fonts, web requests and mixed sounds (sdk/c), called as an app calls them."""
import http.server
import io
import os
import shutil
import socket
import struct
import subprocess
import tempfile
import threading
import unittest
import zlib
from pathlib import Path

SDK = Path(__file__).resolve().parents[1] / 'sdk' / 'c'
SHARED = ('y2draw.c', 'y2font.c', 'y2json.c', 'y2music.c', 'y2picture.c', 'y2reborn.c', 'y2system.c', 'y2ui.c')
CHECKED = ['-g', '-O1', '-fsanitize=address,undefined', '-fno-sanitize-recover=undefined']
HEAD = '#include "y2program.h"\n#include <errno.h>\n#include <stdio.h>\n#include <stdlib.h>\n#include <string.h>\n'

DRAW = HEAD + r'''
int main(void) {
    y2_program *p = y2_open();
    uint32_t *at = y2_pixels(p);
    int w = y2_width(p), h = y2_height(p);
#define AT(x, y) at[(y) * w + (x)]
    const uint32_t sheet[8] = {0xFF000001, 0xFF000002, 0xFF0000A0, 0xFF0000B0, 0, 0x80FFFFFF, 0xFF0000C0, 0xFF0000D0};
    y2_image_part(p, -1, 5, sheet, 4, 2, 0, 2, 2);            /* half of it is left of the screen */
    printf("%x %x %x\n", AT(0, 5), AT(0, 6), AT(1, 5));
    y2_image(p, w - 1, h - 1, 4, 2, sheet);
    printf("%x\n", AT(w - 1, h - 1));
    y2_image(p, 100, 100, 4, 2, sheet);
    printf("%x %x\n", AT(100, 101), AT(101, 101));            /* clear, half white */
    y2_shade(p, -5, -5, 7, 7, 0x80FF0000);
    printf("%x %x\n", AT(1, 1), AT(2, 2));
    y2_disc(p, 200, 200, 10, 0xFFFFFF);
    printf("%x %x %x\n", AT(200, 200), AT(207, 200), AT(212, 200));
    y2_ring(p, 300, 200, 20, 4, 0xFFFFFF);
    printf("%x %x %x\n", AT(300, 200), AT(320, 200), AT(325, 200));
    y2_line(p, 10, 300.5f, 60, 300.5f, 3, 0xFFFFFF);
    printf("%x %x %x\n", AT(30, 300), AT(30, 304), AT(70, 300));
    y2_line(p, -1e9f, 50, 1e9f, 50, 1e6f, 1);
    y2_disc(p, 1e30f, -1e30f, 5, 1);
    y2_disc(p, 0.0f / (float)y2_lit(p) + (float)atof("nan"), 5, 5, 1);
    y2_close(p);
    return 0;
}
'''
PICTURE = HEAD + r'''
int main(int count, char **names) {
    for (int i = 1; i < count; i++) {
        size_t size;
        int w = 0, h = 0;
        char *file = y2_asset(names[i], &size);
        if (!file) { printf("no file %d\n", errno == ENOENT); continue; }
        uint32_t *pixels = y2_picture(file, size, &w, &h);
        if (pixels) {
            uint32_t *small = y2_resize(pixels, w, h, 1, 1), *large = y2_resize(pixels, w, h, 2 * w, h);
            printf("%dx%d %08x %08x %d\n", w, h, pixels[0], small[0], large[0] == pixels[0] && large[1] == pixels[0]);
            free(small); free(large);
        } else printf("refused %d\n", errno);
        free(pixels); free(file);
    }
    return 0;
}
'''
FONT = HEAD + r'''
static int inked(y2_program *p, int from, int to) {
    int count = 0;
    for (int y = 0; y < y2_height(p); y++) for (int x = from; x < to; x++) count += y2_pixels(p)[y * y2_width(p) + x] != 0;
    return count;
}
int main(void) {
    size_t size;
    y2_program *p = y2_open();
    char *data = y2_asset("font.ttf", &size);
    y2_font *small = y2_font_open(data, size, 20), *large = y2_font_open(data, size, 120);
    int end = y2_font_text(p, large, 10, 10, "Grüße", 0xFFFFFF);
    printf("%d %d %d\n", end == 10 + y2_font_width(large, "Grüße"), inked(p, 0, end + 4) > 1000, inked(p, end + 4, y2_width(p)));
    printf("%d %d\n", y2_font_height(large), 5 * y2_font_width(small, "Grüße") < end);
    printf("%zu\n", y2_font_fit(small, "one two three", y2_font_width(small, "one two th")));
    y2_font_text(p, large, -200, 300, "Grüße am Rand, weit hinaus", 1);
    for (unsigned code = 0x20; code < 0x3000; code++) {
        char text[4] = {(char)(0xE0 | code >> 12), (char)(0x80 | (code >> 6 & 63)), (char)(0x80 | (code & 63))};
        y2_font_text(p, small, 5, 5, text, 1);
    }
    printf("%d %d\n", y2_font_open("no font", 7, 20) == NULL, y2_font_open(data, size, 1000) == NULL);
    y2_font_close(small); y2_font_close(large); y2_font_close(NULL);
    free(data); y2_close(p);
    return 0;
}
'''
WEB = HEAD + r'''
int main(int count, char **with) {
    (void)count;
    char url[200], *body, *words = y2_url_text("a b&c/ü~");
    size_t size;
    y2_program *p = y2_open();
    puts(words);
    snprintf(url, sizeof(url), "%s/echo?q=%s", with[1], words);
    free(words);
    const char *const headers[] = {"Content-Type: application/json", "X-Key: 1", NULL};
    const char *const split[] = {"X-Key: 1\r\nHost: other", NULL};
    const y2_ask asks[] = {{.headers = headers, .data = "{\"a\":1}", .size = 7}, {.method = "DELETE"},
                           {.method = "PUT", .data = "", .size = 0}, {.method = "HEAD"}, {.headers = split},
                           {.method = "GET\nX"}, {.data = "x", .size = 9u << 20}};
    for (size_t i = 0; i < sizeof(asks) / sizeof(*asks); i++) {
        errno = 0;
        int status = y2_request(p, url, &asks[i], &body, &size);
        printf("%d %s %d\n", status, body ? body : "-", errno == EINVAL);
        free(body);
    }
    snprintf(url, sizeof(url), "%s/moved", with[1]);
    printf("%d ", y2_request(p, url, &(y2_ask){.data = "secret", .size = 6}, &body, &size));
    free(body);
    printf("%d\n", y2_fetch(p, url, &body, &size));
    free(body);
    y2_close(p);
    return 0;
}
'''
SOUND = HEAD + r'''
#include "y2internal.h"
int main(void) {
    static int16_t loud[1000], quiet[4000];
    for (int i = 0; i < 1000; i++) loud[i] = 30000;
    for (int i = 0; i < 4000; i++) quiet[i] = 1000;
    y2_program *p = calloc(1, 4096);                          /* the player's own struct is longer */
    y2_sound *s = y2_sound_open(p, 10000, 2);
    if (!s) { perror("sound"); return 1; }
    int once = y2_play(s, loud, 1000, false, 100, 0), loop = y2_play(s, quiet, 100, true, 0, 50);
    y2_play(s, loud, 1000, false, 100, 0);                    /* two loud ones stop at the limit */
    printf("%d ", y2_play_on(s));                             /* 800 frames ahead, in parts of 256 */
    printf("%d ", y2_play_on(s));                             /* enough is waiting: nothing new */
    printf("%d\n", y2_play_level(s, once, 50, 50));
    system("echo 900 > heard");                               /* time passes */
    printf("%d %d ", y2_play_on(s), y2_play_level(s, once, 1, 1));
    y2_play_stop(s, loop);
    system("echo gap > heard");                               /* the app was too slow */
    printf("%d\n", y2_play_on(s));
    int64_t clock = y2_play_clock(s);
    y2_play_in(s, 100, loud, 10, false, 100, 100);
    system("echo 900 > heard");
    y2_play_on(s);
    printf("%d %d\n", (int)clock, (int)(y2_play_clock(s) - clock));
    int started = 0;
    while (y2_play(s, quiet, 4000, false, 1, 1)) started++;
    printf("%d\n", started);
    y2_sound_close(s);
    s = y2_sound_open(p, 10000, 1);                           /* streamed: heard before the output is full */
    remove("heard");
    printf("%d ", y2_sound_waiting(s));
    y2_sound_write(s, loud, 300);
    printf("%d\n", y2_sound_waiting(s) > 0);
    y2_sound_close(s);
    free(p);
    return 0;
}
'''
# The session waits for a program it has told to end: asked then, it answers only when the program is dead.
ENDED = HEAD + r'''
#include "y2internal.h"
#include <signal.h>
#include <unistd.h>
static void end(int signal) { (void)signal; y2i_ended = 1; }
int main(void) {
    y2_program *p = calloc(1, 4096);
    int64_t before = y2_ms();
    signal(SIGALRM, end);
    alarm(1);
    printf("%d ", y2_volume(p, 0));                           /* told while it waits for an answer */
    printf("%d ", y2_open_file(p, "sd/a"));                   /* and asking after that */
    y2i_output_off(p);
    printf("%d\n", y2_ms() - before < 4000);
    free(p);
    return 0;
}
'''
# libasound as far as the SDK uses it: 2000 frames, time from the file `heard`, everything told to `told`.
ALSA = r'''
#include <stdint.h>
#include <stdio.h>
#include <string.h>
static long given, heard, starts, broken, state = 2;
static void look(void) {
    char text[16] = "";
    FILE *f = fopen("heard", "r");
    if (!f) return;
    if (!fgets(text, sizeof(text), f)) text[0] = 0;
    fclose(f); remove("heard");
    if (!strncmp(text, "gap", 3)) broken = 1; else { long n = 0; sscanf(text, "%ld", &n); heard += n; }
}
int snd_pcm_open(void **p, const char *n, int a, int b) { (void)n; (void)a; (void)b; *p = &given; return 0; }
int snd_pcm_set_params(void *p, int f, int a, unsigned c, unsigned r, int s, unsigned l) { (void)p; (void)a; (void)r; (void)s; (void)l; return f == 2 && c == 2 ? 0 : -22; }
int snd_pcm_get_params(void *p, unsigned long *b, unsigned long *s) { (void)p; *b = 2000; *s = 500; return 0; }
long snd_pcm_avail(void *p) { (void)p; look(); return broken ? -32 : 2000 - (given - heard); }
int snd_pcm_state(void *p) { (void)p; return (int)state; }
int snd_pcm_start(void *p) { (void)p; state = 3; starts++; return 0; }
int snd_pcm_recover(void *p, int e, int q) { (void)p; (void)e; (void)q; broken = 0; given = heard = 0; state = 2; return 0; }
int snd_pcm_drop(void *p) { (void)p; return 0; }
long snd_pcm_writei(void *p, const void *d, unsigned long n) {
    (void)p;
    FILE *f = fopen("samples", "ab");
    fwrite(d, 4, n, f); fclose(f);
    given += (long)n;
    return (long)n;
}
int snd_pcm_close(void *p) { (void)p; FILE *f = fopen("told", "a"); fprintf(f, "%ld ", starts); fclose(f); return 0; }
'''


REBORN = HEAD + r'''
#include "y2reborn.h"
int main(void) {
    y2_program *p = y2_open();
    uint32_t *at = y2_pixels(p);
    bool there = y2_reborn(p);
    printf("%d %d\n", there, there || errno == ENOENT);
    if (!there) return 0;
#define AT(x, y) at[(y) * 480 + (x)]
    y2_round(p, 100, 100, 40, 40, 12, 0xFFFFFFFF);
    printf("%x %x %x\n", AT(100, 100), AT(120, 100), AT(139, 139));
    y2_round(p, 200, 100, 40, 40, 12, 0x80FFFFFF);
    printf("%x\n", AT(220, 120));
    y2_round(p, -20, -20, 40, 40, 90, 0xFFFF0000); y2_round(p, 460, 340, 400, 400, 20, 0xFF00FF00); y2_round(p, 9, 9, 0, 0, 5, 0xFFFFFFFF);
    printf("%x %x\n", AT(0, 0), AT(479, 359));
    y2_fill(p, 0, 0, 480, 360, 0);
    y2_write(p, 100, 50, 60, "A very long title, with an \u00e4 \u20ac", Y2_S15, 0xFFFFFF, Y2_LEFT);
    y2_write(p, 100, 80, 3, "No room", Y2_S15, 0xFFFFFF, Y2_LEFT);
    int inside = 0, outside = 0;
    for (int y = 0; y < 360; y++) for (int x = 0; x < 480; x++) if (AT(x, y)) { if (x >= 99 && x <= 161) inside++; else outside++; }
    printf("%d %d\n", inside > 50, outside);
    int narrow = y2_write_lines(p, 0, 0, 100, 9, "one two three four five six seven", Y2_R13, 1, Y2_MIDDLE), wide = y2_write_lines(p, 0, 0, 400, 9, "one two", Y2_R13, 1, Y2_LEFT);
    printf("%d %d\n", narrow > wide, y2_write_lines(p, 0, 7, 100, 9, "", Y2_R13, 1, Y2_LEFT));
    for (int i = -1; i <= Y2_ICONS; i++) y2_draw_icon(p, (y2_icon)i, 460, 340, 60, 0xFFFFFF);
    const y2_row rows[] = {{"One", "Note", Y2_ICON_SONG, Y2_TILE_BLUE, true}, {"Two", NULL, Y2_NO_ICON, 0, false}};
    printf("%d\n", y2_halves_menu(p, &(y2_halves){.title = "Half", .rows = rows, .count = 2}, 0));
    printf("%d\n", y2_question(p, "Sure?", "Text", "No", "Yes"));
    printf("%d\n", y2_message(p, "Hello", "Text"));
    y2_close(p);
    return 0;
}
'''


def png(width, height, rgba):
    def chunk(kind, data):
        return struct.pack('>I', len(data)) + kind + data + struct.pack('>I', zlib.crc32(kind + data))
    rows = b''.join(b'\0' + rgba[y * width * 4:(y + 1) * width * 4] for y in range(height))
    return b'\x89PNG\r\n\x1a\n' + chunk(b'IHDR', struct.pack('>IIBBBBB', width, height, 8, 6, 0, 0, 0)) \
        + chunk(b'IDAT', zlib.compress(rows)) + chunk(b'IEND', b'')


class Server(http.server.BaseHTTPRequestHandler):
    def answer(self):
        sent = self.rfile.read(int(self.headers.get('Content-Length') or 0)).decode()
        moved = self.path == '/moved'
        body = f'{self.command} {self.path} {self.headers.get("Content-Type")} {self.headers.get("X-Key")} [{sent}]'.encode()
        self.send_response(307 if moved else 200)
        if moved:
            self.send_header('Location', '/echo')
        self.send_header('Content-Length', str(len(body)))
        self.end_headers()
        if self.command != 'HEAD':
            self.wfile.write(body)
    do_GET = do_POST = do_PUT = do_DELETE = do_HEAD = answer

    def log_message(self, *_):
        pass


@unittest.skipUnless(shutil.which('gcc'), 'needs gcc')
class MediaTest(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        held = tempfile.TemporaryDirectory()
        cls.addClassCleanup(held.cleanup)
        cls.objects = Path(held.name)
        jobs = [subprocess.Popen(['gcc', '-std=gnu11', '-Wall', '-Wextra', '-Werror', *CHECKED, '-c', str(SDK / name),
                                  '-o', str(cls.objects / f'{name}.o')]) for name in ('y2sim.c', 'y2player.c', *SHARED)]
        if any([job.wait() for job in jobs]):
            raise AssertionError('the library does not compile')

    def setUp(self):
        held = tempfile.TemporaryDirectory()
        self.addCleanup(held.cleanup)
        self.work = Path(held.name)
        (self.work / 'assets').mkdir()

    def lines(self, source, *arguments, backend='y2sim.c', **environment):
        (self.work / 'app.c').write_text(source)
        subprocess.run(['gcc', '-std=gnu11', '-Wall', *CHECKED, f'-I{SDK}', str(self.work / 'app.c'),
                        *(str(self.objects / f'{name}.o') for name in (backend, *SHARED)), '-lm', '-o', str(self.work / 'app')], check=True)
        done = subprocess.run([self.work / 'app', *arguments], cwd=self.work, capture_output=True, text=True, timeout=50,
                              env={**os.environ, 'Y2_SIM_SCRIPT': 'end', 'ASAN_OPTIONS': 'detect_leaks=0', **environment})
        self.assertEqual(done.returncode, 0, done.stderr)
        return done.stdout.splitlines()

    def test_shapes_and_sprites_end_at_the_screen(self):
        self.assertEqual(self.lines(DRAW), ['b0 d0 0', '1', '0 808080', '800000 0', 'ffffff ffffff 0', '0 ffffff 0', 'ffffff 0 0'])

    def test_pictures(self):
        good = png(2, 1, bytes([255, 0, 0, 255, 0, 0, 255, 0]))
        huge = png(1, 1, bytes(4)).replace(struct.pack('>II', 1, 1), struct.pack('>II', 8000, 8000), 1)
        for name, data in (('good', good), ('cut', good[:50]), ('huge', huge), ('text', b'hello'), ('empty', b'')):
            (self.work / 'assets' / name).write_bytes(data)
        said = self.lines(PICTURE, 'good', 'cut', 'huge', 'text', 'empty', 'none')
        self.assertEqual(said[0], '2x1 ffff0000 80ff0000 1')     # a clear pixel doesn't colour the small one
        self.assertTrue(all(line.startswith('refused') for line in said[1:5]), said)
        self.assertEqual(said[5], 'no file 1')

    def test_a_jpeg_and_damaged_pictures(self):
        try:
            from PIL import Image
        except ImportError:
            self.skipTest('needs Pillow')
        out = io.BytesIO()
        Image.linear_gradient('L').convert('RGB').save(out, 'JPEG')
        names = ['whole']
        (self.work / 'assets/whole').write_bytes(out.getvalue())
        for i in range(0, len(out.getvalue()), 37):            # one wrong byte each: any answer, but no crash
            names.append(f'bad{i}')
            (self.work / 'assets' / names[-1]).write_bytes(out.getvalue()[:i] + b'\xff' + out.getvalue()[i + 1:])
        said = self.lines(PICTURE, *names)
        self.assertEqual(len(said), len(names))
        self.assertTrue(said[0].startswith('256x256 ff'), said[0])

    def test_a_font_of_the_app(self):
        places = ('/usr/share/fonts', Path(__file__).resolve().parents[2] / 'Y2Reborn/skins')
        fonts = [path for place in places for path in sorted(Path(place).rglob('*Sans*.ttf'))]
        if not fonts:
            self.skipTest('needs a TrueType font')
        shutil.copyfile(fonts[0], self.work / 'assets/font.ttf')
        self.assertEqual(self.lines(FONT), ['1 1 0', '120 1', '7', '1 1'])

    def test_reborns_look(self):
        self.assertEqual(self.lines(REBORN), ['0 1'])            # the fonts are missing, and it says so
        for path in (SDK.parent / 'fonts').glob('*.ttf'):
            shutil.copy(path, self.work / 'assets')
        script = 'wait 50; wheel 1; select; wait 50; wheel 1; select; wait 50; select; wait 50; end'
        self.assertEqual(self.lines(REBORN, Y2_SIM_SCRIPT=script),
                         ['1 1', '0 ffffff 0', '808080', 'ff0000 ff00', '1 0', '1 7', '1', '1', '0'])

    def test_requests_say_what_they_were_told_and_go_nowhere_else(self):
        server = http.server.ThreadingHTTPServer(('127.0.0.1', 0), Server)
        self.addCleanup(server.server_close)
        threading.Thread(target=server.serve_forever, daemon=True).start()
        self.addCleanup(server.shutdown)
        path, form = '/echo?q=a%20b%26c%2F%C3%BC~', 'application/x-www-form-urlencoded'
        said = self.lines(WEB, f'http://127.0.0.1:{server.server_port}', Y2_SIM_PERMISSIONS='network', no_proxy='*')
        self.assertEqual(said, ['a%20b%26c%2F%C3%BC~', f'200 POST {path} application/json 1 [{{"a":1}}] 0',
                                f'200 DELETE {path} None None [] 0', f'200 PUT {path} {form} None [] 0', '200  0',
                                '-1 - 1', '-1 - 1', '-1 - 1', '307 200'])
        denied = self.lines(WEB, f'http://127.0.0.1:{server.server_port}', Y2_SIM_PERMISSIONS='')
        self.assertTrue(all(line.startswith('-1') for line in denied[1:]), denied)

    def test_sounds_are_mixed_ahead_and_begin_at_once(self):
        (self.work / 'alsa.c').write_text(ALSA)
        subprocess.run(['gcc', '-shared', '-fPIC', '-Wl,-soname,libasound.so.2', str(self.work / 'alsa.c'),
                        '-o', str(self.work / 'libasound.so.2')], check=True)
        listener = socket.socket(socket.AF_UNIX)
        self.addCleanup(listener.close)
        listener.bind(str(self.work / 's'))
        listener.listen()

        def session():
            while True:
                try:
                    talk, _ = listener.accept()
                except OSError:
                    return
                with talk:
                    talk.recv(4096)
                    talk.sendall(b'{"ok":true,"volume":40,"output":"headphones"}\n')
        threading.Thread(target=session, daemon=True).start()
        said = self.lines(SOUND, backend='y2player.c', Y2_SESSION_SOCKET=str(self.work / 's'), LD_LIBRARY_PATH=str(self.work))
        self.assertEqual(said, ['1 1 0', '1 0 0', '2816 768', '16', '0 1'])     # the loud ones are mixed whole, 1000 of 1024
        frames = list(struct.iter_unpack('<hh', (self.work / 'samples').read_bytes()))
        self.assertEqual(len(frames), (4 + 3 + 4 + 3) * 256 + 300)      # 800 ahead, 900 heard, all again after the gap; streamed
        self.assertEqual(frames[0], (32767, 500))                 # limited on the left, half as loud on the right
        self.assertEqual(frames[1023], (0, 500))
        self.assertEqual([i for i, f in enumerate(frames[2816:3584]) if f[0]], list(range(100, 110)))
        self.assertEqual((self.work / 'told').read_text(), '2 1 ')   # begun, and once more after the gap; streamed: at once

    def test_a_program_told_to_end_waits_for_no_answer(self):
        listener = socket.socket(socket.AF_UNIX)
        self.addCleanup(listener.close)
        listener.bind(str(self.work / 's'))
        listener.listen()
        self.assertEqual(self.lines(ENDED, backend='y2player.c', Y2_SESSION_SOCKET=str(self.work / 's')), ['-1 -1 1'])


if __name__ == '__main__':
    unittest.main()

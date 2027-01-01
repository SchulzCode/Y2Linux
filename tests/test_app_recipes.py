"""The code in docs/developer/APP-RECIPES.md builds without a warning and does what the page says, in the simulator."""
import json
import os
import re
import shutil
import subprocess
import tempfile
import threading
import unittest
from http.server import BaseHTTPRequestHandler, HTTPServer
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
PAGE = ROOT / 'docs/developer/APP-RECIPES.md'
MAIN = r'''
#define CHECK(what) do { if (!(what)) { fprintf(stderr, "failed: %s\n", #what); return 1; } } while (0)
int main(void) {
    y2_program *p = y2_open();
    if (!p) return 1;
    char a[64];
    CHECK(tries(" 192.168.1.20/ ", 4533, 0, a, sizeof(a)) && !strcmp(a, "https://192.168.1.20"));
    CHECK(tries("192.168.1.20", 4533, 1, a, sizeof(a)) && !strcmp(a, "http://192.168.1.20"));
    CHECK(tries("192.168.1.20", 4533, 2, a, sizeof(a)) && !strcmp(a, "http://192.168.1.20:4533"));
    CHECK(!tries("192.168.1.20", 4533, 3, a, sizeof(a)) && !tries("nas:80", 4533, 2, a, sizeof(a)) && !tries("  ", 1, 0, a, sizeof(a)));
    CHECK(tries("http://nas/music/", 4533, 0, a, sizeof(a)) && !strcmp(a, "http://nas/music") && !tries("http://nas", 1, 1, a, sizeof(a)));
    CHECK(!tries("a-name-that-is-much-longer-than-the-room-there-is-for-the-whole-address", 1, 0, a, sizeof(a)));

    settings s = settings_load(p);
    CHECK(!*s.storage && s.quality == 0);
    s = (settings){"sd", 2};
    CHECK(settings_save(p, &s));
    s = settings_load(p);
    CHECK(!strcmp(s.storage, "sd") && s.quality == 2);
    CHECK(!y2_save(p, "settings", "{\"storage\":\"../x\",\"quality\":99}", 32));
    s = settings_load(p);
    CHECK(!*s.storage && s.quality == 0);
    CHECK(!y2_save(p, "settings", "{\"sto", 5) && settings_load(p).quality == 0);

    entry list[PAGE];
    const char *problem, *server = getenv("RECIPE_SERVER");
    char url[128];
    snprintf(url, sizeof(url), "%s/good", server);
    CHECK(load_page(p, url, list, &problem) == PAGE && !problem && !strcmp(list[0].id, "2") && !strcmp(list[0].title, "Untitled"));
    snprintf(url, sizeof(url), "%s/other", server);
    CHECK(load_page(p, url, list, &problem) == -1 && strstr(problem, "right kind"));
    snprintf(url, sizeof(url), "%s/secret", server);
    CHECK(load_page(p, url, list, &problem) == -1 && strstr(problem, "password"));
    CHECK(load_page(p, "http://127.0.0.1:1/", list, &problem) == -1 && strstr(problem, "doesn't answer"));

    const y2_song songs[] = {{.title = "A", .seconds = 100}, {.title = "B", .seconds = 100}, {.title = "C", .seconds = 100}};
    const y2_played plays[] = {{0, 0, 0, 100, Y2_FINISHED}, {1, 86399, 1, 60, Y2_STOPPED}, {0, 86400, 0, 90, Y2_SKIPPED},
                               {0, 86400, 0, 20, Y2_STOPPED}, {2, 86400, 0, 90, Y2_FINISHED}, {2, 3 * 86400, 0, 90, Y2_FINISHED}, {1, 90000, 0, 9, Y2_FINISHED}};
    const y2_listening all = {.songs = songs, .song_count = 3, .plays = plays, .play_count = 7};
    int times[3];
    CHECK(most_played(&all, 1, 2, times) == 1 && times[0] == 0 && times[1] == 2 && times[2] == 1);
    CHECK(most_played(&all, 9, 9, times) == -1);

    progress g = {.p = p, .title = "Song"};
    CHECK(go_on(&g, 1, 2) && g.drawn);
    g.stop = true;
    CHECK(!go_on(&g, 1, 2));
    fprintf(stderr, "recipes: all good\n");
    main_page(p);
    y2_close(p);
    return 0;
}
'''


class Server(BaseHTTPRequestHandler):
    def do_GET(self):
        items = [{'id': 'x' * 64, 'title': 'cut'}, {'id': '2'}] + [{'id': str(n), 'title': 'T'} for n in range(3, 80)]
        status, body = {'/good': (200, {'items': items}), '/other': (200, {'hello': 1})}.get(self.path, (401, {}))
        data = json.dumps(body).encode()
        self.send_response(status)
        self.send_header('Content-Length', str(len(data)))
        self.end_headers()
        self.wfile.write(data)

    def log_message(self, *_):
        pass


@unittest.skipUnless(shutil.which('gcc'), 'gcc is not installed')
class Recipes(unittest.TestCase):
    def test_the_code_of_the_page_builds_and_works(self):
        blocks = re.findall(r'^```c\n(.*?)^```', PAGE.read_text(), re.M | re.S)
        self.assertGreaterEqual(len(blocks), 7)
        server = HTTPServer(('127.0.0.1', 0), Server)
        threading.Thread(target=server.serve_forever, daemon=True).start()
        with tempfile.TemporaryDirectory() as work:
            app = Path(work)
            (app / 'main.c').write_text('\n'.join(blocks) + MAIN)
            (app / 'manifest.json').write_text(json.dumps({'schema': 1, 'id': 'recipes', 'name': 'Recipes', 'version': '1', 'api': 2, 'role': 'app',
                                                           'exec': 'recipes', 'permissions': ['network']}))
            done = subprocess.run([str(ROOT / 'sdk/y2app'), 'sim', str(app), '--script', 'wait 300; back; wait 300; end'], capture_output=True, text=True,
                                  timeout=60, env={**os.environ, 'RECIPE_SERVER': f'http://127.0.0.1:{server.server_port}'})
        server.shutdown()
        server.server_close()
        self.assertEqual(done.returncode, 0, done.stderr)
        self.assertIn('recipes: all good', done.stderr)
        self.assertNotIn('warning:', done.stderr)


if __name__ == '__main__':
    unittest.main()

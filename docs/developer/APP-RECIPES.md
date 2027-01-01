# Recipes for apps

Small pieces of code for what almost every app needs and what most often goes wrong. Copy them. A test
([`tests/test_app_recipes.py`](../../tests/test_app_recipes.py)) builds and tries them with the SDK, so they fit the version beside them.
New to the SDK? Begin with [Make an app](APP-GUIDE.md).

```c
#include "y2json.h"
#include "y2ui.h"
#include <ctype.h>
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
```

## Settings that survive an update

One struct, one place that reads it and one that writes it. Everything read is checked: the file may be from an older version of your app, or
half of what you expect.

```c
typedef struct { char storage[12]; int quality; } settings;
enum { QUALITIES = 4 };

static settings settings_load(y2_program *p) {
    settings s = {.storage = "", .quality = 0};                   /* what holds when nothing was saved */
    char *text = y2_load(p, "settings", NULL);
    y2_json *all = text ? y2_json_read(text) : NULL;
    const char *storage = y2_json_text(all, "storage");
    int64_t quality = y2_json_number(all, "quality");
    if (!strcmp(storage, "sd") || !strcmp(storage, "internal")) snprintf(s.storage, sizeof(s.storage), "%s", storage);
    if (quality >= 0 && quality < QUALITIES) s.quality = (int)quality;
    y2_json_free(all);
    free(text);
    return s;
}

static bool settings_save(y2_program *p, const settings *s) {
    char text[80];
    int size = snprintf(text, sizeof(text), "{\"storage\":\"%s\",\"quality\":%d}", s->storage, s->quality);
    return y2_save(p, "settings", text, (size_t)size) == 0;       /* whole or not at all, also when the battery dies */
}
```

Add a field and old files still work: a missing one reads as `""` or `0`. Don't change what an old field means; give the new meaning a new name.
Text the owner wrote may hold a `"`: save it in a file of its own instead of putting it into JSON by hand.

## Pages that end when the app has to

`Y2_MUST_END` has to reach `main` from every depth. The simplest way: each page returns `false` for "the app ends", and whoever called it
does the same.

```c
static bool about_page(y2_program *p) {
    return y2_message(p, "About", "Made with the Y2Linux SDK.") != Y2_MUST_END;
}

static bool main_page(y2_program *p) {
    static const y2_item items[] = {{"Start", NULL}, {"About", NULL}};
    for (int at = 0;;) {
        at = y2_menu(p, "My App", items, 2, at);                  /* begins where the owner was */
        if (at == Y2_MUST_END) return false;
        if (at == Y2_WENT_BACK) return true;
        if (at == 1 && !about_page(p)) return false;
    }
}
```

## The address of a server

Take what people write, and find out the rest. `tries` makes the addresses to try in turn. An address with `http://` or `https://` is
taken as it is.

```c
/* Address number `turn` for what the owner wrote, such as "192.168.1.20"; false when there are no more. */
static bool tries(const char *written, int port, int turn, char *address, size_t size) {
    while (isspace((unsigned char)*written)) written++;
    size_t length = strlen(written);
    while (length && (written[length - 1] == '/' || isspace((unsigned char)written[length - 1]))) length--;
    bool whole = strstr(written, "://") != NULL, has_port = !whole && memchr(written, ':', length) != NULL;
    int count = whole ? 1 : has_port ? 2 : 3, used;
    if (!length || turn >= count) return false;
    if (whole) used = snprintf(address, size, "%.*s", (int)length, written);
    else if (turn < 2) used = snprintf(address, size, "%s%.*s", turn ? "http://" : "https://", (int)length, written);
    else used = snprintf(address, size, "http://%.*s:%d", (int)length, written, port);
    return used >= 0 && (size_t)used < size;
}
```

Stop at the first address where **your kind of server** answers, also when it says "wrong password". Ask something harmless first, without the
password: many services have a `ping` or `status`. Send the login only to the address that answered. When that is `http` outside the
home network, say so before the login.

## What went wrong, in words

One function knows what a status means, and every page uses it.

```c
/* NULL when it worked, else what to tell the owner. `status` is what y2_request() returned. */
static const char *problem_of(int status) {
    if (status >= 200 && status < 300) return NULL;
    if (status == -1 && errno == EACCES) return "This app may not use the internet.";     /* no "network" in manifest.json */
    if (status == -1) return "The server doesn't answer. Is Wi-Fi on, and is the address right?";
    if (status == 401 || status == 403) return "The server doesn't accept this user and password.";
    if (status == 404) return "This isn't there any more, or the address is not quite right.";
    if (status == 429) return "The server asks for a break. Try again in a few minutes.";
    if (status >= 300 && status < 400) return "The server has moved. Enter its new address.";
    return "The server has a problem. Try again later.";
}
```

An app can't tell Wi-Fi that is off from a server that is: both are -1, so name both. Read `errno` right after the call: anything in between may change it. Write the number to `stderr` for yourself, never the address with a token
in it.

## Asking a server

`y2_request` waits until the answer is there and can't be stopped by a button: up to 8 seconds to connect, and then until nothing came for 20.
So show something first, ask for one page of a list and not for all of it, and check what came.

```c
enum { PAGE = 50 };
typedef struct { char id[64], title[160]; } entry;

/* Fill `list` with one page; how many, or -1 with `*problem` in words. */
static int load_page(y2_program *p, const char *url, entry list[PAGE], const char **problem) {
    char *body = NULL;
    y2_working(p, "Loading …", -1);
    int status = y2_request(p, url, &(y2_ask){0}, &body, NULL), count = 0;
    *problem = problem_of(status);
    y2_json *all = *problem ? NULL : y2_json_read(body);
    free(body);
    if (!*problem && !y2_json_at(all, "items")) *problem = "There is a server, but not the right kind.";
    for (const y2_json *one = y2_json_first(y2_json_at(all, "items")); one && count < PAGE; one = y2_json_next(one)) {
        const char *id = y2_json_text(one, "id"), *title = y2_json_text(one, "title");
        if (!*id || strlen(id) >= sizeof(list->id)) continue;     /* a cut id would be another one */
        snprintf(list[count].id, sizeof(list->id), "%s", id);
        snprintf(list[count++].title, sizeof(list->title), "%s", *title ? title : "Untitled");
    }
    y2_json_free(all);
    return *problem ? -1 : count;
}
```

An error is not an empty list. An app that deletes what "isn't on the server any more" would delete everything.

An id goes into an address only through `y2_url_text`, and into a file's name only through `y2_music_name`.

## Something long that Back can stop

`y2_music_load` calls you several times a second. Draw there, look at the buttons, and return `false` to stop.

```c
typedef struct { y2_program *p; const char *title; int64_t drawn; bool stop, end; } progress;

static bool go_on(void *with, int64_t have, int64_t all) {
    progress *g = with;
    for (y2_event e; (e = y2_wait(g->p, 0)).kind != Y2_NOTHING;) {
        if (e.kind == Y2_END) g->end = true;
        if (e.kind == Y2_RELEASED && e.button == Y2_BACK) g->stop = true;
        if (e.kind == Y2_REDRAW) g->drawn = 0;
    }
    if (y2_lit(g->p) && (!g->drawn || y2_ms() - g->drawn > 250)) {      /* four times a second is enough */
        y2_working(g->p, g->title, all > 0 ? (int)(have * 100 / all) : -1);
        g->drawn = y2_ms();
    }
    return !g->stop && !g->end;
}
```

Around it: `y2_keep_awake(p, true)` before the first file and `false` after the last, on every way out. Otherwise the player sleeps in the middle, or
never again while the app is open.

## What was played most

`from` and `until` are days of local time, counted from 1970: `(at + zone) / 86400`. Skipped songs don't count, and neither do those
stopped before the half.

```c
/* The song played most in these days, or -1; `times` has room for one number for each song. */
static int most_played(const y2_listening *l, int64_t from, int64_t until, int *times) {
    int best = -1;
    memset(times, 0, (size_t)l->song_count * sizeof(*times));
    for (int i = 0; i < l->play_count; i++) {
        const y2_played *one = &l->plays[i];
        int64_t day = (one->at + one->zone) / 86400;
        bool heard = one->end == Y2_FINISHED || (one->end == Y2_STOPPED && one->heard * 2 >= l->songs[one->song].seconds);
        if (!one->at || day < from || day > until || !heard) continue;
        times[one->song]++;
        if (best < 0 || times[one->song] > times[best]) best = one->song;
    }
    return best;
}
```

## Logic you can test without a player

Put what thinks (rules of a game, comparing two lists, reading an answer) into files that don't call the SDK. A plain C program can then
check them in a second:

```
my-app/              the repository
├── app/             the folder you name in the store's form
│   ├── manifest.json, icon.png, screenshots.txt, LICENSE
│   ├── main.c       the pages
│   └── rules.c      no call to the SDK
└── tests/
    └── test_rules.c gcc -Iapp tests/test_rules.c app/rules.c -o /tmp/t && /tmp/t
```

**Keep tests outside the app's folder.** `y2app` compiles every `.c` file in it, also in a folder `tests`, and a second `main` stops the build.

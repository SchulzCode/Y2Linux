/* Music Sync: playlists and starred music from the owner's own server onto the player. An example to build a sync app on:
 * the pages are here, the sync is in sync.c, and all that is Subsonic's in subsonic.c, behind service.h. SPDX-License-Identifier: MIT */
#ifndef _GNU_SOURCE
#define _GNU_SOURCE
#endif
#include "sync.h"
#include "y2ui.h"
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* For a second kind of server: write its file like subsonic.c, let the owner choose here, and save the choice. */
static const service *const kind = &subsonic;
static const int qualities[] = {0, 320, 192, 128};
static const char *const quality_names[] = {"Original", "MP3 320", "MP3 192", "MP3 128"};
#define QUALITIES (int)(sizeof(qualities) / sizeof(*qualities))

typedef struct {
    y2_program *p;
    account from;
    bool known;                      /* `from` has worked once */
    char storage[12];
    int quality;                     /* in `qualities` */
    char *chosen;                    /* "\nid\nid\n" */
    bool end;                        /* the app was told to end */
    int64_t drawn;
} app;

static void keep(app *a) {
    char text[32];
    y2_save(a->p, "chosen", a->chosen, strlen(a->chosen));
    y2_save(a->p, "settings", text, (size_t)snprintf(text, sizeof(text), "%s %d", *a->storage ? a->storage : "-", a->quality));
}
static void keep_account(const app *a) {
    char text[sizeof(account) + 3];
    y2_save(a->p, "server", text, (size_t)snprintf(text, sizeof(text), "%s\n%s\n%s", a->from.url, a->from.login, a->from.user));
}
static bool load_account(app *a) {
    char *saved = y2_load(a->p, "server", NULL);
    bool good = saved && sscanf(saved, "%299[^\n]\n%399[^\n]\n%99[^\n]", a->from.url, a->from.login, a->from.user) >= 2;
    free(saved);
    return good;
}
static bool load(app *a) {
    char *text = y2_load(a->p, "settings", NULL);
    if (text) sscanf(text, "%11s %d", a->storage, &a->quality);
    free(text);
    if (strcmp(a->storage, "sd") && strcmp(a->storage, "internal")) *a->storage = 0;
    if (a->quality < 0 || a->quality >= QUALITIES) a->quality = 0;
    a->known = load_account(a);
    a->chosen = y2_load(a->p, "chosen", NULL);
    if (!a->chosen) a->chosen = strdup("\n");
    return a->chosen;
}
/* A page's answer; true when it was given. */
static bool answered(app *a, int answer) {
    if (answer == Y2_MUST_END) a->end = true;
    return answer >= 0;
}
static bool say(app *a, const char *title, const char *text) { return answered(a, y2_message(a->p, title, text)); }

/* ---- The server ---- */

static void set_up(app *a) {
    static char url[300], user[100], secret[200];
    account found = {0};
    if (a->known) { snprintf(url, sizeof(url), "%s", a->from.url); snprintf(user, sizeof(user), "%s", a->from.user); }
    else if (!say(a, "Your music server", kind->welcome)) return;
    while (answered(a, y2_enter_text(a->p, "Address of the server", url, sizeof(url)))
           && answered(a, y2_enter_text(a->p, kind->ask_user, user, sizeof(user)))
           && answered(a, y2_enter_text(a->p, *user ? kind->ask_password : kind->ask_key, secret, sizeof(secret)))) {
        y2_working(a->p, "Trying to log in …", -1);
        const char *problem = kind->login(a->p, &found, url, user, secret);
        if (!problem) {
            a->from = found; a->known = true;
            keep_account(a);
            explicit_bzero(secret, sizeof(secret));
            say(a, "Logged in", "The server knows you. Now choose what to sync.");
            return;
        }
        if (!say(a, "Not logged in", problem)) return;
    }
}

/* ---- What to sync ---- */

static char *place_of(const app *a, const char *id) {
    char line[300];
    snprintf(line, sizeof(line), "\n%s\n", id);
    return strstr(a->chosen, line);
}
static void toggle(app *a, const char *id) {
    char *at = place_of(a, id), *more = NULL;
    if (at) memmove(at, at + strlen(id) + 1, strlen(at + strlen(id) + 1) + 1);
    else if (asprintf(&more, "%s%s\n", a->chosen, id) > 0) { free(a->chosen); a->chosen = more; }
}
static int chosen_count(const app *a) {
    int lines = -1;
    for (const char *at = a->chosen; *at; at++) lines += *at == '\n';
    return lines;
}
static void choose(app *a) {
    song_list *lists;
    int count, at = 0;
    y2_working(a->p, "Asking for your playlists …", -1);
    const char *problem = kind->lists(a->p, &a->from, &lists, &count);
    y2_item *items = problem ? NULL : calloc((size_t)count, sizeof(*items));
    if (!items) { free(lists); say(a, "Playlists", problem ? problem : "There is not enough memory."); return; }
    do {
        for (int i = 0; i < count; i++) items[i] = (y2_item){lists[i].label, place_of(a, lists[i].id) ? "On" : "Off"};
        at = y2_menu(a->p, "What to sync", items, count, at);
        if (answered(a, at)) toggle(a, lists[at].id);
    } while (at >= 0);
    keep(a);
    free(items); free(lists);
}
/* Ask the server for everything chosen; what is not there any more is just not wanted. */
static const char *gather(app *a, sync_job *job) {
    song_list *lists;
    int count;
    y2_working(a->p, "Asking for the songs …", -1);
    const char *problem = kind->lists(a->p, &a->from, &lists, &count);
    for (int i = 0; i < count && !problem; i++)
        if (place_of(a, lists[i].id)) problem = sync_want(job, &lists[i]);
    free(lists);
    return problem;
}

/* ---- The sync ---- */

static bool show(void *with, const char *title, int done, int missing, int part) {
    app *a = with;
    for (y2_event e; (e = y2_wait(a->p, 0)).kind != Y2_NOTHING;) {
        if (e.kind == Y2_END) { a->end = true; return false; }
        if (e.kind == Y2_RELEASED && e.button == Y2_BACK) return false;
        if (e.kind == Y2_REDRAW) a->drawn = 0;
    }
    if (!y2_lit(a->p) || y2_ms() - a->drawn < 250) return true;
    a->drawn = y2_ms();
    char text[300];
    snprintf(text, sizeof(text), "%d of %d  %s", done < missing ? done + 1 : missing, missing, title);
    /* The bar is the whole sync: a song that the server converts has no known size. */
    y2_working(a->p, text, missing ? (done * 100 + (part > 0 ? part : 0)) / missing : -1);
    return true;
}
/* What is there and nobody wants: ask, then remove. False to stop here. */
static bool clear_old(app *a, sync_job *job) {
    char text[80], size[24];
    if (!job->old_count) return true;
    y2_size_text(job->old_size, size, sizeof(size));
    snprintf(text, sizeof(text), "Remove %d old %s (%s)?", job->old_count, job->old_count == 1 ? "file" : "files", size);
    int answer = y2_menu(a->p, text, (const y2_item[]){{"Keep", NULL}, {"Remove", "Not chosen any more"}}, 2, 0);
    if (!answered(a, answer)) return false;
    if (!answer) return true;
    y2_working(a->p, "Removing …", -1);
    return sync_remove_old(job) >= 0 || (say(a, "Not removed", y2_music_problem(errno)), false);
}
static bool room_for_all(app *a, const sync_job *job) {
    y2_storage there[2];
    char text[200], need[24], free[24];
    for (int i = y2_music_storages(a->p, there); i-- > 0;) {
        if (strcmp(there[i].id, job->storage) || there[i].free >= job->missing_size) continue;
        y2_size_text(job->missing_size, need, sizeof(need)); y2_size_text(there[i].free, free, sizeof(free));
        snprintf(text, sizeof(text), "The new songs need %s, but only %s is free. Load as many as fit?", need, free);
        return answered(a, y2_confirm(a->p, there[i].name, text, "Load what fits")) && !a->end;
    }
    return true;
}
static void sync_now(app *a) {
    sync_job job = {.p = a->p, .kind = kind, .from = &a->from, .storage = a->storage, .quality = qualities[a->quality], .show = show, .with = a};
    char text[400];
    int loaded = 0, failed = 0;
    if (!*a->storage) {
        if (!answered(a, y2_choose_storage(a->p, "Where to save?", a->storage))) return;
        keep(a);
    }
    const char *problem = gather(a, &job);
    if (!problem) problem = sync_compare(&job);
    if (problem) say(a, "Sync", problem);
    else if (!job.count && !job.old_count) say(a, "Sync", "Nothing is chosen yet. Go to What to sync first.");
    else if (clear_old(a, &job) && room_for_all(a, &job)) {
        y2_keep_awake(a->p, true);       /* the screen may go dark meanwhile */
        problem = sync_load(&job, &loaded, &failed);
        y2_keep_awake(a->p, false);
        int length = snprintf(text, sizeof(text), "%s%s%d %s new, %d in all.", problem ? problem : "",
                              problem && *problem ? "\n\n" : "", loaded, loaded == 1 ? "song is" : "songs are", job.songs);
        if (failed) length += snprintf(text + length, sizeof(text) - (size_t)length, " %d did not come from the server.", failed);
        snprintf(text + length, sizeof(text) - (size_t)length, "\n\n%s", problem || failed ? "The next sync goes on from here."
                 : "Leave the app, and they appear in your library.");
        if (!a->end) say(a, problem || failed ? "Not finished" : "Synced", text);
    }
    sync_free(&job);
}

int main(void) {
    app a = {.p = y2_open()};
    if (!a.p) { perror("y2_open"); return 1; }
    if (!load(&a)) return 1;
    if (!a.known) set_up(&a);
    for (int at = 0; !a.end && a.known;) {
        char lists[24];
        snprintf(lists, sizeof(lists), "%d chosen", chosen_count(&a));
        const char *place = !*a.storage ? "Not chosen" : strcmp(a.storage, "sd") ? "Internal" : "SD card";
        const y2_item items[] = {{"Sync now", NULL}, {"What to sync", lists}, {"Where to save", place},
                                 {"Songs as", quality_names[a.quality]}, {"Server", a.from.user}};
        at = y2_menu(a.p, "Music Sync", items, 5, at);
        if (at < 0) break;
        if (at == 0) sync_now(&a);
        else if (at == 1) choose(&a);
        else if (at == 2) { if (answered(&a, y2_choose_storage(a.p, "Where to save?", a.storage))) keep(&a); }
        else if (at == 3) { a.quality = (a.quality + 1) % QUALITIES; keep(&a); }
        else set_up(&a);
    }
    free(a.chosen);
    y2_close(a.p);
    return 0;
}

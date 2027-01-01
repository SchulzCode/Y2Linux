/* Ready-made pages, drawn here, or by y2reborn.c as Reborn looks. SPDX-License-Identifier: MIT */
#include "y2reborn.h"
#include "y2internal.h"
#include <errno.h>
#include <stdio.h>
#include <string.h>

y2_look y2_style = {.background = 0x101418, .text = 0xffffff, .dim = 0x8a949e, .accent = 0x4fd1c5, .on_accent = 0x101418};
#define EDGE 24
#define TOP 62

/* Text that ends where `width` does. */
static void line(y2_program *p, int x, int y, const char *text, int width, uint32_t colour, y2_size size) {
    char cut[256];
    if (y2_text_width(text, size) <= width) { y2_text_sized(p, x, y, text, colour, size); return; }
    size_t fits = 0, length = strnlen(text, sizeof(cut) - 4);
    memcpy(cut, text, length); cut[length] = 0;
    for (size_t i = 1; i <= length; i++) {
        if ((cut[i] & 0xC0) == 0x80) continue;      /* inside a character */
        char kept = cut[i];
        cut[i] = 0;
        bool room = y2_text_width(cut, size) + y2_text_width("…", size) <= width;
        cut[i] = kept;
        if (!room) break;
        fits = i;
    }
    memcpy(cut + fits, "…", sizeof("…"));
    y2_text_sized(p, x, y, cut, colour, size);
}
/* In an app that has every button, Power held leaves these pages too. */
static bool went_back(y2_event e) { return e.kind == Y2_MENU || (e.kind == Y2_RELEASED && e.button == Y2_BACK); }
static void page(y2_program *p, const char *title) {
    y2_fill(p, 0, 0, y2_width(p), y2_height(p), y2_style.background);
    line(p, EDGE, 16, title, y2_width(p) - 2 * EDGE, y2_style.text, Y2_NORMAL);
}
static void rail(y2_program *p, int first, int shown, int count) {
    int room = y2_height(p) - TOP - 12;
    if (count <= shown) return;
    int size = room * shown / count < 12 ? 12 : room * shown / count;
    y2_fill(p, y2_width(p) - 8, TOP + (room - size) * first / (count - shown), 4, size, y2_style.dim);
}

int y2i_scrolled(int first, int at, int shown) { return at < first ? at : at >= first + shown ? at - shown + 1 : first; }
int y2i_choose(y2_event e, int *at, int count, int shown, bool *draw) {
    int to = *at;
    *draw = e.kind == Y2_REDRAW;
    if (e.kind == Y2_END) return Y2_MUST_END;
    if (went_back(e)) return Y2_WENT_BACK;
    if (e.kind != Y2_PRESSED || !count) return Y2I_GO_ON;
    if (e.button == Y2_SELECT) return to;
    if (e.button == Y2_WHEEL_ON) to++;
    if (e.button == Y2_WHEEL_BACK) to--;
    if (e.button == Y2_NEXT) to += shown;
    if (e.button == Y2_PREVIOUS) to -= shown;
    to = to < 0 ? 0 : to >= count ? count - 1 : to;
    *draw = to != *at;
    *at = to;
    return Y2I_GO_ON;
}
static void draw_menu(y2_program *p, const char *title, const y2_item *items, int count, int first, int at, int row, int shown) {
    page(p, title);
    for (int i = first; i < count && i < first + shown; i++) {
        int y = TOP + (i - first) * row, right = y2_width(p) - EDGE;
        bool on = i == at;
        if (on) y2_fill(p, EDGE - 12, y, y2_width(p) - 2 * EDGE + 24, row - 2, y2_style.accent);
        if (items[i].note) {
            right -= y2_text_width(items[i].note, Y2_SMALL);
            y2_text_sized(p, right, y + (row - y2_line_height(Y2_SMALL)) / 2, items[i].note,
                          on ? y2_style.on_accent : y2_style.dim, Y2_SMALL);
            right -= 12;
        }
        line(p, EDGE, y + 5, items[i].label, right - EDGE, on ? y2_style.on_accent : y2_style.text, Y2_NORMAL);
    }
    rail(p, first, shown, count);
}
int y2_menu(y2_program *p, const char *title, const y2_item *items, int count, int start) {
    int row = y2_line_height(Y2_NORMAL) + 12, shown = y2i_reborn() ? y2i_menu_rows() : (y2_height(p) - TOP - 8) / row, first = 0;
    int at = start < 0 || start >= count ? 0 : start;
    for (bool draw = true;;) {
        if (draw) {
            first = y2i_scrolled(first, at, shown);
            if (y2i_reborn()) y2i_draw_menu(p, title, items, count, first, at);
            else draw_menu(p, title, items, count, first, at, row, shown);
            y2_present(p);
        }
        int said = y2i_choose(y2_wait(p, -1), &at, count, shown, &draw);
        if (said != Y2I_GO_ON) return said;
    }
}

int y2_message(y2_program *p, const char *title, const char *text) {
    int row = y2_line_height(Y2_NORMAL) + 2, shown = (y2_height(p) - TOP - 8) / row, first = 0;
    int width = y2_width(p) - 2 * EDGE, lines = 0;
    for (bool draw = true;;) {
        int count = 0;
        const char *at = text;
        if (y2i_reborn()) {
            if (draw) lines = y2i_draw_message(p, title, text, first, &shown);
            count = lines;
            at = "";
        } else if (draw) page(p, title);
        while (*at) {
            size_t length = y2_text_fit(at, width, Y2_NORMAL);
            if (draw && count >= first && count < first + shown) {
                char part[512];
                snprintf(part, sizeof(part), "%.*s", (int)length, at);
                y2_text(p, EDGE, TOP + (count - first) * row, part, y2_style.text);
            }
            at += length;
            if (*at == ' ' || *at == '\n') at++;
            count++;
        }
        if (draw && !y2i_reborn()) rail(p, first, shown, count);
        if (draw) y2_present(p);
        y2_event e = y2_wait(p, -1);
        draw = e.kind == Y2_REDRAW;
        if (e.kind == Y2_END) return Y2_MUST_END;
        if (went_back(e)) return Y2_WENT_BACK;
        if (e.kind != Y2_PRESSED) continue;
        if (e.button == Y2_WHEEL_ON && first + shown < count) { first++; draw = true; }
        if (e.button == Y2_WHEEL_BACK && first > 0) { first--; draw = true; }
        if (e.button == Y2_SELECT) return 0;
    }
}

int y2_confirm(y2_program *p, const char *title, const char *text, const char *yes) { return y2_question(p, title, text, "Cancel", yes); }
int y2_question(y2_program *p, const char *title, const char *text, const char *no, const char *yes) {
    int row = y2_line_height(Y2_NORMAL) + 12, bottom = y2_height(p) - 2 * row - 8, width = y2_width(p) - 2 * EDGE;
    const char *answers[2] = {no, yes};
    for (int at = 0, draw = 1;;) {
        if (draw && y2i_reborn()) { y2i_draw_question(p, title, text, answers, at); y2_present(p); }
        else if (draw) {
            page(p, title);
            int y = TOP;
            for (const char *s = text; *s && y + row < bottom; y += y2_line_height(Y2_NORMAL)) {
                char part[512];
                size_t length = y2_text_fit(s, width, Y2_NORMAL);
                snprintf(part, sizeof(part), "%.*s", (int)length, s);
                y2_text(p, EDGE, y, part, y2_style.dim);
                s += length;
                if (*s == ' ' || *s == '\n') s++;
            }
            for (int i = 0; i < 2; i++) {
                if (i == at) y2_fill(p, EDGE - 12, bottom + i * row, width + 24, row - 2, y2_style.accent);
                line(p, EDGE, bottom + i * row + 5, answers[i], width, i == at ? y2_style.on_accent : y2_style.text, Y2_NORMAL);
            }
            y2_present(p);
        }
        y2_event e = y2_wait(p, -1);
        draw = e.kind == Y2_REDRAW;
        if (e.kind == Y2_END) return Y2_MUST_END;
        if (went_back(e)) return Y2_WENT_BACK;
        if (e.kind != Y2_PRESSED) continue;
        if (e.button == Y2_WHEEL_ON && at == 0) at = draw = 1;
        if (e.button == Y2_WHEEL_BACK && at == 1) { at = 0; draw = 1; }
        if (e.button == Y2_SELECT) return at;
    }
}

/* The keys, one character each; two pages, small letters and the rest. */
static const char *const keys[2] = {"abcdefghijklmnopqrstuvwxyz0123456789 .,-@/:_",
                                    "ABCDEFGHIJKLMNOPQRSTUVWXYZ!?&#%+=*()'\";~$<>"};
#define ACROSS 11
int y2_enter_text(y2_program *p, const char *title, char *text, size_t size) {
    int at = 0, which = 0, count = (int)strlen(keys[0]);
    for (bool draw = true;;) {
        if (draw && y2i_reborn()) { y2i_draw_keys(p, title, text, keys[which], count, ACROSS, at); y2_present(p); }
        else if (draw) {
            int cell = (y2_width(p) - 2 * EDGE) / ACROSS, top = TOP + 48, tall = 44;
            page(p, title);
            y2_fill(p, EDGE - 8, TOP - 4, y2_width(p) - 2 * EDGE + 16, 40, 0x232a31);
            const char *end = text;      /* its last part, where the writing goes on */
            while (y2_text_width(end, Y2_NORMAL) > y2_width(p) - 2 * EDGE - 8) do end++; while ((*end & 0xC0) == 0x80);
            int x = y2_text(p, EDGE, TOP, end, y2_style.text);
            y2_fill(p, x + 1, TOP + 2, 2, y2_line_height(Y2_NORMAL) - 4, y2_style.accent);
            for (int i = 0; i < count; i++) {
                char key[4] = {keys[which][i]};
                int kx = EDGE + i % ACROSS * cell, ky = top + i / ACROSS * tall;
                if (i == at) y2_fill(p, kx, ky, cell - 2, tall - 4, y2_style.accent);
                y2_text(p, kx + (cell - 2 - y2_text_width(*key == ' ' ? "□" : key, Y2_NORMAL)) / 2, ky + 5,
                        *key == ' ' ? "□" : key, i == at ? y2_style.on_accent : y2_style.text);
            }
            y2_text_sized(p, EDGE, y2_height(p) - 30, "Play: done    Previous: delete    Next: ABC !?", y2_style.dim, Y2_SMALL);
            y2_present(p);
        }
        y2_event e = y2_wait(p, -1);
        draw = e.kind == Y2_REDRAW;
        if (e.kind == Y2_END) return Y2_MUST_END;
        if (went_back(e)) return Y2_WENT_BACK;
        if (e.kind != Y2_PRESSED) continue;
        draw = true;
        size_t length = strlen(text);
        if (e.button == Y2_WHEEL_ON) at = (at + 1) % count;
        else if (e.button == Y2_WHEEL_BACK) at = (at + count - 1) % count;
        else if (e.button == Y2_NEXT) which = !which;
        else if (e.button == Y2_PLAY) return 0;
        else if (e.button == Y2_SELECT && length + 1 < size) { text[length] = keys[which][at]; text[length + 1] = 0; }
        else if (e.button == Y2_PREVIOUS && length) {
            while (length > 1 && (text[length - 1] & 0xC0) == 0x80) length--;
            text[length - 1] = 0;
        }
    }
}

void y2_size_text(int64_t bytes, char *text, size_t size) {
    static const char *const units[] = {"KB", "MB", "GB", "TB"};
    int unit = 0;
    int64_t tenths = bytes < 0 ? 0 : bytes / 100;            /* of a KB, as storages are sold */
    for (; tenths >= 9995 && unit < 3; unit++) tenths /= 1000;
    if (tenths >= 100 || !unit) snprintf(text, size, "%lld %s", (long long)(tenths + 5) / 10, units[unit]);
    else snprintf(text, size, "%lld.%lld %s", (long long)tenths / 10, (long long)tenths % 10, units[unit]);
}

int y2_choose_storage(y2_program *p, const char *title, char storage[12]) {
    for (;;) {
        y2_storage there[2];
        y2_item items[2] = {{0}};
        char notes[2][40];
        int count = y2_music_storages(p, there), start = 0;
        if (count < 1) {
            int said = y2_message(p, title, count ? y2_music_problem(errno) : "No storage available.");
            return said == Y2_MUST_END ? said : Y2_WENT_BACK;
        }
        for (int i = 0; i < count; i++) {
            char free[24];
            y2_size_text(there[i].free, free, sizeof(free));
            snprintf(notes[i], sizeof(notes[i]), "%s free", free);
            items[i] = (y2_item){.label = there[i].name, .note = there[i].problem ? "Not now" : notes[i]};
            if (!strcmp(there[i].id, storage)) start = i;
        }
        int at = y2_menu(p, title, items, count, start);
        if (at < 0) return at;
        if (!there[at].problem) { memcpy(storage, there[at].id, sizeof(there[at].id)); return 0; }
        if (y2_message(p, there[at].name, there[at].problem) == Y2_MUST_END) return Y2_MUST_END;
    }
}

void y2_working(y2_program *p, const char *text, int part) {
    if (y2i_reborn()) { y2i_draw_working(p, text, part); y2_present(p); return; }
    int middle = y2_height(p) / 2, width = y2_width(p) - 4 * EDGE;
    y2_fill(p, 0, 0, y2_width(p), y2_height(p), y2_style.background);
    int wide = y2_text_width(text, Y2_NORMAL), room = y2_width(p) - 2 * EDGE;
    line(p, wide > room ? EDGE : (y2_width(p) - wide) / 2, middle - 36, text, room, y2_style.text, Y2_NORMAL);
    if (part >= 0) {
        y2_fill(p, 2 * EDGE, middle + 12, width, 8, 0x232a31);
        y2_fill(p, 2 * EDGE, middle + 12, width * (part > 100 ? 100 : part) / 100, 8, y2_style.accent);
    }
    y2_present(p);
}

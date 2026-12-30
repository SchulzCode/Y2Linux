/* An example with the web: the headlines of an RSS feed. The address is kept. SPDX-License-Identifier: MIT */
#include "y2ui.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define STORIES 60
typedef struct { char title[256], text[2048]; } story;
static story stories[STORIES];
static char address[512] = "https://feeds.bbci.co.uk/news/world/rss.xml";

/* The text between <name> and </name> of `from`, up to `end`, without tags and with its signs. */
static void field(const char *from, const char *end, const char *name, char *to, size_t size) {
    static const struct { const char *code, *sign; } signs[] = {
        {"&amp;", "&"}, {"&lt;", "<"}, {"&gt;", ">"}, {"&quot;", "\""}, {"&apos;", "'"}, {"&#39;", "'"}, {"&nbsp;", " "}};
    char open[32], shut[32];
    size_t used = 0;
    to[0] = 0;
    snprintf(open, sizeof(open), "<%s>", name); snprintf(shut, sizeof(shut), "</%s>", name);
    const char *at = strstr(from, open), *stop = at ? strstr(at, shut) : NULL;
    if (!stop || stop > end) return;
    for (at += strlen(open); at < stop && used + 1 < size;) {
        if (!strncmp(at, "<![CDATA[", 9)) { at += 9; continue; }
        if (!strncmp(at, "]]>", 3)) { at += 3; continue; }
        if (*at == '<') { const char *closed = memchr(at, '>', (size_t)(stop - at)); at = closed ? closed + 1 : stop; continue; }
        const char *sign = NULL;
        for (size_t i = 0; *at == '&' && !sign && i < sizeof(signs) / sizeof(*signs); i++)
            if (!strncmp(at, signs[i].code, strlen(signs[i].code))) { sign = signs[i].sign; at += strlen(signs[i].code); }
        char c = sign ? *sign : *at++;
        if (c == '\n' || c == '\r' || c == '\t') c = ' ';
        if (c != ' ' || (used && to[used - 1] != ' ')) to[used++] = c;
    }
    to[used] = 0;
}
/* The stories, or -1 with what went wrong shown. */
static int load(y2_program *p) {
    char *body;
    int count = 0;
    y2_working(p, "Loading…", -1);
    int status = y2_fetch(p, address, &body, NULL);
    if (status != 200) { free(body); return -1; }
    for (const char *at = body; count < STORIES && (at = strstr(at, "<item")); count++) {
        const char *end = strstr(at, "</item>");
        if (!end) break;
        field(at, end, "title", stories[count].title, sizeof(stories->title));
        field(at, end, "description", stories[count].text, sizeof(stories->text));
        at = end;
    }
    free(body);
    return count;
}
int main(void) {
    y2_program *p = y2_open();
    if (!p) { perror("y2_open"); return 1; }
    char *saved = y2_load(p, "address", NULL);
    if (saved && *saved) snprintf(address, sizeof(address), "%s", saved);
    free(saved);
    static y2_item items[STORIES + 2];
    for (int at = 0, count = load(p); at != Y2_MUST_END;) {
        for (int i = 0; i < count; i++) items[i] = (y2_item){.label = stories[i].title};
        if (count < 0) at = y2_message(p, "News", "Couldn't load the feed. Check Wi-Fi and try again.");
        if (at == Y2_MUST_END) break;
        int rows = count < 0 ? 0 : count;
        items[rows] = (y2_item){.label = "Try again"};
        items[rows + 1] = (y2_item){.label = "Edit feed address"};
        at = y2_menu(p, "News", items, rows + 2, at < 0 ? 0 : at);
        if (at >= 0 && at < rows) {
            if (y2_message(p, stories[at].title, stories[at].text) == Y2_MUST_END) break;
        } else if (at == rows) { count = load(p); at = 0; }
        else if (at == rows + 1) {
            int done = y2_enter_text(p, "Feed address", address, sizeof(address));
            if (done == Y2_MUST_END) break;
            if (!done) { y2_save(p, "address", address, strlen(address)); count = load(p); at = 0; }
        }
    }
    y2_close(p);
    return 0;
}

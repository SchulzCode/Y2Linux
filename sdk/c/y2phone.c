/* The form on the phone: a web server for one page, for as long as its QR code is on the screen. SPDX-License-Identifier: MIT */
#ifndef _GNU_SOURCE
#define _GNU_SOURCE
#endif
#include "y2phone.h"
#include "qrcodegen.h"
#include "y2internal.h"
#include <arpa/inet.h>
#include <errno.h>
#include <fcntl.h>
#include <ifaddrs.h>
#include <net/if.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/random.h>
#include <sys/socket.h>
#include <unistd.h>

#define PORT 8080
#define CLIENTS 6                    /* browsers open connections they never use */
#define ASKED_MAX 8192
#define PATIENCE 10000
#define FIELDS 8

typedef struct { int fd; size_t used; int64_t since; char asked[ASKED_MAX]; } client;
typedef struct {
    const char *title;
    const y2_field *fields;
    int count, listening;
    char path[16];                   /* "/k3v9…": who doesn't know it gets nothing */
    client clients[CLIENTS];
} form;

/* ---- The page ---- */

static void put_safe(FILE *to, const char *text) {
    for (; *text; text++) {
        if (strchr("<>&\"'", *text)) fprintf(to, "&#%d;", *text);
        else fputc(*text, to);
    }
}
static const char head[] =
    "<!DOCTYPE html><html lang=en><meta charset=utf-8><meta name=viewport content='width=device-width,initial-scale=1'><style>"
    "body{font:17px system-ui,sans-serif;max-width:26em;margin:2em auto;padding:0 1.2em;background:#101418;color:#fff}"
    "label{display:block;margin:1.2em 0 .3em}input,button{box-sizing:border-box;width:100%;font:inherit;padding:.7em;border-radius:.5em;"
    "border:1px solid #3a444d;background:#232a31;color:#fff}button{margin-top:1.6em;background:#4fd1c5;color:#101418;border:0;font-weight:600}"
    "p{color:#8a949e}</style>";
static void put_page(const form *f, FILE *to, bool sent) {
    fprintf(to, "%s<title>", head); put_safe(to, f->title); fprintf(to, "</title><h1>"); put_safe(to, sent ? "Sent" : f->title); fprintf(to, "</h1>");
    if (sent) { fprintf(to, "<p>Look at your player. You can close this page."); return; }
    fprintf(to, "<form method=post autocomplete=off>");
    for (int i = 0; i < f->count; i++) {
        const y2_field *one = &f->fields[i];
        fprintf(to, "<label for=f%d>", i); put_safe(to, one->label);
        fprintf(to, "</label><input id=f%d name=f%d autocapitalize=none autocorrect=off spellcheck=false type=%s maxlength=%zu%s placeholder='",
                i, i, one->secret ? "password" : "text", one->size - 1, one->optional ? "" : " required");
        put_safe(to, one->example ? one->example : "");
        fprintf(to, "' value='"); put_safe(to, one->secret ? "" : one->text); fprintf(to, "'>");
    }
    fprintf(to, "<button>Send to player</button></form><p>This page comes from your player. What you write goes to it over your "
                "Wi-Fi without encryption, so use it only in a Wi-Fi you trust.");
}
static void answer(const form *f, client *c, const char *status, bool sent) {
    char *page = NULL;
    size_t size = 0;
    FILE *to = open_memstream(&page, &size);
    if (!to) return;
    fprintf(to, "HTTP/1.1 %s\r\nContent-Type: text/html; charset=utf-8\r\nCache-Control: no-store\r\nReferrer-Policy: no-referrer\r\n"
                "Connection: close\r\n\r\n", status);
    if (*status == '2') put_page(f, to, sent);
    fclose(to);
    /* A page is smaller than what the system takes at once. */
    if (page && send(c->fd, page, size, MSG_NOSIGNAL) != (ssize_t)size) perror("y2_phone_form: send");
    free(page);
}

/* ---- What the phone sends ---- */

static int digit(char c) { return c >= '0' && c <= '9' ? c - '0' : (c | 32) >= 'a' && (c | 32) <= 'f' ? (c | 32) - 'a' + 10 : -1; }
/* "a%20b+c" up to `end` into `text`; nothing that would begin a line. False when it doesn't fit. */
static bool take_text(const char *from, const char *end, char *text, size_t size) {
    size_t used = 0;
    while (from < end) {
        int c = (unsigned char)*from++;
        if (c == '+') c = ' ';
        else if (c == '%' && end - from >= 2 && digit(from[0]) >= 0 && digit(from[1]) >= 0) { c = digit(from[0]) * 16 + digit(from[1]); from += 2; }
        if (c < 32 || c == 127) continue;
        if (used + 1 >= size) return false;
        text[used++] = (char)c;
    }
    text[used] = 0;
    return true;
}
/* f0=…&f1=… into the fields, when all are there. */
static bool take_form(const form *f, const char *body) {
    unsigned had = 0;
    for (const char *at = body; *at;) {
        const char *end = strchrnul(at, '&'), *value = memchr(at, '=', (size_t)(end - at));
        int which = *at == 'f' ? digit(at[1]) : -1;
        if (value == at + 2 && which >= 0 && which < f->count) {
            const y2_field *one = &f->fields[which];
            if (!take_text(value + 1, end, one->text, one->size)) return false;
            if (*one->text || one->optional) had |= 1u << which;
        }
        at = *end ? end + 1 : end;
    }
    return had == (1u << f->count) - 1;
}
/* All of a request is there: answer it. True when it was the form, filled in. */
static bool serve(const form *f, client *c, const char *body) {
    size_t length = strlen(f->path);
    const char *path = strchr(c->asked, ' ');
    bool ours = path && !strncmp(path + 1, f->path, length) && path[1 + length] == ' ';
    bool post = !strncmp(c->asked, "POST ", 5);
    if (!ours) { answer(f, c, "404 Not Found", false); return false; }
    bool filled = post && take_form(f, body);
    answer(f, c, "200 OK", filled);
    return filled;
}
static void leave(client *c) {
    if (c->fd < 0) return;
    close(c->fd);
    explicit_bzero(c->asked, sizeof(c->asked));
    *c = (client){.fd = -1};
}
/* Read what came; true when the form is filled in. */
static bool hear(const form *f, client *c) {
    ssize_t got = recv(c->fd, c->asked + c->used, sizeof(c->asked) - 1 - c->used, 0);
    if (got < 0 && errno == EAGAIN) { if (y2_ms() - c->since > PATIENCE) leave(c); return false; }
    if (got <= 0) { leave(c); return false; }
    c->used += (size_t)got; c->asked[c->used] = 0;
    char *body = strstr(c->asked, "\r\n\r\n");
    if (!body) { if (c->used == sizeof(c->asked) - 1) leave(c); return false; }
    const char *told = strcasestr(c->asked, "\r\nContent-Length:");
    size_t length = told && told < body ? strtoul(told + 17, NULL, 10) : 0;
    body += 4;
    if (length >= sizeof(c->asked)) { leave(c); return false; }
    if (c->used - (size_t)(body - c->asked) < length) return false;
    bool filled = serve(f, c, body);
    leave(c);
    return filled;
}
static bool look(form *f) {
    int fd = accept4(f->listening, NULL, NULL, SOCK_CLOEXEC | SOCK_NONBLOCK);
    for (int i = 0; fd >= 0 && i < CLIENTS; i++)
        if (f->clients[i].fd < 0) { f->clients[i].fd = fd; f->clients[i].since = y2_ms(); fd = -1; }
    if (fd >= 0) close(fd);
    for (int i = 0; i < CLIENTS; i++)
        if (f->clients[i].fd >= 0 && hear(f, &f->clients[i])) return true;
    return false;
}

/* ---- The address and its QR code ---- */

/* The player's address in the Wi-Fi; on a PC any, else the PC itself. */
static bool own_address(char text[INET_ADDRSTRLEN]) {
    struct ifaddrs *all = NULL;
    int best = 0;
    if (getifaddrs(&all)) return false;
    for (const struct ifaddrs *one = all; one; one = one->ifa_next) {
        if (!one->ifa_addr || one->ifa_addr->sa_family != AF_INET || !(one->ifa_flags & IFF_UP)) continue;
        int good = !strncmp(one->ifa_name, "wl", 2) ? 3 : one->ifa_flags & IFF_LOOPBACK ? 1 : strncmp(one->ifa_name, "usb", 3) ? 2 : 0;
        if (good <= best) continue;
        best = good;
        inet_ntop(AF_INET, &((const struct sockaddr_in *)(const void *)one->ifa_addr)->sin_addr, text, INET_ADDRSTRLEN);
    }
    freeifaddrs(all);
#ifdef __arm__
    return best == 3;
#else
    return best > 0;
#endif
}
static bool open_form(form *f, char *address, size_t size) {
    static const char signs[] = "abcdefghijkmnpqrstuvwxyz23456789";
    char host[INET_ADDRSTRLEN];
    unsigned char random[sizeof(f->path) - 2];
    for (int i = 0; i < CLIENTS; i++) f->clients[i].fd = -1;
    if (!own_address(host) || getrandom(random, sizeof(random), 0) != (ssize_t)sizeof(random)) return false;
    f->path[0] = '/';
    for (size_t i = 0; i < sizeof(random); i++) f->path[i + 1] = signs[random[i] % 32];
    int on = 1;
    struct sockaddr_in at = {.sin_family = AF_INET, .sin_port = htons(PORT)};
    socklen_t length = sizeof(at);
    f->listening = socket(AF_INET, SOCK_STREAM | SOCK_CLOEXEC | SOCK_NONBLOCK, 0);
    if (f->listening < 0) return false;
    setsockopt(f->listening, SOL_SOCKET, SO_REUSEADDR, &on, sizeof(on));
    if (bind(f->listening, (const void *)&at, sizeof(at))) { at.sin_port = 0; if (bind(f->listening, (const void *)&at, sizeof(at))) return false; }
    if (listen(f->listening, CLIENTS) || getsockname(f->listening, (void *)&at, &length)) return false;
    snprintf(address, size, "http://%s:%d%s", host, ntohs(at.sin_port), f->path);
    return true;
}
static void draw_code(y2_program *p, const uint8_t *code, int left, int top, int dot) {
    int size = qrcodegen_getSize(code);
    for (int y = 0; y < size; y++)
        for (int x = 0; x < size; x++)
            if (qrcodegen_getModule(code, x, y)) y2_fill(p, left + x * dot, top + y * dot, dot, dot, 0);
}
static void draw(y2_program *p, const char *title, const char *address, const uint8_t *code) {
    int size = qrcodegen_getSize(code), dot = 224 / (size + 8), side = dot * (size + 8), left = (y2_width(p) - side) / 2, top = 52;
    if (y2i_reborn()) {
        dot = 192 / size;
        int x = y2i_draw_phone(p, title, address) - dot * size / 2, y = 56 + 108 - dot * size / 2;
        draw_code(p, code, x, y, dot);
        y2_present(p);
        return;
    }
    const char *const words[] = {address, "Scan with your phone, in the same Wi-Fi.", "Select: write here instead"};
    y2_fill(p, 0, 0, y2_width(p), y2_height(p), y2_style.background);
    y2_text(p, 24, 12, title, y2_style.text);
    y2_fill(p, left, top, side, side, 0xffffff);
    draw_code(p, code, left + 4 * dot, top + 4 * dot, dot);
    for (int i = 0; i < 3; i++)
        y2_text_sized(p, (y2_width(p) - y2_text_width(words[i], Y2_SMALL)) / 2, top + side + 4 + i * (y2_line_height(Y2_SMALL) + 1), words[i],
                      i ? y2_style.dim : y2_style.text, Y2_SMALL);
    y2_present(p);
}

static int wait_for_it(y2_program *p, form *f, const char *address, const uint8_t *code) {
    for (bool again = true;;) {
        if (again) draw(p, f->title, address, code);
        y2_event e = y2_wait(p, 40);
        again = e.kind == Y2_REDRAW;
        if (e.kind == Y2_END) return Y2_MUST_END;
        if (e.kind == Y2_MENU || (e.kind == Y2_RELEASED && e.button == Y2_BACK)) return Y2_WENT_BACK;
        if (e.kind == Y2_PRESSED && e.button == Y2_SELECT) return Y2_WRITE_HERE;
        if (look(f)) return 0;
    }
}
int y2_phone_form(y2_program *p, const char *title, const y2_field *fields, int count) {
    static uint8_t code[qrcodegen_BUFFER_LEN_FOR_VERSION(6)], work[qrcodegen_BUFFER_LEN_FOR_VERSION(6)];
    char address[80];
    int said = Y2_NO_WIFI;
    form *f = calloc(1, sizeof(*f));
    if (!f || count < 1 || count > FIELDS || !y2i_online(p)) { free(f); return Y2_NO_WIFI; }
    *f = (form){.title = title, .fields = fields, .count = count, .listening = -1};
    if (open_form(f, address, sizeof(address))
        && qrcodegen_encodeText(address, work, code, qrcodegen_Ecc_MEDIUM, 1, 6, qrcodegen_Mask_AUTO, true)) {
        y2i_phone_address(address);
        y2_keep_awake(p, true);          /* asleep, the page would not open */
        said = wait_for_it(p, f, address, code);
        y2_keep_awake(p, false);
    }
    for (int i = 0; i < CLIENTS; i++) leave(&f->clients[i]);
    if (f->listening >= 0) close(f->listening);
    free(f);
    return said;
}

/* Talking to a Subsonic server: https://opensubsonic.netlify.app. SPDX-License-Identifier: MIT */
#ifndef _GNU_SOURCE
#define _GNU_SOURCE
#endif
#include "server.h"
#include "md5.h"
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/random.h>

#define ALWAYS "v=1.16.1&c=y2-music-sync&f=json"

bool server_load(y2_program *p, server *s) {
    char *saved = y2_load(p, "server", NULL);
    *s = (server){0};
    bool good = saved && sscanf(saved, "%299[^\n]\n%399[^\n]\n%99[^\n]", s->url, s->login, s->user) >= 2;
    free(saved);
    return good;
}
void server_save(y2_program *p, const server *s) {
    char text[sizeof(server) + 3];
    y2_save(p, "server", text, (size_t)snprintf(text, sizeof(text), "%s\n%s\n%s", s->url, s->login, s->user));
}

void server_login(server *s, const char *url, const char *user, const char *secret) {
    uint8_t random[8] = {0};
    char salt[17], token[33], *name = y2_url_text(*user ? user : secret);
    snprintf(s->url, sizeof(s->url), "%s", url);
    for (size_t n = strlen(s->url); n && (s->url[n - 1] == '/' || s->url[n - 1] == ' ');) s->url[--n] = 0;
    snprintf(s->user, sizeof(s->user), "%s", user);
    if (getrandom(random, sizeof(random), 0) < 0) perror("getrandom");
    for (int i = 0; i < 8; i++) snprintf(salt + 2 * i, 3, "%02x", random[i]);
    /* The password goes nowhere, not into a file either: the server compares this. */
    md5(token, (const char *const[]){secret, salt, NULL});
    if (*user) snprintf(s->login, sizeof(s->login), "u=%s&t=%s&s=%s", name ? name : "", token, salt);
    else snprintf(s->login, sizeof(s->login), "apiKey=%s", name ? name : "");
    free(name);
}

char *server_address(const server *s, const char *what, const char *id, const char *more) {
    char *address = NULL, *coded = y2_url_text(id);
    if (coded && asprintf(&address, "%s/rest/%s.view?%s&" ALWAYS "%s%s%s", s->url, what, s->login, *id ? "&id=" : "", coded, more) < 0)
        address = NULL;
    free(coded);
    return address;
}
const y2_json *server_ask(y2_program *p, const server *s, const char *what, const char *more, y2_json **held, const char **problem) {
    static char said[200];
    char *address = server_address(s, what, "", more), *body = NULL;
    *held = NULL;
    *problem = "The server did not answer. Is Wi-Fi on, and is the address right?";
    if (!address) return NULL;
    int status = y2_fetch(p, address, &body, NULL);
    free(address);
    if (status < 0) return NULL;
    *held = y2_json_read(body);
    free(body);
    const y2_json *answer = y2_json_at(*held, "subsonic-response");
    if (!strcmp(y2_json_text(answer, "status"), "ok")) { *problem = NULL; return answer; }
    int code = (int)y2_json_number(answer, "error.code");
    if (!answer) *problem = "There is a server, but it is not a Subsonic one at this address.";
    else if (code == 40 || code == 44) *problem = "The server does not know this user and password.";
    else if (code == 41 || code == 42)
        *problem = "This server wants an API key: leave the user empty and write the key as the password.";
    else {
        const char *words = y2_json_text(answer, "error.message");
        snprintf(said, sizeof(said), "The server says: %s", *words ? words : "it can't do that.");
        *problem = said;
    }
    return NULL;
}

const char *server_try(y2_program *p, server *s) {
    static const struct { const char *before, *after; } ways[] = {{"https://", ""}, {"http://", ""}, {"http://", ":4533"}};
    char written[sizeof(s->url)];
    const char *problem = NULL;
    snprintf(written, sizeof(written), "%s", s->url);
    for (size_t i = 0; i < sizeof(ways) / sizeof(*ways); i++) {
        y2_json *held;
        bool whole = strstr(written, "://");
        if (!whole && *ways[i].after && strchr(written, ':')) break;         /* it has a port */
        if (!whole && (size_t)snprintf(s->url, sizeof(s->url), "%s%s%s", ways[i].before, written, ways[i].after) >= sizeof(s->url)) break;
        bool good = server_ask(p, s, "ping", "", &held, &problem);
        bool right = good || y2_json_at(held, "subsonic-response");         /* a no is an answer too */
        y2_json_free(held);
        if (good) return NULL;
        if (right || whole) return problem;
    }
    snprintf(s->url, sizeof(s->url), "%s", written);
    return problem;
}

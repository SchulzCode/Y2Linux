/* A music server that speaks the Subsonic or OpenSubsonic API: Navidrome, Gonic, Airsonic, Ampache, Nextcloud Music …
 * To sync with another kind of server, this pair of files is what you replace. SPDX-License-Identifier: MIT */
#ifndef SERVER_H
#define SERVER_H
#include "y2json.h"
#include "y2program.h"

typedef struct {
    char url[300];                   /* https://music.example.org, no / at the end */
    char user[100];                  /* to show, "" with an API key */
    char login[400];                 /* what proves who asks, ready for an address; never the password itself */
} server;

/* The one saved last, or false. */
bool server_load(y2_program *, server *);
void server_save(y2_program *, const server *);
/* Fill `to` from what the owner wrote; `secret` is a password, or an API key when there is no user. */
void server_login(server *to, const char *url, const char *user, const char *secret);
/* Try to log in; an address without http:// is tried in the usual ways. NULL when it worked, or what to tell the owner. */
const char *server_try(y2_program *, server *);

/* Ask for `what` ("getPlaylist") with `more` ("&id=1", or ""). The answer inside "subsonic-response", part of `*held`, which
 * y2_json_free() ends; or NULL, and `*problem` says why. */
const y2_json *server_ask(y2_program *, const server *, const char *what, const char *more, y2_json **held, const char **problem);
/* The address of a file, to free(). */
char *server_address(const server *, const char *what, const char *id, const char *more);
#endif

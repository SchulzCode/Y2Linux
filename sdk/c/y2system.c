/* Files, sound and the web. libasound and libcurl are the player's own, opened when they are needed, so an app
 * builds without their headers. SPDX-License-Identifier: MIT */
#define _GNU_SOURCE
#include "y2internal.h"
#include <dirent.h>
#include <dlfcn.h>
#include <errno.h>
#include <sys/socket.h>
#include <poll.h>
#include <netinet/in.h>
#include <arpa/inet.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>

int64_t y2_ms(void) {
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return (int64_t)t.tv_sec * 1000 + t.tv_nsec / 1000000;
}

/* ---- Reading a file whole ---- */

#define FILE_MAX (32u << 20)
char *y2_read(int fd, size_t *size) {
    size_t used = 0, room = 65536;
    char *data = fd < 0 ? NULL : malloc(room);
    if (fd < 0) return NULL;
    while (data) {
        ssize_t n = read(fd, data + used, room - used - 1);
        if (n < 0 && errno == EINTR) continue;
        if (n == 0) { data[used] = 0; break; }
        if (n > 0) used += (size_t)n;
        if (n > 0 && used + 1 < room) continue;
        if (n > 0 && room > FILE_MAX) errno = EFBIG;
        char *more = n > 0 && room <= FILE_MAX ? realloc(data, room *= 2) : NULL;
        if (!more) free(data);
        data = more;
    }
    int error = errno;
    close(fd);
    errno = error;
    if (data && size) *size = used;
    return data;
}
char *y2_asset(const char *name, size_t *size) {
    char path[512];
    if ((size_t)snprintf(path, sizeof(path), "assets/%s", name) >= sizeof(path)) { errno = ENAMETOOLONG; return NULL; }
    return y2_read(open(path, O_RDONLY | O_CLOEXEC), size);
}

/* ---- The app's own files ---- */

static int own_path(const char *name, const char *ending, char *path, size_t size) {
    const char *folder = getenv("Y2_PROGRAM_DATA");
    if (!folder || !*name || *name == '.' || strchr(name, '/')) { errno = EINVAL; return -1; }
    if ((size_t)snprintf(path, size, "%s/%s%s", folder, name, ending) >= size) { errno = ENAMETOOLONG; return -1; }
    return 0;
}
int y2_save(y2_program *p, const char *name, const void *data, size_t size) {
    (void)p;
    char path[512], new[512];
    if (own_path(name, "", path, sizeof(path)) || own_path(name, ".new", new, sizeof(new))) return -1;
    int fd = open(new, O_WRONLY | O_CREAT | O_TRUNC | O_CLOEXEC, 0600);
    if (fd < 0) return -1;
    const char *from = data;
    while (size) {
        ssize_t n = write(fd, from, size);
        if (n < 0 && errno == EINTR) continue;
        if (n <= 0) goto fail;
        from += n; size -= (size_t)n;
    }
    if (fsync(fd)) goto fail;
    close(fd);
    return rename(new, path);
fail:;
    int error = errno;
    close(fd); unlink(new);
    errno = error;
    return -1;
}
char *y2_load(y2_program *p, const char *name, size_t *size) {
    (void)p;
    char path[512];
    struct stat found;
    if (own_path(name, "", path, sizeof(path))) return NULL;
    int fd = open(path, O_RDONLY | O_CLOEXEC);
    if (fd < 0) return NULL;
    char *data = NULL;
    size_t used = 0;
    if (!fstat(fd, &found) && (data = malloc((size_t)found.st_size + 1))) {
        ssize_t n;
        while (used < (size_t)found.st_size && (n = read(fd, data + used, (size_t)found.st_size - used)) != 0) {
            if (n < 0 && errno == EINTR) continue;
            if (n < 0) { free(data); close(fd); return NULL; }
            used += (size_t)n;
        }
        data[used] = 0;
        if (size) *size = used;
    }
    close(fd);
    return data;
}

/* ---- Awake ---- */

static void awake(y2_program *p, bool *who, bool on) {
    bool before = p->awake_app || p->awake_sound;
    *who = on;
    if (before != (p->awake_app || p->awake_sound)) y2i_awake(p, !before);
}
void y2_keep_awake(y2_program *p, bool on) { awake(p, &p->awake_app, on); }
void y2_keep_lit(y2_program *p, bool on) {
    if (p->keep_lit == on) return;
    p->keep_lit = on;
    y2i_lit(p, on);
}

/* ---- The storages ---- */

int y2_open_file(y2_program *p, const char *name) {
    int fd = y2i_storage(p, name);
    struct stat found;
    if (fd >= 0 && (fstat(fd, &found) || !S_ISREG(found.st_mode))) { close(fd); errno = EISDIR; return -1; }
    return fd;
}
static int by_name(const void *a, const void *b) {
    const y2_entry *x = a, *y = b;
    return x->folder != y->folder ? (int)y->folder - (int)x->folder : strcasecmp(x->name, y->name);
}
int y2_list(y2_program *p, const char *name, y2_entry **entries) {
    *entries = NULL;
    int fd = y2i_storage(p, name);
    if (fd < 0) return -1;
    DIR *folder = fdopendir(fd);
    if (!folder) { close(fd); return -1; }
    int count = 0, room = 0;
    y2_entry *all = NULL;
    for (struct dirent *e; (e = readdir(folder));) {
        if (*e->d_name == '.' || (e->d_type != DT_DIR && e->d_type != DT_REG)) continue;
        if (count == room) {
            y2_entry *more = realloc(all, (size_t)(room = room ? room * 2 : 32) * sizeof(*all));
            if (!more) { free(all); closedir(folder); return -1; }
            all = more;
        }
        snprintf(all[count].name, sizeof(all->name), "%s", e->d_name);
        all[count++].folder = e->d_type == DT_DIR;
    }
    closedir(folder);
    if (count) qsort(all, (size_t)count, sizeof(*all), by_name);
    *entries = all;
    return count;
}

/* ---- Sound ---- */

static void *library(const char *name) {
    void *found = dlopen(name, RTLD_NOW | RTLD_LOCAL);
    if (!found) { fprintf(stderr, "%s\n", dlerror()); errno = ENOSYS; }
    return found;
}
/* A function of `from`, whatever its type. */
static bool find(void *from, const char *name, void *function) {
    void *symbol = dlsym(from, name);
    memcpy(function, &symbol, sizeof(symbol));
    return symbol != NULL;
}
#define VOICES 16
typedef struct { const int16_t *samples; int id, frames, at, left, right, wait; bool loop; } voice;   /* id 0: free */
struct y2_sound {
    y2_program *p;
    void *pcm, *alsa;
    int channels, rate, output, until_asked;
    bool silent;                     /* no real output: the clock takes the frames */
    int64_t since, written, mixed;
    voice voices[VOICES];
    int last_id, size;               /* frames the output holds */
    long (*avail)(void *);
    int (*state)(void *), (*begin)(void *);
    long (*writei)(void *, const void *, unsigned long);
    int (*recover)(void *, int, int), (*drop)(void *), (*shut)(void *);
};
y2_sound *y2_sound_open(y2_program *p, int rate, int channels) {
    if (rate < 8000 || rate > 192000 || channels < 1 || channels > 2) { errno = EINVAL; return NULL; }
    y2_sound *s = calloc(1, sizeof(*s));
    if (!s) return NULL;
    int (*start)(void **, const char *, int, int);
    int (*set)(void *, int, int, unsigned, unsigned, int, unsigned);
    int (*sizes)(void *, unsigned long *, unsigned long *);
    unsigned long holds = 0, step = 0;
    s->p = p; s->channels = channels; s->rate = rate; s->until_asked = rate * 2;
    s->output = y2i_output(p);
    s->silent = !strcmp(y2i_sound_device, "null");
    s->since = y2_ms();
    if (s->output < 0) goto fail;
    if (s->silent) return s;
    s->alsa = library("libasound.so.2");
    if (!s->alsa || !find(s->alsa, "snd_pcm_open", &start) || !find(s->alsa, "snd_pcm_set_params", &set)
        || !find(s->alsa, "snd_pcm_writei", &s->writei) || !find(s->alsa, "snd_pcm_recover", &s->recover)
        || !find(s->alsa, "snd_pcm_avail", &s->avail) || !find(s->alsa, "snd_pcm_state", &s->state)
        || !find(s->alsa, "snd_pcm_start", &s->begin) || !find(s->alsa, "snd_pcm_get_params", &sizes)
        || !find(s->alsa, "snd_pcm_drop", &s->drop) || !find(s->alsa, "snd_pcm_close", &s->shut)) goto fail;
    int error = start(&s->pcm, y2i_sound_device, 0 /* playback */, 1 /* not blocking */);
    if (error < 0) { s->pcm = NULL; errno = -error; goto fail; }
    /* S16_LE, interleaved, converted if the DAC has another rate, 0.2 s. */
    error = set(s->pcm, 2, 3, 2, (unsigned)rate, 1, 200000);
    if (error >= 0) error = sizes(s->pcm, &holds, &step);
    if (error < 0) { errno = -error; goto fail; }
    s->size = (int)holds;
    awake(p, &p->awake_sound, true);
    return s;
fail:;
    int why = errno;
    if (s->pcm) s->shut(s->pcm);
    if (s->output > 0) y2i_output_off(p);
    if (s->alsa) dlclose(s->alsa);
    free(s);
    errno = why;
    return NULL;
}
int y2_sound_write(y2_sound *s, const int16_t *samples, int frames) {
    int16_t out[2 * 512];
    int done = 0;
    if (s->until_asked <= 0) {
        s->until_asked = s->rate * 2;
        int now = y2i_output(s->p);
        /* Headphones pulled out: nobody wants the rest on the speaker. */
        if (now < 0 || (s->output == 1 && now == 2)) { errno = ENODEV; return -1; }
        s->output = now;
    }
    if (s->silent) {
        int64_t room = (y2_ms() - s->since + 200) * s->rate / 1000 - s->written;
        done = room < 0 ? 0 : room < frames ? (int)room : frames;
        s->written += done;
        return done;
    }
    while (done < frames) {
        int part = frames - done < 512 ? frames - done : 512;
        for (int i = 0; i < part; i++) {
            const int16_t *frame = samples + (done + i) * s->channels;
            int left = frame[0], right = frame[s->channels - 1];
            if (s->output == 2) left = right = (left + right) / 2;   /* it plays the left one alone */
            out[2 * i] = (int16_t)left; out[2 * i + 1] = (int16_t)right;
        }
        long n = s->writei(s->pcm, out, (unsigned long)part);
        if (n == -EAGAIN) break;
        if (n < 0 && s->recover(s->pcm, (int)n, 1) < 0) { errno = (int)-n; return -1; }
        if (n > 0) { done += (int)n; s->until_asked -= (int)n; }
        if (n >= 0 && n < part) break;
    }
    return done;
}
void y2_sound_close(y2_sound *s) {
    if (!s) return;
    if (s->silent) { free(s); return; }
    s->drop(s->pcm);
    s->shut(s->pcm);
    y2i_output_off(s->p);
    awake(s->p, &s->p->awake_sound, false);
    dlclose(s->alsa);
    free(s);
}
int y2_volume(y2_program *p, int steps) { return y2i_volume(p, steps); }

/* ---- Sounds over one another ---- */

static int loudness(int level) { return level < 0 ? 0 : level > 100 ? 100 : level; }
int y2_play(y2_sound *s, const int16_t *samples, int frames, bool loop, int left, int right) {
    return y2_play_in(s, 0, samples, frames, loop, left, right);
}
int y2_play_in(y2_sound *s, int delay, const int16_t *samples, int frames, bool loop, int left, int right) {
    for (int i = 0; i < VOICES && frames > 0; i++) {
        if (s->voices[i].id) continue;
        s->last_id = s->last_id % 1000000 + 1;
        s->voices[i] = (voice){.samples = samples, .id = s->last_id, .frames = frames, .loop = loop, .wait = delay > 0 ? delay : 0,
                               .left = loudness(left), .right = loudness(right)};
        return s->last_id;
    }
    return 0;
}
static voice *playing(y2_sound *s, int id) {
    for (int i = 0; i < VOICES; i++)
        if (id && s->voices[i].id == id) return &s->voices[i];
    return NULL;
}
bool y2_play_level(y2_sound *s, int id, int left, int right) {
    voice *v = playing(s, id);
    if (v) { v->left = loudness(left); v->right = loudness(right); }
    return v != NULL;
}
void y2_play_stop(y2_sound *s, int id) {
    voice *v = playing(s, id);
    if (v) v->id = 0;
}
static int16_t limited(int value) { return (int16_t)(value < -32768 ? -32768 : value > 32767 ? 32767 : value); }
/* The next `frames` of all voices together, as the output's channels. */
static void mixed(y2_sound *s, int16_t *out, int frames) {
    for (int i = 0; i < frames; i++) {
        int left = 0, right = 0;
        for (voice *v = s->voices; v < s->voices + VOICES; v++) {
            if (!v->id || (v->wait && v->wait--)) continue;
            left += v->samples[v->at] * v->left / 100;
            right += v->samples[v->at] * v->right / 100;
            if (++v->at < v->frames) continue;
            v->at = 0;
            if (!v->loop) v->id = 0;
        }
        if (s->channels == 1) out[i] = limited((left + right) / 2);
        else { out[2 * i] = limited(left); out[2 * i + 1] = limited(right); }
    }
    s->mixed += frames;
}
/* It would begin by itself only when it is full. */
static void begin(y2_sound *s) {
    enum { PREPARED = 2 };
    if (!s->silent && s->state(s->pcm) == PREPARED) s->begin(s->pcm);
}
/* Frames given and not heard yet; after a gap the output is made ready again. */
static int waiting(y2_sound *s) {
    if (s->silent) {
        int64_t heard = (y2_ms() - s->since) * s->rate / 1000;
        if (s->written < heard) s->written = heard;
        return (int)(s->written - heard);
    }
    long room = s->avail(s->pcm);
    if (room < 0) {
        if (s->recover(s->pcm, (int)room, 1) < 0) { errno = (int)-room; return -1; }
        return 0;
    }
    return room > s->size ? 0 : s->size - (int)room;
}
int y2_sound_waiting(y2_sound *s) {
    int frames = waiting(s);
    if (frames > 0) begin(s);
    return frames;
}
int64_t y2_play_clock(const y2_sound *s) { return s->mixed; }
int y2_play_on(y2_sound *s) {
    enum { PART = 256, AHEAD_MS = 80 };
    int16_t part[2 * PART];
    int left = waiting(s);
    if (left < 0) return -1;
    for (left = s->rate * AHEAD_MS / 1000 - left; left > 0; left -= PART) {
        mixed(s, part, PART);
        int took = y2_sound_write(s, part, PART);
        if (took < 0) return -1;
        if (took < PART) break;
    }
    begin(s);
    int count = 0;
    for (int i = 0; i < VOICES; i++) count += s->voices[i].id != 0;
    return count;
}

/* ---- The web ---- */

#define BODY_MAX (8u << 20)
enum { CONTENT_TYPE = 0x100012, CONTENT_LENGTH = 0x60000F, RESPONSE_CODE = 0x200002 };   /* <curl/curl.h> */
typedef struct {
    y2i_answer *answer;
    void *ask;
    int (*info)(void *, int, ...);
    bool begun;
    int error;                       /* why it was stopped here, or 0 */
} transfer;
static void begin_answer(transfer *t) {
    const char *type = NULL;
    t->begun = true;
    t->answer->length = -1;
    t->info(t->ask, RESPONSE_CODE, &t->answer->status);
    t->info(t->ask, CONTENT_LENGTH, &t->answer->length);
    if (!t->info(t->ask, CONTENT_TYPE, &type) && type) snprintf(t->answer->type, sizeof(t->answer->type), "%s", type);
}
static size_t hand_on(char *part, size_t one, size_t count, void *to) {
    transfer *t = to;
    size_t size = one * count;
    if (!t->begun) begin_answer(t);
    errno = 0;
    if (!size || t->answer->take(t->answer->with, part, size)) return size;
    t->error = errno ? errno : EIO;
    return 0;
}
static int go_on(void *with, int64_t all, int64_t have, int64_t c, int64_t d) {
    (void)c; (void)d;
    transfer *t = with;
    if (!y2i_ended && (!t->answer->go_on || t->answer->go_on(t->answer->with, have, all))) return 0;
    t->error = ECANCELED;
    return 1;
}
char *y2_url_text(const char *text) {
    char *out = malloc(3 * strlen(text) + 1), *to = out;
    if (!out) return NULL;
    for (const unsigned char *s = (const unsigned char *)text; *s; s++) {
        bool plain = (*s >= '0' && *s <= '9') || ((*s | 32) >= 'a' && (*s | 32) <= 'z') || strchr("-._~", *s);
        to += sprintf(to, plain ? "%c" : "%%%02X", *s);
    }
    *to = 0;
    return out;
}
/* Nothing in a header or method may begin another line. */
static bool one_line(const char *text) { return !strpbrk(text, "\r\n"); }

int y2i_web(y2_program *p, const char *url, const y2_ask *with, y2i_answer *answer) {
    /* <curl/curl.h> */
    enum { WRITEDATA = 10001, URL = 10002, USERAGENT = 10018, ACCEPT_ENCODING = 10102, WRITEFUNCTION = 20011,
           POSTFIELDS = 10015, HTTPHEADER = 10023, CUSTOMREQUEST = 10036, NOBODY = 44, POST = 47, POSTFIELDSIZE = 60, LOW_SPEED_LIMIT = 19, LOW_SPEED_TIME = 20, NOPROGRESS = 43, FOLLOWLOCATION = 52, MAXREDIRS = 68,
           CONNECTTIMEOUT = 78, NOSIGNAL = 99, XFERINFODATA = 10057, XFERINFOFUNCTION = 20219, PROTOCOLS_STR = 10318,
           REDIR_PROTOCOLS_STR = 10319 };
    static void *curl;
    void *(*init)(void);
    int (*set)(void *, int, ...), (*perform)(void *);
    void (*cleanup)(void *), (*forget)(void *);
    void *(*add)(void *, const char *), *headers = NULL;
    const char *(*words)(int);
    transfer t = {.answer = answer};
    for (const char *const *h = with ? with->headers : NULL; h && *h; h++)
        if (!one_line(*h)) { errno = EINVAL; return -1; }
    if (with && ((with->method && !one_line(with->method)) || with->size > BODY_MAX)) { errno = EINVAL; return -1; }
    if (!y2i_online(p)) { errno = EACCES; return -1; }
    if (!curl) curl = library("libcurl.so.4");
    if (!curl || !find(curl, "curl_easy_init", &init) || !find(curl, "curl_easy_setopt", &set)
        || !find(curl, "curl_easy_perform", &perform) || !find(curl, "curl_easy_getinfo", &t.info)
        || !find(curl, "curl_slist_append", &add) || !find(curl, "curl_slist_free_all", &forget)
        || !find(curl, "curl_easy_cleanup", &cleanup) || !find(curl, "curl_easy_strerror", &words)) return -1;
    void *ask = t.ask = init();
    if (!ask) { errno = ENOMEM; return -1; }
    set(ask, URL, url); set(ask, USERAGENT, "Y2Linux-app"); set(ask, ACCEPT_ENCODING, "");
    set(ask, PROTOCOLS_STR, "http,https"); set(ask, REDIR_PROTOCOLS_STR, "http,https");
    if (with) {
        for (const char *const *h = with->headers; h && *h; h++) {
            void *more = add(headers, *h);
            if (!more) { forget(headers); cleanup(ask); errno = ENOMEM; return -1; }
            headers = more;
        }
        if (headers) set(ask, HTTPHEADER, headers);
        if (with->data) { set(ask, POST, 1L); set(ask, POSTFIELDS, with->data); set(ask, POSTFIELDSIZE, (long)with->size); }
        if (with->method && !strcmp(with->method, "HEAD")) set(ask, NOBODY, 1L);
        else if (with->method) set(ask, CUSTOMREQUEST, with->method);
    }
    /* What an app sends goes to the address it named and to no other. */
    set(ask, FOLLOWLOCATION, with ? 0L : 1L); set(ask, MAXREDIRS, 5L); set(ask, NOSIGNAL, 1L);
    set(ask, CONNECTTIMEOUT, 8L); set(ask, LOW_SPEED_LIMIT, 1L); set(ask, LOW_SPEED_TIME, answer->patience ? answer->patience : 20L);
    set(ask, WRITEFUNCTION, hand_on); set(ask, WRITEDATA, &t);
    set(ask, NOPROGRESS, 0L); set(ask, XFERINFOFUNCTION, go_on); set(ask, XFERINFODATA, &t);
    int failed = perform(ask);
    if (failed && !t.error) fprintf(stderr, "y2_fetch: %s\n", words(failed));
    if (!failed && !t.begun) begin_answer(&t);
    cleanup(ask);
    if (headers) forget(headers);
    if (failed) { errno = t.error ? t.error : EIO; return -1; }
    return (int)answer->status;
}

struct body { char *data; size_t used, room; };
static bool keep_body(void *to, const char *part, size_t size) {
    struct body *body = to;
    if (size > BODY_MAX - body->used) { errno = EIO; return false; }
    if (body->used + size + 1 > body->room) {
        size_t room = (body->used + size + 1) * 2;
        char *more = realloc(body->data, room);
        if (!more) return false;
        body->data = more; body->room = room;
    }
    memcpy(body->data + body->used, part, size);
    body->used += size; body->data[body->used] = 0;
    return true;
}
int y2_fetch(y2_program *p, const char *url, char **body, size_t *size) { return y2_request(p, url, NULL, body, size); }
int y2_request(y2_program *p, const char *url, const y2_ask *with, char **body, size_t *size) {
    struct body got = {0};
    y2i_answer answer = {.take = keep_body, .with = &got};
    *body = NULL;
    if (size) *size = 0;
    int status = y2i_web(p, url, with, &answer);
    if (status < 0) { int error = errno; free(got.data); errno = error; return -1; }
    *body = got.data ? got.data : calloc(1, 1);
    if (size) *size = got.used;
    return status;
}

/* ---- The home network ---- */

int y2_ask_nearby(y2_program *p, int port, const char *question, int ms,
                  bool (*take)(void *with, const char *from, const char *answer), void *with) {
    struct sockaddr_in to = {.sin_family = AF_INET, .sin_port = htons((uint16_t)port), .sin_addr.s_addr = htonl(INADDR_BROADCAST)};
    int count = 0, asked = 0, on = 1;
    bool more = true;
    if (!y2i_online(p)) { errno = EACCES; return -1; }
    int fd = socket(AF_INET, SOCK_DGRAM | SOCK_CLOEXEC, 0);
    if (fd < 0) return -1;
    setsockopt(fd, SOL_SOCKET, SO_BROADCAST, &on, sizeof(on));
    y2i_nearby(&to);
    for (int64_t began = y2_ms(); more && y2_ms() - began < ms;) {
        /* Twice: one of them may get lost in the air. */
        if (asked < 1 || (asked < 2 && y2_ms() - began > ms / 2)) {
            sendto(fd, question, strlen(question), 0, (const void *)&to, sizeof(to));
            asked++;
        }
        struct pollfd ready = {.fd = fd, .events = POLLIN};
        if (poll(&ready, 1, 100) < 1) continue;
        char text[2048], host[INET_ADDRSTRLEN];
        struct sockaddr_in from;
        socklen_t length = sizeof(from);
        ssize_t size = recvfrom(fd, text, sizeof(text) - 1, 0, (void *)&from, &length);
        if (size < 1 || !inet_ntop(AF_INET, &from.sin_addr, host, sizeof(host))) continue;
        text[size] = 0;
        count++;
        more = take(with, host, text);
    }
    close(fd);
    return count;
}

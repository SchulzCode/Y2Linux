/* The player's side: the screen (the kernel's display interface, no library), the buttons, the session.
 * SPDX-License-Identifier: MIT */
#define _GNU_SOURCE
#include "y2internal.h"
#include "y2json.h"
#include <drm/drm.h>
#include <drm/drm_mode.h>
#include <errno.h>
#include <fcntl.h>
#include <netinet/in.h>
#include <linux/input.h>
#include <poll.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <sys/mman.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <time.h>
#include <unistd.h>

#define DEVICES 8
#define LIT_AGAIN 30000              /* ms; the session waits 90 s for it */
#define ITEMS 8                      /* connectors, encoders and modes looked at */
typedef struct { uint32_t handle, fb, pitch; size_t size; uint8_t *pixels; } buffer;
typedef struct {
    y2_program p;                    /* first: a y2_program * is this struct */
    int card, session, buttons[DEVICES], button_count, motor, effect;
    uint32_t connector, crtc;
    struct drm_mode_modeinfo mode;
    buffer buffers[2];
    int shown;                       /* the buffer on the screen */
    int64_t lit_said;                /* when the session last heard that the screen has to stay on */
    bool set, ready, menu;            /* menu: Power was held, the app has yet to hear it */
    char line[512];
    size_t used;
} player;

volatile int y2i_ended;
const char *const y2i_sound_device = "plughw:0,0";
static void end(int signal) { (void)signal; y2i_ended = 1; }


/* ---- The session ---- */

static int connect_session(void) {
    const char *path = getenv("Y2_SESSION_SOCKET");
    struct sockaddr_un address = {.sun_family = AF_UNIX};
    if (!path || strlen(path) >= sizeof(address.sun_path)) return -1;
    strcpy(address.sun_path, path);
    int fd = socket(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC, 0);
    if (fd >= 0 && connect(fd, (struct sockaddr *)&address, sizeof(address))) { close(fd); fd = -1; }
    return fd;
}
static void say(player *y, const char *line) {
    if (y->session >= 0 && send(y->session, line, strlen(line), MSG_NOSIGNAL) < 0) {
        close(y->session); y->session = -1;
    }
}
/* Ask on a connection of its own and read the one line of answer; a descriptor that came with it, or -1.
 * Nothing is asked once the program has to end: the session waits for that, and would kill it before it answers. */
static int ask(const char *question, char *answer, size_t size) {
    int fd = y2i_ended ? -1 : connect_session(), came = -1;
    int64_t until = y2_ms() + 10000;
    size_t used = 0;
    answer[0] = 0;
    if (fd < 0) return -1;
    struct timeval limit = {.tv_usec = 200000};
    setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, &limit, sizeof(limit));
    if (send(fd, question, strlen(question), MSG_NOSIGNAL) < 0) { close(fd); return -1; }
    while (used + 1 < size && !strchr(answer, '\n')) {
        union { char bytes[CMSG_SPACE(sizeof(int))]; struct cmsghdr align; } extra;
        struct iovec part = {.iov_base = answer + used, .iov_len = size - 1 - used};
        struct msghdr message = {.msg_iov = &part, .msg_iovlen = 1, .msg_control = extra.bytes,
                                 .msg_controllen = sizeof(extra.bytes)};
        ssize_t n = recvmsg(fd, &message, MSG_CMSG_CLOEXEC);
        if (n < 0 && (errno == EINTR || errno == EAGAIN) && !y2i_ended && y2_ms() < until) continue;
        if (n <= 0) break;
        struct cmsghdr *c = CMSG_FIRSTHDR(&message);
        if (c && c->cmsg_level == SOL_SOCKET && c->cmsg_type == SCM_RIGHTS && came < 0)
            memcpy(&came, CMSG_DATA(c), sizeof(came));
        used += (size_t)n;
        answer[used] = 0;
    }
    close(fd);
    return came;
}
/* {"op":OP,"path":NAME,"size":SIZE}; no size below 0. */
static int write_question(char *question, size_t size, const char *op, const char *name, int64_t length) {
    size_t used = (size_t)snprintf(question, size, "{\"op\":\"%s\",\"path\":\"", op);
    for (const unsigned char *s = (const unsigned char *)name; *s; s++) {
        if (used + 48 > size) { errno = ENAMETOOLONG; return -1; }
        if (*s < 32 || *s == '"' || *s == '\\')
            used += (size_t)snprintf(question + used, size - used, "\\u%04x", *s);
        else question[used++] = (char)*s;
    }
    if (length < 0) snprintf(question + used, size - used, "\"}\n");
    else snprintf(question + used, size - used, "\",\"size\":%lld}\n", (long long)length);
    return 0;
}
int y2i_storage(y2_program *p, const char *name) {
    (void)p;
    char question[4096], answer[256];
    if (write_question(question, sizeof(question), "file", name, -1)) return -1;
    int fd = ask(question, answer, sizeof(answer));
    if (fd < 0) errno = strstr(answer, "not_allowed") ? EACCES : strstr(answer, "busy") ? EAGAIN : ENOENT;
    return fd;
}
int y2i_listening(y2_program *p) {
    (void)p;
    char answer[256];
    int fd = ask("{\"op\":\"listening\"}\n", answer, sizeof(answer));
    if (fd < 0) errno = strstr(answer, "not_allowed") ? EACCES : strstr(answer, "busy") ? EAGAIN : ENOENT;
    return fd;
}

/* ---- Music ---- */

/* The answer to a question about music; a descriptor that came, -1 for none, -2 with errno set when it is a no. */
static int ask_music(const char *op, const char *path, int64_t size, y2_json **told) {
    char question[4096], answer[4096];
    int64_t until = y2_ms() + 10000;
    if (told) *told = NULL;
    if (write_question(question, sizeof(question), op, path, size)) return -2;
    for (;;) {
        int fd = ask(question, answer, sizeof(answer));
        y2_json *said = y2_json_read(answer);
        bool good = y2_json_number(said, "ok") == 1;
        int error = said ? y2i_music_errno(y2_json_text(said, "reason")) : y2i_ended ? ECANCELED : EIO;
        if (good && told) *told = said;
        else y2_json_free(said);
        if (good) return fd;
        if (fd >= 0) close(fd);
        /* What was dropped just now is still being cleared away. */
        if (error != EAGAIN || y2_ms() > until || y2i_ended) { errno = error; return -2; }
        poll(NULL, 0, 50);
    }
}
int y2i_music_storages(y2_program *p, y2_storage storages[2]) {
    (void)p;
    y2_json *told;
    int count = 0, fd = ask_music("music_storages", "", -1, &told);
    if (fd >= 0) close(fd);
    if (fd == -2) return -1;
    for (const y2_json *one = y2_json_first(y2_json_at(told, "storages")); one && count < 2; one = y2_json_next(one)) {
        y2_storage *s = &storages[count++];
        snprintf(s->id, sizeof(s->id), "%s", y2_json_text(one, "name"));
        s->name = strcmp(s->id, "sd") ? "Internal Storage" : "SD card";
        s->free = y2_json_number(one, "free"); s->total = y2_json_number(one, "total");
        const char *problem = y2_json_text(one, "problem");
        s->problem = *problem ? y2_music_problem(y2i_music_errno(problem)) : NULL;
    }
    y2_json_free(told);
    return count;
}
void *y2i_music_open(y2_program *p, bool video, const char *path, int64_t size) {
    (void)p;
    int *file = malloc(sizeof(*file));
    if (!file) return NULL;
    *file = ask_music(video ? "video_add" : "music_add", path, size, NULL);
    if (*file >= 0) return file;
    int error = *file == -2 ? errno : EIO;
    free(file);
    errno = error;
    return NULL;
}
static int send_all(int fd, const void *data, size_t size) {
    for (const char *from = data; size;) {
        ssize_t n = send(fd, from, size, MSG_NOSIGNAL);
        if (n < 0 && errno == EINTR && !y2i_ended) continue;
        if (n <= 0) return -1;
        from += n; size -= (size_t)n;
    }
    return 0;
}
/* The one line the session says about the file: that it is in its place, or why it took no more. */
static int heard(int fd) {
    char line[256] = "";
    size_t used = 0;
    struct pollfd wait = {.fd = fd, .events = POLLIN};
    int64_t until = y2_ms() + 60000;                 /* a slow card writes what it still holds */
    while (used + 1 < sizeof(line) && !strchr(line, '\n') && !y2i_ended && y2_ms() < until) {
        if (poll(&wait, 1, 500) <= 0) continue;
        ssize_t n = recv(fd, line + used, sizeof(line) - 1 - used, 0);
        if (n <= 0) break;
        used += (size_t)n; line[used] = 0;
    }
    y2_json *said = y2_json_read(line);
    bool good = y2_json_number(said, "ok") == 1;
    int error = said ? y2i_music_errno(y2_json_text(said, "reason")) : y2i_ended ? ECANCELED : EIO;
    y2_json_free(said);
    if (!good) errno = error;
    return good ? 0 : -1;
}
int y2i_music_piece(void *file, const void *data, size_t size) {
    int fd = *(int *)file;
    const uint8_t length[4] = {(uint8_t)size, (uint8_t)(size >> 8), (uint8_t)(size >> 16), (uint8_t)(size >> 24)};
    if (!send_all(fd, length, 4) && !send_all(fd, data, size)) return 0;
    return heard(fd);
}
int y2i_music_end(void *file, bool keep) {
    int fd = *(int *)file, done = 0;
    const uint8_t whole[4] = {0};
    if (keep) { send_all(fd, whole, 4); done = heard(fd); }
    int error = errno;
    close(fd);
    free(file);
    errno = error;
    return done;
}
int y2i_music_list(y2_program *p, bool video, const char *storage) {
    (void)p;
    int fd = ask_music(video ? "video_list" : "music_list", storage, -1, NULL);
    if (fd == -1) errno = EIO;
    return fd < 0 ? -1 : fd;
}
int y2i_music_remove(y2_program *p, bool video, const char *path) {
    (void)p;
    int fd = ask_music(video ? "video_remove" : "music_remove", path, -1, NULL);
    if (fd >= 0) close(fd);
    return fd == -2 ? -1 : 0;
}

static int number(const char *answer, const char *key) {
    const char *at = strstr(answer, key);
    return at ? atoi(at + strlen(key)) : -1;
}
int y2_battery(y2_program *p, bool *charging) {
    (void)p;
    char answer[256];
    int fd = ask("{\"op\":\"battery\"}\n", answer, sizeof(answer));
    if (fd >= 0) close(fd);
    if (charging) *charging = strstr(answer, "\"charging\":true");
    return strstr(answer, "\"percent\":null") ? -1 : number(answer, "\"percent\":");
}
int y2i_volume(y2_program *p, int steps) {
    (void)p;
    char question[64], answer[256];
    snprintf(question, sizeof(question), "{\"op\":\"volume\",\"change\":%d}\n", steps);
    int fd = ask(question, answer, sizeof(answer));
    if (fd >= 0) close(fd);
    int volume = number(answer, "\"volume\":");
    if (volume < 0) errno = EACCES;
    return volume;
}
int y2i_output(y2_program *p) {
    (void)p;
    char answer[256];
    int fd = ask("{\"op\":\"sound\"}\n", answer, sizeof(answer));
    if (fd >= 0) close(fd);
    if (strstr(answer, "\"headphones\"")) return 1;
    if (strstr(answer, "\"speaker\"")) return 2;
    errno = strstr(answer, "not_allowed") ? EACCES : ENODEV;
    return -1;
}
void y2i_output_off(y2_program *p) {
    (void)p;
    char answer[256];
    int fd = ask("{\"op\":\"sound_off\"}\n", answer, sizeof(answer));
    if (fd >= 0) close(fd);
}
/* The kernel refuses internet sockets without the permission. */
bool y2i_online(y2_program *p) {
    (void)p;
    int fd = socket(AF_INET, SOCK_DGRAM | SOCK_CLOEXEC, 0);
    if (fd < 0) return false;
    close(fd);
    return true;
}
void y2i_awake(y2_program *p, bool on) {
    say((player *)p, on ? "{\"op\":\"keep_awake\",\"on\":true}\n" : "{\"op\":\"keep_awake\",\"on\":false}\n");
}

void y2i_lit(y2_program *p, bool on) {
    player *y = (player *)p;
    y->lit_said = y2_ms();
    say(y, on ? "{\"op\":\"keep_lit\",\"on\":true}\n" : "{\"op\":\"keep_lit\",\"on\":false}\n");
}

/* ---- The screen ---- */

static int request(int fd, unsigned long what, void *with) {
    int result;
    do result = ioctl(fd, what, with); while (result < 0 && (errno == EINTR || errno == EAGAIN));
    return result;
}
#define ADDRESS(array) ((uint64_t)(uintptr_t)(array))

/* The first mode of the connected screen, and what drives it. */
static int find_screen(player *y) {
    uint32_t crtcs[ITEMS] = {0}, connectors[ITEMS] = {0};
    struct drm_mode_card_res all = {.crtc_id_ptr = ADDRESS(crtcs), .connector_id_ptr = ADDRESS(connectors),
                                    .count_crtcs = ITEMS, .count_connectors = ITEMS};
    if (request(y->card, DRM_IOCTL_MODE_GETRESOURCES, &all)) return -1;
    if (all.count_crtcs > ITEMS || all.count_connectors > ITEMS) { errno = E2BIG; return -1; }
    for (uint32_t i = 0; i < all.count_connectors; i++) {
        struct drm_mode_get_connector c = {.connector_id = connectors[i]};
        /* First how many there are of each, then the lists: the kernel fills a list that has room for all. */
        if (request(y->card, DRM_IOCTL_MODE_GETCONNECTOR, &c) || c.connection != 1 || !c.count_modes) continue;
        uint32_t encoders[ITEMS] = {0};
        struct drm_mode_modeinfo *modes = calloc(c.count_modes, sizeof(*modes));
        if (!modes) return -1;
        c.modes_ptr = ADDRESS(modes); c.encoders_ptr = ADDRESS(encoders); c.count_props = 0;
        if (c.count_encoders > ITEMS) c.count_encoders = 0;
        bool found = !request(y->card, DRM_IOCTL_MODE_GETCONNECTOR, &c) && c.count_modes;
        if (found) y->mode = modes[0];
        free(modes);
        for (uint32_t k = 0; found && k < c.count_encoders && k < ITEMS; k++) {
            struct drm_mode_get_encoder e = {.encoder_id = encoders[k]};
            if (request(y->card, DRM_IOCTL_MODE_GETENCODER, &e)) continue;
            for (uint32_t j = 0; j < all.count_crtcs; j++) {
                if (!(e.possible_crtcs & 1u << j)) continue;
                y->connector = connectors[i]; y->crtc = crtcs[j];
                return 0;
            }
        }
    }
    errno = ENODEV;
    return -1;
}
static int open_card(player *y) {
    for (int i = 0; i < ITEMS; i++) {
        char path[32];
        snprintf(path, sizeof(path), "/dev/dri/card%d", i);
        y->card = open(path, O_RDWR | O_CLOEXEC);
        if (y->card < 0) continue;
        if (!find_screen(y)) return 0;
        close(y->card);
    }
    y->card = -1;
    errno = ENODEV;
    return -1;
}
static int make_buffer(player *y, buffer *b) {
    struct drm_mode_create_dumb create = {.width = y->mode.hdisplay, .height = y->mode.vdisplay, .bpp = 32};
    if (request(y->card, DRM_IOCTL_MODE_CREATE_DUMB, &create)) return -1;
    b->handle = create.handle; b->pitch = create.pitch; b->size = create.size;
    struct drm_mode_fb_cmd2 frame = {.width = create.width, .height = create.height,
                                     .pixel_format = 0x34325258 /* XR24 */, .handles = {b->handle}, .pitches = {b->pitch}};
    if (request(y->card, DRM_IOCTL_MODE_ADDFB2, &frame)) return -1;
    b->fb = frame.fb_id;
    struct drm_mode_map_dumb map = {.handle = b->handle};
    if (request(y->card, DRM_IOCTL_MODE_MAP_DUMB, &map)) return -1;
    void *pixels = mmap64(NULL, b->size, PROT_READ | PROT_WRITE, MAP_SHARED, y->card, (off64_t)map.offset);
    if (pixels == MAP_FAILED) return -1;
    b->pixels = pixels;
    return 0;
}
/* The screen shows `frame`, or nothing (0). */
static int set_screen(player *y, uint32_t frame) {
    struct drm_mode_crtc set = {.crtc_id = y->crtc, .fb_id = frame};
    if (frame) {
        set.set_connectors_ptr = ADDRESS(&y->connector); set.count_connectors = 1;
        set.mode = y->mode; set.mode_valid = 1;
    }
    return request(y->card, DRM_IOCTL_MODE_SETCRTC, &set);
}
static int show(player *y, int which) {
    buffer *b = &y->buffers[which];
    size_t width = (size_t)y->p.width;
    for (size_t row = 0; row < (size_t)y->p.height; row++)
        memcpy(b->pixels + row * b->pitch, y->p.picture + row * width, width * 4);
    if (!y->set) {
        if (set_screen(y, b->fb)) return -1;
        y->set = true;
    } else {
        struct drm_mode_crtc_page_flip flip = {.crtc_id = y->crtc, .fb_id = b->fb, .flags = DRM_MODE_PAGE_FLIP_EVENT};
        if (request(y->card, DRM_IOCTL_MODE_PAGE_FLIP, &flip)) return -1;
        /* The old buffer is free once the flip is done. */
        struct pollfd done = {.fd = y->card, .events = POLLIN};
        char event[256];
        while (poll(&done, 1, 200) < 0 && errno == EINTR) {}
        if (!(done.revents & POLLIN) || read(y->card, event, sizeof(event)) <= 0) { errno = ETIMEDOUT; return -1; }
    }
    y->shown = which;
    return 0;
}
int y2_present(y2_program *p) {
    player *y = (player *)p;
    if (!p->lit) return 0;
    if (show(y, !y->shown)) return -1;
    if (!y->ready) { y->ready = true; say(y, "{\"op\":\"ready\"}\n"); }
    return 0;
}

/* ---- Start, end, the motor ---- */

static void open_buttons(player *y) {
    for (int i = 0; i < 16; i++) {
        char path[32];
        snprintf(path, sizeof(path), "/dev/input/event%d", i);
        int fd = open(path, O_RDWR | O_NONBLOCK | O_CLOEXEC);
        if (fd < 0) fd = open(path, O_RDONLY | O_NONBLOCK | O_CLOEXEC);
        if (fd < 0) continue;
        unsigned char kinds[4] = {0};
        bool known = ioctl(fd, EVIOCGBIT(0, sizeof(kinds)), kinds) >= 0;
        if (known && kinds[0] & 1 << EV_KEY && y->button_count < DEVICES) y->buttons[y->button_count++] = fd;
        else if (known && kinds[EV_FF / 8] & 1 << EV_FF % 8 && y->motor < 0) y->motor = fd;
        else close(fd);
    }
}
int y2_vibrate(y2_program *p, int ms) {
    player *y = (player *)p;
    if (y->motor < 0) { errno = ENODEV; return -1; }
    struct ff_effect effect = {.type = FF_RUMBLE, .id = (int16_t)y->effect,
                               .replay = {.length = (uint16_t)(ms < 1 ? 1 : ms > 1000 ? 1000 : ms)},
                               .u.rumble = {.strong_magnitude = 0xFFFF, .weak_magnitude = 0xFFFF}};
    if (request(y->motor, EVIOCSFF, &effect) < 0) return -1;
    y->effect = effect.id;
    struct input_event play = {.type = EV_FF, .code = (uint16_t)effect.id, .value = 1};
    return write(y->motor, &play, sizeof(play)) == (ssize_t)sizeof(play) ? 0 : -1;
}
y2_program *y2_open(void) {
    player *y = calloc(1, sizeof(*y));
    if (!y) return NULL;
    y->card = y->session = y->motor = y->effect = -1;
    y->p.lit = true;
    struct sigaction action = {.sa_handler = end};   /* no SA_RESTART: poll returns */
    sigaction(SIGTERM, &action, NULL);
    if (open_card(y) || make_buffer(y, &y->buffers[0]) || make_buffer(y, &y->buffers[1])) goto fail;
    y->p.width = y->mode.hdisplay; y->p.height = y->mode.vdisplay;
    y->p.picture = calloc((size_t)y->p.width * (size_t)y->p.height, sizeof(uint32_t));
    if (!y->p.picture) goto fail;
    open_buttons(y);
    y->session = connect_session();
    return &y->p;
fail:;
    int error = errno;
    y2_close(&y->p);
    errno = error;
    return NULL;
}
void y2_close(y2_program *p) {
    player *y = (player *)p;
    if (!p) return;
    if (y->set && y->p.lit && !y2i_ended && y->session >= 0) {
        /* Leaving by itself: the player keeps this picture on until Reborn has drawn, then says so. */
        say(y, "{\"op\":\"close\"}\n");
        for (int i = 0; i < 20 && !y2i_ended; i++) poll(NULL, 0, 50);
    }
    if (y->set) set_screen(y, 0);
    for (int i = 0; i < 2; i++) {
        buffer *b = &y->buffers[i];
        if (b->pixels) munmap(b->pixels, b->size);
        if (b->fb) request(y->card, DRM_IOCTL_MODE_RMFB, &b->fb);
        if (b->handle) {
            struct drm_mode_destroy_dumb destroy = {.handle = b->handle};
            request(y->card, DRM_IOCTL_MODE_DESTROY_DUMB, &destroy);
        }
    }
    for (int i = 0; i < y->button_count; i++) close(y->buttons[i]);
    if (y->motor >= 0) close(y->motor);
    if (y->card >= 0) close(y->card);
    if (y->session >= 0) close(y->session);
    free(p->picture);
    free(y);
}

/* ---- Events ---- */

/* One line of the session: the screen goes off, or is back. */
static bool told(player *y, const char *line) {
    if (strstr(line, "\"screen_off\"")) {
        y->p.lit = false;
        if (y->set && !set_screen(y, 0)) y->set = false;
        if (!y->set) say(y, "{\"op\":\"screen_is_off\"}\n");
    } else if (strstr(line, "\"screen_on\"") && !y->p.lit) {
        y->p.lit = true;
        show(y, y->shown);   /* the last picture at once, a new one when the program draws */
        return true;
    } else if (strstr(line, "\"menu\"")) y->menu = true;
    return false;
}
static bool hear(player *y) {
    ssize_t n = recv(y->session, y->line + y->used, sizeof(y->line) - 1 - y->used, MSG_DONTWAIT);
    if (n < 0 && (errno == EAGAIN || errno == EINTR)) return false;
    if (n <= 0) { close(y->session); y->session = -1; return false; }
    y->used += (size_t)n; y->line[y->used] = 0;
    bool redraw = false;
    char *end_of_line;
    while ((end_of_line = strchr(y->line, '\n'))) {
        *end_of_line = 0;
        redraw |= told(y, y->line);
        y->used -= (size_t)(end_of_line + 1 - y->line);
        memmove(y->line, end_of_line + 1, y->used + 1);
    }
    if (y->used == sizeof(y->line) - 1) y->used = 0;
    return redraw;
}
y2_event y2_wait(y2_program *p, int ms) {
    player *y = (player *)p;
    int64_t until = y2_ms() + ms;
    for (;;) {
        if (y2i_ended) return (y2_event){.kind = Y2_END};
        if (y->menu) {
            y->menu = false;
            say(y, "{\"op\":\"menu_taken\"}\n");      /* without it the player takes the app for hung, and leaves it */
            return (y2_event){.kind = Y2_MENU};
        }
        for (int i = 0; i < y->button_count; i++) {
            struct input_event e;
            while (read(y->buttons[i], &e, sizeof(e)) == (ssize_t)sizeof(e))
                if (p->lit && e.type == EV_KEY && e.value <= 1 && e.code != KEY_POWER)
                    return (y2_event){.kind = e.value ? Y2_PRESSED : Y2_RELEASED, .button = e.code};
        }
        int64_t left = until - y2_ms();
        /* Said again while the app goes on: the session darkens the screen of one that hangs. */
        if (p->keep_lit && p->lit && y2_ms() - y->lit_said >= LIT_AGAIN) y2i_lit(p, true);
        if (ms >= 0 && left <= 0) return (y2_event){.kind = Y2_NOTHING};
        struct pollfd fds[DEVICES + 1];
        for (int i = 0; i < y->button_count; i++) fds[i] = (struct pollfd){.fd = y->buttons[i], .events = POLLIN};
        fds[y->button_count] = (struct pollfd){.fd = y->session, .events = POLLIN};
        /* A signal just before this poll is seen within a second. */
        int wait = ms >= 0 && left < 1000 ? (int)left : p->lit ? 1000 : 10000;
        if (poll(fds, (nfds_t)y->button_count + 1, wait) > 0 && fds[y->button_count].revents && hear(y))
            return (y2_event){.kind = Y2_REDRAW};
    }
}
void y2i_phone_address(const char *address) { (void)address; }
void y2i_nearby(struct sockaddr_in *to) { (void)to; }

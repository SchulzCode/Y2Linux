/* The simulator: an app in a window on a PC (SDL 2), or without one, driven by a script that takes pictures.
 * `y2app sim` builds and starts it. SPDX-License-Identifier: MIT */
#ifndef _GNU_SOURCE
#define _GNU_SOURCE
#endif
#include "y2internal.h"
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <limits.h>
#include <netinet/in.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/statvfs.h>
#include <time.h>
#include <unistd.h>
#ifdef Y2_SIM_SDL
#include <SDL.h>
#endif

#define WIDTH 480
#define HEIGHT 360
typedef struct {
    y2_program p;
    const char *script;              /* what is left of it */
    int64_t due;                     /* when its next step is */
    int repeat;                      /* wheel steps to come */
    int release;                     /* a button to let go of, or 0 */
    int volume;
#ifdef Y2_SIM_SDL
    SDL_Window *window;
    SDL_Renderer *renderer;
    SDL_Texture *texture;
    int64_t back_since;
#endif
} simulator;

volatile int y2i_ended;
const char *const y2i_sound_device =
#ifdef Y2_SIM_SDL
    "default";
#else
    "null";
#endif
static void end(int signal) { (void)signal; y2i_ended = 1; }

/* What the manifest asks for, as the player would grant it. */
static bool may(const char *permission) {
    const char *all = getenv("Y2_SIM_PERMISSIONS");
    if (all && strstr(all, permission)) return true;
    fprintf(stderr, "simulator: the manifest has no permission \"%s\"\n", permission);
    errno = EACCES;
    return false;
}

int y2i_storage(y2_program *p, const char *name) {
    (void)p;
    char path[PATH_MAX], base[PATH_MAX], real[PATH_MAX];
    const char *files = getenv("Y2_SIM_FILES"), *slash = strchrnul(name, '/');
    if (!may("files")) return -1;
    bool known = (slash - name == 2 && !strncmp(name, "sd", 2)) || (slash - name == 8 && !strncmp(name, "internal", 8));
    if (!files || !known) { errno = ENOENT; return -1; }
    snprintf(path, sizeof(path), "%s/%.*s", files, (int)(slash - name), name);
    if (!realpath(path, base)) return -1;
    if ((size_t)snprintf(path, sizeof(path), "%s/%s", files, name) >= sizeof(path) || !realpath(path, real)) return -1;
    size_t length = strlen(base);
    if (strncmp(real, base, length) || (real[length] && real[length] != '/')) { errno = ENOENT; return -1; }
    return open(real, O_RDONLY | O_CLOEXEC | O_NONBLOCK);
}

int y2i_listening(y2_program *p) {
    (void)p;
    const char *file = getenv("Y2_SIM_LISTENING");
    if (!may("listening")) return -1;
    if (!file) { errno = ENOENT; return -1; }
    return open(file, O_RDONLY | O_CLOEXEC);
}

/* ---- Music and videos: DIR/internal and DIR/sd as the player's storages, "App Music/<id>" and "App Videos/<id>" in each ---- */

#define CARD_FREE (3 << 20)          /* what `--card full` leaves */
static bool card_is(const char *state) {
    const char *card = getenv("Y2_SIM_CARD");
    return card && !strcmp(card, state);
}
static const char *shelf(bool video) { return video ? "App Videos" : "App Music"; }
/* DIR/<storage>/App Music/<id><rest>, or -1 as the player would say it. */
static int music_path(bool video, const char *path, char *to, size_t size) {
    const char *files = getenv("Y2_SIM_FILES"), *id = getenv("Y2_PROGRAM_ID"), *rest = strchrnul(path, '/');
    int length = (int)(rest - path);
    bool sd = length == 2 && !strncmp(path, "sd", 2);
    struct stat there;
    if (!may(video ? "video" : "music")) return -1;
    if (!files || !id || (!sd && (length != 8 || strncmp(path, "internal", 8)))) { errno = ENODEV; return -1; }
    snprintf(to, size, "%s/%.*s", files, length, path);
    if ((sd && card_is("missing")) || stat(to, &there)) { errno = ENODEV; return -1; }
    if ((size_t)snprintf(to, size, "%s/%.*s/%s/%s%s", files, length, path, shelf(video), id, rest) >= size) { errno = EINVAL; return -1; }
    return 0;
}
/* As the player: platform/crates/y2-platform/src/commands/session/music.rs, `parse`. */
static bool good_path(bool video, const char *path) {
    static const char videos[] = " mp4 m4v mov mkv webm avi srt ass ssa vtt jpg jpeg png ";
    static const char music[] = " flac mp3 aac m4a m4b ogg oga opus wav aiff aif aifc ape wv jpg jpeg png lrc m3u m3u8 ";
    const char *at = strchr(path, '/'), *dot = strrchr(path, '.');
    char kind[16] = "";
    int deep = 0;
    if (!at || strlen(path) > 900) return false;
    for (const char *end; at; at = *end ? end : NULL) {
        size_t length = strcspn(++at, "/");
        end = at + length;
        if (!length || length > 200 || *at == '.' || *at == ' ' || end[-1] == '.' || end[-1] == ' ' || ++deep > 6) return false;
        for (const char *c = at; c < end; c++) if ((unsigned char)*c < 32 || *c == 127 || strchr("<>:\"\\|?*", *c)) return false;
    }
    if (dot && strlen(dot) < 8) snprintf(kind, sizeof(kind), " %s ", dot + 1);
    for (char *c = kind; *c; c++) if (*c >= 'A' && *c <= 'Z') *c += 32;
    if (*kind && strstr(video ? videos : music, kind)) return true;
    fprintf(stderr, "simulator: the player takes no such file: %s\n", path);
    return false;
}
static int64_t space_left(const char *path, const char *folder) {
    struct statvfs space;
    if (!strncmp(path, "sd", 2) && card_is("full")) return CARD_FREE;
    return statvfs(folder, &space) ? 0 : (int64_t)space.f_bavail * (int64_t)space.f_frsize;
}
int y2i_music_storages(y2_program *p, y2_storage storages[2]) {
    (void)p;
    static const struct { const char *id, *name; } all[2] = {{"internal", "Internal Storage"}, {"sd", "SD card"}};
    int count = 0;
    bool video = !may("music");
    if (video && !may("video")) return -1;
    for (int i = 0; i < 2; i++) {
        char path[PATH_MAX];
        struct statvfs space;
        if (music_path(video, all[i].id, path, sizeof(path))) continue;
        snprintf(path, sizeof(path), "%s", getenv("Y2_SIM_FILES"));
        if (statvfs(path, &space)) continue;
        y2_storage *s = &storages[count++];
        snprintf(s->id, sizeof(s->id), "%s", all[i].id);
        s->name = all[i].name; s->free = space_left(s->id, path);
        s->total = (int64_t)space.f_blocks * (int64_t)space.f_frsize;
        s->problem = i && card_is("damaged") ? y2_music_problem(EROFS) : NULL;
    }
    return count;
}
typedef struct { FILE *file; char half[PATH_MAX], path[PATH_MAX]; int64_t size, had, left; } sim_file;
static void make_folders(char *path) {
    for (char *slash = strchr(path + 1, '/'); slash; slash = strchr(slash + 1, '/')) {
        *slash = 0;
        mkdir(path, 0755);
        *slash = '/';
    }
}
void *y2i_music_open(y2_program *p, bool video, const char *path, int64_t size) {
    (void)p;
    sim_file *f = calloc(1, sizeof(*f));
    if (!f) return NULL;
    int error = 0;
    if (music_path(video, path, f->path, sizeof(f->path))) error = errno;
    else if (!good_path(video, path)) error = EINVAL;
    else if (!strncmp(path, "sd", 2) && card_is("damaged")) error = EROFS;
    else {
        f->left = space_left(path, getenv("Y2_SIM_FILES")); f->size = size;
        snprintf(f->half, sizeof(f->half), "%s/%.*s/%s/%s/.incoming", getenv("Y2_SIM_FILES"),
                 (int)strcspn(path, "/"), path, shelf(video), getenv("Y2_PROGRAM_ID"));
        make_folders(f->half);
        if (size > f->left) error = ENOSPC;
        else if (!(f->file = fopen(f->half, "wb"))) error = errno;
    }
    if (!error) return f;
    free(f);
    errno = error;
    return NULL;
}
int y2i_music_piece(void *file, const void *data, size_t size) {
    sim_file *f = file;
    f->had += (int64_t)size;
    if (f->had > f->left) { errno = ENOSPC; return -1; }
    return fwrite(data, 1, size, f->file) == size ? 0 : -1;
}
int y2i_music_end(void *file, bool keep) {
    sim_file *f = file;
    int error = fclose(f->file) ? errno : 0;
    if (keep && !error && (!f->had || (f->size >= 0 && f->size != f->had))) error = EIO;
    if (keep && !error) {
        make_folders(f->path);
        if (rename(f->half, f->path)) error = errno;
    }
    if (!keep || error) unlink(f->half);
    free(f);
    if (error) errno = error;
    return error ? -1 : 0;
}
static void list_folder(FILE *to, const char *folder, const char *below) {
    DIR *open = opendir(folder);
    for (struct dirent *entry; open && (entry = readdir(open));) {
        char path[PATH_MAX], name[PATH_MAX];
        struct stat about;
        if (*entry->d_name == '.' || (size_t)snprintf(path, sizeof(path), "%s/%s", folder, entry->d_name) >= sizeof(path)
            || (size_t)snprintf(name, sizeof(name), "%s/%s", below, entry->d_name) >= sizeof(name) || lstat(path, &about)) continue;
        if (S_ISDIR(about.st_mode)) list_folder(to, path, name);
        else if (S_ISREG(about.st_mode) && !strpbrk(name, "\"\\\n"))
            fprintf(to, "{\"file\":\"%s\",\"size\":%lld}\n", name, (long long)about.st_size);
    }
    if (open) closedir(open);
}
int y2i_music_list(y2_program *p, bool video, const char *storage) {
    (void)p;
    char folder[PATH_MAX];
    if (music_path(video, storage, folder, sizeof(folder))) return -1;
    FILE *to = tmpfile();
    if (!to) return -1;
    list_folder(to, folder, storage);
    fputs("{\"ok\":true}\n", to);
    int fd = fflush(to) ? -1 : fcntl(fileno(to), F_DUPFD_CLOEXEC, 0);
    fclose(to);
    if (fd >= 0) lseek(fd, 0, SEEK_SET);
    return fd;
}
int y2i_music_remove(y2_program *p, bool video, const char *path) {
    (void)p;
    char real[PATH_MAX];
    if (music_path(video, path, real, sizeof(real))) return -1;
    if (!good_path(video, path)) { errno = EINVAL; return -1; }
    if (!strncmp(path, "sd", 2) && card_is("damaged")) { errno = EROFS; return -1; }
    if (unlink(real)) return -1;
    char *own = real + strlen(real) - strlen(strchr(path, '/'));       /* the app's folder stays */
    for (char *slash; (slash = strrchr(real, '/')) > own;) {
        *slash = 0;
        if (rmdir(real)) break;
    }
    return 0;
}

int y2_battery(y2_program *p, bool *charging) {      /* "12", or "12+" while it charges */
    (void)p;
    const char *told = getenv("Y2_SIM_BATTERY");
    if (charging) *charging = told && strchr(told, '+');
    return told ? atoi(told) : 80;
}
int y2i_volume(y2_program *p, int steps) {
    simulator *s = (simulator *)p;
    if (!may("sound")) return -1;
    s->volume += steps < -100 ? -100 : steps > 100 ? 100 : steps;
    s->volume = s->volume < 0 ? 0 : s->volume > 100 ? 100 : s->volume;
    return s->volume;
}
int y2i_output(y2_program *p) { (void)p; return may("sound") ? 1 : -1; }
void y2i_output_off(y2_program *p) { (void)p; }
bool y2i_online(y2_program *p) { (void)p; return may("network"); }
void y2i_awake(y2_program *p, bool on) { (void)p; (void)on; }
void y2i_lit(y2_program *p, bool on) { (void)p; fprintf(stderr, "simulator: the screen %s\n", on ? "stays on" : "may go dark"); }
int y2_vibrate(y2_program *p, int ms) {
    (void)p;
    if (!may("vibration")) return -1;
    fprintf(stderr, "simulator: vibrates for %d ms\n", ms < 1 ? 1 : ms > 1000 ? 1000 : ms);
    return 0;
}

y2_program *y2_open(void) {
    simulator *s = calloc(1, sizeof(*s));
    if (!s) return NULL;
    s->p.width = WIDTH; s->p.height = HEIGHT; s->p.lit = true; s->volume = 40;
    s->p.picture = calloc((size_t)WIDTH * HEIGHT, sizeof(uint32_t));
    if (!s->p.picture) { free(s); return NULL; }
    signal(SIGTERM, end);
    s->script = getenv("Y2_SIM_SCRIPT");
    s->due = y2_ms() + 100;
#ifdef Y2_SIM_SDL
    if (!s->script) {
        if (SDL_Init(SDL_INIT_VIDEO)
            || !(s->window = SDL_CreateWindow("Y2", SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED, WIDTH * 2, HEIGHT * 2, SDL_WINDOW_RESIZABLE))
            || !(s->renderer = SDL_CreateRenderer(s->window, -1, 0))
            || !(s->texture = SDL_CreateTexture(s->renderer, SDL_PIXELFORMAT_XRGB8888, SDL_TEXTUREACCESS_STREAMING, WIDTH, HEIGHT))) {
            fprintf(stderr, "simulator: %s\n", SDL_GetError());
            y2_close(&s->p);
            errno = ENODEV;
            return NULL;
        }
        SDL_RenderSetLogicalSize(s->renderer, WIDTH, HEIGHT);
        fprintf(stderr, "simulator: arrows up/down or the mouse wheel: the wheel; Enter: Select; Esc: Back (hold: leave); "
                        "left/right: Previous/Next; Space: Play; Page Up/Down: the volume buttons; F1: the screen off and on; in an app with \"buttons\": \"game\" the arrows are the four buttons, F2 is Power held\n");
    }
#else
    if (!s->script) {
        fprintf(stderr, "simulator: built without SDL 2 (libsdl2-dev): give it a script\n");
        y2_close(&s->p);
        errno = ENODEV;
        return NULL;
    }
#endif
    return &s->p;
}
void y2_close(y2_program *p) {
    if (!p) return;
#ifdef Y2_SIM_SDL
    if (!((simulator *)p)->script) SDL_Quit();
#endif
    free(p->picture);
    free(p);
}
int y2_present(y2_program *p) {
#ifdef Y2_SIM_SDL
    simulator *s = (simulator *)p;
    if (s->window) {
        SDL_RenderClear(s->renderer);
        if (p->lit) {
            SDL_UpdateTexture(s->texture, NULL, p->picture, WIDTH * 4);
            SDL_RenderCopy(s->renderer, s->texture, NULL, NULL);
        }
        SDL_RenderPresent(s->renderer);
    }
#endif
    (void)p;
    return 0;
}

/* The picture as a PPM file; y2app makes a PNG of it. */
static void shot(const y2_program *p, const char *name, size_t length) {
    char path[PATH_MAX];
    const char *folder = getenv("Y2_SIM_SHOTS");
    snprintf(path, sizeof(path), "%s/%.*s.ppm", folder ? folder : ".", (int)length, name);
    FILE *file = fopen(path, "wb");
    if (!file) { perror(path); return; }
    fprintf(file, "P6\n%d %d\n255\n", WIDTH, HEIGHT);
    for (int i = 0; i < WIDTH * HEIGHT; i++) {
        uint32_t c = p->lit ? p->picture[i] : 0;
        fputc(c >> 16 & 255, file); fputc(c >> 8 & 255, file); fputc(c & 255, file);
    }
    fclose(file);
}
static int button(const char *name, size_t length) {
    static const struct { const char *name; int button; } all[] = {
        {"select", Y2_SELECT}, {"back", Y2_BACK}, {"play", Y2_PLAY}, {"next", Y2_NEXT}, {"previous", Y2_PREVIOUS},
        {"louder", Y2_VOLUME_UP}, {"quieter", Y2_VOLUME_DOWN}};
    for (size_t i = 0; i < sizeof(all) / sizeof(*all); i++)
        if (strlen(all[i].name) == length && !strncmp(all[i].name, name, length)) return all[i].button;
    return 0;
}
/* The next step: "select; wheel 3; wheel -1; wait 500; shot list; dark; light; menu; hold next; let next; end". Its end ends the app. */
static bool step(simulator *s, y2_event *event) {
    if (s->release) {
        *event = (y2_event){.kind = Y2_RELEASED, .button = s->release};
        s->release = 0;
        return true;
    }
    if (s->repeat) {
        int way = s->repeat > 0 ? Y2_WHEEL_ON : Y2_WHEEL_BACK;
        s->repeat += s->repeat > 0 ? -1 : 1;
        *event = (y2_event){.kind = Y2_PRESSED, .button = way};
        return true;
    }
    const char *at = s->script + strspn(s->script, " ;\n");
    if (!*at) { y2i_ended = 1; return false; }
    size_t word = strcspn(at, " ;\n");
    const char *with = at + word + strspn(at + word, " ");
    size_t length = strcspn(with, " ;\n");
    s->script = at + strcspn(at, ";\n");
    s->due = y2_ms() + 30;
    int which = button(at, word);
    if (which) {
        s->release = which;
        *event = (y2_event){.kind = Y2_PRESSED, .button = which};
        return true;
    }
    bool hold = word == 4 && !strncmp(at, "hold", 4);
    if ((hold || (word == 3 && !strncmp(at, "let", 3))) && button(with, length)) {
        *event = (y2_event){.kind = hold ? Y2_PRESSED : Y2_RELEASED, .button = button(with, length)};
        return true;
    }
    if (word == 5 && !strncmp(at, "wheel", 5)) s->repeat = length ? atoi(with) : 1;
    else if (word == 4 && !strncmp(at, "wait", 4)) s->due = y2_ms() + atoi(with);
    else if (word == 4 && !strncmp(at, "shot", 4)) shot(&s->p, with, length);
    else if (word == 4 && !strncmp(at, "menu", 4)) {
        *event = (y2_event){.kind = Y2_MENU};
        return true;
    } else if (word == 4 && !strncmp(at, "dark", 4)) s->p.lit = false;
    else if (word == 5 && !strncmp(at, "light", 5)) {
        s->p.lit = true;
        *event = (y2_event){.kind = Y2_REDRAW};
        return true;
    } else if (word == 3 && !strncmp(at, "end", 3)) y2i_ended = 1;
    else { fprintf(stderr, "simulator: unknown step \"%.*s\"\n", (int)word, at); exit(2); }
    return false;
}

#ifdef Y2_SIM_SDL
static bool window_event(simulator *s, int wait, y2_event *event) {
    SDL_Event e;
    if (s->back_since && y2_ms() - s->back_since > 1000) { y2i_ended = 1; return false; }
    if (!SDL_WaitEventTimeout(&e, wait)) return false;
    if (e.type == SDL_QUIT) { y2i_ended = 1; return false; }
    if (e.type == SDL_WINDOWEVENT) { y2_present(&s->p); return false; }
    if (e.type == SDL_MOUSEWHEEL && e.wheel.y && s->p.lit) {
        *event = (y2_event){.kind = Y2_PRESSED, .button = e.wheel.y < 0 ? Y2_WHEEL_ON : Y2_WHEEL_BACK};
        return true;
    }
    if (e.type != SDL_KEYDOWN && e.type != SDL_KEYUP) return false;
    bool down = e.type == SDL_KEYDOWN;
    const char *buttons = getenv("Y2_SIM_BUTTONS");
    bool game = buttons && !strcmp(buttons, "game");          /* the arrows are the four buttons around Select */
    int which = 0;
    switch (e.key.keysym.sym) {
    case SDLK_DOWN: which = game ? Y2_PLAY : Y2_WHEEL_ON; break;
    case SDLK_UP: which = game ? Y2_BACK : Y2_WHEEL_BACK; break;
    case SDLK_LEFT: which = Y2_PREVIOUS; break;
    case SDLK_RIGHT: which = Y2_NEXT; break;
    case SDLK_RETURN: which = Y2_SELECT; break;
    case SDLK_SPACE: which = Y2_PLAY; break;
    case SDLK_PAGEUP: which = Y2_VOLUME_UP; break;
    case SDLK_PAGEDOWN: which = Y2_VOLUME_DOWN; break;
    case SDLK_ESCAPE: case SDLK_BACKSPACE: which = Y2_BACK; break;
    case SDLK_F2:
        *event = (y2_event){.kind = Y2_MENU};
        return down && !e.key.repeat && game;
    case SDLK_F1:
        if (!down || e.key.repeat) return false;
        s->p.lit = !s->p.lit;
        y2_present(&s->p);
        *event = (y2_event){.kind = Y2_REDRAW};
        return s->p.lit;
    default: return false;
    }
    bool wheel = which == Y2_WHEEL_ON || which == Y2_WHEEL_BACK;
    if (!s->p.lit || (e.key.repeat && !wheel)) return false;
    if (which == Y2_BACK && !game) s->back_since = down ? y2_ms() : 0;
    *event = (y2_event){.kind = down ? Y2_PRESSED : Y2_RELEASED, .button = which};
    return true;
}
#endif

y2_event y2_wait(y2_program *p, int ms) {
    simulator *s = (simulator *)p;
    int64_t until = y2_ms() + ms;
    for (;;) {
        y2_event event;
        if (y2i_ended) return (y2_event){.kind = Y2_END};
        int64_t now = y2_ms(), left = ms < 0 ? 50 : until - now;
        if (s->script) {
            if (now >= s->due) {
                if (step(s, &event)) return event;
                continue;
            }
            if (left > s->due - now) left = s->due - now;
        }
        if (ms >= 0 && until <= now) return (y2_event){.kind = Y2_NOTHING};
        if (left > 50) left = 50;
#ifdef Y2_SIM_SDL
        if (s->window) {
            if (window_event(s, (int)left, &event)) return event;
            continue;
        }
#endif
        struct timespec nap = {.tv_nsec = (left < 1 ? 1 : left) * 1000000};
        nanosleep(&nap, NULL);
    }
}
void y2i_phone_address(const char *address) { fprintf(stderr, "simulator: on the phone: %s\n", address); }
/* Tests must not reach the real servers of the house: Y2_SIM_NEARBY is the one port of this PC that is asked; 0: nobody. */
void y2i_nearby(struct sockaddr_in *to) {
    const char *port = getenv("Y2_SIM_NEARBY");
    if (!port && !getenv("Y2_SIM_SCRIPT")) return;
    to->sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    to->sin_port = htons((uint16_t)(port ? atoi(port) : 0));
}

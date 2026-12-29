/* The simulator: an app in a window on a PC (SDL 2), or without one, driven by a script that takes pictures.
 * `y2app sim` builds and starts it. SPDX-License-Identifier: MIT */
#ifndef _GNU_SOURCE
#define _GNU_SOURCE
#endif
#include "y2internal.h"
#include <errno.h>
#include <fcntl.h>
#include <limits.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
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
                        "left/right: Previous/Next; Space: Play; Page Up/Down: the volume buttons; F1: the screen off and on\n");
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
/* The next step: "select; wheel 3; wheel -1; wait 500; shot list; dark; light; end". Its end ends the app. */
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
    if (word == 5 && !strncmp(at, "wheel", 5)) s->repeat = length ? atoi(with) : 1;
    else if (word == 4 && !strncmp(at, "wait", 4)) s->due = y2_ms() + atoi(with);
    else if (word == 4 && !strncmp(at, "shot", 4)) shot(&s->p, with, length);
    else if (word == 4 && !strncmp(at, "dark", 4)) s->p.lit = false;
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
    int which = 0;
    switch (e.key.keysym.sym) {
    case SDLK_DOWN: which = Y2_WHEEL_ON; break;
    case SDLK_UP: which = Y2_WHEEL_BACK; break;
    case SDLK_LEFT: which = Y2_PREVIOUS; break;
    case SDLK_RIGHT: which = Y2_NEXT; break;
    case SDLK_RETURN: which = Y2_SELECT; break;
    case SDLK_SPACE: which = Y2_PLAY; break;
    case SDLK_PAGEUP: which = Y2_VOLUME_UP; break;
    case SDLK_PAGEDOWN: which = Y2_VOLUME_DOWN; break;
    case SDLK_ESCAPE: case SDLK_BACKSPACE: which = Y2_BACK; break;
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
    if (which == Y2_BACK) s->back_since = down ? y2_ms() : 0;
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

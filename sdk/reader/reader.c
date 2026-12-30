/* An example with files: choose a .txt file, read it. SPDX-License-Identifier: MIT */
#include "y2ui.h"
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <unistd.h>

#define LONGEST (1u << 20)           /* of a text: 1 MB */

static int read_text(y2_program *p, const char *path, const char *name) {
    int fd = y2_open_file(p, path);
    if (fd < 0) return y2_message(p, name, strerror(errno));
    char *text = malloc(LONGEST + 1);
    size_t used = 0;
    ssize_t n;
    while (text && used < LONGEST && (n = read(fd, text + used, LONGEST - used)) > 0) used += (size_t)n;
    close(fd);
    if (!text) return Y2_WENT_BACK;
    text[used] = 0;
    int answer = y2_message(p, name, used ? text : "This file is empty.");
    free(text);
    return answer;
}
/* A folder and those in it; Y2_MUST_END or Y2_WENT_BACK. */
static int browse(y2_program *p, const char *path, const char *title, int depth) {
    y2_entry *found;
    int all = y2_list(p, path, &found), count = 0, answer = 0, at = 0;
    if (all < 0) return y2_message(p, title, errno == ENOENT ? "File not found." : strerror(errno));
    y2_item *items = calloc((size_t)all + 1, sizeof(*items));
    for (int i = 0; items && i < all; i++) {
        const char *ending = strrchr(found[i].name, '.');
        if (!found[i].folder && (!ending || strcasecmp(ending, ".txt"))) continue;
        found[count] = found[i];
        items[count] = (y2_item){.label = found[count].name, .note = found[count].folder ? "▶" : NULL};
        count++;
    }
    if (!count) answer = y2_message(p, title, "No .txt files found.");
    while (items && count && (answer = at = y2_menu(p, title, items, count, at)) >= 0) {
        char below[2048];
        if ((size_t)snprintf(below, sizeof(below), "%s/%s", path, found[at].name) >= sizeof(below)) continue;
        if (!found[at].folder) answer = read_text(p, below, found[at].name);
        else if (depth < 16) answer = browse(p, below, found[at].name, depth + 1);
        if (answer == Y2_MUST_END) break;
    }
    free(items);
    free(found);
    return answer == Y2_MUST_END ? Y2_MUST_END : Y2_WENT_BACK;
}
int main(void) {
    static const y2_item storages[] = {{"Internal Storage", NULL}, {"SD Card", NULL}};
    y2_program *p = y2_open();
    if (!p) { perror("y2_open"); return 1; }
    int at = 0;
    while ((at = y2_menu(p, "Text Reader", storages, 2, at)) != Y2_MUST_END) {
        if (at == Y2_WENT_BACK) at = 0;
        else if (browse(p, at ? "sd" : "internal", storages[at].label, 0) == Y2_MUST_END) break;
    }
    y2_close(p);
    return 0;
}

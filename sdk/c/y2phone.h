/* A form on the owner's phone: writing with the wheel is slow. SPDX-License-Identifier: MIT
 *
 * The player shows a QR code; the phone opens a small page from the player, in the same Wi-Fi, and sends what was written.
 * The page is there only while this function runs, and only at the address in the code, which is another one each time.
 * It is http, so others in this Wi-Fi could read along; the page says so. Needs the permission "network". */
#ifndef Y2PHONE_H
#define Y2PHONE_H
#include "y2ui.h"
#ifdef __cplusplus
extern "C" {
#endif

typedef struct {
    const char *label;
    const char *example;             /* shown grey while it is empty, or NULL */
    bool secret;                     /* a password */
    bool optional;
    char *text;                      /* may hold something already (not shown when it is secret); gets what was written */
    size_t size;
} y2_field;

/* What else it answers: Select was pressed, to write on the player; or there is no Wi-Fi to do it over. */
enum { Y2_WRITE_HERE = 1, Y2_NO_WIFI = 2 };
/* 0 when the phone sent the form, one of these two, Y2_WENT_BACK or Y2_MUST_END. At most 8 fields. */
int y2_phone_form(y2_program *, const char *title, const y2_field *fields, int count);

#ifdef __cplusplus
}
#endif
#endif

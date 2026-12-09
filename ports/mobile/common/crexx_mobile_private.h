/* cREXX License (MIT)
 * Copyright (c) 2026 the cREXX contributors
 *
 * Private interface between the mobile host and its static rxconsole
 * provider. Not installed; not a public SDK surface.
 */
#ifndef CREXX_MOBILE_PRIVATE_H
#define CREXX_MOBILE_PRIVATE_H

#include "crexx_mobile_host.h"

#define CREXX_MOBILE_TEXT_MAX 16384

/* Event kinds and field layout match rxconsole (zero-based C fields). */
enum { CMH_EV_KEY = 1, CMH_EV_TEXT, CMH_EV_PASTE, CMH_EV_RESIZE, CMH_EV_MOUSE,
       CMH_EV_WHEEL, CMH_EV_INTERRUPT, CMH_EV_DISCONNECT };

typedef struct crexx_mobile_event {
    int kind;
    int fields[10];
    char *text;            /* owned, NUL-terminated, may be NULL */
} crexx_mobile_event;

/* The host currently executing on this VM thread (NULL elsewhere). */
CrexxMobileHost *crexx_mobile_current_host(void);

/* rxconsole lease operations, all called on the VM thread. */
int crexx_mobile_console_open(CrexxMobileHost *host, int modes);
int crexx_mobile_console_close(CrexxMobileHost *host, int handle);
int crexx_mobile_console_modes(CrexxMobileHost *host, int handle, int modes);
int crexx_mobile_console_size(CrexxMobileHost *host, int handle, int *cols, int *rows);
int crexx_mobile_console_caps(CrexxMobileHost *host, int handle);
int crexx_mobile_console_write(CrexxMobileHost *host, int handle, const char *bytes, size_t length);
/* Returns the event kind (>0), 0 on timeout, or a negative rxconsole error.
 * On success the caller owns event->text. */
int crexx_mobile_console_poll(CrexxMobileHost *host, int handle, int timeout_ms,
                              crexx_mobile_event *event);

/* Registers the static rxconsole provider once per process. */
void crexx_mobile_rxconsole_register(void);

#endif

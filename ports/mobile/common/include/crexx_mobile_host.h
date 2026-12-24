/* cREXX License (MIT)
 * Copyright (c) 2026 the cREXX contributors
 *
 * Mobile embedding host for the single-threaded rxlean VM.
 *
 * Threading contract:
 *  - Every VM call (create, load, run, destroy) happens on one dedicated VM
 *    thread owned by the host. rxlean is single-owner; UI threads never enter
 *    the VM.
 *  - UI threads call the input, resize, snapshot and lifecycle functions
 *    below. They synchronise with the VM thread only through the host's mutex
 *    and condition variable.
 *  - Output (SAY, stdout/stderr text and rxconsole.write) is rendered into a
 *    shared CrexxAnsiTerm; UIs poll crexx_mobile_host_generation() and take a
 *    snapshot when it changes.
 *  - Stop requests are delivered at VM safe points (each output write and each
 *    rxconsole.poll) as a REXX HALT/POSIX_INT. A tight loop that neither
 *    writes nor polls cannot be interrupted safely.
 */
#ifndef CREXX_MOBILE_HOST_H
#define CREXX_MOBILE_HOST_H

#include <stddef.h>
#include <stdint.h>
#include "crexx_ansi_term.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef struct CrexxMobileHost CrexxMobileHost;

enum {
    CREXX_MOBILE_IDLE = 0,      /* modules may be added; not started */
    CREXX_MOBILE_RUNNING = 1,
    CREXX_MOBILE_FINISHED = 2,  /* program returned; exit_code is valid */
    CREXX_MOBILE_FAILED = 3     /* load/run failure; see error */
};

/* Key modifier bits (match rxconsole): Shift=1, Alt=2, Ctrl=4. */
#define CREXX_MOBILE_SHIFT 1
#define CREXX_MOBILE_ALT   2
#define CREXX_MOBILE_CTRL  4

CrexxMobileHost *crexx_mobile_host_create(int cols, int rows);

/* Requests a stop if running, waits up to timeout_ms for the VM thread, then
 * frees everything. If the VM thread does not finish in time the host is
 * leaked deliberately (never freed under a live thread) and -1 is returned. */
int crexx_mobile_host_destroy(CrexxMobileHost *host, int timeout_ms);

/* Add an RXBIN 008 image (copied). Only valid while IDLE. Images load in the
 * order added. Returns 0 or -1. */
int crexx_mobile_host_add_module(CrexxMobileHost *host,
                                 const void *bytes, size_t length);

/* Add the bundled showcase image compiled into this library (if any).
 * Returns 0, or -1 when the library was built without the demo. */
int crexx_mobile_host_add_demo(CrexxMobileHost *host);
size_t crexx_mobile_demo_size(void);

/* Start the VM thread: create context, load modules, run main with argv
 * (argv[0..argc-1] become REXX main's args[1..argc]; pass 0, NULL for none). */
int crexx_mobile_host_start(CrexxMobileHost *host, int argc, const char *const *argv);

int crexx_mobile_host_state(CrexxMobileHost *host);
int crexx_mobile_host_exit_code(CrexxMobileHost *host);
/* Copies the last error text; returns its length. */
size_t crexx_mobile_host_error(CrexxMobileHost *host, char *out, size_t capacity);

/* Block until not RUNNING or timeout (-1 = forever). Returns the state. */
int crexx_mobile_host_wait(CrexxMobileHost *host, int timeout_ms);

/* Return the host to IDLE after FINISHED/FAILED so it can be restarted with
 * new modules. The terminal is reset. Returns 0 or -1 while running. */
int crexx_mobile_host_reset(CrexxMobileHost *host);

/* ---- Input (any thread) -------------------------------------------------- */
/* Named key: Enter, Escape, Tab, Backspace, Up, Down, Left, Right, Home, End,
 * PageUp, PageDown, Insert, Delete, F1..F12. */
void crexx_mobile_host_send_key(CrexxMobileHost *host, const char *name, int modifiers);
/* Committed UTF-8 text (soft keyboard / hardware keys). In line mode this is
 * echoed and buffered for PULL/LINEIN; with rxconsole open it is an event. */
void crexx_mobile_host_send_text(CrexxMobileHost *host, const char *utf8);
void crexx_mobile_host_send_paste(CrexxMobileHost *host, const char *utf8);
/* Touch at a zero-based cell: delivered as mouse press then release. */
void crexx_mobile_host_send_tap(CrexxMobileHost *host, int col, int row);
/* Wheel/scroll gesture in cell units (positive = down/right). */
void crexx_mobile_host_send_wheel(CrexxMobileHost *host, int col, int row, int dx, int dy);
/* Resize the terminal grid and queue a resize event. */
void crexx_mobile_host_resize(CrexxMobileHost *host, int cols, int rows);
/* Ctrl-C / Stop: queues an interruption event (rxconsole) and requests HALT
 * at the next safe point. */
void crexx_mobile_host_interrupt(CrexxMobileHost *host);

/* ---- Rendering (any thread) ---------------------------------------------- */
uint64_t crexx_mobile_host_generation(CrexxMobileHost *host);
/* Snapshot visible cells (cols*rows) and state under one lock. Returns the
 * cell count, or -1 if capacity is too small (info is still filled). */
long crexx_mobile_host_snapshot(CrexxMobileHost *host, CrexxAnsiCell *cells,
                                size_t capacity, CrexxAnsiInfo *info);
size_t crexx_mobile_host_row_text(CrexxMobileHost *host, int row, char *out, size_t capacity);
int crexx_mobile_host_scroll_view(CrexxMobileHost *host, int delta);
void crexx_mobile_host_set_theme(CrexxMobileHost *host, uint32_t fg, uint32_t bg);
/* Nonzero while a REXX program holds an rxconsole lease (raw input mode). */
int crexx_mobile_host_console_open(CrexxMobileHost *host);

/* ---- Platform hooks ------------------------------------------------------ */
/* Optional notification whenever the terminal changes or state changes; it is
 * called on the VM thread without the host lock held and must be cheap
 * (e.g. schedule a UI refresh). */
typedef void (*crexx_mobile_notify_fn)(void *userdata);
void crexx_mobile_host_set_notify(CrexxMobileHost *host, crexx_mobile_notify_fn fn, void *userdata);

/* Library version string (cREXX version + "rxlean mobile"). */
const char *crexx_mobile_version(void);

#ifdef __cplusplus
}
#endif
#endif /* CREXX_MOBILE_HOST_H */

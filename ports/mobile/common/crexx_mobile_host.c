/* cREXX License (MIT)
 * Copyright (c) 2026 the cREXX contributors
 *
 * Mobile embedding host for rxlean. See crexx_mobile_host.h for the threading
 * contract. POSIX threads are available on both Android (bionic) and iOS.
 */
#include "crexx_mobile_private.h"
#include "rxvml.h"
#include "rxbin.h"
#include "crexx_version.h"

#include <errno.h>
#include <fcntl.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/time.h>
#include <time.h>
#include <unistd.h>

#ifdef CREXX_MOBILE_HAVE_DEMO
#include "crexx_mobile_demo_blob.h"
#endif

#define CMH_QUEUE 512
#define CMH_LINE_MAX 4096
#define CMH_SCROLLBACK 2000
#define CMH_ERROR_MAX 512

typedef struct cmh_module {
    unsigned char *bytes;
    size_t length;
} cmh_module;

struct CrexxMobileHost {
    pthread_mutex_t lock;
    pthread_cond_t cond;
    CrexxAnsiTerm *term;
    int state;
    int exit_code;
    char error[CMH_ERROR_MAX];
    cmh_module *modules;
    size_t module_count, module_capacity;
    char **argv;
    int argc;
    pthread_t thread;
    int thread_started;
    int thread_done;
    /* input queue (rxconsole events) */
    crexx_mobile_event queue[CMH_QUEUE];
    int queue_head, queue_count;
    /* line mode (PULL / LINEIN) */
    char line[CMH_LINE_MAX];
    size_t line_length;
    int stdin_write_fd;
    /* console lease */
    int console_open;
    int console_handle;
    int console_generation;
    int console_modes;
    int interrupts;
    int stop_requested;
    crexx_mobile_notify_fn notify;
    void *notify_data;
    rxvml_context *ctx;     /* VM thread only */
};

/* ---- current-host binding (VM thread) ----------------------------------- */

#if defined(_MSC_VER)
#define CMH_TLS __declspec(thread)
#else
#define CMH_TLS __thread
#endif
static CMH_TLS CrexxMobileHost *cmh_current;

CrexxMobileHost *crexx_mobile_current_host(void) { return cmh_current; }

/* stdin is process-global: only one running host may redirect it. */
static pthread_mutex_t cmh_stdin_lock = PTHREAD_MUTEX_INITIALIZER;
static CrexxMobileHost *cmh_stdin_owner;

const char *crexx_mobile_version(void) { return CREXX_VERSION_DISPLAY " (rxlean mobile)"; }

size_t crexx_mobile_demo_size(void) {
#ifdef CREXX_MOBILE_HAVE_DEMO
    return sizeof(crexx_mobile_demo_rxbin);
#else
    return 0;
#endif
}

/* ---- helpers ------------------------------------------------------------- */

static void cmh_notify(CrexxMobileHost *h) {
    crexx_mobile_notify_fn fn;
    void *data;
    pthread_mutex_lock(&h->lock);
    fn = h->notify;
    data = h->notify_data;
    pthread_mutex_unlock(&h->lock);
    if (fn) fn(data);
}

static void cmh_set_error_locked(CrexxMobileHost *h, const char *text) {
    snprintf(h->error, sizeof(h->error), "%s", text ? text : "unknown error");
}

static void cmh_deadline(struct timespec *ts, int timeout_ms) {
    struct timeval now;
    gettimeofday(&now, NULL);
    ts->tv_sec = now.tv_sec + timeout_ms / 1000;
    ts->tv_nsec = (long)now.tv_usec * 1000L + (long)(timeout_ms % 1000) * 1000000L;
    if (ts->tv_nsec >= 1000000000L) { ts->tv_sec++; ts->tv_nsec -= 1000000000L; }
}

static char *cmh_strdup(const char *text) {
    size_t n;
    char *copy;
    if (!text) return NULL;
    n = strlen(text);
    if (n > CREXX_MOBILE_TEXT_MAX) n = CREXX_MOBILE_TEXT_MAX;
    copy = (char *)malloc(n + 1);
    if (!copy) return NULL;
    memcpy(copy, text, n);
    copy[n] = 0;
    return copy;
}

/* Queue an event (lock held). Coalesces consecutive resizes; drops the
 * oldest non-interrupt event when full so input never blocks the UI. */
static void cmh_push_locked(CrexxMobileHost *h, const crexx_mobile_event *event) {
    int slot;
    if (event->kind == CMH_EV_RESIZE && h->queue_count > 0) {
        crexx_mobile_event *last = &h->queue[(h->queue_head + h->queue_count - 1) % CMH_QUEUE];
        if (last->kind == CMH_EV_RESIZE) {
            last->fields[2] = event->fields[2];
            last->fields[3] = event->fields[3];
            free(event->text);
            pthread_cond_broadcast(&h->cond);
            return;
        }
    }
    if (h->queue_count == CMH_QUEUE) {
        free(h->queue[h->queue_head].text);
        h->queue_head = (h->queue_head + 1) % CMH_QUEUE;
        h->queue_count--;
    }
    slot = (h->queue_head + h->queue_count) % CMH_QUEUE;
    h->queue[slot] = *event;
    h->queue_count++;
    pthread_cond_broadcast(&h->cond);
}

static void cmh_clear_queue_locked(CrexxMobileHost *h) {
    while (h->queue_count) {
        free(h->queue[h->queue_head].text);
        h->queue_head = (h->queue_head + 1) % CMH_QUEUE;
        h->queue_count--;
    }
    h->queue_head = 0;
}

/* Term write with lock held; translation of stderr to a tinted span. */
static void cmh_term_write_locked(CrexxMobileHost *h, int stream, const char *bytes, size_t length) {
    if (stream == RXVML_OUTPUT_STDERR && !memchr(bytes, 0x1B, length)) {
        crexx_ansi_term_write(h->term, "\x1b[91m", 5);
        crexx_ansi_term_write(h->term, bytes, length);
        crexx_ansi_term_write(h->term, "\x1b[39m", 5);
    } else {
        crexx_ansi_term_write(h->term, bytes, length);
    }
}

/* VM safe point: deliver a pending stop as a VM interrupt. */
static void cmh_safe_point(CrexxMobileHost *h) {
    int stop;
    pthread_mutex_lock(&h->lock);
    stop = h->stop_requested;
    if (stop) h->stop_requested = 0;
    pthread_mutex_unlock(&h->lock);
    if (stop && h->ctx) (void)rxvml_request_interrupt(h->ctx);
}

static int cmh_output_writer(int stream, const char *bytes, size_t length, void *userdata) {
    CrexxMobileHost *h = (CrexxMobileHost *)userdata;
    if (!h) return 1;
    if (bytes && length) {
        pthread_mutex_lock(&h->lock);
        cmh_term_write_locked(h, stream, bytes, length);
        pthread_mutex_unlock(&h->lock);
        cmh_notify(h);
    }
    cmh_safe_point(h);
    return 0;
}

/* ---- stdin redirection for line mode ------------------------------------- */

static int cmh_stdin_attach(CrexxMobileHost *h) {
    int fds[2];
    pthread_mutex_lock(&cmh_stdin_lock);
    if (cmh_stdin_owner && cmh_stdin_owner != h) {
        pthread_mutex_unlock(&cmh_stdin_lock);
        return -1;  /* another host owns stdin: PULL reads EOF */
    }
    if (pipe(fds) != 0) {
        pthread_mutex_unlock(&cmh_stdin_lock);
        return -1;
    }
    if (dup2(fds[0], STDIN_FILENO) < 0) {
        close(fds[0]);
        close(fds[1]);
        pthread_mutex_unlock(&cmh_stdin_lock);
        return -1;
    }
    close(fds[0]);
    (void)fcntl(fds[1], F_SETFD, FD_CLOEXEC);
    clearerr(stdin);
    cmh_stdin_owner = h;
    pthread_mutex_unlock(&cmh_stdin_lock);
    pthread_mutex_lock(&h->lock);
    h->stdin_write_fd = fds[1];
    pthread_mutex_unlock(&h->lock);
    return 0;
}

static void cmh_stdin_close_locked(CrexxMobileHost *h) {
    if (h->stdin_write_fd >= 0) {
        close(h->stdin_write_fd);
        h->stdin_write_fd = -1;
    }
}

static void cmh_stdin_detach(CrexxMobileHost *h) {
    int null_fd;
    pthread_mutex_lock(&h->lock);
    cmh_stdin_close_locked(h);
    pthread_mutex_unlock(&h->lock);
    pthread_mutex_lock(&cmh_stdin_lock);
    if (cmh_stdin_owner == h) {
        null_fd = open("/dev/null", O_RDONLY);
        if (null_fd >= 0) {
            dup2(null_fd, STDIN_FILENO);
            close(null_fd);
        }
        clearerr(stdin);
        cmh_stdin_owner = NULL;
    }
    pthread_mutex_unlock(&cmh_stdin_lock);
}

static void cmh_stdin_write_locked(CrexxMobileHost *h, const char *bytes, size_t length) {
    while (h->stdin_write_fd >= 0 && length) {
        ssize_t written = write(h->stdin_write_fd, bytes, length);
        if (written < 0) {
            if (errno == EINTR) continue;
            cmh_stdin_close_locked(h);
            return;
        }
        bytes += written;
        length -= (size_t)written;
    }
}

/* ---- VM thread ----------------------------------------------------------- */

static void cmh_finish(CrexxMobileHost *h, int state, int rc, const char *error) {
    pthread_mutex_lock(&h->lock);
    if (h->console_open) {
        crexx_ansi_term_write(h->term, "\x1b[0m\x1b[?25h", 10);
        if (h->console_modes & 1) crexx_ansi_term_write(h->term, "\x1b[?1049l", 8);
        h->console_open = 0;
    }
    h->state = state;
    h->exit_code = rc;
    if (error && *error) cmh_set_error_locked(h, error);
    h->thread_done = 1;
    pthread_cond_broadcast(&h->cond);
    pthread_mutex_unlock(&h->lock);
    cmh_notify(h);
}

static void *cmh_thread_main(void *arg) {
    CrexxMobileHost *h = (CrexxMobileHost *)arg;
    rxvml_context *ctx;
    const char *message = NULL;
    int program_rc = 0, rc;
    size_t i;
    char error[CMH_ERROR_MAX];

    error[0] = 0;
    cmh_current = h;
    crexx_mobile_rxconsole_register();
    (void)cmh_stdin_attach(h);
    ctx = rxvml_create(NULL, 0);
    if (!ctx) {
        cmh_stdin_detach(h);
        cmh_current = NULL;
        cmh_finish(h, CREXX_MOBILE_FAILED, -1, "cannot create rxlean VM context");
        return NULL;
    }
    h->ctx = ctx;
    rxvml_set_context_output_writer(ctx, cmh_output_writer, h);
    for (i = 0; i < h->module_count; ++i) {
        if (rxvml_load_module_buffer(ctx, h->modules[i].bytes, h->modules[i].length) <= 0) {
            const char *detail = rxbin_last_error();
            snprintf(error, sizeof(error), "cannot load RXBIN module %lu: %s",
                     (unsigned long)(i + 1), detail ? detail : "invalid image");
            break;
        }
    }
    if (error[0]) {
        rc = CREXX_MOBILE_FAILED;
        program_rc = -1;
    } else {
        rc = rxvml_run(ctx, h->argc, (const char **)h->argv, &program_rc);
        if (rc) {
            rxvml_last_error(ctx, &message);
            snprintf(error, sizeof(error), "%s", message ? message : "rxlean run failed");
            rc = CREXX_MOBILE_FAILED;
        } else {
            rc = CREXX_MOBILE_FINISHED;
        }
    }
    fflush(stdout);
    fflush(stderr);
    rxvml_set_context_output_writer(ctx, NULL, NULL);
    h->ctx = NULL;
    rxvml_destroy(ctx);
    cmh_stdin_detach(h);
    cmh_current = NULL;
    if (rc == CREXX_MOBILE_FAILED) {
        pthread_mutex_lock(&h->lock);
        crexx_ansi_term_write(h->term, "\r\n\x1b[1;91m[cREXX] ", 17);
        crexx_ansi_term_write(h->term, error, strlen(error));
        crexx_ansi_term_write(h->term, "\x1b[0m\r\n", 6);
        pthread_mutex_unlock(&h->lock);
    }
    cmh_finish(h, rc, program_rc, error);
    return NULL;
}

/* ---- lifecycle ----------------------------------------------------------- */

CrexxMobileHost *crexx_mobile_host_create(int cols, int rows) {
    CrexxMobileHost *h = (CrexxMobileHost *)calloc(1, sizeof(*h));
    if (!h) return NULL;
    h->term = crexx_ansi_term_create(cols, rows, CMH_SCROLLBACK);
    if (!h->term) { free(h); return NULL; }
    if (pthread_mutex_init(&h->lock, NULL) != 0) {
        crexx_ansi_term_destroy(h->term);
        free(h);
        return NULL;
    }
    if (pthread_cond_init(&h->cond, NULL) != 0) {
        pthread_mutex_destroy(&h->lock);
        crexx_ansi_term_destroy(h->term);
        free(h);
        return NULL;
    }
    h->stdin_write_fd = -1;
    h->state = CREXX_MOBILE_IDLE;
    return h;
}

static void cmh_free_program(CrexxMobileHost *h) {
    size_t i;
    int a;
    for (i = 0; i < h->module_count; ++i) free(h->modules[i].bytes);
    free(h->modules);
    h->modules = NULL;
    h->module_count = h->module_capacity = 0;
    for (a = 0; a < h->argc; ++a) free(h->argv[a]);
    free(h->argv);
    h->argv = NULL;
    h->argc = 0;
}

int crexx_mobile_host_destroy(CrexxMobileHost *h, int timeout_ms) {
    int state;
    if (!h) return 0;
    pthread_mutex_lock(&h->lock);
    if (h->thread_started && !h->thread_done) {
        h->stop_requested = 1;
        h->interrupts = 2;
        {
            crexx_mobile_event ev;
            memset(&ev, 0, sizeof(ev));
            ev.kind = CMH_EV_DISCONNECT;
            cmh_push_locked(h, &ev);
        }
        cmh_stdin_close_locked(h);
        if (timeout_ms < 0) {
            while (!h->thread_done) pthread_cond_wait(&h->cond, &h->lock);
        } else {
            struct timespec deadline;
            cmh_deadline(&deadline, timeout_ms);
            while (!h->thread_done) {
                if (pthread_cond_timedwait(&h->cond, &h->lock, &deadline) == ETIMEDOUT) break;
            }
        }
    }
    state = h->thread_started && !h->thread_done;
    pthread_mutex_unlock(&h->lock);
    if (state) return -1;  /* never free under a live VM thread */
    if (h->thread_started) pthread_join(h->thread, NULL);
    pthread_mutex_lock(&h->lock);
    cmh_clear_queue_locked(h);
    pthread_mutex_unlock(&h->lock);
    cmh_free_program(h);
    crexx_ansi_term_destroy(h->term);
    pthread_cond_destroy(&h->cond);
    pthread_mutex_destroy(&h->lock);
    free(h);
    return 0;
}

int crexx_mobile_host_add_module(CrexxMobileHost *h, const void *bytes, size_t length) {
    cmh_module *grown;
    unsigned char *copy;
    if (!h || !bytes || !length) return -1;
    pthread_mutex_lock(&h->lock);
    if (h->state != CREXX_MOBILE_IDLE) { pthread_mutex_unlock(&h->lock); return -1; }
    if (h->module_count == h->module_capacity) {
        size_t capacity = h->module_capacity ? h->module_capacity * 2 : 4;
        grown = (cmh_module *)realloc(h->modules, capacity * sizeof(*grown));
        if (!grown) { pthread_mutex_unlock(&h->lock); return -1; }
        h->modules = grown;
        h->module_capacity = capacity;
    }
    copy = (unsigned char *)malloc(length);
    if (!copy) { pthread_mutex_unlock(&h->lock); return -1; }
    memcpy(copy, bytes, length);
    h->modules[h->module_count].bytes = copy;
    h->modules[h->module_count].length = length;
    h->module_count++;
    pthread_mutex_unlock(&h->lock);
    return 0;
}

int crexx_mobile_host_add_demo(CrexxMobileHost *h) {
#ifdef CREXX_MOBILE_HAVE_DEMO
    return crexx_mobile_host_add_module(h, crexx_mobile_demo_rxbin, sizeof(crexx_mobile_demo_rxbin));
#else
    (void)h;
    return -1;
#endif
}

int crexx_mobile_host_start(CrexxMobileHost *h, int argc, const char *const *argv) {
    int a, rc;
    pthread_attr_t attr;
    if (!h) return -1;
    pthread_mutex_lock(&h->lock);
    if (h->state != CREXX_MOBILE_IDLE || !h->module_count || h->thread_started) {
        cmh_set_error_locked(h, h->module_count ? "host is not idle" : "no RXBIN modules added");
        pthread_mutex_unlock(&h->lock);
        return -1;
    }
    if (argc < 0) argc = 0;
    h->argv = argc ? (char **)calloc((size_t)argc + 1, sizeof(char *)) : NULL;
    if (argc && !h->argv) { pthread_mutex_unlock(&h->lock); return -1; }
    for (a = 0; a < argc; ++a) {
        const char *text = argv && argv[a] ? argv[a] : "";
        h->argv[a] = (char *)malloc(strlen(text) + 1);
        if (!h->argv[a]) { h->argc = a; pthread_mutex_unlock(&h->lock); return -1; }
        strcpy(h->argv[a], text);
    }
    h->argc = argc;
    h->state = CREXX_MOBILE_RUNNING;
    h->exit_code = 0;
    h->error[0] = 0;
    h->thread_done = 0;
    h->stop_requested = 0;
    h->interrupts = 0;
    h->line_length = 0;
    cmh_clear_queue_locked(h);
    pthread_attr_init(&attr);
    /* rxlean recursion (REXX procedure calls, PARSE) needs a generous stack;
     * mobile secondary threads default to 512 KiB-1 MiB. */
    pthread_attr_setstacksize(&attr, (size_t)16 * 1024 * 1024);
    rc = pthread_create(&h->thread, &attr, cmh_thread_main, h);
    pthread_attr_destroy(&attr);
    if (rc != 0) {
        h->state = CREXX_MOBILE_FAILED;
        cmh_set_error_locked(h, "cannot start VM thread");
        pthread_mutex_unlock(&h->lock);
        return -1;
    }
    h->thread_started = 1;
    pthread_mutex_unlock(&h->lock);
    return 0;
}

int crexx_mobile_host_state(CrexxMobileHost *h) {
    int state;
    if (!h) return CREXX_MOBILE_FAILED;
    pthread_mutex_lock(&h->lock);
    state = h->state;
    pthread_mutex_unlock(&h->lock);
    return state;
}

int crexx_mobile_host_exit_code(CrexxMobileHost *h) {
    int rc;
    if (!h) return -1;
    pthread_mutex_lock(&h->lock);
    rc = h->exit_code;
    pthread_mutex_unlock(&h->lock);
    return rc;
}

size_t crexx_mobile_host_error(CrexxMobileHost *h, char *out, size_t capacity) {
    size_t n;
    if (!h || !out || !capacity) return 0;
    pthread_mutex_lock(&h->lock);
    n = strlen(h->error);
    if (n >= capacity) n = capacity - 1;
    memcpy(out, h->error, n);
    out[n] = 0;
    pthread_mutex_unlock(&h->lock);
    return n;
}

int crexx_mobile_host_wait(CrexxMobileHost *h, int timeout_ms) {
    int state;
    if (!h) return CREXX_MOBILE_FAILED;
    pthread_mutex_lock(&h->lock);
    if (timeout_ms < 0) {
        while (h->state == CREXX_MOBILE_RUNNING) pthread_cond_wait(&h->cond, &h->lock);
    } else {
        struct timespec deadline;
        cmh_deadline(&deadline, timeout_ms);
        while (h->state == CREXX_MOBILE_RUNNING) {
            if (pthread_cond_timedwait(&h->cond, &h->lock, &deadline) == ETIMEDOUT) break;
        }
    }
    state = h->state;
    pthread_mutex_unlock(&h->lock);
    return state;
}

int crexx_mobile_host_reset(CrexxMobileHost *h) {
    if (!h) return -1;
    pthread_mutex_lock(&h->lock);
    if (h->state == CREXX_MOBILE_RUNNING) { pthread_mutex_unlock(&h->lock); return -1; }
    pthread_mutex_unlock(&h->lock);
    if (h->thread_started) {
        pthread_join(h->thread, NULL);
        h->thread_started = 0;
    }
    pthread_mutex_lock(&h->lock);
    cmh_free_program(h);
    cmh_clear_queue_locked(h);
    h->state = CREXX_MOBILE_IDLE;
    h->exit_code = 0;
    h->error[0] = 0;
    h->thread_done = 0;
    h->line_length = 0;
    h->console_open = 0;
    crexx_ansi_term_reset(h->term, 1);
    pthread_mutex_unlock(&h->lock);
    cmh_notify(h);
    return 0;
}

/* ---- input --------------------------------------------------------------- */

static void cmh_line_backspace_locked(CrexxMobileHost *h) {
    if (!h->line_length) return;
    /* Remove one UTF-8 scalar. */
    do {
        h->line_length--;
    } while (h->line_length && ((unsigned char)h->line[h->line_length] & 0xC0u) == 0x80u);
    crexx_ansi_term_write(h->term, "\b \b", 3);
}

static void cmh_line_enter_locked(CrexxMobileHost *h) {
    crexx_ansi_term_write(h->term, "\r\n", 2);
    cmh_stdin_write_locked(h, h->line, h->line_length);
    cmh_stdin_write_locked(h, "\n", 1);
    h->line_length = 0;
}

static void cmh_line_text_locked(CrexxMobileHost *h, const char *text) {
    const char *p;
    for (p = text; *p; ++p) {
        if (*p == '\n' || *p == '\r') { cmh_line_enter_locked(h); continue; }
        if (h->line_length + 1 < CMH_LINE_MAX) {
            h->line[h->line_length++] = *p;
            crexx_ansi_term_write(h->term, p, 1);
        }
    }
}

void crexx_mobile_host_send_key(CrexxMobileHost *h, const char *name, int modifiers) {
    crexx_mobile_event ev;
    int changed = 0;
    if (!h || !name || !*name) return;
    pthread_mutex_lock(&h->lock);
    if (h->console_open) {
        memset(&ev, 0, sizeof(ev));
        ev.kind = CMH_EV_KEY;
        ev.fields[4] = modifiers & 7;
        ev.fields[7] = 1;
        ev.text = cmh_strdup(name);
        cmh_push_locked(h, &ev);
    } else if (h->state == CREXX_MOBILE_RUNNING) {
        if (!strcmp(name, "Enter")) { cmh_line_enter_locked(h); changed = 1; }
        else if (!strcmp(name, "Backspace")) { cmh_line_backspace_locked(h); changed = 1; }
        else if (!strcmp(name, "Tab")) { cmh_line_text_locked(h, "\t"); changed = 1; }
    }
    pthread_mutex_unlock(&h->lock);
    if (changed) cmh_notify(h);
}

void crexx_mobile_host_send_text(CrexxMobileHost *h, const char *utf8) {
    crexx_mobile_event ev;
    int changed = 0;
    if (!h || !utf8 || !*utf8) return;
    pthread_mutex_lock(&h->lock);
    if (h->console_open) {
        memset(&ev, 0, sizeof(ev));
        ev.kind = CMH_EV_TEXT;
        ev.text = cmh_strdup(utf8);
        cmh_push_locked(h, &ev);
    } else if (h->state == CREXX_MOBILE_RUNNING) {
        cmh_line_text_locked(h, utf8);
        changed = 1;
    }
    pthread_mutex_unlock(&h->lock);
    if (changed) cmh_notify(h);
}

void crexx_mobile_host_send_paste(CrexxMobileHost *h, const char *utf8) {
    crexx_mobile_event ev;
    if (!h || !utf8) return;
    pthread_mutex_lock(&h->lock);
    if (h->console_open) {
        memset(&ev, 0, sizeof(ev));
        ev.kind = (h->console_modes & 8) ? CMH_EV_PASTE : CMH_EV_TEXT;
        ev.text = cmh_strdup(utf8);
        cmh_push_locked(h, &ev);
        pthread_mutex_unlock(&h->lock);
        return;
    }
    pthread_mutex_unlock(&h->lock);
    crexx_mobile_host_send_text(h, utf8);
}

static void cmh_mouse_locked(CrexxMobileHost *h, int col, int row, int phase, int held) {
    crexx_mobile_event ev;
    memset(&ev, 0, sizeof(ev));
    ev.kind = CMH_EV_MOUSE;
    ev.fields[0] = col;
    ev.fields[1] = row;
    ev.fields[5] = held;
    ev.fields[6] = 1;       /* left button */
    ev.fields[7] = phase;   /* 1 press, 2 release */
    cmh_push_locked(h, &ev);
}

void crexx_mobile_host_send_tap(CrexxMobileHost *h, int col, int row) {
    if (!h) return;
    pthread_mutex_lock(&h->lock);
    if (h->console_open && (h->console_modes & 6)) {
        cmh_mouse_locked(h, col, row, 1, 1);
        cmh_mouse_locked(h, col, row, 2, 0);
    }
    pthread_mutex_unlock(&h->lock);
}

void crexx_mobile_host_send_wheel(CrexxMobileHost *h, int col, int row, int dx, int dy) {
    crexx_mobile_event ev;
    if (!h) return;
    pthread_mutex_lock(&h->lock);
    if (h->console_open && (h->console_modes & 6)) {
        memset(&ev, 0, sizeof(ev));
        ev.kind = CMH_EV_WHEEL;
        ev.fields[0] = col;
        ev.fields[1] = row;
        ev.fields[8] = dx;
        ev.fields[9] = dy;
        cmh_push_locked(h, &ev);
        pthread_mutex_unlock(&h->lock);
        return;
    }
    pthread_mutex_unlock(&h->lock);
    if (dy) crexx_mobile_host_scroll_view(h, -dy);
}

void crexx_mobile_host_resize(CrexxMobileHost *h, int cols, int rows) {
    crexx_mobile_event ev;
    CrexxAnsiInfo info;
    if (!h || cols < 1 || rows < 1) return;
    pthread_mutex_lock(&h->lock);
    crexx_ansi_term_info(h->term, &info);
    if (info.cols != cols || info.rows != rows) {
        crexx_ansi_term_resize(h->term, cols, rows);
        crexx_ansi_term_info(h->term, &info);
        if (h->console_open) {
            memset(&ev, 0, sizeof(ev));
            ev.kind = CMH_EV_RESIZE;
            ev.fields[2] = info.cols;
            ev.fields[3] = info.rows;
            cmh_push_locked(h, &ev);
        }
    }
    pthread_mutex_unlock(&h->lock);
    cmh_notify(h);
}

void crexx_mobile_host_interrupt(CrexxMobileHost *h) {
    crexx_mobile_event ev;
    if (!h) return;
    pthread_mutex_lock(&h->lock);
    if (h->state != CREXX_MOBILE_RUNNING) { pthread_mutex_unlock(&h->lock); return; }
    h->interrupts++;
    if (h->console_open && h->interrupts < 2) {
        /* First Stop is an rxconsole event the program may handle. */
        memset(&ev, 0, sizeof(ev));
        ev.kind = CMH_EV_INTERRUPT;
        cmh_push_locked(h, &ev);
    } else {
        h->stop_requested = 1;
        crexx_ansi_term_write(h->term, "^C", 2);
        cmh_stdin_close_locked(h);  /* unblock PULL/LINEIN with EOF */
        pthread_cond_broadcast(&h->cond);
    }
    pthread_mutex_unlock(&h->lock);
    cmh_notify(h);
}

/* ---- rendering ----------------------------------------------------------- */

uint64_t crexx_mobile_host_generation(CrexxMobileHost *h) {
    uint64_t g;
    if (!h) return 0;
    pthread_mutex_lock(&h->lock);
    g = crexx_ansi_term_generation(h->term) + (uint64_t)h->state * 0x100000000ull;
    pthread_mutex_unlock(&h->lock);
    return g;
}

long crexx_mobile_host_snapshot(CrexxMobileHost *h, CrexxAnsiCell *cells,
                                size_t capacity, CrexxAnsiInfo *info) {
    long n = -1;
    CrexxAnsiInfo local;
    if (!h) return -1;
    pthread_mutex_lock(&h->lock);
    crexx_ansi_term_info(h->term, &local);
    if (cells) n = crexx_ansi_term_snapshot(h->term, cells, capacity);
    pthread_mutex_unlock(&h->lock);
    if (info) *info = local;
    return n;
}

size_t crexx_mobile_host_row_text(CrexxMobileHost *h, int row, char *out, size_t capacity) {
    size_t n;
    if (!h) return 0;
    pthread_mutex_lock(&h->lock);
    n = crexx_ansi_term_row_text(h->term, row, out, capacity);
    pthread_mutex_unlock(&h->lock);
    return n;
}

int crexx_mobile_host_scroll_view(CrexxMobileHost *h, int delta) {
    int offset;
    if (!h) return 0;
    pthread_mutex_lock(&h->lock);
    offset = crexx_ansi_term_scroll_view(h->term, delta);
    pthread_mutex_unlock(&h->lock);
    cmh_notify(h);
    return offset;
}

void crexx_mobile_host_set_theme(CrexxMobileHost *h, uint32_t fg, uint32_t bg) {
    if (!h) return;
    pthread_mutex_lock(&h->lock);
    crexx_ansi_term_set_theme(h->term, fg, bg);
    pthread_mutex_unlock(&h->lock);
    cmh_notify(h);
}

int crexx_mobile_host_console_open(CrexxMobileHost *h) {
    int open;
    if (!h) return 0;
    pthread_mutex_lock(&h->lock);
    open = h->console_open;
    pthread_mutex_unlock(&h->lock);
    return open;
}

void crexx_mobile_host_set_notify(CrexxMobileHost *h, crexx_mobile_notify_fn fn, void *userdata) {
    if (!h) return;
    pthread_mutex_lock(&h->lock);
    h->notify = fn;
    h->notify_data = userdata;
    pthread_mutex_unlock(&h->lock);
}

/* ---- rxconsole lease (VM thread) ----------------------------------------- */

static void cmh_apply_modes_locked(CrexxMobileHost *h, int old_modes, int modes) {
    if ((old_modes ^ modes) & 1)
        crexx_ansi_term_write(h->term, (modes & 1) ? "\x1b[?1049h" : "\x1b[?1049l", 8);
    crexx_ansi_term_write(h->term, (modes & 6) ? "\x1b[?1002h" : "\x1b[?1002l", 8);
    crexx_ansi_term_write(h->term, (modes & 8) ? "\x1b[?2004h" : "\x1b[?2004l", 8);
}

int crexx_mobile_console_open(CrexxMobileHost *h, int modes) {
    int handle;
    if (!h || modes < 0 || modes > 15) return -1;
    pthread_mutex_lock(&h->lock);
    if (h->console_open) { pthread_mutex_unlock(&h->lock); return -3; }
    if (h->console_generation == 0x7FFFFFFF) { pthread_mutex_unlock(&h->lock); return -5; }
    handle = ++h->console_generation;
    h->console_open = 1;
    h->console_handle = handle;
    h->console_modes = 0;
    h->interrupts = 0;
    h->line_length = 0;
    cmh_apply_modes_locked(h, 0, modes);
    h->console_modes = modes;
    pthread_mutex_unlock(&h->lock);
    cmh_notify(h);
    return handle;
}

static int cmh_lease_locked(CrexxMobileHost *h, int handle) {
    return h->console_open && handle == h->console_handle;
}

int crexx_mobile_console_close(CrexxMobileHost *h, int handle) {
    pthread_mutex_lock(&h->lock);
    if (!cmh_lease_locked(h, handle)) { pthread_mutex_unlock(&h->lock); return -1; }
    crexx_ansi_term_write(h->term, "\x1b[?1002l\x1b[?2004l\x1b[0m\x1b[?25h", 26);
    if (h->console_modes & 1) crexx_ansi_term_write(h->term, "\x1b[?1049l", 8);
    h->console_open = 0;
    h->console_modes = 0;
    cmh_clear_queue_locked(h);
    pthread_mutex_unlock(&h->lock);
    cmh_notify(h);
    return 0;
}

int crexx_mobile_console_modes(CrexxMobileHost *h, int handle, int modes) {
    pthread_mutex_lock(&h->lock);
    if (!cmh_lease_locked(h, handle)) { pthread_mutex_unlock(&h->lock); return -1; }
    cmh_apply_modes_locked(h, h->console_modes, modes);
    h->console_modes = modes;
    pthread_mutex_unlock(&h->lock);
    cmh_notify(h);
    return 0;
}

int crexx_mobile_console_size(CrexxMobileHost *h, int handle, int *cols, int *rows) {
    CrexxAnsiInfo info;
    pthread_mutex_lock(&h->lock);
    if (!cmh_lease_locked(h, handle)) { pthread_mutex_unlock(&h->lock); return -1; }
    crexx_ansi_term_info(h->term, &info);
    *cols = info.cols;
    *rows = info.rows;
    pthread_mutex_unlock(&h->lock);
    return 0;
}

int crexx_mobile_console_caps(CrexxMobileHost *h, int handle) {
    int caps = 1 | 2 | 4 | 8 | 16 | 32;
    if (handle == 0) return caps;
    if (!h) return -1;
    pthread_mutex_lock(&h->lock);
    if (!cmh_lease_locked(h, handle)) caps = -1;
    pthread_mutex_unlock(&h->lock);
    return caps;
}

int crexx_mobile_console_write(CrexxMobileHost *h, int handle, const char *bytes, size_t length) {
    if (length > 1048576) return -5;
    pthread_mutex_lock(&h->lock);
    if (!cmh_lease_locked(h, handle)) { pthread_mutex_unlock(&h->lock); return -1; }
    crexx_ansi_term_write(h->term, bytes, length);
    pthread_mutex_unlock(&h->lock);
    cmh_notify(h);
    cmh_safe_point(h);
    return 0;
}

int crexx_mobile_console_poll(CrexxMobileHost *h, int handle, int timeout_ms,
                              crexx_mobile_event *event) {
    int rc = 0;
    struct timespec deadline;
    memset(event, 0, sizeof(*event));
    cmh_safe_point(h);
    pthread_mutex_lock(&h->lock);
    if (!cmh_lease_locked(h, handle)) { pthread_mutex_unlock(&h->lock); return -1; }
    if (timeout_ms > 0) cmh_deadline(&deadline, timeout_ms);
    while (!h->queue_count && !h->stop_requested && timeout_ms != 0) {
        if (timeout_ms < 0) {
            pthread_cond_wait(&h->cond, &h->lock);
        } else if (pthread_cond_timedwait(&h->cond, &h->lock, &deadline) == ETIMEDOUT) {
            break;
        }
    }
    if (h->queue_count) {
        *event = h->queue[h->queue_head];
        memset(&h->queue[h->queue_head], 0, sizeof(h->queue[h->queue_head]));
        h->queue_head = (h->queue_head + 1) % CMH_QUEUE;
        h->queue_count--;
        rc = event->kind;
    } else if (h->stop_requested) {
        event->kind = CMH_EV_INTERRUPT;
        rc = CMH_EV_INTERRUPT;
    }
    pthread_mutex_unlock(&h->lock);
    cmh_safe_point(h);
    return rc;
}

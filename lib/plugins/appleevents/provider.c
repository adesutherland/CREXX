#include "crexxpa.h"
#include "engine.h"
#include <stdlib.h>

#if defined(CREXX_VM_SINGLE_THREADED)
#define RXAE_THREAD_LOCAL
#elif defined(_MSC_VER)
#define RXAE_THREAD_LOCAL __declspec(thread)
#elif defined(__STDC_VERSION__) && __STDC_VERSION__ >= 201112L && !defined(__STDC_NO_THREADS__)
#define RXAE_THREAD_LOCAL _Thread_local
#else
#define RXAE_THREAD_LOCAL __thread
#endif

typedef struct {
    const rxpa_host_services_v1 *host;
    void *engine;
} Session;

static RXAE_THREAD_LOCAL Session *current;

static void *unsupported(void) { return NULL; }
static void *create(const rxpa_host_services_v1 *host) {
    if (!rxpa_host_has_string_view(host) || !rxpa_host_has_string_set(host)) return NULL;
    Session *s = calloc(1, sizeof(*s));
    if (s) {
        s->host = host;
        s->engine = ae_create();
        if (!s->engine) { free(s); return NULL; }
    }
    return s;
}
static void destroy(void *opaque) {
    Session *s = opaque;
    if (s) { ae_destroy(s->engine); free(s); }
}
static int enter(void *vm, uint32_t caps, void **previous) {
    if (!vm || !previous || (caps & RXPA_PROCEDURE_CAP_SESSION_AFFINE) == 0u) return -1;
    *previous = current;
    current = vm;
    return 0;
}
static void leave(void *previous) { current = previous; }
static uint32_t capabilities(const char *name) {
    return name ? (RXPA_PROCEDURE_CAP_SESSION_AFFINE | RXPA_PROCEDURE_CAP_MAIN_THREAD) : 0u;
}
RXPA_PLUGIN_SESSION_WITH_HOST(unsupported, destroy, enter, leave, capabilities, create)

static Text read_text(rxpa_attribute_value value) {
    Text text = {0};
    if (!value || !current || !current->host ||
        current->host->string_view(value, &text.data, &text.length)) {
        return (Text){NULL, 1};
    }
    return text;
}
static void write_text(void *context, int index, Text text) {
    rxpa_attribute_value *fields = context;
    if (!fields || index < 0 || index >= 3 || !fields[index] || !current || !current->host) return;
    SETSTRINGLENGTH(current->host, fields[index], text.data, text.length);
}

PROCEDURE(command) {
    rxinteger raw_count;
    size_t count = 0u;
    Text *items = NULL;
    rxpa_attribute_value outputs[3];
    int status;

    if (NUM_ARGS != 7 || !_arg || !current || !current->host ||
        !ARG0 || !ARG1 || !ARG2 || !ARG3 || !ARG4 || !ARG5 || !ARG6) {
        RETURNSIGNAL(SIGNAL_INVALID_ARGUMENTS, "Invalid Apple Events request")
    }
    raw_count = GETARRAYHI(ARG3);
    if (raw_count < 0) {
        RETURNSIGNAL(SIGNAL_INVALID_ARGUMENTS, "Invalid Apple Events binding count")
    }
    count = (size_t)raw_count;
    if (count > 0u) {
        items = calloc(count, sizeof(*items));
        if (!items) {
            RETURNSIGNAL(SIGNAL_FAILURE, "Out of memory allocating Apple Events bindings")
        }
        for (size_t i = 0u; i < count; ++i) {
            items[i] = read_text(GETATTR(ARG3, (rxinteger)i));
        }
    }
    outputs[0] = ARG4;
    outputs[1] = ARG5;
    outputs[2] = ARG6;
    status = ae_command(current->engine, read_text(ARG0), read_text(ARG1),
                        read_text(ARG2), items, count, (Output){outputs, write_text});
    free(items);
    SETINT(RETURN, status);
    RESETSIGNAL
}

LOADFUNCS
    ADDPROC(command, "rxappleevents.aecommand", "b", ".int",
            "environment=.string, operation=.string, source=.string, bindings=.string[], expose bundle=.string, expose scalar=.string, expose diagnostic=.string");
ENDLOADFUNCS

#include "crexxpa.h"
#include "engine.h"
#include <stdlib.h>

typedef struct {
    const rxpa_host_services_v1 *host;
    void *engine;
} Session;

static _Thread_local Session *current;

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
    if (!vm || !previous || caps != RXPA_PROCEDURE_CAP_SESSION_AFFINE) return -1;
    *previous = current;
    current = vm;
    return 0;
}
static void leave(void *previous) { current = previous; }
static uint32_t capabilities(const char *name) {
    return name ? RXPA_PROCEDURE_CAP_SESSION_AFFINE : 0;
}
RXPA_PLUGIN_SESSION_WITH_HOST(unsupported, destroy, enter, leave, capabilities, create)

static Text read_text(void *value) {
    Text text = {0};
    if (!value || current->host->string_view(value, &text.data, &text.length))
        return (Text){NULL, 1};
    return text;
}
static void write_text(void *context, int index, Text text) {
    void **fields = context;
    SETSTRINGLENGTH(current->host, fields[index], text.data, text.length);
}

PROCEDURE(command) {
    if (NUM_ARGS != 7 || !current) RETURNSIGNAL(SIGNAL_INVALID_ARGUMENTS, "Invalid Apple Events request")
    size_t count = GETARRAYHI(ARG3);
    Text *items = calloc(count, sizeof(*items));
    if (count && !items) RETURNSIGNAL(SIGNAL_INVALID_ARGUMENTS, "Cannot allocate bindings")
    for (size_t i = 0; i < count; ++i) items[i] = read_text(GETATTR(ARG3, i));
    int status = ae_command(current->engine, read_text(ARG0), read_text(ARG1),
                            read_text(ARG2), items, count, (Output){&ARG4, write_text});
    free(items);
    SETINT(RETURN, status);
    RESETSIGNAL
}

LOADFUNCS
    ADDPROC(command, "rxappleevents.aecommand", "b", ".int",
            "environment=.string, operation=.string, source=.string, bindings=.string[], expose bundle=.string, expose scalar=.string, expose diagnostic=.string");
ENDLOADFUNCS

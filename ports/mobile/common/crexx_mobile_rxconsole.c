/* cREXX License (MIT)
 * Copyright (c) 2026 the cREXX contributors
 *
 * Static rxconsole provider for the mobile host. It publishes the same seven
 * callables, descriptors and return conventions as lib/plugins/console, so a
 * REXX program compiled against the desktop provider runs unchanged on a
 * phone: the META_PROVIDER "rxconsole" requirement resolves to this static
 * catalogue entry instead of a dynamic .rxplugin (which iOS forbids).
 *
 * Registration is explicit (no constructors) so static archives cannot drop
 * or double-register it.
 */
#include "crexx_mobile_private.h"
#include "crexxpa.h"

#include <limits.h>
#include <stdlib.h>
#include <string.h>

#define CMC_INVALID (-1)

static CrexxMobileHost *cmc_host(void) { return crexx_mobile_current_host(); }

static void cmc_open(rxinteger _numargs, rxpa_attribute_value *_arg,
                     rxpa_attribute_value _return, rxpa_attribute_value _signal) {
    rxinteger modes = GETINT(ARG0);
    CrexxMobileHost *host = cmc_host();
    (void)_numargs;
    if (!host || modes < 0 || modes > 15) { RETURNINT(CMC_INVALID); RESETSIGNAL return; }
    RETURNINT(crexx_mobile_console_open(host, (int)modes));
    RESETSIGNAL
}

static void cmc_close(rxinteger _numargs, rxpa_attribute_value *_arg,
                      rxpa_attribute_value _return, rxpa_attribute_value _signal) {
    rxinteger handle = GETINT(ARG0);
    CrexxMobileHost *host = cmc_host();
    (void)_numargs;
    RETURNINT(host && handle > 0 && handle <= INT_MAX ?
              crexx_mobile_console_close(host, (int)handle) : CMC_INVALID);
    RESETSIGNAL
}

static void cmc_modes(rxinteger _numargs, rxpa_attribute_value *_arg,
                      rxpa_attribute_value _return, rxpa_attribute_value _signal) {
    rxinteger handle = GETINT(ARG0), modes = GETINT(ARG1);
    CrexxMobileHost *host = cmc_host();
    (void)_numargs;
    if (!host || handle <= 0 || handle > INT_MAX || modes < 0 || modes > 15) {
        RETURNINT(CMC_INVALID); RESETSIGNAL return;
    }
    RETURNINT(crexx_mobile_console_modes(host, (int)handle, (int)modes));
    RESETSIGNAL
}

static void cmc_size(rxinteger _numargs, rxpa_attribute_value *_arg,
                     rxpa_attribute_value _return, rxpa_attribute_value _signal) {
    rxinteger handle = GETINT(ARG0);
    CrexxMobileHost *host = cmc_host();
    int cols = 0, rows = 0, rc = CMC_INVALID;
    (void)_numargs;
    if (host && handle > 0 && handle <= INT_MAX)
        rc = crexx_mobile_console_size(host, (int)handle, &cols, &rows);
    if (rc < 0) { cols = 0; rows = 0; }
    SETINT(ARG1, cols);
    SETINT(ARG2, rows);
    RETURNINT(rc);
    RESETSIGNAL
}

static void cmc_caps(rxinteger _numargs, rxpa_attribute_value *_arg,
                     rxpa_attribute_value _return, rxpa_attribute_value _signal) {
    rxinteger handle = GETINT(ARG0);
    CrexxMobileHost *host = cmc_host();
    (void)_numargs;
    if (handle < 0 || handle > INT_MAX) { RETURNINT(CMC_INVALID); RESETSIGNAL return; }
    RETURNINT(crexx_mobile_console_caps(host, (int)handle));
    RESETSIGNAL
}

static void cmc_write(rxinteger _numargs, rxpa_attribute_value *_arg,
                      rxpa_attribute_value _return, rxpa_attribute_value _signal) {
    rxinteger handle = GETINT(ARG0);
    const char *text = GETSTRING(ARG1);
    CrexxMobileHost *host = cmc_host();
    (void)_numargs;
    if (!host || handle <= 0 || handle > INT_MAX || !text) { RETURNINT(CMC_INVALID); RESETSIGNAL return; }
    RETURNINT(crexx_mobile_console_write(host, (int)handle, text, strlen(text)));
    RESETSIGNAL
}

static void cmc_poll(rxinteger _numargs, rxpa_attribute_value *_arg,
                     rxpa_attribute_value _return, rxpa_attribute_value _signal) {
    rxinteger handle = GETINT(ARG0), timeout = GETINT(ARG1);
    CrexxMobileHost *host = cmc_host();
    crexx_mobile_event event;
    int i, rc = CMC_INVALID;
    (void)_numargs;
    memset(&event, 0, sizeof(event));
    if (host && handle > 0 && handle <= INT_MAX && timeout >= -1 && timeout <= INT_MAX)
        rc = crexx_mobile_console_poll(host, (int)handle, (int)timeout, &event);
    if (rc <= 0) {
        free(event.text);
        memset(&event, 0, sizeof(event));
    }
    SETARRAYHI(ARG2, 10);
    for (i = 0; i < 10; ++i) SETIARRAY(ARG2, i, event.fields[i]);
    SETSTRING(ARG3, event.text ? event.text : "");
    free(event.text);
    RETURNINT(rc);
    RESETSIGNAL
}

void crexx_mobile_rxconsole_register(void) {
    static int registered;
    static const char id[] = "rxconsole";
    if (registered) return;
    registered = 1;
    rxpa_addfunc_for_plugin(id, cmc_open, "rxconsole.open", "b", ".int", "modes=.int");
    rxpa_addfunc_for_plugin(id, cmc_close, "rxconsole.close", "b", ".int", "handle=.int");
    rxpa_addfunc_for_plugin(id, cmc_modes, "rxconsole.modes", "b", ".int", "handle=.int,modes=.int");
    rxpa_addfunc_for_plugin(id, cmc_size, "rxconsole.size", "b", ".int",
                            "handle=.int,expose columns=.int,expose rows=.int");
    rxpa_addfunc_for_plugin(id, cmc_caps, "rxconsole.capabilities", "b", ".int", "handle=.int");
    rxpa_addfunc_for_plugin(id, cmc_write, "rxconsole.write", "b", ".int", "handle=.int,text=.string");
    rxpa_addfunc_for_plugin(id, cmc_poll, "rxconsole.poll", "b", ".int",
                            "handle=.int,timeout=.int,expose fields=.int[],expose text=.string");
}

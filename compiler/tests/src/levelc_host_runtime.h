#ifndef CREXX_TEST_LEVELC_HOST_RUNTIME_H
#define CREXX_TEST_LEVELC_HOST_RUNTIME_H

#include "rxvml.h"

#ifndef CREXX_TEST_BINDIR
#define CREXX_TEST_BINDIR "."
#endif

/* Embedded hosts load the Classic runtime explicitly before the program.
 * Keep the caller's VM error intact if any module fails to load. */
static int load_levelc_runtime(rxvml_context *ctx) {
    return rxvml_load_module_file(ctx, CREXX_TEST_BINDIR "/library.rxbin") > 0 &&
           rxvml_load_module_file(ctx, CREXX_TEST_BINDIR "/classlib.rxbin") > 0 &&
           rxvml_load_module_file(ctx, CREXX_TEST_BINDIR "/rxfnsc.rxbin") > 0 &&
           rxvml_load_module_file(ctx, CREXX_TEST_BINDIR "/llctarget.rxbin") > 0 &&
           rxvml_load_module_file(ctx, CREXX_TEST_BINDIR "/rxunicode-core.rxbin") > 0;
}

#endif

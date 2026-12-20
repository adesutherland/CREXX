/*
 * cREXX License (MIT)
 *
 * Copyright (c) 2020-2026 Adrian Sutherland, Peter Jacob, René Jansen
 *
 * Permission is hereby granted, free of charge, to any person obtaining a copy
 * of this software and associated documentation files (the "Software"), to deal
 * in the Software without restriction, including without limitation the rights
 * to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
 * copies of the Software, and to permit persons to whom the Software is
 * furnished to do so, subject to the following conditions:
 *
 * The above copyright notice and this permission notice shall be included in all
 * copies or substantial portions of the Software.
 *
 * THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
 * IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
 * FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
 * AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
 * LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
 * OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE
 * SOFTWARE.
 */

/* Zero-LLVM standalone runtime launcher for rxforge native & wasm32 executables. */

#include "crexx_build_identity.h"
#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifdef _WIN32
#include <windows.h>
#endif

#include "platform.h"
#include "rxvmintp.h"
#include "rxvmplugin_framework.h"
#include "rxvm.h"
#include "jit/rxvm_jit_auto.h"

static char *forge_dup_str(const char *s) {
    size_t len;
    char *copy;
    if (!s) return NULL;
    len = strlen(s) + 1u;
    copy = (char *)malloc(len);
    if (copy) memcpy(copy, s, len);
    return copy;
}

static void forge_wrapper_help(void) {
    printf("cREXX Forged Native Executable\n"
        "Version : %s\n"
        "cREXX Wrapper Options :\n"
        "  --h              Prints this Help Message\n"
        "  --c              Prints Copyright & License Details\n"
        "  --v              Prints cREXX Runtime Version\n"
        "  --l location     Working Location (directory)\n"
#ifndef CREXX_VM_STATIC_ONLY
        "  --p plugin       Load VM Plugin (e.g. alternate decimal provider)\n"
#endif
        "  --autoload       Enable runtime RXBIN dependency autoload\n"
        "  --no-autoload    Disable runtime RXBIN dependency autoload (default)\n"
        "  --no-jit         Force pure bytecode interpreter fallback (disable forged fns)\n"
        "  --a, --          End wrapper options and pass remaining flags to program\n\n"
        "Wrapper options (if any) must precede program arguments.\n", crexx_build_display);
}

int rxvm_forge_entry_main(int argc, char **argv, uint32_t pkg_count,
                          const rxvm_forge_package_v1 *const *pkgs) {
    rxvm_context context;
    int i;
    int rc;
    uint32_t pk;
    int used_dyn_plugin = 0;
    int is_stripped_pkg = 0;

    platform_install_signal_handlers();

#ifdef _WIN32
    SetConsoleOutputCP(CP_UTF8);
#ifndef ENABLE_VIRTUAL_TERMINAL_PROCESSING
#define ENABLE_VIRTUAL_TERMINAL_PROCESSING 0x0004
#endif
    {
        HANDLE hOut = GetStdHandle(STD_OUTPUT_HANDLE);
        DWORD dwMode = 0;
        if (hOut != INVALID_HANDLE_VALUE && GetConsoleMode(hOut, &dwMode)) {
            dwMode |= ENABLE_VIRTUAL_TERMINAL_PROCESSING;
            SetConsoleMode(hOut, dwMode);
        }
    }
#endif

    if (!pkgs || pkg_count == 0u) {
        fprintf(stderr, "ERROR: forged executable contains no RXFORGE packages\n");
        return 2;
    }
    for (pk = 0u; pk < pkg_count; ++pk) {
        if (pkgs[pk] && pkgs[pk]->header &&
            (pkgs[pk]->header->flags & RXVM_FORGE_PKG_FLAG_STRIPPED) != 0u) {
            is_stripped_pkg = 1;
            break;
        }
    }

    rxinimod(&context);
    if (rxvm_signal_bind_process_main(&context) != 0) {
        fprintf(stderr, "ERROR: process-main VM interrupt target is already bound\n");
        rxfremod(&context);
        return 2;
    }
    context.autoload_enabled = 0u;

    /* Register built-in static decimal backend first; --p may override it below. */
    CALL_PLUGIN_INITIALIZER(CREXX_STATIC_DECIMAL_PLUGIN_ID);

    for (i = 1; i < argc && argv[i][0] == '-' && argv[i][1] == '-'; i++) {
        if (strcmp(argv[i], "--a") == 0 || strcmp(argv[i], "--") == 0) {
            i++;
            break;
        }
        if (strcmp(argv[i], "--h") == 0 || strcmp(argv[i], "--?") == 0) {
            forge_wrapper_help();
            rxfremod(&context);
            clear_rxvmplugin_factories();
            return 0;
        }
        if (strcmp(argv[i], "--c") == 0) {
            printf("%s", CREXX_LICENSE_TEXT);
            rxfremod(&context);
            clear_rxvmplugin_factories();
            return 0;
        }
        if (strcmp(argv[i], "--v") == 0) {
#ifdef CREXX_VM_SINGLE_THREADED
            printf("%s (Forged Lean Mode)\n", crexx_build_display);
#elif defined(NTHREADED)
            printf("%s (Forged Bytecode Mode)\n", crexx_build_display);
#else
            printf("%s (Forged Threaded Mode)\n", crexx_build_display);
#endif
            rxfremod(&context);
            clear_rxvmplugin_factories();
            return 0;
        }
        if (strcmp(argv[i], "--autoload") == 0) {
            context.autoload_enabled = 1u;
            continue;
        }
        if (strcmp(argv[i], "--no-autoload") == 0) {
            context.autoload_enabled = 0u;
            continue;
        }
        if (strcmp(argv[i], "--no-jit") == 0) {
            context.jit_mode = 1u;
            continue;
        }
#ifndef NDEBUG
        if (strcmp(argv[i], "--d") == 0) {
            context.debug_mode = 1;
            continue;
        }
#endif
        if (strcmp(argv[i], "--l") == 0) {
            i++;
            if (i >= argc || !argv[i][0]) {
                fprintf(stderr, "ERROR: Missing location after --l\n");
                rxfremod(&context);
                clear_rxvmplugin_factories();
                return 2;
            }
            free(context.location);
            context.location = forge_dup_str(argv[i]);
            continue;
        }
#ifndef CREXX_VM_STATIC_ONLY
        if (strcmp(argv[i], "--p") == 0) {
            int plug_rc;
            i++;
            if (i >= argc || !argv[i][0]) {
                fprintf(stderr, "ERROR: Missing plugin name after --p\n");
                rxfremod(&context);
                clear_rxvmplugin_factories();
                return 2;
            }
            if (is_stripped_pkg) {
                used_dyn_plugin = 1;
                continue;
            }
            plug_rc = load_rxvmplugin(context.location, argv[i]);
            if (plug_rc) {
                fprintf(stderr, "ERROR loading VM plugin %s (%d)\n", argv[i], plug_rc);
                rxfremod(&context);
                clear_rxvmplugin_factories();
                return 2;
            }
            used_dyn_plugin = 1;
            continue;
        }
#endif
        /* Unrecognized option belongs to the forged cREXX program itself. */
        break;
    }

    if (is_stripped_pkg &&
        (context.autoload_enabled || used_dyn_plugin || context.jit_mode == 1u ||
         context.debug_mode != 0)) {
        fprintf(stderr,
                "ERROR: forged executable was built with --strip (closed-world mode; "
                "--autoload, --p, and --no-jit are unavailable)\n");
        rxfremod(&context);
        clear_rxvmplugin_factories();
        return 2;
    }

    if (pkg_count == 1u && !context.autoload_enabled && !used_dyn_plugin &&
        pkgs[0] && pkgs[0]->header &&
        (pkgs[0]->header->flags & RXVM_FORGE_PKG_FLAG_HAS_SNAPSHOT) != 0u &&
        pkgs[0]->snapshot != NULL &&
        rxvm_load_forge_snapshot(&context, pkgs[0]) == 1) {
        (void)rxvm_register_forge_package_range(
            &context, pkgs[0], 0u, (size_t)pkgs[0]->snapshot->module_count);
#ifndef CREXX_VM_SINGLE_THREADED
        {
            const rxvm_program_generation *generation = 0;
            if (rxvm_program_generation_seal(&context, &generation) != RXVM_PROGRAM_OK) {
                fprintf(stderr, "ERROR: failed sealing forged executable program generation\n");
                rxfremod(&context);
                clear_rxvmplugin_factories();
                return 2;
            }
        }
#endif
        rc = rxvm_run(&context, argc - i, argv + i);
        rxfremod(&context);
        clear_rxvmplugin_factories();
        return rc < 0 ? 2 : rc;
    }

    for (pk = 0u; pk < pkg_count; ++pk) {
        const rxvm_forge_package_v1 *pkg = pkgs[pk];
        size_t mod_begin;
        if (!pkg || !pkg->rxbin_data || pkg->rxbin_size == 0u) {
            fprintf(stderr, "ERROR: forged package %u has empty RXBIN image\n", (unsigned)pk);
            rxfremod(&context);
            clear_rxvmplugin_factories();
            return 2;
        }
        mod_begin = context.num_modules;
        if (rxldmodm(&context, (char *)pkg->rxbin_data, pkg->rxbin_size) == 0) {
            fprintf(stderr, "ERROR: failed reading forged RXBIN package %u\n", (unsigned)pk);
            rxfremod(&context);
            clear_rxvmplugin_factories();
            return 2;
        }
        (void)rxvm_register_forge_package_range(&context, pkg, mod_begin, context.num_modules);
    }

#ifndef CREXX_VM_SINGLE_THREADED
    {
        const rxvm_program_generation *generation = 0;
        if (rxvm_program_generation_seal(&context, &generation) != RXVM_PROGRAM_OK) {
            fprintf(stderr, "ERROR: failed sealing forged executable program generation\n");
            rxfremod(&context);
            clear_rxvmplugin_factories();
            return 2;
        }
    }
#endif

    if (rxldmodp(&context) == -1) {
        fprintf(stderr, "ERROR: failed initializing linked RXPA static providers\n");
        rxfremod(&context);
        clear_rxvmplugin_factories();
        return 2;
    }

    rc = rxvm_run(&context, argc - i, argv + i);

    rxfremod(&context);
    clear_rxvmplugin_factories();
    return rc < 0 ? 2 : rc;
}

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

/* CREXX VM Library Main */

#include "crexx_build_identity.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>
#ifdef _WIN32
#include <windows.h>
#endif
#include "platform.h"
#include "rxvmintp.h"
#include "rxvmplugin_framework.h"
#include "rxvm.h"

/* Program Buffer */
extern char rx__pg[];
extern size_t rx__pg_l;


static void help() {
    printf("cREXX Embedded VM/Interpreter\n"
            "Version : %s\n"
#ifdef NTHREADED
            "        : Bytecode Mode\n"
#else
            "        : Threaded Mode\n"
#endif
            "cREXX Wrapper Options :\n"
            "  --h              Prints this Help Message\n"
            "  --c              Prints Copyright & License Details\n"
            "  --autoload       Load hinted packaged RXBIN dependencies (default)\n"
            "  --no-autoload    Do not load hinted packaged RXBIN dependencies\n"
#ifndef NDEBUG
            "  --d              Debug/Trace Mode\n"
#endif
#ifdef CREXX_VM_PROFILING
            "  --profile        Print VM instruction/transition timing profile\n"
            "  --profile-output file\n"
            "                   Write profile to file (.csv selects CSV format)\n"
            "  --sequence-count N\n"
            "                   Extract executed sequential windows (N is 2, 3, or 4)\n"
            "  --sequence-output file.rxseq\n"
            "                   Write the instruction-sequence execution profile\n"
#endif
            "  --l location     Working Location (directory)\n"
            "  --v              Prints cREXX Wrapper Version\n"
            "  --a, --          End wrapper options and pass remaining flags to program\n\n"
            "Wrapper options (if any) must be the first arguments and program arguments follow\n", crexx_build_display);
}

static void error_and_exit(char* message) {

    fprintf(stderr, "ERROR: %s - try \"rxvm -h\"\n", message);
    exit(2);
}

static void license() {
    char *message = CREXX_LICENSE_TEXT;

    printf("%s",message);
}

int main(int argc, char *argv[]) {
    char *file_name;
    int i, j;
    int rc;
    rxvm_context context;

    platform_install_signal_handlers();

#ifdef _WIN32
    /* Enable UTF-8 Processes */
    SetConsoleOutputCP(CP_UTF8);

    /* Enable ANSI virtual terminal sequences */
#ifndef ENABLE_VIRTUAL_TERMINAL_PROCESSING
#define ENABLE_VIRTUAL_TERMINAL_PROCESSING 0x0004
#endif
    HANDLE hOut = GetStdHandle(STD_OUTPUT_HANDLE);
    DWORD dwMode = 0;
    GetConsoleMode(hOut, &dwMode);
    dwMode |= ENABLE_VIRTUAL_TERMINAL_PROCESSING;
    SetConsoleMode(hOut, dwMode);
#endif

    /* Init Context */
    rxinimod(&context);
    if (rxvm_signal_bind_process_main(&context) != 0) {
        fprintf(stderr, "ERROR: process-main VM interrupt target is already bound\n");
        rxfremod(&context);
        return 2;
    }

    /* Parse arguments  */
    for (i = 1; i < argc && argv[i][0] == '-'; i++) {
        if (strcmp(argv[i], "--a") == 0 || strcmp(argv[i], "--") == 0) {
            i++;
            goto end_wrapper_args;
        }
        if (strcmp(argv[i], "--autoload") == 0) {
            context.autoload_enabled = 1u;
            continue;
        }
        if (strcmp(argv[i], "--no-autoload") == 0) {
            context.autoload_enabled = 0u;
            continue;
        }
#ifdef CREXX_VM_PROFILING
        if (strcmp(argv[i], "--sequence-count") == 0) {
            char *end = 0;
            unsigned long value;
            i++;
            if (i >= argc || !argv[i][0])
                error_and_exit("Missing value after --sequence-count");
            value = strtoul(argv[i], &end, 10);
            if (*end || value < 2 || value > 4)
                error_and_exit("Invalid sequence count (expected 2, 3, or 4)");
            context.sequence_count = (unsigned int)value;
            continue;
        }
        if (strncmp(argv[i], "--sequence-count=", 17) == 0) {
            char *end = 0;
            unsigned long value = strtoul(argv[i] + 17, &end, 10);
            if (!argv[i][17] || *end || value < 2 || value > 4)
                error_and_exit("Invalid sequence count (expected 2, 3, or 4)");
            context.sequence_count = (unsigned int)value;
            continue;
        }
        if (strcmp(argv[i], "--sequence-output") == 0) {
            i++;
            if (i >= argc || !argv[i][0])
                error_and_exit("Missing filename after --sequence-output");
            context.sequence_output = argv[i];
            continue;
        }
        if (strncmp(argv[i], "--sequence-output=", 18) == 0) {
            if (!argv[i][18])
                error_and_exit("Missing filename after --sequence-output=");
            context.sequence_output = argv[i] + 18;
            continue;
        }
        if (strcmp(argv[i], "--profile") == 0 ||
                strcmp(argv[i], "--profile=timing") == 0) {
            context.profile_mode = 1;
            continue;
        }
        if (strcmp(argv[i], "--profile-output") == 0) {
            i++;
            if (i >= argc || !argv[i][0]) {
                error_and_exit("Missing filename after --profile-output");
            }
            context.profile_mode = 1;
            context.profile_output = argv[i];
            continue;
        }
        if (strncmp(argv[i], "--profile-output=", 17) == 0) {
            if (!argv[i][17]) {
                error_and_exit("Missing filename after --profile-output=");
            }
            context.profile_mode = 1;
            context.profile_output = argv[i] + 17;
            continue;
        }
        if (strncmp(argv[i], "--profile=", 10) == 0) {
            error_and_exit("Invalid profile mode (expected timing)");
        }
#endif
        // If an argument is not a wrapper one, then break out of the loop
        if (strlen(argv[i]) != 3) break;
        if (argv[i][1] != '-') break;

        switch (toupper((argv[i][2]))) {
            case 'L': /* Working Location / Directory */
                i++;
                if (i >= argc) {
                    error_and_exit("Missing location after -l");
                }
                context.location = argv[i];
                break;

            case 'V': /* Version */
#ifdef NTHREADED
                printf("%s (Bytecode Mode)\n", crexx_build_display);
#else
                printf("%s (Threaded Mode)\n", crexx_build_display);
#endif
                exit(0);

            case 'H': /* Help */
            case '?':
                help();
                exit(0);

            case 'C': /* License */
                license();
                exit(0);

#ifndef NDEBUG
            case 'D': /* Debug */
                context.debug_mode = 1;
                break;
#endif

            default:
                goto end_wrapper_args; /* Not a wrapper argument, so break out of the loop */
        }
    }

end_wrapper_args:

#ifdef CREXX_VM_PROFILING
    if (context.sequence_count && !context.sequence_output)
        error_and_exit("--sequence-count requires --sequence-output");
    if (context.sequence_output && !context.sequence_count)
        error_and_exit("--sequence-output requires --sequence-count");
    if (context.profile_mode && context.sequence_count)
        error_and_exit("--profile and --sequence-count are separate run modes");
#endif

    /* Load Module */
    if (rxldmodm(&context, (char*)&rx__pg, rx__pg_l) == 0) {
        fprintf(stderr, "ERROR reading buffer\n");
        exit(-1);
    }

    /* Load plugins statically linked from linked buffer */
    if (rxldmodp(&context) == -1) {
        fprintf(stderr, "ERROR reading linked plugins\n");
        exit(-1);
    }

    /*
     * Load VM RXAS Plugin(s)
     * Note in general the last plugin loaded has priority.
     * In future versions this will be extebded to allow dynamic (via RXAS instructins) selection of the
     * RXAS plugin to use on a procedure-by-procedure basis
     *
     * CURRENTLY THIS EMBEDDED VM DOES NOT SUPPORT DYNAMIC LOADING OF RXAS PLUGINS
     */
    // First - the linker "magic" will take care of initializing static linked plugins with auto-initializers
    // Secondly - we manually initialize the plugins that are statically linked with manual initializers (hardcoded)
    CALL_PLUGIN_INITIALIZER(CREXX_STATIC_DECIMAL_PLUGIN_ID);

    /* Run the program */
#ifndef NDEBUG
    if (context.debug_mode) printf("Starting Execution\n");
#endif

    rc = rxvm_run(&context, argc - i, argv + i);

    /* Free Memory */
    rxfremod(&context);

    return rc;
}

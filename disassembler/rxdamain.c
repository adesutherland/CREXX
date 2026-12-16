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

#include "crexx_build_identity.h"
#include <stdio.h>
#include <stdlib.h>
#include <ctype.h>
#include <string.h>
#include "platform.h"
#include "rxdadism.h"
#include "rxbin.h"
//#include <locale.h>
#ifdef _WIN32
#include <windows.h>
#endif
//#include <io.h>
//#include <fcntl.h>

static void help() {
    printf("cREXX Disassembler\n"
            "Version : %s\n"
            "Usage   : rxdas [options] binary_file\n"
            "Options :\n"
            "  -h              Help message\n"
            "  -c              Copyright & license details\n"
            "  -v, --version   Version\n"
            "  -p              all constant Pool\n"
            "  -g              semantic graph summary\n"
            "  -l location     working Location (directory)\n"
            "  -E encoding     RXAS text output encoding (RXBIN input stays binary)\n"
            "  -o output_file  Output file (default is stdout)\n", crexx_build_display);
}

static void error_and_exit(int rc, char* message) {

    fprintf(stderr, "ERROR: %s - try \"rxdas -h\"\n", message);
    exit(rc);
}

static void license() {
    char *message = CREXX_LICENSE_TEXT;

    printf("%s",message);
}

int main(int argc, char *argv[]) {
    FILE *fp;
    bin_space pgm;
    char *file_name;
    char *location = 0;
    char *combined_location = 0;
    char *exe_path = 0;
    char *output_file_name = 0;
    FILE *output = stdout;
    int i;
    int print_all_constant_pool = 0;
    int print_semantic_graph = 0;
    module_file *module;
    size_t modules_processed = 0;

    platform_install_signal_handlers();

#ifdef _WIN32
    SetConsoleOutputCP(CP_UTF8);
#endif

    /* Parse arguments  */
    for (i = 1; i < argc && argv[i][0] == '-'; i++) {
        const char *option = strcmp(argv[i], "--version") == 0 ? "-v" : argv[i];
        if (strlen(option) > 2) {
            error_and_exit(2, "Invalid argument");
        }
        switch (tolower((unsigned char)option[1])) {
            case '-':
                break;

            case 'o': /* Output File */
                i++;
                if (i >= argc) {
                    error_and_exit(2, "Missing output file after -o");
                }
                output_file_name = argv[i];
                break;

            case 'l': /* Working Location / Directory */
                i++;
                if (i >= argc) {
                    error_and_exit(2, "Missing location after -l");
                }
                location = argv[i];
                break;

            case 'e': /* RXAS text output encoding */
                i++;
                if (i >= argc || platform_text_encoding(argv[i]) != 0)
                    error_and_exit(2, "Missing or unsupported text encoding after -E");
                break;

            case 'v': /* Version */
                printf("%s\n", crexx_build_display);
                exit(0);

            case 'h': /* Help */
            case '?':
                help();
                exit(0);

            case 'c': /* License */
                license();
                exit(0);

            case 'p': /* constant Pool */
                print_all_constant_pool = 1;
                break;

            case 'g': /* semantic graph summary */
                print_semantic_graph = 1;
                break;

            default:
                error_and_exit(2, "Invalid argument");
        }
    }

    if (i == argc) {
        error_and_exit(2, "Missing input file");
    }

    /* Add current and executable path to location */
    exe_path = exepath();
    if (location) {
        combined_location = malloc(strlen(location) + strlen(exe_path) + 5);
        snprintf(combined_location, strlen(location) + strlen(exe_path) + 5,
                 ".;%s;%s", location, exe_path);
        location = combined_location;
    } else {
        combined_location = malloc(strlen(exe_path) + 5);
        snprintf(combined_location, strlen(exe_path) + 5, ".;%s", exe_path);
        location = combined_location;
    }
    free(exe_path);

    file_name = argv[i++];

    if (i < argc) {
        error_and_exit(2, "Unexpected Arguments");
    }

    const char *type_bin = has_any_extension(file_name) ? "" : "rxbin";
    fp = openfile(file_name, (char*)type_bin, location, "rb");
    if (!fp) {
        fprintf(stderr, "ERROR: opening file %s\n", file_name);
        exit (-1);
    }

    if (output_file_name) {
        output = openfile(output_file_name, "rxas", location, "w");
        if (!output) {
            fprintf(stderr, "ERROR: opening output file %s\n", output_file_name);
            exit(-1);
        }
    }

    /* init_ops(); - NO LONGER NEEDED */

    i = 0;
    while (i == 0) {
        module = 0;
        switch (i = read_module(&module, fp)) {
            case 0: /* Success */
                {
                    char *graph_error = 0;
                    if (!module->semantic_graph ||
                        !rx_graph_validate(module->semantic_graph, &graph_error)) {
                        fprintf(stderr, "ERROR: invalid RXBIN 008 semantic graph in %s: %s\n",
                                module->name ? module->name : file_name,
                                graph_error ? graph_error : "missing semantic graph");
                        free(graph_error);
                        free_module(module);
                        fclose(fp);
                        exit(-1);
                    }
                    free(graph_error);
                    if (print_semantic_graph) {
                        fprintf(output,
                                "* RXBIN 008 GRAPH types=%lu relationships=%lu members=%lu declarations=%lu callables=%lu factories=%lu providers=%lu\n",
                                (unsigned long)rx_graph_type_count(module->semantic_graph),
                                (unsigned long)rx_graph_relationship_count(module->semantic_graph),
                                (unsigned long)rx_graph_member_count(module->semantic_graph),
                                (unsigned long)rx_graph_declaration_total(module->semantic_graph),
                                (unsigned long)rx_graph_callable_count(module->semantic_graph),
                                (unsigned long)rx_graph_factory_count(module->semantic_graph),
                                (unsigned long)rx_graph_provider_count(module->semantic_graph));
                    }
                }
                pgm.globals = module->header.globals;
                pgm.inst_size = module->header.instruction_size;
                pgm.const_size = module->header.constant_size;
                pgm.binary = module->instructions;
                pgm.const_pool = module->constant;
                disassemble(&pgm, module, output, print_all_constant_pool);
                free_module(module);
                module = 0;
                modules_processed++;
                break;

            case 1: /* eof */
                if (module) free_module(module);
                if (!modules_processed) {
                    fprintf(stderr, "ERROR: empty file %s\n", file_name);
                    exit(-1);
                }
                break;

            default: /* error */
                if (module) free_module(module);
                fprintf(stderr, "ERROR: reading file %s: %s\n",
                        file_name,
                        rxbin_last_error() ? rxbin_last_error() : "unknown RXBIN error");
                exit(-1);
        }
    }

    fclose(fp);

    if (output_file_name) {
        fclose(output);
    }

    if (combined_location) free(combined_location);

    /* free_ops(); - NO LONGER NEEDED */

    return 0;
}

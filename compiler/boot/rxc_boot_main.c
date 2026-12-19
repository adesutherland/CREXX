/*
 * cREXX License (MIT)
 *
 * Copyright (c) 2020-2026 Adrian Sutherland, Peter Jacob, Rene Jansen
 */

#include "crexx_build_identity.h"
#include "rxc_boot.h"
#include <stdlib.h>
#include <string.h>

#define RXC_BOOT_CMD "rxc-boot"

static void print_help(void) {
    printf("cREXX Bootstrap Level B Compiler\n"
           "Version : %s\n"
           "Usage   : " RXC_BOOT_CMD " [options] source_file\n"
           "Options :\n"
           "  -h, --help          Help message\n"
           "  -c, --license       Copyright & license details\n"
           "  -v, --version       Version\n"
           "  -i dir1[;dir2...]   Import RXBIN/contract search directories (repeatable)\n"
           "  -s dir1[;dir2...]   Source import search directories (repeatable)\n"
           "  -o output_stem      Output stem or .rxas path\n"
           "  -l location         Working location directory\n"
           "  -x                  Disable compiler exits (always disabled in rxc-boot)\n"
           "  -n                  Disable optimisation (always unoptimised in rxc-boot)\n"
           "  --no-exe-import     Do not append executable directory to import roots\n"
           "  --import-rxas       Allow .rxas declaration scanning in -i directories\n"
           "  --level levelb      Language level (only levelb supported)\n"
           "  -E UTF8             Source text encoding (UTF8)\n"
           "  -dp                 Parse/validate only without writing output\n",
           crexx_build_display);
}

static void append_path_list(RxcBuf *b, const char *val) {
    if (!val || !*val) return;
    if (b->len > 0) rxc_buf_append_ch(b, ';');
    rxc_buf_append_str(b, val);
}

int main(int argc, char *argv[]) {
    RxcConfig cfg;
    RxcBuf imp_buf, src_buf;
    int i;
    int rc;

    platform_install_signal_handlers();
    memset(&cfg, 0, sizeof(cfg));
    rxc_buf_init(&imp_buf);
    rxc_buf_init(&src_buf);

    for (i = 1; i < argc; i++) {
        const char *arg = argv[i];
        if (arg[0] != '-') {
            if (cfg.source_path != NULL) {
                fprintf(stderr, "ERROR: Unexpected extra argument '%s'\n", arg);
                rxc_buf_free(&imp_buf);
                rxc_buf_free(&src_buf);
                return 2;
            }
            cfg.source_path = arg;
            continue;
        }

        if (strcmp(arg, "-h") == 0 || strcmp(arg, "-?") == 0 || strcmp(arg, "--help") == 0) {
            print_help();
            rxc_buf_free(&imp_buf);
            rxc_buf_free(&src_buf);
            return 0;
        }
        if (strcmp(arg, "-v") == 0 || strcmp(arg, "--version") == 0) {
            printf("%s\n", crexx_build_display);
            rxc_buf_free(&imp_buf);
            rxc_buf_free(&src_buf);
            return 0;
        }
        if (strcmp(arg, "-c") == 0 || strcmp(arg, "--license") == 0) {
            printf("%s", CREXX_LICENSE_TEXT);
            rxc_buf_free(&imp_buf);
            rxc_buf_free(&src_buf);
            return 0;
        }
        if (strcmp(arg, "-x") == 0 || strcmp(arg, "-n") == 0 ||
            strcmp(arg, "--autoload") == 0 || strcmp(arg, "--no-autoload") == 0 ||
            strcmp(arg, "--no-localisation") == 0 || strcmp(arg, "--no-localization") == 0) {
            continue;
        }
        if (strcmp(arg, "--no-exe-import") == 0) {
            cfg.no_exe_import = 1;
            continue;
        }
        if (strcmp(arg, "--import-rxas") == 0) {
            cfg.import_rxas = 1;
            continue;
        }
        if (strcmp(arg, "-dp") == 0) {
            cfg.parse_only = 1;
            continue;
        }
        if (strncmp(arg, "-d", 2u) == 0) {
            cfg.debug_mode = 1;
            continue;
        }
        if (strcmp(arg, "-i") == 0) {
            if (++i >= argc) {
                fprintf(stderr, "ERROR: Missing directory list after -i\n");
                rxc_buf_free(&imp_buf);
                rxc_buf_free(&src_buf);
                return 2;
            }
            /* Note: -i "" is explicitly permitted as a no-op (Stage-0 seed_rxfnsl_rxas) */
            append_path_list(&imp_buf, argv[i]);
            continue;
        }
        if (strcmp(arg, "-s") == 0 || strcmp(arg, "--source") == 0) {
            if (++i >= argc) {
                fprintf(stderr, "ERROR: Missing directory list after %s\n", arg);
                rxc_buf_free(&imp_buf);
                rxc_buf_free(&src_buf);
                return 2;
            }
            append_path_list(&src_buf, argv[i]);
            continue;
        }
        if (strcmp(arg, "-o") == 0) {
            if (++i >= argc || argv[i][0] == '\0') {
                fprintf(stderr, "ERROR: Missing output file after -o\n");
                rxc_buf_free(&imp_buf);
                rxc_buf_free(&src_buf);
                return 2;
            }
            cfg.output_spec = argv[i];
            continue;
        }
        if (strcmp(arg, "-l") == 0) {
            if (++i >= argc || argv[i][0] == '\0') {
                fprintf(stderr, "ERROR: Missing location after -l\n");
                rxc_buf_free(&imp_buf);
                rxc_buf_free(&src_buf);
                return 2;
            }
            cfg.location = argv[i];
            continue;
        }
        if (strcmp(arg, "--level") == 0) {
            if (++i >= argc) {
                fprintf(stderr, "ERROR: Missing level after --level\n");
                rxc_buf_free(&imp_buf);
                rxc_buf_free(&src_buf);
                return 2;
            }
            if (rxc_stricmp(argv[i], "b") != 0 && rxc_stricmp(argv[i], "levelb") != 0) {
                fprintf(stderr, "ERROR: rxc-boot supports only Level B (got '%s')\n", argv[i]);
                rxc_buf_free(&imp_buf);
                rxc_buf_free(&src_buf);
                return 2;
            }
            continue;
        }
        if (strcmp(arg, "-E") == 0 || strcmp(arg, "-e") == 0) {
            if (++i >= argc || platform_text_encoding(argv[i]) != 0) {
                fprintf(stderr, "ERROR: Missing or unsupported text encoding after -E\n");
                rxc_buf_free(&imp_buf);
                rxc_buf_free(&src_buf);
                return 2;
            }
            continue;
        }
        fprintf(stderr, "ERROR: Invalid argument '%s' - try \"" RXC_BOOT_CMD " -h\"\n", arg);
        rxc_buf_free(&imp_buf);
        rxc_buf_free(&src_buf);
        return 2;
    }

    if (!cfg.source_path) {
        fprintf(stderr, "ERROR: Missing input source file - try \"" RXC_BOOT_CMD " -h\"\n");
        rxc_buf_free(&imp_buf);
        rxc_buf_free(&src_buf);
        return 2;
    }
    if (cfg.output_spec && strcmp(cfg.source_path, cfg.output_spec) == 0) {
        fprintf(stderr, "ERROR: Output path matches source file\n");
        rxc_buf_free(&imp_buf);
        rxc_buf_free(&src_buf);
        return 2;
    }

    if (!cfg.no_exe_import) {
        char *ep = exepath();
        if (ep && ep[0]) append_path_list(&imp_buf, ep);
        free(ep);
    }

    cfg.import_roots = imp_buf.data ? imp_buf.data : "";
    cfg.source_roots = src_buf.data ? src_buf.data : "";
    rc = rxc_boot_compile_file(&cfg);

    rxc_buf_free(&imp_buf);
    rxc_buf_free(&src_buf);
    return rc;
}

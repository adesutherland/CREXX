/*
 * cREXX License (MIT)
 *
 * Hosted CLI front-end for rxnano.
 * Wires POSIX/C stdio VFS, wall/monotonic clock, getenv, and optional Layer-2
 * dlopen .rxplugin discovery onto the freestanding rxnano_lib core, with CLI
 * options coherent with rxvm / rxlean plus friendly embedded-arena controls.
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#if !defined(_WIN32)
#include <sys/time.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <fcntl.h>
#include <unistd.h>
#endif
#if defined(__has_include)
#if __has_include("crexx_version.h")
#include "crexx_version.h"
#endif
#endif
#include "rxnano.h"
#include "rxnano_internal.h"

#ifndef CREXX_VERSION
#define CREXX_VERSION "1.0.0"
#endif

#define RXNANO_CLI_MAX_DIRS    32u
#define RXNANO_CLI_MAX_MODULES 64u
#define RXNANO_CLI_MAX_PLUGINS 32u

typedef struct mapped_file {
    const unsigned char *data;
    size_t               size;
    int                  is_mmap;
    unsigned char       *heap_buf;
} mapped_file;

typedef struct rxnano_cli_ctx {
    int                  fixed_arena;
    int                  autoload;
    const char          *exe_dir;
    char *const         *lib_dirs;
    size_t               num_lib_dirs;
    mapped_file         *mapped;
    size_t              *num_mapped;
    size_t               max_mapped;
    char                 autoloaded_arts[RXNANO_CLI_MAX_MODULES][64];
    size_t               num_autoloaded_arts;
#ifdef RXNANO_ENABLE_DLOPEN
    rxnano_dlopen_state  dl_state;
#endif
} rxnano_cli_ctx;

static int cli_write_out(void *ud, const char *utf8, size_t len, int is_err) {
    FILE *fp = is_err ? stderr : stdout;
    (void)ud;
    if (len > 0u) {
        if (fwrite(utf8, 1u, len, fp) != len) return -1;
    }
    if (is_err) fflush(fp);
    return 0;
}

static int cli_read_line(void *ud, char *utf8_buf, size_t cap, size_t *out_len) {
    size_t n = 0u;
    int ch;
    (void)ud;
    if (cap == 0u) return -1;
    while ((ch = fgetc(stdin)) != EOF) {
        if (ch == '\n') break;
        if (ch == '\r') {
            int nx = fgetc(stdin);
            if (nx != '\n' && nx != EOF) ungetc(nx, stdin);
            break;
        }
        if (n + 1u < cap) utf8_buf[n++] = (char)ch;
    }
    if (ch == EOF && n == 0u && ferror(stdin)) return -1;
    utf8_buf[n] = '\0';
    *out_len = n;
    return 0;
}

static int64_t cli_clock_us(void *ud, int wall_clock) {
    (void)ud;
#if !defined(_WIN32)
    if (!wall_clock) {
#ifdef CLOCK_MONOTONIC
        struct timespec ts;
        if (clock_gettime(CLOCK_MONOTONIC, &ts) == 0) {
            return (int64_t)ts.tv_sec * INT64_C(1000000) + (int64_t)(ts.tv_nsec / 1000);
        }
#endif
    }
    {
        struct timeval tv;
        if (gettimeofday(&tv, NULL) == 0) {
            return (int64_t)tv.tv_sec * INT64_C(1000000) + (int64_t)tv.tv_usec;
        }
    }
#endif
    return (int64_t)time(NULL) * INT64_C(1000000);
}

static void *cli_ext_alloc(void *ud, size_t bytes) {
    rxnano_cli_ctx *c = (rxnano_cli_ctx *)ud;
    if (c && c->fixed_arena) return NULL;
    return malloc(bytes);
}

static void cli_ext_free(void *ud, void *ptr, size_t bytes) {
    (void)ud;
    (void)bytes;
    free(ptr);
}

static void *cli_vfs_open(void *ud, const char *path, const char *mode) {
    (void)ud;
    return (void *)fopen(path, mode);
}

static int cli_vfs_close(void *ud, void *fh) {
    (void)ud;
    return fh ? fclose((FILE *)fh) : -1;
}

static long cli_vfs_read(void *ud, void *fh, void *buf, size_t n, int line_mode) {
    FILE *fp = (FILE *)fh;
    (void)ud;
    if (!fp) return -1;
    if (!line_mode) return (long)fread(buf, 1u, n, fp);
    {
        char *out = (char *)buf;
        size_t pos = 0u;
        int ch;
        while ((ch = fgetc(fp)) != EOF) {
            if (ch == '\n') {
                int nx = fgetc(fp);
                if (nx != EOF) ungetc(nx, fp);
                else if (pos == 0u) clearerr(fp);
                break;
            }
            if (ch == '\r') {
                int nx = fgetc(fp);
                if (nx == '\n') {
                    int nx2 = fgetc(fp);
                    if (nx2 != EOF) ungetc(nx2, fp);
                    else if (pos == 0u) clearerr(fp);
                } else if (nx != EOF) {
                    ungetc(nx, fp);
                }
                break;
            }
            if (pos + 1u < n) out[pos++] = (char)ch;
        }
        return (long)pos;
    }
}

static long cli_vfs_write(void *ud, void *fh, const void *buf, size_t n) {
    (void)ud;
    return fh ? (long)fwrite(buf, 1u, n, (FILE *)fh) : -1;
}

static int cli_vfs_ctl(void *ud, void *fh, int op) {
    FILE *fp = (FILE *)fh;
    (void)ud;
    if (!fp) return -1;
    if (op == RXNANO_VFS_FLUSH) return fflush(fp);
    if (op == RXNANO_VFS_EOF)   return feof(fp) != 0;
    if (op == RXNANO_VFS_ERROR) return ferror(fp) != 0;
    return -1;
}

static const char *cli_getenv(void *ud, const char *name) {
    (void)ud;
    return getenv(name);
}

static int open_file_ro(const char *path, mapped_file *out) {
    memset(out, 0, sizeof(*out));
#if !defined(_WIN32)
    {
        int fd = open(path, O_RDONLY);
        struct stat st;
        if (fd >= 0) {
            if (fstat(fd, &st) == 0 && st.st_size > 0) {
                void *p = mmap(NULL, (size_t)st.st_size, PROT_READ, MAP_PRIVATE, fd, 0);
                if (p != MAP_FAILED) {
                    close(fd);
                    out->data = (const unsigned char *)p;
                    out->size = (size_t)st.st_size;
                    out->is_mmap = 1;
                    return 1;
                }
            }
            close(fd);
        }
    }
#endif
    {
        FILE *fp = fopen(path, "rb");
        long sz;
        unsigned char *buf;
        if (!fp) return 0;
        if (fseek(fp, 0L, SEEK_END) != 0) { fclose(fp); return 0; }
        sz = ftell(fp);
        if (sz <= 0 || fseek(fp, 0L, SEEK_SET) != 0) { fclose(fp); return 0; }
        buf = (unsigned char *)malloc((size_t)sz);
        if (!buf || fread(buf, 1u, (size_t)sz, fp) != (size_t)sz) {
            free(buf); fclose(fp); return 0;
        }
        fclose(fp);
        out->data = buf;
        out->size = (size_t)sz;
        out->heap_buf = buf;
        return 1;
    }
}

static void close_file_ro(mapped_file *mf) {
    if (!mf) return;
#if !defined(_WIN32)
    if (mf->is_mmap && mf->data) {
        munmap((void *)(uintptr_t)mf->data, mf->size);
    }
#endif
    if (mf->heap_buf) free(mf->heap_buf);
    memset(mf, 0, sizeof(*mf));
}

static int try_open_module(const char *arg, const char *exe_dir,
                           char *const *lib_dirs, size_t num_lib_dirs,
                           mapped_file *out) {
#ifdef RXNANO_XIP_ONLY
    static const char * const EXTS[] = { "", ".rxnbin" };
    const size_t num_exts = 2u;
#else
    static const char * const EXTS[] = { "", ".rxnbin", ".rxbin" };
    const size_t num_exts = 3u;
#endif
    char cand[1024];
    size_t e, d;

    for (e = 0u; e < num_exts; e++) {
        snprintf(cand, sizeof(cand), "%s%s", arg, EXTS[e]);
        if (open_file_ro(cand, out)) return 1;
    }
    for (d = 0u; d < num_lib_dirs; d++) {
        for (e = 0u; e < num_exts; e++) {
            snprintf(cand, sizeof(cand), "%s/%s%s", lib_dirs[d], arg, EXTS[e]);
            if (open_file_ro(cand, out)) return 1;
        }
    }
    if (exe_dir && exe_dir[0]) {
        for (e = 0u; e < num_exts; e++) {
            snprintf(cand, sizeof(cand), "%s/%s%s", exe_dir, arg, EXTS[e]);
            if (open_file_ro(cand, out)) return 1;
        }
    }
    return 0;
}

static int cli_resolve_provider(void *ud, rxnano_vm *vm, const char *provider_id) {
    rxnano_cli_ctx *c = (rxnano_cli_ctx *)ud;
    if (!c || !vm || !provider_id || !provider_id[0]) return RXNANO_ERR_ARGS;
    if (strchr(provider_id, '/') || strchr(provider_id, '\\')) return RXNANO_ERR_ARGS;
#ifdef RXNANO_ENABLE_DLOPEN
    if (rxnano_dlopen_resolve_provider(&c->dl_state, vm, provider_id) == RXNANO_OK) {
        return RXNANO_OK;
    }
#endif
    if (c->autoload && c->mapped && c->num_mapped && *c->num_mapped < c->max_mapped) {
        size_t i;
        if (strcmp(provider_id, "library") == 0 || strcmp(provider_id, "rxfnsb") == 0) {
            for (i = 0u; i < vm->num_modules; i++) {
                if (vm->modules[i]->name &&
                    (strcmp(vm->modules[i]->name, "rxfnsb") == 0 ||
                     strcmp(vm->modules[i]->name, "_address") == 0)) {
                    return RXNANO_OK;
                }
            }
        }
        for (i = 0u; i < c->num_autoloaded_arts; i++) {
            if (strcmp(c->autoloaded_arts[i], provider_id) == 0) return RXNANO_OK;
        }
        if (c->num_autoloaded_arts < RXNANO_CLI_MAX_MODULES &&
            try_open_module(provider_id, c->exe_dir, c->lib_dirs, c->num_lib_dirs,
                            &c->mapped[*c->num_mapped])) {
            size_t slot = *c->num_mapped;
            size_t nl = strlen(provider_id);
            if (nl >= sizeof(c->autoloaded_arts[0])) nl = sizeof(c->autoloaded_arts[0]) - 1u;
            memcpy(c->autoloaded_arts[c->num_autoloaded_arts], provider_id, nl);
            c->autoloaded_arts[c->num_autoloaded_arts][nl] = '\0';
            c->num_autoloaded_arts++;
            (*c->num_mapped)++;
            if (rxnano_load_rxbin(vm, c->mapped[slot].data, c->mapped[slot].size) == RXNANO_OK) {
                return RXNANO_OK;
            }
        }
    }
    return RXNANO_ERR_LINK;
}

static void extract_dirname(const char *path, char *out, size_t cap) {
    const char *slash1 = path ? strrchr(path, '/') : NULL;
    const char *slash2 = path ? strrchr(path, '\\') : NULL;
    const char *slash = (!slash1) ? slash2 : ((!slash2 || slash1 > slash2) ? slash1 : slash2);
    size_t len;
    if (!slash) { out[0] = '\0'; return; }
    len = (size_t)(slash - path);
    if (len >= cap) len = cap - 1u;
    memcpy(out, path, len);
    out[len] = '\0';
}

static char *dup_cstr_range(const char *s, size_t len) {
    char *p = (char *)malloc(len + 1u);
    if (!p) return NULL;
    if (len) memcpy(p, s, len);
    p[len] = '\0';
    return p;
}

/* Split ';'-separated directory lists (matching rxvm --provider-path / -l) */
static int add_dir_list(rxnano_cli_ctx *cli, char **dirs, size_t *io_num,
                        const char *list_str, int add_to_lib_dirs) {
    const char *p = list_str;
    if (!p || !*p) return 0;
    while (*p) {
        const char *semi = strchr(p, ';');
        size_t len = semi ? (size_t)(semi - p) : strlen(p);
        if (len > 0u) {
            char *dcopy = dup_cstr_range(p, len);
            if (!dcopy) return -1;
#ifdef RXNANO_ENABLE_DLOPEN
            rxnano_dlopen_add_dir(&cli->dl_state, dcopy);
#else
            (void)cli;
#endif
            if (add_to_lib_dirs) {
                if (*io_num >= RXNANO_CLI_MAX_DIRS) { free(dcopy); return -1; }
                dirs[(*io_num)++] = dcopy;
            } else {
                if (*io_num >= RXNANO_CLI_MAX_DIRS) { free(dcopy); return 0; }
                dirs[(*io_num)++] = dcopy;
            }
        }
        if (!semi) break;
        p = semi + 1;
    }
    return 0;
}

/* Parse human-friendly byte size ("32K", "32KB", "1M", "1MB", "24576B", or default_unit_mul) */
static int parse_arena_bytes(const char *s, size_t default_mul, size_t *out_bytes) {
    char *endp = NULL;
    unsigned long val;
    size_t mul = default_mul;
    if (!s || !*s || s[0] == '-') return 0;
    val = strtoul(s, &endp, 10);
    if (endp == s || val == 0ul) return 0;
    if (*endp) {
        if (*endp == 'k' || *endp == 'K') {
            mul = 1024u;
            endp++;
            if (*endp == 'b' || *endp == 'B' || *endp == 'i') {
                endp++;
                if (*endp == 'b' || *endp == 'B') endp++;
            }
        } else if (*endp == 'm' || *endp == 'M') {
            mul = 1024u * 1024u;
            endp++;
            if (*endp == 'b' || *endp == 'B' || *endp == 'i') {
                endp++;
                if (*endp == 'b' || *endp == 'B') endp++;
            }
        } else if (*endp == 'b' || *endp == 'B') {
            mul = 1u;
            endp++;
        }
        if (*endp != '\0') return 0;
    }
    if ((size_t)val > ((size_t)-1) / mul) return 0;
    *out_bytes = (size_t)val * mul;
    if (*out_bytes < 2048u) return 0;
    return 1;
}

static void print_license(void) {
    printf("cREXX License (MIT)\n"
           "Copyright (c) 2020-2026 Adrian Sutherland, Peter Jacob, Rene Jansen\n"
           "Permission is hereby granted, free of charge, to any person obtaining a copy\n"
           "of this software and associated documentation files (the \"Software\"), to deal\n"
           "in the Software without restriction, including without limitation the rights\n"
           "to use, copy, modify, merge, publish, distribute, sublicense, and/or sell\n"
           "copies of the Software, subject to the MIT license conditions.\n");
}

static void print_usage(void) {
    printf("cREXX rxnano Ultra-Compact Freestanding/XIP Interpreter (%s)\n"
           "Usage   : rxnano [options] <module>... [-a <args>...]\n"
           "\n"
           "Standard VM Options (compatible with rxvm / rxlean):\n"
           "  -h, --help                Print this help message\n"
           "  -v, --version             Print version, profile, and capability summary\n"
           "  -c, --license             Print Copyright & MIT License details\n"
           "  --autoload                Autoload standard library.rxnbin/.rxbin (default)\n"
           "  -n, --no-autoload         Do not autoload standard library\n"
           "  -l <dirs>                 Add ';'-separated module/plugin search directories\n"
           "  --provider-path <dirs>    Add ';'-separated RXPA .rxplugin search directories\n"
           "  -p, --plugin <plugin>     Explicitly load an RXPA .rxplugin library\n"
           "  -a, --                    Pass all remaining arguments to Rexx main()\n"
           "\n"
           "rxnano Memory & Diagnostics Options:\n"
           "  -A, --arena <size>        Initial arena size, e.g. 32K, 512K, 2M (default 256K)\n"
           "  --arena-kb <KB>           Initial arena size in KiB (alias for --arena <KB>K)\n"
           "  --fixed-arena             Strict zero-malloc ceiling (disable overflow slabs)\n"
           "  --keep-lines              Retain compact source line table when loading .rxbin\n"
           "  -m, --mem-stats           Print peak stack, heap, and combined SRAM on stderr\n"
           "\n"
           "Examples:\n"
           "  rxnano app.rxbin -a arg1 arg2\n"
           "  rxnano --fixed-arena --arena 32K --mem-stats -n app_linked.rxnbin\n",
           CREXX_VERSION);
}

#ifdef RXNANO_ENABLE_DLOPEN
static int load_explicit_plugin(rxnano_cli_ctx *cli, rxnano_vm *vm,
                                char *const *lib_dirs, size_t num_lib_dirs,
                                const char *exe_dir, const char *spec) {
    char cand[1024];
    int has_ext = 0;
    size_t slen = strlen(spec), d;
    if (slen > 9u && strcmp(spec + slen - 9u, ".rxplugin") == 0) has_ext = 1;

    snprintf(cand, sizeof(cand), "%s%s", spec, has_ext ? "" : ".rxplugin");
    if (rxnano_dlopen_load_file(&cli->dl_state, vm, cand) == RXNANO_OK) return 1;

    if (!strchr(spec, '/') && !strchr(spec, '\\')) {
        for (d = 0u; d < num_lib_dirs; d++) {
            snprintf(cand, sizeof(cand), "%s/%s%s", lib_dirs[d], spec, has_ext ? "" : ".rxplugin");
            if (rxnano_dlopen_load_file(&cli->dl_state, vm, cand) == RXNANO_OK) return 1;
            snprintf(cand, sizeof(cand), "%s/rx%s%s", lib_dirs[d], spec, has_ext ? "" : ".rxplugin");
            if (rxnano_dlopen_load_file(&cli->dl_state, vm, cand) == RXNANO_OK) return 1;
        }
        if (exe_dir && exe_dir[0]) {
            snprintf(cand, sizeof(cand), "%s/%s%s", exe_dir, spec, has_ext ? "" : ".rxplugin");
            if (rxnano_dlopen_load_file(&cli->dl_state, vm, cand) == RXNANO_OK) return 1;
            snprintf(cand, sizeof(cand), "%s/rx%s%s", exe_dir, spec, has_ext ? "" : ".rxplugin");
            if (rxnano_dlopen_load_file(&cli->dl_state, vm, cand) == RXNANO_OK) return 1;
        }
    }
    return 0;
}
#endif

int main(int argc, char **argv) {
    rxnano_cli_ctx cli;
    rxnano_host_ops ops;
    char exe_dir[512];
    char *owned_dirs[RXNANO_CLI_MAX_DIRS];
    size_t num_owned_dirs = 0u;
    char *lib_dirs[RXNANO_CLI_MAX_DIRS];
    size_t num_lib_dirs = 0u;
    const char *mod_args[RXNANO_CLI_MAX_MODULES];
    size_t num_mod_args = 0u;
    const char *plugin_args[RXNANO_CLI_MAX_PLUGINS];
    size_t num_plugin_args = 0u;
    int rexx_argc = 0;
    const char *const *rexx_argv = NULL;
    int autoload = 1, keep_lines = 0, mem_stats = 0;
    size_t arena_bytes = 256u * 1024u;
    unsigned char *arena_buf = NULL;
    rxnano_vm *vm = NULL;
    mapped_file mapped[RXNANO_CLI_MAX_MODULES + 2u];
    size_t num_mapped = 0u, m;
    int i, rc, exit_rc = 0;

    memset(&cli, 0, sizeof(cli));
#ifdef RXNANO_ENABLE_DLOPEN
    rxnano_dlopen_init(&cli.dl_state);
#endif
    extract_dirname(argc > 0 ? argv[0] : "", exe_dir, sizeof(exe_dir));

    memset(&ops, 0, sizeof(ops));
    ops.user_data  = &cli;
    ops.write_out  = cli_write_out;
    ops.read_line  = cli_read_line;
    ops.clock_us   = cli_clock_us;
    ops.ext_alloc  = cli_ext_alloc;
    ops.ext_free   = cli_ext_free;
    ops.vfs_open   = cli_vfs_open;
    ops.vfs_close  = cli_vfs_close;
    ops.vfs_read   = cli_vfs_read;
    ops.vfs_write  = cli_vfs_write;
    ops.vfs_ctl    = cli_vfs_ctl;
    ops.getenv_str = cli_getenv;
    ops.resolve_provider = cli_resolve_provider;

    for (i = 1; i < argc; i++) {
        const char *a = argv[i];
        if (strcmp(a, "-a") == 0 || strcmp(a, "--") == 0) {
            rexx_argc = argc - (i + 1);
            rexx_argv = (const char *const *)(argv + i + 1);
            break;
        }
        if (strcmp(a, "-v") == 0 || strcmp(a, "--version") == 0) {
            printf("cREXX Version    : %s\n"
                   "VM Profile       : %s (sizeof(nano_value)=%lu B)\n"
                   "Loader Modes     : %s\n"
                   "Dynamic Plugins  : %s\n"
                   "Capabilities     : CORE DECIMAL FS_IO CLOCK\n"
                   "Absent           : NET_TLS CONCURRENCY REFLECTION\n"
                   "Decimal Backend  : %s\n",
                   CREXX_VERSION,
                   RXNANO_PROFILE_NAME, (unsigned long)sizeof(nano_value),
#ifdef RXNANO_XIP_ONLY
                   "XIP .rxnbin only (RXNANO_XIP_ONLY)",
#else
                   "XIP .rxnbin + streaming RXBIN 008 (.rxbin)",
#endif
#ifdef RXNANO_ENABLE_DLOPEN
                   "dlopen (.rxplugin) + static RXPA",
#elif defined(RXNANO_NO_LEGACY_RXPA)
                   "direct rxnano_native_fn only (zero-global mode)",
#else
                   "static RXPA only",
#endif
                   RXNANO_DECIMAL_NAME
            );
            exit_rc = 0;
            goto cleanup_args;
        }
        if (strcmp(a, "-h") == 0 || strcmp(a, "--help") == 0) {
            print_usage();
            exit_rc = 0;
            goto cleanup_args;
        }
        if (strcmp(a, "-c") == 0 || strcmp(a, "--license") == 0 || strcmp(a, "--copyright") == 0) {
            print_license();
            exit_rc = 0;
            goto cleanup_args;
        }
        if (strcmp(a, "--autoload") == 0) {
            autoload = 1;
        } else if (strcmp(a, "-n") == 0 || strcmp(a, "--no-autoload") == 0) {
            autoload = 0;
        } else if (strcmp(a, "--no-jit") == 0) {
            /* Compatibility no-op matching rxvm --no-jit */
        } else if (strcmp(a, "--jit") == 0) {
            fprintf(stderr, "ERROR: rxnano does not include a JIT compiler - try \"rxnano -h\"\n");
            exit_rc = 2;
            goto cleanup_args;
        } else if (strcmp(a, "--keep-lines") == 0) {
            keep_lines = 1;
        } else if (strcmp(a, "--fixed-arena") == 0) {
            cli.fixed_arena = 1;
        } else if (strcmp(a, "-m") == 0 || strcmp(a, "--mem-stats") == 0) {
            mem_stats = 1;
        } else if (strcmp(a, "-A") == 0 || strcmp(a, "--arena") == 0) {
            if (i + 1 >= argc || !parse_arena_bytes(argv[++i], 1u, &arena_bytes)) {
                fprintf(stderr, "ERROR: --arena requires a valid size >= 2K (e.g. 32K, 1M) - try \"rxnano -h\"\n");
                exit_rc = 2;
                goto cleanup_args;
            }
        } else if (strncmp(a, "--arena=", 8u) == 0) {
            if (!parse_arena_bytes(a + 8u, 1u, &arena_bytes)) {
                fprintf(stderr, "ERROR: --arena requires a valid size >= 2K (e.g. 32K, 1M) - try \"rxnano -h\"\n");
                exit_rc = 2;
                goto cleanup_args;
            }
        } else if (strcmp(a, "--arena-kb") == 0) {
            if (i + 1 >= argc || !parse_arena_bytes(argv[++i], 1024u, &arena_bytes)) {
                fprintf(stderr, "ERROR: --arena-kb requires an integer >= 2 - try \"rxnano -h\"\n");
                exit_rc = 2;
                goto cleanup_args;
            }
        } else if (strncmp(a, "--arena-kb=", 11u) == 0) {
            if (!parse_arena_bytes(a + 11u, 1024u, &arena_bytes)) {
                fprintf(stderr, "ERROR: --arena-kb requires an integer >= 2 - try \"rxnano -h\"\n");
                exit_rc = 2;
                goto cleanup_args;
            }
        } else if (strcmp(a, "-l") == 0) {
            if (i + 1 >= argc || add_dir_list(&cli, lib_dirs, &num_lib_dirs, argv[++i], 1) != 0) {
                fprintf(stderr, "ERROR: invalid or missing -l directory list - try \"rxnano -h\"\n");
                exit_rc = 2;
                goto cleanup_args;
            }
        } else if (strcmp(a, "--provider-path") == 0) {
            if (i + 1 >= argc || add_dir_list(&cli, lib_dirs, &num_lib_dirs, argv[++i], 1) != 0) {
                fprintf(stderr, "ERROR: invalid or missing --provider-path directory list - try \"rxnano -h\"\n");
                exit_rc = 2;
                goto cleanup_args;
            }
        } else if (strncmp(a, "--provider-path=", 16u) == 0) {
            if (add_dir_list(&cli, lib_dirs, &num_lib_dirs, a + 16u, 1) != 0) {
                fprintf(stderr, "ERROR: invalid --provider-path directory list - try \"rxnano -h\"\n");
                exit_rc = 2;
                goto cleanup_args;
            }
        } else if (strcmp(a, "-p") == 0 || strcmp(a, "--plugin") == 0) {
            if (i + 1 >= argc) {
                fprintf(stderr, "ERROR: -p/--plugin requires a plugin name or path - try \"rxnano -h\"\n");
                exit_rc = 2;
                goto cleanup_args;
            }
#ifdef RXNANO_ENABLE_DLOPEN
            if (num_plugin_args >= RXNANO_CLI_MAX_PLUGINS) {
                fprintf(stderr, "ERROR: too many -p/--plugin arguments\n");
                exit_rc = 2;
                goto cleanup_args;
            }
            plugin_args[num_plugin_args++] = argv[++i];
#else
            fprintf(stderr, "ERROR: dynamic plugins (-p) are not enabled in this rxnano build\n");
            exit_rc = 2;
            goto cleanup_args;
#endif
        } else if (a[0] == '-') {
            fprintf(stderr, "ERROR: unknown option \"%s\" - try \"rxnano -h\"\n", a);
            exit_rc = 2;
            goto cleanup_args;
        } else {
            if (num_mod_args >= RXNANO_CLI_MAX_MODULES) {
                fprintf(stderr, "ERROR: too many input modules (max %u)\n", (unsigned)RXNANO_CLI_MAX_MODULES);
                exit_rc = 2;
                goto cleanup_args;
            }
            mod_args[num_mod_args++] = a;
        }
    }

    if (num_mod_args == 0u) {
        fprintf(stderr, "ERROR: no input module specified - try \"rxnano -h\"\n");
        exit_rc = 2;
        goto cleanup_args;
    }

#ifdef RXNANO_ENABLE_DLOPEN
    /* Standard provider search order matching rxvm:
     *   1. Explicit -l / --provider-path directories (already registered above)
     *   2. <first_module_dir>/providers
     *   3. CREXX_PROVIDER_PATH environment variable
     *   4. <exe_dir>/providers and <exe_dir>
     *   5. "." */
    {
        char app_dir[512], prov_sub[540];
        const char *env_pp = getenv("CREXX_PROVIDER_PATH");
        extract_dirname(mod_args[0], app_dir, sizeof(app_dir));
        if (app_dir[0]) {
            snprintf(prov_sub, sizeof(prov_sub), "%s/providers", app_dir);
            (void)add_dir_list(&cli, owned_dirs, &num_owned_dirs, prov_sub, 0);
        }
        if (env_pp && *env_pp) {
            (void)add_dir_list(&cli, owned_dirs, &num_owned_dirs, env_pp, 0);
        }
        if (exe_dir[0]) {
            snprintf(prov_sub, sizeof(prov_sub), "%s/providers", exe_dir);
            (void)add_dir_list(&cli, owned_dirs, &num_owned_dirs, prov_sub, 0);
            rxnano_dlopen_add_dir(&cli.dl_state, exe_dir);
        }
        rxnano_dlopen_add_dir(&cli.dl_state, ".");
    }
#endif

    vm = (rxnano_vm *)malloc(rxnano_vm_struct_size());
    arena_buf = (unsigned char *)malloc(arena_bytes);
    if (!vm || !arena_buf) {
        fprintf(stderr, "ERROR: unable to allocate %lu byte arena\n", (unsigned long)arena_bytes);
        exit_rc = 2;
        goto done;
    }
    if (rxnano_init(vm, arena_buf, arena_bytes, &ops) != RXNANO_OK) {
        fprintf(stderr, "ERROR: rxnano initialization failed\n");
        exit_rc = 2;
        goto done;
    }
    cli.autoload     = autoload;
    cli.exe_dir      = exe_dir;
    cli.lib_dirs     = lib_dirs;
    cli.num_lib_dirs = num_lib_dirs;
    cli.mapped       = mapped;
    cli.num_mapped   = &num_mapped;
    cli.max_mapped   = sizeof(mapped) / sizeof(mapped[0]);
    rxnano_set_keep_lines(vm, keep_lines);

#ifdef RXNANO_ENABLE_DLOPEN
    for (m = 0u; m < num_plugin_args; m++) {
        if (!load_explicit_plugin(&cli, vm, lib_dirs, num_lib_dirs, exe_dir, plugin_args[m])) {
            fprintf(stderr, "ERROR: failed loading plugin \"%s\"\n", plugin_args[m]);
            exit_rc = 2;
            goto done;
        }
    }
#else
    (void)plugin_args;
    (void)num_plugin_args;
#endif

    /* Autoload standard library (preferring zero-copy XIP library.rxnbin if present) */
    if (autoload) {
        if (try_open_module("library", exe_dir, lib_dirs, num_lib_dirs, &mapped[num_mapped])) {
            rc = rxnano_load_rxbin(vm, mapped[num_mapped].data, mapped[num_mapped].size);
            if (rc == RXNANO_OK) num_mapped++;
            else close_file_ro(&mapped[num_mapped]);
        }
    }

    for (m = 0u; m < num_mod_args; m++) {
        size_t alen = strlen(mod_args[m]);
        if (alen > 9u && strcmp(mod_args[m] + alen - 9u, ".rxplugin") == 0) {
#ifdef RXNANO_ENABLE_DLOPEN
            if (!load_explicit_plugin(&cli, vm, lib_dirs, num_lib_dirs, exe_dir, mod_args[m])) {
                fprintf(stderr, "ERROR: failed loading plugin \"%s\"\n", mod_args[m]);
                exit_rc = 2;
                goto done;
            }
            continue;
#else
            fprintf(stderr, "ERROR: dynamic plugins (.rxplugin) are not enabled in this rxnano build\n");
            exit_rc = 2;
            goto done;
#endif
        }
        if (!try_open_module(mod_args[m], exe_dir, lib_dirs, num_lib_dirs, &mapped[num_mapped])) {
            fprintf(stderr, "ERROR: cannot open module \"%s\"\n", mod_args[m]);
            exit_rc = 2;
            goto done;
        }
        rc = rxnano_load_rxbin(vm, mapped[num_mapped].data, mapped[num_mapped].size);
        num_mapped++;
        if (rc != RXNANO_OK) {
            fprintf(stderr, "ERROR: failed loading \"%s\": %s\n",
                    mod_args[m], rxnano_last_error(vm));
            exit_rc = 2;
            goto done;
        }
    }

    rc = rxnano_link(vm);
    if (rc != RXNANO_OK) {
        fprintf(stderr, "ERROR: link failed: %s\n", rxnano_last_error(vm));
        exit_rc = 2;
        goto done;
    }

    rc = rxnano_run(vm, rexx_argc, rexx_argv, &exit_rc);
    if (rc != RXNANO_OK && exit_rc == 0) exit_rc = 1;

    if (mem_stats) {
        size_t sp_peak = 0u, hp_live = 0u, ar_cap = 0u;
        size_t hp_peak = vm->heap_peak_bytes;
        size_t comb_peak = vm->stack_peak + hp_peak;
        rxnano_memory_stats(vm, &sp_peak, &hp_live, &ar_cap);
        fprintf(stderr,
                "[rxnano-mem] stack_peak=%lu heap_peak=%lu combined_sram_peak=%lu heap_live_end=%lu initial_arena=%lu\n",
                (unsigned long)sp_peak, (unsigned long)hp_peak, (unsigned long)comb_peak,
                (unsigned long)hp_live, (unsigned long)ar_cap);
    }

done:
    if (vm) rxnano_destroy(vm);
#ifdef RXNANO_ENABLE_DLOPEN
    rxnano_dlopen_close_all(&cli.dl_state);
#endif
    for (m = 0u; m < num_mapped; m++) close_file_ro(&mapped[m]);
    free(arena_buf);
    free(vm);

cleanup_args:
    for (m = 0u; m < num_lib_dirs; m++) free(lib_dirs[m]);
    for (m = 0u; m < num_owned_dirs; m++) free(owned_dirs[m]);
    return exit_rc;
}

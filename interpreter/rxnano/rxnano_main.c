/*
 * cREXX License (MIT)
 *
 * Hosted CLI front-end for rxnano.
 * Wires POSIX/C stdio VFS, wall/monotonic clock, getenv, and optional Layer-2
 * dlopen .rxplugin discovery onto the freestanding rxnano_lib core.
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
#include "rxnano.h"
#include "rxnano_internal.h"

typedef struct rxnano_cli_ctx {
    int                  fixed_arena;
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

#ifdef RXNANO_ENABLE_DLOPEN
static int cli_resolve_provider(void *ud, rxnano_vm *vm, const char *provider_id) {
    rxnano_cli_ctx *c = (rxnano_cli_ctx *)ud;
    return rxnano_dlopen_resolve_provider(&c->dl_state, vm, provider_id);
}
#endif

typedef struct mapped_file {
    const unsigned char *data;
    size_t               size;
    int                  is_mmap;
    unsigned char       *heap_buf;
} mapped_file;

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
                           const char *const *lib_dirs, size_t num_lib_dirs,
                           mapped_file *out) {
    static const char * const EXTS[] = { "", ".rxnbin", ".rxbin" };
    char cand[1024];
    size_t e, d;

    for (e = 0u; e < 3u; e++) {
        snprintf(cand, sizeof(cand), "%s%s", arg, EXTS[e]);
        if (open_file_ro(cand, out)) return 1;
    }
    for (d = 0u; d < num_lib_dirs; d++) {
        for (e = 0u; e < 3u; e++) {
            snprintf(cand, sizeof(cand), "%s/%s%s", lib_dirs[d], arg, EXTS[e]);
            if (open_file_ro(cand, out)) return 1;
        }
    }
    if (exe_dir && exe_dir[0]) {
        for (e = 0u; e < 3u; e++) {
            snprintf(cand, sizeof(cand), "%s/%s%s", exe_dir, arg, EXTS[e]);
            if (open_file_ro(cand, out)) return 1;
        }
    }
    return 0;
}

static void extract_dirname(const char *argv0, char *out, size_t cap) {
    const char *slash1 = strrchr(argv0, '/');
    const char *slash2 = strrchr(argv0, '\\');
    const char *slash = (!slash1) ? slash2 : ((!slash2 || slash1 > slash2) ? slash1 : slash2);
    size_t len;
    if (!slash) { out[0] = '\0'; return; }
    len = (size_t)(slash - argv0);
    if (len >= cap) len = cap - 1u;
    memcpy(out, argv0, len);
    out[len] = '\0';
}

static void print_usage(void) {
    printf("cREXX rxnano Ultra-Compact Freestanding/XIP Interpreter\n"
           "Usage: rxnano [options] <module>... [-a <args>...]\n"
           "  -v, --version            Print profile and capability bands\n"
           "  -h, --help               Print this help\n"
           "  -n, --no-autoload        Do not autoload standard library.rxnbin/rxbin\n"
           "  -l <dir>                 Add module/plugin search directory\n"
           "  --provider-path <dir>    Add dynamic .rxplugin search directory\n"
           "  --keep-lines             Retain compact source line table from RXD8\n"
           "  --arena-kb <KB>          Initial fixed arena size in KiB (default 256)\n"
           "  --fixed-arena            Strict zero-malloc arena (no overflow slabs)\n"
           "  --mem-stats              Report arena stack peak & live heap on stderr\n"
           "  -a                       Pass remaining arguments to Rexx main()\n");
}

int main(int argc, char **argv) {
    rxnano_cli_ctx cli;
    rxnano_host_ops ops;
    char exe_dir[512];
    const char *lib_dirs[8];
    size_t num_lib_dirs = 0u;
    const char *mod_args[32];
    size_t num_mod_args = 0u;
    int rexx_argc = 0;
    const char *const *rexx_argv = NULL;
    int autoload = 1, keep_lines = 0, mem_stats = 0;
    size_t arena_kb = 256u;
    unsigned char *arena_buf = NULL;
    rxnano_vm *vm = NULL;
    mapped_file mapped[34];
    size_t num_mapped = 0u, m;
    int i, rc, exit_rc = 0;

    memset(&cli, 0, sizeof(cli));
#ifdef RXNANO_ENABLE_DLOPEN
    rxnano_dlopen_init(&cli.dl_state);
#endif
    extract_dirname(argc > 0 ? argv[0] : "", exe_dir, sizeof(exe_dir));
#ifdef RXNANO_ENABLE_DLOPEN
    if (exe_dir[0]) rxnano_dlopen_add_dir(&cli.dl_state, exe_dir);
    rxnano_dlopen_add_dir(&cli.dl_state, ".");
#endif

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
#ifdef RXNANO_ENABLE_DLOPEN
    ops.resolve_provider = cli_resolve_provider;
#endif

    for (i = 1; i < argc; i++) {
        const char *a = argv[i];
        if (strcmp(a, "-a") == 0) {
            rexx_argc = argc - (i + 1);
            rexx_argv = (const char *const *)(argv + i + 1);
            break;
        }
        if (strcmp(a, "-v") == 0 || strcmp(a, "--version") == 0) {
            printf("cREXX VM Profile : %s (sizeof(nano_value)=%lu B)\n"
                   "Capabilities     : CORE DECIMAL FS_IO CLOCK\n"
                   "Absent           : NET_TLS CONCURRENCY REFLECTION\n"
                   "Decimal Backend  : nano_dec (inline u64 + base-10^4)\n",
                   RXNANO_PROFILE_NAME, (unsigned long)sizeof(nano_value));
            return 0;
        }
        if (strcmp(a, "-h") == 0 || strcmp(a, "--help") == 0) {
            print_usage();
            return 0;
        }
        if (strcmp(a, "-n") == 0 || strcmp(a, "--no-autoload") == 0) {
            autoload = 0;
        } else if (strcmp(a, "--keep-lines") == 0) {
            keep_lines = 1;
        } else if (strcmp(a, "--fixed-arena") == 0) {
            cli.fixed_arena = 1;
        } else if (strcmp(a, "--mem-stats") == 0) {
            mem_stats = 1;
        } else if (strcmp(a, "--arena-kb") == 0 && i + 1 < argc) {
            long kb = atol(argv[++i]);
            if (kb >= 1) arena_kb = (size_t)kb;
        } else if ((strcmp(a, "-l") == 0 || strcmp(a, "--provider-path") == 0) && i + 1 < argc) {
            const char *dir = argv[++i];
            if (num_lib_dirs < 8u) lib_dirs[num_lib_dirs++] = dir;
#ifdef RXNANO_ENABLE_DLOPEN
            rxnano_dlopen_add_dir(&cli.dl_state, dir);
#endif
        } else if (a[0] == '-') {
            fprintf(stderr, "rxnano: unknown option '%s'\n", a);
            return 2;
        } else {
            if (num_mod_args < 32u) mod_args[num_mod_args++] = a;
        }
    }

    if (num_mod_args == 0u) {
        print_usage();
        return 2;
    }

    vm = (rxnano_vm *)malloc(rxnano_vm_struct_size());
    arena_buf = (unsigned char *)malloc(arena_kb * 1024u);
    if (!vm || !arena_buf) {
        fprintf(stderr, "rxnano: unable to allocate %lu KiB arena\n", (unsigned long)arena_kb);
        free(vm); free(arena_buf);
        return 2;
    }
    if (rxnano_init(vm, arena_buf, arena_kb * 1024u, &ops) != RXNANO_OK) {
        fprintf(stderr, "rxnano: initialization failed\n");
        free(vm); free(arena_buf);
        return 2;
    }
    rxnano_set_keep_lines(vm, keep_lines);

    /* Autoload standard library (preferring zero-copy XIP library.rxnbin if present) */
    if (autoload) {
        if (try_open_module("library", exe_dir, lib_dirs, num_lib_dirs, &mapped[num_mapped])) {
            rc = rxnano_load_rxbin(vm, mapped[num_mapped].data, mapped[num_mapped].size);
            if (rc == RXNANO_OK) num_mapped++;
            else close_file_ro(&mapped[num_mapped]);
        }
    }

    for (m = 0u; m < num_mod_args; m++) {
#ifdef RXNANO_ENABLE_DLOPEN
        size_t alen = strlen(mod_args[m]);
        if (alen > 9u && strcmp(mod_args[m] + alen - 9u, ".rxplugin") == 0) {
            if (rxnano_dlopen_load_file(&cli.dl_state, vm, mod_args[m]) != RXNANO_OK) {
                fprintf(stderr, "rxnano: failed loading plugin '%s'\n", mod_args[m]);
                exit_rc = 2;
                goto done;
            }
            continue;
        }
#endif
        if (!try_open_module(mod_args[m], exe_dir, lib_dirs, num_lib_dirs, &mapped[num_mapped])) {
            fprintf(stderr, "rxnano: cannot open module '%s'\n", mod_args[m]);
            exit_rc = 2;
            goto done;
        }
        rc = rxnano_load_rxbin(vm, mapped[num_mapped].data, mapped[num_mapped].size);
        num_mapped++;
        if (rc != RXNANO_OK) {
            fprintf(stderr, "rxnano: failed loading '%s': %s\n",
                    mod_args[m], rxnano_last_error(vm));
            exit_rc = 2;
            goto done;
        }
    }

    rc = rxnano_link(vm);
    if (rc != RXNANO_OK) {
        fprintf(stderr, "rxnano: link error: %s\n", rxnano_last_error(vm));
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
    rxnano_destroy(vm);
#ifdef RXNANO_ENABLE_DLOPEN
    rxnano_dlopen_close_all(&cli.dl_state);
#endif
    for (m = 0u; m < num_mapped; m++) close_file_ro(&mapped[m]);
    free(arena_buf);
    free(vm);
    return exit_rc;
}

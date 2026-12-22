/*
 * cREXX License (MIT)
 *
 * Minimal ISO C99 Stage-0 bootstrap launcher for `crexx-dev`
 * (`AGENTS.md` "Scripting language", M6.3).
 *
 * Why this step is written in C99:
 *   On a clean developer laptop or bare CI runner before cREXX is installed,
 *   no Rexx interpreter (`rxbvm`) is available on PATH yet. Per `AGENTS.md`
 *   ("Use C only for a bootstrap step that must run before Rexx is available.
 *   Document why that step runs early and where it hands control to Rexx"),
 *   this single-file C99 bootstrap resolves or brings up the minimal Stage-0
 *   Rexx runtime (`rxbvm`, `rxc-boot`, `rxas-boot`, `rxpa-contract`,
 *   `library.rxbin`, `rxfs.rxplugin`, `rx_hash.rxplugin`), compiles the pure
 *   Level B Rexx orchestrator (`scripts/crexx_dev.crexx` and its shared
 *   `scripts/lib/qa_*.crexx` / `scripts/qa_*.crexx` modules) into an isolated
 *   temporary runtime directory outside the repository working tree, and
 *   immediately hands control to `rxbvm --no-autoload crexx_dev.rxbin ... -a`.
 *
 *   All preset policy, manifest hashing, GHCR ORAS restore, Ninja action
 *   auditing, and CTest orchestration live exclusively in Rexx.
 */
#if !defined(_WIN32)
#define _POSIX_C_SOURCE 200809L
#endif

#include <errno.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

#if defined(_WIN32)
#include <direct.h>
#include <io.h>
#include <process.h>
#include <windows.h>
#define PATH_SEP '\\'
#define PATH_SEP_STR "\\"
#define EXE_EXT ".exe"
#else
#include <sys/types.h>
#include <sys/wait.h>
#include <unistd.h>
#if defined(__APPLE__)
#include <mach-o/dyld.h>
#endif
#define PATH_SEP '/'
#define PATH_SEP_STR "/"
#define EXE_EXT ""
#endif

#define MAX_P 4096

typedef struct {
    char rxbvm[MAX_P];
    char rxc_boot[MAX_P];
    char rxas_boot[MAX_P];
    char rxpa_contract[MAX_P];
    char library_rxbin[MAX_P];
    char rxfs_plugin[MAX_P];
    char rxhash_plugin[MAX_P];
} stage0_kit_t;

static int is_file_nonempty(const char *p) {
    struct stat st;
    if (!p || !p[0]) return 0;
    if (stat(p, &st) != 0) return 0;
#if defined(_WIN32)
    return ((st.st_mode & _S_IFMT) == _S_IFREG) && st.st_size > 0;
#else
    return S_ISREG(st.st_mode) && st.st_size > 0;
#endif
}

static int is_dir_exists(const char *p) {
    struct stat st;
    if (!p || !p[0]) return 0;
    if (stat(p, &st) != 0) return 0;
#if defined(_WIN32)
    return ((st.st_mode & _S_IFMT) == _S_IFDIR) != 0;
#else
    return S_ISDIR(st.st_mode) != 0;
#endif
}

static int file_sig(const char *p, unsigned long long *sz, unsigned long long *mt) {
    struct stat st;
    if (stat(p, &st) != 0) return -1;
    *sz = (unsigned long long)st.st_size;
    *mt = (unsigned long long)st.st_mtime;
    return 0;
}

static void to_native_seps(char *p) {
    size_t i;
    for (i = 0u; p[i]; ++i) {
#if defined(_WIN32)
        if (p[i] == '/') p[i] = '\\';
#else
        if (p[i] == '\\') p[i] = '/';
#endif
    }
}

static void join2(char *out, size_t cap, const char *a, const char *b) {
    size_t alen = strlen(a);
    while (alen > 1u && (a[alen - 1u] == '/' || a[alen - 1u] == '\\')) {
        if (alen == 3u && a[1] == ':') break;
        alen--;
    }
    snprintf(out, cap, "%.*s%s%s", (int)alen, a, PATH_SEP_STR, b);
    to_native_seps(out);
}

static void parent_dir_of(const char *path, char *out, size_t cap) {
    const char *slash = strrchr(path, '/');
    const char *bslash = strrchr(path, '\\');
    size_t len;
    if (!slash || (bslash && bslash > slash)) slash = bslash;
    if (!slash) {
        snprintf(out, cap, ".");
        return;
    }
    len = (size_t)(slash - path);
    if (len == 0u) len = 1u;
    if (len == 2u && path[1] == ':') len = 3u;
    if (len >= cap) len = cap - 1u;
    memcpy(out, path, len);
    out[len] = '\0';
}

static int mkdir_single(const char *p) {
    if (is_dir_exists(p)) return 0;
#if defined(_WIN32)
    if (_mkdir(p) == 0 || errno == EEXIST) return 0;
#else
    if (mkdir(p, 0755) == 0 || errno == EEXIST) return 0;
#endif
    return -1;
}

static int mkdir_p(const char *dir) {
    char tmp[MAX_P];
    size_t len, i;
    if (!dir || !dir[0]) return -1;
    if (is_dir_exists(dir)) return 0;
    snprintf(tmp, sizeof(tmp), "%s", dir);
    to_native_seps(tmp);
    len = strlen(tmp);
    while (len > 1u && tmp[len - 1u] == PATH_SEP) {
        if (len == 3u && tmp[1] == ':') break;
        tmp[--len] = '\0';
    }
    for (i = 1u; i < len; ++i) {
        if (tmp[i] == PATH_SEP) {
            if (i == 2u && tmp[1] == ':') continue;
            tmp[i] = '\0';
            if (mkdir_single(tmp) != 0) return -1;
            tmp[i] = PATH_SEP;
        }
    }
    return mkdir_single(tmp);
}

static int copy_binary_file(const char *src, const char *dst) {
    FILE *in_f, *out_f;
    unsigned char buf[16384];
    size_t n;
    in_f = fopen(src, "rb");
    if (!in_f) return -1;
    out_f = fopen(dst, "wb");
    if (!out_f) {
        fclose(in_f);
        return -1;
    }
    while ((n = fread(buf, 1u, sizeof(buf), in_f)) > 0u) {
        if (fwrite(buf, 1u, n, out_f) != n) {
            fclose(in_f);
            fclose(out_f);
            return -1;
        }
    }
    fclose(in_f);
    if (fclose(out_f) != 0) return -1;
    return 0;
}

static int resolve_self_exe(char *buf, size_t cap, const char *argv0) {
#if defined(_WIN32)
    DWORD n = GetModuleFileNameA(NULL, buf, (DWORD)cap);
    if (n > 0 && n < (DWORD)cap) return 0;
#elif defined(__APPLE__)
    uint32_t sz = (uint32_t)cap;
    if (_NSGetExecutablePath(buf, &sz) == 0) return 0;
#elif defined(__linux__)
    ssize_t n = readlink("/proc/self/exe", buf, cap - 1u);
    if (n > 0) {
        buf[n] = '\0';
        return 0;
    }
#endif
    if (argv0 && argv0[0] && strlen(argv0) < cap) {
        snprintf(buf, cap, "%s", argv0);
        return 0;
    }
    return -1;
}

static int get_cwd_str(char *buf, size_t cap) {
#if defined(_WIN32)
    return _getcwd(buf, (int)cap) ? 0 : -1;
#else
    return getcwd(buf, cap) ? 0 : -1;
#endif
}

static int set_env_kv(const char *k, const char *v) {
#if defined(_WIN32)
    return _putenv_s(k, v);
#else
    return setenv(k, v, 1);
#endif
}

#if defined(_WIN32)
static char *quote_win_arg(const char *arg) {
    size_t len = strlen(arg);
    int need_quote = (len == 0u);
    size_t i, p, bs, k;
    char *out;
    for (i = 0u; i < len; ++i) {
        if (arg[i] == ' ' || arg[i] == '\t' || arg[i] == '"') {
            need_quote = 1;
            break;
        }
    }
    if (!need_quote) {
        char *copy = (char *)malloc(len + 1u);
        if (copy) memcpy(copy, arg, len + 1u);
        return copy;
    }
    out = (char *)malloc(len * 2u + 4u);
    if (!out) return NULL;
    p = 0u;
    out[p++] = '"';
    bs = 0u;
    for (i = 0u; i < len; ++i) {
        if (arg[i] == '\\') {
            bs++;
        } else if (arg[i] == '"') {
            for (k = 0u; k < bs * 2u + 1u; ++k) out[p++] = '\\';
            out[p++] = '"';
            bs = 0u;
        } else {
            for (k = 0u; k < bs; ++k) out[p++] = '\\';
            out[p++] = arg[i];
            bs = 0u;
        }
    }
    for (i = 0u; i < bs * 2u; ++i) out[p++] = '\\';
    out[p++] = '"';
    out[p] = '\0';
    return out;
}
#endif

static int run_proc_wait(const char *exe, char *const argv[], int redirect_stdout_to_stderr) {
#if defined(_WIN32)
    int count = 0, i;
    char **qargv;
    intptr_t rc;
    int saved_out = -1;
    while (argv[count]) count++;
    qargv = (char **)calloc((size_t)count + 1u, sizeof(char *));
    if (!qargv) return 2;
    for (i = 0; i < count; ++i) {
        qargv[i] = quote_win_arg(argv[i]);
        if (!qargv[i]) {
            int j;
            for (j = 0; j < i; ++j) free(qargv[j]);
            free(qargv);
            return 2;
        }
    }
    qargv[count] = NULL;
    if (redirect_stdout_to_stderr) {
        fflush(stdout);
        saved_out = _dup(1);
        if (saved_out >= 0) _dup2(2, 1);
    }
    rc = _spawnvp(_P_WAIT, exe, (const char *const *)qargv);
    if (saved_out >= 0) {
        fflush(stdout);
        _dup2(saved_out, 1);
        _close(saved_out);
    }
    for (i = 0; i < count; ++i) free(qargv[i]);
    free(qargv);
    if (rc < 0) return 2;
    return (int)rc;
#else
    pid_t pid = fork();
    int status = 0;
    if (pid < 0) return 2;
    if (pid == 0) {
        if (redirect_stdout_to_stderr) {
            (void)dup2(STDERR_FILENO, STDOUT_FILENO);
        }
        execvp(exe, argv);
        fprintf(stderr, "crexx-dev bootstrap error: failed launching %s: %s\n", exe, strerror(errno));
        _exit(127);
    }
    while (waitpid(pid, &status, 0) < 0) {
        if (errno != EINTR) return 2;
    }
    if (WIFEXITED(status)) return WEXITSTATUS(status);
    return 2;
#endif
}

static int is_repo_root(const char *dir) {
    char v[MAX_P], s[MAX_P];
    if (!dir || !dir[0]) return 0;
    join2(v, sizeof(v), dir, "VERSION");
    join2(s, sizeof(s), dir, "scripts/crexx_dev.crexx");
    return is_file_nonempty(v) && is_file_nonempty(s);
}

static int find_repo_upward(const char *start, char *out, size_t cap) {
    char cur[MAX_P], next[MAX_P];
    int depth;
    if (!start || !start[0]) return -1;
    snprintf(cur, sizeof(cur), "%s", start);
    for (depth = 0; depth < 12; ++depth) {
        if (is_repo_root(cur)) {
            snprintf(out, cap, "%s", cur);
            return 0;
        }
        parent_dir_of(cur, next, sizeof(next));
        if (strcmp(next, cur) == 0) break;
        snprintf(cur, sizeof(cur), "%s", next);
    }
    return -1;
}

static int kit_complete(const stage0_kit_t *k) {
    return is_file_nonempty(k->rxbvm) &&
           is_file_nonempty(k->rxc_boot) &&
           is_file_nonempty(k->rxas_boot) &&
           is_file_nonempty(k->rxpa_contract) &&
           is_file_nonempty(k->library_rxbin) &&
           is_file_nonempty(k->rxfs_plugin) &&
           is_file_nonempty(k->rxhash_plugin);
}

static int try_kit_from_prefix(const char *prefix, stage0_kit_t *k) {
    if (!prefix || !prefix[0]) return 0;
    memset(k, 0, sizeof(*k));
    join2(k->rxbvm, sizeof(k->rxbvm), prefix, "bin/rxbvm" EXE_EXT);
    join2(k->rxc_boot, sizeof(k->rxc_boot), prefix, "bin/rxc-boot" EXE_EXT);
    join2(k->rxas_boot, sizeof(k->rxas_boot), prefix, "bin/rxas-boot" EXE_EXT);
    join2(k->rxpa_contract, sizeof(k->rxpa_contract), prefix, "bin/rxpa-contract" EXE_EXT);
    join2(k->library_rxbin, sizeof(k->library_rxbin), prefix, "bin/library.rxbin");
    if (!is_file_nonempty(k->library_rxbin)) {
        join2(k->library_rxbin, sizeof(k->library_rxbin), prefix, "stage0/rxfnsb/stage0/library.rxbin");
    }
    join2(k->rxfs_plugin, sizeof(k->rxfs_plugin), prefix, "bin/rxfs.rxplugin");
    join2(k->rxhash_plugin, sizeof(k->rxhash_plugin), prefix, "bin/providers/rx_hash.rxplugin");
    if (!is_file_nonempty(k->rxhash_plugin)) {
        join2(k->rxhash_plugin, sizeof(k->rxhash_plugin), prefix, "bin/rx_hash.rxplugin");
    }
    return kit_complete(k);
}

static int try_kit_from_packages(const char *pkgs, stage0_kit_t *k) {
    if (!pkgs || !pkgs[0]) return 0;
    memset(k, 0, sizeof(*k));
    join2(k->rxbvm, sizeof(k->rxbvm), pkgs, "vm/bin/rxbvm" EXE_EXT);
    join2(k->rxc_boot, sizeof(k->rxc_boot), pkgs, "boot-runtime/bin/rxc-boot" EXE_EXT);
    join2(k->rxas_boot, sizeof(k->rxas_boot), pkgs, "boot-runtime/bin/rxas-boot" EXE_EXT);
    join2(k->rxpa_contract, sizeof(k->rxpa_contract), pkgs, "bootstrap/bin/rxpa-contract" EXE_EXT);
    join2(k->library_rxbin, sizeof(k->library_rxbin), pkgs, "libraries/bin/library.rxbin");
    if (!is_file_nonempty(k->library_rxbin)) {
        join2(k->library_rxbin, sizeof(k->library_rxbin), pkgs, "bootstrap-library/stage0/rxfnsb/stage0/library.rxbin");
    }
    join2(k->rxfs_plugin, sizeof(k->rxfs_plugin), pkgs, "native/bin/rxfs.rxplugin");
    if (!is_file_nonempty(k->rxfs_plugin)) {
        join2(k->rxfs_plugin, sizeof(k->rxfs_plugin), pkgs, "bootstrap/bin/rxfs.rxplugin");
    }
    if (!is_file_nonempty(k->rxfs_plugin)) {
        join2(k->rxfs_plugin, sizeof(k->rxfs_plugin), pkgs, "product/bin/rxfs.rxplugin");
    }
    join2(k->rxhash_plugin, sizeof(k->rxhash_plugin), pkgs, "native/bin/providers/rx_hash.rxplugin");
    if (!is_file_nonempty(k->rxhash_plugin)) {
        join2(k->rxhash_plugin, sizeof(k->rxhash_plugin), pkgs, "native/bin/rx_hash.rxplugin");
    }
    if (!is_file_nonempty(k->rxhash_plugin)) {
        join2(k->rxhash_plugin, sizeof(k->rxhash_plugin), pkgs, "product/bin/providers/rx_hash.rxplugin");
    }
    if (!is_file_nonempty(k->rxhash_plugin)) {
        join2(k->rxhash_plugin, sizeof(k->rxhash_plugin), pkgs, "product/bin/rx_hash.rxplugin");
    }
    return kit_complete(k);
}

static void resolve_temp_base(char *out, size_t cap) {
    const char *e = getenv("RUNNER_TEMP");
    if (!e || !e[0]) e = getenv("TMPDIR");
    if (!e || !e[0]) e = getenv("TEMP");
    if (!e || !e[0]) e = getenv("TMP");
#if defined(_WIN32)
    if (!e || !e[0]) e = "C:\\Temp";
#else
    if (!e || !e[0]) e = "/tmp";
#endif
    snprintf(out, cap, "%s", e);
    to_native_seps(out);
}

static unsigned long fnv1a_str(const char *s) {
    unsigned long h = 2166136261ul;
    while (*s) {
        h ^= (unsigned char)(*s++);
        h *= 16777619ul;
    }
    return h;
}

static int build_cold_stage0(const char *repo_root, const char *boot_build, stage0_kit_t *kit) {
    const char *cmake_bin = getenv("CREXX_CMAKE");
    char *cfg_argv[16];
    char *bld_argv[14];
    if (!cmake_bin || !cmake_bin[0]) cmake_bin = "cmake";

    fprintf(stderr, "crexx-dev bootstrap: building minimal Stage-0 C runtime in %s ...\n", boot_build);
    cfg_argv[0] = (char *)cmake_bin;
    cfg_argv[1] = "-S";
    cfg_argv[2] = (char *)repo_root;
    cfg_argv[3] = "-B";
    cfg_argv[4] = (char *)boot_build;
    cfg_argv[5] = "-G";
    cfg_argv[6] = "Ninja";
    cfg_argv[7] = "-DCMAKE_BUILD_TYPE=Release";
    cfg_argv[8] = "-DBUILD_TESTING=OFF";
    cfg_argv[9] = "-DENABLE_LLAMA=OFF";
    cfg_argv[10] = "-DENABLE_PARSER_MODE=OFF";
    cfg_argv[11] = "-DCREXX_ENABLE_JIT=OFF";
    cfg_argv[12] = "-DCREXX_BUILD_RESEARCH_COMPILERS=OFF";
    cfg_argv[13] = "-DCREXX_ALLOW_NETWORK_DOWNLOADS=OFF";
    cfg_argv[14] = NULL;
    if (run_proc_wait(cmake_bin, cfg_argv, 1) != 0) {
        fprintf(stderr, "crexx-dev bootstrap error: Stage-0 CMake configure failed\n");
        return -1;
    }

    bld_argv[0] = (char *)cmake_bin;
    bld_argv[1] = "--build";
    bld_argv[2] = (char *)boot_build;
    bld_argv[3] = "--target";
    bld_argv[4] = "rxbvm";
    bld_argv[5] = "rxc-boot";
    bld_argv[6] = "rxas-boot";
    bld_argv[7] = "rxpa-contract";
    bld_argv[8] = "library-unlinked";
    bld_argv[9] = "fs";
    bld_argv[10] = "_hash";
    bld_argv[11] = NULL;
    if (run_proc_wait(cmake_bin, bld_argv, 1) != 0) {
        fprintf(stderr, "crexx-dev bootstrap error: Stage-0 CMake build failed\n");
        return -1;
    }
    return try_kit_from_prefix(boot_build, kit) ? 0 : -1;
}

#if defined(_WIN32)
static void prepend_win_dll_dirs(const stage0_kit_t *kit) {
    char d1[MAX_P], d2[MAX_P], d3[MAX_P];
    const char *old_path = getenv("PATH");
    size_t cap;
    char *combined;
    parent_dir_of(kit->rxbvm, d1, sizeof(d1));
    parent_dir_of(kit->rxc_boot, d2, sizeof(d2));
    parent_dir_of(kit->rxfs_plugin, d3, sizeof(d3));
    cap = strlen(d1) + strlen(d2) + strlen(d3) + (old_path ? strlen(old_path) : 0u) + 16u;
    combined = (char *)malloc(cap);
    if (!combined) return;
    snprintf(combined, cap, "%s;%s;%s;%s", d1, d2, d3, old_path ? old_path : "");
    set_env_kv("PATH", combined);
    free(combined);
}
#endif

typedef struct {
    const char *rel_src;
    const char *stem;
} rexx_mod_t;

static const rexx_mod_t REXX_MODULES[8] = {
    {"scripts/lib/qa_common.crexx", "qa_common"},
    {"scripts/lib/qa_plan.crexx", "qa_plan"},
    {"scripts/qa_fixtures.crexx", "qa_fixtures"},
    {"scripts/lib/qa_package.crexx", "qa_package"},
    {"scripts/qa_package_exchange.crexx", "qa_package_exchange"},
    {"scripts/qa_stage.crexx", "qa_stage"},
    {"scripts/lib/qa_ninja_audit.crexx", "qa_ninja_audit"},
    {"scripts/crexx_dev.crexx", "crexx_dev"}
};

static int compute_runtime_stamp(const char *repo_root, const stage0_kit_t *kit, char *out, size_t cap) {
    size_t pos = 0u;
    int i, n;
    unsigned long long sz = 0ull, mt = 0ull;
    const char *kit_files[7];
    kit_files[0] = kit->rxbvm;
    kit_files[1] = kit->rxc_boot;
    kit_files[2] = kit->rxas_boot;
    kit_files[3] = kit->rxpa_contract;
    kit_files[4] = kit->library_rxbin;
    kit_files[5] = kit->rxfs_plugin;
    kit_files[6] = kit->rxhash_plugin;

    for (i = 0; i < 7; ++i) {
        if (file_sig(kit_files[i], &sz, &mt) != 0) return -1;
        n = snprintf(out + pos, cap - pos, "T%d:%s:%llu:%llu\n", i, kit_files[i], sz, mt);
        if (n < 0 || (size_t)n >= cap - pos) return -1;
        pos += (size_t)n;
    }
    for (i = 0; i < 8; ++i) {
        char src[MAX_P];
        join2(src, sizeof(src), repo_root, REXX_MODULES[i].rel_src);
        if (file_sig(src, &sz, &mt) != 0) return -1;
        n = snprintf(out + pos, cap - pos, "S%d:%s:%llu:%llu\n", i, src, sz, mt);
        if (n < 0 || (size_t)n >= cap - pos) return -1;
        pos += (size_t)n;
    }
    return 0;
}

static int ensure_rexx_runtime(const char *repo_root, const stage0_kit_t *kit, const char *rt_dir) {
    char expected_stamp[16384];
    char actual_stamp[16384];
    char stamp_path[MAX_P];
    char contracts_dir[MAX_P];
    char lib_dst[MAX_P];
    char fs_contract[MAX_P];
    char hash_contract[MAX_P];
    FILE *sf;
    int i, all_present = 1;

    if (compute_runtime_stamp(repo_root, kit, expected_stamp, sizeof(expected_stamp)) != 0) {
        fprintf(stderr, "crexx-dev bootstrap error: missing pure-Rexx orchestrator sources under %s\n", repo_root);
        return -1;
    }
    join2(stamp_path, sizeof(stamp_path), rt_dir, "stamp.txt");
    join2(lib_dst, sizeof(lib_dst), rt_dir, "library.rxbin");
    if (!is_file_nonempty(lib_dst)) all_present = 0;
    for (i = 0; i < 8 && all_present; ++i) {
        char rxbin[MAX_P], sub[128];
        snprintf(sub, sizeof(sub), "%s.rxbin", REXX_MODULES[i].stem);
        join2(rxbin, sizeof(rxbin), rt_dir, sub);
        if (!is_file_nonempty(rxbin)) all_present = 0;
    }

    if (all_present && is_file_nonempty(stamp_path)) {
        sf = fopen(stamp_path, "rb");
        if (sf) {
            size_t rd = fread(actual_stamp, 1u, sizeof(actual_stamp) - 1u, sf);
            fclose(sf);
            actual_stamp[rd] = '\0';
            if (strcmp(actual_stamp, expected_stamp) == 0) return 0;
        }
    }

    join2(contracts_dir, sizeof(contracts_dir), rt_dir, "contracts");
    if (mkdir_p(contracts_dir) != 0) {
        fprintf(stderr, "crexx-dev bootstrap error: cannot create runtime dir %s\n", contracts_dir);
        return -1;
    }
    if (copy_binary_file(kit->library_rxbin, lib_dst) != 0) {
        fprintf(stderr, "crexx-dev bootstrap error: failed staging library.rxbin\n");
        return -1;
    }

    join2(fs_contract, sizeof(fs_contract), contracts_dir, "rxfs.rxbin");
    join2(hash_contract, sizeof(hash_contract), contracts_dir, "rx_hash.rxbin");
    {
        char *c1[9];
        c1[0] = (char *)kit->rxpa_contract;
        c1[1] = "--rxbin";
        c1[2] = "--provider";
        c1[3] = "rxfs";
        c1[4] = (char *)kit->rxfs_plugin;
        c1[5] = "-o";
        c1[6] = fs_contract;
        c1[7] = NULL;
        if (run_proc_wait(kit->rxpa_contract, c1, 1) != 0) {
            fprintf(stderr, "crexx-dev bootstrap error: rxpa-contract failed for rxfs\n");
            return -1;
        }
        c1[3] = "rx_hash";
        c1[4] = (char *)kit->rxhash_plugin;
        c1[6] = hash_contract;
        if (run_proc_wait(kit->rxpa_contract, c1, 1) != 0) {
            fprintf(stderr, "crexx-dev bootstrap error: rxpa-contract failed for rx_hash\n");
            return -1;
        }
    }

    for (i = 0; i < 8; ++i) {
        char src[MAX_P], out_stem[MAX_P];
        char *rc_argv[12];
        char *as_argv[5];
        join2(src, sizeof(src), repo_root, REXX_MODULES[i].rel_src);
        join2(out_stem, sizeof(out_stem), rt_dir, REXX_MODULES[i].stem);

        rc_argv[0] = (char *)kit->rxc_boot;
        rc_argv[1] = "-x";
        rc_argv[2] = "--no-exe-import";
        rc_argv[3] = "-i";
        rc_argv[4] = (char *)rt_dir;
        rc_argv[5] = "-i";
        rc_argv[6] = contracts_dir;
        rc_argv[7] = "-o";
        rc_argv[8] = out_stem;
        rc_argv[9] = src;
        rc_argv[10] = NULL;
        if (run_proc_wait(kit->rxc_boot, rc_argv, 1) != 0) {
            fprintf(stderr, "crexx-dev bootstrap error: rxc-boot failed compiling %s\n", REXX_MODULES[i].rel_src);
            return -1;
        }

        as_argv[0] = (char *)kit->rxas_boot;
        as_argv[1] = "-o";
        as_argv[2] = out_stem;
        as_argv[3] = out_stem;
        as_argv[4] = NULL;
        if (run_proc_wait(kit->rxas_boot, as_argv, 1) != 0) {
            fprintf(stderr, "crexx-dev bootstrap error: rxas-boot failed assembling %s\n", REXX_MODULES[i].stem);
            return -1;
        }
    }

    sf = fopen(stamp_path, "wb");
    if (sf) {
        fwrite(expected_stamp, 1u, strlen(expected_stamp), sf);
        fclose(sf);
    }
    return 0;
}

int main(int argc, char **argv) {
    char self_path[MAX_P], self_dir[MAX_P], self_parent[MAX_P], cwd_dir[MAX_P];
    char repo_root[MAX_P];
    char cache_dir[MAX_P], cache_current[MAX_P];
    char temp_base[MAX_P], rt_dir[MAX_P], boot_build[MAX_P];
    const char *cli_root = NULL;
    const char *cli_cache = NULL;
    const char *cli_boot = NULL;
    const char *cli_pkgs = NULL;
    const char *cli_build = NULL;
    int plan_flag = 0, help_flag = 0;
    int i;
    stage0_kit_t kit;
    int have_kit = 0;

    for (i = 1; i < argc; ++i) {
        const char *a = argv[i];
        if (strcmp(a, "--plan") == 0) plan_flag = 1;
        else if (strcmp(a, "-h") == 0 || strcmp(a, "--help") == 0) help_flag = 1;
        else if (strcmp(a, "--root") == 0 && i + 1 < argc) cli_root = argv[++i];
        else if (strncmp(a, "--root=", 7u) == 0) cli_root = a + 7;
        else if (strcmp(a, "--cache-dir") == 0 && i + 1 < argc) cli_cache = argv[++i];
        else if (strncmp(a, "--cache-dir=", 12u) == 0) cli_cache = a + 12;
        else if (strcmp(a, "--from-bootstrap") == 0 && i + 1 < argc) cli_boot = argv[++i];
        else if (strncmp(a, "--from-bootstrap=", 17u) == 0) cli_boot = a + 17;
        else if (strcmp(a, "--from-packages") == 0 && i + 1 < argc) cli_pkgs = argv[++i];
        else if (strncmp(a, "--from-packages=", 16u) == 0) cli_pkgs = a + 16;
        else if (strcmp(a, "--from-build") == 0 && i + 1 < argc) cli_build = argv[++i];
        else if (strncmp(a, "--from-build=", 13u) == 0) cli_build = a + 13;
    }

    if (help_flag && argc <= 2) {
        printf("Build cREXX examples, libraries, documentation or compilers (Pure Rexx)\n");
        printf("  crexx-dev fetch-tools [--from-bootstrap <dir> | --from-build <dir> | --from-packages <dir>] [--offline] [--plan]\n");
        printf("  crexx-dev <docs|app-fast|lib-dev|compiler-debug> [--target <t>...] [--run-tests | --test <regex>] [--offline] [--plan]\n");
        printf("  crexx-dev refresh [--tools | --from-source <app-fast|lib-dev>] [--offline] [--plan]\n");
        printf("  crexx-dev clean <cache|docs|app-fast|lib-dev|compiler-debug|all> [--plan]\n");
        printf("  crexx-dev preflight [build-dir]\n");
        printf("See docs/qa-bootstrap.md for prerequisites, examples and what each preset builds.\n");
        return 0;
    }

    self_path[0] = '\0';
    self_dir[0] = '\0';
    self_parent[0] = '\0';
    if (resolve_self_exe(self_path, sizeof(self_path), argc > 0 ? argv[0] : NULL) == 0) {
        parent_dir_of(self_path, self_dir, sizeof(self_dir));
        parent_dir_of(self_dir, self_parent, sizeof(self_parent));
    }
    if (get_cwd_str(cwd_dir, sizeof(cwd_dir)) != 0) snprintf(cwd_dir, sizeof(cwd_dir), ".");

    repo_root[0] = '\0';
    if (cli_root && is_repo_root(cli_root)) {
        snprintf(repo_root, sizeof(repo_root), "%s", cli_root);
    } else if (getenv("CREXX_REPO_ROOT") && is_repo_root(getenv("CREXX_REPO_ROOT"))) {
        snprintf(repo_root, sizeof(repo_root), "%s", getenv("CREXX_REPO_ROOT"));
    } else if (find_repo_upward(cwd_dir, repo_root, sizeof(repo_root)) != 0) {
        if (self_dir[0] && find_repo_upward(self_dir, repo_root, sizeof(repo_root)) != 0) {
            repo_root[0] = '\0';
        }
    }
#if defined(CREXX_DEFAULT_REPO_ROOT)
    if (!repo_root[0] && is_repo_root(CREXX_DEFAULT_REPO_ROOT)) {
        snprintf(repo_root, sizeof(repo_root), "%s", CREXX_DEFAULT_REPO_ROOT);
    }
#endif
    if (!repo_root[0]) {
        fprintf(stderr, "crexx-dev bootstrap error: unable to locate cREXX repository root (pass --root <dir>)\n");
        return 2;
    }
    to_native_seps(repo_root);
    set_env_kv("CREXX_REPO_ROOT", repo_root);

    if (cli_cache && cli_cache[0]) {
        snprintf(cache_dir, sizeof(cache_dir), "%s", cli_cache);
    } else {
        join2(cache_dir, sizeof(cache_dir), repo_root, "cmake-build-host-cache");
    }
    join2(cache_current, sizeof(cache_current), cache_dir, "current");

    resolve_temp_base(temp_base, sizeof(temp_base));

    /* Resolve Stage-0 Rexx tools in priority order */
    if (!have_kit && cli_boot) have_kit = try_kit_from_prefix(cli_boot, &kit);
    if (!have_kit && cli_pkgs) have_kit = try_kit_from_packages(cli_pkgs, &kit);
    if (!have_kit && cli_build) have_kit = try_kit_from_prefix(cli_build, &kit);
    if (!have_kit) have_kit = try_kit_from_prefix(cache_current, &kit);
    if (!have_kit && self_parent[0]) have_kit = try_kit_from_prefix(self_parent, &kit);

    if (!have_kit) {
        const char *env_boot_bld = getenv("CREXX_DEV_BOOT_BUILD");
        if (env_boot_bld && env_boot_bld[0]) {
            snprintf(boot_build, sizeof(boot_build), "%s", env_boot_bld);
        } else if (plan_flag || (getenv("RUNNER_TEMP") && getenv("RUNNER_TEMP")[0])) {
            char sub[96];
            snprintf(sub, sizeof(sub), "crexx-dev-stage0-%08lx", fnv1a_str(repo_root));
            join2(boot_build, sizeof(boot_build), temp_base, sub);
        } else {
            join2(boot_build, sizeof(boot_build), repo_root, "cmake-build-bootstrap");
        }
        have_kit = try_kit_from_prefix(boot_build, &kit);
        if (!have_kit) {
            if (build_cold_stage0(repo_root, boot_build, &kit) != 0) return 2;
            have_kit = 1;
        }
    }

#if defined(_WIN32)
    prepend_win_dll_dirs(&kit);
#endif

    if (getenv("CREXX_DEV_RUNTIME_DIR") && getenv("CREXX_DEV_RUNTIME_DIR")[0]) {
        snprintf(rt_dir, sizeof(rt_dir), "%s", getenv("CREXX_DEV_RUNTIME_DIR"));
        to_native_seps(rt_dir);
    } else {
        char sub[96];
        snprintf(sub, sizeof(sub), "crexx-dev-runtime-%08lx", fnv1a_str(repo_root));
        join2(rt_dir, sizeof(rt_dir), temp_base, sub);
    }

    if (ensure_rexx_runtime(repo_root, &kit, rt_dir) != 0) return 2;

    /* Hand off directly to rxbvm running pure-Rexx scripts/crexx_dev.crexx */
    {
        char m_main[MAX_P], m_audit[MAX_P], m_stage[MAX_P], m_exch[MAX_P];
        char m_pkg[MAX_P], m_fix[MAX_P], m_plan[MAX_P], m_comm[MAX_P], m_lib[MAX_P];
        const int fixed_count = 14;
        int total_args = fixed_count + (argc > 1 ? (argc - 1) : 0);
        char **child_argv = (char **)calloc((size_t)total_args + 1u, sizeof(char *));
        if (!child_argv) return 2;

        join2(m_main, sizeof(m_main), rt_dir, "crexx_dev.rxbin");
        join2(m_audit, sizeof(m_audit), rt_dir, "qa_ninja_audit.rxbin");
        join2(m_stage, sizeof(m_stage), rt_dir, "qa_stage.rxbin");
        join2(m_exch, sizeof(m_exch), rt_dir, "qa_package_exchange.rxbin");
        join2(m_pkg, sizeof(m_pkg), rt_dir, "qa_package.rxbin");
        join2(m_fix, sizeof(m_fix), rt_dir, "qa_fixtures.rxbin");
        join2(m_plan, sizeof(m_plan), rt_dir, "qa_plan.rxbin");
        join2(m_comm, sizeof(m_comm), rt_dir, "qa_common.rxbin");
        join2(m_lib, sizeof(m_lib), rt_dir, "library.rxbin");

        child_argv[0] = kit.rxbvm;
        child_argv[1] = "--no-autoload";
        child_argv[2] = m_main;
        child_argv[3] = m_audit;
        child_argv[4] = m_stage;
        child_argv[5] = m_exch;
        child_argv[6] = m_pkg;
        child_argv[7] = m_fix;
        child_argv[8] = m_plan;
        child_argv[9] = m_comm;
        child_argv[10] = m_lib;
        child_argv[11] = kit.rxfs_plugin;
        child_argv[12] = kit.rxhash_plugin;
        child_argv[13] = "-a";
        for (i = 1; i < argc; ++i) {
            child_argv[fixed_count + (i - 1)] = argv[i];
        }
        child_argv[total_args] = NULL;

#if defined(_WIN32)
        {
            int rc = run_proc_wait(kit.rxbvm, child_argv, 0);
            free(child_argv);
            return rc;
        }
#else
        execv(kit.rxbvm, child_argv);
        fprintf(stderr, "crexx-dev bootstrap error: failed executing %s: %s\n", kit.rxbvm, strerror(errno));
        free(child_argv);
        return 2;
#endif
    }
}

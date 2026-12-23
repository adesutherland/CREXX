/*
 * cREXX License (MIT)
 *
 * Minimal ISO C99 Stage-0 bootstrap launcher for `crexx-dev` and `crexx-qa`
 * (`AGENTS.md` "Scripting language", M6.3 & W2A-3).
 *
 * Why this step is written in C99:
 *   On a clean developer laptop or bare CI runner before cREXX is installed,
 *   no Rexx interpreter (`rxbvm`) is available on PATH yet. Per `AGENTS.md`
 *   ("Use C only for a bootstrap step that must run before Rexx is available.
 *   Document why that step runs early and where it hands control to Rexx"),
 *   this single-file C99 bootstrap resolves or brings up the minimal Stage-0
 *   Rexx runtime (`rxbvm`, `rxc-boot`, `rxas-boot`, `rxpa-contract`,
 *   `library.rxbin`, `rxfs.rxplugin`, `rx_hash.rxplugin`), compiles the needed
 *   pure Level B Rexx modules under `scripts/` and `tools/` into an isolated
 *   temporary runtime directory outside the repository working tree, and immediately hands control to
 *   `rxbvm --no-autoload <entry>.rxbin <deps.rxbin>... -a`.
 *
 *   All build policy, Ninja action replay, portable RXBIN verification,
 *   sanitizer qualification, GHCR ORAS exchange, and CTest orchestration live
 *   exclusively in pure Level B Rexx.
 */
#if !defined(_WIN32)
#define _POSIX_C_SOURCE 200809L
#endif

#include <ctype.h>
#include <errno.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>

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
#define NUM_KNOWN_MODS 63

typedef struct {
    char rxbvm[MAX_P];
    char rxc_boot[MAX_P];
    char rxas_boot[MAX_P];
    char rxpa_contract[MAX_P];
    char library_rxbin[MAX_P];
    char rxfs_plugin[MAX_P];
    char rxhash_plugin[MAX_P];
} stage0_kit_t;

typedef struct {
    const char *rel_src;
    const char *stem;
} rexx_mod_t;

/* Topological order across all pure-Rexx developer, CI, replay, and sanitizer modules */
static const rexx_mod_t ALL_REXX_MODULES[NUM_KNOWN_MODS] = {
    {"scripts/lib/qa_common.crexx", "qa_common"},
    {"scripts/lib/qa_plan.crexx", "qa_plan"},
    {"tools/sanitizer_fixture_integrity.crexx", "sanitizer_fixture_integrity"},
    {"scripts/qa_fixtures.crexx", "qa_fixtures"},
    {"scripts/lib/qa_package.crexx", "qa_package"},
    {"scripts/qa_package_exchange.crexx", "qa_package_exchange"},
    {"scripts/qa_stage.crexx", "qa_stage"},
    {"scripts/lib/qa_ninja_audit.crexx", "qa_ninja_audit"},
    {"scripts/crexx_dev.crexx", "crexx_dev"},
    {"scripts/qa_forge.crexx", "qa_forge"},
    {"scripts/qa_portable.crexx", "qa_portable"},
    {"scripts/ci_matrix.crexx", "ci_matrix"},
    {"scripts/qa_reuse.crexx", "qa_reuse"},
    {"scripts/qa_actions.crexx", "qa_actions"},
    {"scripts/qa_audit_inputs.crexx", "qa_audit_inputs"},
    {"scripts/qa_preflight.crexx", "qa_preflight"},
    {"scripts/qa_component.crexx", "qa_component"},
    {"scripts/qa_portable_benchmark.crexx", "qa_portable_benchmark"},
    {"scripts/qa_vm_suite.crexx", "qa_vm_suite"},
    {"scripts/qa_vm_bundle.crexx", "qa_vm_bundle"},
    {"tools/sanitizer_policy.crexx", "sanitizer_policy"},
    {"tools/sanitizer_ci.crexx", "sanitizer_ci"},
    {"scripts/qa_owner_asan.crexx", "qa_owner_asan"},
    {"scripts/publish_snapshot.crexx", "publish_snapshot"},
    {"scripts/qa_seed.crexx", "qa_seed"},
    {"scripts/qa_generation_inputs.crexx", "qa_generation_inputs"},
    {"scripts/qa_generations.crexx", "qa_generations"},
    {"scripts/qa_retention.crexx", "qa_retention"},
    {"scripts/steward.crexx", "steward"},
    {"scripts/release_archive.crexx", "release_archive"},
    {"scripts/release_consumer.crexx", "release_consumer"},
    {"tests/native-inference/package_acceptance.crexx", "package_acceptance"},
    {"scripts/package_core_release.crexx", "package_core_release"},
    {"scripts/package_sdk_release.crexx", "package_sdk_release"},
    {"scripts/qa_installed.crexx", "qa_installed"},
    {"tools/qa_workspace.crexx", "qa_workspace"},
    {"scripts/check_source_hygiene.crexx", "check_source_hygiene"},
    {"tools/build-system/audit/check_missingdeps.crexx", "check_missingdeps"},
    {"scripts/llama_package.crexx", "llama_package"},
    {"scripts/refresh_package_manifests.crexx", "refresh_package_manifests"},
    {"scripts/windows_release_assets.crexx", "windows_release_assets"},
    {"scripts/package_llama_installer.crexx", "package_llama_installer"},
    {"scripts/sign_windows_packages.crexx", "sign_windows_packages"},
    {"scripts/sign_windows_snapshot.crexx", "sign_windows_snapshot"},
    {"scripts/test_macos_stapling.crexx", "test_macos_stapling"},
    {"scripts/package_llama_release.crexx", "package_llama_release"},
    {"scripts/build_llama_manager.crexx", "build_llama_manager"},
    {"tests/native-inference/release_smoke.crexx", "release_smoke"},
    {"scripts/test_llama_installed.crexx", "test_llama_installed"},
    {"scripts/test_llama_windows_installer.crexx", "test_llama_windows_installer"},
    {"scripts/resolve_installer_qa_source.crexx", "resolve_installer_qa_source"},
    {"scripts/fetch_signed_windows_qa.crexx", "fetch_signed_windows_qa"},
    {"packages/rexx-csv/packaging/build_crexx.crexx", "build_crexx"},
    {"packages/rexx-csv/packaging/build_classic.crexx", "build_classic"},
    {"packages/rexx-csv/packaging/build_netrexx.crexx", "build_netrexx"},
    {"packages/rexx-csv/tests/netrexx_support.crexx", "netrexx_support"},
    {"packages/rexx-csv/tests/check_crexx.crexx", "check_crexx"},
    {"packages/rexx-csv/tests/check_package.crexx", "check_package"},
    {"packages/rexx-csv/tests/check_classic.crexx", "check_classic"},
    {"packages/rexx-csv/tests/check_classic_package.crexx", "check_classic_package"},
    {"packages/rexx-csv/tests/check_netrexx.crexx", "check_netrexx"},
    {"packages/rexx-csv/tests/check_netrexx_package.crexx", "check_netrexx_package"},
    {"packages/rexx-csv/tests/qualify_hosted.crexx", "qualify_hosted"}
};

static unsigned long long wall_now_ms(void) {
#if defined(_WIN32)
    FILETIME ft;
    ULARGE_INTEGER uli;
    GetSystemTimeAsFileTime(&ft);
    uli.LowPart = ft.dwLowDateTime;
    uli.HighPart = ft.dwHighDateTime;
    if (uli.QuadPart < 116444736000000000ULL) return 0ULL;
    return (unsigned long long)((uli.QuadPart - 116444736000000000ULL) / 10000ULL);
#else
    struct timespec ts;
    if (clock_gettime(CLOCK_REALTIME, &ts) == 0) {
        return (unsigned long long)ts.tv_sec * 1000ULL + (unsigned long long)(ts.tv_nsec / 1000000L);
    }
    return (unsigned long long)time(NULL) * 1000ULL;
#endif
}

static unsigned long current_pid_num(void) {
#if defined(_WIN32)
    return (unsigned long)GetCurrentProcessId();
#else
    return (unsigned long)getpid();
#endif
}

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
    if (_mkdir(p) == 0 || errno == EEXIST || is_dir_exists(p)) return 0;
#else
    if (mkdir(p, 0755) == 0 || errno == EEXIST || is_dir_exists(p)) return 0;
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

static int atomic_replace_file(const char *src_tmp, const char *dst) {
#if defined(_WIN32)
    if (MoveFileExA(src_tmp, dst, MOVEFILE_REPLACE_EXISTING | MOVEFILE_COPY_ALLOWED)) return 0;
    return -1;
#else
    return rename(src_tmp, dst) == 0 ? 0 : -1;
#endif
}

static void remove_if_exists(const char *p) {
    if (!p || !p[0]) return;
    (void)remove(p);
}

static void rmdir_if_empty(const char *d) {
    if (!d || !d[0]) return;
#if defined(_WIN32)
    (void)_rmdir(d);
#else
    (void)rmdir(d);
#endif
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

static int write_text_atomic(const char *work_dir, const char *name_tag, const char *dst, const char *text) {
    char tmp[MAX_P];
    FILE *f;
    size_t len = strlen(text);
    join2(tmp, sizeof(tmp), work_dir, name_tag);
    f = fopen(tmp, "wb");
    if (!f) return -1;
    if (len > 0u && fwrite(text, 1u, len, f) != len) {
        fclose(f);
        remove_if_exists(tmp);
        return -1;
    }
    if (fclose(f) != 0) {
        remove_if_exists(tmp);
        return -1;
    }
    if (atomic_replace_file(tmp, dst) != 0) {
        remove_if_exists(tmp);
        return -1;
    }
    return 0;
}

static int file_equals_str(const char *path, const char *expected) {
    FILE *f;
    size_t elen = strlen(expected);
    char *buf;
    size_t rd;
    int eq = 0;
    if (!is_file_nonempty(path)) return 0;
    f = fopen(path, "rb");
    if (!f) return 0;
    buf = (char *)malloc(elen + 2u);
    if (!buf) {
        fclose(f);
        return 0;
    }
    rd = fread(buf, 1u, elen + 1u, f);
    fclose(f);
    if (rd == elen && memcmp(buf, expected, elen) == 0) eq = 1;
    free(buf);
    return eq;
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

static void pick_first_existing(char *dst, size_t cap, const char *base, const char *const rels[], int nrels) {
    int i;
    char cand[MAX_P];
    dst[0] = '\0';
    if (!base || !base[0]) return;
    for (i = 0; i < nrels; ++i) {
        join2(cand, sizeof(cand), base, rels[i]);
        if (is_file_nonempty(cand)) {
            snprintf(dst, cap, "%s", cand);
            return;
        }
    }
}

static int try_kit_from_prefix(const char *prefix, stage0_kit_t *k) {
    static const char *const lib_rels[3] = {
        "bin/library.rxbin",
        "stage0/rxfnsb/stage0/library.rxbin",
        "stage0/bin/library.rxbin"
    };
    static const char *const hash_rels[2] = {
        "bin/providers/rx_hash.rxplugin",
        "bin/rx_hash.rxplugin"
    };
    if (!prefix || !prefix[0]) return 0;
    memset(k, 0, sizeof(*k));
    join2(k->rxbvm, sizeof(k->rxbvm), prefix, "bin/rxbvm" EXE_EXT);
    join2(k->rxc_boot, sizeof(k->rxc_boot), prefix, "bin/rxc-boot" EXE_EXT);
    join2(k->rxas_boot, sizeof(k->rxas_boot), prefix, "bin/rxas-boot" EXE_EXT);
    join2(k->rxpa_contract, sizeof(k->rxpa_contract), prefix, "bin/rxpa-contract" EXE_EXT);
    pick_first_existing(k->library_rxbin, sizeof(k->library_rxbin), prefix, lib_rels, 3);
    join2(k->rxfs_plugin, sizeof(k->rxfs_plugin), prefix, "bin/rxfs.rxplugin");
    pick_first_existing(k->rxhash_plugin, sizeof(k->rxhash_plugin), prefix, hash_rels, 2);
    return kit_complete(k);
}

static int try_kit_from_import_or_packages(const char *root, stage0_kit_t *k) {
    static const char *const vm_rels[4] = {
        "host/bin/rxbvm" EXE_EXT,
        "seed/bin/rxbvm" EXE_EXT,
        "product/bin/rxbvm" EXE_EXT,
        "vm/bin/rxbvm" EXE_EXT
    };
    static const char *const rxc_rels[5] = {
        "host/bin/rxc-boot" EXE_EXT,
        "seed/bin/rxc-boot" EXE_EXT,
        "bootstrap-tools/bin/rxc-boot" EXE_EXT,
        "boot-runtime/bin/rxc-boot" EXE_EXT,
        "product/bin/rxc-boot" EXE_EXT
    };
    static const char *const rxas_rels[5] = {
        "host/bin/rxas-boot" EXE_EXT,
        "seed/bin/rxas-boot" EXE_EXT,
        "bootstrap-tools/bin/rxas-boot" EXE_EXT,
        "boot-runtime/bin/rxas-boot" EXE_EXT,
        "product/bin/rxas-boot" EXE_EXT
    };
    static const char *const contract_rels[4] = {
        "host/bin/rxpa-contract" EXE_EXT,
        "seed/bin/rxpa-contract" EXE_EXT,
        "bootstrap/bin/rxpa-contract" EXE_EXT,
        "product/bin/rxpa-contract" EXE_EXT
    };
    static const char *const lib_rels[7] = {
        "host/bin/library.rxbin",
        "product/bin/library.rxbin",
        "libraries/bin/library.rxbin",
        "seed/stage0/rxfnsb/stage0/library.rxbin",
        "seed/bin/library.rxbin",
        "bootstrap-library/stage0/bin/library.rxbin",
        "bootstrap-library/stage0/rxfnsb/stage0/library.rxbin"
    };
    static const char *const fs_rels[5] = {
        "host/bin/rxfs.rxplugin",
        "seed/bin/rxfs.rxplugin",
        "product/bin/rxfs.rxplugin",
        "native/bin/rxfs.rxplugin",
        "bootstrap/bin/rxfs.rxplugin"
    };
    static const char *const hash_rels[8] = {
        "host/bin/providers/rx_hash.rxplugin",
        "host/bin/rx_hash.rxplugin",
        "seed/bin/providers/rx_hash.rxplugin",
        "seed/bin/rx_hash.rxplugin",
        "product/bin/providers/rx_hash.rxplugin",
        "product/bin/rx_hash.rxplugin",
        "native/bin/providers/rx_hash.rxplugin",
        "native/bin/rx_hash.rxplugin"
    };
    if (!root || !root[0]) return 0;
    if (try_kit_from_prefix(root, k)) return 1;
    memset(k, 0, sizeof(*k));
    pick_first_existing(k->rxbvm, sizeof(k->rxbvm), root, vm_rels, 4);
    pick_first_existing(k->rxc_boot, sizeof(k->rxc_boot), root, rxc_rels, 5);
    pick_first_existing(k->rxas_boot, sizeof(k->rxas_boot), root, rxas_rels, 5);
    pick_first_existing(k->rxpa_contract, sizeof(k->rxpa_contract), root, contract_rels, 4);
    pick_first_existing(k->library_rxbin, sizeof(k->library_rxbin), root, lib_rels, 7);
    pick_first_existing(k->rxfs_plugin, sizeof(k->rxfs_plugin), root, fs_rels, 5);
    pick_first_existing(k->rxhash_plugin, sizeof(k->rxhash_plugin), root, hash_rels, 8);
    return kit_complete(k);
}

static int try_kit_from_build_arg(const char *cand_dir, stage0_kit_t *k) {
    char marker[MAX_P], cache_p[MAX_P], line[MAX_P];
    FILE *f;
    if (!cand_dir || !cand_dir[0] || !is_dir_exists(cand_dir)) return 0;
    join2(marker, sizeof(marker), cand_dir, "CMakeFiles/qa-bootstrap-dir.txt");
    f = fopen(marker, "rb");
    if (f) {
        if (fgets(line, (int)sizeof(line), f)) {
            size_t len = strlen(line);
            while (len > 0u && (line[len - 1u] == '\n' || line[len - 1u] == '\r' ||
                                line[len - 1u] == ' ' || line[len - 1u] == '\t')) {
                line[--len] = '\0';
            }
            fclose(f);
            if (len > 0u && try_kit_from_import_or_packages(line, k)) return 1;
        } else {
            fclose(f);
        }
    }
    join2(cache_p, sizeof(cache_p), cand_dir, "CMakeCache.txt");
    f = fopen(cache_p, "rb");
    if (f) {
        while (fgets(line, (int)sizeof(line), f)) {
            const char *eq = NULL;
            if (strncmp(line, "CREXX_BOOTSTRAP_DIR:", 20u) == 0) eq = strchr(line + 20u, '=');
            else if (strncmp(line, "CREXX_QA_IMPORT:", 16u) == 0) eq = strchr(line + 16u, '=');
            if (eq && eq[1]) {
                char val[MAX_P];
                size_t len;
                snprintf(val, sizeof(val), "%s", eq + 1);
                len = strlen(val);
                while (len > 0u && (val[len - 1u] == '\n' || val[len - 1u] == '\r' ||
                                    val[len - 1u] == ' ' || val[len - 1u] == '\t')) {
                    val[--len] = '\0';
                }
                if (len > 0u && strcmp(val, "NOTFOUND") != 0 && try_kit_from_import_or_packages(val, k)) {
                    fclose(f);
                    return 1;
                }
            }
        }
        fclose(f);
    }
    return try_kit_from_prefix(cand_dir, k);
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
    char *cfg_argv[24];
    char *bld_argv[14];
    int ci = 0;
    if (!cmake_bin || !cmake_bin[0]) cmake_bin = "cmake";

    /* Stage-0 bootstrap builds a temporary local helper VM (`rxbvm` + `rxc-boot` +
     * `rxas-boot`) when no prebuilt bootstrap package is present yet.  Outlining
     * all VM instruction handlers (`all-outline`) avoids multi-megabyte single-TU
     * codegen blowup on `rxvmintp.c` (~15-20s cold build on GCC/Clang/MSVC) while
     * `-O2`/`/O2` keeps pure-Rexx Ninja-graph analysis at full native speed. */
    fprintf(stderr, "crexx-dev bootstrap: building minimal Stage-0 C runtime in %s ...\n", boot_build);
    cfg_argv[ci++] = (char *)cmake_bin;
    cfg_argv[ci++] = "-S";
    cfg_argv[ci++] = (char *)repo_root;
    cfg_argv[ci++] = "-B";
    cfg_argv[ci++] = (char *)boot_build;
    cfg_argv[ci++] = "-G";
    cfg_argv[ci++] = "Ninja";
#if defined(_MSC_VER)
    cfg_argv[ci++] = "-DCMAKE_BUILD_TYPE=Release";
    cfg_argv[ci++] = "-DCMAKE_C_FLAGS_RELEASE=/MD /O2 /DNDEBUG";
    cfg_argv[ci++] = "-DCMAKE_CXX_FLAGS_RELEASE=/MD /O2 /DNDEBUG";
#else
    cfg_argv[ci++] = "-DCMAKE_BUILD_TYPE=Debug";
    cfg_argv[ci++] = "-DCMAKE_C_FLAGS_DEBUG=-O2 -DNDEBUG";
    cfg_argv[ci++] = "-DCMAKE_CXX_FLAGS_DEBUG=-O2 -DNDEBUG";
#endif
    cfg_argv[ci++] = "-DCREXX_VM_HANDLER_PANEL=all-outline";
    cfg_argv[ci++] = "-DBUILD_TESTING=OFF";
    cfg_argv[ci++] = "-DENABLE_LLAMA=OFF";
    cfg_argv[ci++] = "-DENABLE_PARSER_MODE=OFF";
    cfg_argv[ci++] = "-DCREXX_ENABLE_JIT=OFF";
    cfg_argv[ci++] = "-DCREXX_BUILD_RESEARCH_COMPILERS=OFF";
    cfg_argv[ci++] = "-DCREXX_ALLOW_NETWORK_DOWNLOADS=OFF";
    cfg_argv[ci] = NULL;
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

static int ends_with_crexx(const char *s) {
    size_t len;
    if (!s) return 0;
    len = strlen(s);
    if (len <= 6u) return 0;
    return strcmp(s + len - 6u, ".crexx") == 0;
}

static void extract_stem_from_path(const char *path, char *out, size_t cap) {
    const char *slash = strrchr(path, '/');
    const char *bslash = strrchr(path, '\\');
    const char *base;
    size_t len;
    if (!slash || (bslash && bslash > slash)) slash = bslash;
    base = slash ? (slash + 1) : path;
    len = strlen(base);
    if (len > 6u && strcmp(base + len - 6u, ".crexx") == 0) {
        len -= 6u;
    }
    if (len >= cap) len = cap - 1u;
    memcpy(out, base, len);
    out[len] = '\0';
}

static int find_known_mod_by_stem(const char *stem) {
    int i;
    for (i = 0; i < NUM_KNOWN_MODS; ++i) {
        if (strcmp(ALL_REXX_MODULES[i].stem, stem) == 0) return i;
    }
    return -1;
}

static void scan_rexx_imports_recursive(const char *repo_root, const char *src_path, int need[NUM_KNOWN_MODS]) {
    FILE *f = fopen(src_path, "rb");
    char line[1024];
    int lines_read = 0;
    if (!f) return;
    while (lines_read < 120 && fgets(line, (int)sizeof(line), f)) {
        const char *p = line;
        char ident[128];
        size_t k = 0u;
        int idx;
        lines_read++;
        while (*p == ' ' || *p == '\t') p++;
        if (tolower((unsigned char)p[0]) == 'i' &&
            tolower((unsigned char)p[1]) == 'm' &&
            tolower((unsigned char)p[2]) == 'p' &&
            tolower((unsigned char)p[3]) == 'o' &&
            tolower((unsigned char)p[4]) == 'r' &&
            tolower((unsigned char)p[5]) == 't' &&
            (p[6] == ' ' || p[6] == '\t')) {
            p += 6;
            while (*p == ' ' || *p == '\t') p++;
            while ((*p >= 'a' && *p <= 'z') || (*p >= 'A' && *p <= 'Z') ||
                   (*p >= '0' && *p <= '9') || *p == '_') {
                if (k + 1u < sizeof(ident)) ident[k++] = *p;
                p++;
            }
            ident[k] = '\0';
            idx = find_known_mod_by_stem(ident);
            if (idx >= 0 && !need[idx]) {
                char dep_src[MAX_P];
                need[idx] = 1;
                join2(dep_src, sizeof(dep_src), repo_root, ALL_REXX_MODULES[idx].rel_src);
                scan_rexx_imports_recursive(repo_root, dep_src, need);
            }
        }
    }
    fclose(f);
}

static int compute_kit_stamp(const stage0_kit_t *kit, char *out, size_t cap) {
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
    return 0;
}

static int ensure_kit_contracts(const stage0_kit_t *kit, const char *rt_dir, const char *work_dir, const char *kit_stamp) {
    char contracts_dir[MAX_P], lib_dst[MAX_P], fs_contract[MAX_P], hash_contract[MAX_P], stamp_path[MAX_P];
    char lib_tmp[MAX_P], fs_tmp[MAX_P], hash_tmp[MAX_P];
    char *c1[9];

    join2(contracts_dir, sizeof(contracts_dir), rt_dir, "contracts");
    join2(lib_dst, sizeof(lib_dst), rt_dir, "library.rxbin");
    join2(fs_contract, sizeof(fs_contract), contracts_dir, "rxfs.rxbin");
    join2(hash_contract, sizeof(hash_contract), contracts_dir, "rx_hash.rxbin");
    join2(stamp_path, sizeof(stamp_path), rt_dir, "kit.stamp");

    if (is_file_nonempty(lib_dst) &&
        is_file_nonempty(fs_contract) &&
        is_file_nonempty(hash_contract) &&
        file_equals_str(stamp_path, kit_stamp)) {
        return 0;
    }

    if (mkdir_p(contracts_dir) != 0 || mkdir_p(work_dir) != 0) {
        fprintf(stderr, "crexx-dev bootstrap error: cannot create runtime dir %s\n", contracts_dir);
        return -1;
    }

    join2(lib_tmp, sizeof(lib_tmp), work_dir, "library.rxbin.tmp");
    if (copy_binary_file(kit->library_rxbin, lib_tmp) != 0 ||
        atomic_replace_file(lib_tmp, lib_dst) != 0) {
        remove_if_exists(lib_tmp);
        fprintf(stderr, "crexx-dev bootstrap error: failed staging library.rxbin\n");
        return -1;
    }

    join2(fs_tmp, sizeof(fs_tmp), work_dir, "rxfs.rxbin");
    join2(hash_tmp, sizeof(hash_tmp), work_dir, "rx_hash.rxbin");

    c1[0] = (char *)kit->rxpa_contract;
    c1[1] = "--rxbin";
    c1[2] = "--provider";
    c1[3] = "rxfs";
    c1[4] = (char *)kit->rxfs_plugin;
    c1[5] = "-o";
    c1[6] = fs_tmp;
    c1[7] = NULL;
    if (run_proc_wait(kit->rxpa_contract, c1, 1) != 0 ||
        atomic_replace_file(fs_tmp, fs_contract) != 0) {
        remove_if_exists(fs_tmp);
        fprintf(stderr, "crexx-dev bootstrap error: rxpa-contract failed for rxfs\n");
        return -1;
    }

    c1[3] = "rx_hash";
    c1[4] = (char *)kit->rxhash_plugin;
    c1[6] = hash_tmp;
    if (run_proc_wait(kit->rxpa_contract, c1, 1) != 0 ||
        atomic_replace_file(hash_tmp, hash_contract) != 0) {
        remove_if_exists(hash_tmp);
        fprintf(stderr, "crexx-dev bootstrap error: rxpa-contract failed for rx_hash\n");
        return -1;
    }

    return write_text_atomic(work_dir, "kit.stamp.tmp", stamp_path, kit_stamp);
}

static int compile_one_rexx_module(const stage0_kit_t *kit, const char *rt_dir, const char *work_dir,
                                   const char *src_path, const char *stem, const char *expected_stamp) {
    char rxbin_dst[MAX_P], stamp_dst[MAX_P], sub[256];
    char contracts_dir[MAX_P], work_stem[MAX_P], work_rxbin[MAX_P], work_rxas[MAX_P];
    char *rc_argv[12];
    char *as_argv[5];

    snprintf(sub, sizeof(sub), "%s.rxbin", stem);
    join2(rxbin_dst, sizeof(rxbin_dst), rt_dir, sub);
    snprintf(sub, sizeof(sub), "%s.stamp", stem);
    join2(stamp_dst, sizeof(stamp_dst), rt_dir, sub);

    if (is_file_nonempty(rxbin_dst) && file_equals_str(stamp_dst, expected_stamp)) {
        return 0;
    }

    if (mkdir_p(work_dir) != 0) return -1;
    join2(contracts_dir, sizeof(contracts_dir), rt_dir, "contracts");
    join2(work_stem, sizeof(work_stem), work_dir, stem);
    snprintf(sub, sizeof(sub), "%s.rxbin", stem);
    join2(work_rxbin, sizeof(work_rxbin), work_dir, sub);
    snprintf(sub, sizeof(sub), "%s.rxas", stem);
    join2(work_rxas, sizeof(work_rxas), work_dir, sub);

    rc_argv[0] = (char *)kit->rxc_boot;
    rc_argv[1] = "-x";
    rc_argv[2] = "--no-exe-import";
    rc_argv[3] = "-i";
    rc_argv[4] = (char *)rt_dir;
    rc_argv[5] = "-i";
    rc_argv[6] = contracts_dir;
    rc_argv[7] = "-o";
    rc_argv[8] = work_stem;
    rc_argv[9] = (char *)src_path;
    rc_argv[10] = NULL;
    if (run_proc_wait(kit->rxc_boot, rc_argv, 1) != 0) {
        remove_if_exists(work_rxas);
        fprintf(stderr, "crexx-dev bootstrap error: rxc-boot failed compiling %s\n", src_path);
        return -1;
    }

    as_argv[0] = (char *)kit->rxas_boot;
    as_argv[1] = "-o";
    as_argv[2] = work_stem;
    as_argv[3] = work_stem;
    as_argv[4] = NULL;
    if (run_proc_wait(kit->rxas_boot, as_argv, 1) != 0) {
        remove_if_exists(work_rxas);
        remove_if_exists(work_rxbin);
        fprintf(stderr, "crexx-dev bootstrap error: rxas-boot failed assembling %s\n", stem);
        return -1;
    }
    remove_if_exists(work_rxas);

    if (atomic_replace_file(work_rxbin, rxbin_dst) != 0) {
        remove_if_exists(work_rxbin);
        fprintf(stderr, "crexx-dev bootstrap error: failed installing %s\n", rxbin_dst);
        return -1;
    }
    snprintf(sub, sizeof(sub), "%s.stamp.tmp", stem);
    return write_text_atomic(work_dir, sub, stamp_dst, expected_stamp);
}

int main(int argc, char **argv) {
    char self_path[MAX_P], self_dir[MAX_P], self_parent[MAX_P], cwd_dir[MAX_P];
    char repo_root[MAX_P];
    char cache_dir[MAX_P], cache_current[MAX_P];
    char temp_base[MAX_P], rt_dir[MAX_P], work_dir[MAX_P], boot_build[MAX_P];
    const char *cli_root = NULL;
    const char *cli_cache = NULL;
    const char *cli_boot = NULL;
    const char *cli_pkgs = NULL;
    const char *cli_build = NULL;
    const char *script_arg = NULL;
    int script_mode = 0;
    int arg_start = 1;
    int plan_flag = 0, help_flag = 0;
    int i;
    stage0_kit_t kit;
    int have_kit = 0;
    int entry_idx = 8; /* default: scripts/crexx_dev.crexx */
    char external_src[MAX_P];
    char external_stem[128];
    int need[NUM_KNOWN_MODS];
    char kit_stamp[4096];

    if (argc == 2 && strcmp(argv[1], "--now-ms") == 0) {
        printf("%llu\n", wall_now_ms());
        return 0;
    }
    if (argc == 3 && strcmp(argv[1], "--elapsed-s") == 0) {
        unsigned long long t0 = strtoull(argv[2], NULL, 10);
        unsigned long long now = wall_now_ms();
        double diff = (now >= t0) ? ((double)(now - t0) / 1000.0) : 0.0;
        printf("%.3f\n", diff);
        return 0;
    }

    if (argc >= 3 && strcmp(argv[1], "--run-rexx") == 0) {
        script_mode = 1;
        script_arg = argv[2];
        arg_start = 3;
    } else if (argc >= 2 && ends_with_crexx(argv[1])) {
        script_mode = 1;
        script_arg = argv[1];
        arg_start = 2;
    }

    if (!script_mode) {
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
    } else if (script_arg && script_arg[0]) {
        char s_dir[MAX_P];
        parent_dir_of(script_arg, s_dir, sizeof(s_dir));
        if (find_repo_upward(s_dir, repo_root, sizeof(repo_root)) != 0) {
            repo_root[0] = '\0';
        }
    }
    if (!repo_root[0]) {
        if (find_repo_upward(cwd_dir, repo_root, sizeof(repo_root)) != 0) {
            if (self_dir[0] && find_repo_upward(self_dir, repo_root, sizeof(repo_root)) != 0) {
                repo_root[0] = '\0';
            }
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

    external_src[0] = '\0';
    external_stem[0] = '\0';
    memset(need, 0, sizeof(need));
    if (!script_mode) {
        char entry_src[MAX_P];
        entry_idx = 8; /* crexx_dev */
        need[entry_idx] = 1;
        join2(entry_src, sizeof(entry_src), repo_root, ALL_REXX_MODULES[entry_idx].rel_src);
        scan_rexx_imports_recursive(repo_root, entry_src, need);
    } else {
        char stem_buf[128];
        char cand_src[MAX_P];
        int k_idx;
        extract_stem_from_path(script_arg, stem_buf, sizeof(stem_buf));
        k_idx = find_known_mod_by_stem(stem_buf);
        if (is_file_nonempty(script_arg)) {
            snprintf(cand_src, sizeof(cand_src), "%s", script_arg);
        } else {
            join2(cand_src, sizeof(cand_src), repo_root, script_arg);
        }
        to_native_seps(cand_src);
        if (!is_file_nonempty(cand_src)) {
            fprintf(stderr, "crexx-dev bootstrap error: missing Rexx script %s\n", script_arg);
            return 2;
        }
        if (k_idx >= 0) {
            char known_abs[MAX_P];
            join2(known_abs, sizeof(known_abs), repo_root, ALL_REXX_MODULES[k_idx].rel_src);
            if (strcmp(cand_src, known_abs) == 0 ||
                strcmp(script_arg, ALL_REXX_MODULES[k_idx].rel_src) == 0) {
                entry_idx = k_idx;
                need[entry_idx] = 1;
                scan_rexx_imports_recursive(repo_root, known_abs, need);
            } else {
                entry_idx = -1;
                snprintf(external_src, sizeof(external_src), "%s", cand_src);
                snprintf(external_stem, sizeof(external_stem), "ext_%s_%08lx", stem_buf, fnv1a_str(cand_src));
                scan_rexx_imports_recursive(repo_root, external_src, need);
            }
        } else {
            entry_idx = -1;
            snprintf(external_src, sizeof(external_src), "%s", cand_src);
            snprintf(external_stem, sizeof(external_stem), "%s", stem_buf);
            scan_rexx_imports_recursive(repo_root, external_src, need);
        }
    }

    if (cli_cache && cli_cache[0]) {
        snprintf(cache_dir, sizeof(cache_dir), "%s", cli_cache);
    } else {
        join2(cache_dir, sizeof(cache_dir), repo_root, "cmake-build-host-cache");
    }
    join2(cache_current, sizeof(cache_current), cache_dir, "current");

    resolve_temp_base(temp_base, sizeof(temp_base));

    /* Resolve Stage-0 Rexx tools in priority order */
    if (!have_kit && cli_boot) have_kit = try_kit_from_import_or_packages(cli_boot, &kit);
    if (!have_kit && getenv("CREXX_BOOTSTRAP_DIR")) have_kit = try_kit_from_import_or_packages(getenv("CREXX_BOOTSTRAP_DIR"), &kit);
    if (!have_kit && getenv("BOOTSTRAP")) have_kit = try_kit_from_import_or_packages(getenv("BOOTSTRAP"), &kit);
    if (!have_kit && cli_pkgs) have_kit = try_kit_from_import_or_packages(cli_pkgs, &kit);
    if (!have_kit && getenv("QA_PACKAGES")) have_kit = try_kit_from_import_or_packages(getenv("QA_PACKAGES"), &kit);
    if (!have_kit && getenv("QA_IMPORT")) have_kit = try_kit_from_import_or_packages(getenv("QA_IMPORT"), &kit);
    if (!have_kit && entry_idx == 9 && argc >= arg_start + 2) {
        /* qa_forge: argv[arg_start] is build_dir, argv[arg_start + 1] is CREXX_QA_IMPORT */
        have_kit = try_kit_from_import_or_packages(argv[arg_start + 1], &kit);
        if (!have_kit) have_kit = try_kit_from_prefix(argv[arg_start], &kit);
    }
    if (!have_kit && cli_build) have_kit = try_kit_from_build_arg(cli_build, &kit);
    if (!have_kit && script_mode) {
        for (i = arg_start; i < argc && !have_kit; ++i) {
            const char *a = argv[i];
            if (strcmp(a, "--build") == 0 && i + 1 < argc) {
                have_kit = try_kit_from_build_arg(argv[++i], &kit);
            } else if (strncmp(a, "--build=", 8u) == 0) {
                have_kit = try_kit_from_build_arg(a + 8, &kit);
            } else if (a[0] && a[0] != '-') {
                have_kit = try_kit_from_build_arg(a, &kit);
            }
        }
    }
    if (!have_kit && getenv("CREXX_STAGE0_BUILD_DIR")) have_kit = try_kit_from_prefix(getenv("CREXX_STAGE0_BUILD_DIR"), &kit);
    if (!have_kit) have_kit = try_kit_from_prefix(cache_current, &kit);
    if (!have_kit && self_parent[0]) have_kit = try_kit_from_prefix(self_parent, &kit);

    if (!have_kit) {
        const char *env_boot_bld = getenv("CREXX_DEV_BOOT_BUILD");
        if (env_boot_bld && env_boot_bld[0]) {
            snprintf(boot_build, sizeof(boot_build), "%s", env_boot_bld);
        } else if (script_mode || plan_flag || (getenv("RUNNER_TEMP") && getenv("RUNNER_TEMP")[0])) {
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
    {
        char wsub[96];
        snprintf(wsub, sizeof(wsub), "work-%lu", current_pid_num());
        join2(work_dir, sizeof(work_dir), rt_dir, wsub);
    }

    if (compute_kit_stamp(&kit, kit_stamp, sizeof(kit_stamp)) != 0) {
        fprintf(stderr, "crexx-dev bootstrap error: unable to stat Stage-0 kit files\n");
        return 2;
    }
    if (ensure_kit_contracts(&kit, rt_dir, work_dir, kit_stamp) != 0) {
        rmdir_if_empty(work_dir);
        return 2;
    }

    for (i = 0; i < NUM_KNOWN_MODS; ++i) {
        char src[MAX_P];
        static char mod_stamp[32768];
        size_t pos = 0u;
        int j, n;
        unsigned long long sz = 0ull, mt = 0ull;
        if (!need[i]) continue;
        n = snprintf(mod_stamp, sizeof(mod_stamp), "%s", kit_stamp);
        if (n < 0 || (size_t)n >= sizeof(mod_stamp)) { rmdir_if_empty(work_dir); return 2; }
        pos = (size_t)n;
        for (j = 0; j <= i; ++j) {
            char dsrc[MAX_P];
            if (!need[j]) continue;
            join2(dsrc, sizeof(dsrc), repo_root, ALL_REXX_MODULES[j].rel_src);
            if (file_sig(dsrc, &sz, &mt) != 0) {
                fprintf(stderr, "crexx-dev bootstrap error: missing source %s\n", dsrc);
                rmdir_if_empty(work_dir);
                return 2;
            }
            n = snprintf(mod_stamp + pos, sizeof(mod_stamp) - pos, "M%d:%s:%llu:%llu\n", j, dsrc, sz, mt);
            if (n < 0 || (size_t)n >= sizeof(mod_stamp) - pos) { rmdir_if_empty(work_dir); return 2; }
            pos += (size_t)n;
        }
        join2(src, sizeof(src), repo_root, ALL_REXX_MODULES[i].rel_src);
        if (compile_one_rexx_module(&kit, rt_dir, work_dir, src, ALL_REXX_MODULES[i].stem, mod_stamp) != 0) {
            rmdir_if_empty(work_dir);
            return 2;
        }
    }

    if (entry_idx < 0) {
        static char mod_stamp[32768];
        size_t pos = 0u;
        int j, n;
        unsigned long long sz = 0ull, mt = 0ull;
        n = snprintf(mod_stamp, sizeof(mod_stamp), "%s", kit_stamp);
        if (n < 0 || (size_t)n >= sizeof(mod_stamp)) { rmdir_if_empty(work_dir); return 2; }
        pos = (size_t)n;
        for (j = 0; j < NUM_KNOWN_MODS; ++j) {
            char dsrc[MAX_P];
            if (!need[j]) continue;
            join2(dsrc, sizeof(dsrc), repo_root, ALL_REXX_MODULES[j].rel_src);
            if (file_sig(dsrc, &sz, &mt) != 0) { rmdir_if_empty(work_dir); return 2; }
            n = snprintf(mod_stamp + pos, sizeof(mod_stamp) - pos, "M%d:%s:%llu:%llu\n", j, dsrc, sz, mt);
            if (n < 0 || (size_t)n >= sizeof(mod_stamp) - pos) { rmdir_if_empty(work_dir); return 2; }
            pos += (size_t)n;
        }
        if (file_sig(external_src, &sz, &mt) != 0) { rmdir_if_empty(work_dir); return 2; }
        n = snprintf(mod_stamp + pos, sizeof(mod_stamp) - pos, "EXT:%s:%llu:%llu\n", external_src, sz, mt);
        if (n < 0 || (size_t)n >= sizeof(mod_stamp) - pos) { rmdir_if_empty(work_dir); return 2; }
        if (compile_one_rexx_module(&kit, rt_dir, work_dir, external_src, external_stem, mod_stamp) != 0) {
            rmdir_if_empty(work_dir);
            return 2;
        }
    }
    rmdir_if_empty(work_dir);

    /* Hand off directly to rxbvm running the target pure-Rexx module */
    {
        static char mod_paths[NUM_KNOWN_MODS + 2][MAX_P];
        char m_lib[MAX_P];
        int mod_count = 0;
        int pass_args = (argc > arg_start) ? (argc - arg_start) : 0;
        int fixed_count, total_args, idx_out = 0;
        char **child_argv;

        if (entry_idx >= 0) {
            char sub[160];
            snprintf(sub, sizeof(sub), "%s.rxbin", ALL_REXX_MODULES[entry_idx].stem);
            join2(mod_paths[mod_count++], MAX_P, rt_dir, sub);
        } else {
            char sub[160];
            snprintf(sub, sizeof(sub), "%s.rxbin", external_stem);
            join2(mod_paths[mod_count++], MAX_P, rt_dir, sub);
        }
        for (i = NUM_KNOWN_MODS - 1; i >= 0; --i) {
            char sub[160];
            if (!need[i] || i == entry_idx) continue;
            snprintf(sub, sizeof(sub), "%s.rxbin", ALL_REXX_MODULES[i].stem);
            join2(mod_paths[mod_count++], MAX_P, rt_dir, sub);
        }
        join2(m_lib, sizeof(m_lib), rt_dir, "library.rxbin");

        fixed_count = 2 + mod_count + 4; /* rxbvm --no-autoload <mods...> library fs hash -a */
        total_args = fixed_count + pass_args;
        child_argv = (char **)calloc((size_t)total_args + 1u, sizeof(char *));
        if (!child_argv) return 2;

        child_argv[idx_out++] = kit.rxbvm;
        child_argv[idx_out++] = "--no-autoload";
        for (i = 0; i < mod_count; ++i) {
            child_argv[idx_out++] = mod_paths[i];
        }
        child_argv[idx_out++] = m_lib;
        child_argv[idx_out++] = kit.rxfs_plugin;
        child_argv[idx_out++] = kit.rxhash_plugin;
        child_argv[idx_out++] = "-a";
        for (i = 0; i < pass_args; ++i) {
            child_argv[idx_out++] = argv[arg_start + i];
        }
        child_argv[idx_out] = NULL;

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

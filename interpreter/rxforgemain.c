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

/* rxforge — Standalone Zero-LLVM Native & WebAssembly AOT Compiler for cREXX. */

#include "crexx_build_identity.h"
#include <ctype.h>
#include <errno.h>
#include <inttypes.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifdef _WIN32
#include <process.h>
#include <windows.h>
#else
#include <sys/stat.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <unistd.h>
#endif

#include "platform.h"
#include "rxbin.h"
#include "../binutils/rxcore_bindings.h"
#include "rxvmintp.h"
#include "rxvmplugin_framework.h"
#include "rxvm.h"
#include "jit/rxvm_jit_auto.h"
#include "jit/rxvm_forge_nano_c90.h"

#ifndef CREXX_AOT_CC_DEFAULT
#define CREXX_AOT_CC_DEFAULT "cc"
#endif

#ifndef CREXX_FORGE_DECIMAL_ARCHIVE_BASENAME
#define CREXX_FORGE_DECIMAL_ARCHIVE_BASENAME "rxvm_mc_decimal_manual"
#endif

typedef struct str_list {
    char **items;
    size_t count;
    size_t cap;
} str_list;

/* Tool arguments and search paths can contain environment values. Keep
 * allocation diagnostics useful without copying those values to stderr. */
static char *xstrdup(const char *s) {
    size_t n;
    char *p;
    if (!s) return NULL;
    n = strlen(s) + 1u;
    p = (char *)malloc(n);
    if (!p) RX_PANIC_OOM("rxforge strdup", n, NULL);
    memcpy(p, s, n);
    return p;
}

static void str_list_push(str_list *l, const char *s) {
    if (!s) return;
    if (l->count == l->cap) {
        size_t nc = l->cap ? l->cap * 2u : 16u;
        char **ni = (char **)realloc(l->items, nc * sizeof(*ni));
        if (!ni) RX_PANIC_OOM("rxforge argv list", nc * sizeof(*ni), NULL);
        l->items = ni;
        l->cap = nc;
    }
    l->items[l->count++] = xstrdup(s);
}

static int str_list_contains(const str_list *l, const char *s) {
    size_t i;
    if (!l || !s) return 0;
    for (i = 0u; i < l->count; ++i) {
        if (strcmp(l->items[i], s) == 0) return 1;
    }
    return 0;
}

static void str_list_push_unique(str_list *l, const char *s) {
    if (!str_list_contains(l, s)) str_list_push(l, s);
}

static void str_list_free(str_list *l) {
    size_t i;
    if (!l) return;
    for (i = 0u; i < l->count; ++i) free(l->items[i]);
    free(l->items);
    l->items = NULL;
    l->count = 0u;
    l->cap = 0u;
}

static int ends_with_ci(const char *str, const char *suffix) {
    size_t sl, sufl, k;
    if (!str || !suffix) return 0;
    sl = strlen(str);
    sufl = strlen(suffix);
    if (sl < sufl) return 0;
    for (k = 0u; k < sufl; ++k) {
        if (tolower((unsigned char)str[sl - sufl + k]) !=
            tolower((unsigned char)suffix[k])) {
            return 0;
        }
    }
    return 1;
}

static int path_is_file(const char *path) {
    FILE *f;
    if (!path || !*path) return 0;
    f = fopen(path, "rb");
    if (!f) return 0;
    fclose(f);
    return 1;
}

static char *join_path2(const char *dir, const char *leaf) {
    size_t dl, ll;
    int need_sep;
    char sep;
    char *out;
    if (!dir || !*dir) return xstrdup(leaf ? leaf : "");
    dl = strlen(dir);
    ll = leaf ? strlen(leaf) : 0u;
#ifdef _WIN32
    sep = '\\';
#else
    sep = '/';
#endif
    need_sep = (dl > 0u && dir[dl - 1u] != '/' && dir[dl - 1u] != '\\');
    out = (char *)malloc(dl + (size_t)(need_sep ? 1 : 0) + ll + 1u);
    if (!out) RX_PANIC_OOM("rxforge join_path2", dl + ll + 2u, NULL);
    memcpy(out, dir, dl);
    if (need_sep) out[dl++] = sep;
    if (ll) memcpy(out + dl, leaf, ll);
    out[dl + ll] = '\0';
    return out;
}

static unsigned char *read_entire_file(const char *path, size_t *out_size) {
    FILE *f;
    char *buf;
    size_t sz = 0u;
    if (out_size) *out_size = 0u;
    f = fopen(path, "rb");
    if (!f) return NULL;
    buf = file2buf(f, &sz);
    fclose(f);
    if (!buf) return NULL;
    if (out_size) *out_size = sz;
    return (unsigned char *)buf;
}

static char *resolve_rxbin_input_path(const char *raw, const char *location) {
    char *cand;
    if (!raw || !*raw) return NULL;
    if (path_is_file(raw)) return xstrdup(raw);
    if (!has_any_extension(raw)) {
        size_t n = strlen(raw);
        cand = (char *)malloc(n + 7u);
        if (!cand) RX_PANIC_OOM("rxforge rxbin path", n + 7u, raw);
        memcpy(cand, raw, n);
        memcpy(cand + n, ".rxbin", 7u);
        if (path_is_file(cand)) return cand;
        free(cand);
    }
    if (location && *location) {
        char *loc_copy = xstrdup(location);
        char *tok = strtok(loc_copy, ";");
        while (tok) {
            if (*tok) {
                char *p1 = join_path2(tok, raw);
                if (path_is_file(p1)) {
                    free(loc_copy);
                    return p1;
                }
                free(p1);
                if (!has_any_extension(raw)) {
                    size_t n = strlen(raw);
                    char *with_ext = (char *)malloc(n + 7u);
                    if (with_ext) {
                        char *p2;
                        memcpy(with_ext, raw, n);
                        memcpy(with_ext + n, ".rxbin", 7u);
                        p2 = join_path2(tok, with_ext);
                        free(with_ext);
                        if (path_is_file(p2)) {
                            free(loc_copy);
                            return p2;
                        }
                        free(p2);
                    }
                }
            }
            tok = strtok(NULL, ";");
        }
        free(loc_copy);
    }
    return NULL;
}

static char *extract_stem(const char *path) {
    const char *base = filename(path);
    const char *dot = strrchr(base, '.');
    size_t len = dot ? (size_t)(dot - base) : strlen(base);
    char *out = (char *)malloc(len + 1u);
    if (!out) RX_PANIC_OOM("rxforge stem", len + 1u, path);
    if (len) memcpy(out, base, len);
    out[len] = '\0';
    return out;
}

static char *sanitize_ident(const char *s) {
    size_t n = s ? strlen(s) : 0u;
    size_t i;
    char *out = (char *)malloc(n + 2u);
    if (!out) RX_PANIC_OOM("rxforge sanitize_ident", n + 2u, s);
    if (n == 0u) {
        strcpy(out, "pkg");
        return out;
    }
    for (i = 0u; i < n; ++i) {
        unsigned char c = (unsigned char)s[i];
        out[i] = (isalnum(c) || c == '_') ? (char)c : '_';
    }
    out[n] = '\0';
    if (isdigit((unsigned char)out[0])) {
        memmove(out + 1u, out, n + 1u);
        out[0] = '_';
    }
    return out;
}

static char *read_first_config_line(const char *sdk_bin, const char *file_name) {
    char *path = join_path2(sdk_bin, file_name);
    FILE *f = fopen(path, "r");
    char line[2048];
    free(path);
    if (!f) return NULL;
    if (!fgets(line, (int)sizeof(line), f)) {
        fclose(f);
        return NULL;
    }
    fclose(f);
    {
        size_t len = strlen(line);
        while (len > 0u && (line[len - 1u] == '\n' || line[len - 1u] == '\r' ||
                            line[len - 1u] == ' ' || line[len - 1u] == '\t')) {
            line[--len] = '\0';
        }
    }
    return line[0] ? xstrdup(line) : NULL;
}

static void append_config_args(str_list *dst, const char *sdk_bin,
                               const char *argv_file, const char *fallback_file) {
    char *argv_path = join_path2(sdk_bin, argv_file);
    FILE *f = fopen(argv_path, "r");
    free(argv_path);
    if (f) {
        char line[2048];
        while (fgets(line, (int)sizeof(line), f)) {
            size_t len = strlen(line);
            while (len > 0u && (line[len - 1u] == '\n' || line[len - 1u] == '\r')) {
                line[--len] = '\0';
            }
            if (len > 0u) str_list_push(dst, line);
        }
        fclose(f);
        return;
    }
    {
        char *fb = read_first_config_line(sdk_bin, fallback_file);
        if (fb) {
            char *tok = strtok(fb, " \t");
            while (tok) {
                if (*tok) str_list_push(dst, tok);
                tok = strtok(NULL, " \t");
            }
            free(fb);
        }
    }
}

#ifdef _WIN32
static char *win32_quote_arg(const char *arg) {
    size_t i, len, backslashes, cap, out_pos;
    int needs_quotes = 0;
    char *out;
    if (!arg) return xstrdup("\"\"");
    len = strlen(arg);
    if (len == 0u) return xstrdup("\"\"");
    for (i = 0u; i < len; ++i) {
        if (arg[i] == ' ' || arg[i] == '\t' || arg[i] == '"') {
            needs_quotes = 1;
            break;
        }
    }
    if (!needs_quotes) return xstrdup(arg);
    cap = len * 2u + 4u;
    out = (char *)malloc(cap);
    if (!out) RX_PANIC_OOM("rxforge win32_quote_arg", cap, NULL);
    out_pos = 0u;
    out[out_pos++] = '"';
    backslashes = 0u;
    for (i = 0u; i < len; ++i) {
        if (arg[i] == '\\') {
            backslashes++;
        } else if (arg[i] == '"') {
            while (backslashes > 0u) {
                out[out_pos++] = '\\';
                out[out_pos++] = '\\';
                backslashes--;
            }
            out[out_pos++] = '\\';
            out[out_pos++] = '"';
        } else {
            while (backslashes > 0u) {
                out[out_pos++] = '\\';
                backslashes--;
            }
            out[out_pos++] = arg[i];
        }
    }
    while (backslashes > 0u) {
        out[out_pos++] = '\\';
        out[out_pos++] = '\\';
        backslashes--;
    }
    out[out_pos++] = '"';
    out[out_pos] = '\0';
    return out;
}
#endif

static int run_subprocess(const str_list *argv_list, int verbose) {
    if (!argv_list || argv_list->count == 0u) return 2;
    if (verbose) {
        size_t i;
        fprintf(stderr, "[rxforge] exec:");
        for (i = 0u; i < argv_list->count; ++i) {
            fprintf(stderr, " %s", argv_list->items[i]);
        }
        fprintf(stderr, "\n");
    }
#ifdef _WIN32
    {
        char **av = (char **)calloc(argv_list->count + 1u, sizeof(char *));
        intptr_t rc;
        size_t i;
        if (!av) return 2;
        for (i = 0u; i < argv_list->count; ++i) {
            av[i] = win32_quote_arg(argv_list->items[i]);
        }
        rc = _spawnvp(_P_WAIT, argv_list->items[0], (const char *const *)av);
        for (i = 0u; i < argv_list->count; ++i) free(av[i]);
        free(av);
        if (rc == -1) {
            fprintf(stderr, "ERROR: failed to execute %s: %s\n",
                    argv_list->items[0], strerror(errno));
            return 2;
        }
        return (int)rc;
    }
#else
    {
        char **av = (char **)calloc(argv_list->count + 1u, sizeof(char *));
        pid_t pid;
        int status = 0;
        if (!av) return 2;
        memcpy(av, argv_list->items, argv_list->count * sizeof(char *));
        pid = fork();
        if (pid < 0) {
            free(av);
            fprintf(stderr, "ERROR: fork failed: %s\n", strerror(errno));
            return 2;
        }
        if (pid == 0) {
            execvp(av[0], av);
            fprintf(stderr, "ERROR: failed to execute '%s': %s\n", av[0], strerror(errno));
            _exit(127);
        }
        free(av);
        while (waitpid(pid, &status, 0) < 0) {
            if (errno != EINTR) return 2;
        }
        if (WIFEXITED(status)) return WEXITSTATUS(status);
        return 2;
    }
#endif
}

/* Emscripten links with wasm-ld on every host. A native SDK directory may
 * also be on --provider-path for host signature validation. Check each ar
 * member so a host archive cannot enter the cross link through that path. */
static int wasm_provider_archive(const char *path) {
    FILE *file = fopen(path, "rb");
    char header[60];
    long end, pos = 8;
    int found = 0;
    if (!file) return 0;
    if (fseek(file, 0, SEEK_END) || (end = ftell(file)) < pos ||
        fseek(file, 0, SEEK_SET) || fread(header, 1, 8, file) != 8 ||
        memcmp(header, "!<arch>\n", 8)) goto invalid;

    while (pos < end) {
        long bytes = 0;
        size_t i;
        if (end - pos < 60 || fseek(file, pos, SEEK_SET) ||
            fread(header, 1, sizeof(header), file) != sizeof(header) ||
            memcmp(header + 58, "`\n", 2)) goto invalid;
        pos += 60;
        for (i = 48; i < 58 && header[i] >= '0' && header[i] <= '9'; ++i) {
            int digit = header[i] - '0';
            if (bytes > (LONG_MAX - digit) / 10) goto invalid;
            bytes = bytes * 10 + digit;
        }
        if (i == 48 || bytes > end - pos) goto invalid;
        for (; i < 58; ++i) if (header[i] != ' ') goto invalid;
        pos += bytes;
        if (bytes & 1) {
            if (pos == end) goto invalid;
            ++pos;
        }
        /* The GNU symbol and long-name tables contain no object payload. */
        if (!memcmp(header, "/ ", 2) || !memcmp(header, "// ", 3) ||
            !memcmp(header, "/SYM64/ ", 8)) continue;
        if (bytes < 4 || fread(header, 1, 4, file) != 4 ||
            (memcmp(header, "\0asm", 4) && memcmp(header, "BC\xc0\xde", 4))) goto invalid;
        found = 1;
    }
    fclose(file);
    return found;
invalid:
    fclose(file);
    return 0;
}

static void add_wasm_provider_dirs(str_list *dirs, const char *paths) {
    char *copy, *dir;
    if (!paths || !*paths) return;
    copy = xstrdup(paths);
    for (dir = strtok(copy, ";"); dir; dir = strtok(NULL, ";")) {
        char *subdir = join_path2(dir, "wasm32");
        str_list_push_unique(dirs, subdir);
        str_list_push_unique(dirs, dir);
        free(subdir);
    }
    free(copy);
}

static void wasm_provider_dirs(str_list *dirs, const char *cli_prov,
                               const char *runtime, const char *sdk_bin) {
    char *base = file_dir(runtime);
    char *local = join_path2(base ? base : ".", "providers/wasm32");
    add_wasm_provider_dirs(dirs, cli_prov);
    add_wasm_provider_dirs(dirs, getenv("CREXX_WASM_PROVIDER_PATH"));
    str_list_push_unique(dirs, local);
    if (sdk_bin && *sdk_bin) {
        char *sdk = join_path2(sdk_bin, "providers/wasm32");
        str_list_push_unique(dirs, sdk);
        free(sdk);
    }
    free(local);
    free(base);
}

static char *find_wasm_provider(const str_list *dirs, const char *id) {
    static const char *const suffixes[] = {".a", "_static.a"};
    size_t i, j;
    if (!rx_provider_id_valid(id)) return NULL;
    for (i = 0; i < dirs->count; ++i) {
        for (j = 0; j < sizeof(suffixes) / sizeof(*suffixes); ++j) {
            char path[MAXFILEPATH * 2];
            int n = snprintf(path, sizeof(path), "%s/%s%s", dirs->items[i], id, suffixes[j]);
            if (n > 0 && (size_t)n < sizeof(path) && wasm_provider_archive(path))
                return xstrdup(path);
        }
    }
    return NULL;
}

static void append_force_load_archive(str_list *link_args, const char *archive_path,
                                      int is_msvc, int is_wasm) {
    if (is_msvc && !is_wasm) {
        size_t n = strlen("/WHOLEARCHIVE:") + strlen(archive_path) + 1u;
        char *arg = (char *)malloc(n);
        if (!arg) RX_PANIC_OOM("rxforge wholearchive", n, NULL);
        snprintf(arg, n, "/WHOLEARCHIVE:%s", archive_path);
        str_list_push(link_args, arg);
        free(arg);
    }
#ifdef __APPLE__
    else if (!is_wasm) {
        size_t n = strlen("-Wl,-force_load,") + strlen(archive_path) + 1u;
        char *arg = (char *)malloc(n);
        if (!arg) RX_PANIC_OOM("rxforge force_load", n, NULL);
        snprintf(arg, n, "-Wl,-force_load,%s", archive_path);
        str_list_push(link_args, arg);
        free(arg);
    }
#endif
    else {
        str_list_push(link_args, "-Wl,--whole-archive");
        str_list_push(link_args, archive_path);
        str_list_push(link_args, "-Wl,--no-whole-archive");
    }
}

static char *find_static_provider_archive(const char *sdk_bin, const char *provider_search,
                                          const char *provider_id, int is_msvc) {
    const char *ext = is_msvc ? ".lib" : ".a";
    char cand[MAXFILEPATH * 2];

    if (path_is_file(provider_id)) return xstrdup(provider_id);

    if (provider_search && *provider_search) {
        char *copy = xstrdup(provider_search);
        char *tok = strtok(copy, ";");
        while (tok) {
            if (*tok) {
                snprintf(cand, sizeof(cand), "%s/%s%s", tok, provider_id, ext);
                if (path_is_file(cand)) { free(copy); return xstrdup(cand); }
                snprintf(cand, sizeof(cand), "%s/%s_static%s", tok, provider_id, ext);
                if (path_is_file(cand)) { free(copy); return xstrdup(cand); }
            }
            tok = strtok(NULL, ";");
        }
        free(copy);
    }
    if (sdk_bin && *sdk_bin) {
        snprintf(cand, sizeof(cand), "%s/providers/%s%s", sdk_bin, provider_id, ext);
        if (path_is_file(cand)) return xstrdup(cand);
        snprintf(cand, sizeof(cand), "%s/providers/%s_static%s", sdk_bin, provider_id, ext);
        if (path_is_file(cand)) return xstrdup(cand);
        snprintf(cand, sizeof(cand), "%s/%s_static%s", sdk_bin, provider_id, ext);
        if (path_is_file(cand)) return xstrdup(cand);
        snprintf(cand, sizeof(cand), "%s/%s%s", sdk_bin, provider_id, ext);
        if (path_is_file(cand)) return xstrdup(cand);
    }
    return NULL;
}

typedef struct forge_providers {
    str_list required;
    str_list optional;
} forge_providers;

/* Mandatory bindings are supplied by the VM archive on both targets. */
static int remember_provider(const rx_provider_binding *binding, void *data) {
    forge_providers *providers = (forge_providers *)data;
    if (binding->classification == RX_CORE_BINDING_EXTERNAL) {
        str_list_push_unique((binding->flags & RXBIN_PROVIDER_REQUIRED)
                ? &providers->required : &providers->optional, binding->provider_id);
    }
    return 1;
}

static const char *skip_json_ws(const char *p) {
    while (p && (*p == ' ' || *p == '\t' || *p == '\r' || *p == '\n')) ++p;
    return p;
}

static const char *parse_json_string_alloc(const char *p, char **out_str) {
    const char *start;
    size_t cap, len = 0u;
    char *buf;
    if (out_str) *out_str = NULL;
    p = skip_json_ws(p);
    if (!p || *p != '"') return NULL;
    start = ++p;
    while (*p && *p != '"') {
        if (*p == '\\' && p[1]) p += 2;
        else ++p;
    }
    if (*p != '"') return NULL;
    cap = (size_t)(p - start) + 1u;
    buf = (char *)malloc(cap);
    if (!buf) RX_PANIC_OOM("rxforge json string", cap, start);
    p = start;
    while (*p && *p != '"') {
        if (*p == '\\' && p[1]) {
            ++p;
            switch (*p) {
                case 'n': buf[len++] = '\n'; break;
                case 'r': buf[len++] = '\r'; break;
                case 't': buf[len++] = '\t'; break;
                default:  buf[len++] = *p;   break;
            }
            ++p;
        } else {
            buf[len++] = *p++;
        }
    }
    buf[len] = '\0';
    if (out_str) *out_str = buf;
    else free(buf);
    return p + 1;
}

static const char *find_json_top_array(const char *json, const char *field_name) {
    const char *p = skip_json_ws(json);
    int depth = 0;
    if (!p || *p != '{') return NULL;
    while (*p) {
        if (*p == '"') {
            char *key = NULL;
            const char *after = parse_json_string_alloc(p, depth == 1 ? &key : NULL);
            if (!after) { free(key); return NULL; }
            p = skip_json_ws(after);
            if (depth == 1 && *p == ':') {
                const char *val = skip_json_ws(p + 1);
                if (key && strcmp(key, field_name) == 0) {
                    free(key);
                    return (*val == '[') ? (val + 1) : NULL;
                }
                free(key);
                p = val;
                continue;
            }
            free(key);
            continue;
        }
        if (*p == '{' || *p == '[') ++depth;
        else if (*p == '}' || *p == ']') --depth;
        ++p;
    }
    return NULL;
}

static void append_framework_flag(str_list *args, const char *prefix, const char *name) {
    size_t n = strlen(prefix) + strlen(name) + 1u;
    char *flag = (char *)malloc(n);
    if (!flag) {
        RX_PANIC_OOM("rxforge framework flag", n, name);
        return;
    }
    snprintf(flag, n, "%s%s", prefix, name);
    str_list_push_unique(args, flag);
    free(flag);
}

static void append_native_provider_manifest_deps(const char *archive_path,
                                                 const char *provider_id,
                                                 int is_msvc,
                                                 str_list *out_force_args) {
    char *dir = file_dir(archive_path);
    char manifest_path[MAXFILEPATH * 2];
    FILE *fp;
    long fsize;
    char *json;
    const char *arr;
    int has_runtime_or_link_files = 0;

    if (!dir || !provider_id) { free(dir); return; }
    snprintf(manifest_path, sizeof(manifest_path), "%s/%s.native.json", dir, provider_id);
    fp = fopen(manifest_path, "rb");
    if (!fp) { free(dir); return; }
    if (fseek(fp, 0, SEEK_END) != 0 || (fsize = ftell(fp)) <= 0 || fsize > 4L * 1024L * 1024L ||
        fseek(fp, 0, SEEK_SET) != 0) {
        fclose(fp);
        free(dir);
        return;
    }
    json = (char *)malloc((size_t)fsize + 1u);
    if (!json) RX_PANIC_OOM("rxforge native.json", (size_t)fsize + 1u, NULL);
    if (fread(json, 1u, (size_t)fsize, fp) != (size_t)fsize) {
        free(json);
        fclose(fp);
        free(dir);
        return;
    }
    json[fsize] = '\0';
    fclose(fp);

    arr = find_json_top_array(json, "link_libraries");
    if (arr) {
        const char *p = skip_json_ws(arr);
        while (p && *p && *p != ']') {
            p = skip_json_ws(p);
            if (*p == '{') {
                ++p;
                while (*p && *p != '}') {
                    if (*p == '"') {
                        char *k = NULL;
                        p = parse_json_string_alloc(p, &k);
                        if (!p) { free(k); break; }
                        p = skip_json_ws(p);
                        if (*p == ':') {
                            p = skip_json_ws(p + 1);
                            if (k && strcmp(k, "path") == 0 && *p == '"') {
                                char *rel = NULL;
                                p = parse_json_string_alloc(p, &rel);
                                if (rel && *rel && !strchr(rel, '/') && !strchr(rel, '\\') &&
                                    strcmp(rel, ".") != 0 && strcmp(rel, "..") != 0) {
                                    char *full = join_path2(dir, rel);
                                    str_list_push_unique(out_force_args, full);
                                    free(full);
                                    has_runtime_or_link_files = 1;
                                }
                                free(rel);
                                free(k);
                                continue;
                            }
                        }
                        free(k);
                    } else {
                        ++p;
                    }
                }
                if (*p == '}') ++p;
            } else {
                ++p;
            }
            p = skip_json_ws(p);
            if (p && *p == ',') p = skip_json_ws(p + 1);
        }
    }

    arr = find_json_top_array(json, "runtime_files");
    if (arr) {
        const char *p = skip_json_ws(arr);
        if (p && *p && *p != ']') has_runtime_or_link_files = 1;
    }

    arr = find_json_top_array(json, "system_libs");
    if (arr) {
        const char *p = skip_json_ws(arr);
        while (p && *p && *p != ']') {
            char *entry = NULL;
            if (*p != '"') break;
            p = parse_json_string_alloc(p, &entry);
            if (entry && *entry) {
                if (!is_msvc && strncmp(entry, "-framework ", 11u) == 0 && entry[11] != '\0') {
                    append_framework_flag(out_force_args, "-Wl,-framework,", entry + 11u);
                } else if (!is_msvc && strncmp(entry, "-weak_framework ", 16u) == 0 && entry[16] != '\0') {
                    append_framework_flag(out_force_args, "-Wl,-weak_framework,", entry + 16u);
                } else {
                    str_list_push_unique(out_force_args, entry);
                }
            }
            free(entry);
            p = skip_json_ws(p);
            if (p && *p == ',') p = skip_json_ws(p + 1);
        }
    }

#ifndef _WIN32
    if (!is_msvc && has_runtime_or_link_files) {
# ifdef __APPLE__
        str_list_push_unique(out_force_args, "-Wl,-rpath,@loader_path");
# else
        str_list_push_unique(out_force_args, "-Wl,-rpath,$ORIGIN");
# endif
    }
#endif

    free(json);
    free(dir);
}

static int collect_static_providers(const rxvm_context *ctx,
                                    const char *sdk_bin,
                                    const char *provider_search,
                                    const str_list *wasm_dirs,
                                    const str_list *explicit_providers,
                                    int uses_classlib,
                                    int is_msvc,
                                    str_list *out_force_args) {
    forge_providers providers = {0};
    size_t i, pass;
    int rc = 2;
    for (i = 0; i < ctx->num_modules; ++i) {
        const module *m = ctx->modules[i];
        rx_provider_binding detail;
        enum rx_provider_status status;
        if (!m || m->native) continue;
        status = rx_provider_bindings_visit(m->segment.const_pool, m->segment.const_size,
                m->meta_head, 0, remember_provider, &providers, &detail);
        if (status == RX_PROVIDER_OK) continue;
        if (status == RX_PROVIDER_OOM) {
            RX_REPORT_OOM("rxforge provider metadata", RX_OOM_UNKNOWN_SIZE, m->name);
        } else {
            const char *reason = status == RX_PROVIDER_CONFLICT ? "conflicting core contract" :
                                 status == RX_PROVIDER_INVALID_ID ? "invalid provider ID" :
                                 status == RX_PROVIDER_MISSING_FUNCTION ? "missing callable" :
                                 "malformed metadata";
            fprintf(stderr, "ERROR: cannot validate RXPA provider '%s' for '%s': %s\n",
                    detail.provider_id ? detail.provider_id : "<invalid>",
                    detail.symbol ? detail.symbol : "<invalid>", reason);
        }
        goto done;
    }

    if (uses_classlib) {
        str_list_push_unique(&providers.optional, "rx_treemap");
        str_list_push_unique(&providers.optional, "rx_llist");
        str_list_push_unique(&providers.optional, "rx_keyaccess");
    }
    for (i = 0; i < explicit_providers->count; ++i)
        str_list_push_unique(&providers.required, explicit_providers->items[i]);

    for (pass = 0; pass < 2; ++pass) {
        const str_list *ids = pass ? &providers.optional : &providers.required;
        for (i = 0; i < ids->count; ++i) {
            const char *id = ids->items[i];
            char *arc;
            if (pass && str_list_contains(&providers.required, id)) continue;
            arc = wasm_dirs ? find_wasm_provider(wasm_dirs, id) :
                    find_static_provider_archive(sdk_bin, provider_search, id, is_msvc);
            if (!arc) {
                if (pass) continue;
                fprintf(stderr, "ERROR: missing required static RXPA provider archive for '%s'%s\n",
                        id, wasm_dirs ? " (expected a WebAssembly archive)" : "");
                goto done;
            }
            append_force_load_archive(out_force_args, arc, is_msvc, wasm_dirs != NULL);
            if (!wasm_dirs) {
                append_native_provider_manifest_deps(arc, id, is_msvc, out_force_args);
            }
            free(arc);
        }
    }
    rc = 0;
done:
    str_list_free(&providers.required);
    str_list_free(&providers.optional);
    return rc;
}

static uint32_t count_module_owned_procs(const module *m) {
    uint32_t owned = 0u;
    size_t pi;
    if (!m || m->native || !m->procedures) return 0u;
    for (pi = 0u; pi < m->procedure_count; ++pi) {
        const proc_runtime *pe = &m->procedures[pi];
        if (pe->frame_free_list == &pe->frame_free_list_head &&
            pe->binarySpace == &m->segment && pe->start != SIZE_MAX) {
            owned++;
        }
    }
    return owned;
}

static char *make_temp_obj_path(const char *base_path, size_t idx, uint32_t target_kind) {
#ifdef _WIN32
    const char *ext = (target_kind == RXVM_FORGE_TARGET_WASM32) ? ".wasm.o" : ".obj";
#else
    const char *ext = (target_kind == RXVM_FORGE_TARGET_WASM32) ? ".wasm.o" : ".o";
#endif
    unsigned long pid_num = 0ul;
#ifdef _WIN32
    pid_num = (unsigned long)GetCurrentProcessId();
#else
    pid_num = (unsigned long)getpid();
#endif
    size_t n = strlen(base_path) + 64u;
    char *buf = (char *)malloc(n);
    if (!buf) RX_PANIC_OOM("rxforge temp obj path", n, base_path);
    snprintf(buf, n, "%s.rxforge_%lu_%zu%s", base_path, pid_num, idx, ext);
    return buf;
}

static char *build_provider_search(const char *sdk_bin, const char *cli_prov) {
    const char *env_prov = getenv("CREXX_PROVIDER_PATH");
    char *sdk_prov = sdk_bin ? join_path2(sdk_bin, "providers") : NULL;
    size_t total = (cli_prov ? strlen(cli_prov) : 0u) +
                   (env_prov ? strlen(env_prov) : 0u) +
                   (sdk_prov ? strlen(sdk_prov) : 0u) + 8u;
    char *res = (char *)malloc(total);
    if (!res) RX_PANIC_OOM("rxforge provider search", total, NULL);
    res[0] = '\0';
    if (cli_prov && *cli_prov) {
        strcat(res, cli_prov);
    }
    if (env_prov && *env_prov) {
        if (res[0]) strcat(res, ";");
        strcat(res, env_prov);
    }
    if (sdk_prov && *sdk_prov) {
        if (res[0]) strcat(res, ";");
        strcat(res, sdk_prov);
    }
    free(sdk_prov);
    return res;
}

static char *build_location_search(const char *sdk_bin, const char *cli_loc,
                                   const char *first_input_path) {
    char *in_dir = first_input_path ? file_dir(first_input_path) : NULL;
    size_t total = (cli_loc ? strlen(cli_loc) : 0u) +
                   (in_dir ? strlen(in_dir) : 0u) +
                   (sdk_bin ? strlen(sdk_bin) : 0u) + 8u;
    char *res = (char *)malloc(total);
    if (!res) RX_PANIC_OOM("rxforge location search", total, NULL);
    res[0] = '\0';
    if (cli_loc && *cli_loc) strcat(res, cli_loc);
    if (in_dir && *in_dir) {
        if (res[0]) strcat(res, ";");
        strcat(res, in_dir);
    }
    if (sdk_bin && *sdk_bin) {
        if (res[0]) strcat(res, ";");
        strcat(res, sdk_bin);
    }
    free(in_dir);
    return res;
}

static void print_help(void) {
    printf("cREXX rxforge — Standalone Native, WebAssembly, ISO C90 & System/370 AOT Compiler\n"
        "Version : %s\n"
        "Usage   : rxforge [options] input.rxbin [input2.rxbin ...]\n"
        "Options :\n"
        "  -h, -?, --help        Prints this help message\n"
        "  -v, --version         Prints version\n"
        "  -c                    Prints Copyright & License Details\n"
        "  -o <output>           Output executable, .c, .o, .a, .module, or .js/.mjs/.wasm\n"
        "  -O0|-O1|-O2|-O3       Optimization level (default: -O2; -O1 for --emit-lib)\n"
        "  -s, --strip           Strip RXBIN fallback, deopt-free bytecode, unused graphs & symbols\n"
        "  -l <directories>      ';'-separated RXBIN module search locations\n"
        "  -p <provider>         Link additional static RXPA provider archive\n"
        "  --runtime=rxvm|rxlean|rxnano\n"
        "                        Select target VM runtime ABI (default: rxvm; shorthands: --lean, --nano)\n"
        "  --lean                Shorthand for --runtime=rxlean (link minimal librxlean_forge.a)\n"
        "  --nano                Shorthand for --runtime=rxnano (zero-.bss 16B/24B librxnano.a)\n"
        "  --target=native|wasm32|wasi|c90|cms370\n"
        "                        native (default), wasm32/wasi, portable ISO c90, or VM/370 CMS MODULE\n"
        "  --cms-vrec            Emit VMFPLC2 2-byte big-endian record framing on --target=cms370\n"
        "\n"
        "Build & Packaging Options :\n"
        "  --no-stdlib           Do not link/autoload standard library modules (compile closed-world)\n"
        "  --emit-obj            Emit single relocatable forge object (.o) without linking\n"
        "  --emit-lib            Emit static forge library archive (.a) from input .rxbin(s)\n"
        "  --package-symbol <s>  Override exported forge package symbol (with --emit-obj / .c)\n"
        "  --provider-path <d>   Trusted ';'-separated RXPA provider directories\n"
        "  --cc <driver>         Override C/Wasm compiler/linker driver (default: configured CC / emcc)\n"
        "  --wasm-runtime <lib>  Override path to wasm32 runtime archive for wasm32/wasi\n"
        "  --keep-obj            Retain intermediate forge .o/.c file after linking\n"
        "  --verbose             Print invoked compiler/linker command and compilation diagnostics\n", crexx_build_display);
}

static int emit_library_archive(const str_list *raw_inputs,
                                const char *output_archive,
                                uint32_t target_kind,
                                int opt_level,
                                const char *sdk_bin,
                                const char *cli_loc,
                                const char *provider_search) {
    str_list obj_paths = {0};
    uint32_t custom_base_cursor = 4096u;
    size_t idx;
    int rc = 0;
    int eff_opt = (opt_level >= 0) ? opt_level : 1;
    char *tmp_dir = NULL;
    {
        unsigned long pid_num = 0ul;
#ifdef _WIN32
        pid_num = (unsigned long)GetCurrentProcessId();
#else
        pid_num = (unsigned long)getpid();
#endif
        size_t dn = strlen(output_archive) + 64u;
        tmp_dir = (char *)malloc(dn);
        if (!tmp_dir) RX_PANIC_OOM("rxforge archive tmp_dir", dn, output_archive);
        snprintf(tmp_dir, dn, "%s.rxforge_%lu.d", output_archive, pid_num);
#ifdef _WIN32
        (void)CreateDirectoryA(tmp_dir, NULL);
#else
        (void)mkdir(tmp_dir, 0700);
#endif
    }

    for (idx = 0u; idx < raw_inputs->count; ++idx) {
        char *resolved = resolve_rxbin_input_path(raw_inputs->items[idx],
                                                  cli_loc ? cli_loc : sdk_bin);
        size_t rxbin_size = 0u;
        unsigned char *rxbin_bytes = NULL;
        char *stem = NULL;
        char *clean_stem = NULL;
        const char *canon_sym = NULL;
        uint32_t canon_base = 0u;
        char pkg_sym_buf[256];
        char sym_pfx_buf[256];
        char *obj_path = NULL;
        char *loc_search = NULL;
        rxvm_context context;
        size_t unit_mod_end;
        uint32_t *overrides = NULL;

        if (!resolved) {
            fprintf(stderr, "ERROR: rxforge cannot find input RXBIN '%s'\n",
                    raw_inputs->items[idx]);
            rc = 2;
            break;
        }
        rxbin_bytes = read_entire_file(resolved, &rxbin_size);
        if (!rxbin_bytes || rxbin_size == 0u) {
            fprintf(stderr, "ERROR: rxforge failed reading '%s'\n", resolved);
            free(resolved);
            free(rxbin_bytes);
            rc = 2;
            break;
        }

        stem = extract_stem(resolved);
        clean_stem = sanitize_ident(stem);
        canon_base = rxvm_forge_canonical_stdlib_base(stem);
        canon_sym = rxvm_forge_canonical_stdlib_symbol(stem);
        if (canon_sym) {
            snprintf(pkg_sym_buf, sizeof(pkg_sym_buf), "%s", canon_sym);
        } else {
            snprintf(pkg_sym_buf, sizeof(pkg_sym_buf), "rxforge_pkg_%s", clean_stem);
        }
        snprintf(sym_pfx_buf, sizeof(sym_pfx_buf), "rxforge_%s", clean_stem);

        {
            const char *mext = (target_kind == RXVM_FORGE_TARGET_WASM32) ? ".wasm.o" : ".o";
            char member_leaf[320];
            snprintf(member_leaf, sizeof(member_leaf), "%s%s", clean_stem, mext);
            obj_path = join_path2(tmp_dir, member_leaf);
        }

        rxinimod(&context);
        loc_search = build_location_search(sdk_bin, cli_loc, resolved);
        context.location = loc_search;
        context.provider_location = xstrdup(provider_search);
        context.autoload_enabled = 1u;

        if (rxldmodm(&context, (char *)rxbin_bytes, rxbin_size) == 0) {
            fprintf(stderr, "ERROR: rxforge failed parsing RXBIN '%s'\n", resolved);
            rxfremod(&context);
            free(obj_path);
            free(clean_stem);
            free(stem);
            free(rxbin_bytes);
            free(resolved);
            rc = 2;
            break;
        }
        unit_mod_end = context.num_modules;
        (void)rxldmodp(&context);

        if (rxvm_link(&context) != 0) {
            fprintf(stderr, "ERROR: rxforge failed linking dependencies of '%s'\n", resolved);
            rxfremod(&context);
            free(obj_path);
            free(clean_stem);
            free(stem);
            free(rxbin_bytes);
            free(resolved);
            rc = 2;
            break;
        }

        overrides = (uint32_t *)malloc((context.num_modules ? context.num_modules : 1u) *
                                       sizeof(uint32_t));
        if (!overrides) RX_PANIC_OOM("rxforge overrides", context.num_modules * 4u, resolved);
        {
            size_t mj, ai;
            for (mj = 0u; mj < context.num_modules; ++mj) overrides[mj] = UINT32_MAX;
            for (ai = 0u; ai < context.autoloaded_artifact_count; ++ai) {
                uint32_t abase = rxvm_forge_canonical_stdlib_base(context.autoloaded_artifacts[ai]);
                if (abase != 0u) {
                    uint32_t cur = abase;
                    for (mj = context.autoloaded_mod_begin[ai];
                         mj < context.autoloaded_mod_end[ai] && mj < context.num_modules;
                         ++mj) {
                        overrides[mj] = cur;
                        cur += count_module_owned_procs(context.modules[mj]);
                    }
                }
            }
        }

        {
            uint32_t unit_base = canon_base ? canon_base : custom_base_cursor;
            rc = rxvm_forge_compile_context_unit(&context,
                                                 0u,
                                                 unit_mod_end,
                                                 unit_base,
                                                 /*is_library_pkg=*/1,
                                                 target_kind,
                                                 rxbin_bytes,
                                                 rxbin_size,
                                                 pkg_sym_buf,
                                                 sym_pfx_buf,
                                                 obj_path,
                                                 eff_opt,
                                                 overrides,
                                                 /*emit_main_entry=*/0,
                                                 0u,
                                                 NULL,
                                                 /*strip_mode=*/0);
            if (!canon_base) {
                size_t mj;
                for (mj = 0u; mj < unit_mod_end; ++mj) {
                    custom_base_cursor += count_module_owned_procs(context.modules[mj]);
                }
            }
        }

        free(overrides);
        rxfremod(&context);
        free(clean_stem);
        free(stem);
        free(rxbin_bytes);
        free(resolved);

        if (rc != 0) {
            (void)remove(obj_path);
            free(obj_path);
            break;
        }
        str_list_push(&obj_paths, obj_path);
        free(obj_path);
    }

    if (rc == 0) {
        if (!rxvm_jit_auto_write_static_archive(output_archive,
                                                (uint32_t)obj_paths.count,
                                                (const char *const *)obj_paths.items,
                                                target_kind)) {
            fprintf(stderr, "ERROR: rxforge failed writing static archive '%s'\n",
                    output_archive);
            rc = 2;
        }
    }

    for (idx = 0u; idx < obj_paths.count; ++idx) {
        (void)remove(obj_paths.items[idx]);
    }
#ifdef _WIN32
    (void)RemoveDirectoryA(tmp_dir);
#else
    (void)rmdir(tmp_dir);
#endif
    free(tmp_dir);
    str_list_free(&obj_paths);
    return rc;
}

enum forge_target { FORGE_NATIVE, FORGE_WASM32, FORGE_WASI, FORGE_C90, FORGE_CMS370 };
enum forge_runtime { FORGE_RT_DEFAULT = 0, FORGE_RT_RXVM, FORGE_RT_RXLEAN, FORGE_RT_RXNANO };

static int forge_nano_unit_main(const str_list *raw_inputs,
                                const str_list *explicit_providers,
                                const char *output_path,
                                enum forge_target target,
                                int emit_obj,
                                int no_stdlib,
                                int keep_obj,
                                int verbose,
                                int strip_mode,
                                int opt_level,
                                int cms_vrec,
                                const char *sdk_bin,
                                const char *cli_loc,
                                const char *cli_prov,
                                const char *provider_search,
                                const char *cc_override,
                                const char *wasm_runtime_override,
                                const char *pkg_sym_override) {
    char *first_resolved = resolve_rxbin_input_path(raw_inputs->items[0],
                                                    cli_loc ? cli_loc : sdk_bin);
    rxvm_context context;
    unsigned char *app_rxbin_buf = NULL;
    size_t app_rxbin_len = 0u, app_rxbin_cap = 0u;
    str_list all_input_paths = {0};
    int rc = 0;
    size_t idx;

    if (!first_resolved) {
        fprintf(stderr, "ERROR: rxforge cannot find input RXBIN '%s'\n", raw_inputs->items[0]);
        return 2;
    }

    rxinimod(&context);
    context.location = build_location_search(sdk_bin, cli_loc, first_resolved);
    context.provider_location = xstrdup(provider_search);
    context.autoload_enabled = no_stdlib ? 0u : 1u;

    #define NANO_APPEND_RXBIN(bytes_, len_) do { \
        if (app_rxbin_len + (len_) > app_rxbin_cap) { \
            size_t nc_ = app_rxbin_cap ? app_rxbin_cap * 2u : ((len_) + 4096u); \
            unsigned char *nb_; \
            while (nc_ < app_rxbin_len + (len_)) nc_ *= 2u; \
            nb_ = (unsigned char *)realloc(app_rxbin_buf, nc_); \
            if (!nb_) RX_PANIC_OOM("rxforge nano rxbin buf", nc_, output_path); \
            app_rxbin_buf = nb_; \
            app_rxbin_cap = nc_; \
        } \
        memcpy(app_rxbin_buf + app_rxbin_len, (bytes_), (len_)); \
        app_rxbin_len += (len_); \
    } while (0)

    for (idx = 0u; idx < raw_inputs->count; ++idx) {
        char *res_path = (idx == 0u)
            ? xstrdup(first_resolved)
            : resolve_rxbin_input_path(raw_inputs->items[idx], context.location);
        size_t fsz = 0u;
        unsigned char *fbytes;
        if (!res_path) {
            fprintf(stderr, "ERROR: rxforge cannot find input RXBIN '%s'\n", raw_inputs->items[idx]);
            rc = 2;
            break;
        }
        fbytes = read_entire_file(res_path, &fsz);
        if (!fbytes || fsz == 0u || rxldmodm(&context, (char *)fbytes, fsz) == 0) {
            fprintf(stderr, "ERROR: rxforge failed loading RXBIN '%s'\n", res_path);
            free(fbytes);
            free(res_path);
            rc = 2;
            break;
        }
        NANO_APPEND_RXBIN(fbytes, fsz);
        str_list_push_unique(&all_input_paths, res_path);
        free(fbytes);
        free(res_path);
    }

    if (rc == 0) {
        for (idx = 0u; idx < explicit_providers->count; ++idx) {
            (void)rxldmod(&context, explicit_providers->items[idx]);
        }
        (void)rxldmodp(&context);
        if (rxvm_link(&context) != 0) {
            fprintf(stderr, "ERROR: rxforge failed linking RXBIN dependencies\n");
            rc = 2;
        }
    }

    /* Record any autoloaded .rxbin artifacts (both canonical stdlib and user modules) */
    if (rc == 0) {
        size_t ai;
        for (ai = 0u; ai < context.autoloaded_artifact_count; ++ai) {
            const char *art = context.autoloaded_artifacts[ai];
            char *art_path = resolve_rxbin_input_path(art, context.location);
            size_t asz = 0u;
            unsigned char *abytes = art_path ? read_entire_file(art_path, &asz) : NULL;
            if (!abytes || asz == 0u) {
                fprintf(stderr, "ERROR: rxforge could not read autoloaded module '%s'\n", art);
                free(abytes);
                free(art_path);
                rc = 2;
                break;
            }
            NANO_APPEND_RXBIN(abytes, asz);
            str_list_push_unique(&all_input_paths, art_path);
            free(abytes);
            free(art_path);
        }
    }

    /* Pre-forge rxlink --no-inline --gc-procs pass when multiple modules / stdlib are present */
    if (rc == 0 && !emit_obj && all_input_paths.count > 1u && sdk_bin && *sdk_bin) {
#ifdef _WIN32
        char *rxlink_bin = join_path2(sdk_bin, "rxlink.exe");
#else
        char *rxlink_bin = join_path2(sdk_bin, "rxlink");
#endif
        if (rxlink_bin && path_is_file(rxlink_bin)) {
            unsigned long pid_num = 0ul;
#ifdef _WIN32
            pid_num = (unsigned long)GetCurrentProcessId();
#else
            pid_num = (unsigned long)getpid();
#endif
            size_t tn = strlen(output_path) + 64u;
            char *tmp_stem = (char *)malloc(tn);
            char *tmp_rxbin = (char *)malloc(tn + 8u);
            str_list lcmd = {0};
            if (!tmp_stem || !tmp_rxbin) RX_PANIC_OOM("rxforge nano rxlink tmp", tn, output_path);
            snprintf(tmp_stem, tn, "%s.rxforge_gc_%lu", output_path, pid_num);
            snprintf(tmp_rxbin, tn + 8u, "%s.rxbin", tmp_stem);

            str_list_push(&lcmd, rxlink_bin);
            if (strip_mode) str_list_push(&lcmd, "-s");
            str_list_push(&lcmd, "--no-inline");
            str_list_push(&lcmd, "--gc-procs");
            if (context.location && *context.location) {
                str_list_push(&lcmd, "-l");
                str_list_push(&lcmd, context.location);
            }
            str_list_push(&lcmd, "-o");
            str_list_push(&lcmd, tmp_stem);
            for (idx = 0u; idx < all_input_paths.count; ++idx) {
                str_list_push(&lcmd, all_input_paths.items[idx]);
            }

            if (run_subprocess(&lcmd, verbose) == 0 && path_is_file(tmp_rxbin)) {
                size_t lsz = 0u;
                unsigned char *lbytes = read_entire_file(tmp_rxbin, &lsz);
                if (lbytes && lsz > 0u) {
                    char *saved_loc = xstrdup(context.location);
                    char *saved_ploc = xstrdup(context.provider_location);
                    rxfremod(&context);
                    rxinimod(&context);
                    context.location = saved_loc;
                    context.provider_location = saved_ploc;
                    context.autoload_enabled = 0u;
                    if (rxldmodm(&context, (char *)lbytes, lsz) != 0) {
                        for (idx = 0u; idx < explicit_providers->count; ++idx)
                            (void)rxldmod(&context, explicit_providers->items[idx]);
                        (void)rxldmodp(&context);
                        if (rxvm_link(&context) == 0) {
                            free(app_rxbin_buf);
                            app_rxbin_buf = lbytes;
                            app_rxbin_len = lsz;
                            app_rxbin_cap = lsz;
                            lbytes = NULL;
                        }
                    }
                    free(lbytes);
                }
            }
            (void)remove(tmp_rxbin);
            str_list_free(&lcmd);
            free(tmp_rxbin);
            free(tmp_stem);
        }
        free(rxlink_bin);
    }

    if (rc == 0) {
        char *first_stem = extract_stem(first_resolved);
        char *clean_first = sanitize_ident(first_stem);
        char pkg_sym[256];
        char sym_pfx[256];
        char *cfg_cc = read_first_config_line(sdk_bin, "crexx_native_compiler");
        char *cfg_style = read_first_config_line(sdk_bin, "crexx_native_compiler_style");
        const char *env_cc = getenv("CREXX_FORGE_CC");
        const char *cc_drv = (cc_override && *cc_override) ? cc_override
                           : (env_cc && *env_cc) ? env_cc
                           : (cfg_cc && *cfg_cc) ? cfg_cc
                           : CREXX_AOT_CC_DEFAULT;
        const char *cc_base = filename(cc_drv);
        int is_msvc = (cfg_style && strcmp(cfg_style, "MSVC") == 0) ||
                      strcmp(cc_base, "cl") == 0 ||
                      strcmp(cc_base, "cl.exe") == 0 ||
                      strcmp(cc_base, "CL.EXE") == 0;
        int is_wasm = (target == FORGE_WASM32 || target == FORGE_WASI);
        uint32_t llvm_tk = is_wasm ? RXVM_FORGE_TARGET_WASM32 : RXVM_FORGE_TARGET_NATIVE;
        rxnano_forge_backend_kind backend =
            (target == FORGE_CMS370) ? RXNANO_FORGE_BACKEND_CMS370
          : (target == FORGE_C90)    ? RXNANO_FORGE_BACKEND_C90
                                     : RXNANO_FORGE_BACKEND_LLVM;
        int emit_c_source_only = (target == FORGE_C90 && ends_with_ci(output_path, ".c"));
        str_list static_prov_args = {0};
        str_list wasm_dirs = {0};
        int has_static_rxpa = 0;

        if (pkg_sym_override && *pkg_sym_override) {
            snprintf(pkg_sym, sizeof(pkg_sym), "%s", pkg_sym_override);
        } else if (emit_obj) {
            snprintf(pkg_sym, sizeof(pkg_sym), "rxforge_pkg_%s", clean_first);
        } else {
            snprintf(pkg_sym, sizeof(pkg_sym), "rxforge_pkg_app");
        }
        snprintf(sym_pfx, sizeof(sym_pfx), "rxnf_%s", clean_first);

        if (target != FORGE_CMS370) {
            if (is_wasm) {
                const char *wrt = wasm_runtime_override ? wasm_runtime_override : sdk_bin;
                wasm_provider_dirs(&wasm_dirs, cli_prov, wrt ? wrt : ".", sdk_bin);
                rc = collect_static_providers(&context, sdk_bin, NULL, &wasm_dirs,
                                              explicit_providers, 0, 0, &static_prov_args);
            } else {
                rc = collect_static_providers(&context, sdk_bin, provider_search, NULL,
                                              explicit_providers, 0, is_msvc, &static_prov_args);
            }
            has_static_rxpa = (static_prov_args.count > 0u) ? 1 : 0;
        }

        if (rc == 0) {
            if (target == FORGE_CMS370 || emit_c_source_only) {
                rc = rxvm_jit_auto_nano_compile_unit(
                    &context, NULL, 0u, context.num_modules,
                    backend, llvm_tk, app_rxbin_buf, app_rxbin_len,
                    pkg_sym, sym_pfx, output_path, opt_level,
                    emit_obj ? 0 : 1, strip_mode, has_static_rxpa, cms_vrec);
            } else {
                unsigned long pid_num = 0ul;
                char *interm_path = NULL;
#ifdef _WIN32
                pid_num = (unsigned long)GetCurrentProcessId();
#else
                pid_num = (unsigned long)getpid();
#endif
                if (target == FORGE_C90) {
                    size_t in_n = strlen(output_path) + 64u;
                    interm_path = (char *)malloc(in_n);
                    if (!interm_path) RX_PANIC_OOM("rxforge c90 temp", in_n, output_path);
                    snprintf(interm_path, in_n, "%s.rxforge_%lu_nano.c", output_path, pid_num);
                } else {
                    interm_path = emit_obj
                        ? xstrdup(output_path)
                        : make_temp_obj_path(output_path, 0u, llvm_tk);
                }

                rc = rxvm_jit_auto_nano_compile_unit(
                    &context, NULL, 0u, context.num_modules,
                    backend, llvm_tk, app_rxbin_buf, app_rxbin_len,
                    pkg_sym, sym_pfx, interm_path, opt_level,
                    emit_obj ? 0 : 1, strip_mode, has_static_rxpa, cms_vrec);

                if (rc == 0 && (target == FORGE_C90 || !emit_obj)) {
                    if (is_wasm) {
                        char *cfg_emcc = read_first_config_line(sdk_bin, "crexx_wasm_compiler");
                        const char *env_emcc = getenv("CREXX_WASM_CC");
                        const char *emcc = (cc_override && *cc_override) ? cc_override
                                         : (env_emcc && *env_emcc) ? env_emcc
                                         : (cfg_emcc && *cfg_emcc) ? cfg_emcc : "emcc";
                        char *sdk_nano_wasm = sdk_bin ? join_path2(sdk_bin, "librxnano_wasm.a") : NULL;
                        const char *nano_wasm_arc = (wasm_runtime_override && *wasm_runtime_override)
                            ? wasm_runtime_override : sdk_nano_wasm;
                        if (!nano_wasm_arc || !path_is_file(nano_wasm_arc)) {
                            fprintf(stderr,
                                    "ERROR: wasm32 nano runtime archive librxnano_wasm.a not found "
                                    "(pass --wasm-runtime <path> or use --emit-obj).\n");
                            rc = 2;
                        } else {
                            str_list link_cmd = {0};
                            size_t pi;
                            int is_wasi = (target == FORGE_WASI || ends_with_ci(output_path, ".wasm"));
                            str_list_push(&link_cmd, emcc);
                            str_list_push(&link_cmd, "-Oz");
                            str_list_push(&link_cmd, "-Wl,--gc-sections");
                            str_list_push(&link_cmd, "-sALLOW_MEMORY_GROWTH=1");
                            if (is_wasi) {
                                str_list_push(&link_cmd, "-sSTANDALONE_WASM=1");
                                str_list_push(&link_cmd, "-sPURE_WASI=1");
                            } else {
                                str_list_push(&link_cmd, "-sEXIT_RUNTIME=1");
                            }
                            str_list_push(&link_cmd, interm_path);
                            for (pi = 0u; pi < static_prov_args.count; ++pi)
                                str_list_push(&link_cmd, static_prov_args.items[pi]);
                            str_list_push(&link_cmd, nano_wasm_arc);
                            str_list_push(&link_cmd, "-o");
                            str_list_push(&link_cmd, output_path);
                            rc = run_subprocess(&link_cmd, verbose);
                            if (rc != 0) rc = 2;
                            str_list_free(&link_cmd);
                        }
                        free(sdk_nano_wasm);
                        free(cfg_emcc);
                    } else {
                        str_list link_cmd = {0};
                        char *sdk_root = sdk_bin ? file_dir(sdk_bin) : NULL;
                        char *sdk_inc = sdk_root ? join_path2(sdk_root, "include") : NULL;
                        const char *repo_root = getenv("CREXX_REPO_ROOT");
                        char *repo_inc = (repo_root && *repo_root)
                            ? join_path2(repo_root, "interpreter/rxnano") : NULL;
                        int eff_opt = (opt_level >= 0) ? opt_level : 2;
                        size_t pi;

                        str_list_push(&link_cmd, cc_drv);
                        if (is_msvc) {
                            char fe_arg[MAXFILEPATH + 16];
                            char libpath_arg[MAXFILEPATH + 16];
                            char inc_arg[MAXFILEPATH + 16];
                            str_list_push(&link_cmd, "/nologo");
                            str_list_push(&link_cmd, (eff_opt <= 0) ? "/Od" : "/O1");
                            if (sdk_inc && *sdk_inc) {
                                snprintf(inc_arg, sizeof(inc_arg), "/I%s", sdk_inc);
                                str_list_push(&link_cmd, inc_arg);
                            }
                            if (repo_inc && *repo_inc) {
                                snprintf(inc_arg, sizeof(inc_arg), "/I%s", repo_inc);
                                str_list_push(&link_cmd, inc_arg);
                            }
                            append_config_args(&link_cmd, sdk_bin,
                                               "crexx_native_cflags_argv", "crexx_native_cflags");
                            if (emit_obj) {
                                str_list_push(&link_cmd, "/c");
                                str_list_push(&link_cmd, interm_path);
                                snprintf(fe_arg, sizeof(fe_arg), "/Fo:%s", output_path);
                                str_list_push(&link_cmd, fe_arg);
                            } else {
                                str_list_push(&link_cmd, interm_path);
                                snprintf(fe_arg, sizeof(fe_arg), "/Fe:%s", output_path);
                                str_list_push(&link_cmd, fe_arg);
                                str_list_push(&link_cmd, "/link");
                                str_list_push(&link_cmd, "/OPT:REF,ICF");
                                snprintf(libpath_arg, sizeof(libpath_arg), "/LIBPATH:%s",
                                         sdk_bin ? sdk_bin : ".");
                                str_list_push(&link_cmd, libpath_arg);
                                for (pi = 0u; pi < static_prov_args.count; ++pi)
                                    str_list_push(&link_cmd, static_prov_args.items[pi]);
                                str_list_push(&link_cmd, "rxnano.lib");
                                append_config_args(&link_cmd, sdk_bin,
                                                   "crexx_native_ldflags_argv", "crexx_native_ldflags");
                            }
                        } else {
                            char ldir_arg[MAXFILEPATH + 8];
                            char inc_arg[MAXFILEPATH + 8];
                            if (target == FORGE_C90) {
                                str_list_push(&link_cmd, "-std=c90");
                            }
                            str_list_push(&link_cmd,
                                (eff_opt <= 0) ? "-O0" : (eff_opt == 1) ? "-O1" : (eff_opt >= 3) ? "-O3" : "-Os");
                            str_list_push(&link_cmd, "-ffunction-sections");
                            str_list_push(&link_cmd, "-fdata-sections");
                            str_list_push(&link_cmd, "-fno-unwind-tables");
                            str_list_push(&link_cmd, "-fno-asynchronous-unwind-tables");
                            if (sdk_inc && *sdk_inc) {
                                snprintf(inc_arg, sizeof(inc_arg), "-I%s", sdk_inc);
                                str_list_push(&link_cmd, inc_arg);
                            }
                            if (repo_inc && *repo_inc) {
                                snprintf(inc_arg, sizeof(inc_arg), "-I%s", repo_inc);
                                str_list_push(&link_cmd, inc_arg);
                            }
                            append_config_args(&link_cmd, sdk_bin,
                                               "crexx_native_cflags_argv", "crexx_native_cflags");
                            if (emit_obj) {
                                str_list_push(&link_cmd, "-c");
                                str_list_push(&link_cmd, interm_path);
                                str_list_push(&link_cmd, "-o");
                                str_list_push(&link_cmd, output_path);
                            } else {
#ifdef __APPLE__
                                str_list_push(&link_cmd, "-Wl,-search_paths_first");
                                str_list_push(&link_cmd, "-Wl,-dead_strip");
                                if (strip_mode) str_list_push(&link_cmd, "-Wl,-x");
#else
                                str_list_push(&link_cmd, "-Wl,--gc-sections");
                                if (strip_mode) str_list_push(&link_cmd, "-Wl,-s");
#endif
                                str_list_push(&link_cmd, "-o");
                                str_list_push(&link_cmd, output_path);
                                str_list_push(&link_cmd, interm_path);
                                snprintf(ldir_arg, sizeof(ldir_arg), "-L%s",
                                         sdk_bin ? sdk_bin : ".");
                                str_list_push(&link_cmd, ldir_arg);
#ifdef __APPLE__
                                for (pi = 0u; pi < static_prov_args.count; ++pi)
                                    str_list_push(&link_cmd, static_prov_args.items[pi]);
                                str_list_push(&link_cmd, "-lrxnano");
                                str_list_push(&link_cmd, "-lm");
                                append_config_args(&link_cmd, sdk_bin,
                                                   "crexx_native_ldflags_argv", "crexx_native_ldflags");
#else
                                str_list_push(&link_cmd, "-Wl,--start-group");
                                for (pi = 0u; pi < static_prov_args.count; ++pi)
                                    str_list_push(&link_cmd, static_prov_args.items[pi]);
                                str_list_push(&link_cmd, "-lrxnano");
                                str_list_push(&link_cmd, "-lm");
                                str_list_push(&link_cmd, "-Wl,--end-group");
                                append_config_args(&link_cmd, sdk_bin,
                                                   "crexx_native_ldflags_argv", "crexx_native_ldflags");
#endif
                            }
                        }
                        rc = run_subprocess(&link_cmd, verbose);
                        if (rc != 0) {
                            fprintf(stderr, "ERROR: rxforge --runtime=rxnano C/native compile failed (exit %d)\n", rc);
                            rc = 2;
                        }
                        str_list_free(&link_cmd);
                        free(repo_inc);
                        free(sdk_inc);
                        free(sdk_root);
                    }
                }
                if (!keep_obj && (target == FORGE_C90 || !emit_obj)) {
                    (void)remove(interm_path);
                }
                free(interm_path);
            }
        }

        str_list_free(&wasm_dirs);
        str_list_free(&static_prov_args);
        free(cfg_style);
        free(cfg_cc);
        free(clean_first);
        free(first_stem);
    }

    #undef NANO_APPEND_RXBIN
    str_list_free(&all_input_paths);
    free(app_rxbin_buf);
    rxfremod(&context);
    free(first_resolved);
    return rc;
}

int main(int argc, char *argv[]) {
    str_list raw_inputs = {0};
    str_list explicit_providers = {0};
    const char *output_path = NULL;
    const char *cli_loc = NULL;
    const char *cli_prov = NULL;
    const char *cc_override = NULL;
    const char *wasm_runtime_override = NULL;
    const char *pkg_sym_override = NULL;
    enum forge_target target = FORGE_NATIVE;
    enum forge_runtime runtime = FORGE_RT_DEFAULT;
    uint32_t target_kind;
    int emit_obj = 0;
    int emit_lib = 0;
    int use_lean = 0;
    int use_nano = 0;
    int cms_vrec = 0;
    int no_stdlib = 0;
    int keep_obj = 0;
    int verbose = 0;
    int strip_mode = 0;
    int opt_level = -1;
    int i;

    platform_install_signal_handlers();

    for (i = 1; i < argc; ++i) {
        const char *a = argv[i];
        if (strcmp(a, "--") == 0) {
            for (++i; i < argc; ++i) {
                str_list_push(&raw_inputs, argv[i]);
            }
            break;
        }
        if (strcmp(a, "-h") == 0 || strcmp(a, "-?") == 0 || strcmp(a, "--help") == 0) {
            print_help();
            str_list_free(&raw_inputs);
            str_list_free(&explicit_providers);
            return 0;
        }
        if (strcmp(a, "-v") == 0 || strcmp(a, "--version") == 0) {
            printf("cREXX rxforge %s\n", crexx_build_display);
            str_list_free(&raw_inputs);
            str_list_free(&explicit_providers);
            return 0;
        }
        if (strcmp(a, "-c") == 0) {
            printf("%s", CREXX_LICENSE_TEXT);
            str_list_free(&raw_inputs);
            str_list_free(&explicit_providers);
            return 0;
        }
        if (strcmp(a, "-o") == 0) {
            if (++i >= argc || !argv[i][0]) {
                fprintf(stderr, "ERROR: missing output path after -o\n");
                return 2;
            }
            output_path = argv[i];
            continue;
        }
        if (strcmp(a, "--emit-obj") == 0) { emit_obj = 1; continue; }
        if (strcmp(a, "--emit-lib") == 0) { emit_lib = 1; continue; }
        if (strcmp(a, "--lean") == 0) { runtime = FORGE_RT_RXLEAN; use_lean = 1; use_nano = 0; continue; }
        if (strcmp(a, "--nano") == 0) { runtime = FORGE_RT_RXNANO; use_nano = 1; use_lean = 0; continue; }
        if (strcmp(a, "--cms-vrec") == 0) { cms_vrec = 1; continue; }
        if (strncmp(a, "--runtime=", 10) == 0 || strcmp(a, "--runtime") == 0) {
            const char *r = a[9] == '=' ? a + 10 : (++i < argc ? argv[i] : "");
            if (strcmp(r, "rxvm") == 0) { runtime = FORGE_RT_RXVM; use_lean = 0; use_nano = 0; }
            else if (strcmp(r, "rxlean") == 0 || strcmp(r, "lean") == 0) { runtime = FORGE_RT_RXLEAN; use_lean = 1; use_nano = 0; }
            else if (strcmp(r, "rxnano") == 0 || strcmp(r, "nano") == 0) { runtime = FORGE_RT_RXNANO; use_nano = 1; use_lean = 0; }
            else {
                fprintf(stderr, "ERROR: unsupported --runtime='%s' (expected rxvm, rxlean or rxnano)\n", r);
                str_list_free(&raw_inputs);
                str_list_free(&explicit_providers);
                return 2;
            }
            continue;
        }
        if (strcmp(a, "--no-stdlib") == 0) { no_stdlib = 1; continue; }
        if (strcmp(a, "--keep-obj") == 0) { keep_obj = 1; continue; }
        if (strcmp(a, "--verbose") == 0) { verbose = 1; continue; }
        if (strcmp(a, "-s") == 0 || strcmp(a, "--strip") == 0) { strip_mode = 1; continue; }
        if (strcmp(a, "-O0") == 0) { opt_level = 0; continue; }
        if (strcmp(a, "-O1") == 0) { opt_level = 1; continue; }
        if (strcmp(a, "-O2") == 0) { opt_level = 2; continue; }
        if (strcmp(a, "-O3") == 0) { opt_level = 3; continue; }
        if (strncmp(a, "--target=", 9) == 0 || strcmp(a, "--target") == 0) {
            const char *t = a[8] == '=' ? a + 9 : (++i < argc ? argv[i] : "");
            if (strcmp(t, "native") == 0) target = FORGE_NATIVE;
            else if (strcmp(t, "wasm32") == 0 || strcmp(t, "wasm") == 0) target = FORGE_WASM32;
            else if (strcmp(t, "wasi") == 0) target = FORGE_WASI;
            else if (strcmp(t, "c90") == 0 || strcmp(t, "c") == 0) target = FORGE_C90;
            else if (strcmp(t, "cms370") == 0 || strcmp(t, "s370") == 0) target = FORGE_CMS370;
            else {
                fprintf(stderr, "ERROR: unsupported --target='%s' (expected native, wasm32, wasi, c90 or cms370)\n", t);
                str_list_free(&raw_inputs);
                str_list_free(&explicit_providers);
                return 2;
            }
            continue;
        }
        if (strcmp(a, "--package-symbol") == 0) {
            if (++i >= argc || !argv[i][0]) {
                fprintf(stderr, "ERROR: missing symbol name after --package-symbol\n");
                return 2;
            }
            pkg_sym_override = argv[i];
            continue;
        }
        if (strcmp(a, "-l") == 0) {
            if (++i >= argc || !argv[i][0]) {
                fprintf(stderr, "ERROR: missing directory path after -l\n");
                return 2;
            }
            cli_loc = argv[i];
            continue;
        }
        if (strcmp(a, "--provider-path") == 0) {
            if (++i >= argc || !argv[i][0]) {
                fprintf(stderr, "ERROR: missing directory path after --provider-path\n");
                return 2;
            }
            cli_prov = argv[i];
            continue;
        }
        if (strncmp(a, "--provider-path=", 16) == 0) {
            cli_prov = a + 16;
            continue;
        }
        if (strcmp(a, "-p") == 0) {
            if (++i >= argc || !argv[i][0]) {
                fprintf(stderr, "ERROR: missing provider name after -p\n");
                return 2;
            }
            str_list_push_unique(&explicit_providers, argv[i]);
            continue;
        }
        if (strcmp(a, "--cc") == 0) {
            if (++i >= argc || !argv[i][0]) {
                fprintf(stderr, "ERROR: missing compiler driver after --cc\n");
                return 2;
            }
            cc_override = argv[i];
            continue;
        }
        if (strncmp(a, "--cc=", 5) == 0) {
            cc_override = a + 5;
            continue;
        }
        if (strcmp(a, "--wasm-runtime") == 0) {
            if (++i >= argc || !argv[i][0]) {
                fprintf(stderr, "ERROR: missing archive path after --wasm-runtime\n");
                return 2;
            }
            wasm_runtime_override = argv[i];
            continue;
        }
        if (strncmp(a, "--wasm-runtime=", 15) == 0) {
            wasm_runtime_override = a + 15;
            continue;
        }
        if (a[0] == '-') {
            fprintf(stderr, "ERROR: unknown rxforge option '%s' (try rxforge --help)\n", a);
            str_list_free(&raw_inputs);
            str_list_free(&explicit_providers);
            return 2;
        }
        str_list_push(&raw_inputs, a);
    }

    if (emit_obj && emit_lib) {
        fprintf(stderr, "ERROR: --emit-obj and --emit-lib are mutually exclusive\n");
        str_list_free(&raw_inputs);
        str_list_free(&explicit_providers);
        return 2;
    }
    if (raw_inputs.count == 0u) {
        fprintf(stderr, "ERROR: rxforge requires at least one .rxbin input file\n");
        str_list_free(&raw_inputs);
        str_list_free(&explicit_providers);
        return 2;
    }
    if (target == FORGE_C90 || target == FORGE_CMS370) {
        if (runtime == FORGE_RT_DEFAULT) {
            runtime = FORGE_RT_RXNANO;
            use_nano = 1;
        } else if (runtime != FORGE_RT_RXNANO) {
            fprintf(stderr, "ERROR: --target=%s requires --runtime=rxnano\n",
                    target == FORGE_CMS370 ? "cms370" : "c90");
            str_list_free(&raw_inputs);
            str_list_free(&explicit_providers);
            return 2;
        }
    }
    if (use_nano && emit_lib) {
        fprintf(stderr, "ERROR: --emit-lib is not used with --runtime=rxnano (rxnano uses rxlink --gc-procs closed-world forging)\n");
        str_list_free(&raw_inputs);
        str_list_free(&explicit_providers);
        return 2;
    }
    if (!(use_nano && (target == FORGE_C90 || target == FORGE_CMS370)) &&
        !rxvm_jit_auto_backend_available()) {
        const char *detail = rxvm_jit_auto_backend_load_error();
        if (detail && *detail) {
            fprintf(stderr,
                    "ERROR: rxforge requires the rxvm_jit_orc LLVM backend plugin: %s\n",
                    detail);
        } else {
            fprintf(stderr, "ERROR: rxforge requires the rxvm_jit_orc LLVM backend plugin\n");
        }
        str_list_free(&raw_inputs);
        str_list_free(&explicit_providers);
        return 2;
    }
    /* Both WebAssembly launch modes use the same LLVM object ABI. */
    target_kind = (target == FORGE_WASM32 || target == FORGE_WASI)
        ? RXVM_FORGE_TARGET_WASM32 : RXVM_FORGE_TARGET_NATIVE;
    if (target_kind == RXVM_FORGE_TARGET_WASM32 && !rxvm_jit_auto_wasm32_available()) {
        fprintf(stderr, "ERROR: LLVM WebAssembly target is not enabled in rxvm_jit_orc\n");
        str_list_free(&raw_inputs);
        str_list_free(&explicit_providers);
        return 2;
    }

    /* Register static decimal plugin so rxvm_prepare succeeds during AOT compilation. */
    CALL_PLUGIN_INITIALIZER(CREXX_STATIC_DECIMAL_PLUGIN_ID);

    {
        const char *crexx_home = getenv("CREXX_HOME");
        char *sdk_bin = (crexx_home && *crexx_home)
            ? join_path2(crexx_home, "bin")
            : exepath();
        char *provider_search = build_provider_search(sdk_bin, cli_prov);
        char *default_out = NULL;
        int rc = 0;

        if (!output_path) {
            char *first_stem = extract_stem(raw_inputs.items[0]);
            const char *suf = "";
            if (emit_lib) suf = ".a";
            else if (target == FORGE_CMS370) suf = ".module";
            else if (emit_obj) suf = (target_kind == RXVM_FORGE_TARGET_WASM32) ? ".wasm.o" : ".o";
            else if (target == FORGE_WASI) suf = ".wasm";
            else if (target == FORGE_WASM32) suf = ".js";
#ifdef _WIN32
            else suf = ".exe";
#endif
            const size_t stem_len = strlen(first_stem);
            const size_t suffix_size = strlen(suf) + 1u;
            default_out = (char *)malloc(stem_len + suffix_size);
            if (!default_out) RX_PANIC_OOM("rxforge default_out", stem_len + suffix_size, first_stem);
            memcpy(default_out, first_stem, stem_len);
            memcpy(default_out + stem_len, suf, suffix_size);
            free(first_stem);
            output_path = default_out;
        }

        if (use_nano) {
            rc = forge_nano_unit_main(&raw_inputs, &explicit_providers, output_path,
                                      target, emit_obj, no_stdlib, keep_obj, verbose,
                                      strip_mode, opt_level, cms_vrec, sdk_bin,
                                      cli_loc, cli_prov, provider_search,
                                      cc_override, wasm_runtime_override, pkg_sym_override);
            clear_rxvmplugin_factories();
            free(default_out);
            free(provider_search);
            free(sdk_bin);
            str_list_free(&raw_inputs);
            str_list_free(&explicit_providers);
            return rc;
        }

        if (emit_lib) {
            rc = emit_library_archive(&raw_inputs, output_path, target_kind,
                                      opt_level, sdk_bin, cli_loc, provider_search);
            clear_rxvmplugin_factories();
            free(default_out);
            free(provider_search);
            free(sdk_bin);
            str_list_free(&raw_inputs);
            str_list_free(&explicit_providers);
            return rc;
        }

        /* Single-object (--emit-obj) or full executable link mode. */
        {
            char *first_resolved = resolve_rxbin_input_path(raw_inputs.items[0],
                                                            cli_loc ? cli_loc : sdk_bin);
            char *stdlib_arc_name = (target_kind == RXVM_FORGE_TARGET_WASM32)
                ? "librxstdlib_forge_wasm.a"
                : "librxstdlib_forge.a";
            char *stdlib_arc_path = sdk_bin ? join_path2(sdk_bin, stdlib_arc_name) : NULL;
            char *stdlib_arc_msvc = (sdk_bin && target_kind == RXVM_FORGE_TARGET_NATIVE)
                ? join_path2(sdk_bin, "rxstdlib_forge.lib") : NULL;
            int has_stdlib_arc = (!no_stdlib) &&
                ((stdlib_arc_path && path_is_file(stdlib_arc_path)) ||
                 (stdlib_arc_msvc && path_is_file(stdlib_arc_msvc)));
            rxvm_context context;
            unsigned char *app_rxbin_buf = NULL;
            size_t app_rxbin_len = 0u;
            size_t app_rxbin_cap = 0u;
            size_t app_mod_end = 0u;
            str_list ext_stdlib_stems = {0};
            str_list ext_stdlib_syms = {0};
            size_t *ext_mod_begins = NULL;
            size_t *ext_mod_ends = NULL;
            size_t ext_mod_count = 0u;
            size_t ext_mod_cap = 0u;
            int uses_classlib = 0;
            size_t idx;

            if (!first_resolved) {
                fprintf(stderr, "ERROR: rxforge cannot find input RXBIN '%s'\n",
                        raw_inputs.items[0]);
                free(stdlib_arc_msvc);
                free(stdlib_arc_path);
                clear_rxvmplugin_factories();
                free(default_out);
                free(provider_search);
                free(sdk_bin);
                str_list_free(&raw_inputs);
                str_list_free(&explicit_providers);
                return 2;
            }

            rxinimod(&context);
            context.location = build_location_search(sdk_bin, cli_loc, first_resolved);
            context.provider_location = xstrdup(provider_search);
            context.autoload_enabled = no_stdlib ? 0u : 1u;

            #define APPEND_APP_RXBIN(bytes_, len_) do { \
                if (app_rxbin_len + (len_) > app_rxbin_cap) { \
                    size_t nc_ = app_rxbin_cap ? app_rxbin_cap * 2u : ((len_) + 4096u); \
                    while (nc_ < app_rxbin_len + (len_)) nc_ *= 2u; \
                    unsigned char *nb_ = (unsigned char *)realloc(app_rxbin_buf, nc_); \
                    if (!nb_) RX_PANIC_OOM("rxforge app rxbin buf", nc_, output_path); \
                    app_rxbin_buf = nb_; \
                    app_rxbin_cap = nc_; \
                } \
                memcpy(app_rxbin_buf + app_rxbin_len, (bytes_), (len_)); \
                app_rxbin_len += (len_); \
            } while (0)

            #define RECORD_EXT_RANGE(stem_, sym_, mb_, me_) do { \
                if (!str_list_contains(&ext_stdlib_syms, (sym_))) { \
                    str_list_push(&ext_stdlib_stems, (stem_)); \
                    str_list_push(&ext_stdlib_syms, (sym_)); \
                    if (strcmp((stem_), "classlib") == 0 || \
                        strcmp((stem_), "classlib_native") == 0) { \
                        uses_classlib = 1; \
                    } \
                    if (ext_mod_count == ext_mod_cap) { \
                        size_t nc_ = ext_mod_cap ? ext_mod_cap * 2u : 8u; \
                        size_t *nb1_ = (size_t *)realloc(ext_mod_begins, nc_ * sizeof(size_t)); \
                        size_t *nb2_ = (size_t *)realloc(ext_mod_ends, nc_ * sizeof(size_t)); \
                        if (!nb1_ || !nb2_) RX_PANIC_OOM("rxforge ext ranges", nc_ * 8u, (stem_)); \
                        ext_mod_begins = nb1_; \
                        ext_mod_ends = nb2_; \
                        ext_mod_cap = nc_; \
                    } \
                    ext_mod_begins[ext_mod_count] = (mb_); \
                    ext_mod_ends[ext_mod_count] = (me_); \
                    ext_mod_count++; \
                } \
            } while (0)

            /* First pass over CLI inputs: append application inputs first, defer canonical stdlib inputs. */
            str_list deferred_stdlib_paths = {0};
            str_list deferred_stdlib_stems = {0};
            for (idx = 0u; idx < raw_inputs.count; ++idx) {
                char *res_path = (idx == 0u)
                    ? xstrdup(first_resolved)
                    : resolve_rxbin_input_path(raw_inputs.items[idx], context.location);
                char *stem;
                const char *csym;
                if (!res_path) {
                    fprintf(stderr, "ERROR: rxforge cannot find input RXBIN '%s'\n",
                            raw_inputs.items[idx]);
                    rc = 2;
                    break;
                }
                stem = extract_stem(res_path);
                csym = rxvm_forge_canonical_stdlib_symbol(stem);
                if (idx > 0u && !emit_obj && has_stdlib_arc && csym != NULL) {
                    str_list_push(&deferred_stdlib_paths, res_path);
                    str_list_push(&deferred_stdlib_stems, stem);
                    free(stem);
                    free(res_path);
                    continue;
                }
                {
                    size_t fsz = 0u;
                    unsigned char *fbytes = read_entire_file(res_path, &fsz);
                    if (!fbytes || fsz == 0u ||
                        rxldmodm(&context, (char *)fbytes, fsz) == 0) {
                        fprintf(stderr, "ERROR: rxforge failed loading RXBIN '%s'\n", res_path);
                        free(fbytes);
                        free(stem);
                        free(res_path);
                        rc = 2;
                        break;
                    }
                    APPEND_APP_RXBIN(fbytes, fsz);
                    free(fbytes);
                }
                free(stem);
                free(res_path);
            }
            app_mod_end = context.num_modules;

            /* Load any explicitly passed canonical stdlib .rxbin inputs after app_mod_end. */
            if (rc == 0) {
                for (idx = 0u; idx < deferred_stdlib_paths.count; ++idx) {
                    size_t mb = context.num_modules;
                    const char *st_name = deferred_stdlib_stems.items[idx];
                    const char *csym = rxvm_forge_canonical_stdlib_symbol(st_name);
                    if (rxldmod(&context, deferred_stdlib_paths.items[idx]) <= 0) {
                        fprintf(stderr, "ERROR: rxforge failed loading '%s'\n",
                                deferred_stdlib_paths.items[idx]);
                        rc = 2;
                        break;
                    }
                    RECORD_EXT_RANGE(st_name, csym, mb, context.num_modules);
                }
            }
            str_list_free(&deferred_stdlib_paths);
            str_list_free(&deferred_stdlib_stems);

            /* Load any explicit RXPA dynamic plugins so their symbols resolve during rxvm_link. */
            if (rc == 0) {
                for (idx = 0u; idx < explicit_providers.count; ++idx) {
                    (void)rxldmod(&context, explicit_providers.items[idx]);
                }
                (void)rxldmodp(&context);
                if (rxvm_link(&context) != 0) {
                    fprintf(stderr, "ERROR: rxforge failed linking RXBIN dependencies\n");
                    rc = 2;
                }
            }

            /* Classify autoloaded artifacts: canonical stdlib -> librxstdlib_forge.a;
             * non-canonical user .rxbin -> embed directly into app unit so exe is self-contained! */
            if (rc == 0) {
                size_t ai;
                for (ai = 0u; ai < context.autoloaded_artifact_count; ++ai) {
                    const char *art = context.autoloaded_artifacts[ai];
                    const char *csym = rxvm_forge_canonical_stdlib_symbol(art);
                    size_t mb = context.autoloaded_mod_begin[ai];
                    size_t me = context.autoloaded_mod_end[ai];
                    if (!emit_obj && has_stdlib_arc && csym != NULL) {
                        RECORD_EXT_RANGE(art, csym, mb, me);
                    } else if (!emit_obj) {
                        /* Non-canonical autoloaded user module (or --no-stdlib): embed its bytes! */
                        char *art_path = resolve_rxbin_input_path(art, context.location);
                        size_t asz = 0u;
                        unsigned char *abytes = art_path ? read_entire_file(art_path, &asz) : NULL;
                        if (!abytes || asz == 0u) {
                            fprintf(stderr,
                                    "ERROR: rxforge could not read autoloaded module '%s' for embedding\n",
                                    art);
                            free(abytes);
                            free(art_path);
                            rc = 2;
                            break;
                        }
                        APPEND_APP_RXBIN(abytes, asz);
                        if (me > app_mod_end) app_mod_end = me;
                        free(abytes);
                        free(art_path);
                    }
                }
            }

            if (rc == 0) {
                uint32_t *overrides = (uint32_t *)malloc(
                    (context.num_modules ? context.num_modules : 1u) * sizeof(uint32_t));
                char *first_stem = extract_stem(first_resolved);
                char *clean_first = sanitize_ident(first_stem);
                const char *canon_first_sym = emit_obj
                    ? rxvm_forge_canonical_stdlib_symbol(first_stem) : NULL;
                uint32_t first_base = (emit_obj && canon_first_sym)
                    ? rxvm_forge_canonical_stdlib_base(first_stem) : 0u;
                char pkg_sym[256];
                char sym_pfx[256];
                char *obj_out_path = emit_obj
                    ? xstrdup(output_path)
                    : make_temp_obj_path(output_path, 0u, target_kind);
                size_t mj, ei;

                if (!overrides) RX_PANIC_OOM("rxforge app overrides", context.num_modules * 4u, output_path);
                for (mj = 0u; mj < context.num_modules; ++mj) overrides[mj] = UINT32_MAX;

                for (ei = 0u; ei < ext_mod_count; ++ei) {
                    uint32_t base = rxvm_forge_canonical_stdlib_base(ext_stdlib_stems.items[ei]);
                    uint32_t cur = base;
                    for (mj = ext_mod_begins[ei];
                         mj < ext_mod_ends[ei] && mj < context.num_modules;
                         ++mj) {
                        overrides[mj] = cur;
                        cur += count_module_owned_procs(context.modules[mj]);
                    }
                }
                if (emit_obj) {
                    size_t ai;
                    for (ai = 0u; ai < context.autoloaded_artifact_count; ++ai) {
                        uint32_t abase = rxvm_forge_canonical_stdlib_base(context.autoloaded_artifacts[ai]);
                        if (abase != 0u) {
                            uint32_t cur = abase;
                            for (mj = context.autoloaded_mod_begin[ai];
                                 mj < context.autoloaded_mod_end[ai] && mj < context.num_modules;
                                 ++mj) {
                                overrides[mj] = cur;
                                cur += count_module_owned_procs(context.modules[mj]);
                            }
                        }
                    }
                }

                if (pkg_sym_override && *pkg_sym_override) {
                    snprintf(pkg_sym, sizeof(pkg_sym), "%s", pkg_sym_override);
                } else if (canon_first_sym) {
                    snprintf(pkg_sym, sizeof(pkg_sym), "%s", canon_first_sym);
                } else if (emit_obj) {
                    snprintf(pkg_sym, sizeof(pkg_sym), "rxforge_pkg_%s", clean_first);
                } else {
                    snprintf(pkg_sym, sizeof(pkg_sym), "rxforge_pkg_app");
                }
                snprintf(sym_pfx, sizeof(sym_pfx), "rxforge_%s", clean_first);

                rc = rxvm_forge_compile_context_unit(
                    &context,
                    0u,
                    app_mod_end,
                    first_base,
                    /*is_library_pkg=*/emit_obj ? 1 : 0,
                    target_kind,
                    app_rxbin_buf,
                    app_rxbin_len,
                    pkg_sym,
                    sym_pfx,
                    obj_out_path,
                    opt_level,
                    overrides,
                    /*emit_main_entry=*/emit_obj ? 0 : 1,
                    emit_obj ? 0u : (uint32_t)ext_stdlib_syms.count,
                    emit_obj ? NULL : (const char *const *)ext_stdlib_syms.items,
                    strip_mode);

                if (rc == 0 && !emit_obj) {
                    if (target_kind == RXVM_FORGE_TARGET_WASM32) {
                        char *cfg_emcc = read_first_config_line(sdk_bin, "crexx_wasm_compiler");
                        const char *env_emcc = getenv("CREXX_WASM_CC");
                        const char *env_emsdk = getenv("EMSDK");
                        char *emsdk_emcc = (env_emsdk && *env_emsdk)
                            ? join_path2(env_emsdk, "upstream/emscripten/emcc") : NULL;
                        const char *emcc = (cc_override && *cc_override) ? cc_override
                                         : (env_emcc && *env_emcc) ? env_emcc
                                         : (cfg_emcc && *cfg_emcc) ? cfg_emcc
                                         : (emsdk_emcc && path_is_file(emsdk_emcc)) ? emsdk_emcc
                                         : "emcc";
                        const char *env_wasm_rt = getenv("CREXX_WASM_RUNTIME_LIB");
                        char *sdk_wasm_rt = sdk_bin ? join_path2(sdk_bin, "librxlean_forge_wasm.a") : NULL;
                        const char *lean_wasm_arc =
                            (wasm_runtime_override && *wasm_runtime_override) ? wasm_runtime_override
                            : (env_wasm_rt && *env_wasm_rt) ? env_wasm_rt
                            : sdk_wasm_rt;

                        if (!lean_wasm_arc || !path_is_file(lean_wasm_arc)) {
                            fprintf(stderr,
                                    "ERROR: wasm32 runtime archive librxlean_forge_wasm.a not found (checked '%s'). "
                                    "Build ports/ui-web-wasm with -DCREXX_HOST_BUILD_DIR, pass --wasm-runtime <path>, "
                                    "or use --emit-obj for object-only emission.\n",
                                    lean_wasm_arc ? lean_wasm_arc : "librxlean_forge_wasm.a");
                            rc = 2;
                        } else {
                            str_list link_cmd = {0};
                            int eff_opt = (opt_level >= 0) ? opt_level : 2;
                            const char *opt_flag = (use_lean && eff_opt >= 2) ? "-Oz"
                                                 : (eff_opt <= 0) ? "-O0"
                                                 : (eff_opt == 1) ? "-O1"
                                                 : (eff_opt >= 3) ? "-O3"
                                                 : "-O2";
                            size_t out_len = strlen(output_path);
                            int is_standalone_wasm = target == FORGE_WASI ||
                                    ends_with_ci(output_path, ".wasm");
                            int is_es6_mjs = (out_len > 4u &&
                                              ends_with_ci(output_path, ".mjs"));
                            str_list dirs = {0};
                            size_t provider_start;

                            str_list_push(&link_cmd, emcc);
                            str_list_push(&link_cmd, opt_flag);
                            str_list_push(&link_cmd, "-Wl,--gc-sections");
                            str_list_push(&link_cmd, "-sALLOW_MEMORY_GROWTH=1");
                            str_list_push(&link_cmd, "-sSTACK_SIZE=1048576");
                            if (is_standalone_wasm) {
                                str_list_push(&link_cmd, "-sSTANDALONE_WASM=1");
                                str_list_push(&link_cmd, "-sPURE_WASI=1");
                            } else if (is_es6_mjs) {
                                str_list_push(&link_cmd, "-sMODULARIZE=1");
                                str_list_push(&link_cmd, "-sEXPORT_ES6=1");
                                str_list_push(&link_cmd, "-sENVIRONMENT=web,worker,node");
                            } else {
                                str_list_push(&link_cmd, "-sEXIT_RUNTIME=1");
                            }
                            str_list_push(&link_cmd, obj_out_path);
                            if (has_stdlib_arc && stdlib_arc_path && ext_stdlib_syms.count > 0u) {
                                str_list_push(&link_cmd, stdlib_arc_path);
                            }
                            provider_start = link_cmd.count;
                            wasm_provider_dirs(&dirs, cli_prov, lean_wasm_arc, sdk_bin);
                            rc = collect_static_providers(&context, sdk_bin, NULL, &dirs,
                                                          &explicit_providers, uses_classlib,
                                                          0, &link_cmd);
                            str_list_free(&dirs);
                            if (rc == 0) {
                                /* Provider constructors retain filesystem calls. Without
                                 * WasmFS these pull JS-only syscalls into a WASI module. */
                                if (is_standalone_wasm && link_cmd.count > provider_start)
                                    str_list_push(&link_cmd, "-sWASMFS=1");
                                str_list_push(&link_cmd, lean_wasm_arc);
                                str_list_push(&link_cmd, "-o");
                                str_list_push(&link_cmd, output_path);
                                rc = run_subprocess(&link_cmd, verbose);
                                if (rc != 0) {
                                    fprintf(stderr, "ERROR: %s link via '%s' failed (exit %d)\n",
                                            is_standalone_wasm ? "WASI" : "wasm32", emcc, rc);
                                    rc = 2;
                                }
                            }
                            str_list_free(&link_cmd);
                        }
                        free(sdk_wasm_rt);
                        free(emsdk_emcc);
                        free(cfg_emcc);
                    } else {
                        char *cfg_cc = read_first_config_line(sdk_bin, "crexx_native_compiler");
                        char *cfg_style = read_first_config_line(sdk_bin, "crexx_native_compiler_style");
                        const char *env_cc = getenv("CREXX_FORGE_CC");
                        const char *cc_drv = cc_override ? cc_override
                                           : (env_cc && *env_cc) ? env_cc
                                           : (cfg_cc && *cfg_cc) ? cfg_cc
                                           : CREXX_AOT_CC_DEFAULT;
                        const char *cc_base = filename(cc_drv);
                        int is_msvc = (cfg_style && strcmp(cfg_style, "MSVC") == 0) ||
                                      strcmp(cc_base, "cl") == 0 ||
                                      strcmp(cc_base, "cl.exe") == 0 ||
                                      strcmp(cc_base, "CL.EXE") == 0;
                        str_list static_prov_args = {0};
                        str_list link_cmd = {0};

                        rc = collect_static_providers(&context, sdk_bin, provider_search, NULL,
                                                      &explicit_providers, uses_classlib,
                                                      is_msvc, &static_prov_args);
                        if (rc == 0) {
                            str_list_push(&link_cmd, cc_drv);
                            if (is_msvc) {
                                char fe_arg[MAXFILEPATH + 16];
                                char libpath_arg[MAXFILEPATH + 16];
                                char dec_lib[MAXFILEPATH + 64];
                                str_list_push(&link_cmd, "/nologo");
                                append_config_args(&link_cmd, sdk_bin,
                                                   "crexx_native_cflags_argv", "crexx_native_cflags");
                                str_list_push(&link_cmd, obj_out_path);
                                snprintf(fe_arg, sizeof(fe_arg), "/Fe:%s", output_path);
                                str_list_push(&link_cmd, fe_arg);
                                str_list_push(&link_cmd, "/link");
                                str_list_push(&link_cmd, "/OPT:REF,ICF");
                                snprintf(libpath_arg, sizeof(libpath_arg), "/LIBPATH:%s",
                                         sdk_bin ? sdk_bin : ".");
                                str_list_push(&link_cmd, libpath_arg);
                                {
                                    size_t pi;
                                    for (pi = 0u; pi < static_prov_args.count; ++pi)
                                        str_list_push(&link_cmd, static_prov_args.items[pi]);
                                }
                                if (has_stdlib_arc && ext_stdlib_syms.count > 0u) {
                                    if (stdlib_arc_msvc && path_is_file(stdlib_arc_msvc))
                                        str_list_push(&link_cmd, stdlib_arc_msvc);
                                    else if (stdlib_arc_path)
                                        str_list_push(&link_cmd, stdlib_arc_path);
                                }
                                if (use_lean) {
                                    str_list_push(&link_cmd, "rxlean_forge.lib");
                                } else {
                                    str_list_push(&link_cmd, "rxvml.lib");
                                    str_list_push(&link_cmd, "rxpashim.lib");
                                    str_list_push(&link_cmd, "rxvmplugin.lib");
                                    str_list_push(&link_cmd, "rxvmref.lib");
                                    str_list_push(&link_cmd, "rxvmmemory.lib");
                                    str_list_push(&link_cmd, "rxbin.lib");
                                    str_list_push(&link_cmd, "platform.lib");
                                    snprintf(dec_lib, sizeof(dec_lib), "%s/%s.lib",
                                             sdk_bin ? sdk_bin : ".",
                                             CREXX_FORGE_DECIMAL_ARCHIVE_BASENAME);
                                    str_list_push(&link_cmd, dec_lib);
                                    str_list_push(&link_cmd, "decnumber.lib");
                                    str_list_push(&link_cmd, "avl_tree.lib");
                                    str_list_push(&link_cmd, "rxpa.lib");
                                    str_list_push(&link_cmd, "ws2_32.lib");
                                    str_list_push(&link_cmd, "secur32.lib");
                                    str_list_push(&link_cmd, "crypt32.lib");
                                    str_list_push(&link_cmd, "advapi32.lib");
                                    append_config_args(&link_cmd, sdk_bin,
                                                       "crexx_native_libs_argv", "crexx_native_libs");
                                }
                                append_config_args(&link_cmd, sdk_bin,
                                                   "crexx_native_ldflags_argv", "crexx_native_ldflags");
                            } else {
                                char ldir_arg[MAXFILEPATH + 8];
                                char dec_arc[MAXFILEPATH + 64];
                                size_t pi;
                                append_config_args(&link_cmd, sdk_bin,
                                                   "crexx_native_cflags_argv", "crexx_native_cflags");
#ifdef __APPLE__
                                str_list_push(&link_cmd, "-Wl,-search_paths_first");
                                str_list_push(&link_cmd, "-Wl,-headerpad_max_install_names");
                                str_list_push(&link_cmd, "-Wl,-dead_strip");
                                if (strip_mode) str_list_push(&link_cmd, "-Wl,-x");
#else
                                str_list_push(&link_cmd, "-Wl,--gc-sections");
                                if (strip_mode) str_list_push(&link_cmd, "-Wl,-s");
#endif
                                str_list_push(&link_cmd, "-o");
                                str_list_push(&link_cmd, output_path);
                                str_list_push(&link_cmd, obj_out_path);
                                snprintf(ldir_arg, sizeof(ldir_arg), "-L%s",
                                         sdk_bin ? sdk_bin : ".");
                                str_list_push(&link_cmd, ldir_arg);

#ifdef __APPLE__
                                if (has_stdlib_arc && stdlib_arc_path && ext_stdlib_syms.count > 0u) {
                                    str_list_push(&link_cmd, stdlib_arc_path);
                                }
                                if (use_lean) {
                                    str_list_push(&link_cmd, "-lrxlean_forge");
                                    str_list_push(&link_cmd, "-lm");
                                } else {
                                    str_list_push(&link_cmd, "-lrxvml");
                                    str_list_push(&link_cmd, "-lrxpashim");
                                    str_list_push(&link_cmd, "-lrxvmplugin");
                                    str_list_push(&link_cmd, "-lrxvmref");
                                    str_list_push(&link_cmd, "-lrxvmmemory");
                                    str_list_push(&link_cmd, "-lrxbin");
                                    str_list_push(&link_cmd, "-lplatform");
                                    snprintf(dec_arc, sizeof(dec_arc), "%s/%s.a",
                                             sdk_bin ? sdk_bin : ".",
                                             CREXX_FORGE_DECIMAL_ARCHIVE_BASENAME);
                                    str_list_push(&link_cmd, dec_arc);
                                    str_list_push(&link_cmd, "-ldecnumber");
                                    str_list_push(&link_cmd, "-lavl_tree");
                                    str_list_push(&link_cmd, "-lrxpa");
                                    str_list_push(&link_cmd, "-lm");
                                    append_config_args(&link_cmd, sdk_bin,
                                                       "crexx_native_libs_argv", "crexx_native_libs");
                                }
                                append_config_args(&link_cmd, sdk_bin,
                                                   "crexx_native_ldflags_argv", "crexx_native_ldflags");
                                for (pi = 0u; pi < static_prov_args.count; ++pi)
                                    str_list_push(&link_cmd, static_prov_args.items[pi]);
#else
                                str_list_push(&link_cmd, "-Wl,--start-group");
                                for (pi = 0u; pi < static_prov_args.count; ++pi)
                                    str_list_push(&link_cmd, static_prov_args.items[pi]);
                                if (has_stdlib_arc && stdlib_arc_path && ext_stdlib_syms.count > 0u) {
                                    str_list_push(&link_cmd, stdlib_arc_path);
                                }
                                if (use_lean) {
                                    str_list_push(&link_cmd, "-lrxlean_forge");
                                    str_list_push(&link_cmd, "-lm");
                                } else {
                                    str_list_push(&link_cmd, "-lrxvml");
                                    str_list_push(&link_cmd, "-lrxpashim");
                                    str_list_push(&link_cmd, "-lrxvmplugin");
                                    str_list_push(&link_cmd, "-lrxvmref");
                                    str_list_push(&link_cmd, "-lrxvmmemory");
                                    str_list_push(&link_cmd, "-lrxbin");
                                    str_list_push(&link_cmd, "-lplatform");
                                    snprintf(dec_arc, sizeof(dec_arc), "%s/%s.a",
                                             sdk_bin ? sdk_bin : ".",
                                             CREXX_FORGE_DECIMAL_ARCHIVE_BASENAME);
                                    str_list_push(&link_cmd, dec_arc);
                                    str_list_push(&link_cmd, "-ldecnumber");
                                    str_list_push(&link_cmd, "-lavl_tree");
                                    str_list_push(&link_cmd, "-lrxpa");
                                    str_list_push(&link_cmd, "-lm");
#ifdef _WIN32
                                    str_list_push(&link_cmd, "-lws2_32");
                                    str_list_push(&link_cmd, "-lsecur32");
                                    str_list_push(&link_cmd, "-lcrypt32");
                                    str_list_push(&link_cmd, "-ladvapi32");
#endif
                                    append_config_args(&link_cmd, sdk_bin,
                                                       "crexx_native_libs_argv", "crexx_native_libs");
                                }
                                str_list_push(&link_cmd, "-Wl,--end-group");
                                append_config_args(&link_cmd, sdk_bin,
                                                   "crexx_native_ldflags_argv", "crexx_native_ldflags");
#endif
                            }
                            rc = run_subprocess(&link_cmd, verbose);
                            if (rc != 0) {
                                fprintf(stderr, "ERROR: rxforge native linker failed (exit %d)\n", rc);
                                rc = 2;
                            }
                        }
                        str_list_free(&link_cmd);
                        str_list_free(&static_prov_args);
                        free(cfg_style);
                        free(cfg_cc);
                    }
                }

                if (!emit_obj && !keep_obj) {
                    (void)remove(obj_out_path);
                }
                free(obj_out_path);
                free(clean_first);
                free(first_stem);
                free(overrides);
            }

            #undef RECORD_EXT_RANGE
            #undef APPEND_APP_RXBIN

            free(ext_mod_begins);
            free(ext_mod_ends);
            str_list_free(&ext_stdlib_stems);
            str_list_free(&ext_stdlib_syms);
            free(app_rxbin_buf);
            rxfremod(&context);
            free(stdlib_arc_msvc);
            free(stdlib_arc_path);
            free(first_resolved);
        }

        clear_rxvmplugin_factories();
        free(default_out);
        free(provider_search);
        free(sdk_bin);
        str_list_free(&raw_inputs);
        str_list_free(&explicit_providers);
        return rc;
    }
}

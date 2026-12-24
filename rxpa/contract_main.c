/* cREXX License (MIT). Stage-0 host CLI for native provider declarations. */
#include "contract.h"
#include <errno.h>
#include <stddef.h>
#include <stdlib.h>
#include <string.h>
#ifdef _WIN32
#include <fcntl.h>
#include <io.h>
#include <share.h>
#include <sys/stat.h>
#include <windows.h>
#else
#include <dlfcn.h>
#include <unistd.h>
#endif

typedef void (*initializer)(rxpa_initctxptr);
#ifdef _WIN32
typedef HMODULE plugin_handle;
static plugin_handle load_plugin(const char *path) {
    DWORD length = GetFullPathNameA(path, 0, NULL, NULL);
    HMODULE handle = NULL;
    char *full = length ? malloc(length) : NULL;
    if (full && GetFullPathNameA(path, length, full, NULL))
        handle = LoadLibraryExA(full, NULL, LOAD_WITH_ALTERED_SEARCH_PATH);
    free(full);
    return handle;
}
#define lookup GetProcAddress
#define close_plugin FreeLibrary
#else
typedef void *plugin_handle;
#define load_plugin(path) dlopen(path, RTLD_NOW | RTLD_LOCAL)
#define lookup dlsym
#define close_plugin dlclose
#endif

static void usage(void) {
    fputs("Usage: rxpa-contract --rxas [--provider ID] PLUGIN [-o FILE]\n"
          "       rxpa-contract --rxbin [--provider ID] PLUGIN -o FILE\n", stderr);
}

static const char *manifest_id(plugin_handle h) {
    rxpa_plugin_query_v2 v2 = (rxpa_plugin_query_v2)lookup(h, RXPA_PLUGIN_QUERY_SYMBOL_V2);
    rxpa_plugin_query_v1 v1;
    if (v2) {
        const rxpa_plugin_manifest_v2 *m = v2();
        if (m && m->struct_size >= offsetof(rxpa_plugin_manifest_v2, plugin_id) + sizeof(m->plugin_id)
            && m->abi_version == RXPA_PLUGIN_MANIFEST_ABI_V2 && m->plugin_id && *m->plugin_id)
            return m->plugin_id;
    }
    v1 = (rxpa_plugin_query_v1)lookup(h, RXPA_PLUGIN_QUERY_SYMBOL_V1);
    if (v1) {
        const rxpa_plugin_manifest_v1 *m = v1();
        if (m && m->struct_size >= offsetof(rxpa_plugin_manifest_v1, plugin_id) + sizeof(m->plugin_id)
            && m->abi_version == RXPA_PLUGIN_MANIFEST_ABI_V1 && m->plugin_id && *m->plugin_id)
            return m->plugin_id;
    }
    return NULL;
}

static char *filename_id(const char *path) {
    const char *base = path, *p, *dot;
    size_t length;
    char *id;
    for (p = path; *p; ++p) if (*p == '/' || *p == '\\') base = p + 1;
    dot = strrchr(base, '.');
    length = dot ? (size_t)(dot - base) : strlen(base);
    id = malloc(length + 1);
    if (id) { memcpy(id, base, length); id[length] = 0; }
    return id;
}

static int alphanumeric(unsigned char c) {
    return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9');
}

static int valid_id(const char *id) {
    const unsigned char *p = (const unsigned char *)id;
    if (!p || !alphanumeric(*p)) return 0;
    for (++p; *p; ++p)
        if (!alphanumeric(*p) && *p != '.' && *p != '-' && *p != '_') return 0;
    return 1;
}

#ifdef _WIN32
/* The legacy MinGW CRT rejects fopen's "x" mode. Reserve the sibling
 * exclusively before attaching a stream, including after PID reuse. */
static FILE *open_sibling(const char *output, char *temp, size_t size) {
    unsigned int attempt;
    for (attempt = 0; attempt < 100; ++attempt) {
        FILE *stream;
        int fd = -1, error;
        snprintf(temp, size, "%s.%lu.%u", output, (unsigned long)GetCurrentProcessId(), attempt);
        error = _sopen_s(&fd, temp, _O_CREAT | _O_EXCL | _O_WRONLY | _O_BINARY | _O_NOINHERIT,
                         _SH_DENYNO, _S_IREAD | _S_IWRITE);
        if (error == EEXIST) continue;
        if (error) { errno = error; return NULL; }
        stream = _fdopen(fd, "wb");
        if (!stream) {
            error = errno;
            _close(fd);
            remove(temp);
            errno = error;
        }
        return stream;
    }
    errno = EEXIST;
    return NULL;
}
#endif

static int emit(int binary, const char *provider, const char *output) {
    FILE *out = stdout;
    char *temp = NULL;
    int ok;
    if (output) {
#ifdef _WIN32
        size_t size = strlen(output) + sizeof(".4294967295.99");
#else
        size_t size = strlen(output) + sizeof(".XXXXXX");
#endif
        temp = malloc(size);
        if (!temp) { fputs("rxpa-contract: out of memory\n", stderr); return 0; }
#ifdef _WIN32
        out = open_sibling(output, temp, size);
#else
        snprintf(temp, size, "%s.XXXXXX", output);
        {
            int fd = mkstemp(temp);
            out = fd < 0 ? NULL : fdopen(fd, "wb");
            if (fd >= 0 && !out) { close(fd); remove(temp); }
        }
#endif
        if (!out) {
            fprintf(stderr, "rxpa-contract: %s: %s\n", output, strerror(errno));
            free(temp);
            return 0;
        }
    }
    ok = binary ? rxpa_contract_write_rxbin(out, provider) : rxpa_contract_write_rxas(out, provider);
    if (fflush(out) != 0) ok = 0;
    if (output) {
        if (fclose(out) != 0) ok = 0;
#ifdef _WIN32
        if (ok && !MoveFileExA(temp, output, MOVEFILE_REPLACE_EXISTING)) ok = 0;
#else
        if (ok && rename(temp, output) != 0) ok = 0;
#endif
        if (!ok) remove(temp);
        free(temp);
    }
    if (!ok) fprintf(stderr, "rxpa-contract: cannot write %s\n", output ? output : "stdout");
    return ok;
}

int main(int argc, char **argv) {
    const char *path = NULL, *output = NULL, *provider = NULL;
    char *fallback = NULL, *local_path = NULL;
    plugin_handle h = NULL;
    initializer initialize;
    int mode = 0, i, ok = 0;
    for (i = 1; i < argc; ++i) {
        if (!strcmp(argv[i], "--rxas") || !strcmp(argv[i], "--rxbin")) {
            if (mode) goto bad_usage;
            mode = !strcmp(argv[i], "--rxbin") ? 2 : 1;
        } else if (!strcmp(argv[i], "-o") && !output && i + 1 < argc)
            output = argv[++i];
        else if (!strcmp(argv[i], "--provider") && !provider && i + 1 < argc)
            provider = argv[++i];
        else if (*argv[i] != '-' && !path) path = argv[i];
        else goto bad_usage;
    }
    if (!mode || !path || (mode == 2 && !output)) goto bad_usage;
#ifndef _WIN32
    /* A relative filename is in the caller's working directory. Bare dlopen
     * names otherwise search loader directories instead. */
    if (!strchr(path, '/')) {
        local_path = malloc(strlen(path) + 3);
        if (!local_path) { fputs("rxpa-contract: out of memory\n", stderr); goto done; }
        snprintf(local_path, strlen(path) + 3, "./%s", path);
    }
#endif
    h = load_plugin(local_path ? local_path : path);
    if (!h) {
#ifdef _WIN32
        fprintf(stderr, "rxpa-contract: cannot load %s (Windows error %lu)\n", path, (unsigned long)GetLastError());
#else
        fprintf(stderr, "rxpa-contract: cannot load %s: %s\n", path, dlerror());
#endif
        goto done;
    }
    initialize = (initializer)lookup(h, "_initfuncs");
    if (!initialize) { fprintf(stderr, "rxpa-contract: %s has no _initfuncs\n", path); goto done; }
    if (!provider) provider = manifest_id(h);
    if (!provider) provider = fallback = filename_id(path);
    if (!valid_id(provider)) {
        fprintf(stderr, "rxpa-contract: invalid provider ID '%s'\n", provider ? provider : "");
        goto done;
    }
    if (rxpa_contract_capture(initialize)) ok = emit(mode == 2, provider, output);
done:
    rxpa_contract_clear();
    if (h) close_plugin(h);
    free(local_path);
    free(fallback);
    return ok ? EXIT_SUCCESS : EXIT_FAILURE;
bad_usage:
    usage();
    return EXIT_FAILURE;
}

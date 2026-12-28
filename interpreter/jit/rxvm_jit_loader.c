/* Lazy trusted-adjacent loader for the optional rxvm_jit_orc LLVM backend.
 * When rxvm_jit_orc is absent (e.g., LLVM-free builds or runtime deployments),
 * interpretation and statically linked rxforge executables continue unchanged.
 */
#include "rxvm_jit_auto.h"
#include "rxvm_forge_nano_c90.h"
#include "platform.h"

#define RXVM_JIT_NANO_FORGE_SYMBOL "rxvm_jit_emit_nano_forge_object_v1"
typedef int (*rxvm_jit_emit_nano_forge_fn)(const rxnano_forge_unit *unit);

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#if defined(_WIN32)
#include <windows.h>
#elif (defined(__APPLE__) || defined(__linux__) || defined(__unix__)) && !defined(CREXX_VM_SINGLE_THREADED)
#define CREXX_RXVM_JIT_POSIX_DL 1
#include <dlfcn.h>
#include <pthread.h>
#include <unistd.h>
#endif

#ifndef CREXX_RXVM_JIT_BACKEND_FILE
#if defined(_WIN32)
#define CREXX_RXVM_JIT_BACKEND_FILE "rxvm_jit_orc.dll"
#else
#define CREXX_RXVM_JIT_BACKEND_FILE "librxvm_jit_orc.so"
#endif
#endif

static int backend_compatible(const rxvm_auto_backend_v5 *a) {
    return a &&
           a->layout_size == sizeof(rxvm_auto_layout) &&
           a->batch_size == sizeof(rxvm_auto_batch) &&
           a->proc_desc_size == sizeof(rxvm_auto_proc_desc) &&
           a->inst_size == sizeof(rxvm_auto_inst) &&
           a->runtime_abi_size == sizeof(rxvm_auto_runtime_abi) &&
           a->forge_request_size == sizeof(rxvm_forge_object_request) &&
           a->create_session &&
           a->destroy_session &&
           a->compile_batch &&
           a->emit_forge_object &&
           a->write_static_archive;
}

#if defined(_WIN32) && !defined(CREXX_VM_SINGLE_THREADED)
static INIT_ONCE g_auto_backend_once = INIT_ONCE_STATIC_INIT;
static struct {
    HMODULE handle;
    const rxvm_auto_backend_v5 *api;
    rxvm_jit_emit_nano_forge_fn nano_emit;
    char load_error[512];
} g_auto_backend;

static BOOL CALLBACK load_auto_backend_win32(PINIT_ONCE once, PVOID param, PVOID *ctx) {
    (void)once;
    (void)param;
    (void)ctx;

    wchar_t exe_path[32768];
    DWORD len = GetModuleFileNameW(NULL, exe_path, (DWORD)(sizeof(exe_path) / sizeof(exe_path[0])));
    if (len == 0 || len >= (DWORD)(sizeof(exe_path) / sizeof(exe_path[0]))) return TRUE;

    wchar_t *sep = wcsrchr(exe_path, L'\\');
    wchar_t *fsep = wcsrchr(exe_path, L'/');
    if (!sep || (fsep && fsep > sep)) sep = fsep;
    if (!sep) return TRUE;

    wchar_t backend_name[256];
    int nw = MultiByteToWideChar(CP_UTF8, 0, CREXX_RXVM_JIT_BACKEND_FILE, -1,
                                 backend_name, (int)(sizeof(backend_name) / sizeof(backend_name[0])));
    if (nw <= 0) return TRUE;

    size_t prefix_len = (size_t)(sep - exe_path) + 1u;
    if (prefix_len + (size_t)nw > sizeof(exe_path) / sizeof(exe_path[0])) return TRUE;
    memcpy(exe_path + prefix_len, backend_name, (size_t)nw * sizeof(wchar_t));

    if (GetFileAttributesW(exe_path) == INVALID_FILE_ATTRIBUTES) return TRUE;

    /* Return loader errors to the command line even on an unattended desktop. */
    DWORD old_mode = GetThreadErrorMode();
    BOOL mode_set = SetThreadErrorMode(old_mode | SEM_FAILCRITICALERRORS, NULL);
    HMODULE handle = LoadLibraryExW(exe_path, NULL,
                                    LOAD_LIBRARY_SEARCH_DLL_LOAD_DIR | LOAD_LIBRARY_SEARCH_DEFAULT_DIRS);
    DWORD load_error = handle ? ERROR_SUCCESS : GetLastError();
    if (!handle && load_error == ERROR_INVALID_PARAMETER) {
        /* Older systems may lack the LOAD_LIBRARY_SEARCH_* flags. */
        handle = LoadLibraryW(exe_path);
        load_error = handle ? ERROR_SUCCESS : GetLastError();
    }
    if (mode_set) SetThreadErrorMode(old_mode, NULL);
    if (!handle) {
        snprintf(g_auto_backend.load_error, sizeof(g_auto_backend.load_error),
                 "LoadLibrary(%s) failed with Win32 error %lu",
                 CREXX_RXVM_JIT_BACKEND_FILE, (unsigned long)load_error);
        return TRUE;
    }

    FARPROC sym = GetProcAddress(handle, RXVM_JIT_AUTO_BACKEND_SYMBOL);
    if (sym) {
        rxvm_jit_get_auto_backend_fn get_auto = (rxvm_jit_get_auto_backend_fn)(void *)sym;
        const rxvm_auto_backend_v5 *api = get_auto();
        if (backend_compatible(api)) {
            FARPROC nsym = GetProcAddress(handle, RXVM_JIT_NANO_FORGE_SYMBOL);
            g_auto_backend.handle = handle;
            g_auto_backend.api = api;
            if (nsym) g_auto_backend.nano_emit = (rxvm_jit_emit_nano_forge_fn)(void *)nsym;
            return TRUE;
        }
        snprintf(g_auto_backend.load_error, sizeof(g_auto_backend.load_error),
                 "%s failed ABI compatibility check for %s",
                 CREXX_RXVM_JIT_BACKEND_FILE, RXVM_JIT_AUTO_BACKEND_SYMBOL);
    } else {
        snprintf(g_auto_backend.load_error, sizeof(g_auto_backend.load_error),
                 "%s is missing symbol %s",
                 CREXX_RXVM_JIT_BACKEND_FILE, RXVM_JIT_AUTO_BACKEND_SYMBOL);
    }
    FreeLibrary(handle);
    return TRUE;
}

static const rxvm_auto_backend_v5 *ensure_auto_backend(void) {
    const char *prebuilt = getenv("CREXX_RXVM_JIT_PREBUILT_DIR");
    if (prebuilt && *prebuilt) return NULL;
    if (!InitOnceExecuteOnce(&g_auto_backend_once, load_auto_backend_win32, NULL, NULL)) return NULL;
    return g_auto_backend.api;
}

const char *rxvm_jit_auto_backend_load_error(void) {
    (void)ensure_auto_backend();
    return g_auto_backend.load_error;
}
#elif defined(CREXX_RXVM_JIT_POSIX_DL)
static pthread_once_t g_auto_backend_once = PTHREAD_ONCE_INIT;
static struct {
    void *handle;
    const rxvm_auto_backend_v5 *api;
    rxvm_jit_emit_nano_forge_fn nano_emit;
    char load_error[512];
} g_auto_backend;

static char *adjacent_backend_path(void) {
    char *executable = exefqname();
    char *path = (executable && executable[0] == '/') ? realpath(executable, NULL) : NULL;
    free(executable);
    if (!path) return NULL;

    char *separator = strrchr(path, '/');
    if (!separator) {
        free(path);
        return NULL;
    }

    const size_t prefix_size = (size_t)(separator - path) + 1u;
    const size_t name_size = sizeof(CREXX_RXVM_JIT_BACKEND_FILE);
    if (prefix_size > SIZE_MAX - name_size) {
        free(path);
        return NULL;
    }
    char *adjacent = (char *)realloc(path, prefix_size + name_size);
    if (!adjacent) {
        free(path);
        return NULL;
    }
    memcpy(adjacent + prefix_size, CREXX_RXVM_JIT_BACKEND_FILE, name_size);
    return adjacent;
}

static void load_auto_backend_once(void) {
    char *path = adjacent_backend_path();
    if (!path) return;
    if (access(path, F_OK) != 0) {
        free(path);
        return;
    }

    int flags = RTLD_NOW | RTLD_LOCAL;
#ifdef RTLD_FIRST
    flags |= RTLD_FIRST;
#endif
    (void)dlerror();
    void *handle = dlopen(path, flags);
    if (!handle) {
        const char *dl_err = dlerror();
        snprintf(g_auto_backend.load_error, sizeof(g_auto_backend.load_error),
                 "dlopen(%s) failed: %s",
                 path, (dl_err && *dl_err) ? dl_err : "unknown error");
        free(path);
        return;
    }

    (void)dlerror();
    void *sym = dlsym(handle, RXVM_JIT_AUTO_BACKEND_SYMBOL);
    if (sym) {
        rxvm_jit_get_auto_backend_fn get_auto;
        _Static_assert(sizeof(get_auto) == sizeof(sym), "POSIX dlsym function pointer size");
        memcpy(&get_auto, &sym, sizeof(get_auto));
        const rxvm_auto_backend_v5 *api = get_auto();
        if (backend_compatible(api)) {
            void *nsym = dlsym(handle, RXVM_JIT_NANO_FORGE_SYMBOL);
            g_auto_backend.handle = handle;
            g_auto_backend.api = api;
            if (nsym) memcpy(&g_auto_backend.nano_emit, &nsym, sizeof(g_auto_backend.nano_emit));
            free(path);
            return;
        }
        snprintf(g_auto_backend.load_error, sizeof(g_auto_backend.load_error),
                 "%s failed ABI compatibility check for %s",
                 path, RXVM_JIT_AUTO_BACKEND_SYMBOL);
    } else {
        const char *dl_err = dlerror();
        snprintf(g_auto_backend.load_error, sizeof(g_auto_backend.load_error),
                 "dlsym(%s, %s) failed: %s",
                 path, RXVM_JIT_AUTO_BACKEND_SYMBOL,
                 (dl_err && *dl_err) ? dl_err : "missing symbol");
    }
    free(path);
    dlclose(handle);
}

static const rxvm_auto_backend_v5 *ensure_auto_backend(void) {
    const char *prebuilt = getenv("CREXX_RXVM_JIT_PREBUILT_DIR");
    if (prebuilt && *prebuilt) return NULL;
    if (pthread_once(&g_auto_backend_once, load_auto_backend_once) != 0) return NULL;
    return g_auto_backend.api;
}

const char *rxvm_jit_auto_backend_load_error(void) {
    (void)ensure_auto_backend();
    return g_auto_backend.load_error;
}
#else
static const rxvm_auto_backend_v5 *ensure_auto_backend(void) {
    return NULL;
}

const char *rxvm_jit_auto_backend_load_error(void) {
    return "";
}
#endif

int rxvm_jit_auto_backend_available(void) {
    return ensure_auto_backend() != NULL;
}

int rxvm_jit_auto_wasm32_available(void) {
    const rxvm_auto_backend_v5 *api = ensure_auto_backend();
    return (api && api->has_wasm32_target) ? 1 : 0;
}

void *rxvm_jit_auto_session_create(const rxvm_auto_callbacks *callbacks) {
    const rxvm_auto_backend_v5 *api = ensure_auto_backend();
    return api ? api->create_session(callbacks) : NULL;
}

void rxvm_jit_auto_session_destroy(void *session) {
    if (session) {
        const rxvm_auto_backend_v5 *api = ensure_auto_backend();
        if (api) api->destroy_session(session);
    }
}

int rxvm_jit_auto_compile_batch(void *session, const rxvm_auto_batch *batch,
                                rxvm_auto_fn *out_entries) {
    const rxvm_auto_backend_v5 *api = ensure_auto_backend();
    if (!session || !api) return 0;
    return api->compile_batch(session, batch, out_entries);
}

int rxvm_jit_auto_emit_forge_object(void *session, const rxvm_forge_object_request *request) {
    const rxvm_auto_backend_v5 *api = ensure_auto_backend();
    if (!api || !request) return 0;
    return api->emit_forge_object(session, request);
}

int rxvm_jit_auto_emit_nano_forge_object(const rxnano_forge_unit *unit) {
    (void)ensure_auto_backend();
    if (!unit) return 0;
#if defined(CREXX_RXVM_JIT_POSIX_DL) || (defined(_WIN32) && !defined(CREXX_VM_SINGLE_THREADED))
    if (g_auto_backend.nano_emit) return g_auto_backend.nano_emit(unit);
#endif
    return 0;
}

int rxvm_jit_auto_write_static_archive(const char *archive_path,
                                       uint32_t member_count,
                                       const char *const *object_paths,
                                       uint32_t target_kind) {
    const rxvm_auto_backend_v5 *api = ensure_auto_backend();
    if (!api || !archive_path || !*archive_path) return 0;
    return api->write_static_archive(archive_path, member_count, object_paths, target_kind);
}

#include "rxvm_jit_backend.h"
#include "rxvm_jit_auto.h"
#include "platform.h"
#include "rxsha256.h"

#include <dlfcn.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static pthread_once_t backend_once = PTHREAD_ONCE_INIT;
static pthread_once_t runtime_identity_once = PTHREAD_ONCE_INIT;
static unsigned char runtime_digest[RX_SHA256_DIGEST_SIZE];
static int runtime_digest_ready;

_Static_assert(RXVM_JIT_IMAGE_DIGEST_SIZE == RX_SHA256_DIGEST_SIZE,
               "shared SHA-256 digest size");

/* The process retains the module once accepted. An individual program
 * owns and disposes its LLJIT, but LLVM's global registries cannot race
 * with an unload or be repeatedly initialized by another execution. */
static struct {
    void *handle;
    const rxvm_jit_backend_v10 *api;
    const rxvm_auto_backend_v1 *auto_api;
} backend;

static char *adjacent_backend(void)
{
    char *executable = exefqname();
    char *path = executable[0] == '/' ? realpath(executable, NULL) : NULL;
    free(executable);
    if (!path) return NULL;

    char *separator = strrchr(path, '/');
    if (!separator) {
        free(path);
        return NULL;
    }

    const size_t prefix_size = (size_t)(separator - path) + 1;
    const size_t name_size = sizeof(CREXX_RXVM_JIT_BACKEND_FILE);
    if (prefix_size > SIZE_MAX - name_size) {
        free(path);
        return NULL;
    }
    char *adjacent = realloc(path, prefix_size + name_size);
    if (!adjacent) {
        free(path);
        return NULL;
    }
    memcpy(adjacent + prefix_size, CREXX_RXVM_JIT_BACKEND_FILE, name_size);
    return adjacent;
}

static int compatible(const rxvm_jit_backend_v10 *api)
{
    return api && api->region_size == sizeof(rxvm_jit_region) &&
           api->method_size == sizeof(rxvm_jit_method) &&
           api->state_size == sizeof(rxvm_jit_state) &&
           api->program_size == sizeof(rxvm_jit_program) &&
           api->general_node_size == sizeof(rxvm_jit_general_node) &&
           api->general_frame_size == sizeof(rxvm_jit_general_frame) &&
           api->recursive_size == sizeof(rxvm_jit_recursive) &&
           api->recursive_procedure_size == sizeof(rxvm_jit_recursive_procedure) &&
           api->recursive_node_counts_size == sizeof(rxvm_jit_recursive_node_counts) &&
           api->compile && api->dispose;
}

static void *open_local_module(const char *path)
{
    int flags = RTLD_NOW | RTLD_LOCAL;
#ifdef RTLD_FIRST
    flags |= RTLD_FIRST;
#endif
    return dlopen(path, flags);
}

static void load_backend(void)
{
    char *path = adjacent_backend();
    if (!path) return;

    void *handle = open_local_module(path);
    free(path);
    if (!handle) return;

    void *symbol = dlsym(handle, RXVM_JIT_BACKEND_SYMBOL);
    if (symbol) {
        rxvm_jit_get_backend_fn get_backend;
        _Static_assert(sizeof(get_backend) == sizeof(symbol), "POSIX dlsym function pointer size");
        memcpy(&get_backend, &symbol, sizeof(get_backend));
        const rxvm_jit_backend_v10 *api = get_backend();
        if (compatible(api)) {
            backend.handle = handle;
            backend.api = api;
            void *auto_sym = dlsym(handle, RXVM_JIT_AUTO_BACKEND_SYMBOL);
            if (auto_sym) {
                rxvm_jit_get_auto_backend_fn get_auto;
                memcpy(&get_auto, &auto_sym, sizeof(get_auto));
                const rxvm_auto_backend_v1 *a = get_auto();
                if (a && a->layout_size == sizeof(rxvm_auto_layout) &&
                    a->batch_size == sizeof(rxvm_auto_batch) &&
                    a->proc_desc_size == sizeof(rxvm_auto_proc_desc) &&
                    a->inst_size == sizeof(rxvm_auto_inst) &&
                    a->runtime_abi_size == sizeof(rxvm_auto_runtime_abi) &&
                    a->create_session && a->destroy_session && a->compile_batch) {
                    backend.auto_api = a;
                }
            }
            return;
        }
    }
    dlclose(handle);
}

static int compile_region(const rxvm_jit_region *region, rxvm_jit_program *program,
                          int reusable, const rxvm_jit_object_request *object)
{
    if (!region || !program || program->owner || program->entry ||
        pthread_once(&backend_once, load_backend) != 0 || !backend.handle) {
        return 0;
    }
    return backend.api->compile(region, program, reusable, object);
}

static const char *configured_directory(const char *name)
{
    const char *directory = getenv(name);
    return directory && *directory ? directory : NULL;
}

int rxvm_jit_prebuilt_requested(void)
{
    return configured_directory("CREXX_RXVM_JIT_PREBUILT_DIR") ||
           configured_directory("CREXX_RXVM_JIT_PREBUILT_EXPORT");
}

static void identify_runtime(void)
{
#ifdef __linux__
    runtime_digest_ready = rx_sha256_file("/proc/self/exe", runtime_digest) == RX_SHA256_FILE_OK;
#else
    char *path = exefqname();
    runtime_digest_ready = *path && rx_sha256_file(path, runtime_digest) == RX_SHA256_FILE_OK;
    free(path);
#endif
}

static int identify_object(const rxvm_jit_region *region, const unsigned char *image,
                           rxvm_jit_object_identity *identity)
{
    if (!image || pthread_once(&runtime_identity_once, identify_runtime) != 0 ||
        !runtime_digest_ready)
        return 0;
    memcpy(identity->runtime, runtime_digest, sizeof(identity->runtime));
    memcpy(identity->image, image, sizeof(identity->image));
    identity->kind = region->kind;
    identity->pc = region->header_pc;
    return 1;
}

static char *object_path(const char *directory, const rxvm_jit_region *region, const char *suffix)
{
    if (!directory || directory[0] != '/') return NULL;
    const int length = snprintf(NULL, 0, "%s/%u-%zu.%s", directory, (unsigned)region->kind,
                                region->header_pc, suffix);
    if (length < 0) return NULL;
    const size_t size = (size_t)length + 1;
    char *path = malloc(size);
    if (path)
        snprintf(path, size, "%s/%u-%zu.%s", directory, (unsigned)region->kind,
                 region->header_pc, suffix);
    return path;
}

static int load_prebuilt(const char *path, const rxvm_jit_object_identity *identity,
                         rxvm_jit_program *program)
{
    void *handle = open_local_module(path);
    if (!handle) return 0;

    const void *stored = dlsym(handle, RXVM_JIT_OBJECT_IDENTITY_SYMBOL);
    if (stored && memcmp(stored, identity, sizeof(*identity)) == 0) {
        void *symbol = dlsym(handle, RXVM_JIT_ENTRY_SYMBOL);
        if (symbol) {
            _Static_assert(sizeof(program->entry) == sizeof(symbol), "POSIX dlsym function size");
            memcpy(&program->entry, &symbol, sizeof(symbol));
            program->owner = handle;
            program->prebuilt = 1;
            return 1;
        }
    }
    dlclose(handle);
    return 0;
}

int rxvm_jit_compile(const rxvm_jit_region *region, rxvm_jit_program *program)
{
    if (configured_directory("CREXX_RXVM_JIT_PREBUILT_DIR")) return 0;
    return compile_region(region, program, 0, NULL);
}

int rxvm_jit_compile_reusable(const rxvm_jit_region *region,
        const unsigned char image[RXVM_JIT_IMAGE_DIGEST_SIZE], rxvm_jit_program *program)
{
    if (!region || !program || program->owner || program->entry ||
        region->kind != RXVM_JIT_GENERAL_LOOP || region->latch_pc != SIZE_MAX)
        return 0;

    const char *use = configured_directory("CREXX_RXVM_JIT_PREBUILT_DIR");
    const char *export = configured_directory("CREXX_RXVM_JIT_PREBUILT_EXPORT");
    if (!use && !export) return compile_region(region, program, 1, NULL);

    rxvm_jit_object_request request = {0};
    if (!identify_object(region, image, &request.identity))
        return use ? 0 : compile_region(region, program, 1, NULL);

    char *path = object_path(use ? use : export, region, use ? "so" : "o");
    int ready = 0;
    if (use) {
        if (path) ready = load_prebuilt(path, &request.identity, program);
    } else {
        request.output = path;
        ready = compile_region(region, program, 1, path ? &request : NULL);
    }
    free(path);
    return ready;
}

void rxvm_jit_dispose(rxvm_jit_program *program)
{
    if (program && program->owner) {
        if (program->prebuilt) {
            void *handle = program->owner;
            *program = (rxvm_jit_program){0};
            dlclose(handle);
        } else {
            backend.api->dispose(program);
        }
    }
}

void *rxvm_jit_auto_session_create(const rxvm_auto_callbacks *callbacks)
{
    if (configured_directory("CREXX_RXVM_JIT_PREBUILT_DIR")) return NULL;
    if (pthread_once(&backend_once, load_backend) != 0 || !backend.auto_api) return NULL;
    return backend.auto_api->create_session(callbacks);
}

void rxvm_jit_auto_session_destroy(void *session)
{
    if (session && backend.auto_api) backend.auto_api->destroy_session(session);
}

int rxvm_jit_auto_compile_batch(void *session, const rxvm_auto_batch *batch,
                                rxvm_auto_fn *out_entries)
{
    if (!session || !backend.auto_api) return 0;
    return backend.auto_api->compile_batch(session, batch, out_entries);
}

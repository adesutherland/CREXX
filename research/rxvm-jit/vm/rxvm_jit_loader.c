#include "rxvm_jit_backend.h"
#include "platform.h"

#include <dlfcn.h>
#include <pthread.h>
#include <stdlib.h>
#include <string.h>

static pthread_once_t backend_once = PTHREAD_ONCE_INIT;

/* The process retains the module once accepted. An individual program
 * owns and disposes its LLJIT, but LLVM's global registries cannot race
 * with an unload or be repeatedly initialized by another execution. */
static struct {
    void *handle;
    const rxvm_jit_backend_v2 *api;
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

static int compatible(const rxvm_jit_backend_v2 *api)
{
    return api && api->region_size == sizeof(rxvm_jit_region) &&
           api->method_size == sizeof(rxvm_jit_method) &&
           api->state_size == sizeof(rxvm_jit_state) &&
           api->program_size == sizeof(rxvm_jit_program) &&
           api->general_node_size == sizeof(rxvm_jit_general_node) &&
           api->general_frame_size == sizeof(rxvm_jit_general_frame) &&
           api->compile && api->dispose;
}

static void load_backend(void)
{
    char *path = adjacent_backend();
    if (!path) return;

    int flags = RTLD_NOW | RTLD_LOCAL;
#ifdef RTLD_FIRST
    flags |= RTLD_FIRST;
#endif
    void *handle = dlopen(path, flags);
    free(path);
    if (!handle) return;

    void *symbol = dlsym(handle, RXVM_JIT_BACKEND_SYMBOL);
    if (symbol) {
        rxvm_jit_get_backend_fn get_backend;
        _Static_assert(sizeof(get_backend) == sizeof(symbol), "POSIX dlsym function pointer size");
        memcpy(&get_backend, &symbol, sizeof(get_backend));
        const rxvm_jit_backend_v2 *api = get_backend();
        if (compatible(api)) {
            backend.handle = handle;
            backend.api = api;
            return;
        }
    }
    dlclose(handle);
}

int rxvm_jit_compile(const rxvm_jit_region *region, rxvm_jit_program *program)
{
    if (!region || !program || program->owner || program->entry ||
        pthread_once(&backend_once, load_backend) != 0 || !backend.handle) {
        return 0;
    }
    return backend.api->compile(region, program);
}

void rxvm_jit_dispose(rxvm_jit_program *program)
{
    if (program && program->owner) {
        backend.api->dispose(program);
    }
}

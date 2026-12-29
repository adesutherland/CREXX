/*
 * cREXX License (MIT)
 *
 * Layer 2 Optional Dynamic RXPA Bridge (rxnano_dlopen) for rxnano.
 * Layers dlopen / LoadLibrary directly onto Layer 1's rxpa_initctx table so
 * unmodified .rxplugin shared libraries execute on POSIX/Windows hosts when
 * RXNANO_ENABLE_DLOPEN is enabled (0 bytes on watches, MCUs, or VM/370 CMS).
 */

#include <stdio.h>
#include <string.h>
#include "rxnano_internal.h"

#ifdef RXNANO_ENABLE_DLOPEN

#ifdef _WIN32
#include <windows.h>
static void *nano_os_dlopen(const char *path) { return (void *)LoadLibraryA(path); }
static void *nano_os_dlsym(void *h, const char *sym) { return (void *)GetProcAddress((HMODULE)h, sym); }
static void  nano_os_dlclose(void *h) { if (h) FreeLibrary((HMODULE)h); }
#else
#include <dlfcn.h>
static void *nano_os_dlopen(const char *path) { return dlopen(path, RTLD_NOW | RTLD_LOCAL); }
static void *nano_os_dlsym(void *h, const char *sym) { return dlsym(h, sym); }
static void  nano_os_dlclose(void *h) {
#if defined(__APPLE__) && defined(__clang__)
#if __has_feature(address_sanitizer)
    /* Match rxpa.c ASan DSO retention on macOS */
    (void)h;
    return;
#endif
#endif
    if (h) dlclose(h);
}
#endif

void rxnano_dlopen_init(rxnano_dlopen_state *st) {
    if (!st) return;
    memset(st, 0, sizeof(*st));
}

void rxnano_dlopen_add_dir(rxnano_dlopen_state *st, const char *dir) {
    if (!st || !dir || !dir[0] || st->num_dirs >= 8u) return;
    st->search_dirs[st->num_dirs++] = dir;
}

void rxnano_dlopen_close_all(rxnano_dlopen_state *st) {
    size_t i;
    if (!st) return;
    for (i = 0u; i < st->num_handles; i++) {
        nano_os_dlclose(st->handles[i]);
        st->handles[i] = NULL;
    }
    st->num_handles = 0u;
}

static void rxnano_normalize_plugin_tag(const char *raw, char *out, size_t cap) {
    const char *s1, *s2, *base;
    size_t len;
    if (!out || cap == 0u) return;
    if (!raw) { out[0] = '\0'; return; }
    s1 = strrchr(raw, '/');
    s2 = strrchr(raw, '\\');
    base = (!s1) ? (s2 ? s2 + 1 : raw) : ((!s2 || s1 > s2) ? s1 + 1 : s2 + 1);
    len = strlen(base);
    if (len > 9u && strcmp(base + len - 9u, ".rxplugin") == 0) len -= 9u;
    if (len > 2u && base[0] == 'r' && base[1] == 'x') { base += 2; len -= 2u; }
    else if (len > 3u && base[0] == 'l' && base[1] == 'i' && base[2] == 'b') { base += 3; len -= 3u; }
    if (len >= cap) len = cap - 1u;
    if (len) memcpy(out, base, len);
    out[len] = '\0';
}

static int rxnano_dlopen_bind_handle(rxnano_dlopen_state *st, rxnano_vm *vm,
                                     void *handle, const char *id_tag) {
    void (*init_fn)(rxpa_initctxptr) = (void (*)(rxpa_initctxptr))nano_os_dlsym(handle, "_initfuncs");
    rxpa_plugin_query_v2 qv2 = NULL;
    const rxpa_plugin_manifest_v2 *man_v2 = NULL;
    char norm_id[64];
    size_t i;
    if (!init_fn) {
        nano_os_dlclose(handle);
        return RXNANO_ERR_FORMAT;
    }
    qv2 = (rxpa_plugin_query_v2)nano_os_dlsym(handle, RXPA_PLUGIN_QUERY_SYMBOL_V2);
    if (qv2) {
        man_v2 = qv2();
        if (!man_v2 || man_v2->abi_version != RXPA_PLUGIN_MANIFEST_ABI_V2) {
            nano_os_dlclose(handle);
            return RXNANO_ERR_FORMAT;
        }
    }
    if (man_v2 && man_v2->plugin_id && man_v2->plugin_id[0]) {
        rxnano_normalize_plugin_tag(man_v2->plugin_id, norm_id, sizeof(norm_id));
    } else {
        rxnano_normalize_plugin_tag(id_tag, norm_id, sizeof(norm_id));
    }
    for (i = 0u; i < st->num_handles; i++) {
        if (st->handles[i] == handle ||
            (norm_id[0] && strcmp(st->loaded_ids[i], norm_id) == 0)) {
            if (st->handles[i] != handle) nano_os_dlclose(handle);
            return RXNANO_OK;
        }
    }
    if (rxnano_register_rxpa_plugin(vm, init_fn, man_v2) != RXNANO_OK) {
        nano_os_dlclose(handle);
        return RXNANO_ERR_NOMEM;
    }
    st->handles[st->num_handles] = handle;
    {
        size_t il = strlen(norm_id);
        if (il >= sizeof(st->loaded_ids[0])) il = sizeof(st->loaded_ids[0]) - 1u;
        memcpy(st->loaded_ids[st->num_handles], norm_id, il);
        st->loaded_ids[st->num_handles][il] = '\0';
    }
    st->num_handles++;
    return RXNANO_OK;
}

int rxnano_dlopen_load_file(rxnano_dlopen_state *st, rxnano_vm *vm, const char *path) {
    void *handle;
    if (!st || !vm || !path || !path[0]) return RXNANO_ERR_ARGS;
    if (st->num_handles >= RXNANO_MAX_DLOPEN_HANDLES) return RXNANO_ERR_NOMEM;
    handle = nano_os_dlopen(path);
    if (!handle) return RXNANO_ERR_LINK;
    return rxnano_dlopen_bind_handle(st, vm, handle, path);
}

int rxnano_dlopen_resolve_provider(void *ud, rxnano_vm *vm, const char *provider_id) {
    rxnano_dlopen_state *st = (rxnano_dlopen_state *)ud;
    static const char *const prefixes[4] = { "", "rx", "_", "lib" };
    char norm_req[64];
    size_t i, d, p;
    void *handle = NULL;

    if (!st || !vm || !provider_id || !provider_id[0]) return RXNANO_ERR_ARGS;
    if (strchr(provider_id, '/') || strchr(provider_id, '\\')) return RXNANO_ERR_ARGS;
    rxnano_normalize_plugin_tag(provider_id, norm_req, sizeof(norm_req));

    for (i = 0u; i < st->num_handles; i++) {
        if (strcmp(st->loaded_ids[i], provider_id) == 0 ||
            (norm_req[0] && strcmp(st->loaded_ids[i], norm_req) == 0)) {
            return RXNANO_OK;
        }
    }
    if (st->num_handles >= RXNANO_MAX_DLOPEN_HANDLES) return RXNANO_ERR_NOMEM;

    for (d = 0u; d < st->num_dirs && !handle; d++) {
        for (p = 0u; p < 4u && !handle; p++) {
            char cand[512];
            int n = snprintf(cand, sizeof(cand), "%s/%s%s.rxplugin",
                             st->search_dirs[d], prefixes[p], provider_id);
            if (n > 0 && (size_t)n < sizeof(cand)) {
                handle = nano_os_dlopen(cand);
            }
        }
    }
    /* Fallback to bare ambient search if no directory matched */
    for (p = 0u; p < 4u && !handle; p++) {
        char cand[128];
        int n = snprintf(cand, sizeof(cand), "%s%s.rxplugin", prefixes[p], provider_id);
        if (n > 0 && (size_t)n < sizeof(cand)) handle = nano_os_dlopen(cand);
    }

    if (!handle) return RXNANO_ERR_LINK;
    return rxnano_dlopen_bind_handle(st, vm, handle, provider_id);
}

#endif /* RXNANO_ENABLE_DLOPEN */

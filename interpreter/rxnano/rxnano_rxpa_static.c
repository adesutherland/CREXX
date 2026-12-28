/*
 * cREXX License (MIT)
 *
 * Static-archive RXPA bridge for librxnano.a (NFG-AC-03 / NFG-AC-04).
 * Linked into forged rxnano executables ONLY when a static RXPA provider archive
 * (e.g. librxfs_static.a, librxcstream_static.a) is present; completely omitted
 * (0 B .bss, 0 B .text) in standalone and stdlib-only rxnano executables.
 */

#include "rxnano_internal.h"
#include "rxnano_forge_rt.h"

#ifndef RXNANO_NO_LEGACY_RXPA

#define NANO_STATIC_RXPA_MAX_FUNCS     256u
#define NANO_STATIC_RXPA_MAX_MANIFESTS 32u

typedef struct nano_static_rxpa_func {
    const char  *plugin_id;
    const char  *name;
    rxpa_libfunc fn;
} nano_static_rxpa_func;

static nano_static_rxpa_func         g_static_funcs[NANO_STATIC_RXPA_MAX_FUNCS];
static size_t                        g_static_func_count = 0u;
static const rxpa_plugin_manifest_v2 *g_static_manifests[NANO_STATIC_RXPA_MAX_MANIFESTS];
static size_t                        g_static_manifest_count = 0u;

void rxpa_register_static_plugin_capability(const char *plugin_id, uint32_t capabilities) {
    (void)plugin_id;
    (void)capabilities;
}

void rxpa_register_static_plugin_manifest_v2(const rxpa_plugin_manifest_v2 *manifest) {
    if (!manifest || g_static_manifest_count >= NANO_STATIC_RXPA_MAX_MANIFESTS) return;
    g_static_manifests[g_static_manifest_count++] = manifest;
}

void rxpa_addfunc_for_plugin(const char *plugin_id, rxpa_libfunc func,
                             char *name, char *option, char *type, char *args) {
    (void)option;
    (void)type;
    (void)args;
    if (!func || !name || g_static_func_count >= NANO_STATIC_RXPA_MAX_FUNCS) return;
    g_static_funcs[g_static_func_count].plugin_id = plugin_id;
    g_static_funcs[g_static_func_count].name = name;
    g_static_funcs[g_static_func_count].fn = func;
    g_static_func_count++;
}

void rxpa_addfunc(rxpa_libfunc func, char *name, char *option, char *type, char *args) {
    rxpa_addfunc_for_plugin(NULL, func, name, option, type, args);
}

void rxpa_addclass(char *n, char *o, char *t) { (void)n; (void)o; (void)t; }
void rxpa_addinterface(char *n, char *o, char *t) { (void)n; (void)o; (void)t; }
void rxpa_addimplements(char *n, char *i) { (void)n; (void)i; }
void rxpa_addmember(char *o, char *k, char *m, char *t, char *a) {
    (void)o; (void)k; (void)m; (void)t; (void)a;
}

char *rxpa_getstring(rxpa_attribute_value av) {
    return nano_rxpa_get_initctx()->getstring(av);
}
void rxpa_setstring(rxpa_attribute_value av, const char *s) {
    nano_rxpa_get_initctx()->setstring(av, s);
}
void rxpa_setint(rxpa_attribute_value av, rxinteger val) {
    nano_rxpa_get_initctx()->setint(av, val);
}
rxinteger rxpa_getint(rxpa_attribute_value av) {
    return nano_rxpa_get_initctx()->getint(av);
}
void rxpa_setfloat(rxpa_attribute_value av, double val) {
    nano_rxpa_get_initctx()->setfloat(av, val);
}
double rxpa_getfloat(rxpa_attribute_value av) {
    return nano_rxpa_get_initctx()->getfloat(av);
}
int rxpa_setnativepayload(rxpa_attribute_value av, const void *payload, size_t length,
                          const rxpa_native_payload_ops *ops, unsigned int flags) {
    return nano_rxpa_get_initctx()->setnativepayload(av, payload, length, ops, flags);
}
void *rxpa_getnativepayload(rxpa_attribute_value av, size_t *out_len,
                            const rxpa_native_payload_ops **out_ops, unsigned int *out_flags) {
    return nano_rxpa_get_initctx()->getnativepayload(av, out_len, out_ops, out_flags);
}
int rxpa_isinitialized(rxpa_attribute_value av) {
    return nano_rxpa_get_initctx()->isinitialized(av);
}
int rxpa_callmethod(rxpa_attribute_value receiver, const char *method_descriptor,
                    rxinteger argc, rxpa_attribute_value *args,
                    rxpa_attribute_value result, rxpa_attribute_value signal) {
    return nano_rxpa_get_initctx()->callmethod(receiver, method_descriptor, argc, args, result, signal);
}
rxinteger rxpa_getnumattrs(rxpa_attribute_value av) {
    return nano_rxpa_get_initctx()->getnumattrs(av);
}
void rxpa_setnumattrs(rxpa_attribute_value av, rxinteger num) {
    nano_rxpa_get_initctx()->setnumattrs(av, num);
}
rxpa_attribute_value rxpa_getattr(rxpa_attribute_value av, rxinteger index) {
    return nano_rxpa_get_initctx()->getattr(av, index);
}
rxpa_attribute_value rxpa_insertattr(rxpa_attribute_value av, rxinteger index) {
    return nano_rxpa_get_initctx()->insertattr(av, index);
}
void rxpa_removeattr(rxpa_attribute_value av, rxinteger index) {
    nano_rxpa_get_initctx()->removeattr(av, index);
}
void rxpa_swapattrs(rxpa_attribute_value av, rxinteger i1, rxinteger i2) {
    nano_rxpa_get_initctx()->swapattrs(av, i1, i2);
}
void rxpa_setsayexit_bytes(say_exit_bytes_func fn) {
    nano_rxpa_get_initctx()->setsayexit_bytes(fn);
}
void rxpa_resetsayexit(void) {
    nano_rxpa_get_initctx()->resetsayexit();
}

static size_t s_replay_cursor = 0u;
static const char *s_replay_plugin_id = NULL;

static void replay_plugin_init_shim(rxpa_initctxptr ctx) {
    size_t i;
    for (i = 0u; i < g_static_func_count; i++) {
        const char *pid = g_static_funcs[i].plugin_id;
        if (s_replay_plugin_id && pid && strcmp(pid, s_replay_plugin_id) == 0) {
            ctx->addfunc(g_static_funcs[i].fn, (char *)(uintptr_t)g_static_funcs[i].name,
                         NULL, NULL, NULL);
        }
    }
}

int rxnano_rxpa_replay_static(rxnano_vm *vm) {
    size_t m, i;
    if (!vm) return RXNANO_ERR_ARGS;
    (void)s_replay_cursor;
    for (m = 0u; m < g_static_manifest_count; m++) {
        const rxpa_plugin_manifest_v2 *man = g_static_manifests[m];
        if (!man || !man->plugin_id) continue;
        s_replay_plugin_id = man->plugin_id;
        if (rxnano_register_rxpa_plugin(vm, replay_plugin_init_shim, man) != RXNANO_OK) {
            s_replay_plugin_id = NULL;
            return RXNANO_ERR_NOMEM;
        }
    }
    s_replay_plugin_id = NULL;

    /* Register any functions without a v2 session manifest */
    for (i = 0u; i < g_static_func_count; i++) {
        const char *pid = g_static_funcs[i].plugin_id;
        int covered = 0;
        if (pid) {
            for (m = 0u; m < g_static_manifest_count; m++) {
                if (g_static_manifests[m] && g_static_manifests[m]->plugin_id &&
                    strcmp(g_static_manifests[m]->plugin_id, pid) == 0) {
                    covered = 1;
                    break;
                }
            }
        }
        if (!covered) {
            if (rxnano_register_native(vm, g_static_funcs[i].name,
                                       g_static_funcs[i].fn) != RXNANO_OK) {
                return RXNANO_ERR_NOMEM;
            }
        }
    }
    return RXNANO_OK;
}

#else

int rxnano_rxpa_replay_static(rxnano_vm *vm) {
    (void)vm;
    return RXNANO_OK;
}

#endif /* !RXNANO_NO_LEGACY_RXPA */

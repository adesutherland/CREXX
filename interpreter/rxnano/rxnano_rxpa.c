/*
 * cREXX License (MIT)
 *
 * Layer 1 RXPA Native Plugin Support & Core Mandatory Bindings for rxnano:
 *   - Full crexxpa.h rxpa_initctx (21 callbacks) + rxpa_host_services_v1 over
 *     opaque nano_value* (zero marshaling since frame->locals is nano_value**!).
 *   - Mandatory core providers: _rxroots.collect_handles, _rxcheckpoint.{arm,pending}.
 */

#include <stdio.h>
#include "rxnano_internal.h"

int nano_set_object_type(rxnano_vm *vm, nano_value *v, const char *class_name) {
    uint16_t m;
    char norm[128];
    size_t i = 0u, out = 0u, nlen;

    if (!vm || !v || !class_name || !class_name[0]) return -1;
    nlen = strlen(class_name);
    if (class_name[0] == '.') i = 1u;
    while (i < nlen && out + 1u < sizeof(norm)) {
        if (i + 1u < nlen &&
            ((class_name[i] == '.' && class_name[i + 1u] == '.') ||
             (class_name[i] == ':' && class_name[i + 1u] == ':'))) {
            norm[out++] = '.';
            i += 2u;
        } else {
            norm[out++] = class_name[i++];
        }
    }
    norm[out] = '\0';

    for (m = 0u; m < vm->num_modules; m++) {
        rxnano_module *mod = vm->modules[m];
        uint32_t tid = 0u;
        if (mod->rxg8 && nano_rxg8_find_type_by_name(mod->rxg8, mod->rxg8_len, norm, out, &tid)) {
            const char *canon = nano_rxg8_type_name(mod->rxg8, mod->rxg8_len, tid, NULL);
            uint16_t tag_id = nano_intern_type_tag(vm, m, tid, canon);
            if (tag_id == 0u || nano_apply_type_tag(vm, v, tag_id) != RXNANO_OK) return -1;
            v->status &= ~RXFLAG_VM_OBJECT_UNINITIALIZED;
            return 0;
        }
    }
    if (strcmp(norm, "rxparse.cursor") == 0) {
        uint16_t tag_id = nano_intern_type_tag(vm, UINT16_MAX, UINT32_MAX, "rxparse.cursor");
        if (tag_id == 0u || nano_apply_type_tag(vm, v, tag_id) != RXNANO_OK) return -1;
        v->status &= ~RXFLAG_VM_OBJECT_UNINITIALIZED;
        return 0;
    }
    return -1;
}

#ifndef RXNANO_NO_LEGACY_RXPA

/* Scoped active-VM pointer strictly for active synchronous crexxpa.h C callbacks
 * whose ABI (addfunc, resetsayexit, setstring) passes no VM context pointer.
 * Kept in thread-local storage on all hosted compilers (including single-threaded
 * VM builds) and saved/restored on the C stack across nested RXPA callouts.
 * Compiled out completely when RXNANO_NO_LEGACY_RXPA is defined. */
#if defined(RXNANO_NO_TLS) || (defined(__arm__) && !defined(__linux__) && !defined(_WIN32) && !defined(__APPLE__))
#define NANO_TLS
#elif defined(_MSC_VER)
#define NANO_TLS __declspec(thread)
#elif defined(__STDC_VERSION__) && __STDC_VERSION__ >= 201112L && !defined(__STDC_NO_THREADS__)
#define NANO_TLS _Thread_local
#elif defined(__GNUC__) || defined(__clang__)
#define NANO_TLS __thread
#else
#define NANO_TLS
#endif

static NANO_TLS rxnano_vm *g_nano_active_vm = NULL;

/* --- rxpa_host_services_v1 callbacks --- */
static int nano_host_string_view(rxpa_attribute_value av, const char **data, size_t *byte_len) {
    const nano_value *v = (const nano_value *)av;
    if (!v || !data || !byte_len) return -1;
    nano_get_str_view(v, data, byte_len, NULL);
    return 0;
}

static int nano_host_string_set(rxpa_attribute_value av, const char *data, size_t byte_len) {
    rxnano_vm *vm = g_nano_active_vm;
    nano_value *v = (nano_value *)av;
    if (!vm || !v || (!data && byte_len > 0u)) return -1;
    if (!nano_utf8_validate(data ? data : "", byte_len, NULL)) return -1;
    return nano_set_str(vm, v, data ? data : "", byte_len) == RXNANO_OK ? 0 : -1;
}

static int nano_host_object_set_type(rxpa_attribute_value av, const char *class_name) {
    return nano_set_object_type(g_nano_active_vm, (nano_value *)av, class_name);
}

#endif /* !RXNANO_NO_LEGACY_RXPA */

void nano_rxpa_payload_copy(rxnano_vm *vm, const rxpa_native_payload_ops *ops,
                            nano_value *dst, const nano_value *src) {
    if (!ops || !ops->copy) return;
#ifndef RXNANO_NO_LEGACY_RXPA
    {
        rxnano_vm *prev = g_nano_active_vm;
        g_nano_active_vm = vm;
        ops->copy((void *)dst, (void *)(uintptr_t)src);
        g_nano_active_vm = prev;
    }
#else
    (void)vm;
    ops->copy((void *)dst, (void *)(uintptr_t)src);
#endif
}

void nano_rxpa_payload_finalize(rxnano_vm *vm, const rxpa_native_payload_ops *ops,
                                nano_bin *b) {
    nano_value tmp;
    if (!ops || !ops->finalize || !b) return;
    nano_val_init(&tmp);
    tmp.kind = NANO_KIND_BIN;
    tmp.u.bin = b;
#ifndef RXNANO_NO_LEGACY_RXPA
    {
        rxnano_vm *prev = g_nano_active_vm;
        g_nano_active_vm = vm;
        ops->finalize((void *)&tmp);
        g_nano_active_vm = prev;
    }
#else
    (void)vm;
    ops->finalize((void *)&tmp);
#endif
}

#ifndef RXNANO_NO_LEGACY_RXPA

static int nano_host_resource_view(rxpa_attribute_value working_dir) {
    (void)working_dir;
    return -1;
}

static const rxpa_host_services_v1 g_nano_host_services = {
    sizeof(rxpa_host_services_v1),
    RXPA_HOST_SERVICES_ABI_V1,
    nano_host_string_view,
    nano_host_object_set_type,
    nano_host_string_set,
    NULL,
    nano_host_resource_view
};

/* --- rxpa_initctx callbacks --- */
static void nano_cb_addfunc(rxpa_libfunc func, char *name, char *option, char *type, char *args) {
    rxnano_vm *vm = g_nano_active_vm;
    uint32_t caps = 0u;
    (void)option; (void)type; (void)args;
    if (!vm || !func || !name) return;
    if (vm->reg_manifest && vm->reg_manifest->procedure_capabilities) {
        caps = vm->reg_manifest->procedure_capabilities(name);
    }
    (void)rxnano_register_native_caps(
        vm,
        vm->reg_manifest ? vm->reg_manifest->plugin_id : NULL,
        name, func, caps);
}

static void nano_cb_addclass(char *n, char *o, char *t) { (void)n; (void)o; (void)t; }
static void nano_cb_addinterface(char *n, char *o, char *t) { (void)n; (void)o; (void)t; }
static void nano_cb_addimplements(char *n, char *i) { (void)n; (void)i; }
static void nano_cb_addmember(char *o, char *k, char *m, char *t, char *a) {
    (void)o; (void)k; (void)m; (void)t; (void)a;
}

static char *nano_cb_getstring(rxpa_attribute_value av) {
    rxnano_vm *vm = g_nano_active_vm;
    const nano_value *v = (const nano_value *)av;
    const char *p = "";
    size_t len = 0u;
    char dec_buf[64];
    char *heap_dec = NULL;
    rxnano_copyout_node *node;

    if (!vm || !v) return (char *)"";
    if (v->kind == NANO_KIND_STR || v->kind == NANO_KIND_CSTR) {
        nano_get_str_view(v, &p, &len, NULL);
    } else if (v->kind == NANO_KIND_INT64) {
        int n = snprintf(dec_buf, sizeof(dec_buf), "%lld", (long long)v->u.i64);
        p = dec_buf;
        len = n > 0 ? (size_t)n : 0u;
    } else if (v->kind == NANO_KIND_FLOAT64) {
        int n = snprintf(dec_buf, sizeof(dec_buf), "%.15g", v->u.f64);
        p = dec_buf;
        len = n > 0 ? (size_t)n : 0u;
    } else if (v->kind == NANO_KIND_DEC_INLINE || v->kind == NANO_KIND_DEC_HEAP) {
        nano_num_ctx def_ctx = { 9, 0, NANO_NUM_FORM_SCI, NANO_NUM_CASE_UPPER, NANO_NUM_STD_COMMON, {0,0,0} };
        const nano_num_ctx *ctx = vm->current_frame ? &vm->current_frame->num_ctx : &def_ctx;
        if (nano_dec_to_str(vm, v, ctx, dec_buf, sizeof(dec_buf), &heap_dec, &len) == RXNANO_OK) {
            p = heap_dec ? heap_dec : dec_buf;
        }
    }

    node = (rxnano_copyout_node *)nano_alloc(vm, offsetof(rxnano_copyout_node, str) + len + 1u);
    if (!node) {
        if (heap_dec) nano_free(vm, heap_dec);
        return (char *)"";
    }
    if (len) memcpy(node->str, p, len);
    node->str[len] = '\0';
    if (heap_dec) nano_free(vm, heap_dec);
    node->next = vm->copyout_head;
    vm->copyout_head = node;
    return node->str;
}

static void nano_cb_setstring(rxpa_attribute_value av, const char *s) {
    rxnano_vm *vm = g_nano_active_vm;
    nano_value *v = (nano_value *)av;
    if (!vm || !v) return;
    (void)nano_set_str(vm, v, s ? s : "", s ? strlen(s) : 0u);
    if (v == vm->rxpa_sig_slot) {
        v->meta_i16 = (int16_t)vm->rxpa_sig_code;
    }
}

static void nano_cb_setint(rxpa_attribute_value av, rxinteger val) {
    rxnano_vm *vm = g_nano_active_vm;
    nano_value *v = (nano_value *)av;
    if (!vm || !v) return;
    if (v == vm->rxpa_sig_slot) {
        vm->rxpa_sig_code = (int32_t)val;
    }
    nano_set_int(vm, v, (int64_t)val);
}

static rxinteger nano_cb_getint(rxpa_attribute_value av) {
    const nano_value *v = (const nano_value *)av;
    if (!v) return 0;
    if (v->kind == NANO_KIND_INT64) {
        return (rxinteger)v->u.i64;
    }
    if (v->kind == NANO_KIND_STR || v->kind == NANO_KIND_CSTR) {
        const char *p; size_t l;
        nano_get_str_view(v, &p, &l, NULL);
        if (l > 0u && l < 32u) {
            size_t i = 0u;
            int neg = 0;
            uint64_t acc = 0u;
            while (i < l && (p[i] == ' ' || p[i] == '\t')) i++;
            if (i < l && (p[i] == '-' || p[i] == '+')) { neg = (p[i] == '-'); i++; }
            while (i < l && p[i] >= '0' && p[i] <= '9') {
                acc = acc * 10u + (uint64_t)(p[i] - '0');
                i++;
            }
            return neg ? -(rxinteger)acc : (rxinteger)acc;
        }
    }
    return 0;
}

static void nano_cb_setfloat(rxpa_attribute_value av, double val) {
    rxnano_vm *vm = g_nano_active_vm;
    if (!vm || !av) return;
    nano_set_float(vm, (nano_value *)av, val);
}

static double nano_cb_getfloat(rxpa_attribute_value av) {
    const nano_value *v = (const nano_value *)av;
    if (!v) return 0.0;
    if (v->kind == NANO_KIND_FLOAT64) return v->u.f64;
    if (v->kind == NANO_KIND_INT64) return (double)v->u.i64;
    return nano_get_float(v);
}

static int nano_cb_setnativepayload(rxpa_attribute_value av, const void *payload,
                                    size_t length, const rxpa_native_payload_ops *ops,
                                    unsigned int flags) {
    rxnano_vm *vm = g_nano_active_vm;
    nano_value *v = (nano_value *)av;
    if (!vm || !v || (length > 0u && !payload)) return -1;
    if (nano_set_bin(vm, v, payload, length) != RXNANO_OK) return -1;
    v->u.bin->ops = ops;
    v->u.bin->payload_flags = (uint32_t)flags;
    return 0;
}

static void *nano_cb_getnativepayload(rxpa_attribute_value av, size_t *out_len,
                                      const rxpa_native_payload_ops **out_ops,
                                      unsigned int *out_flags) {
    nano_value *v = (nano_value *)av;
    nano_bin *b = NULL;
    if (out_len) *out_len = 0u;
    if (out_ops) *out_ops = NULL;
    if (out_flags) *out_flags = 0u;
    if (!v || v->kind != NANO_KIND_BIN) return NULL;
    b = v->u.bin;
    if (!b) return NULL;
    if (out_len) *out_len = (size_t)b->byte_len;
    if (out_ops) *out_ops = b->ops;
    if (out_flags) *out_flags = (unsigned int)b->payload_flags;
    return (void *)b->data;
}

static rxinteger nano_cb_getnumattrs(rxpa_attribute_value av) {
    const nano_obj *o = nano_get_obj((const nano_value *)av);
    return o ? (rxinteger)o->num_attrs : 0;
}

static void nano_cb_setnumattrs(rxpa_attribute_value av, rxinteger num) {
    rxnano_vm *vm = g_nano_active_vm;
    if (!vm || !av || num < 0) return;
    (void)nano_obj_set_num_attrs(vm, (nano_value *)av, (size_t)num);
}

static rxpa_attribute_value nano_cb_getattr(rxpa_attribute_value av, rxinteger idx0) {
    const nano_obj *o = nano_get_obj((const nano_value *)av);
    if (!o || idx0 < 0 || (uint64_t)idx0 >= (uint64_t)o->num_attrs) return NULL;
    return (rxpa_attribute_value)o->attrs[idx0];
}

static rxpa_attribute_value nano_cb_insertattr(rxpa_attribute_value av, rxinteger idx0) {
    rxnano_vm *vm = g_nano_active_vm;
    nano_obj *o;
    if (!vm || !av || idx0 < 0) return NULL;
    if (nano_obj_ins_attrs(vm, (nano_value *)av, (size_t)idx0 + 1u, 1u) != RXNANO_OK) return NULL;
    o = nano_get_obj((nano_value *)av);
    return o ? (rxpa_attribute_value)o->attrs[idx0] : NULL;
}

static void nano_cb_removeattr(rxpa_attribute_value av, rxinteger idx0) {
    rxnano_vm *vm = g_nano_active_vm;
    if (!vm || !av || idx0 < 0) return;
    (void)nano_obj_del_attrs(vm, (nano_value *)av, (size_t)idx0 + 1u, 1u);
}

static void nano_cb_swapattrs(rxpa_attribute_value av, rxinteger i1, rxinteger i2) {
    nano_obj *o = nano_get_obj((nano_value *)av);
    nano_value *tmp;
    if (!o || i1 < 0 || i2 < 0 ||
        (uint64_t)i1 >= (uint64_t)o->num_attrs ||
        (uint64_t)i2 >= (uint64_t)o->num_attrs) return;
    tmp = o->attrs[i1];
    o->attrs[i1] = o->attrs[i2];
    o->attrs[i2] = tmp;
}

static void nano_cb_setsayexit(say_exit_bytes_func fn) {
    if (g_nano_active_vm) g_nano_active_vm->say_exit = fn;
}

static void nano_cb_resetsayexit(void) {
    if (g_nano_active_vm) g_nano_active_vm->say_exit = NULL;
}

static int nano_cb_isinitialized(rxpa_attribute_value av) {
    const nano_value *v = (const nano_value *)av;
    if (!v) return 0;
    return (v->status & RXFLAG_VM_OBJECT_UNINITIALIZED) == 0u ? 1 : 0;
}

static int nano_cb_callmethod(rxpa_attribute_value receiver,
                              const char *method_descriptor,
                              rxinteger argc,
                              rxpa_attribute_value *args,
                              rxpa_attribute_value result,
                              rxpa_attribute_value signal) {
    (void)receiver; (void)method_descriptor; (void)argc; (void)args; (void)result;
    if (g_nano_active_vm && signal) {
        nano_set_int(g_nano_active_vm, (nano_value *)signal, RXSIGNAL_NOT_IMPLEMENTED);
    }
    return -1;
}

static const rxpa_initctx g_nano_rxpa_ctx = {
    nano_cb_addfunc,
    nano_cb_addclass,
    nano_cb_addinterface,
    nano_cb_addimplements,
    nano_cb_addmember,
    nano_cb_getstring,
    nano_cb_setstring,
    nano_cb_setint,
    nano_cb_getint,
    nano_cb_setfloat,
    nano_cb_getfloat,
    nano_cb_setnativepayload,
    nano_cb_getnativepayload,
    nano_cb_getnumattrs,
    nano_cb_setnumattrs,
    nano_cb_getattr,
    nano_cb_insertattr,
    nano_cb_removeattr,
    nano_cb_swapattrs,
    nano_cb_setsayexit,
    nano_cb_resetsayexit,
    nano_cb_isinitialized,
    nano_cb_callmethod
};

const rxpa_initctx *nano_rxpa_get_initctx(void) {
    return &g_nano_rxpa_ctx;
}

rxnano_vm *nano_rxpa_swap_active_vm(rxnano_vm *vm) {
    rxnano_vm *prev = g_nano_active_vm;
    g_nano_active_vm = vm;
    return prev;
}
#endif /* !RXNANO_NO_LEGACY_RXPA */

/* --- Registration & Invocation --- */
static rxnano_native_entry *nano_upsert_native_slot(rxnano_vm *vm, const char *name) {
    uint32_t i;
    size_t nlen;
    char *ncopy;
    if (!vm || !name) return NULL;
    nlen = strlen(name);
    for (i = 0u; i < vm->num_natives; i++) {
        if (strcmp(vm->natives[i].name, name) == 0) {
            return &vm->natives[i];
        }
    }
    if (vm->num_natives == vm->cap_natives) {
        uint32_t ncap = vm->cap_natives ? vm->cap_natives * 2u : 16u;
        rxnano_native_entry *ne = (rxnano_native_entry *)nano_realloc(
            vm, vm->natives,
            (size_t)vm->cap_natives * sizeof(rxnano_native_entry),
            (size_t)ncap * sizeof(rxnano_native_entry));
        if (!ne) return NULL;
        vm->natives = ne;
        vm->cap_natives = ncap;
    }
    ncopy = nano_strdup_len(vm, name, nlen);
    if (!ncopy) return NULL;
    memset(&vm->natives[vm->num_natives], 0, sizeof(rxnano_native_entry));
    vm->natives[vm->num_natives].name = ncopy;
    vm->natives[vm->num_natives].session_idx = -1;
    return &vm->natives[vm->num_natives++];
}

int rxnano_register_function(rxnano_vm *vm, const char *name, rxnano_native_fn fn) {
    rxnano_native_entry *slot;
    if (!vm || !name || !fn) return RXNANO_ERR_ARGS;
    slot = nano_upsert_native_slot(vm, name);
    if (!slot) return RXNANO_ERR_NOMEM;
    slot->direct_fn = fn;
#ifndef RXNANO_NO_LEGACY_RXPA
    slot->legacy_fn = NULL;
#endif
    slot->session_idx = -1;
    slot->proc_caps = 0u;
    return RXNANO_OK;
}

#ifndef RXNANO_NO_LEGACY_RXPA
int rxnano_register_native_caps(rxnano_vm *vm, const char *plugin_id,
                                const char *name, rxpa_libfunc fn,
                                uint32_t proc_caps) {
    rxnano_native_entry *slot;
    (void)plugin_id;
    if (!vm || !name || !fn) return RXNANO_ERR_ARGS;
    slot = nano_upsert_native_slot(vm, name);
    if (!slot) return RXNANO_ERR_NOMEM;
    slot->direct_fn = NULL;
    slot->legacy_fn = fn;
    slot->session_idx = vm->reg_session_idx;
    slot->proc_caps = proc_caps;
    return RXNANO_OK;
}

int rxnano_register_native(rxnano_vm *vm, const char *name, rxpa_libfunc fn) {
    return rxnano_register_native_caps(vm, NULL, name, fn, 0u);
}

int rxnano_register_rxpa_plugin(rxnano_vm *vm,
                                void (*init_fn)(rxpa_initctxptr),
                                const rxpa_plugin_manifest_v2 *manifest_v2) {
    rxnano_vm *prev_vm = g_nano_active_vm;
    int16_t prev_sidx;
    const rxpa_plugin_manifest_v2 *prev_man;
    int16_t sidx = -1;
    rxpa_initctx local_ctx = g_nano_rxpa_ctx;

    if (!vm || !init_fn) return RXNANO_ERR_ARGS;
    if (manifest_v2 && manifest_v2->plugin_id && manifest_v2->plugin_id[0]) {
        uint16_t k;
        for (k = 0u; k < vm->num_sessions; k++) {
            if (strcmp(vm->sessions[k].plugin_id, manifest_v2->plugin_id) == 0) {
                return RXNANO_OK;
            }
        }
    }
    prev_sidx = vm->reg_session_idx;
    prev_man = vm->reg_manifest;

    if (manifest_v2 && (manifest_v2->session_create || manifest_v2->session_create_with_host)) {
        void *sess = NULL;
        if (manifest_v2->struct_size >= offsetof(rxpa_plugin_manifest_v2, session_create_with_host) +
                                        sizeof(manifest_v2->session_create_with_host) &&
            manifest_v2->session_create_with_host) {
            sess = manifest_v2->session_create_with_host(&g_nano_host_services);
        } else if (manifest_v2->session_create) {
            sess = manifest_v2->session_create();
        }
        if (!sess) return RXNANO_ERR_NOMEM;
        if (vm->num_sessions == vm->cap_sessions) {
            uint16_t ncap = (uint16_t)(vm->cap_sessions ? vm->cap_sessions * 2u : 4u);
            rxnano_plugin_session *ns = (rxnano_plugin_session *)nano_realloc(
                vm, vm->sessions,
                (size_t)vm->cap_sessions * sizeof(rxnano_plugin_session),
                (size_t)ncap * sizeof(rxnano_plugin_session));
            if (!ns) {
                if (manifest_v2->session_destroy) manifest_v2->session_destroy(sess);
                return RXNANO_ERR_NOMEM;
            }
            vm->sessions = ns;
            vm->cap_sessions = ncap;
        }
        sidx = (int16_t)vm->num_sessions++;
        memset(&vm->sessions[sidx], 0, sizeof(rxnano_plugin_session));
        if (manifest_v2->plugin_id) {
            size_t il = strlen(manifest_v2->plugin_id);
            if (il >= sizeof(vm->sessions[sidx].plugin_id)) il = sizeof(vm->sessions[sidx].plugin_id) - 1u;
            memcpy(vm->sessions[sidx].plugin_id, manifest_v2->plugin_id, il);
        }
        vm->sessions[sidx].manifest = *manifest_v2;
        vm->sessions[sidx].session_ptr = sess;
        vm->sessions[sidx].has_v2 = 1u;
    }

    g_nano_active_vm = vm;
    vm->reg_session_idx = sidx;
    vm->reg_manifest = manifest_v2;
    init_fn(&local_ctx);
    g_nano_active_vm = prev_vm;
    vm->reg_session_idx = prev_sidx;
    vm->reg_manifest = prev_man;
    return RXNANO_OK;
}
#endif /* !RXNANO_NO_LEGACY_RXPA */

void nano_rxpa_set_signal(rxnano_vm *vm, nano_value *sig, int code, const char *msg) {
    if (!vm || !sig) return;
    nano_val_reset_whole(vm, sig);
    if (code <= 0) return;
    if (msg && msg[0]) {
        (void)nano_set_str(vm, sig, msg, strlen(msg));
        sig->meta_i16 = (int16_t)code;
    } else {
        nano_set_int(vm, sig, (int64_t)code);
    }
}

int nano_rxpa_sig_code(const nano_value *sig) {
    if (!sig) return 0;
    if (sig->kind == NANO_KIND_INT64) return (int)sig->u.i64;
    if ((sig->kind == NANO_KIND_STR || sig->kind == NANO_KIND_CSTR) &&
        !(sig->status & NANO_PRIV_TYPED)) {
        return (int)sig->meta_i16;
    }
    return 0;
}

int nano_rxpa_invoke(rxnano_vm *vm, uint32_t native_idx, int argc,
                     nano_value **argv, nano_value *ret, nano_value *sig) {
    const rxnano_native_entry *ent;
    if (!vm || native_idx >= vm->num_natives) return RXNANO_ERR_LINK;
    ent = &vm->natives[native_idx];
    if (ent->direct_fn) {
        ent->direct_fn(vm, argc, argv, ret, sig);
        return RXNANO_OK;
    }
#ifndef RXNANO_NO_LEGACY_RXPA
    if (ent->legacy_fn) {
        rxnano_vm *prev_vm = g_nano_active_vm;
        rxnano_copyout_node *saved_copyout = vm->copyout_head;
        nano_value *prev_sig_slot = vm->rxpa_sig_slot;
        int32_t prev_sig_code = vm->rxpa_sig_code;
        void *prev_cookie = NULL;
        int entered_session = 0;

        vm->copyout_head = NULL;
        vm->rxpa_sig_slot = sig;
        vm->rxpa_sig_code = 0;
        g_nano_active_vm = vm;

        if (ent->session_idx >= 0 && (uint16_t)ent->session_idx < vm->num_sessions) {
            rxnano_plugin_session *ps = &vm->sessions[ent->session_idx];
            if (ps->has_v2 && ps->manifest.session_enter) {
                if (ps->manifest.session_enter(ps->session_ptr, ent->proc_caps, &prev_cookie) != 0) {
                    nano_rxpa_set_signal(vm, sig, RXSIGNAL_FAILURE, "RXPA plugin session_enter failed");
                    vm->rxpa_sig_slot = prev_sig_slot;
                    vm->rxpa_sig_code = prev_sig_code;
                    g_nano_active_vm = prev_vm;
                    vm->copyout_head = saved_copyout;
                    return RXNANO_OK;
                }
                entered_session = 1;
            }
        }

        ent->legacy_fn((rxinteger)argc, (rxpa_attribute_value *)argv,
                       (rxpa_attribute_value)ret, (rxpa_attribute_value)sig);

        if (entered_session) {
            rxnano_plugin_session *ps = &vm->sessions[ent->session_idx];
            if (ps->manifest.session_leave) ps->manifest.session_leave(prev_cookie);
        }

        while (vm->copyout_head) {
            rxnano_copyout_node *nxt = vm->copyout_head->next;
            nano_free(vm, vm->copyout_head);
            vm->copyout_head = nxt;
        }
        vm->copyout_head = saved_copyout;
        vm->rxpa_sig_slot = prev_sig_slot;
        vm->rxpa_sig_code = prev_sig_code;
        g_nano_active_vm = prev_vm;
        return RXNANO_OK;
    }
#endif
    return RXNANO_ERR_LINK;
}

void nano_rxpa_destroy_sessions(rxnano_vm *vm) {
#ifndef RXNANO_NO_LEGACY_RXPA
    uint16_t i;
    if (!vm || !vm->sessions) return;
    for (i = 0u; i < vm->num_sessions; i++) {
        if (vm->sessions[i].has_v2 && vm->sessions[i].session_ptr &&
            vm->sessions[i].manifest.session_destroy) {
            vm->sessions[i].manifest.session_destroy(vm->sessions[i].session_ptr);
            vm->sessions[i].session_ptr = NULL;
        }
    }
#else
    (void)vm;
#endif
}

/* =========================================================================
 * Built-in Mandatory Core Bindings (_rxroots & _rxcheckpoint, RFAM-AC-03)
 * ========================================================================= */
static void nano_scan_val_roots(const nano_value *v, int64_t *handles,
                                size_t *io_cnt, size_t max_cap,
                                const nano_value **seen, size_t *io_seen, size_t seen_cap,
                                int depth) {
    size_t s;
    const nano_obj *o;
    if (!v || (v->status & RXFLAG_VM_OBJECT_UNINITIALIZED) || depth > 16) return;
    for (s = 0u; s < *io_seen; s++) {
        if (seen[s] == v) return;
    }
    if (*io_seen < seen_cap) seen[(*io_seen)++] = v;

    if ((v->status & RXFLAG_HEAP_HANDLE) && v->kind == NANO_KIND_INT64) {
        int64_t hid = v->u.i64;
        if (hid > 0) {
            int dup_id = 0;
            for (s = 0u; s < *io_cnt; s++) {
                if (handles[s] == hid) { dup_id = 1; break; }
            }
            if (!dup_id && *io_cnt < max_cap) handles[(*io_cnt)++] = hid;
        }
    }
    o = nano_get_obj(v);
    if (o && o->attrs) {
        uint32_t k;
        for (k = 0u; k < o->num_attrs; k++) {
            nano_scan_val_roots(o->attrs[k], handles, io_cnt, max_cap,
                                seen, io_seen, seen_cap, depth + 1);
        }
    } else if (v->kind == NANO_KIND_STEM && v->u.stem) {
        uint32_t k;
        nano_scan_val_roots(&v->u.stem->def_val, handles, io_cnt, max_cap,
                            seen, io_seen, seen_cap, depth + 1);
        for (k = 0u; k < v->u.stem->count; k++) {
            nano_scan_val_roots(&v->u.stem->entries[k].val, handles, io_cnt, max_cap,
                                seen, io_seen, seen_cap, depth + 1);
        }
    }
}

static void nano_scan_frame_roots(nano_frame *top, int64_t *handles,
                                  size_t *io_cnt, size_t max_cap,
                                  const nano_value **seen, size_t *io_seen, size_t seen_cap) {
    nano_frame *f;
    for (f = top; f != NULL; f = f->parent) {
        uint16_t r;
        uint16_t limit = (uint16_t)(f->num_locals + f->num_globals + 1u + f->argc);
        if (limit > f->total_regs) limit = f->total_regs;
        for (r = 0u; r < limit; r++) {
            nano_scan_val_roots(f->locals[r], handles, io_cnt, max_cap,
                                seen, io_seen, seen_cap, 0);
        }
    }
}

typedef struct nano_forge_root_scan_ctx {
    int64_t          *handles;
    size_t           *io_cnt;
    size_t            max_cap;
    const nano_value **seen;
    size_t           *io_seen;
    size_t            seen_cap;
} nano_forge_root_scan_ctx;

static void nano_visit_forge_root_cb(const nano_value *v, void *ud) {
    nano_forge_root_scan_ctx *sc = (nano_forge_root_scan_ctx *)ud;
    nano_scan_val_roots(v, sc->handles, sc->io_cnt, sc->max_cap,
                        sc->seen, sc->io_seen, sc->seen_cap, 0);
}

static void nano_core_collect_handles(rxnano_vm *vm, int argc, nano_value **argv,
                                      nano_value *ret, nano_value *sig) {
    nano_value *out_v = (argc >= 1 && argv) ? argv[0] : NULL;
    int64_t stk_ids[128];
    const nano_value *stk_seen[256];
    size_t cnt = 0u, seen_cnt = 0u;
    nano_bin *nb;
    size_t i;

    if (!vm || !out_v) return;
    if (vm->heap_handles_used) {
        nano_fiber *fib;
        nano_scan_frame_roots(vm->current_frame, stk_ids, &cnt, 128u, stk_seen, &seen_cnt, 256u);
        for (fib = vm->all_fibers; fib != NULL; fib = fib->next_all) {
            if (fib != vm->active_fiber && fib->state != NANO_FIBER_DONE) {
                nano_scan_frame_roots(fib->top_frame, stk_ids, &cnt, 128u, stk_seen, &seen_cnt, 256u);
            }
        }
        if (vm->forge_scan_roots) {
            nano_forge_root_scan_ctx sc;
            sc.handles = stk_ids;
            sc.io_cnt = &cnt;
            sc.max_cap = 128u;
            sc.seen = stk_seen;
            sc.io_seen = &seen_cnt;
            sc.seen_cap = 256u;
            vm->forge_scan_roots(vm, nano_visit_forge_root_cb, &sc);
        }
    }
    nb = nano_ensure_writable_bin(vm, out_v, cnt * 8u);
    if (!nb) {
        nano_set_int(vm, sig, RXSIGNAL_FAILURE);
        return;
    }
    nb->byte_len = (uint32_t)(cnt * 8u);
    for (i = 0u; i < cnt; i++) {
        nano_write_le64(nb->data + i * 8u, (uint64_t)stk_ids[i]);
    }
    nano_set_int(vm, ret, (int64_t)cnt);
}

static void nano_core_checkpoint_arm(rxnano_vm *vm, int argc, nano_value **argv,
                                     nano_value *ret, nano_value *sig) {
    const char *sym = "";
    size_t slen = 0u;
    uint32_t h = 0u;
    uint16_t m;
    (void)sig;

    if (!vm) return;
    if (argc >= 1 && argv && argv[0]) {
        nano_get_str_view(argv[0], &sym, &slen, NULL);
    }
    if (slen == 0u) {
        vm->checkpoint_armed = 0u;
        vm->checkpoint_proc_handle = 0u;
        if (vm->forge_on_checkpoint) vm->forge_on_checkpoint(vm->forge_rt_ptr, 0);
        nano_set_int(vm, ret, 0);
        return;
    }

    /* Resolve target procedure handle across exported & module-local procedures */
    for (m = 0u; m < vm->num_modules && h == 0u; m++) {
        rxnano_module *mod = vm->modules[m];
        uint32_t p;
        for (p = 0u; p < mod->num_procs; p++) {
            const rxnano_proc_desc *pd = &mod->procs[p];
            if (pd->flags & NANO_PROC_FLG_IMPORTED) continue;
            if (pd->expose_off != UINT32_MAX) {
                const char *es = (const char *)(mod->ro_blob + pd->expose_off);
                if (strlen(es) == slen && memcmp(es, sym, slen) == 0) {
                    h = NANO_MAKE_BC_HANDLE(m, p);
                    break;
                }
            }
            {
                const char *ns = (const char *)(mod->ro_blob + pd->name_off);
                if (strlen(ns) == slen && memcmp(ns, sym, slen) == 0) {
                    h = NANO_MAKE_BC_HANDLE(m, p);
                    break;
                }
            }
        }
    }
    if (h == 0u) {
        nano_set_int(vm, ret, -1);
        return;
    }
    vm->checkpoint_proc_handle = h;
    vm->checkpoint_armed = 1u;
    if (vm->forge_on_checkpoint) vm->forge_on_checkpoint(vm->forge_rt_ptr, 1);
    nano_set_int(vm, ret, 1);
}

static void nano_core_checkpoint_pending(rxnano_vm *vm, int argc, nano_value **argv,
                                         nano_value *ret, nano_value *sig) {
    (void)argc; (void)argv; (void)sig;
    if (!vm) return;
    nano_set_int(vm, ret, vm->checkpoint_armed ? 1 : 0);
}

int nano_rxpa_register_core_bindings(rxnano_vm *vm) {
    if (rxnano_register_function(vm, "_rxroots.collect_handles", nano_core_collect_handles) != RXNANO_OK ||
        rxnano_register_function(vm, "_rxcheckpoint.arm", nano_core_checkpoint_arm) != RXNANO_OK ||
        rxnano_register_function(vm, "_rxcheckpoint.pending", nano_core_checkpoint_pending) != RXNANO_OK) {
        return RXNANO_ERR_NOMEM;
    }
#ifndef RXNANO_NO_LEGACY_RXPA
    if (nano_rxpa_register_parse_cursor(vm) != RXNANO_OK) return RXNANO_ERR_NOMEM;
#endif
    return RXNANO_OK;
}

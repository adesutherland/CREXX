/* cREXX License (MIT). Checked, owned ordinary bytecode/RXPA invocation.
 * DECL_ONLY exports the same declarations used by runtime registration. */
#ifndef DECL_ONLY
#define rxpa_getnativepayload rxvm_getnativepayload
#define rxpa_setnativepayload rxvm_setnativepayload
#define rxpa_isinitialized rxvm_isinitialized
#define rxpa_setint rxvm_setint
#define rxpa_setstring rxvm_setstring
#define rxpa_addfunc_for_plugin rxvm_addfunc_for_plugin
#define rxpa_addclass rxvm_addclass
#define rxpa_addmember rxvm_addmember
#define rxpa_register_static_plugin_manifest_v2 rxvm_register_static_plugin_manifest_v2
#endif
#ifndef PLUGIN_ID
#define PLUGIN_ID rxinvoke
#endif
#include "../rxpa/crexxpa.h"
#include "rxvminvoke.h"

#ifdef DECL_ONLY
const char rxvm_invoke_provider_id[] = RXPA_STRINGIFY(PLUGIN_ID);
#define INV_CLASS(owner) { RXVM_INVOKE_BIND_CLASS, owner, 0, 0, ".unknown", 0 },
#define INV_FACTORY(fn, owner, type, args) \
    { RXVM_INVOKE_BIND_MEMBER, owner, "factory", "*", type, args }, \
    { RXVM_INVOKE_BIND_FUNCTION, owner ".\xc2\xa7" "factory", 0, 0, type, args },
#define INV_METHOD(fn, owner, member, type, args) \
    { RXVM_INVOKE_BIND_MEMBER, owner, "method", member, type, args }, \
    { RXVM_INVOKE_BIND_FUNCTION, owner "." member, 0, 0, type, args },
#define INV_FUNCTION(fn, name, type, args) \
    { RXVM_INVOKE_BIND_FUNCTION, name, 0, 0, type, args },
const rxvm_invoke_binding rxvm_invoke_bindings[] = {
#else
#include "rxvmintp.h"
#include "rxvmvars.h"
#include "rxvmlinkindex.h"
#include "rxcontract.h"
#include <stdlib.h>
#include <string.h>
#if defined(CREXX_VM_SINGLE_THREADED)
#define INV_LOCAL
#elif defined(_WIN32)
#include <windows.h>
#if defined(_MSC_VER)
#define INV_LOCAL __declspec(thread)
#else
#define INV_LOCAL __thread
#endif
#else
#include <pthread.h>
#define INV_LOCAL __thread
#endif

typedef enum scalar_kind {
    INV_ABSENT, INV_INT, INV_BOOLEAN, INV_FLOAT, INV_DECIMAL,
    INV_STRING, INV_BINARY, INV_NOMINAL, INV_ARRAY, INV_VOID
} scalar_kind;
typedef enum invocation_state {
    INV_SEALED, INV_RUNNING, INV_COMPLETE, INV_FAILED, INV_DISCARDED
} invocation_state;
typedef enum resource_kind { INV_CELL, INV_CATALOGUE, INV_BINDING, INV_REQUEST } resource_kind;
typedef struct invoke_session {
    const rxpa_host_services_v1 *host;
    rxvm_context *context;
    size_t refs;
    unsigned char closed;
} invoke_session;
typedef struct invoke_resource {
    invoke_session *session;
    size_t refs;
    resource_kind kind;
} invoke_resource;
typedef struct invoke_scalar {
    invoke_resource base;
    scalar_kind kind;
    value payload;
    char *nominal;
} invoke_scalar;
typedef struct invoke_target {
    proc_runtime *procedure;
    rx_contract_callable contract;
    char *owner;
    char *owner_wire;
    char *descriptor;
    unsigned char is_interface_method;
} invoke_target;
typedef struct invoke_catalogue {
    invoke_resource base;
    uint64_t generation;
    size_t count;
    invoke_target *targets;
} invoke_catalogue;
typedef struct invoke_binding {
    invoke_resource base;
    invoke_catalogue *catalogue;
    size_t ordinal;
} invoke_binding;
struct rxvm_invocation {
    invoke_resource base;
    invoke_binding *binding;
    proc_runtime *procedure;
    invocation_state state;
    size_t extent, count, completion_budget;
    int64_t origin_module, origin_address;
    unsigned char *presence;
    value *cells;
    value **arguments;
    value result, event;
    scalar_kind result_kind;
};
static INV_LOCAL invoke_session *current;
static const char *const scalar_names[] = {
    "absent", "int", "boolean", "float", "decimal", "string", "binary", "nominal", "array", "void"
};
static const char *const state_names[] = {"sealed", "running", "complete", "failed", "discarded"};

static void release_resource(invoke_resource *);
static void copy_resource(void *, void *);
static void finalize_resource(void *);
static const rxpa_native_payload_ops resource_ops = {"rxinvoke.owned", copy_resource, finalize_resource};
static void *old_session(void) { return NULL; }
static void *create_session(const rxpa_host_services_v1 *host) {
    invoke_session *session;
    rxvm_context *context = rxvm_active_context_current();
    if (!context || !rxpa_host_has_object_set_type(host) || !rxpa_host_has_string_view(host)) return NULL;
    session = calloc(1, sizeof(*session));
    if (session) { session->host = host; session->context = context; session->refs = 1; }
    return session;
}
static void release_session(invoke_session *session) {
    if (session && !--session->refs) free(session);
}
static void destroy_session(void *opaque) {
    invoke_session *session = opaque;
    if (session) session->closed = 1;
    release_session(session);
}
static int enter_session(void *session, uint32_t capabilities, void **previous) {
    (void)capabilities;
    *previous = current; current = session; return 0;
}
static void leave_session(void *previous) { current = previous; }
static uint32_t capabilities(const char *name) {
    return name ? RXPA_PROCEDURE_CAP_SESSION_AFFINE : 0;
}
#undef INITIALIZER
#define INITIALIZER(fn) static void fn(void) {
RXPA_PLUGIN_SESSION_WITH_HOST(old_session, destroy_session, enter_session,
                             leave_session, capabilities, create_session)
static invoke_resource *resource(void *handle) {
    size_t length;
    const rxpa_native_payload_ops *ops;
    invoke_resource *owner = NULL;
    void *data = get_native_payload(handle, &length, &ops, NULL);
    if (data && length == sizeof(owner) && ops == (const rxvm_native_payload_ops *)&resource_ops)
        memcpy(&owner, data, length);
    return owner;
}
static int valid(invoke_resource *owner, resource_kind kind) {
    return owner && owner->kind == kind && current && owner->session == current &&
           !current->closed && current->context == rxvm_active_context_current();
}
static void initialize(invoke_resource *owner, resource_kind kind) {
    owner->session = current; owner->refs = 1; owner->kind = kind; ++current->refs;
}
static void clear_window(rxvm_invocation *request) {
    size_t i;
    /* Revoke every window location before releasing any cell/payload owner. */
    for (i = 0; i < request->count; ++i) release_value_reference_lifetime(&request->cells[i]);
    for (i = 0; i < request->count; ++i) clear_value(&request->cells[i]);
    free(request->cells); free(request->arguments);
    request->cells = NULL; request->arguments = NULL; request->count = 0;
}
static void release_resource(invoke_resource *owner) {
    size_t i;
    if (!owner || --owner->refs) return;
    switch (owner->kind) {
    case INV_CELL: {
        invoke_scalar *cell = (invoke_scalar *)owner;
        clear_value(&cell->payload); free(cell->nominal); break;
    }
    case INV_CATALOGUE: {
        invoke_catalogue *catalogue = (invoke_catalogue *)owner;
        for (i = 0; i < catalogue->count; ++i) {
            rx_contract_callable_free(&catalogue->targets[i].contract);
            free(catalogue->targets[i].owner);
            free(catalogue->targets[i].owner_wire);
            free(catalogue->targets[i].descriptor);
        }
        free(catalogue->targets); break;
    }
    case INV_BINDING:
        release_resource(&((invoke_binding *)owner)->catalogue->base); break;
    case INV_REQUEST: {
        rxvm_invocation *request = (rxvm_invocation *)owner;
        clear_window(request); free(request->presence);
        clear_value(&request->result); clear_value(&request->event);
        release_resource(&request->binding->base); break;
    }
    }
    release_session(owner->session); free(owner);
}
static void copy_resource(void *destination, void *source) {
    invoke_resource *owner = resource(source);
    if (!owner) return;
    ++owner->refs;
    if (SETNATIVEPAYLOAD(destination, &owner, sizeof(owner), &resource_ops, 0)) release_resource(owner);
}
static void finalize_resource(void *handle) { release_resource(resource(handle)); }
static int publish(void *destination, invoke_resource *owner, const char *type) {
    if (!destination || SETNATIVEPAYLOAD(destination, &owner, sizeof(owner), &resource_ops, 0)) {
        release_resource(owner); return -1;
    }
    if (SETOBJECTTYPE(current->host, destination, type)) {
        (void)SETNATIVEPAYLOAD(destination, NULL, 0, NULL, 0); return -1;
    }
    return 0;
}
static char *exact_text(value *v) {
    const char *text;
    size_t length;
    char *result;
    if (!v || !current || current->host->string_view(v, &text, &length) ||
        length == SIZE_MAX || memchr(text, 0, length)) return NULL;
    result = malloc(length + 1);
    if (result) { memcpy(result, text, length); result[length] = 0; }
    return result;
}
static char *wire_to_runtime_name(const char *wire) {
    const char *source;
    char *name, *dest;
    if (!wire || wire[0] != '.' || !wire[1]) return NULL;
    name = malloc(strlen(wire) + 1);
    if (!name) return NULL;
    dest = name; source = wire + 1;
    while (*source) {
        *dest++ = *source++;
        if (source[-1] == '.' && *source == '.') ++source;
    }
    *dest = 0;
    return name;
}
static char *runtime_to_wire_name(const char *runtime, size_t len) {
    size_t i, dots = 0;
    char *wire, *dest;
    if (!runtime || !len) return NULL;
    for (i = 0; i < len; ++i) if (runtime[i] == '.') ++dots;
    wire = malloc(1 + len + dots + 1);
    if (!wire) return NULL;
    dest = wire; *dest++ = '.';
    for (i = 0; i < len; ++i) {
        *dest++ = runtime[i];
        if (runtime[i] == '.') *dest++ = '.';
    }
    *dest = 0;
    return wire;
}
static char *normalize_owner_name(const char *owner) {
    char *copy;
    if (!owner || !*owner) return NULL;
    if (owner[0] == '.') return wire_to_runtime_name(owner);
    copy = malloc(strlen(owner) + 1);
    if (copy) strcpy(copy, owner);
    return copy;
}
static char *format_contract_type(const rx_contract_type *t) {
    size_t i, total;
    char *buf, *p;
    if (!t || !t->name) return NULL;
    if (!t->dimensions && !t->referent) {
        buf = malloc(strlen(t->name) + 1);
        if (buf) strcpy(buf, t->name);
        return buf;
    }
    if (t->referent) return NULL;
    total = strlen(t->name) + 3;
    for (i = 0; i < t->dimensions; ++i) {
        total += (t->ranges[i].lower ? strlen(t->ranges[i].lower) + 4 : 0) +
                 (t->ranges[i].upper ? strlen(t->ranges[i].upper) : 1) + 2;
    }
    buf = malloc(total);
    if (!buf) return NULL;
    p = buf;
    memcpy(p, t->name, strlen(t->name)); p += strlen(t->name);
    *p++ = '[';
    for (i = 0; i < t->dimensions; ++i) {
        if (i) *p++ = ',';
        if (t->ranges[i].lower) {
            size_t ln = strlen(t->ranges[i].lower);
            memcpy(p, t->ranges[i].lower, ln); p += ln;
            memcpy(p, " to ", 4); p += 4;
            if (t->ranges[i].upper) {
                size_t un = strlen(t->ranges[i].upper);
                memcpy(p, t->ranges[i].upper, un); p += un;
            } else *p++ = '*';
        } else if (t->ranges[i].upper) {
            size_t un = strlen(t->ranges[i].upper);
            memcpy(p, t->ranges[i].upper, un); p += un;
        } else *p++ = '*';
    }
    *p++ = ']'; *p = 0;
    return buf;
}
static int same_type(const rx_contract_type *a, const rx_contract_type *b) {
    size_t i;
    if (!a->name || !b->name || strcmp(a->name, b->name) || a->dimensions != b->dimensions || !!a->referent != !!b->referent) return 0;
    if (a->referent && !same_type(a->referent, b->referent)) return 0;
    for (i = 0; i < a->dimensions; ++i) {
        if (!!a->ranges[i].lower != !!b->ranges[i].lower || !!a->ranges[i].upper != !!b->ranges[i].upper) return 0;
        if (a->ranges[i].lower && strcmp(a->ranges[i].lower, b->ranges[i].lower)) return 0;
        if (a->ranges[i].upper && strcmp(a->ranges[i].upper, b->ranges[i].upper)) return 0;
    }
    return 1;
}
static int same_contract(const rx_contract_callable *a, const rx_contract_callable *b) {
    size_t i;
    if (a->task || b->task || a->kind != b->kind || strcmp(a->name,b->name) ||
        !same_type(&a->result, &b->result) || a->arg_count != b->arg_count) return 0;
    for (i = 0; i < a->arg_count; ++i) {
        const rx_contract_arg *x = &a->args[i], *y = &b->args[i];
        if (strcmp(x->name,y->name) || !same_type(&x->type,&y->type) || x->by_reference != y->by_reference ||
            x->optional != y->optional || x->vararg != y->vararg || x->default_kind != y->default_kind ||
            !!x->default_literal != !!y->default_literal ||
            (x->default_literal && strcmp(x->default_literal,y->default_literal))) return 0;
    }
    return 1;
}
static scalar_kind type_kind(const rx_contract_type *type) {
    if (!type || !type->name || type->referent) return INV_ABSENT;
    if (type->dimensions) {
        if (!strcmp(type->name, ".void") || !strcmp(type->name, ".unknown")) return INV_ABSENT;
        return INV_ARRAY;
    }
    if (!strcmp(type->name,".int")) return INV_INT;
    if (!strcmp(type->name,".boolean")) return INV_BOOLEAN;
    if (!strcmp(type->name,".float")) return INV_FLOAT;
    if (!strcmp(type->name,".decimal")) return INV_DECIMAL;
    if (!strcmp(type->name,".string")) return INV_STRING;
    if (!strcmp(type->name,".binary")) return INV_BINARY;
    if (!strcmp(type->name,".void")) return INV_VOID;
    if (!strcmp(type->name,".unknown")) return INV_ABSENT;
    return INV_NOMINAL;
}
static int object_matches(value *v, const char *type) {
    char *name;
    size_t len;
    int result;
    rxvm_context *ctx;
    const struct RxGraphTypeRef *vtype = rxvm_value_object_type(v);
    if (!v || !vtype || (v->status.all_type_flags & RXFLAG_VM_OBJECT_UNINITIALIZED) ||
        !type || type[0] != '.') return 0;
    if (!strcmp(type, ".object")) return 1;
    name = wire_to_runtime_name(type);
    if (!name) return 0;
    len = strlen(name);
    ctx = current ? current->context : rxvm_active_context_current();
    result = (vtype->name_length == len && !memcmp(vtype->name, name, len)) ||
             (ctx && rxvm_link_index_class_implements(ctx, 0,
                      vtype->name, vtype->name_length, name, len));
    free(name);
    return result;
}
static int array_type_compatible(const rx_contract_type *actual, const rx_contract_type *formal) {
    size_t i;
    char *act_name, *frm_name;
    int ok;
    rxvm_context *ctx;
    if (!actual || !formal || actual->referent || formal->referent ||
        !actual->dimensions || actual->dimensions != formal->dimensions) return 0;
    for (i = 0; i < actual->dimensions; ++i) {
        if (!!actual->ranges[i].lower != !!formal->ranges[i].lower) return 0;
        if (actual->ranges[i].lower && strcmp(actual->ranges[i].lower, formal->ranges[i].lower)) return 0;
        if (formal->ranges[i].upper &&
            (!actual->ranges[i].upper || strcmp(actual->ranges[i].upper, formal->ranges[i].upper))) return 0;
    }
    if (!strcmp(actual->name, formal->name)) return 1;
    if (!strcmp(formal->name, ".object")) {
        rx_contract_type elem = { actual->name, NULL, NULL, 0 };
        return type_kind(&elem) == INV_NOMINAL;
    }
    act_name = wire_to_runtime_name(actual->name);
    frm_name = wire_to_runtime_name(formal->name);
    ctx = current ? current->context : rxvm_active_context_current();
    ok = act_name && frm_name && ctx &&
         rxvm_link_index_class_implements(ctx, 0,
                 act_name, strlen(act_name), frm_name, strlen(frm_name));
    free(act_name); free(frm_name);
    return ok;
}
static int dimension_max_elements(const rx_contract_range *range, size_t *max_out) {
    long long low = 1, high;
    char *end = NULL;
    if (!range || !range->upper) { *max_out = SIZE_MAX; return 1; }
    if (range->lower) {
        low = strtoll(range->lower, &end, 10);
        if (!end || *end) return 0;
    }
    high = strtoll(range->upper, &end, 10);
    if (!end || *end || high < low) return 0;
    if ((unsigned long long)(high - low) >= (unsigned long long)SIZE_MAX) return 0;
    *max_out = (size_t)(high - low + 1);
    return 1;
}
static int array_value_matches(value *v, const rx_contract_type *type, unsigned depth) {
    size_t i, cap = SIZE_MAX, nattrs;
    rx_contract_type sub;
    scalar_kind ek;
    if (!v || depth > 128 || rxvm_reference_value_payload(v) || !type || !type->dimensions) return 0;
    nattrs = rxvm_num_attrs(v);
    if (!dimension_max_elements(&type->ranges[0], &cap) || nattrs > cap) return 0;
    sub.name = type->name;
    sub.referent = NULL;
    sub.dimensions = type->dimensions - 1;
    sub.ranges = sub.dimensions ? type->ranges + 1 : NULL;
    ek = type_kind(&sub);
    if (ek == INV_ABSENT || ek == INV_VOID) return 0;
    for (i = 0; i < nattrs; ++i) {
        value *el = rxvm_attr_at(v, i);
        if (!el || rxvm_reference_value_payload(el)) return 0;
        if (ek == INV_ARRAY) {
            if (!array_value_matches(el, &sub, depth + 1)) return 0;
        } else if (ek == INV_BOOLEAN) {
            rxinteger iv = rxvm_get_int(el);
            if (iv != 0 && iv != 1) return 0;
        } else if (ek == INV_BINARY) {
            if (rxvm_value_native_ops(el)) return 0;
        } else if (ek == INV_NOMINAL) {
            /* Unassigned array slots hold uninitialized objects; populated slots must match sub.name. */
            if (rxvm_value_object_type(el) && !(el->status.all_type_flags & RXFLAG_VM_OBJECT_UNINITIALIZED) &&
                !object_matches(el, sub.name)) return 0;
        }
    }
    return 1;
}
/* Bound the deep copy and reject reference-valued descendants before copying.
 * Native nominal payload identity remains with its registered copy owner. */
static int value_cost(value *v, size_t *remaining, unsigned depth) {
    size_t i, cost = sizeof(value), slen, blen, nattrs;
    if (!v || depth > 128 || rxvm_reference_value_payload(v)) return 0;
    slen = rxvm_str_len(v);
    if (slen > SIZE_MAX - cost) return 0;
    cost += slen;
    blen = rxvm_bin_len(v);
    if (blen > SIZE_MAX - cost) return 0;
    cost += blen;
    if (rxvm_value_decimal_length(v) > SIZE_MAX - cost) return 0;
    cost += rxvm_value_decimal_length(v);
    if (cost > *remaining) return 0;
    *remaining -= cost;
    nattrs = rxvm_num_attrs(v);
    for (i = 0; i < nattrs; ++i) if (!value_cost(rxvm_attr_at(v, i), remaining, depth + 1)) return 0;
    return 1;
}
static int contract_admitted_kind(const rx_contract_callable *contract, rx_contract_callable_kind expected_kind) {
    size_t i;
    if (contract->kind != expected_kind || contract->task || type_kind(&contract->result) == INV_ABSENT) return 0;
    if (expected_kind == RX_CONTRACT_FACTORY && type_kind(&contract->result) != INV_NOMINAL) return 0;
    for (i = 0; i < contract->arg_count; ++i) {
        const rx_contract_arg *arg = &contract->args[i];
        rx_contract_type item = arg->type;
        if (arg->vararg) {
            if (i + 1 != contract->arg_count || arg->type.dimensions) return 0;
            item.dimensions = 0; item.ranges = NULL;
        }
        if (type_kind(&item) == INV_ABSENT || type_kind(&item) == INV_VOID) return 0;
    }
    return 1;
}
static int populate_catalogue_entry(invoke_target *target, rxinteger raw_kind,
                                    const char *raw_owner, const char *name,
                                    const char *result, const char *args,
                                    const char *provider, int allow_members) {
    module *mod = NULL;
    meta_func_constant *meta;
    rx_contract_callable actual = {0};
    rx_contract_error error;
    rx_contract_callable_kind ckind;
    const char *actual_name = NULL, *actual_result = NULL, *actual_args = NULL;
    char *full_name = NULL;
    static const char factory_prefix[] = "\xc2\xa7" "factory";
    size_t owner_len, prefix_len = sizeof(factory_prefix) - 1u;
    int owner_kind, accepted = 0;

    if (!name || !result || !args || !provider || !strncmp(name, "rxinvoke.", 9)) return 0;
    if (!allow_members && (raw_kind != 0 || (raw_owner && *raw_owner))) return 0;
    if (raw_kind < 0 || raw_kind > 2) return 0;
    ckind = (rx_contract_callable_kind)raw_kind;

    if (ckind == RX_CONTRACT_PROCEDURE) {
        if (raw_owner && *raw_owner) return 0;
        if (rx_contract_parse_callable(RX_CONTRACT_PROCEDURE, name, result, args, 0, &target->contract, &error)) {
            target->procedure = rxvm_link_index_resolve_procedure(current->context, NULL, name, strlen(name));
            meta = target->procedure ? rxvm_link_index_find_function(current->context, NULL, target->procedure, &mod) : NULL;
            if (meta && target->procedure->start != SIZE_MAX &&
                rxvm_invoke_provider_matches(mod, name, provider) && !rxvm_invoke_is_task(mod, name)) {
                actual_name = rxvm_invoke_metadata_string(mod, meta->symbol);
                actual_result = rxvm_invoke_metadata_string(mod, meta->type);
                actual_args = rxvm_invoke_metadata_string(mod, meta->args);
                if (actual_name && !strcmp(name, actual_name) && actual_result && actual_args &&
                    rx_contract_parse_callable(RX_CONTRACT_PROCEDURE, name, actual_result, actual_args, 0, &actual, &error)) {
                    accepted = same_contract(&target->contract, &actual) &&
                               contract_admitted_kind(&actual, RX_CONTRACT_PROCEDURE);
                }
            }
        }
        rx_contract_callable_free(&actual);
        return accepted;
    }

    target->owner = normalize_owner_name(raw_owner);
    if (!target->owner) return 0;
    owner_len = strlen(target->owner);
    target->owner_wire = runtime_to_wire_name(target->owner, owner_len);
    if (!target->owner_wire) return 0;
    owner_kind = rxvm_invoke_owner_kind(current->context, target->owner);
    if (!owner_kind) return 0;

    if (ckind == RX_CONTRACT_FACTORY) {
        if (owner_kind != 1) return 0;
        if (!strncmp(name, target->owner, owner_len) && name[owner_len] == '.') {
            full_name = malloc(strlen(name) + 1);
            if (full_name) strcpy(full_name, name);
        } else if (!strcmp(name, "*")) {
            size_t flen = owner_len + 1 + prefix_len + 1;
            full_name = malloc(flen);
            if (full_name) snprintf(full_name, flen, "%s.%s", target->owner, factory_prefix);
        } else {
            size_t flen = owner_len + 1 + prefix_len + 1 + strlen(name) + 1;
            full_name = malloc(flen);
            if (full_name) snprintf(full_name, flen, "%s.%s.%s", target->owner, factory_prefix, name);
        }
        if (!full_name) return 0;
        if (rx_contract_parse_callable(RX_CONTRACT_FACTORY, full_name, result, args, 0, &target->contract, &error)) {
            target->procedure = rxvm_link_index_resolve_procedure(current->context, NULL, full_name, strlen(full_name));
            meta = target->procedure ? rxvm_link_index_find_function(current->context, NULL, target->procedure, &mod) : NULL;
            if (meta && target->procedure->start != SIZE_MAX &&
                rxvm_invoke_member_provider_matches(mod, full_name, 2, target->owner, provider) &&
                !rxvm_invoke_is_task(mod, full_name)) {
                actual_name = rxvm_invoke_metadata_string(mod, meta->symbol);
                actual_result = rxvm_invoke_metadata_string(mod, meta->type);
                actual_args = rxvm_invoke_metadata_string(mod, meta->args);
                if (actual_name && !strcmp(full_name, actual_name) && actual_result && actual_args &&
                    rx_contract_parse_callable(RX_CONTRACT_FACTORY, full_name, actual_result, actual_args, 0, &actual, &error)) {
                    accepted = same_contract(&target->contract, &actual) &&
                               contract_admitted_kind(&actual, RX_CONTRACT_FACTORY);
                }
            }
        }
        free(full_name);
        rx_contract_callable_free(&actual);
        return accepted;
    }

    /* RX_CONTRACT_METHOD */
    if (!strncmp(name, target->owner, owner_len) && name[owner_len] == '.') {
        full_name = malloc(strlen(name) + 1);
        if (full_name) strcpy(full_name, name);
    } else {
        size_t flen = owner_len + 1 + strlen(name) + 1;
        full_name = malloc(flen);
        if (full_name) snprintf(full_name, flen, "%s.%s", target->owner, name);
    }
    if (!full_name) return 0;
    if (owner_kind == 2 && !*provider) {
        const char *member_part = full_name + owner_len + 1;
        if (!*member_part || strchr(member_part, '.') || !strncmp(member_part, factory_prefix, prefix_len)) {
            free(full_name); return 0;
        }
        if (rxvm_invoke_find_interface_method(current->context, target->owner, member_part,
                                              &actual_result, &actual_args) &&
            rx_contract_parse_callable(RX_CONTRACT_METHOD, member_part, result, args, 0, &target->contract, &error) &&
            rx_contract_parse_callable(RX_CONTRACT_METHOD, member_part, actual_result, actual_args, 0, &actual, &error) &&
            same_contract(&target->contract, &actual) &&
            contract_admitted_kind(&actual, RX_CONTRACT_METHOD)) {
            size_t dlen = 7 + strlen(member_part) + 1 + strlen(actual_result) + 1 + strlen(actual_args) + 1;
            target->descriptor = malloc(dlen);
            if (target->descriptor) {
                snprintf(target->descriptor, dlen, "rxsig1|%s|%s|%s", member_part, actual_result, actual_args);
                target->is_interface_method = 1;
                accepted = 1;
            }
        }
        free(full_name);
        rx_contract_callable_free(&actual);
        return accepted;
    }
    if (rx_contract_parse_callable(RX_CONTRACT_METHOD, full_name, result, args, 0, &target->contract, &error)) {
        target->procedure = rxvm_link_index_resolve_procedure(current->context, NULL, full_name, strlen(full_name));
        meta = target->procedure ? rxvm_link_index_find_function(current->context, NULL, target->procedure, &mod) : NULL;
        if (meta && target->procedure->start != SIZE_MAX &&
            rxvm_invoke_member_provider_matches(mod, full_name, 1, target->owner, provider) &&
            !rxvm_invoke_is_task(mod, full_name)) {
            actual_name = rxvm_invoke_metadata_string(mod, meta->symbol);
            actual_result = rxvm_invoke_metadata_string(mod, meta->type);
            actual_args = rxvm_invoke_metadata_string(mod, meta->args);
            if (actual_name && !strcmp(full_name, actual_name) && actual_result && actual_args &&
                rx_contract_parse_callable(RX_CONTRACT_METHOD, full_name, actual_result, actual_args, 0, &actual, &error)) {
                accepted = same_contract(&target->contract, &actual) &&
                           contract_admitted_kind(&actual, RX_CONTRACT_METHOD);
            }
        }
    }
    free(full_name);
    rx_contract_callable_free(&actual);
    return accepted;
}
PROCEDURE(make_catalogue) {
    invoke_catalogue *catalogue;
    size_t i, count;
    value *names, *results, *arguments, *providers;
    if (NUM_ARGS != 4 || !_arg || !current) { RETURNSIGNAL(SIGNAL_INVALID_ARGUMENTS,"Invocation catalogue requires four vectors") }
    names=ARG0; results=ARG1; arguments=ARG2; providers=ARG3;
    if (!names || !results || !arguments || !providers ||
        rxvm_num_attrs(names) != rxvm_num_attrs(results) ||
        rxvm_num_attrs(names) != rxvm_num_attrs(arguments) ||
        rxvm_num_attrs(names) != rxvm_num_attrs(providers)) {
        RETURNSIGNAL(SIGNAL_INVALID_ARGUMENTS,"Invocation catalogue vectors differ")
    }
    count = rxvm_num_attrs(names);
    if (count > SIZE_MAX / sizeof(invoke_target)) { RETURNSIGNAL(SIGNAL_INVALID_ARGUMENTS,"Invocation catalogue too large") }
    catalogue = calloc(1,sizeof(*catalogue));
    if (!catalogue) { RETURNSIGNAL(SIGNAL_FAILURE,"Cannot allocate invocation catalogue") }
    initialize(&catalogue->base,INV_CATALOGUE);
    catalogue->targets = calloc(count ? count : 1,sizeof(*catalogue->targets));
    catalogue->count = count; catalogue->generation = current->context->semantic_generation;
    if (!catalogue->targets) { catalogue->count=0; release_resource(&catalogue->base); RETURNSIGNAL(SIGNAL_FAILURE,"Cannot allocate catalogue entries") }
    for (i=0; i<count; ++i) {
        char *name=exact_text(rxvm_attr_at(names, i)), *result=exact_text(rxvm_attr_at(results, i));
        char *args=exact_text(rxvm_attr_at(arguments, i)), *provider=exact_text(rxvm_attr_at(providers, i));
        int accepted = populate_catalogue_entry(&catalogue->targets[i], 0, NULL, name, result, args, provider, 0);
        free(name); free(result); free(args); free(provider);
        if (!accepted) { release_resource(&catalogue->base); RETURNSIGNAL(SIGNAL_INVALID_ARGUMENTS,"Unavailable or conflicting retained invocation target") }
    }
    if (publish(RETURN,&catalogue->base,"rxinvoke.catalogue")) { RETURNSIGNAL(SIGNAL_FAILURE,"Cannot publish invocation catalogue") }
    RESETSIGNAL
}
PROCEDURE(make_member_catalogue) {
    invoke_catalogue *catalogue;
    size_t i, count;
    value *names, *kinds, *owners, *results, *arguments, *providers;
    if (NUM_ARGS != 6 || !_arg || !current) { RETURNSIGNAL(SIGNAL_INVALID_ARGUMENTS,"Member invocation catalogue requires six vectors") }
    names=ARG0; kinds=ARG1; owners=ARG2; results=ARG3; arguments=ARG4; providers=ARG5;
    if (!names || !kinds || !owners || !results || !arguments || !providers ||
        rxvm_num_attrs(names) != rxvm_num_attrs(kinds) ||
        rxvm_num_attrs(names) != rxvm_num_attrs(owners) ||
        rxvm_num_attrs(names) != rxvm_num_attrs(results) ||
        rxvm_num_attrs(names) != rxvm_num_attrs(arguments) ||
        rxvm_num_attrs(names) != rxvm_num_attrs(providers)) {
        RETURNSIGNAL(SIGNAL_INVALID_ARGUMENTS,"Invocation catalogue vectors differ")
    }
    count = rxvm_num_attrs(names);
    if (count > SIZE_MAX / sizeof(invoke_target)) { RETURNSIGNAL(SIGNAL_INVALID_ARGUMENTS,"Invocation catalogue too large") }
    catalogue = calloc(1,sizeof(*catalogue));
    if (!catalogue) { RETURNSIGNAL(SIGNAL_FAILURE,"Cannot allocate invocation catalogue") }
    initialize(&catalogue->base,INV_CATALOGUE);
    catalogue->targets = calloc(count ? count : 1,sizeof(*catalogue->targets));
    catalogue->count = count; catalogue->generation = current->context->semantic_generation;
    if (!catalogue->targets) { catalogue->count=0; release_resource(&catalogue->base); RETURNSIGNAL(SIGNAL_FAILURE,"Cannot allocate catalogue entries") }
    for (i=0; i<count; ++i) {
        char *name=exact_text(rxvm_attr_at(names, i)), *owner=exact_text(rxvm_attr_at(owners, i));
        char *result=exact_text(rxvm_attr_at(results, i)), *args=exact_text(rxvm_attr_at(arguments, i));
        char *provider=exact_text(rxvm_attr_at(providers, i));
        value *kind_el = rxvm_attr_at(kinds, i);
        rxinteger k = kind_el ? rxvm_get_int(kind_el) : -1;
        int accepted = populate_catalogue_entry(&catalogue->targets[i], k, owner, name, result, args, provider, 1);
        free(name); free(owner); free(result); free(args); free(provider);
        if (!accepted) { release_resource(&catalogue->base); RETURNSIGNAL(SIGNAL_INVALID_ARGUMENTS,"Unavailable or conflicting retained invocation target") }
    }
    if (publish(RETURN,&catalogue->base,"rxinvoke.catalogue")) { RETURNSIGNAL(SIGNAL_FAILURE,"Cannot publish invocation catalogue") }
    RESETSIGNAL
}
PROCEDURE(make_binding) {
    invoke_catalogue *catalogue;
    invoke_binding *binding;
    rxinteger ordinal;
    if (NUM_ARGS!=2 || !_arg || !ARG0 || !ARG1) { RETURNSIGNAL(SIGNAL_INVALID_ARGUMENTS,"Binding requires catalogue and index") }
    catalogue=(invoke_catalogue *)resource(ARG0); ordinal=rxvm_get_int((value *)ARG1);
    if (!valid((invoke_resource *)catalogue,INV_CATALOGUE) || ordinal<1 ||
        (uint64_t)ordinal>catalogue->count || catalogue->generation!=current->context->semantic_generation) {
        RETURNSIGNAL(SIGNAL_INVALID_ARGUMENTS,"Stale, foreign or out-of-range invocation binding")
    }
    binding=calloc(1,sizeof(*binding));
    if (!binding) { RETURNSIGNAL(SIGNAL_FAILURE,"Cannot allocate invocation binding") }
    initialize(&binding->base,INV_BINDING); binding->catalogue=catalogue; ++catalogue->base.refs;
    binding->ordinal=(size_t)ordinal-1;
    if (publish(RETURN,&binding->base,"rxinvoke.binding")) { RETURNSIGNAL(SIGNAL_FAILURE,"Cannot publish invocation binding") }
    RESETSIGNAL
}
static void make_scalar(scalar_kind kind, value *payload, const char *nominal, void *destination, void *signal) {
    invoke_scalar *scalar;
    size_t budget=SIZE_MAX;
    rx_contract_type parsed_array={0};
    rx_contract_error err;
    if (!current || (payload && !value_cost(payload,&budget,0)) ||
        (kind==INV_BOOLEAN && (!payload || (rxvm_get_int(payload)!=0 && rxvm_get_int(payload)!=1))) ||
        (kind==INV_BINARY && payload && rxvm_value_native_ops(payload)) ||
        (kind==INV_NOMINAL && !object_matches(payload,nominal))) {
        SETINT(signal,SIGNAL_INVALID_ARGUMENTS); SETSTRING(signal,"Invalid invocation scalar"); return;
    }
    if (kind == INV_ARRAY) {
        if (!nominal || !rx_contract_parse_type(nominal, strlen(nominal), &parsed_array, &err) ||
            type_kind(&parsed_array) != INV_ARRAY || (payload && !array_value_matches(payload, &parsed_array, 0))) {
            rx_contract_type_free(&parsed_array);
            SETINT(signal,SIGNAL_INVALID_ARGUMENTS); SETSTRING(signal,"Invalid invocation array"); return;
        }
    }
    scalar=calloc(1,sizeof(*scalar));
    if (!scalar) { rx_contract_type_free(&parsed_array); SETINT(signal,SIGNAL_FAILURE); SETSTRING(signal,"Cannot allocate invocation scalar"); return; }
    initialize(&scalar->base,INV_CELL); scalar->kind=kind;
    if (payload) {
        switch (kind) {
        case INV_INT: case INV_BOOLEAN: set_int(&scalar->payload, rxvm_get_int(payload)); break;
        case INV_FLOAT: set_float(&scalar->payload, rxvm_get_float(payload)); break;
        case INV_DECIMAL: {
            if (rxvm_value_copy_decimal(&scalar->payload, payload) != 0) {
                rx_contract_type_free(&parsed_array);
                release_resource(&scalar->base);
                SETINT(signal, SIGNAL_FAILURE);
                SETSTRING(signal, "Cannot copy decimal scalar");
                return;
            }
            break;
        }
        case INV_STRING: set_string(&scalar->payload, rxvm_str_ptr(payload), rxvm_str_len(payload)); break;
        case INV_BINARY:
            if (set_binary(&scalar->payload, rxvm_bin_ptr(payload), rxvm_bin_len(payload)) != 0) {
                rx_contract_type_free(&parsed_array);
                release_resource(&scalar->base);
                SETINT(signal,SIGNAL_FAILURE);
                SETSTRING(signal,"Cannot copy binary scalar");
                return;
            }
            break;
        case INV_NOMINAL: case INV_ARRAY: copy_value(&scalar->payload,payload); break;
        default: break;
        }
    }
    scalar->payload.status.all_type_flags &= ~RXFLAG_COMPILER_ABI_MASK;
    if (kind == INV_ARRAY) {
        scalar->nominal = format_contract_type(&parsed_array);
        rx_contract_type_free(&parsed_array);
        if (!scalar->nominal) { release_resource(&scalar->base); SETINT(signal,SIGNAL_FAILURE); SETSTRING(signal,"Cannot retain array type"); return; }
    } else if (nominal) {
        scalar->nominal=malloc(strlen(nominal)+1);
        if (!scalar->nominal) { release_resource(&scalar->base); SETINT(signal,SIGNAL_FAILURE); SETSTRING(signal,"Cannot retain scalar type"); return; }
        strcpy(scalar->nominal,nominal);
    }
    if (publish(destination,&scalar->base,"rxinvoke.scalar")) { SETINT(signal,SIGNAL_FAILURE); SETSTRING(signal,"Cannot publish invocation scalar"); return; }
    SETINT(signal,SIGNAL_NONE); SETSTRING(signal,"");
}
PROCEDURE(make_absent) { (void)_arg; if (NUM_ARGS) { RETURNSIGNAL(SIGNAL_INVALID_ARGUMENTS,"Absent capsule takes no value") } make_scalar(INV_ABSENT,NULL,NULL,RETURN,SIGNAL); }
#define SCALAR_FACTORY(fn,kind) PROCEDURE(fn) { \
    if (NUM_ARGS!=1 || !_arg || !ARG0) { RETURNSIGNAL(SIGNAL_INVALID_ARGUMENTS,"Scalar factory requires one value") } \
    make_scalar(kind,ARG0,NULL,RETURN,SIGNAL); }
SCALAR_FACTORY(make_integer,INV_INT)
SCALAR_FACTORY(make_boolean,INV_BOOLEAN)
SCALAR_FACTORY(make_float,INV_FLOAT)
SCALAR_FACTORY(make_decimal,INV_DECIMAL)
SCALAR_FACTORY(make_text,INV_STRING)
SCALAR_FACTORY(make_binary,INV_BINARY)
PROCEDURE(make_nominal) {
    char *name;
    if (NUM_ARGS!=2 || !_arg || !ARG0 || !ARG1 || !(name=exact_text(ARG1))) { RETURNSIGNAL(SIGNAL_INVALID_ARGUMENTS,"Nominal scalar requires type name") }
    make_scalar(INV_NOMINAL,ARG0,name,RETURN,SIGNAL); free(name);
}
PROCEDURE(make_array) {
    char *name;
    rxinteger size;
    rx_contract_type parsed={0};
    rx_contract_error err;
    size_t cap=SIZE_MAX, i;
    invoke_scalar *scalar;
    if (NUM_ARGS!=2 || !_arg || !ARG0 || !ARG1 || !(name=exact_text(ARG0))) { RETURNSIGNAL(SIGNAL_INVALID_ARGUMENTS,"Array capsule requires type name and size") }
    size = rxvm_get_int((value *)ARG1);
    if (size < 0 || (uint64_t)size > INT_MAX ||
        !rx_contract_parse_type(name, strlen(name), &parsed, &err) ||
        type_kind(&parsed) != INV_ARRAY ||
        !dimension_max_elements(&parsed.ranges[0], &cap) || (size_t)size > cap) {
        rx_contract_type_free(&parsed); free(name);
        RETURNSIGNAL(SIGNAL_INVALID_ARGUMENTS,"Invalid invocation array type or size")
    }
    free(name);
    scalar = calloc(1, sizeof(*scalar));
    if (!scalar) { rx_contract_type_free(&parsed); RETURNSIGNAL(SIGNAL_FAILURE,"Cannot allocate invocation array") }
    initialize(&scalar->base, INV_CELL); scalar->kind = INV_ARRAY;
    scalar->nominal = format_contract_type(&parsed);
    if (!scalar->nominal || try_set_num_attributes(&scalar->payload, (size_t)size) != 0) {
        rx_contract_type_free(&parsed); release_resource(&scalar->base);
        RETURNSIGNAL(SIGNAL_FAILURE,"Cannot allocate invocation array elements")
    }
    if (parsed.dimensions == 1) {
        rx_contract_type elem = { parsed.name, NULL, NULL, 0 };
        if (type_kind(&elem) == INV_NOMINAL) {
            for (i = 0; i < (size_t)size; ++i)
                rxvm_attr_at(&scalar->payload, i)->status.all_type_flags |= RXFLAG_VM_OBJECT_UNINITIALIZED;
        }
    }
    rx_contract_type_free(&parsed);
    if (publish(RETURN, &scalar->base, "rxinvoke.scalar")) { RETURNSIGNAL(SIGNAL_FAILURE,"Cannot publish invocation array") }
    RESETSIGNAL
}
#define REQUIRE_CELL \
    invoke_scalar *scalar=(invoke_scalar *)resource(ARG0); \
    if (!valid((invoke_resource *)scalar,INV_CELL) || NUM_ARGS!=1) { RETURNSIGNAL(SIGNAL_INVALID_ARGUMENTS,"Foreign or forged invocation scalar") }
METHODPROCEDURE(scalar_tag) { REQUIRE_CELL SETSTRING(RETURN,scalar_names[scalar->kind]); RESETSIGNAL }
#define SCALAR_GETTER(fn,kind_) METHODPROCEDURE(fn) { REQUIRE_CELL \
    if (scalar->kind!=kind_) { RETURNSIGNAL(SIGNAL_INVALID_ARGUMENTS,"Incompatible invocation scalar getter") } \
    copy_value(RETURN,&scalar->payload); RESETSIGNAL }
SCALAR_GETTER(scalar_integer,INV_INT)
SCALAR_GETTER(scalar_boolean,INV_BOOLEAN)
SCALAR_GETTER(scalar_float,INV_FLOAT)
SCALAR_GETTER(scalar_decimal,INV_DECIMAL)
SCALAR_GETTER(scalar_text,INV_STRING)
SCALAR_GETTER(scalar_binary,INV_BINARY)
SCALAR_GETTER(scalar_nominal,INV_NOMINAL)
METHODPROCEDURE(scalar_array_len) {
    REQUIRE_CELL
    if (scalar->kind != INV_ARRAY) { RETURNSIGNAL(SIGNAL_INVALID_ARGUMENTS,"Scalar is not an invocation array") }
    SETINT(RETURN, (rxinteger)rxvm_num_attrs(&scalar->payload));
    RESETSIGNAL
}
METHODPROCEDURE(scalar_array_get) {
    invoke_scalar *scalar = (invoke_scalar *)resource(ARG0);
    rxinteger index;
    rx_contract_type parsed={0}, sub={0};
    rx_contract_error err;
    scalar_kind ek;
    value *el;
    char *sub_type = NULL;
    if (!valid((invoke_resource *)scalar, INV_CELL) || NUM_ARGS != 2 || !ARG1 || scalar->kind != INV_ARRAY) {
        RETURNSIGNAL(SIGNAL_INVALID_ARGUMENTS,"Invalid invocation array read")
    }
    index = rxvm_get_int((value *)ARG1);
    if (index < 1 || (uint64_t)index > rxvm_num_attrs(&scalar->payload)) {
        RETURNSIGNAL(SIGNAL_OUT_OF_RANGE,"Invocation array index out of range")
    }
    if (!scalar->nominal || !rx_contract_parse_type(scalar->nominal, strlen(scalar->nominal), &parsed, &err) || !parsed.dimensions) {
        rx_contract_type_free(&parsed);
        RETURNSIGNAL(SIGNAL_INVALID_ARGUMENTS,"Corrupt invocation array type")
    }
    sub.name = parsed.name; sub.referent = NULL;
    sub.dimensions = parsed.dimensions - 1;
    sub.ranges = sub.dimensions ? parsed.ranges + 1 : NULL;
    ek = type_kind(&sub);
    el = rxvm_attr_at(&scalar->payload, (size_t)index - 1);
    if (ek == INV_NOMINAL) {
        const struct RxGraphTypeRef *el_type = rxvm_value_object_type(el);
        if (!el || !el_type || (el->status.all_type_flags & RXFLAG_VM_OBJECT_UNINITIALIZED)) {
            rx_contract_type_free(&parsed);
            make_scalar(INV_ABSENT, NULL, NULL, RETURN, SIGNAL);
            return;
        }
        sub_type = runtime_to_wire_name(el_type->name, el_type->name_length);
    } else if (ek == INV_ARRAY) {
        sub_type = format_contract_type(&sub);
    }
    rx_contract_type_free(&parsed);
    make_scalar(ek, el, sub_type, RETURN, SIGNAL);
    free(sub_type);
}
METHODPROCEDURE(scalar_array_set) {
    invoke_scalar *scalar = (invoke_scalar *)resource(ARG0);
    invoke_scalar *item = NUM_ARGS == 3 ? (invoke_scalar *)resource(ARG2) : NULL;
    rxinteger index;
    rx_contract_type parsed={0}, sub={0}, item_arr={0};
    rx_contract_error err;
    size_t cap = SIZE_MAX, old_len, k, budget = SIZE_MAX;
    scalar_kind ek;
    value *dest;
    (void)RETURN;
    if (!valid((invoke_resource *)scalar, INV_CELL) || !valid((invoke_resource *)item, INV_CELL) ||
        NUM_ARGS != 3 || !ARG1 || scalar->kind != INV_ARRAY) {
        RETURNSIGNAL(SIGNAL_INVALID_ARGUMENTS,"Invalid invocation array write")
    }
    index = rxvm_get_int((value *)ARG1);
    if (!scalar->nominal || !rx_contract_parse_type(scalar->nominal, strlen(scalar->nominal), &parsed, &err) ||
        !parsed.dimensions || !dimension_max_elements(&parsed.ranges[0], &cap)) {
        rx_contract_type_free(&parsed);
        RETURNSIGNAL(SIGNAL_INVALID_ARGUMENTS,"Corrupt invocation array type")
    }
    if (index < 1 || (uint64_t)index > cap || (uint64_t)index > INT_MAX) {
        rx_contract_type_free(&parsed);
        RETURNSIGNAL(SIGNAL_OUT_OF_RANGE,"Invocation array index out of range")
    }
    sub.name = parsed.name; sub.referent = NULL;
    sub.dimensions = parsed.dimensions - 1;
    sub.ranges = sub.dimensions ? parsed.ranges + 1 : NULL;
    ek = type_kind(&sub);
    if (item->kind == INV_ABSENT) {
        if (ek != INV_NOMINAL) {
            rx_contract_type_free(&parsed);
            RETURNSIGNAL(SIGNAL_INVALID_ARGUMENTS,"Absent element is only valid for object arrays")
        }
    } else if (item->kind != ek || !value_cost(&item->payload, &budget, 0) ||
               (ek == INV_NOMINAL && !object_matches(&item->payload, sub.name)) ||
               (ek == INV_ARRAY && (!item->nominal ||
                !rx_contract_parse_type(item->nominal, strlen(item->nominal), &item_arr, &err) ||
                !array_type_compatible(&item_arr, &sub) ||
                !array_value_matches(&item->payload, &sub, 0)))) {
        rx_contract_type_free(&item_arr);
        rx_contract_type_free(&parsed);
        RETURNSIGNAL(SIGNAL_INVALID_ARGUMENTS,"Invocation array element does not match array type")
    }
    rx_contract_type_free(&item_arr);
    rx_contract_type_free(&parsed);
    old_len = rxvm_num_attrs(&scalar->payload);
    if ((size_t)index > old_len) {
        if (try_set_num_attributes(&scalar->payload, (size_t)index) != 0) {
            RETURNSIGNAL(SIGNAL_FAILURE,"Cannot grow invocation array")
        }
        if (ek == INV_NOMINAL) {
            for (k = old_len; k < (size_t)index; ++k)
                rxvm_attr_at(&scalar->payload, k)->status.all_type_flags |= RXFLAG_VM_OBJECT_UNINITIALIZED;
        }
    }
    dest = rxvm_attr_at(&scalar->payload, (size_t)index - 1);
    clear_value(dest);
    if (item->kind == INV_ABSENT) {
        dest->status.all_type_flags |= RXFLAG_VM_OBJECT_UNINITIALIZED;
    } else {
        copy_value(dest, &item->payload);
        dest->status.all_type_flags &= ~RXFLAG_COMPILER_ABI_MASK;
    }
    RESETSIGNAL
}

static int scalar_matches_contract_type(invoke_scalar *scalar, const rx_contract_type *type, size_t *budget) {
    scalar_kind expected = type_kind(type);
    rx_contract_type actual_arr = {0};
    rx_contract_error err;
    int ok;
    if (!scalar || scalar->kind != expected || !value_cost(&scalar->payload, budget, 0)) return 0;
    if (expected == INV_NOMINAL) return object_matches(&scalar->payload, type->name);
    if (expected == INV_ARRAY) {
        if (!scalar->nominal || !rx_contract_parse_type(scalar->nominal, strlen(scalar->nominal), &actual_arr, &err))
            return 0;
        ok = array_type_compatible(&actual_arr, type) && array_value_matches(&scalar->payload, type, 0);
        rx_contract_type_free(&actual_arr);
        return ok;
    }
    return 1;
}
static int raw_cell_matches_contract_type(value *cell, const rx_contract_type *type, size_t *budget) {
    scalar_kind expected = type_kind(type);
    if (!cell || !value_cost(cell, budget, 0)) return 0;
    if (expected == INV_BOOLEAN) return rxvm_get_int(cell) == 0 || rxvm_get_int(cell) == 1;
    if (expected == INV_BINARY) return rxvm_value_native_ops(cell) == NULL;
    if (expected == INV_NOMINAL) {
        if (!rxvm_value_object_type(cell) || (cell->status.all_type_flags & RXFLAG_VM_OBJECT_UNINITIALIZED)) return 1;
        return object_matches(cell, type->name);
    }
    if (expected == INV_ARRAY) return array_value_matches(cell, type, 0);
    return 1;
}

PROCEDURE(prepare_invocation) {
    invoke_binding *binding;
    invoke_target *target;
    proc_runtime *request_proc;
    rxvm_invocation *request;
    value *vector, *presence;
    size_t i, shift, user_extent, fixed, count, extent, budget, storage;
    int vararg;
    if (NUM_ARGS!=5 || !_arg || !ARG0 || !ARG1 || !ARG2 || !ARG3 || !ARG4 ||
        !valid(resource(ARG0),INV_BINDING)) { RETURNSIGNAL(SIGNAL_INVALID_ARGUMENTS,"Invalid invocation preparation") }
    binding=(invoke_binding *)resource(ARG0);
    if (binding->catalogue->generation!=current->context->semantic_generation ||
        rxvm_get_int((value *)ARG3)<0 || rxvm_get_int((value *)ARG4)<0 ||
        (uint64_t)rxvm_get_int((value *)ARG3)>SIZE_MAX || (uint64_t)rxvm_get_int((value *)ARG4)>SIZE_MAX) { RETURNSIGNAL(SIGNAL_INVALID_ARGUMENTS,"Stale invocation binding or invalid budget") }
    target=&binding->catalogue->targets[binding->ordinal]; vector=ARG1; presence=ARG2;
    extent=(size_t)rxvm_get_int((value *)ARG3); budget=(size_t)rxvm_get_int((value *)ARG4);
    shift = target->contract.kind == RX_CONTRACT_METHOD ? 1u : 0u;
    if (rxvm_num_attrs(vector)!=extent || rxvm_num_attrs(presence)!=extent || extent < shift) {
        RETURNSIGNAL(SIGNAL_INVALID_ARGUMENTS,"Invalid invocation argument extent")
    }
    request_proc = target->procedure;
    if (shift) {
        invoke_scalar *recv = (invoke_scalar *)resource(rxvm_attr_at(vector, 0));
        rxinteger rpres = rxvm_get_int(rxvm_attr_at(presence, 0));
        if (rpres != 1 || !valid((invoke_resource *)recv, INV_CELL) ||
            recv->kind != INV_NOMINAL || !target->owner_wire ||
            !object_matches(&recv->payload, target->owner_wire)) {
            RETURNSIGNAL(SIGNAL_INVALID_ARGUMENTS,"Invocation method receiver does not match contract")
        }
        if (target->is_interface_method) {
            const struct RxGraphTypeRef *rtype = rxvm_value_object_type(&recv->payload);
            request_proc = rtype ? rxvm_invoke_resolve_method(current->context,
                    rtype->name, rtype->name_length,
                    target->descriptor, strlen(target->descriptor)) : NULL;
        }
    }
    if (!request_proc || request_proc->start == SIZE_MAX) {
        RETURNSIGNAL(SIGNAL_INVALID_ARGUMENTS,
                     "Program entry cannot be prepared as an invocation")
    }
    user_extent = extent - shift;
    vararg=target->contract.arg_count && target->contract.args[target->contract.arg_count-1].vararg;
    fixed=target->contract.arg_count-(vararg ? 1u : 0u);
    count = shift + (user_extent > fixed ? user_extent : fixed);
    if ((!vararg && user_extent>fixed) ||
        count>INT_MAX || count>(SIZE_MAX-sizeof(*request))/(sizeof(value)+sizeof(value *)+1)) { RETURNSIGNAL(SIGNAL_INVALID_ARGUMENTS,"Invalid invocation argument extent") }
    storage=sizeof(*request)+count*(sizeof(value)+sizeof(value *)+1);
    if (storage<sizeof(*request) || storage>budget) { RETURNSIGNAL(SIGNAL_FAILURE,"Invocation resource limit") }
    budget-=storage;
    if (shift) {
        invoke_scalar *recv = (invoke_scalar *)resource(rxvm_attr_at(vector, 0));
        if (!value_cost(&recv->payload, &budget, 0)) {
            RETURNSIGNAL(SIGNAL_FAILURE,"Invocation resource limit")
        }
    }
    for (i=0; i < count - shift; ++i) {
        const rx_contract_arg *formal=&target->contract.args[i<fixed ? i : fixed];
        invoke_scalar *scalar=i<user_extent ? (invoke_scalar *)resource(rxvm_attr_at(vector, i+shift)) : NULL;
        rxinteger present=i<user_extent ? rxvm_get_int(rxvm_attr_at(presence, i+shift)) : 0;
        rx_contract_type type=formal->type;
        if (formal->vararg) { type.dimensions=0; type.ranges=NULL; }
        if ((present!=0 && present!=1) || (i<user_extent && !valid((invoke_resource *)scalar,INV_CELL)) ||
            (!present && i<user_extent && scalar->kind!=INV_ABSENT) ||
            (!present && (i>=fixed || (!formal->optional && formal->default_kind==RX_CONTRACT_NO_DEFAULT))) ||
            (present && !scalar_matches_contract_type(scalar, &type, &budget))) {
            RETURNSIGNAL(SIGNAL_INVALID_ARGUMENTS,"Invocation argument does not match retained contract")
        }
    }
    request=calloc(1,sizeof(*request));
    if (!request) { RETURNSIGNAL(SIGNAL_FAILURE,"Cannot allocate invocation") }
    initialize(&request->base,INV_REQUEST); request->binding=binding; ++binding->base.refs;
    request->procedure = request_proc;
    request->state=INV_SEALED; request->extent=extent; request->count=count; request->completion_budget=budget;
    request->result_kind=type_kind(&target->contract.result);
    request->cells=calloc(count ? count : 1,sizeof(*request->cells));
    request->arguments=calloc(count ? count : 1,sizeof(*request->arguments));
    request->presence=calloc(extent ? extent : 1,1);
    if (!request->cells || !request->arguments || !request->presence) {
        /* clear_window requires a complete cells allocation. */
        if (!request->cells) request->count=0;
        release_resource(&request->base); RETURNSIGNAL(SIGNAL_FAILURE,"Cannot reserve invocation window")
    }
    for (i=0; i<count; ++i) {
        request->arguments[i]=&request->cells[i];
        if (i<extent) {
            invoke_scalar *scalar=(invoke_scalar *)resource(rxvm_attr_at(vector, i));
            request->presence[i]=(unsigned char)rxvm_get_int(rxvm_attr_at(presence, i));
            if (request->presence[i]) {
                unsigned int abi_flags = 768u;
                if (shift && i == 0) abi_flags = 256u;
                else {
                    const rx_contract_arg *formal=&target->contract.args[(i-shift)<fixed ? (i-shift) : fixed];
                    if (formal->by_reference) abi_flags = 256u;
                }
                copy_value(&request->cells[i],&scalar->payload);
                request->cells[i].status.all_type_flags=(request->cells[i].status.all_type_flags & ~RXFLAG_COMPILER_ABI_MASK) | abi_flags;
            } else if (i >= shift) {
                const rx_contract_arg *formal=&target->contract.args[(i-shift)<fixed ? (i-shift) : fixed];
                if (formal->by_reference)
                    request->cells[i].status.all_type_flags = (request->cells[i].status.all_type_flags & ~RXFLAG_COMPILER_ABI_MASK) | 512u;
            }
        } else if (i >= shift) {
            const rx_contract_arg *formal=&target->contract.args[(i-shift)<fixed ? (i-shift) : fixed];
            if (formal->by_reference)
                request->cells[i].status.all_type_flags = (request->cells[i].status.all_type_flags & ~RXFLAG_COMPILER_ABI_MASK) | 512u;
        }
    }
    if (publish(RETURN,&request->base,"rxinvoke.invocation")) { RETURNSIGNAL(SIGNAL_FAILURE,"Cannot publish invocation") }
    RESETSIGNAL
}
PROCEDURE(invoke_once);
int rxvm_invoke_is_submission_procedure(const proc_runtime *procedure) {
    const rxpa_session_call_binding *binding;
    if (!procedure || procedure->binarySpace || procedure->start == SIZE_MAX) return 0;
    if (procedure->native_invoker == rxvm_callfunc_session) {
        binding = (const rxpa_session_call_binding *)procedure->start;
        return binding && binding->function == (void *)invoke_once;
    }
    return (void *)procedure->start == (void *)invoke_once;
}
PROCEDURE(invoke_once) {
    rxvm_invocation *request=NUM_ARGS==1 && _arg ? (rxvm_invocation *)resource(ARG0) : NULL;
    rxvm_context *context=rxvm_active_context_current();
    rxvm_invocation_boundary *boundary=context ? context->active.invocation_boundary : NULL;
    (void)RETURN;
    if (!valid((invoke_resource *)request,INV_REQUEST) || request->state!=INV_SEALED || !boundary ||
        !boundary->parent || boundary->request || boundary->owner_context!=context ||
        boundary->generation!=context->semantic_generation ||
        request->binding->catalogue->generation!=context->semantic_generation ||
        !rxvm_invoke_is_submission_procedure(boundary->procedure)) {
        RETURNSIGNAL(SIGNAL_INVALID_ARGUMENTS,"Invocation requires its own ordinary native-call boundary")
    }
    request->state=INV_RUNNING; request->origin_module=boundary->origin_module; request->origin_address=boundary->origin_address;
    ++request->base.refs; boundary->request=request;
    RESETSIGNAL
}
#define REQUIRE_REQUEST \
    rxvm_invocation *request=(rxvm_invocation *)resource(ARG0); \
    if (!valid((invoke_resource *)request,INV_REQUEST) || NUM_ARGS!=1) { RETURNSIGNAL(SIGNAL_INVALID_ARGUMENTS,"Foreign or forged invocation") }
METHODPROCEDURE(invocation_state_get) { REQUIRE_REQUEST SETSTRING(RETURN,state_names[request->state]); RESETSIGNAL }
METHODPROCEDURE(invocation_extent_get) { REQUIRE_REQUEST SETINT(RETURN,(rxinteger)request->extent); RESETSIGNAL }
METHODPROCEDURE(invocation_present_get) {
    rxvm_invocation *request=(rxvm_invocation *)resource(ARG0);
    rxinteger index;
    if (!valid((invoke_resource *)request,INV_REQUEST) || NUM_ARGS!=2 || !ARG1) { RETURNSIGNAL(SIGNAL_INVALID_ARGUMENTS,"Invalid invocation presence query") }
    index=rxvm_get_int((value *)ARG1);
    if (index<1 || (uint64_t)index>request->extent) { RETURNSIGNAL(SIGNAL_INVALID_ARGUMENTS,"Invocation presence index out of range") }
    SETINT(RETURN,request->presence[(size_t)index-1]); RESETSIGNAL
}
METHODPROCEDURE(invocation_kind_get) { REQUIRE_REQUEST \
    if (request->state!=INV_COMPLETE) { RETURNSIGNAL(SIGNAL_INVALID_ARGUMENTS,"Invocation has no normal completion") } \
    SETSTRING(RETURN,scalar_names[request->result_kind]); RESETSIGNAL }
METHODPROCEDURE(invocation_result_get) {
    char *type_str = NULL;
    const rx_contract_type *res_type;
    REQUIRE_REQUEST
    if (request->state!=INV_COMPLETE || request->result_kind==INV_VOID) { RETURNSIGNAL(SIGNAL_INVALID_ARGUMENTS,"Invocation has no value completion") }
    res_type = &request->binding->catalogue->targets[request->binding->ordinal].contract.result;
    if (request->result_kind == INV_NOMINAL) {
        const struct RxGraphTypeRef *rtype = rxvm_value_object_type(&request->result);
        if (!rtype || (request->result.status.all_type_flags & RXFLAG_VM_OBJECT_UNINITIALIZED)) {
            make_scalar(INV_ABSENT, NULL, NULL, RETURN, SIGNAL);
            return;
        }
        type_str = runtime_to_wire_name(rtype->name, rtype->name_length);
    } else if (request->result_kind == INV_ARRAY) {
        type_str = format_contract_type(res_type);
    }
    make_scalar(request->result_kind, &request->result, type_str, RETURN, SIGNAL);
    free(type_str);
}
METHODPROCEDURE(invocation_argument_get) {
    rxvm_invocation *request = (rxvm_invocation *)resource(ARG0);
    invoke_target *target;
    rxinteger index;
    size_t pos, shift, vararg, fixed;
    value *cell;
    scalar_kind akind;
    char *type_str = NULL;
    if (!valid((invoke_resource *)request, INV_REQUEST) || NUM_ARGS != 2 || !ARG1) {
        RETURNSIGNAL(SIGNAL_INVALID_ARGUMENTS,"Invalid invocation argument readback")
    }
    if (request->state != INV_COMPLETE || !request->cells) {
        RETURNSIGNAL(SIGNAL_INVALID_ARGUMENTS,"Invocation argument window is unavailable")
    }
    index = rxvm_get_int((value *)ARG1);
    if (index < 1 || (uint64_t)index > request->extent || (uint64_t)index > request->count) {
        RETURNSIGNAL(SIGNAL_OUT_OF_RANGE,"Invocation argument index out of range")
    }
    pos = (size_t)index - 1;
    target = &request->binding->catalogue->targets[request->binding->ordinal];
    shift = target->contract.kind == RX_CONTRACT_METHOD ? 1u : 0u;
    cell = &request->cells[pos];
    if (!request->presence[pos]) {
        make_scalar(INV_ABSENT, NULL, NULL, RETURN, SIGNAL);
        return;
    }
    if (shift && pos == 0) {
        const struct RxGraphTypeRef *ctype = rxvm_value_object_type(cell);
        if (!ctype || (cell->status.all_type_flags & RXFLAG_VM_OBJECT_UNINITIALIZED)) {
            make_scalar(INV_ABSENT, NULL, NULL, RETURN, SIGNAL);
            return;
        }
        type_str = runtime_to_wire_name(ctype->name, ctype->name_length);
        make_scalar(INV_NOMINAL, cell, type_str, RETURN, SIGNAL);
        free(type_str);
        return;
    }
    vararg = target->contract.arg_count && target->contract.args[target->contract.arg_count - 1].vararg;
    fixed = target->contract.arg_count - (vararg ? 1u : 0u);
    {
        const rx_contract_arg *formal = &target->contract.args[(pos - shift) < fixed ? (pos - shift) : fixed];
        rx_contract_type ftype = formal->type;
        if (formal->vararg) { ftype.dimensions = 0; ftype.ranges = NULL; }
        akind = type_kind(&ftype);
        if (akind == INV_NOMINAL) {
            const struct RxGraphTypeRef *ctype = rxvm_value_object_type(cell);
            if (!ctype || (cell->status.all_type_flags & RXFLAG_VM_OBJECT_UNINITIALIZED)) {
                make_scalar(INV_ABSENT, NULL, NULL, RETURN, SIGNAL);
                return;
            }
            type_str = runtime_to_wire_name(ctype->name, ctype->name_length);
        } else if (akind == INV_ARRAY) {
            type_str = format_contract_type(&ftype);
        }
        make_scalar(akind, cell, type_str, RETURN, SIGNAL);
        free(type_str);
    }
}
METHODPROCEDURE(invocation_event_get) { REQUIRE_REQUEST \
    if (request->state!=INV_FAILED) { RETURNSIGNAL(SIGNAL_INVALID_ARGUMENTS,"Invocation has no failure event") } \
    copy_value(RETURN,&request->event); RESETSIGNAL }
METHODPROCEDURE(invocation_discard) { REQUIRE_REQUEST (void)RETURN; \
    if (request->state==INV_RUNNING) { RETURNSIGNAL(SIGNAL_INVALID_ARGUMENTS,"Cannot discard a running invocation") } \
    if (request->state==INV_SEALED) { request->state=INV_DISCARDED; clear_window(request); } \
    else if (request->state==INV_COMPLETE) { clear_window(request); } \
    RESETSIGNAL }
proc_runtime *rxvm_invoke_target(rxvm_invocation *request) {
    return request->procedure;
}
size_t rxvm_invoke_count(rxvm_invocation *request) { return request->count; }
value **rxvm_invoke_arguments(rxvm_invocation *request) { return request->arguments; }
value *rxvm_invoke_return(rxvm_invocation *request) { return &request->result; }
void rxvm_invoke_origin(rxvm_invocation *request, int64_t *module, int64_t *address) {
    *module=request->origin_module; *address=request->origin_address;
}
void rxvm_invoke_complete(rxvm_invocation *request, int returned_value) {
    invoke_target *target;
    const rx_contract_type *type;
    size_t budget, i, shift, vararg, fixed;
    value payload={0};
    int valid_completion = 1;
    if (!request || request->state!=INV_RUNNING) return;
    target=&request->binding->catalogue->targets[request->binding->ordinal];
    type=&target->contract.result;
    budget=request->completion_budget;
    if ((request->result_kind!=INV_VOID && !returned_value) ||
        (request->result_kind==INV_BOOLEAN &&
         (request->result.kind!=RXVM_VAL_INT64 ||
          (rxvm_get_int(&request->result)!=0 && rxvm_get_int(&request->result)!=1))) ||
        (request->result_kind==INV_NOMINAL && !object_matches(&request->result,type->name)) ||
        (request->result_kind==INV_ARRAY && !array_value_matches(&request->result,type,0)) ||
        (request->result_kind!=INV_NOMINAL && request->result_kind!=INV_VOID &&
         rxvm_value_native_ops(&request->result)) ||
        !value_cost(&request->result,&budget,0)) {
        valid_completion = 0;
    }
    shift = target->contract.kind == RX_CONTRACT_METHOD ? 1u : 0u;
    vararg = target->contract.arg_count && target->contract.args[target->contract.arg_count - 1].vararg;
    fixed = target->contract.arg_count - (vararg ? 1u : 0u);
    if (valid_completion && shift && request->count > 0) {
        if (!object_matches(&request->cells[0], target->owner_wire) ||
            !value_cost(&request->cells[0], &budget, 0)) valid_completion = 0;
    }
    for (i = shift; valid_completion && i < request->extent && i < request->count; ++i) {
        const rx_contract_arg *formal = &target->contract.args[(i - shift) < fixed ? (i - shift) : fixed];
        if (request->presence[i] && formal->by_reference) {
            rx_contract_type ftype = formal->type;
            if (formal->vararg) { ftype.dimensions = 0; ftype.ranges = NULL; }
            if (!raw_cell_matches_contract_type(&request->cells[i], &ftype, &budget))
                valid_completion = 0;
        }
    }
    if (!valid_completion) {
        request->state=INV_FAILED;
        set_null_string(&payload,"Target returned an incompatible or oversized invocation value");
        rxvm_invoke_failure_event(&request->event,SIGNAL_INVALID_ARGUMENTS,request->origin_module,request->origin_address,&payload);
        clear_value(&payload);
        clear_value(&request->result);
        clear_window(request);
    } else {
        request->state=INV_COMPLETE;
        if (request->result_kind==INV_VOID) clear_value(&request->result);
    }
}
void rxvm_invoke_fail(rxvm_invocation *request, const value *event) {
    if (!request || request->state!=INV_RUNNING) return;
    if (event) copy_value(&request->event,(value *)event);
    request->state=INV_FAILED;
    clear_value(&request->result);
}
void rxvm_invoke_abandon(rxvm_invocation *request) {
    size_t i;
    if (!request) return;
    if (request->state==INV_RUNNING) request->state=INV_DISCARDED;
    for (i = 0; i < request->count; ++i)
        release_value_reference_lifetime(&request->cells[i]);
    if (request->state!=INV_COMPLETE) clear_window(request);
}
void rxvm_invoke_unpin(rxvm_invocation *request) { if (request) release_resource(&request->base); }
#define INV_CLASS(owner) ADDCLASS(owner);
#define INV_FACTORY(fn,owner,type,args) ADDFACTORYPROC(fn,owner,type,args);
#define INV_METHOD(fn,owner,member,type,args) ADDMETHODPROC(fn,owner,member,type,args);
#define INV_FUNCTION(fn,name,type,args) ADDPROC(fn,name,"b",type,args);
static void register_invocation(void) {
    UNIQUE_CAPABILITY_FUNCTION_NAME(PLUGIN_ID)();
#endif
    INV_CLASS("rxinvoke.scalar")
    INV_CLASS("rxinvoke.catalogue")
    INV_CLASS("rxinvoke.binding")
    INV_CLASS("rxinvoke.invocation")
    INV_FACTORY(make_catalogue,"rxinvoke.catalogue",".rxinvoke..catalogue","names=.string[],results=.string[],args=.string[],providers=.string[]")
    INV_FUNCTION(make_member_catalogue,"rxinvoke.member_catalogue",".rxinvoke..catalogue","names=.string[],kinds=.int[],owners=.string[],results=.string[],args=.string[],providers=.string[]")
    INV_FACTORY(make_binding,"rxinvoke.binding",".rxinvoke..binding","catalogue=.rxinvoke..catalogue,index=.int")
    INV_FUNCTION(make_absent,"rxinvoke.absent",".rxinvoke..scalar","")
    INV_FUNCTION(make_integer,"rxinvoke.integer",".rxinvoke..scalar","value=.int")
    INV_FUNCTION(make_boolean,"rxinvoke.boolean",".rxinvoke..scalar","value=.boolean")
    INV_FUNCTION(make_float,"rxinvoke.floating",".rxinvoke..scalar","value=.float")
    INV_FUNCTION(make_decimal,"rxinvoke.decimal",".rxinvoke..scalar","value=.decimal")
    INV_FUNCTION(make_text,"rxinvoke.text",".rxinvoke..scalar","value=.string")
    INV_FUNCTION(make_binary,"rxinvoke.binary",".rxinvoke..scalar","value=.binary")
    INV_FUNCTION(make_nominal,"rxinvoke.nominal",".rxinvoke..scalar","value=.object,typename=.string")
    INV_FUNCTION(make_array,"rxinvoke.array",".rxinvoke..scalar","typename=.string,size=.int")
    INV_METHOD(scalar_tag,"rxinvoke.scalar","kind",".string","")
    INV_METHOD(scalar_integer,"rxinvoke.scalar","asint",".int","")
    INV_METHOD(scalar_boolean,"rxinvoke.scalar","asboolean",".boolean","")
    INV_METHOD(scalar_float,"rxinvoke.scalar","asfloat",".float","")
    INV_METHOD(scalar_decimal,"rxinvoke.scalar","asdecimal",".decimal","")
    INV_METHOD(scalar_text,"rxinvoke.scalar","astext",".string","")
    INV_METHOD(scalar_binary,"rxinvoke.scalar","asbinary",".binary","")
    INV_METHOD(scalar_nominal,"rxinvoke.scalar","asnominal",".object","")
    INV_METHOD(scalar_array_len,"rxinvoke.scalar","arraylen",".int","")
    INV_METHOD(scalar_array_get,"rxinvoke.scalar","arrayget",".rxinvoke..scalar","index=.int")
    INV_METHOD(scalar_array_set,"rxinvoke.scalar","arrayset",".void","index=.int,item=.rxinvoke..scalar")
    INV_FUNCTION(prepare_invocation,"rxinvoke.prepare",".rxinvoke..invocation","binding=.rxinvoke..binding,cells=.rxinvoke..scalar[],presence=.int[],extent=.int,bytebudget=.int")
    INV_FUNCTION(invoke_once,"rxinvoke.invoke",".void","invocation=.rxinvoke..invocation")
    INV_METHOD(invocation_state_get,"rxinvoke.invocation","state",".string","")
    INV_METHOD(invocation_extent_get,"rxinvoke.invocation","extent",".int","")
    INV_METHOD(invocation_present_get,"rxinvoke.invocation","present",".boolean","index=.int")
    INV_METHOD(invocation_kind_get,"rxinvoke.invocation","kind",".string","")
    INV_METHOD(invocation_result_get,"rxinvoke.invocation","result",".rxinvoke..scalar","")
    INV_METHOD(invocation_argument_get,"rxinvoke.invocation","argument",".rxinvoke..scalar","index=.int")
    INV_METHOD(invocation_event_get,"rxinvoke.invocation","event",".object","")
    INV_METHOD(invocation_discard,"rxinvoke.invocation","discard",".void","")
#ifdef DECL_ONLY
};
const size_t rxvm_invoke_binding_count=sizeof(rxvm_invoke_bindings)/sizeof(rxvm_invoke_bindings[0]);
#else
}
#if defined(CREXX_VM_SINGLE_THREADED)
void rxvm_invoke_init(void) { static int initialized; if (!initialized) { register_invocation(); initialized=1; } }
#elif defined(_WIN32)
static INIT_ONCE invocation_once=INIT_ONCE_STATIC_INIT;
static BOOL CALLBACK initialize_invocation(PINIT_ONCE once,PVOID parameter,PVOID *context) {
    (void)once; (void)parameter; (void)context; register_invocation(); return TRUE;
}
void rxvm_invoke_init(void) { (void)InitOnceExecuteOnce(&invocation_once,initialize_invocation,NULL,NULL); }
#else
static pthread_once_t invocation_once=PTHREAD_ONCE_INIT;
void rxvm_invoke_init(void) { (void)pthread_once(&invocation_once,register_invocation); }
#endif
#endif

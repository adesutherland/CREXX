/* cREXX License (MIT). Mandatory VM-core metadata, shared with the compiler. */
#include "rxcore_bindings.h"
#include "rxbin.h"
#include "rxsignature.h"
#include "../interpreter/rxvmparse_bindings.h"
#include "../interpreter/rxvminvoke.h"
#include "../interpreter/rxvmroots.h"
#include <string.h>

static enum rx_core_binding_class match_binding(
        const char *provider, const char *symbol, const char *options,
        const char *type, const char *args, const char *core_provider,
        const char *core_symbol, const char *core_type, const char *core_args) {
    int option_match, type_match, args_match;
    if (strcmp(symbol, core_symbol) != 0) return RX_CORE_BINDING_EXTERNAL;
    if (strcmp(provider, core_provider) != 0) return RX_CORE_BINDING_CONFLICT;
    option_match = rx_sig_provider_text_equal(options, "b");
    type_match = rx_sig_provider_text_equal(type, core_type);
    args_match = rx_sig_provider_text_equal(args, core_args);
    if (option_match < 0 || type_match < 0 || args_match < 0) return RX_CORE_BINDING_ERROR;
    return option_match && type_match && args_match
            ? RX_CORE_BINDING_MANDATORY : RX_CORE_BINDING_CONFLICT;
}

enum rx_core_binding_class rx_core_binding_classify(
        const char *provider, const char *symbol, const char *options,
        const char *type, const char *args) {
    size_t i;
    enum rx_core_binding_class result;
    if (!provider || !symbol || !options || !type || !args)
        return RX_CORE_BINDING_CONFLICT;
    for (i = 0; i < rxvm_parse_cursor_binding_count; ++i) {
        const rxvm_parse_binding *binding = &rxvm_parse_cursor_bindings[i];
        if (binding->kind != RXVM_PARSE_BIND_FUNCTION) continue;
        result = match_binding(provider, symbol, options, type, args,
                rxvm_parse_cursor_provider_id, binding->symbol, binding->type, binding->args);
        if (result != RX_CORE_BINDING_EXTERNAL) return result;
    }
    for (i = 0; i < rxvm_invoke_binding_count; ++i) {
        const rxvm_invoke_binding *binding = &rxvm_invoke_bindings[i];
        if (binding->kind != RXVM_INVOKE_BIND_FUNCTION) continue;
        result = match_binding(provider, symbol, options, type, args,
                rxvm_invoke_provider_id, binding->symbol, binding->type, binding->args);
        if (result != RX_CORE_BINDING_EXTERNAL) return result;
    }
    for (i = 0; i < rxvm_roots_binding_count; ++i) {
        const rxvm_core_func_binding *binding = &rxvm_roots_bindings[i];
        result = match_binding(provider, symbol, options, type, args,
                binding->provider_id, binding->symbol, binding->type, binding->args);
        if (result != RX_CORE_BINDING_EXTERNAL) return result;
    }
    if (!strcmp(provider, rxvm_parse_cursor_provider_id) ||
        !strcmp(provider, rxvm_invoke_provider_id) ||
        !strcmp(provider, rxvm_roots_provider_id) ||
        !strcmp(provider, rxvm_checkpoint_provider_id)) return RX_CORE_BINDING_CONFLICT;
    return RX_CORE_BINDING_EXTERNAL;
}

static int provider_letter_or_digit(unsigned char c) {
    return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
           (c >= '0' && c <= '9');
}

int rx_provider_id_valid(const char *provider_id) {
    const unsigned char *p = (const unsigned char *)provider_id;
    if (!p || !provider_letter_or_digit(*p)) return 0;
    while (*++p) {
        if (!provider_letter_or_digit(*p) && *p != '.' && *p != '_' && *p != '-')
            return 0;
    }
    return 1;
}

/* Records in a native RXBIN pool start on eight-byte boundaries. Check the
 * extent before interpreting the header or using its declared payload size. */
static const chameleon_constant *pool_record(const unsigned char *pool, size_t size,
                                              size_t offset, size_t minimum) {
    const chameleon_constant *record;
    if (!pool || (offset & 7u) || offset > size || size - offset < minimum)
        return NULL;
    record = (const chameleon_constant *)(pool + offset);
    if (record->size_in_pool < minimum || record->size_in_pool > size - offset)
        return NULL;
    return record;
}

static const char *binding_string(const unsigned char *pool, size_t size, size_t offset) {
    const size_t header = offsetof(string_constant, string);
    const string_constant *s = (const string_constant *)pool_record(pool, size, offset, header + 1u);
    if (!s || s->base.type != STRING_CONST || s->string_len >= s->base.size_in_pool - header ||
        s->string[s->string_len] != '\0' || memchr(s->string, 0, s->string_len)) return NULL;
    return s->string;
}

typedef struct function_slot {
    const char *name;
    const meta_func_constant *function;
} function_slot;

static unsigned char symbol_byte(unsigned char c, int ignore_case) {
    if (ignore_case && c >= 'A' && c <= 'Z') return (unsigned char)(c + ('a' - 'A'));
    return c;
}

static int symbol_equal(const char *left, const char *right, int ignore_case) {
    if (!ignore_case) return strcmp(left, right) == 0;
    while (*left && symbol_byte((unsigned char)*left, 1) == symbol_byte((unsigned char)*right, 1)) {
        ++left;
        ++right;
    }
    return *left == *right;
}

/* Both insertion and lookup stop at the first equal name or empty slot.
 * Capacity is a power of two with room for every META_FUNC and an empty slot. */
static function_slot *find_function_slot(function_slot *slots, size_t capacity,
                                         const char *name, int ignore_case) {
    const unsigned char *p = (const unsigned char *)name;
    uint32_t hash = UINT32_C(2166136261);
    size_t slot;
    while (*p) {
        hash ^= symbol_byte(*p++, ignore_case);
        hash *= UINT32_C(16777619);
    }
    slot = (size_t)hash & (capacity - 1u);
    while (slots[slot].name && !symbol_equal(slots[slot].name, name, ignore_case))
        slot = (slot + 1u) & (capacity - 1u);
    return &slots[slot];
}

static enum rx_provider_status pair_provider(
        const unsigned char *pool, size_t size, const meta_provider_constant *provider,
        function_slot *slots, size_t capacity, int ignore_case, rx_provider_binding *out) {
    const meta_func_constant *function;
    out->provider_id = binding_string(pool, size, provider->provider);
    out->symbol = binding_string(pool, size, provider->symbol);
    out->flags = provider->flags;
    if (!out->provider_id || !out->symbol || !*out->symbol ||
        (out->flags & ~RXBIN_PROVIDER_KNOWN_FLAGS)) return RX_PROVIDER_MALFORMED;
    if (!rx_provider_id_valid(out->provider_id)) return RX_PROVIDER_INVALID_ID;
    function = slots ? find_function_slot(slots, capacity, out->symbol, ignore_case)->function : NULL;
    if (!function) return RX_PROVIDER_MISSING_FUNCTION;
    out->function = function;
    out->options = binding_string(pool, size, function->option);
    out->type = binding_string(pool, size, function->type);
    out->args = binding_string(pool, size, function->args);
    if (!out->options || !out->type || !out->args) return RX_PROVIDER_MALFORMED;
    out->classification = rx_core_binding_classify(out->provider_id, out->symbol,
                                                   out->options, out->type, out->args);
    if (out->classification == RX_CORE_BINDING_ERROR) return RX_PROVIDER_OOM;
    if (out->classification == RX_CORE_BINDING_CONFLICT) return RX_PROVIDER_CONFLICT;
    return RX_PROVIDER_OK;
}

enum rx_provider_status rx_provider_bindings_visit(
        const void *const_pool, size_t const_size, int meta_head,
        int ignore_symbol_case, int (*visit)(const rx_provider_binding *, void *),
        void *context, rx_provider_binding *detail) {
    const unsigned char *pool = (const unsigned char *)const_pool;
    const meta_entry *entry;
    function_slot *slots = NULL;
    size_t functions = 0, remaining = const_size / 8u + 1u, capacity = 1u;
    int offset = meta_head, previous = -1, has_providers = 0;
    enum rx_provider_status status = RX_PROVIDER_OK;
    if (detail) memset(detail, 0, sizeof(*detail));
    if (meta_head != -1 && ((uintptr_t)pool & 7u)) return RX_PROVIDER_MALFORMED;
    while (offset >= 0 && remaining) {
        --remaining;
        entry = (const meta_entry *)pool_record(pool, const_size, (size_t)offset, sizeof(*entry));
        if (!entry || entry->prev != previous || entry->base.type < META_FUNC ||
            entry->base.type > META_EXTENDS) return RX_PROVIDER_MALFORMED;
        if (entry->base.type == META_FUNC) {
            if (entry->base.size_in_pool < sizeof(meta_func_constant)) return RX_PROVIDER_MALFORMED;
            ++functions;
        } else if (entry->base.type == META_PROVIDER) {
            if (entry->base.size_in_pool < sizeof(meta_provider_constant)) return RX_PROVIDER_MALFORMED;
            has_providers = 1;
        }
        previous = offset;
        offset = entry->next;
    }
    if (offset != -1) return RX_PROVIDER_MALFORMED;
    if (!has_providers) return RX_PROVIDER_OK;

    /* The checked immutable chain now permits simple replays without any
     * visited array. Size the hash once to a load factor of at most one half. */
    if (functions) {
        while (capacity / 2u < functions) {
            if (capacity > SIZE_MAX / 2u) return RX_PROVIDER_OOM;
            capacity *= 2u;
        }
        if (capacity > SIZE_MAX / sizeof(*slots)) return RX_PROVIDER_OOM;
        slots = (function_slot *)calloc(capacity, sizeof(*slots));
        if (!slots) return RX_PROVIDER_OOM;
        for (offset = meta_head; offset != -1; offset = entry->next) {
            const meta_func_constant *function;
            const char *name;
            function_slot *slot;
            entry = (const meta_entry *)(pool + offset);
            if (entry->base.type != META_FUNC) continue;
            function = (const meta_func_constant *)entry;
            name = binding_string(pool, const_size, function->symbol);
            if (!name || !*name) {
                status = RX_PROVIDER_MALFORMED;
                goto done;
            }
            slot = find_function_slot(slots, capacity, name, ignore_symbol_case);
            if (!slot->name) {
                slot->name = name;
                slot->function = function;
            }
        }
    }
    for (offset = meta_head; offset != -1; offset = entry->next) {
        rx_provider_binding binding = {0};
        entry = (const meta_entry *)(pool + offset);
        if (entry->base.type != META_PROVIDER) continue;
        status = pair_provider(pool, const_size, (const meta_provider_constant *)entry,
                               slots, capacity, ignore_symbol_case, &binding);
        if (status == RX_PROVIDER_OK && visit && !visit(&binding, context))
            status = RX_PROVIDER_VISITOR_FAILED;
        if (status != RX_PROVIDER_OK) {
            if (detail) *detail = binding;
            break;
        }
    }
done:
    free(slots);
    return status;
}

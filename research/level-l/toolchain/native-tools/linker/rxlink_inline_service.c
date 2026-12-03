/* cREXX License (MIT). Frozen native selection, one B/L transformation. */
#include "rxlink_inline_service.h"
#include "rxdadism.h"
#include "rxinline_recipe.h"
#include "rxsha256.h"
#include "rxvml.h"
#include "rxvml_inline_private.h"
#include "rxvmref.h"
#include "../../../../../binutils/include/rxflags.h"
#include "../../../../../binutils/rxbin_inline_private.h"
#include "platform.h"

#include <errno.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifdef _WIN32
#include <windows.h>
#include <direct.h>
#else
#include <unistd.h>
#endif

#ifndef LL_RXAS_CATALOG_FINGERPRINT
#error Native and B/L inline adapters require the same catalogue fingerprint
#endif

#define INLINE_MAX_SOURCE (64u * 1024u * 1024u)
#define INLINE_MAX_MODULES 100000u
#define INLINE_MAX_ROWS 1000000u
#define INLINE_MAX_WORK 1000000u

struct rxlink_inline_messages {
    char *text;
    size_t length, capacity;
};

void rxlink_inline_messages_emit(const rxlink_inline_messages *messages) {
    if (messages && messages->length)
        (void)fwrite(messages->text, 1u, messages->length, stderr);
}

void rxlink_inline_messages_free(rxlink_inline_messages *messages) {
    if (messages) { free(messages->text); free(messages); }
}

typedef struct inline_work {
    size_t remaining;
    int limited;
} inline_work;

static int inline_take(inline_work *work, size_t amount) {
    if (amount > work->remaining) { work->limited = 1; return 0; }
    work->remaining -= amount;
    return 1;
}

typedef struct inline_module {
    module_file *source;
    module_file *original;
    module_file *candidate;
    module_file rebased;
    int owns_rebased;
    char *input;
    char *output;
    char owner[96];
    int changed;
    size_t source_bytes;
    size_t candidate_bytes;
} inline_module;

static int inline_error(const char *message) {
    fprintf(stderr, "RXLINK_INLINE_SERVICE: %s\n", message);
    return 0;
}

static char *inline_path(const char *directory, const char *name) {
    size_t a = strlen(directory), b = strlen(name);
    char *result;
    if (a > SIZE_MAX - b - 2u) return NULL;
    result = (char *)malloc(a + b + 2u);
    if (result) snprintf(result, a + b + 2u, "%s/%s", directory, name);
    return result;
}

static char *inline_directory(void) {
#ifdef _WIN32
    wchar_t base[MAX_PATH], name[MAX_PATH];
    char *result;
    int length;
    DWORD size = GetTempPathW(MAX_PATH, base);
    if (!size || size >= MAX_PATH || !GetTempFileNameW(base, L"rxi", 0, name) ||
        !DeleteFileW(name) || !CreateDirectoryW(name, NULL)) return NULL;
    length = WideCharToMultiByte(CP_UTF8, 0, name, -1, NULL, 0, NULL, NULL);
    result = length ? (char *)malloc((size_t)length) : NULL;
    if (result) WideCharToMultiByte(CP_UTF8, 0, name, -1, result, length, NULL, NULL);
    else RemoveDirectoryW(name);
    return result;
#else
    const char *base = getenv("TMPDIR");
    char *result;
    size_t length;
    if (!base || !*base) base = "/tmp";
    length = strlen(base);
    if (length > SIZE_MAX - 24u) return NULL;
    result = (char *)malloc(length + 24u);
    if (result) {
        snprintf(result, length + 24u, "%s/rxlink-inline-XXXXXX", base);
        if (!mkdtemp(result)) { free(result); result = NULL; }
    }
    return result;
#endif
}

static int inline_equal(const char *left, const char *right, inline_work *work) {
    if (!left || !right) return left == right;
    while (*left && *right) {
        unsigned char a = (unsigned char)*left++, b = (unsigned char)*right++;
        if (!inline_take(work, 1u)) return 0;
        if (a >= 'A' && a <= 'Z') a = (unsigned char)(a + 'a' - 'A');
        if (b >= 'A' && b <= 'Z') b = (unsigned char)(b + 'a' - 'A');
        if (a != b) return 0;
    }
    return *left == *right;
}

static const chameleon_constant *inline_constant(const module_file *module,
                                                size_t offset) {
    const chameleon_constant *entry;
    if (!module || offset > module->header.constant_size ||
        module->header.constant_size - offset < sizeof(*entry)) return NULL;
    entry = (const chameleon_constant *)(module->constant + offset);
    if (entry->size_in_pool < sizeof(*entry) ||
        entry->size_in_pool > module->header.constant_size - offset) return NULL;
    return entry;
}

static const proc_constant *inline_proc(const module_file *module,
                                        size_t ordinal, size_t *offset, inline_work *work) {
    int current = module->header.proc_head;
    size_t n = 0u;
    while (current >= 0 && n <= INLINE_MAX_ROWS) {
        const chameleon_constant *entry = inline_constant(module, (size_t)current);
        const proc_constant *proc;
        if (!inline_take(work, 1u) || !entry || entry->type != PROC_CONST ||
            entry->size_in_pool < sizeof(proc_constant)) return NULL;
        proc = (const proc_constant *)entry;
        if (n++ == ordinal) { if (offset) *offset = (size_t)current; return proc; }
        current = proc->next;
    }
    return NULL;
}

static const proc_constant *inline_find_proc(const module_file *module,
        const char *name, size_t *ordinal, size_t *offset, inline_work *work) {
    size_t n;
    for (n = 0u; n <= INLINE_MAX_ROWS; ++n) {
        const proc_constant *proc = inline_proc(module, n, offset, work);
        if (!proc) return NULL;
        if (inline_equal(proc->name, name, work)) { if (ordinal) *ordinal = n; return proc; }
    }
    return NULL;
}

static const expose_proc_constant *inline_exposure(const module_file *module,
                                                  const proc_constant *proc) {
    const chameleon_constant *entry;
    if (!proc->exposed) return NULL;
    entry = inline_constant(module, proc->exposed);
    return entry && entry->type == EXPOSE_PROC_CONST
        ? (const expose_proc_constant *)entry : NULL;
}

/* Imported declarations belong to the exposure chain, not proc_head (the
 * executable-body/ordinal inventory). Recover only their exact owning
 * PROC<->EXPOSE_PROC pair; a matching spelling elsewhere in a pool is not an
 * imported target and cannot supply selected-provider authority. */
static const proc_constant *inline_find_import(const module_file *module,
        const char *name, size_t *offset, inline_work *work) {
    const proc_constant *found = NULL;
    size_t rows = 0u;
    int at = module->header.expose_head;
    while (at >= 0) {
        const chameleon_constant *entry = inline_constant(module, (size_t)at);
        if (!inline_take(work, 1u) || !entry || ++rows > INLINE_MAX_ROWS) return NULL;
        if (entry->type == EXPOSE_PROC_CONST) {
            const expose_proc_constant *exposure = (const expose_proc_constant *)entry;
            if (entry->size_in_pool < sizeof(*exposure)) return NULL;
            if (exposure->imported) {
                const chameleon_constant *definition = inline_constant(module, exposure->procedure);
                const proc_constant *procedure = (const proc_constant *)definition;
                if (!definition || definition->type != PROC_CONST ||
                    definition->size_in_pool < sizeof(*procedure) ||
                    procedure->start != SIZE_MAX || procedure->exposed != (size_t)at) return NULL;
                if (inline_equal(procedure->name, name, work)) {
                    if (found) { inline_error("selected imported procedure identity is ambiguous"); return NULL; }
                    found = procedure;
                    if (offset) *offset = exposure->procedure;
                }
            }
            at = exposure->next;
        } else if (entry->type == EXPOSE_REG_CONST) {
            if (entry->size_in_pool < sizeof(expose_reg_constant)) return NULL;
            at = ((const expose_reg_constant *)entry)->next;
        } else return NULL;
    }
    return at == -1 ? found : NULL;
}

static int inline_old_member(inline_module *modules, size_t count,
        const module_file *source, uint32_t member, size_t *provider, inline_work *work) {
    size_t i;
    int found = 0;
    if (!source->semantic_graph) return 0;
    for (i = 0u; i < count; ++i) {
        const module_file *candidate = modules[i].source;
        if (!inline_take(work, 1u)) return 0;
        if (candidate->semantic_graph != source->semantic_graph ||
            candidate->semantic_module_index != member) continue;
        if (found) return inline_error("existing inline provider identity is ambiguous");
        *provider = i; found = 1;
    }
    if (!found) return inline_error("existing inline provider is not selected");
    return 1;
}

static const string_constant *inline_binary(const module_file *module, size_t offset) {
    const chameleon_constant *entry = inline_constant(module, offset);
    const string_constant *binary = (const string_constant *)entry;
    return entry && entry->type == BINARY_CONST &&
           entry->size_in_pool >= offsetof(string_constant, string) &&
           binary->string_len <= entry->size_in_pool - offsetof(string_constant, string)
        ? binary : NULL;
}

static int inline_target_from(inline_module *modules, size_t count, size_t caller,
        const module_file *source, int old_image, size_t offset, size_t *provider,
        size_t *ordinal, size_t *target_offset, inline_work *work) {
    const chameleon_constant *entry = inline_constant(source, offset);
    const proc_constant *proc;
    const expose_proc_constant *exposed;
    size_t n, p;
    int found = 0;
    if (!entry) return 0;
    if (entry->type == BINARY_CONST) {
        const string_constant *binary = inline_binary(source, offset);
        rxinl_qualified_proc_view qualified;
        size_t member = 0u;
        if (!binary || !rxinl_qualified_proc_decode(binary->string, binary->string_len, &qualified) ||
            !qualified.sealed) return 0;
        if (old_image) {
            if (!inline_old_member(modules, count, source, qualified.image_module, &member, work)) return 0;
        } else {
            member = qualified.image_module;
            if (member >= count) return 0;
        }
        source = old_image ? modules[member].source : modules[member].original;
        proc = inline_proc(source,
                           qualified.provider_procedure, target_offset, work);
        if (!proc || proc->start >= source->header.instruction_size) return 0;
        *provider = member; *ordinal = qualified.provider_procedure;
        return 1;
    }
    if (entry->type != PROC_CONST || entry->size_in_pool < sizeof(proc_constant)) return 0;
    proc = (const proc_constant *)entry;
    if (proc->start != SIZE_MAX) {
        if (!inline_find_proc(source, proc->name, ordinal, target_offset, work)) return 0;
        *provider = caller;
        return 1;
    }
    exposed = inline_exposure(source, proc);
    if (!exposed || !exposed->imported) return 0;
    for (n = 0u; n < count; ++n) {
        for (p = 0u; p <= INLINE_MAX_ROWS; ++p) {
            size_t candidate_offset;
            const module_file *owner = old_image ? modules[n].source : modules[n].original;
            const proc_constant *candidate = inline_proc(owner, p, &candidate_offset, work);
            const expose_proc_constant *candidate_exposure;
            if (!candidate) break;
            if (candidate->start == SIZE_MAX) continue;
            candidate_exposure = inline_exposure(owner, candidate);
            if (!candidate_exposure || candidate_exposure->imported ||
                !inline_equal(candidate_exposure->index, exposed->index, work)) continue;
            if (found) return 0;
            *provider = n; *ordinal = p; *target_offset = candidate_offset; found = 1;
        }
    }
    return found;
}

static int inline_target(inline_module *modules, size_t count, size_t caller,
        size_t offset, size_t *provider, size_t *ordinal, size_t *target_offset, inline_work *work) {
    return inline_target_from(modules, count, caller, modules[caller].original, 0,
                              offset, provider, ordinal, target_offset, work);
}

/* These views are never executed or published. Preserve old pool/metadata and
 * graph-operand identities while appending only newly encoded inline leaves.
 * The selected namespace is established before snapshotting or discovering
 * any call binding. Ordinary binaries with equal bytes remain untouched. */
static int inline_rebase_binary(inline_module *item, const void *bytes,
        size_t length, size_t *used_bytes, size_t *new_offset, inline_work *work) {
    unsigned char *pool;
    string_constant *entry;
    size_t size, offset, code_bytes;
    if (!item->owns_rebased) {
        if (item->source->header.instruction_size > INLINE_MAX_SOURCE / sizeof(bin_code))
            return inline_error("selection rebase byte limit");
        code_bytes = item->source->header.instruction_size * sizeof(bin_code);
        if (code_bytes > INLINE_MAX_SOURCE - *used_bytes ||
            item->source->header.constant_size > INLINE_MAX_SOURCE - *used_bytes - code_bytes)
            return inline_error("selection rebase byte limit");
        if (!inline_take(work, item->source->header.instruction_size +
                                item->source->header.constant_size / 8u + 1u)) return 0;
        item->rebased = *item->source;
        item->rebased.instructions = malloc(code_bytes);
        item->rebased.constant = malloc(item->source->header.constant_size);
        item->rebased.shared_constant_pool = NULL;
        item->owns_rebased = 1;
        if (!item->rebased.instructions || !item->rebased.constant) return 0;
        memcpy(item->rebased.instructions, item->source->instructions, code_bytes);
        memcpy(item->rebased.constant, item->source->constant, item->source->header.constant_size);
        *used_bytes += code_bytes + item->source->header.constant_size;
        item->original = &item->rebased;
    }
    if (length > INLINE_MAX_SOURCE - offsetof(string_constant, string) - 7u)
        return inline_error("selection rebase byte limit");
    size = (offsetof(string_constant, string) + length + 7u) & ~(size_t)7u;
    if (size > INLINE_MAX_SOURCE - *used_bytes)
        return inline_error("selection rebase byte limit");
    if (!inline_take(work, size / 8u + 1u)) return 0;
    offset = item->rebased.header.constant_size;
    pool = (unsigned char *)realloc(item->rebased.constant, offset + size);
    if (!pool) return 0;
    item->rebased.constant = pool;
    entry = (string_constant *)(pool + offset);
    memset(entry, 0, size);
    entry->base.type = BINARY_CONST; entry->base.size_in_pool = size;
    entry->string_len = length; memcpy(entry->string, bytes, length);
    item->rebased.header.constant_size += size;
    item->rebased.header.constant_stored_size = item->rebased.header.constant_size;
    *new_offset = offset;
    *used_bytes += size;
    return 1;
}

static int inline_rebase_operand(inline_module *item, size_t operand,
        const void *bytes, size_t length, size_t *used_bytes, inline_work *work) {
    size_t offset;
    if (!inline_rebase_binary(item,bytes,length,used_bytes,&offset,work)) return 0;
    ((bin_code *)item->rebased.instructions)[operand].index = offset;
    return 1;
}

static int inline_rebase_inputs(inline_module *modules, size_t count, inline_work *work) {
    size_t m, used_bytes = 0u;
    for (m = 0u; m < count; ++m) {
        const module_file *source = modules[m].source;
        const bin_code *code = (const bin_code *)source->instructions;
        size_t at = 0u;
        int metadata = source->header.meta_head;
        while (metadata != -1) {
            const meta_entry *entry = (const meta_entry *)inline_constant(source,(size_t)metadata);
            if (!entry || !inline_take(work,1u)) return 0;
            if (entry->base.type == META_INLINED_PRIVATE) {
                const meta_inlined_private_constant *binding = (const meta_inlined_private_constant *)entry;
                const string_constant *binary = inline_binary(source,binding->provider);
                rxinl_module_ref_view ref;
                unsigned char *bytes = NULL;
                size_t length = 0u, provider, offset, k, matches = 0u;
                char spelling[32];
                int ok;
                if (!binary || !rxinl_module_ref_decode(binary->string,binary->string_len,&ref)) goto invalid;
                if (ref.sealed || ref.self_relative) {
                    if ((ref.self_relative && ref.sealed && ref.image_module != source->semantic_module_index) ||
                        !inline_old_member(modules,count,source,ref.self_relative ? source->semantic_module_index : ref.image_module,&provider,work))
                        goto invalid;
                } else {
                    if (ref.selector[0] == '@') goto invalid;
                    provider = 0u;
                    for (k = 0u; k < count; k++) {
                        const char *name = modules[k].source->name;
                        size_t len = strlen(name);
                        if (!inline_take(work,len + 1u)) return 0;
                        if (len == ref.selector_length && !memcmp(name,ref.selector,len)) { provider = k; matches++; }
                    }
                    if (matches != 1u) goto invalid;
                }
                if (binding->global_index >= (uint32_t)modules[provider].source->header.globals) goto invalid;
                snprintf(spelling,sizeof(spelling),"@%lu",(unsigned long)provider);
                ok = rxinl_module_ref_from_text(ref.self_relative ? "self" : spelling,&bytes,&length) &&
                     rxinl_module_ref_seal(bytes,length,(uint32_t)provider) &&
                     inline_rebase_binary(&modules[m],bytes,length,&used_bytes,&offset,work);
                free(bytes);
                if (!ok) return 0;
                ((meta_inlined_private_constant *)((unsigned char *)modules[m].rebased.constant + metadata))->provider = offset;
            }
            metadata = entry->next;
        }
        while (at < source->header.instruction_size) {
            int opcode = code[at].instruction.opcode;
            OpFormat format = rxbin_opcode_format(opcode);
            size_t width = rxop_format_operand_count(format), j;
            if (!inline_take(work, width + 1u) || width >= source->header.instruction_size - at)
                return 0;
            for (j = 0u; j < width; ++j) {
                const string_constant *binary;
                unsigned char *bytes = NULL;
                size_t length = 0u, provider, ordinal, target_offset;
                char spelling[64];
                int ok;
                if (rxop_operand_relocation(opcode, (unsigned int)j) == RXOP_RELOC_MODULE) {
                    rxinl_module_ref_view ref;
                    binary = inline_binary(source, code[at + j + 1u].index);
                    if (!binary || !rxinl_module_ref_decode(binary->string, binary->string_len, &ref) ||
                        j + 1u >= width || code[at + j + 2u].iconst < 0) goto invalid;
                    if (ref.self_relative) {
                        if (ref.sealed && ref.image_module != source->semantic_module_index) goto invalid;
                        if (!inline_old_member(modules, count, source, source->semantic_module_index, &provider, work)) goto invalid;
                    } else if (!ref.sealed ||
                               !inline_old_member(modules, count, source, ref.image_module, &provider, work)) goto invalid;
                    if ((uint64_t)code[at + j + 2u].iconst >= (uint64_t)modules[provider].source->header.globals) goto invalid;
                    snprintf(spelling, sizeof(spelling), "@%lu", (unsigned long)provider);
                    ok = rxinl_module_ref_from_text(ref.self_relative ? "self" : spelling, &bytes, &length) &&
                         rxinl_module_ref_seal(bytes, length, (uint32_t)provider);
                } else if (rxop_format_operand_type(format, j) == OP_FUNC) {
                    const chameleon_constant *entry = inline_constant(source, code[at + j + 1u].index);
                    if (!entry) goto invalid;
                    if (entry->type != BINARY_CONST) continue;
                    if (!inline_target_from(modules, count, m, source, 1,
                            code[at + j + 1u].index, &provider, &ordinal, &target_offset, work)) goto invalid;
                    snprintf(spelling, sizeof(spelling), "@%lu::%lu", (unsigned long)provider, (unsigned long)ordinal);
                    ok = rxinl_qualified_proc_from_text(spelling, &bytes, &length) &&
                         rxinl_qualified_proc_seal(bytes, length);
                } else continue;
                if (ok) ok = inline_rebase_operand(&modules[m], at + j + 1u, bytes, length, &used_bytes, work);
                free(bytes);
                if (!ok) return 0;
            }
            at += width + 1u;
        }
    }
    return 1;
invalid:
    return inline_error("existing inline identity is unsealed or mismatched before rebase");
}

static int inline_snapshot(inline_module *item, size_t ordinal) {
    FILE *file = fopen(item->input, "wb");
    bin_space space;
    rx_sha256_context hash;
    unsigned char digest[RX_SHA256_DIGEST_SIZE];
    size_t n;
    long length;
    if (!file) return 0;
    memset(&space, 0, sizeof(space));
    space.globals = item->original->header.globals;
    space.inst_size = item->original->header.instruction_size;
    space.const_size = item->original->header.constant_size;
    space.binary = (bin_code *)item->original->instructions;
    space.const_pool = item->original->constant;
    disassemble(&space, item->original, file, 0);
    length = ftell(file);
    if (ferror(file) || length < 0 || (unsigned long)length > INLINE_MAX_SOURCE) { fclose(file); return 0; }
    if (fclose(file) != 0) return 0;
    item->source_bytes = (size_t)length;
    rx_sha256_init(&hash);
    rx_sha256_update(&hash, item->original->name, strlen(item->original->name));
    rx_sha256_update(&hash, item->original->instructions,
                     item->original->header.instruction_size * sizeof(bin_code));
    rx_sha256_update(&hash, item->original->constant, item->original->header.constant_size);
    rx_sha256_final(&hash, digest);
    snprintf(item->owner, sizeof(item->owner), "module.%lu.", (unsigned long)ordinal);
    n = strlen(item->owner);
    for (ordinal = 0u; ordinal < sizeof(digest); ++ordinal)
        snprintf(item->owner + n + ordinal * 2u, sizeof(item->owner) - n - ordinal * 2u,
                 "%02x", (unsigned)digest[ordinal]);
    return 1;
}

/* Capabilities refer to this request node, not to a stack frame. Tokens can be
 * copied, but teardown marks the node dead before any enrolled owner expires.
 * A dead node retains no VM values and is freed by its last token finalizer. */
typedef struct inline_owner {
    rxvml_value *reference, *ir, *profile;
    rxinteger revision, profile_identity;
    size_t first_row, row_count, generation, ordinal;
} inline_owner;
typedef struct inline_authority_row {
    size_t phase, caller, provider;
    rxinteger operation, procedure, typeoperation;
    int startup;
} inline_authority_row;
typedef struct inline_load_range { size_t first, last; } inline_load_range;
typedef struct inline_owned_entry {
    const char *member, *descriptor;
    int method;
    rxvml_inline_procedure *pin;
} inline_owned_entry;
typedef struct inline_authority {
    size_t references;
    int live;
    rxvml_context *ctx;
    rxvml_value *session;
    rxvml_value **sources, **requests;
    inline_owner *owners;
    size_t count, caller, owner_count, owner_sets, active_phase;
    /* Native selected target inputs, in immutable output-module order. These
     * are separate from the helper modules loaded into the analysis VM. */
    inline_module *modules;
    inline_authority_row *rows;
    size_t row_count, row_capacity;
    size_t profile_reuses, fact_reuses, profile_invalidations;
    const inline_load_range *ranges;
    size_t range_count;
    inline_owned_entry entries[64];
    size_t entry_count;
    inline_work *work;
    rxlink_inline_messages *messages;
    const char *failure, *failed_descriptor;
    size_t failure_image, failure_record;
    int enrolling, enrollment_check;
    size_t enrollment_check_argc;
} inline_authority;
typedef struct inline_capability {
    inline_authority *request;
    size_t row;
} inline_capability;

static void inline_token_copy(void *destination, void *source);
static void inline_token_finalize(void *item);
static const rxvm_native_payload_ops inline_token_ops = {
    "rxlink.inline.owner.v1", inline_token_copy, inline_token_finalize
};

static int inline_token_read(rxvml_value *value, inline_capability *token) {
    const rxvm_native_payload_ops *ops = NULL;
    size_t length = 0u;
    void *bytes = rxvml_get_native_payload(value, &length, &ops, NULL);
    if (!bytes || ops != &inline_token_ops || length != sizeof(*token)) return 0;
    memcpy(token, bytes, sizeof(*token));
    return token->request != NULL;
}
static void inline_authority_release(inline_authority *request) {
    if (request && !--request->references) free(request);
}
static int inline_token_write(rxvml_value *value, inline_authority *request,
                              size_t row) {
    inline_capability token;
    token.request = request; token.row = row;
    ++request->references;
    if (rxvml_set_native_payload(value, &token, sizeof(token), &inline_token_ops, 0)) {
        inline_authority_release(request); return 0;
    }
    return 1;
}
static void inline_token_copy(void *destination, void *source) {
    inline_capability token;
    if (inline_token_read(source, &token))
        (void)inline_token_write(destination, token.request, token.row);
}
static void inline_token_finalize(void *item) {
    inline_capability token;
    if (inline_token_read(item, &token)) inline_authority_release(token.request);
}

static int inline_reject(inline_authority *request, const char *reason) {
    if (!request->failure) request->failure = reason;
    return 0;
}

static int inline_owned_call(inline_authority *request, const char *member,
        const char *descriptor, int method, rxvml_value *receiver,
        size_t count, rxvml_value **arguments, rxvml_value **result) {
    size_t i;
    inline_owned_entry *entry = NULL;
    for (i = 0u; i < request->entry_count; ++i) {
        if (request->entries[i].method == method &&
            !strcmp(request->entries[i].member, member) &&
            !strcmp(request->entries[i].descriptor, descriptor)) {
            entry = &request->entries[i]; break;
        }
    }
    if (!entry) {
        rxvml_inline_procedure *selected = NULL;
        if (request->entry_count >= sizeof(request->entries) / sizeof(request->entries[0])) {
            request->failed_descriptor = descriptor;
            return inline_reject(request, "helper.entry.limit");
        }
        for (i = 0u; i < request->range_count; ++i) {
            rxvml_inline_procedure *candidate = NULL;
            int status = rxvml_inline_resolve_owned(request->ctx,
                    request->ranges[i].first, request->ranges[i].last,
                    member, descriptor, method, &candidate);
            if (status < 0 || (status == 0 && selected)) {
                rxvml_inline_procedure_free(candidate);
                rxvml_inline_procedure_free(selected);
                request->failed_descriptor = descriptor;
                return inline_reject(request, "helper.entry.invalid.or.ambiguous");
            }
            if (status == 0) selected = candidate;
        }
        if (!selected) {
            request->failed_descriptor = descriptor;
            return inline_reject(request, "helper.entry.absent");
        }
        entry = &request->entries[request->entry_count++];
        entry->member = member; entry->descriptor = descriptor;
        entry->method = method; entry->pin = selected;
    }
    /* These fixed B/L calls supply every argument in their descriptor. VM
     * value setters leave ABI status explicit; an otherwise live reference
     * without VAL is an omitted optional argument to compiled B code. Match
     * the compiler's supplied, nondisposable argument status before entry. */
    for (i = 0u; i < count; ++i) {
        if (!arguments || !arguments[i]) return inline_reject(request, "helper.argument.absent");
        ((value *)arguments[i])->status.all_type_flags = RXFLAGS_PUBLIC_WRITE(
                ((value *)arguments[i])->status.all_type_flags, REGTP_VAL);
    }
    if (rxvml_inline_call_owned(request->ctx, entry->pin, receiver,
            count, arguments, result) != 0) {
        request->failed_descriptor = descriptor;
        return inline_reject(request, "helper.invocation.failed");
    }
    return 1;
}
static int inline_request_call(inline_authority *request, const char *descriptor,
        size_t count, rxvml_value **arguments, rxvml_value **result) {
    return inline_owned_call(request, "llinliner2", descriptor, 1,
            request->session, count, arguments, result);
}
static rxvml_value *inline_number(rxvml_context *ctx, size_t number) {
    rxvml_value *result;
    if (number > (size_t)LLONG_MAX) return NULL;
    result = rxvml_value_new(ctx);
    if (result) rxvml_set_int(result, (rxinteger)number);
    return result;
}
static rxvml_value *inline_text(rxvml_context *ctx, const char *text) {
    rxvml_value *result = rxvml_value_new(ctx);
    if (result && rxvml_set_str(result, text, strlen(text))) {
        rxvml_value_free(result); return NULL;
    }
    return result;
}
static value *inline_dereference(rxvml_value *reference) {
    return reference ? rxvm_reference_cell_target(
            ((value *)reference)->reference_payload) : NULL;
}
/* Host-held values own these targets until the complete selected request ends.
 * Use ordinary reference identities; no new VM or installed API is needed. */
static rxvml_value *inline_reference(rxvml_context *ctx, rxvml_value *target) {
    rxvml_value *reference = rxvml_value_new(ctx);
    rxvm_reference_cell *cell;
    if (!reference) return NULL;
    cell = rxvm_reference_identity_for((value *)target, RXVM_REF_OWNER_NONE,
            target, 0u, "rxlink selected owner");
    if (!cell) { rxvml_value_free(reference); return NULL; }
    rxvm_reference_value_set_payload((value *)reference, cell);
    return reference;
}
/* These fixed owned descriptors return a .string component. A copied empty
 * string needs no backing allocation; the public extractor requires one. */
static int inline_string_value(inline_authority *request, rxvml_value *item,
        const char **text, size_t *length) {
    if (!item) return 0;
    if (((value *)item)->string_length == 0u) {
        *text = ""; *length = 0u; return 1;
    }
    return rxvml_to_str(request->ctx, item, text, length) == 0;
}
static int inline_value_equal(inline_authority *request, rxvml_value *value,
                               const char *expected) {
    const char *text = NULL;
    size_t length = 0u, wanted = strlen(expected);
    return inline_string_value(request, value, &text, &length) &&
        length == wanted && (!length || !memcmp(text, expected, length));
}
static void inline_report(inline_authority *request, rxvml_value *message) {
    const char *text = NULL;
    size_t length = 0u;
    if (inline_string_value(request, message, &text, &length) && length)
        fprintf(stderr, "RXLINK_INLINE_SERVICE: %.*s\n",
                (int)(length > 2048u ? 2048u : length), text);
}
static int inline_integer_call(inline_authority *request, const char *member,
        const char *descriptor, rxvml_value *receiver, size_t argc,
        rxvml_value **arguments, rxinteger *number) {
    rxvml_value *result = NULL;
    int ok = inline_owned_call(request, member, descriptor, 1, receiver,
            argc, arguments, &result) && result &&
        !rxvml_to_int(request->ctx, result, number);
    rxvml_value_free(result); return ok;
}
static int inline_request_ordinal(inline_authority *request,
        const char *descriptor, size_t ordinal, rxvml_value **result) {
    rxvml_value *argument = inline_number(request->ctx, ordinal);
    int ok = argument && inline_request_call(request, descriptor,
            1u, &argument, result);
    rxvml_value_free(argument); return ok;
}

/* Read the actual module and IR through the fixed trusted owning accessors.
 * Comparing only a live wrapper cell or caller-supplied identity is unsafe. */
static int inline_owner_read(inline_authority *request, rxvml_value *reference,
        rxinteger *revision, rxvml_value **ir) {
    value *owner = inline_dereference(reference);
    rxinteger valid = 0;
    if (!owner) return inline_reject(request, "owner.reference.expired");
    if (!inline_integer_call(request, "lltarget",
            "rxsig1|lltarget.module.valid|.int|", owner, 0u, NULL, &valid)) return 0;
    if (valid != 1) return inline_reject(request, "owner.module.invalid");
    if (!inline_integer_call(request, "lltarget",
            "rxsig1|lltarget.module.identity|.int|", owner, 0u, NULL, revision)) return 0;
    if (*revision <= 0) return inline_reject(request, "owner.revision.invalid");
    if (!inline_owned_call(request, "lltarget",
            "rxsig1|lltarget.module.ir|reference .llir..module|", 1, owner,
            0u, NULL, ir) || !inline_dereference(*ir)) {
        rxvml_value_free(*ir); *ir = NULL;
        return inline_reject(request, "owner.ir.reference.expired");
    }
    return 1;
}
static int inline_profile_read(inline_authority *request,
        rxvml_value *reference, rxvml_value *owner, rxinteger *identity) {
    rxvml_value *actual = NULL;
    value *profile = inline_dereference(reference);
    int ok = 0;
    if (!profile) return inline_reject(request, "profile.reference.expired");
    if (!inline_integer_call(request, "lltargettransfer",
            "rxsig1|lltargettransfer.profile.pendingidentity|.int|", profile,
            0u, NULL, identity)) return 0;
    if (*identity <= 0) return inline_reject(request, "profile.identity.invalid");
    if (!inline_owned_call(request, "lltargettransfer",
            "rxsig1|lltargettransfer.profile.pendingowner|reference .lltarget..module|",
            1, profile, 0u, NULL, &actual)) goto done;
    if (!inline_dereference(actual)) { inline_reject(request, "profile.owner.reference.expired"); goto done; }
    if (((value *)actual)->reference_payload != ((value *)owner)->reference_payload) {
        inline_reject(request, "profile.owner.reference.mismatch"); goto done;
    }
    ok = 1;
done:
    rxvml_value_free(actual); return ok;
}
static int inline_owner_matches(inline_authority *request, size_t index,
                                 rxvml_value *actual) {
    inline_owner *owner;
    rxvml_value *ir = NULL;
    rxinteger revision = 0;
    int ok;
    if (index >= request->owner_count) return 0;
    owner = &request->owners[index];
    if (!actual || !owner->reference || ((value *)actual)->reference_payload !=
            ((value *)owner->reference)->reference_payload) return 0;
    if (!inline_owner_read(request, actual, &revision, &ir)) return 0;
    ok = revision == owner->revision && ((value *)ir)->reference_payload ==
            ((value *)owner->ir)->reference_payload;
    rxvml_value_free(ir); return ok;
}
static int inline_owner_tuple_equal(const inline_owner *left,
                                     const inline_owner *right) {
    return left->reference && right->reference && left->ir && right->ir &&
        left->profile && right->profile && left->revision == right->revision &&
        left->profile_identity == right->profile_identity &&
        ((value *)left->reference)->reference_payload == ((value *)right->reference)->reference_payload &&
        ((value *)left->ir)->reference_payload == ((value *)right->ir)->reference_payload &&
        ((value *)left->profile)->reference_payload == ((value *)right->profile)->reference_payload;
}
static int inline_row_equal(const inline_authority_row *left,
                             const inline_authority_row *right) {
    return left->caller == right->caller && left->provider == right->provider &&
        left->operation == right->operation && left->procedure == right->procedure &&
        left->typeoperation == right->typeoperation && left->startup == right->startup;
}
/* A historical token can follow an unchanged immutable cohort, never a retired
 * tuple. Monotone image generations prevent a replaced/restored tuple from
 * reviving its old token. Complete inventories retain deterministic row order. */
static const inline_authority_row *inline_row_current(inline_authority *request,
                                                      size_t index) {
    const inline_authority_row *row, *current;
    const inline_owner *caller, *provider, *nowcaller, *nowprovider;
    size_t ordinal;
    if (index >= request->row_count || request->active_phase >= request->owner_sets) return NULL;
    row = &request->rows[index];
    if (row->phase >= request->owner_sets || row->caller >= request->count ||
        row->provider >= request->count) return NULL;
    caller = &request->owners[row->phase * request->count + row->caller];
    provider = &request->owners[row->phase * request->count + row->provider];
    nowcaller = &request->owners[request->active_phase * request->count + row->caller];
    nowprovider = &request->owners[request->active_phase * request->count + row->provider];
    if (!caller->generation || caller->generation != nowcaller->generation ||
        provider->generation != nowprovider->generation ||
        !inline_owner_tuple_equal(caller, nowcaller) ||
        !inline_owner_tuple_equal(provider, nowprovider) || index < caller->first_row) return NULL;
    ordinal = index - caller->first_row;
    if (ordinal >= caller->row_count || ordinal >= nowcaller->row_count ||
        nowcaller->first_row + ordinal >= request->row_count) return NULL;
    current = &request->rows[nowcaller->first_row + ordinal];
    return current->phase == request->active_phase && inline_row_equal(row, current) ? current : NULL;
}
static int inline_row_matches(inline_authority *request,
        const inline_authority_row *row, rxvml_value *const *arguments) {
    rxinteger operation, procedure, typeoperation, identity = 0;
    inline_owner *provider;
    if (row->phase >= request->owner_sets || row->caller >= request->count ||
        row->provider >= request->count ||
        rxvml_to_int(request->ctx, arguments[1], &operation) ||
        rxvml_to_int(request->ctx, arguments[3], &procedure) ||
        rxvml_to_int(request->ctx, arguments[4], &typeoperation) ||
        operation != row->operation || procedure != row->procedure ||
        typeoperation != row->typeoperation) return 0;
    provider = &request->owners[row->phase * request->count + row->provider];
    return inline_owner_matches(request, row->phase * request->count + row->caller,
                arguments[0]) && inline_owner_matches(request,
                row->phase * request->count + row->provider, arguments[2]) &&
        arguments[5] && ((value *)arguments[5])->reference_payload ==
            ((value *)provider->profile)->reference_payload &&
        inline_profile_read(request, arguments[5], arguments[2], &identity) &&
        identity == provider->profile_identity;
}
static int inline_authority_dispatch(rxvml_context *ctx, void *userdata,
        enum rxvml_inline_operation operation, size_t argc,
        rxvml_value *const *arguments, rxvml_value *result) {
    inline_authority *request = userdata;
    const inline_authority_row *current = NULL;
    size_t i;
    inline_capability token;
    if (!request || !request->live || request->ctx != ctx ||
        !inline_take(request->work, 1u)) return 0;
    if (operation == RXVML_INLINE_CHECK && request->enrolling) {
        request->enrollment_check = -1;
        request->enrollment_check_argc = argc;
    }
    if (operation == RXVML_INLINE_TOKEN && argc == 6u) {
        /* New tokens name only the newest active owner/profile set. Issued
         * tokens keep their append-only row and can never be resurrected. */
        for (i = request->row_count; i > 0u;) {
            --i;
            if (!inline_take(request->work, 1u)) return 0;
            if (request->rows[i].phase != request->active_phase) continue;
            if (inline_row_matches(request, &request->rows[i], arguments))
                return inline_token_write(result, request, i);
        }
    } else if ((operation == RXVML_INLINE_CHECK ||
                operation == RXVML_INLINE_STARTUP_CHECK) && argc == 7u &&
        inline_token_read(arguments[0], &token) && token.request == request &&
        token.row < request->row_count &&
        (current = inline_row_current(request, token.row)) != NULL &&
        inline_row_matches(request, current, arguments + 1u)) {
        /* Conditional successful target startup belongs to this exact checked
         * main operation and frozen preloaded provider, never the helper VM's
         * initializer state or a client assertion of READY. */
        if (operation == RXVML_INLINE_STARTUP_CHECK && !current->startup) return 0;
        if (operation == RXVML_INLINE_CHECK && request->enrolling)
            request->enrollment_check = 1;
        rxvml_set_int(result, 1); return 1;
    }
    return 0;
}

static int inline_request_owners(inline_authority *request) {
    inline_owner *grown;
    rxvml_value *result = NULL;
    rxinteger peers = -1;
    size_t i, phase = request->owner_sets, next;
    int ok = 0;
    if (!request->count || phase >= INLINE_MAX_ROWS / request->count) return 0;
    next = (phase + 1u) * request->count;
    if (next > SIZE_MAX / sizeof(*grown) ||
        !inline_take(request->work, request->count)) return 0;
    grown = realloc(request->owners, next * sizeof(*grown));
    if (!grown) return 0;
    memset(grown + request->owner_count, 0,
            (next - request->owner_count) * sizeof(*grown));
    request->owners = grown; request->owner_count = next;
    if (!inline_integer_call(request, "llinliner2",
            "rxsig1|llinliner2.request.providers|.int|", request->session,
            0u, NULL, &peers) || peers < 0 || (size_t)peers != request->count - 1u)
        goto done;
    for (i = 0u; i < request->count; ++i) {
        inline_owner *owner;
        size_t image = request->caller;
        if (i) {
            rxinteger number = -1;
            if (!inline_request_ordinal(request,
                    "rxsig1|llinliner2.request.providerimage|.int|ordinal=.int",
                    i, &result) || !result ||
                rxvml_to_int(request->ctx, result, &number) || number < 0 ||
                (size_t)number >= request->count || (size_t)number == request->caller)
                goto done;
            image = (size_t)number;
            rxvml_value_free(result); result = NULL;
        }
        owner = &request->owners[phase * request->count + image];
        owner->ordinal = i;
        request->failure_image = image; request->failure_record = 0u;
        if (owner->reference) goto done;
        if (i) {
            if (!inline_request_ordinal(request,
                    "rxsig1|llinliner2.request.provider|reference .lltarget..module|ordinal=.int",
                    i, &owner->reference) || !inline_request_ordinal(request,
                    "rxsig1|llinliner2.request.providerprofile|reference .lltargettransfer..profile|ordinal=.int",
                    i, &owner->profile)) goto done;
        } else if (!inline_request_call(request,
                "rxsig1|llinliner2.request.owner|reference .lltarget..module|",
                0u, NULL, &owner->reference) || !inline_request_call(request,
                "rxsig1|llinliner2.request.profile|reference .lltargettransfer..profile|",
                0u, NULL, &owner->profile)) goto done;
        if (!inline_owner_read(request, owner->reference, &owner->revision, &owner->ir) ||
            !inline_profile_read(request, owner->profile, owner->reference,
                &owner->profile_identity)) goto done;
    }
    /* Selection inventory and dependency invalidation precede activation. */
    ++request->owner_sets; ok = 1;
done:
    if (!ok) inline_reject(request, "enrollment.owner.or.provider.inventory.invalid");
    rxvml_value_free(result); return ok;
}
static int inline_request_addrow(inline_authority *request,
                                 inline_authority_row row) {
    inline_authority_row *grown;
    size_t index = request->row_count;
    if (index >= INLINE_MAX_ROWS || row.phase >= request->owner_sets ||
        row.caller >= request->count || row.provider >= request->count) return 0;
    if (index == request->row_capacity) {
        size_t capacity = request->row_capacity ? request->row_capacity * 2u : 32u;
        if (capacity > INLINE_MAX_ROWS) capacity = INLINE_MAX_ROWS;
        grown = realloc(request->rows, capacity * sizeof(*grown));
        if (!grown) return 0;
        request->rows = grown; request->row_capacity = capacity;
    }
    request->rows[index] = row; ++request->row_count;
    ++request->owners[row.phase * request->count + row.caller].row_count;
    return 1;
}
static int inline_request_certify(inline_authority *request, size_t index) {
    rxvml_value *arguments[6] = {NULL, NULL, NULL, NULL, NULL, NULL};
    inline_authority_row row = request->rows[index];
    inline_owner *caller, *provider;
    rxinteger accepted = 0;
    int ok = 0;
    caller = &request->owners[row.phase * request->count + row.caller];
    provider = &request->owners[row.phase * request->count + row.provider];
    arguments[0] = inline_number(request->ctx, (size_t)row.operation);
    arguments[1] = provider->reference;
    arguments[2] = inline_number(request->ctx, (size_t)row.procedure);
    arguments[3] = rxvml_value_new(request->ctx);
    arguments[4] = inline_number(request->ctx, (size_t)row.typeoperation);
    arguments[5] = provider->profile;
    if (!arguments[0] || !arguments[2] || !arguments[3] || !arguments[4] ||
        !inline_token_write(arguments[3], request, index)) {
        inline_reject(request, "enrollment.capability.allocation.failed"); goto done;
    }
    request->enrolling = 1;
    request->enrollment_check = 0; request->enrollment_check_argc = 0u;
    ok = inline_integer_call(request, "lltargettransfer",
            "rxsig1|lltargettransfer.profile.certifyselection|.int|operation=.int,provider=reference .lltarget..module,procedureid=.int,capability=.object,?typeoperation=.int,?providerprofile=reference .lltargettransfer..profile",
            inline_dereference(caller->profile), 6u, arguments, &accepted);
    request->enrolling = 0;
    if (!ok || accepted != 1) {
        const char *reason = request->enrollment_check == 0
                ? "enrollment.profile.refused.before.authority"
                : request->enrollment_check_argc != 7u
                ? "enrollment.selection.provider.profile.absent"
                : request->enrollment_check < 0
                ? "enrollment.selection.tuple.mismatch"
                : "enrollment.profile.refused.after.authority";
        inline_reject(request, reason); ok = 0; goto done;
    }
    ok = 1;
done:
    rxvml_value_free(arguments[0]); rxvml_value_free(arguments[2]);
    rxvml_value_free(arguments[3]); rxvml_value_free(arguments[4]); return ok;
}

/* Resolve a typed current-model target against the same native selected
 * definitions used by the linker. Foreign clones carry exact @M::P ordinals;
 * ordinary local/import names retain the original owning declaration. */
static const proc_constant *inline_selected_target(inline_authority *request,
        size_t caller, const char *name, size_t *provider) {
    size_t offset, ordinal;
    const proc_constant *target;
    if (*name == '@') {
        const char *at = name + 1u;
        size_t image = 0u;
        if (*at < '0' || *at > '9') return NULL;
        do {
            unsigned int digit = (unsigned int)(*at++ - '0');
            if (!inline_take(request->work, 1u) || image > (SIZE_MAX - digit) / 10u)
                return NULL;
            image = image * 10u + digit;
        } while (*at >= '0' && *at <= '9');
        if (at[0] != ':' || at[1] != ':' || image >= request->count) return NULL;
        at += 2u; ordinal = 0u;
        if (*at < '0' || *at > '9') return NULL;
        do {
            unsigned int digit = (unsigned int)(*at++ - '0');
            if (!inline_take(request->work, 1u) || ordinal > (SIZE_MAX - digit) / 10u)
                return NULL;
            ordinal = ordinal * 10u + digit;
        } while (*at >= '0' && *at <= '9');
        if (*at) return NULL;
        target = inline_proc(request->modules[image].original, ordinal,
                &offset, request->work);
        if (!target || target->start == SIZE_MAX) return NULL;
        *provider = image; return target;
    }
    target = inline_find_proc(request->modules[caller].original, name,
            &ordinal, &offset, request->work);
    if (!target) target = inline_find_import(request->modules[caller].original,
            name, &offset, request->work);
    if (!target || !inline_target(request->modules, request->count, caller,
            offset, provider, &ordinal, &offset, request->work)) return NULL;
    return inline_proc(request->modules[*provider].original, ordinal,
            NULL, request->work);
}
static int inline_native_program_default(inline_authority *request, size_t image) {
    const module_file *module = request->modules[image].original;
    size_t offset, rows = 0u;
    int at = module->header.meta_head;
    const proc_constant *main = inline_find_proc(module, "main", NULL,
            &offset, request->work);
    if (!main || main->start == SIZE_MAX) return 0;
    while (at >= 0) {
        const chameleon_constant *entry = inline_constant(module, (size_t)at);
        const meta_entry *meta = (const meta_entry *)entry;
        if (!inline_take(request->work, 1u) || !entry ||
            entry->size_in_pool < sizeof(*meta) || ++rows > INLINE_MAX_ROWS) return 0;
        if (entry->type == META_ENTRY_STATE) {
            const meta_entry_state_constant *state = (const meta_entry_state_constant *)entry;
            if (entry->size_in_pool < sizeof(*state)) return 0;
            if (state->procedure == offset && state->version == 1u && state->kind == 1u)
                return 1;
        }
        at = meta->next;
    }
    return 0;
}
/* Enumerate the trusted current model, including calls introduced by expansion.
 * Neither old instruction ordinals nor an external manifest grants authority. */
static int inline_request_direct(inline_authority *request, size_t phase) {
    size_t m;
    for (m = 0u; m < request->count; ++m) {
        inline_owner *owner = &request->owners[phase * request->count + m];
        rxinteger records = 0, main = 0;
        rxvml_value *mainname = inline_text(request->ctx, "main");
        rxinteger ordinal;
        int startup = inline_native_program_default(request, m);
        owner->first_row = request->row_count;
        request->failure_image = m; request->failure_record = 0u;
        if (!mainname || !inline_integer_call(request, "lltarget",
                "rxsig1|lltarget.module.procedureid|.int|name=.string",
                inline_dereference(owner->reference), 1u, &mainname, &main) ||
            !inline_integer_call(request, "lltarget",
                "rxsig1|lltarget.module.records|.int|", inline_dereference(owner->reference),
                0u, NULL, &records) || records < 0 || records > INLINE_MAX_ROWS) {
            rxvml_value_free(mainname); return 0;
        }
        rxvml_value_free(mainname);
        for (ordinal = 1; ordinal <= records; ++ordinal) {
            rxvml_value *index = NULL, *item = NULL, *kind = NULL;
            rxvml_value *operand = NULL, *namevalue = NULL, *symbol = NULL;
            const char *name = NULL;
            char *selected_name = NULL;
            const proc_constant *target;
            size_t length = 0u, provider;
            rxinteger opcode = -1, operation = 0, body = 0, function = 0;
            RxOpCallContract call;
            inline_authority_row row;
            int ok = 0;
            request->failure_record = (size_t)ordinal;
            if (!inline_take(request->work, 1u)) return 0;
            index = inline_number(request->ctx, (size_t)ordinal);
            if (!index || !inline_owned_call(request, "lltarget",
                    "rxsig1|lltarget.module.record|.lltarget..record|ordinal=.int", 1,
                    inline_dereference(owner->reference), 1u, &index, &item) || !item ||
                !inline_owned_call(request, "lltarget",
                    "rxsig1|lltarget.record.kind|.string|", 1, item, 0u, NULL, &kind)) goto row_done;
            if (!inline_value_equal(request, kind, "instruction")) { ok = 1; goto row_done; }
            if (!inline_integer_call(request, "lltarget",
                    "rxsig1|lltarget.record.opcode|.int|", item, 0u, NULL, &opcode) ||
                opcode < 0 || opcode > INT_MAX) goto row_done;
            call = rxop_call_contract((int)opcode);
            if (call.kind != RXOP_CALL_DIRECT || call.target_operand < 1) {
                ok = 1; goto row_done;
            }
            rxvml_value_free(index); index = inline_number(request->ctx, (size_t)call.target_operand);
            if (!index || !inline_owned_call(request, "lltarget",
                    "rxsig1|lltarget.record.operand|.lltarget..operand|ordinal=.int", 1,
                    item, 1u, &index, &operand) || !operand ||
                !inline_owned_call(request, "lltarget",
                    "rxsig1|lltarget.operand.kind|.string|", 1, operand, 0u, NULL, &namevalue)) goto row_done;
            if (!inline_value_equal(request, namevalue, "P")) goto row_done;
            rxvml_value_free(namevalue); namevalue = NULL;
            if (!inline_owned_call(request, "lltarget",
                    "rxsig1|lltarget.operand.text|.string|", 1, operand, 0u, NULL, &namevalue) ||
                !namevalue || rxvml_to_str(request->ctx, namevalue, &name, &length) ||
                !length || length > INLINE_MAX_SOURCE || memchr(name, 0, length) ||
                !inline_take(request->work, length + 1u)) goto row_done;
            selected_name = malloc(length + 1u);
            if (!selected_name) goto row_done;
            memcpy(selected_name, name, length); selected_name[length] = 0;
            target = inline_selected_target(request, m, selected_name, &provider);
            if (!target) { ok = !request->work->limited; goto row_done; }
            symbol = inline_text(request->ctx, target->name);
            if (!symbol || !inline_integer_call(request, "lltarget",
                    "rxsig1|lltarget.module.procedureid|.int|name=.string",
                    inline_dereference(request->owners[phase * request->count + provider].reference),
                    1u, &symbol, &function) || function < 2 ||
                !inline_integer_call(request, "lltarget",
                    "rxsig1|lltarget.record.id|.int|", item, 0u, NULL, &operation) || operation < 1 ||
                !inline_integer_call(request, "lltarget",
                    "rxsig1|lltarget.record.procedureid|.int|", item, 0u, NULL, &body)) goto row_done;
            memset(&row, 0, sizeof(row)); row.phase = phase;
            row.caller = m; row.provider = provider;
            row.operation = operation; row.procedure = function;
            row.startup = startup && main > 1 && body == main;
            ok = inline_request_addrow(request, row);
row_done:
            free(selected_name);
            rxvml_value_free(symbol); rxvml_value_free(namevalue);
            rxvml_value_free(operand); rxvml_value_free(kind);
            rxvml_value_free(item); rxvml_value_free(index);
            if (!ok) return inline_reject(request, "enrollment.direct.record.or.target.invalid");
        }
    }
    return !request->work->limited;
}

static int inline_inventory_equal(inline_authority *request,
        const inline_owner *left, const inline_owner *right) {
    size_t i;
    if (left->row_count != right->row_count) return 0;
    for (i = 0u; i < left->row_count; ++i) {
        if (!inline_take(request->work, 1u) || !inline_row_equal(
                &request->rows[left->first_row + i],
                &request->rows[right->first_row + i])) return 0;
    }
    return 1;
}

/* No facts execute while this complete current inventory is staged. Root
 * facts are fresh; a peer survives only with the same exact owner/profile and
 * every selected outgoing row. Reverse edges from both inventories propagate
 * invalidation through callers and SCCs in linear work, before profile pinning
 * is finalized. Selection inputs and helper/catalogue closure are immutable
 * throughout this sealed native request; a different session starts fresh. */
static int inline_request_cohort(inline_authority *request, size_t phase) {
    size_t previous = request->active_phase, count = request->count;
    size_t current_first, current_last, prior_first = 0u, prior_last = 0u;
    size_t edges, edge = 0u, head = 0u, queued = 0u, m, i;
    size_t *first = NULL, *next = NULL, *callers = NULL, *queue = NULL;
    unsigned char *dirty = NULL;
    int ok = 0;
    inline_owner *owners = request->owners + phase * count;
    inline_owner *prior = previous < request->owner_sets
        ? request->owners + previous * count : NULL;
    current_first = owners[0].first_row;
    current_last = owners[count - 1u].first_row + owners[count - 1u].row_count;
    if (prior) {
        prior_first = prior[0].first_row;
        prior_last = prior[count - 1u].first_row + prior[count - 1u].row_count;
    }
    edges = current_last - current_first + prior_last - prior_first;
    /* Counts/rows are already bounded by INLINE_MAX_ROWS before allocation.
     * Include initialization, edge building/traversal and the image queues. */
    if (!inline_take(request->work, count * 3u + edges * 2u)) goto done;
    first = malloc(count * sizeof(*first)); queue = malloc(count * sizeof(*queue));
    next = malloc((edges ? edges : 1u) * sizeof(*next));
    callers = malloc((edges ? edges : 1u) * sizeof(*callers));
    dirty = calloc(count, sizeof(*dirty));
    if (!first || !queue || !next || !callers || !dirty) goto done;
    for (m = 0u; m < count; ++m) {
        first[m] = SIZE_MAX;
        dirty[m] = m == request->caller || !prior ||
            !inline_owner_tuple_equal(&owners[m], &prior[m]) ||
            !inline_inventory_equal(request, &owners[m], &prior[m]);
        if (request->work->limited) goto done;
        if (dirty[m]) queue[queued++] = m;
    }
    for (i = prior_first; i < prior_last; ++i) {
        const inline_authority_row *row = &request->rows[i];
        callers[edge] = row->caller; next[edge] = first[row->provider];
        first[row->provider] = edge++;
    }
    for (i = current_first; i < current_last; ++i) {
        const inline_authority_row *row = &request->rows[i];
        callers[edge] = row->caller; next[edge] = first[row->provider];
        first[row->provider] = edge++;
    }
    while (head < queued) {
        m = queue[head++];
        for (edge = first[m]; edge != SIZE_MAX; edge = next[edge]) {
            i = callers[edge];
            if (!dirty[i]) { dirty[i] = 1; queue[queued++] = i; }
        }
    }
    for (m = 0u; m < count; ++m) {
        inline_owner *owner = &owners[m];
        /* A fresh profile needs its first enrollment, not a second reset.
         * Existing profiles become fresh before any facts can observe them. */
        if (m != request->caller && dirty[m] && prior &&
            owner->profile_identity == prior[m].profile_identity &&
            ((value *)owner->profile)->reference_payload == ((value *)prior[m].profile)->reference_payload) {
            rxvml_value *ordinal = inline_number(request->ctx, owner->ordinal);
            rxvml_value *profile = NULL;
            rxinteger accepted = 0, identity = 0;
            int reset = ordinal && inline_integer_call(request, "llinliner2",
                    "rxsig1|llinliner2.request.invalidateprovider|.int|ordinal=.int",
                    request->session, 1u, &ordinal, &accepted) && accepted == 1 &&
                inline_request_ordinal(request,
                    "rxsig1|llinliner2.request.providerprofile|reference .lltargettransfer..profile|ordinal=.int",
                    owner->ordinal, &profile) &&
                inline_profile_read(request, profile, owner->reference, &identity) &&
                identity != owner->profile_identity;
            rxvml_value_free(ordinal);
            if (!reset) { rxvml_value_free(profile); goto done; }
            rxvml_value_free(owner->profile); owner->profile = profile;
            owner->profile_identity = identity; ++request->profile_invalidations;
        }
        if (!inline_owner_matches(request, phase * count + m, owner->reference)) goto done;
        owner->generation = prior ? prior[m].generation + (dirty[m] != 0) : 1u;
    }
    /* All owner/profile tuples and complete rows are present before any
     * capability or B fact can observe the replacement cohort. */
    request->active_phase = phase;
    for (m = 0u; m < count; ++m) {
        inline_owner *owner = &owners[m];
        if (!dirty[m]) {
            rxvml_value *ordinal = inline_number(request->ctx, owner->ordinal);
            rxinteger ready = 0;
            int read = ordinal && inline_integer_call(request, "llinliner2",
                    "rxsig1|llinliner2.request.providerready|.int|ordinal=.int",
                    request->session, 1u, &ordinal, &ready);
            rxvml_value_free(ordinal);
            if (!read || (ready != 0 && ready != 1)) goto done;
            ++request->profile_reuses; request->fact_reuses += (size_t)ready;
            continue;
        }
        for (i = 0u; i < owner->row_count; ++i)
            if (!inline_request_certify(request, owner->first_row + i)) goto done;
    }
    ok = 1;
done:
    free(dirty); free(queue); free(callers); free(next); free(first);
    if (!ok) inline_reject(request, "enrollment.provider.cohort.invalid");
    return ok;
}

static void inline_request_close(inline_authority *request) {
    size_t i;
    if (!request) return;
    request->live = 0;
    (void)rxvml_inline_set_callback(request->ctx, NULL, NULL);
    for (i = 0u; i < request->owner_count; ++i) {
        rxvml_value_free(request->owners[i].reference);
        rxvml_value_free(request->owners[i].ir);
        rxvml_value_free(request->owners[i].profile);
    }
    free(request->owners); request->owners = NULL; request->owner_count = 0u;
    free(request->rows); request->rows = NULL; request->row_count = 0u;
    for (i = 0u; i < request->count; ++i) {
        if (request->requests) rxvml_value_free(request->requests[i]);
        if (request->sources) rxvml_value_free(request->sources[i]);
    }
    free(request->requests); free(request->sources);
    request->requests = request->sources = NULL; request->session = NULL;
    for (i = 0u; i < request->entry_count; ++i)
        rxvml_inline_procedure_free(request->entries[i].pin);
    request->ctx = NULL;
    inline_authority_release(request);
}
static int inline_request_read(inline_authority *request) {
    rxvml_value *reader = NULL, *limits = NULL, *parsed = NULL;
    rxvml_value *arguments[7] = {NULL, NULL, NULL, NULL, NULL, NULL, NULL};
    size_t i;
    int ok = 0;
    request->sources = calloc(request->count, sizeof(*request->sources));
    request->requests = calloc(request->count, sizeof(*request->requests));
    if (!request->sources || !request->requests ||
        !inline_owned_call(request, "llrxasinput",
            "rxsig1|llrxasinput.reader.§factory|.llrxasinput..reader|", 0,
            NULL, 0u, NULL, &reader) || !reader ||
        !inline_owned_call(request, "lllimits",
            "rxsig1|lllimits.policy.§factory|.lllimits..policy|", 0,
            NULL, 0u, NULL, &limits) || !limits) goto done;
    arguments[3] = limits;
    arguments[4] = inline_number(request->ctx, 1000000u);
    arguments[5] = inline_number(request->ctx, 134217728u);
    arguments[6] = inline_number(request->ctx, 10000000u);
    if (!arguments[4] || !arguments[5] || !arguments[6]) goto done;
    for (i = 0u; i < request->count; ++i) {
        inline_module *module = &request->modules[i];
        FILE *file = NULL;
        char *bytes = NULL;
        rxinteger status = -1;
        size_t size = module->source_bytes;
        bytes = malloc(size ? size : 1u); file = fopen(module->input, "rb");
        if (!bytes || !file) { free(bytes); if (file) fclose(file); goto done; }
        if (fread(bytes, 1u, size, file) != size || fgetc(file) != EOF || ferror(file)) {
            free(bytes); fclose(file); goto done;
        }
        fclose(file);
        arguments[0] = rxvml_value_new(request->ctx);
        arguments[1] = inline_text(request->ctx, module->original->name);
        arguments[2] = inline_text(request->ctx, module->owner);
        if (!arguments[0] || !arguments[1] || !arguments[2] ||
            rxvml_set_native_payload(arguments[0], bytes, size, NULL, 0)) {
            free(bytes); goto done;
        }
        free(bytes);
        if (!inline_owned_call(request, "llrxasinput",
                "rxsig1|llrxasinput.reader.parse|.llrxasinput..parsed|source=.binary,logicalmodule=.string,artifact=.string,?limits=.lllimits..policy,?entries=.int,?bytes=.int,?work=.int",
                1, reader, 7u, arguments, &parsed) || !parsed ||
            !inline_integer_call(request, "llrxasinput",
                "rxsig1|llrxasinput.parsed.status|.int|", parsed, 0u, NULL, &status) ||
            status != 0) {
            rxvml_value *diagnostic = NULL;
            if (parsed && inline_owned_call(request, "llrxasinput",
                    "rxsig1|llrxasinput.parsed.diagnostic|.string|", 1,
                    parsed, 0u, NULL, &diagnostic)) inline_report(request, diagnostic);
            rxvml_value_free(diagnostic); goto done;
        }
        if (!inline_owned_call(request, "llrxasinput",
                "rxsig1|llrxasinput.parsed.result|.lltarget..module|", 1, parsed,
                0u, NULL, &request->sources[i]) || !request->sources[i]) goto done;
        rxvml_value_free(parsed); parsed = NULL;
        rxvml_value_free(arguments[0]); arguments[0] = NULL;
        rxvml_value_free(arguments[1]); arguments[1] = NULL;
        rxvml_value_free(arguments[2]); arguments[2] = NULL;
    }
    ok = 1;
done:
    rxvml_value_free(parsed); rxvml_value_free(reader);
    for (i = 0u; i < 7u; ++i) if (i != 3u) rxvml_value_free(arguments[i]);
    rxvml_value_free(limits);
    return ok;
}
static int inline_request_begin(inline_authority *request, size_t caller) {
    rxvml_value *arguments[11] = {NULL, NULL, NULL, NULL, NULL, NULL, NULL, NULL, NULL, NULL, NULL};
    const size_t allowances[9] = {1u, 1000000u, 134217728u, 10000000u, 4096u, 4096u, 32u, 32u, 0u};
    rxinteger accepted = 0;
    size_t i;
    int ok = 0;
    request->caller = caller;
    arguments[0] = inline_reference(request->ctx, request->sources[caller]);
    for (i = 0u; i < 9u; ++i) arguments[i + 1u] = inline_number(request->ctx, allowances[i]);
    /* The current fixed entry declares cleanup and observer too. Supply all
     * eleven slots: cleanup is off, and request's REFVALID guard leaves an
     * explicitly empty observer reference disabled. Keep exact pin matching. */
    arguments[10] = rxvml_value_new(request->ctx);
    if (arguments[10]) rxvm_reference_value_set_payload((value *)arguments[10], NULL);
    for (i = 0u; i < 11u; ++i) if (!arguments[i]) goto done;
    if (!inline_owned_call(request, "llinliner2",
            "rxsig1|llinliner2.prepare|.llinliner2..request|owner=reference .lltarget..module,?enabled=.int,?entries=.int,?bytes=.int,?work=.int,?growth=.int,?locals=.int,?depth=.int,?sites=.int,?cleanup=.int,?observer=reference .llgraphobserve..session",
            0, NULL, 11u, arguments, &request->requests[caller]) ||
        !request->requests[caller]) goto done;
    request->session = request->requests[caller];
    for (i = 0u; i < 11u; ++i) { rxvml_value_free(arguments[i]); arguments[i] = NULL; }
    arguments[0] = inline_number(request->ctx, caller);
    if (!arguments[0] || !inline_integer_call(request, "llinliner2",
            "rxsig1|llinliner2.request.image|.int|imageid=.int", request->session,
            1u, arguments, &accepted) || accepted != 1) goto done;
    rxvml_value_free(arguments[0]); arguments[0] = NULL;
    for (i = 0u; i < request->count; ++i) if (i != caller) {
        arguments[0] = inline_reference(request->ctx, request->sources[i]);
        arguments[1] = inline_number(request->ctx, i);
        if (!arguments[0] || !arguments[1] || !inline_integer_call(request, "llinliner2",
                "rxsig1|llinliner2.request.addprovider|.int|owner=reference .lltarget..module,imageid=.int",
                request->session, 2u, arguments, &accepted) || accepted != 1) goto done;
        rxvml_value_free(arguments[0]); arguments[0] = NULL;
        rxvml_value_free(arguments[1]); arguments[1] = NULL;
    }
    /* Supply the exact native executable PROC-chain ordinals rather than
     * inferring them from the B/L body order. Imported declarations live on
     * the exposure chain and have no executable ordinal. */
    for (i = 0u; i < request->count; ++i) {
        size_t ordinal;
        for (ordinal = 0u; ordinal <= INLINE_MAX_ROWS; ++ordinal) {
            const proc_constant *procedure = inline_proc(request->modules[i].original,
                    ordinal, NULL, request->work);
            if (!procedure) break;
            if (procedure->start == SIZE_MAX) continue;
            arguments[0] = inline_number(request->ctx, i);
            arguments[1] = inline_text(request->ctx, procedure->name);
            arguments[2] = inline_number(request->ctx, ordinal);
            if (!arguments[0] || !arguments[1] || !arguments[2] ||
                !inline_integer_call(request, "llinliner2",
                    "rxsig1|llinliner2.request.procedure|.int|imageid=.int,name=.string,ordinal=.int",
                    request->session, 3u, arguments, &accepted) || accepted != 1) goto done;
            rxvml_value_free(arguments[0]); arguments[0] = NULL;
            rxvml_value_free(arguments[1]); arguments[1] = NULL;
            rxvml_value_free(arguments[2]); arguments[2] = NULL;
        }
    }
    ok = !request->work->limited;
done:
    for (i = 0u; i < 11u; ++i) rxvml_value_free(arguments[i]);
    return ok;
}
static int inline_message(inline_authority *request, const char *text, size_t length) {
    char *grown;
    size_t required, capacity;
    if (request->messages->length >= INLINE_MAX_SOURCE ||
        length >= INLINE_MAX_SOURCE - request->messages->length ||
        !inline_take(request->work, length + 1u)) return 0;
    required = request->messages->length + length + 1u;
    capacity = request->messages->capacity;
    if (required > capacity) {
        if (!capacity) capacity = 256u;
        while (capacity < required && capacity < INLINE_MAX_SOURCE / 2u) capacity *= 2u;
        if (capacity < required) capacity = required;
        grown = realloc(request->messages->text, capacity);
        if (!grown) return 0;
        request->messages->text = grown; request->messages->capacity = capacity;
    }
    if (length) memcpy(request->messages->text + request->messages->length, text, length);
    request->messages->length += length;
    request->messages->text[request->messages->length++] = '\n';
    return 1;
}
static int inline_stage_messages(inline_authority *request, rxvml_value *result,
        const char *count_descriptor, const char *item_descriptor) {
    rxinteger count = 0, ordinal;
    if (!inline_integer_call(request, "llinliner2", count_descriptor, result,
            0u, NULL, &count) || count < 0 || count > INLINE_MAX_ROWS) return 0;
    for (ordinal = 1; ordinal <= count; ++ordinal) {
        rxvml_value *index = inline_number(request->ctx, (size_t)ordinal), *message = NULL;
        const char *text = NULL;
        size_t length = 0u;
        int ok = index && inline_owned_call(request, "llinliner2", item_descriptor,
                1, result, 1u, &index, &message) && message &&
            inline_string_value(request, message, &text, &length) &&
            inline_message(request, text, length);
        rxvml_value_free(index); rxvml_value_free(message);
        if (!ok) return 0;
    }
    return 1;
}

static int inline_request_render(inline_authority *request, size_t caller) {
    rxvml_value *result = NULL, *module = NULL, *owner = NULL;
    rxvml_value *emission = NULL, *output = NULL, *message = NULL;
    rxvml_value *arguments[3] = {NULL, NULL, NULL};
    rxinteger changed = 0, original_revision = 0, candidate_revision = 0;
    const char *step = "render.request.result";
    int ok = 0;
    request->failure_image = caller; request->failure_record = 0u;
    if (!inline_request_call(request,
            "rxsig1|llinliner2.request.result|.llinliner2..result|", 0u, NULL, &result) ||
        !result) goto done;
    step = "render.result.status";
    if (!inline_owned_call(request, "llinliner2",
            "rxsig1|llinliner2.result.status|.string|", 1, result, 0u, NULL, &message) ||
        !inline_value_equal(request, message, "ok")) {
        inline_report(request, message);
        rxvml_value_free(message); message = NULL;
        if (result) (void)inline_owned_call(request, "llinliner2",
                "rxsig1|llinliner2.result.message|.string|", 1, result,
                0u, NULL, &message);
        goto done;
    }
    step = "render.result.changed";
    if (!inline_integer_call(request, "llinliner2",
            "rxsig1|llinliner2.result.changed|.int|", result, 0u, NULL, &changed) ||
        changed < 0) goto done;
    step = "render.result.module";
    if (!inline_owned_call(request, "llinliner2",
            "rxsig1|llinliner2.result.result|.lltarget..module|", 1, result,
            0u, NULL, &module) || !module) goto done;
    rxvml_value_free(message); message = NULL;
    step = "render.original.identity";
    if (!inline_integer_call(request, "lltarget",
            "rxsig1|lltarget.module.identity|.int|", request->sources[caller],
            0u, NULL, &original_revision)) goto done;
    step = "render.candidate.identity";
    if (!inline_integer_call(request, "lltarget",
            "rxsig1|lltarget.module.identity|.int|", module,
            0u, NULL, &candidate_revision)) goto done;
    step = "render.arguments";
    owner = inline_reference(request->ctx, module);
    arguments[0] = owner;
    arguments[1] = inline_number(request->ctx, 134217728u);
    arguments[2] = inline_number(request->ctx, 10000000u);
    if (!owner || !arguments[1] || !arguments[2]) goto done;
    step = "render.emission";
    if (!inline_owned_call(request,
            "llrxasoutput",
            "rxsig1|llrxasoutput.render|.llrxasoutput..emission|owner=reference .lltarget..module,?bytes=.int,?work=.int",
            0, NULL, 3u, arguments, &emission) || !emission) goto done;
    step = "render.emission.error";
    if (!inline_owned_call(request, "llrxasoutput",
            "rxsig1|llrxasoutput.emission.error|.string|", 1, emission,
            0u, NULL, &message) || !inline_value_equal(request, message, "")) goto done;
    rxvml_value_free(message); message = NULL;
    step = "render.emission.output";
    if (!inline_owned_call(request, "llrxasoutput",
            "rxsig1|llrxasoutput.emission.output|.llir..output|", 1, emission,
            0u, NULL, &output) || !output) goto done;
    arguments[0] = output;
    step = "render.publish";
    rxvml_value_free(arguments[1]); arguments[1] = inline_text(request->ctx,
            request->modules[caller].output);
    if (!arguments[1] || !inline_owned_call(request, "llfileoutput",
            "rxsig1|llfileoutput.publish|.string|output=.llir..output,destination=.string",
            0, NULL, 2u, arguments, &message) || !inline_value_equal(request, message, "")) goto done;
    step = "render.stage.warnings";
    if (!inline_stage_messages(request, result,
            "rxsig1|llinliner2.result.warnings|.int|",
            "rxsig1|llinliner2.result.warning|.string|ordinal=.int")) goto done;
    step = "render.stage.sites";
    if (!inline_stage_messages(request, result,
            "rxsig1|llinliner2.result.sites|.int|",
            "rxsig1|llinliner2.result.site|.string|ordinal=.int")) goto done;
    /* Generic normalization may change a body even when no call is expanded. */
    request->modules[caller].changed = changed > 0 || candidate_revision != original_revision;
    ok = 1;
done:
    if (!ok) { inline_reject(request, step); inline_report(request, message); }
    rxvml_value_free(message); rxvml_value_free(output); rxvml_value_free(emission);
    rxvml_value_free(owner); rxvml_value_free(module); rxvml_value_free(result);
    rxvml_value_free(arguments[1]); rxvml_value_free(arguments[2]); return ok;
}

static int inline_invoke(inline_module *modules, size_t count,
        const rxlink_inline_options *options, inline_work *work,
        rxlink_inline_messages *messages) {
    rxvml_context *ctx = rxvml_create(options->location, 0u);
    rxvml_value *state = NULL;
    inline_load_range *ranges = NULL;
    inline_authority *authority = NULL;
    const char *stage = "create VM context";
    size_t i, range_count = 0u;
    int status = 0, loaded;
    if (!ctx) goto done;
    ranges = calloc(options->runtime_count + 1u, sizeof(*ranges));
    if (!ranges) goto done;
    stage = "load service module";
    ranges[0].first = rxvml_inline_module_count(ctx) + 1u;
    loaded = rxvml_load_module_file(ctx, options->service);
    if (loaded <= 0) goto done;
    ranges[0].last = (size_t)loaded;
    if (ranges[0].first <= ranges[0].last) range_count = 1u;
    stage = "load runtime module";
    for (i = 0u; i < options->runtime_count; ++i) {
        ranges[range_count].first = rxvml_inline_module_count(ctx) + 1u;
        loaded = rxvml_load_module_file(ctx, options->runtime[i]);
        if (loaded <= 0) goto done;
        ranges[range_count].last = (size_t)loaded;
        if (ranges[range_count].first <= ranges[range_count].last) ++range_count;
    }
    stage = "seal exact service runtime closure";
    if (rxvml_inline_seal_context(ctx)) goto done;
    authority = calloc(1u, sizeof(*authority));
    if (!authority) goto done;
    authority->references = 1u; authority->ctx = ctx;
    authority->count = count; authority->modules = modules;
    authority->active_phase = SIZE_MAX; authority->work = work;
    authority->failure_image = SIZE_MAX;
    authority->messages = messages;
    authority->ranges = ranges; authority->range_count = range_count;
    stage = "read exact selected owners through Level L";
    if (!inline_request_read(authority)) goto done;
    if (rxvml_inline_set_callback(ctx, inline_authority_dispatch, authority)) goto done;
    authority->live = 1;
    for (i = 0u; i < count; ++i) {
        stage = "prepare shared selected request";
        if (!inline_request_begin(authority, i) || !inline_request_call(authority,
                "rxsig1|llinliner2.request.prepare|.string|", 0u, NULL, &state)) goto done;
        for (;;) {
            if (inline_value_equal(authority, state, "done")) break;
            if (!inline_value_equal(authority, state, "enroll")) goto done;
            rxvml_value_free(state); state = NULL;
            stage = "pin current exact owner and provider profiles";
            if (!inline_request_owners(authority)) goto done;
            stage = "inventory current exact direct call tuples";
            if (!inline_request_direct(authority, authority->owner_sets - 1u)) goto done;
            stage = "validate and activate exact provider cohort";
            if (!inline_request_cohort(authority, authority->owner_sets - 1u)) goto done;
            stage = "advance shared selected request";
            if (!inline_request_call(authority,
                    "rxsig1|llinliner2.request.advance|.string|", 0u, NULL, &state)) goto done;
        }
        rxvml_value_free(state); state = NULL;
        stage = "render shared request result";
        if (!inline_request_render(authority, i)) goto done;
    }
    {
        char summary[192];
        int length = snprintf(summary, sizeof(summary),
                "IN2|cohort|profile_reuses=%lu|fact_reuses=%lu|invalidated_profiles=%lu",
                (unsigned long)authority->profile_reuses,
                (unsigned long)authority->fact_reuses,
                (unsigned long)authority->profile_invalidations);
        stage = "stage bounded provider cohort diagnostic";
        if (length < 0 || (size_t)length >= sizeof(summary) ||
            !inline_message(authority, summary, (size_t)length)) goto done;
    }
    status = !work->limited;
done:
    if (!status) {
        const char *error = NULL;
        if (ctx) rxvml_last_error(ctx, &error);
        fprintf(stderr, "RXLINK_INLINE_SERVICE: B/L request failed during %s: %s\n",
                stage, error ? error : "request rejected");
        if (authority && authority->failure) {
            fprintf(stderr, "RXLINK_INLINE_SERVICE: reason=%s image=%lu record=%lu%s%s\n",
                    authority->failure, (unsigned long)authority->failure_image,
                    (unsigned long)authority->failure_record,
                    authority->failed_descriptor ? " accessor=" : "",
                    authority->failed_descriptor ? authority->failed_descriptor : "");
        }
    }
    rxvml_value_free(state);
    inline_request_close(authority);
    if (ctx) rxvml_destroy(ctx);
    free(ranges); return status;
}

static module_file *inline_assemble(inline_module *item) {
    Assembler_Context scanner;
    module_file *result = NULL;
    FILE *file = fopen(item->output, "rb");
    long length;
    if (!file) return NULL;
    if (fseek(file, 0, SEEK_END) != 0 || (length = ftell(file)) < 0 ||
        (unsigned long)length > INLINE_MAX_SOURCE || fseek(file, 0, SEEK_SET) != 0) { fclose(file); return NULL; }
    fclose(file);
    item->candidate_bytes = (size_t)length;
    memset(&scanner, 0, sizeof(scanner));
    scanner.file_name = item->original->name;
    scanner.input_file_name = item->output;
    scanner.optimise = 0;
    if (rxasinfl(&scanner, 1) != 0) return NULL;
    if (rxaspars(&scanner) != 0) { rxasperr(&scanner); rxasclrc(&scanner); return NULL; }
    result = (module_file *)calloc(1u, sizeof(*result));
    if (!result) { rxasclrc(&scanner); return NULL; }
    init_module(result); result->fromfile = 1u;
    result->name = strdup(item->original->name); result->description = strdup(item->original->description);
    result->header = item->original->header;
    result->header.name_size = strlen(item->original->name) + 1u;
    result->header.description_size = strlen(item->original->description) + 1u;
    result->header.instruction_size = scanner.binary.inst_size;
    result->header.constant_size = scanner.binary.const_size;
    result->header.constant_stored_size = 0u;
    result->header.globals = scanner.binary.globals;
    result->header.proc_head = scanner.proc_head; result->header.expose_head = scanner.expose_head;
    result->header.meta_head = scanner.meta_head;
    result->instructions = scanner.binary.binary; scanner.binary.binary = NULL;
    result->constant = scanner.binary.const_pool; scanner.binary.const_pool = NULL;
    rxasclrc(&scanner);
    if (!result->name || !result->description) { free_module(result); return NULL; }
    return result;
}

static int inline_identity(inline_module *item, inline_work *work) {
    size_t p, original_exposures = 0u, candidate_exposures = 0u;
    int offset;
    if (item->candidate->header.globals != item->original->header.globals) return 0;
    for (p = 0u; p <= INLINE_MAX_ROWS; ++p) {
        const proc_constant *original = inline_proc(item->original, p, NULL, work);
        const proc_constant *candidate;
        const expose_proc_constant *left, *right;
        if (!original) break;
        candidate = inline_find_proc(item->candidate, original->name, NULL, NULL, work);
        if (!candidate || (original->start == SIZE_MAX) != (candidate->start == SIZE_MAX)) return 0;
        left = inline_exposure(item->original, original); right = inline_exposure(item->candidate, candidate);
        if ((!left) != (!right) || (left && (left->imported != right->imported || !inline_equal(left->index, right->index, work)))) return 0;
    }
    if (inline_proc(item->candidate, p, NULL, work) != NULL) return 0;
    offset = item->original->header.expose_head;
    while (offset >= 0) {
        const chameleon_constant *entry = inline_constant(item->original, (size_t)offset);
        if (!inline_take(work, 1u) || !entry || ++original_exposures > INLINE_MAX_ROWS) return 0;
        if (entry->type == EXPOSE_PROC_CONST) offset = ((const expose_proc_constant *)entry)->next;
        else if (entry->type == EXPOSE_REG_CONST) {
            const expose_reg_constant *reg = (const expose_reg_constant *)entry;
            int other = item->candidate->header.expose_head, found = 0;
            size_t visited = 0u;
            while (other >= 0) {
                const chameleon_constant *candidate = inline_constant(item->candidate, (size_t)other);
                if (!inline_take(work, 1u) || !candidate || ++visited > INLINE_MAX_ROWS) return 0;
                if (candidate->type == EXPOSE_PROC_CONST) other = ((const expose_proc_constant *)candidate)->next;
                else if (candidate->type == EXPOSE_REG_CONST) {
                    const expose_reg_constant *value = (const expose_reg_constant *)candidate;
                    if (value->global_reg == reg->global_reg && inline_equal(value->index, reg->index, work)) found = 1;
                    other = value->next;
                } else return 0;
            }
            if (!found) return 0;
            offset = reg->next;
        } else return 0;
    }
    offset = item->candidate->header.expose_head;
    while (offset >= 0) {
        const chameleon_constant *entry = inline_constant(item->candidate, (size_t)offset);
        if (!inline_take(work, 1u) || !entry || ++candidate_exposures > INLINE_MAX_ROWS) return 0;
        if (entry->type == EXPOSE_PROC_CONST) offset = ((const expose_proc_constant *)entry)->next;
        else if (entry->type == EXPOSE_REG_CONST) offset = ((const expose_reg_constant *)entry)->next;
        else return 0;
    }
    return !work->limited && original_exposures == candidate_exposures;
}

/* Compare semantic references, never pool offsets or host-structure padding. */
static int inline_same_reference(const module_file *a, size_t ai,
                                  const module_file *b, size_t bi, inline_work *work) {
    const chameleon_constant *left, *right;
    if (ai == SIZE_MAX || bi == SIZE_MAX) return ai == bi;
    left = inline_constant(a, ai); right = inline_constant(b, bi);
    if (!left || !right || left->type != right->type) return 0;
    if (left->type == STRING_CONST || left->type == BINARY_CONST || left->type == DECIMAL_CONST) {
        const string_constant *x = (const string_constant *)left, *y = (const string_constant *)right;
        return x->string_len == y->string_len && inline_take(work, x->string_len + 1u) &&
               !memcmp(x->string, y->string, x->string_len);
    }
    if (left->type == FLOAT_CONST)
        return !memcmp(&((const float_constant *)left)->double_value,
                       &((const float_constant *)right)->double_value, sizeof(double));
    if (left->type == PROC_CONST) {
        const proc_constant *x = (const proc_constant *)left, *y = (const proc_constant *)right;
        const expose_proc_constant *xe = inline_exposure(a, x), *ye = inline_exposure(b, y);
        return inline_equal(x->name, y->name, work) && (x->start == SIZE_MAX) == (y->start == SIZE_MAX) &&
               ((!xe && !ye) || (xe && ye && xe->imported == ye->imported && inline_equal(xe->index, ye->index, work)));
    }
    return 0;
}

static const proc_constant *inline_address_owner(const module_file *module, size_t address, inline_work *work) {
    const proc_constant *best = NULL;
    size_t p;
    for (p = 0u; p <= INLINE_MAX_ROWS; ++p) {
        const proc_constant *proc = inline_proc(module, p, NULL, work);
        if (!proc) break;
        if (proc->start != SIZE_MAX && proc->start <= address && (!best || proc->start > best->start)) best = proc;
    }
    return best;
}

typedef struct inline_local_map {
    const proc_constant *original, *candidate;
    size_t prefix;
    int valid;
} inline_local_map;

static int inline_owned_extent(const module_file *module,
        const proc_constant *procedure, size_t *owned, inline_work *work) {
    size_t procedure_offset = (const unsigned char *)procedure - (const unsigned char *)module->constant;
    size_t rows = 0u;
    int at = module->header.meta_head, found = 0;
    if (procedure->locals < 0) return 0;
    *owned = (size_t)procedure->locals;
    while (at >= 0) {
        const chameleon_constant *entry = inline_constant(module, (size_t)at);
        const meta_entry *meta = (const meta_entry *)entry;
        if (!inline_take(work, 1u) || !entry ||
            entry->size_in_pool < sizeof(*meta) || ++rows > INLINE_MAX_ROWS) return 0;
        if (entry->type == META_INLINED_PRIVATE) {
            const meta_inlined_private_constant *binding = (const meta_inlined_private_constant *)entry;
            if (entry->size_in_pool < sizeof(*binding)) return 0;
            if (binding->procedure == procedure_offset) {
                if (binding->owned_locals >= (size_t)procedure->locals ||
                    (found && *owned != binding->owned_locals)) return 0;
                *owned = binding->owned_locals; found = 1;
            }
        }
        at = meta->next;
    }
    return 1;
}

/* The inliner's checked affine/banks map prepends fresh owned r slots and
 * appends new borrowed bindings: every old rN becomes r(N + prefix), while
 * g/a indices stay fixed. Canonical suffix validation has already fixed each
 * owned extent. Their difference supplies the exact cumulative prefix; total
 * local growth also includes the borrowed suffix and is not a relocation. */
static int inline_local_mapping(const module_file *a, const proc_constant *ap,
        const module_file *b, const proc_constant *bp, inline_local_map *map,
        inline_work *work) {
    size_t original_owned, candidate_owned;
    if (map->original == ap && map->candidate == bp) return map->valid;
    map->original = ap; map->candidate = bp; map->valid = 0;
    if (!ap || !bp || !inline_owned_extent(a, ap, &original_owned, work) ||
        !inline_owned_extent(b, bp, &candidate_owned, work) ||
        candidate_owned < original_owned) return 0;
    map->prefix = candidate_owned - original_owned;
    if ((size_t)bp->locals < map->prefix ||
        (size_t)bp->locals - map->prefix < (size_t)ap->locals) return 0;
    map->valid = 1; return 1;
}

static int inline_mapped_slot(const module_file *a, const proc_constant *ap,
        uint32_t bank, size_t ai, const module_file *b, const proc_constant *bp,
        size_t bi, inline_local_map *map, inline_work *work) {
    if (bank != RXBIN_INLINE_BANK_R) return ai == bi;
    return inline_local_mapping(a, ap, b, bp, map, work) &&
        ai < (size_t)ap->locals && bi < (size_t)bp->locals && bi == ai + map->prefix;
}

static int inline_same_register(const module_file *a, const meta_entry *x, size_t ar,
                                const module_file *b, const meta_entry *y, size_t br,
                                inline_local_map *map, inline_work *work) {
    const proc_constant *ap = inline_address_owner(a, x->address, work), *bp = inline_address_owner(b, y->address, work);
    unsigned int ab = 0u, bb = 0u;
    if (!ap || !bp) return !ap && !bp && ar == br;
    if (!inline_equal(ap->name, bp->name, work)) return 0;
    if (ar >= (size_t)ap->locals + (size_t)a->header.globals) { ab = 2u; ar -= (size_t)ap->locals + (size_t)a->header.globals; }
    else if (ar >= (size_t)ap->locals) { ab = 1u; ar -= (size_t)ap->locals; }
    if (br >= (size_t)bp->locals + (size_t)b->header.globals) { bb = 2u; br -= (size_t)bp->locals + (size_t)b->header.globals; }
    else if (br >= (size_t)bp->locals) { bb = 1u; br -= (size_t)bp->locals; }
    return ab == bb && inline_mapped_slot(a, ap, ab, ar, b, bp, br, map, work);
}

static int inline_observation(enum const_pool_type type) {
    return type == META_REG || type == META_CONST || type == META_CLEAR ||
           type == META_SOURCE_STEP || type == META_TRACE_EVENT ||
           type == META_INLINE_FRAME || type == META_INLINE_MAP;
}

static int inline_same_metadata(const module_file *a, const meta_entry *left,
                                const module_file *b, const meta_entry *right,
                                inline_local_map *map, inline_work *work) {
    if (left->base.type != right->base.type) return 0;
#define ROW(TYPE) const TYPE *x = (const TYPE *)left, *y = (const TYPE *)right
#define REF(FIELD) inline_same_reference(a, x->FIELD, b, y->FIELD, work)
    switch (left->base.type) {
        case META_FUNC: { ROW(meta_func_constant); return REF(symbol) && REF(option) && REF(type) && REF(func) && REF(args); }
        case META_REG: { ROW(meta_reg_constant); return REF(symbol) && REF(option) && REF(type) && inline_same_register(a, left, x->reg, b, right, y->reg, map, work); }
        case META_CONST: { ROW(meta_const_constant); return REF(symbol) && REF(option) && REF(type) && REF(constant); }
        case META_CLEAR: { ROW(meta_clear_constant); return REF(symbol); }
        case META_CLASS: { ROW(meta_class_constant); return REF(symbol) && REF(option) && REF(type); }
        case META_ATTR: { ROW(meta_attr_constant); return REF(symbol) && REF(option) && REF(type) && x->reg == y->reg; }
        case META_INTERFACE: { ROW(meta_interface_constant); return REF(symbol) && REF(option) && REF(type); }
        case META_IMPLEMENTS: { ROW(meta_implements_constant); return REF(symbol) && REF(interface_symbol); }
        case META_MEMBER: { ROW(meta_member_constant); return REF(owner) && REF(kind) && REF(member) && REF(type) && REF(args); }
        case META_INLINE: { ROW(meta_inline_constant); return REF(symbol) && REF(payload); }
        case META_PROVIDER: { ROW(meta_provider_constant); return REF(symbol) && REF(provider) && x->flags == y->flags; }
        case META_INITIALIZER: { ROW(meta_initializer_constant); return REF(symbol) && REF(function); }
        case META_AUTOLOAD: { ROW(meta_autoload_constant); return REF(symbol) && REF(artifact); }
        case META_ENTRY_STATE: {
            ROW(meta_entry_state_constant);
            return REF(procedure) && x->version == y->version && x->kind == y->kind;
        }
        case META_INLINE_REGION: {
            ROW(meta_inline_region_constant);
            return REF(procedure) && x->version == y->version && x->region_id == y->region_id && x->parent_id == y->parent_id;
        }
        case META_INLINE_RANGE: {
            ROW(meta_inline_range_constant);
            const proc_constant *ap = inline_address_owner(a,x->start,work), *bp = inline_address_owner(b,y->start,work);
            return x->region_id == y->region_id && ap && bp && inline_equal(ap->name,bp->name,work);
        }
        case META_INLINE_EXIT: {
            ROW(meta_inline_exit_constant);
            const proc_constant *ap = inline_address_owner(a,x->start,work), *bp = inline_address_owner(b,y->start,work);
            return ap && bp && inline_equal(ap->name,bp->name,work) &&
                   x->region_id == y->region_id && x->order == y->order && x->kind == y->kind &&
                   x->field == y->field && x->source == y->source && x->literal == y->literal &&
                   x->bank1 == y->bank1 && x->bank2 == y->bank2 &&
                   ((x->kind == RXBIN_INLINE_ACTION_NUMERIC && x->source == RXBIN_INLINE_SOURCE_LITERAL)
                        ? x->index1 == y->index1
                        : inline_mapped_slot(a, ap, x->bank1, x->index1, b, bp, y->index1, map, work)) &&
                   ((x->kind == RXBIN_INLINE_ACTION_SWAP || x->kind == RXBIN_INLINE_ACTION_LINK)
                        ? inline_mapped_slot(a, ap, x->bank2, x->index2, b, bp, y->index2, map, work)
                        : x->index2 == y->index2);
        }
        case META_INLINED_PRIVATE: {
            ROW(meta_inlined_private_constant);
            const string_constant *xp = inline_binary(a,x->provider), *yp = inline_binary(b,y->provider);
            const chameleon_constant *ae = inline_constant(a, x->procedure), *be = inline_constant(b, y->procedure);
            const proc_constant *ap = (const proc_constant *)ae, *bp = (const proc_constant *)be;
            rxinl_module_ref_view xr, yr;
            if (!xp || !yp || !rxinl_module_ref_decode(xp->string,xp->string_len,&xr) ||
                !rxinl_module_ref_decode(yp->string,yp->string_len,&yr) ||
                !inline_take(work,xr.selector_length + 1u)) return 0;
            /* Disassembly/assembly deliberately drops the seal. The exact
             * selected spelling, physical owner and slot contract survive;
             * the trusted final pass restores the image-local seal. */
            return REF(procedure) && ae && be && ae->size_in_pool >= sizeof(*ap) && be->size_in_pool >= sizeof(*bp) &&
                   inline_local_mapping(a, ap, b, bp, map, work) &&
                   (size_t)y->local_index == (size_t)x->local_index + map->prefix && x->global_index == y->global_index &&
                   (size_t)y->owned_locals == (size_t)x->owned_locals + map->prefix && xr.self_relative == yr.self_relative &&
                   xr.selector_length == yr.selector_length && !memcmp(xr.selector,yr.selector,xr.selector_length) &&
                   (!xr.sealed || !yr.sealed || xr.image_module == yr.image_module);
        }
        case META_INLINE_FRAME: {
            ROW(meta_inline_frame_constant);
            return x->frame_id == y->frame_id && x->parent_id == y->parent_id &&
                   x->callsite_step_id == y->callsite_step_id && REF(module_name) && REF(procedure_name);
        }
        case META_INLINE_MAP: {
            ROW(meta_inline_map_constant);
            const proc_constant *ap = inline_address_owner(a,x->start,work);
            const proc_constant *bp = inline_address_owner(b,y->start,work);
            /* Code offsets are remapped by the trusted transform and checked
             * by the typed codec. Preserve the static instance and physical
             * owner; diagnostic records grant no executable authority. */
            return x->frame_id == y->frame_id && ap && bp && inline_equal(ap->name,bp->name,work);
        }
        case META_TASK_TARGET: {
            ROW(meta_task_target_constant);
            /* The final graph owner regenerates the address-dependent seal.
             * Its typed callable identity/kind and original opaque request
             * must survive this source transformation unchanged. */
            return REF(symbol) && x->kind == y->kind && REF(binding);
        }
        case META_SOURCE_STEP: {
            ROW(meta_source_step_constant);
            return REF(file) && REF(source_line) && x->step_id == y->step_id && x->clause_id == y->clause_id &&
                   x->line == y->line && x->active_start_column == y->active_start_column &&
                   x->active_end_column == y->active_end_column && x->flags == y->flags;
        }
        case META_TRACE_EVENT: {
            ROW(meta_trace_event_constant);
            int same_value;
            if (x->value_source == RXBIN_TRACE_VALUE_CONSTANT) same_value = REF(value_ref);
            else if (x->value_source == RXBIN_TRACE_VALUE_REGISTER &&
                     (x->register_type == 'r' || x->register_type == 'R')) {
                const proc_constant *ap = inline_address_owner(a, left->address, work);
                const proc_constant *bp = inline_address_owner(b, right->address, work);
                same_value = ap && bp && inline_equal(ap->name, bp->name, work) &&
                    inline_mapped_slot(a, ap, RXBIN_INLINE_BANK_R, x->value_ref,
                        b, bp, y->value_ref, map, work);
            } else same_value = x->value_ref == y->value_ref;
            return x->kind == y->kind && x->value_source == y->value_source && x->value_type == y->value_type &&
                   x->register_type == y->register_type && x->mode_mask == y->mode_mask && x->flags == y->flags &&
                   same_value &&
                   REF(symbol) && REF(resolved_name) && x->source_step_id == y->source_step_id && x->clause_id == y->clause_id;
        }
        default: return 0;
    }
#undef REF
#undef ROW
}

static const meta_entry *inline_meta(const module_file *module, int offset) {
    const chameleon_constant *entry;
    if (offset < 0) return NULL;
    entry = inline_constant(module, (size_t)offset);
    return entry && entry->size_in_pool >= sizeof(meta_entry) ? (const meta_entry *)entry : NULL;
}

static int inline_added_metadata(enum const_pool_type type) {
    return type == META_INLINED_PRIVATE || type == META_INLINE_REGION ||
        type == META_INLINE_RANGE || type == META_INLINE_EXIT;
}

static int inline_metadata_identity(const module_file *original_module, const module_file *candidate_module, inline_work *work) {
    int original = original_module->header.meta_head, candidate = candidate_module->header.meta_head;
    size_t rows = 0u;
    inline_local_map map = {NULL, NULL, 0u, 0};
    /* Preserve every original non-observation row in order, including original
     * executable cleanup/binding contracts and initializer/dependency order.
     * Only these four typed transformation records may be added. The owning
     * codec validates their complete suffix/region graph before sealing. */
    while (original >= 0 || candidate >= 0) {
        const meta_entry *x = inline_meta(original_module, original), *y = inline_meta(candidate_module, candidate);
        if (!inline_take(work, 1u) || ++rows > INLINE_MAX_ROWS ||
            (original >= 0 && !x) || (candidate >= 0 && !y)) return 0;
        if (x && inline_observation(x->base.type)) { original = x->next; continue; }
        if (y && inline_observation(y->base.type)) { candidate = y->next; continue; }
        if (!x || !y || !inline_same_metadata(original_module, x, candidate_module, y, &map, work)) {
            if (y && inline_added_metadata(y->base.type)) { candidate = y->next; continue; }
            return 0;
        }
        original = x->next; candidate = y->next;
    }
    original = original_module->header.meta_head; candidate = candidate_module->header.meta_head; rows = 0u;
    while (original >= 0) {
        const meta_entry *x = inline_meta(original_module, original);
        int found = 0;
        if (!inline_take(work, 1u) || !x || ++rows > INLINE_MAX_ROWS) return 0;
        original = x->next;
        if (!inline_observation(x->base.type)) continue;
        while (candidate >= 0) {
            const meta_entry *y = inline_meta(candidate_module, candidate);
            if (!inline_take(work, 1u) || !y || ++rows > INLINE_MAX_ROWS) return 0;
            candidate = y->next;
            if (inline_same_metadata(original_module, x, candidate_module, y, &map, work)) { found = 1; break; }
        }
        if (!found) return 0;
    }
    return 1;
}

int rxlink_inline_metadata_equal(const module_file *original,
                                const module_file *candidate) {
    inline_work state = { INLINE_MAX_WORK, 0 };
    inline_work *work = &state;
    if (!original || !candidate) return 0;
    return inline_metadata_identity(original, candidate, work);
}

static int inline_seal_qproc(inline_module *modules, size_t count,
                             string_constant *binary, size_t *provider,
                             size_t *procedure, inline_work *work) {
    rxinl_qualified_proc_view ref;
    const proc_constant *original, *candidate;
    unsigned char *bytes = NULL;
    size_t length = 0u, ordinal;
    char spelling[96];
    if (!rxinl_qualified_proc_decode(binary->string, binary->string_len, &ref) ||
        ref.image_module >= count) return 0;
    if (ref.sealed) {
        module_file *final = modules[ref.image_module].changed ? modules[ref.image_module].candidate : modules[ref.image_module].original;
        candidate = inline_proc(final, ref.provider_procedure, NULL, work);
        if (!candidate || candidate->start == SIZE_MAX ||
            !inline_find_proc(modules[ref.image_module].original, candidate->name, NULL, NULL, work)) return 0;
        *provider = ref.image_module; *procedure = ref.provider_procedure;
        return 1;
    }
    original = inline_proc(modules[ref.image_module].original, ref.provider_procedure, NULL, work);
    if (!original || original->start == SIZE_MAX) return 0;
    candidate = inline_find_proc(modules[ref.image_module].changed ? modules[ref.image_module].candidate : modules[ref.image_module].original,
                                 original->name, &ordinal, NULL, work);
    if (!candidate || candidate->start == SIZE_MAX || ordinal > UINT32_MAX) return 0;
    snprintf(spelling, sizeof(spelling), "@%u::%lu", (unsigned)ref.image_module, (unsigned long)ordinal);
    if (!rxinl_qualified_proc_from_text(spelling, &bytes, &length) || length != binary->string_len ||
        !rxinl_qualified_proc_seal(bytes, length)) { free(bytes); return 0; }
    memcpy(binary->string, bytes, length); free(bytes);
    *provider = ref.image_module; *procedure = ordinal;
    return 1;
}

static int inline_seal(inline_module *modules, size_t count, size_t owner,
                       const rxlink_inline_options *options, inline_work *work) {
    module_file *module = modules[owner].candidate;
    bin_code *code = (bin_code *)module->instructions;
    size_t at = 0u, target_value = SIZE_MAX, global_index = SIZE_MAX;
    const char *step = "instruction.layout", *selector = NULL;
    const char *procedure_name = NULL, *procedure_export = NULL;
    size_t selector_length = 0u;
    int metadata = -1, procedure_imported = -1, current_opcode = -1;
    while (at < module->header.instruction_size) {
        int opcode = code[at].instruction.opcode;
        current_opcode = opcode;
        size_t width = rxop_format_operand_count(rxbin_opcode_format(opcode)), j;
        size_t provider = owner, procedure = 0u;
        step = "instruction.layout";
        if (!inline_take(work, width + 1u) || width > module->header.instruction_size - at - 1u) goto fail;
        for (j = 0u; j < width; ++j) {
            const chameleon_constant *entry;
            if (rxop_format_operand_type(rxbin_opcode_format(opcode), j) != OP_FUNC) continue;
            step = "procedure.operand";
            entry = inline_constant(module, code[at + j + 1u].index);
            if (!entry) goto fail;
            if (entry->type == BINARY_CONST) {
                step = "qualified.procedure.binding";
                if (!inline_seal_qproc(modules, count, (string_constant *)entry, &provider, &procedure, work)) goto fail;
            } else if (entry->type == PROC_CONST) {
                const proc_constant *proc = (const proc_constant *)entry;
                const expose_proc_constant *exposure = inline_exposure(module, proc);
                const proc_constant *original = inline_find_proc(modules[owner].original, proc->name, NULL, NULL, work);
                procedure_name = proc->name; procedure_imported = proc->start == SIZE_MAX;
                procedure_export = exposure ? exposure->index : NULL;
                if (proc->start == SIZE_MAX) {
                    const expose_proc_constant *original_exposure;
                    original = inline_find_import(modules[owner].original, proc->name, NULL, work);
                    original_exposure = original ? inline_exposure(modules[owner].original, original) : NULL;
                    step = "procedure.original.import.binding";
                    if (!original || !original_exposure || !exposure || !exposure->imported ||
                        exposure->procedure != code[at + j + 1u].index ||
                        !inline_equal(exposure->index, original_exposure->index, work)) goto fail;
                }
                step = "procedure.original.inventory";
                if (!original) goto fail;
                if (proc->start != SIZE_MAX) {
                    if (!inline_find_proc(modules[owner].changed ? module : modules[owner].original,
                                          proc->name, &procedure, NULL, work)) goto fail;
                    provider = owner;
                }
            } else goto fail;
        }
        for (j = 0u; j < width; ++j) if (rxop_operand_relocation(opcode, j) == RXOP_RELOC_MODULE) {
            string_constant *binary = (string_constant *)inline_constant(module, code[at + j + 1u].index);
            rxinl_module_ref_view ref;
            uint32_t target;
            step = "module.operand.decode";
            if (!binary || binary->base.type != BINARY_CONST ||
                !rxinl_module_ref_decode(binary->string, binary->string_len, &ref)) goto fail;
            selector = ref.selector; selector_length = ref.selector_length;
            step = "module.operand.selection";
            target = UINT32_MAX;
            if (ref.self_relative) target = (uint32_t)owner;
            else if (ref.selector_length > 1u && ref.selector[0] == '@') {
                uint32_t k;
                target = 0u;
                for (k = 1u; k < ref.selector_length; ++k)
                    target = target * 10u + (uint32_t)(ref.selector[k] - '0');
            } else {
                size_t k;
                for (k = 0u; k < count; ++k) {
                    const char *name = modules[k].original->name;
                    const char *selector = options->selectors ? options->selectors[k] : NULL;
                    size_t name_length = strlen(name), selector_length = selector ? strlen(selector) : 0u;
                    int match;
                    if (!inline_take(work, 1u + name_length + selector_length)) goto fail;
                    match = name_length == ref.selector_length &&
                                !memcmp(name, ref.selector, ref.selector_length);
                    if (selector && selector_length == ref.selector_length &&
                        !memcmp(selector, ref.selector, ref.selector_length)) match = 1;
                    if (match) { if (target != UINT32_MAX) goto fail; target = (uint32_t)k; }
                }
            }
            target_value = target; global_index = code[at + j + 2u].index;
            step = "module.operand.bounds.or.seal";
            if (target >= count || code[at + j + 2u].index >= (size_t)modules[target].original->header.globals ||
                !rxinl_module_ref_seal(binary->string, binary->string_len, target)) goto fail;
        }
        at += width + 1u;
    }
    if (at != module->header.instruction_size) goto fail;
    {
        metadata = module->header.meta_head;
        while (metadata != -1) {
            const meta_entry *entry = (const meta_entry *)inline_constant(module,(size_t)metadata);
            step = "metadata.chain";
            if (!entry || !inline_take(work,1u)) goto fail;
            if (entry->base.type == META_INLINED_PRIVATE) {
                const meta_inlined_private_constant *binding = (const meta_inlined_private_constant *)entry;
                string_constant *binary = (string_constant *)inline_binary(module,binding->provider);
                rxinl_module_ref_view ref;
                size_t target = SIZE_MAX, k, matches = 0u;
                step = "private.binding.decode";
                if (!binary || !rxinl_module_ref_decode(binary->string,binary->string_len,&ref)) goto fail;
                selector = ref.selector; selector_length = ref.selector_length;
                step = "private.binding.selection";
                if (ref.self_relative) target = owner;
                else if (ref.selector_length > 1u && ref.selector[0] == '@') {
                    target = 0u;
                    for (k = 1u; k < ref.selector_length; k++) target = target * 10u + (size_t)(ref.selector[k] - '0');
                } else {
                    for (k = 0u; k < count; k++) {
                        const char *name = modules[k].original->name;
                        size_t len = strlen(name);
                        if (!inline_take(work,len + 1u)) goto fail;
                        if (len == ref.selector_length && !memcmp(name,ref.selector,len)) { target = k; matches++; }
                    }
                    if (matches != 1u) goto fail;
                }
                target_value = target; global_index = binding->global_index;
                step = "private.binding.bounds.or.seal";
                if (target >= count || binding->global_index >= (uint32_t)modules[target].original->header.globals ||
                    (ref.sealed && ref.image_module != target) ||
                    !rxinl_module_ref_seal(binary->string,binary->string_len,(uint32_t)target)) goto fail;
            }
            metadata = entry->next;
        }
    }
    return 1;
fail:
    fprintf(stderr, "RXLINK_INLINE_SERVICE: seal image=%lu address=%lu opcode=%d metadata=%d reason=%s target=%lu global=%lu selector=%.*s procedure=%.*s imported=%d export=%.*s\n",
            (unsigned long)owner, (unsigned long)at, current_opcode, metadata, step,
            (unsigned long)target_value, (unsigned long)global_index,
            (int)(selector_length > 96u ? 96u : selector_length), selector ? selector : "",
            96, procedure_name ? procedure_name : "", procedure_imported,
            96, procedure_export ? procedure_export : "");
    return 0;
}

int rxlink_inline_service(module_file *const *selected, size_t count,
        const rxlink_inline_options *options, module_file ***candidates_out,
        rxlink_inline_messages **messages_out) {
    inline_module *modules = NULL;
    module_file **candidates = NULL;
    rxlink_inline_messages *messages = NULL;
    char *directory = NULL;
    size_t i, source_bytes = 0u, candidate_bytes = 0u;
    int ok = 0;
    inline_work state = { INLINE_MAX_WORK, 0 };
    inline_work *work = &state;
    if (!candidates_out || !messages_out) return -1;
    *candidates_out = NULL;
    *messages_out = NULL;
    if (!selected || !count || count > INLINE_MAX_MODULES || !options || !options->service ||
        !options->policy) return -1;
    if (!strcmp(options->policy, "never")) {
        *candidates_out = (module_file **)calloc(count, sizeof(**candidates_out));
        return *candidates_out ? 0 : -1;
    }
    modules = (inline_module *)calloc(count, sizeof(*modules));
    candidates = (module_file **)calloc(count, sizeof(*candidates));
    messages = calloc(1u, sizeof(*messages));
    directory = inline_directory();
    if (!modules || !candidates || !messages || !directory) goto done;
    for (i = 0u; i < count; ++i) {
        if (!selected[i]) goto done;
        modules[i].source = modules[i].original = selected[i];
    }
    if (!inline_rebase_inputs(modules, count, work)) goto done;
    for (i = 0u; i < count; ++i) {
        char name[64];
        snprintf(name, sizeof(name), "module-%lu.rxas", (unsigned long)i); modules[i].input = inline_path(directory, name);
        snprintf(name, sizeof(name), "candidate-%lu.rxas", (unsigned long)i); modules[i].output = inline_path(directory, name);
        if (!modules[i].input || !modules[i].output || !inline_snapshot(&modules[i], i)) goto done;
        if (modules[i].source_bytes > INLINE_MAX_SOURCE - source_bytes) {
            inline_error("selection source byte limit"); goto done;
        }
        source_bytes += modules[i].source_bytes;
    }
    if (!inline_invoke(modules, count, options, work, messages)) goto done;
    for (i = 0u; i < count; ++i) {
        modules[i].candidate = inline_assemble(&modules[i]);
        if (!modules[i].candidate) { inline_error("candidate RXAS reassembly failed"); goto done; }
        if (modules[i].candidate_bytes > INLINE_MAX_SOURCE - candidate_bytes) {
            inline_error("selection candidate byte limit"); goto done;
        }
        candidate_bytes += modules[i].candidate_bytes;
        if (!rxbin_inline_validate_metadata(modules[i].candidate)) {
            inline_error(rxbin_last_error() ? rxbin_last_error() : "candidate inline metadata is invalid");
            goto done;
        }
        if (!inline_identity(&modules[i], work)) { if (!work->limited) inline_error("candidate module/procedure/export identity differs"); goto done; }
        if (!inline_metadata_identity(modules[i].original, modules[i].candidate, work)) { if (!work->limited) inline_error("candidate metadata contracts or original source observations differ"); goto done; }
    }
    for (i = 0u; i < count; ++i) if (!inline_seal(modules, count, i, options, work)) goto done;
    {
        module_file **validation = (module_file **)calloc(count, sizeof(*validation));
        RxGraph *graph;
        char *error = NULL;
        if (!validation) goto done;
        for (i = 0u; i < count; ++i) validation[i] = modules[i].changed ? modules[i].candidate : modules[i].original;
        graph = rx_graph_build_crexx(validation, count, &error); free(validation);
        if (!graph || !rx_graph_validate(graph, &error)) {
            fprintf(stderr, "RXLINK_INLINE_SERVICE: candidate graph: %s\n", error ? error : "invalid");
            free(error); if (graph) rx_graph_release(&graph); goto done;
        }
        free(error); rx_graph_release(&graph);
    }
    for (i = 0u; i < count; ++i) if (modules[i].changed) {
        candidates[i] = modules[i].candidate; modules[i].candidate = NULL;
    }
    *candidates_out = candidates; candidates = NULL;
    *messages_out = messages; messages = NULL; ok = 1;
done:
    if (modules) for (i = 0u; i < count; ++i) {
        free_module(modules[i].candidate);
        if (modules[i].owns_rebased) {
            free(modules[i].rebased.instructions);
            free(modules[i].rebased.constant);
        }
        if (modules[i].input) remove(modules[i].input);
        if (modules[i].output) remove(modules[i].output);
        free(modules[i].input); free(modules[i].output);
    }
    if (directory) {
#ifdef _WIN32
        _rmdir(directory);
#else
        rmdir(directory);
#endif
    }
    free(modules); free(candidates); free(directory);
    rxlink_inline_messages_free(messages);
    if (!ok) inline_error(work->limited ? "selection work limit" : "selection request failed; selected inputs and output remain unchanged");
    return ok ? 0 : -1;
}

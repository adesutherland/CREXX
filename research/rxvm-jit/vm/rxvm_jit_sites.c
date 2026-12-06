#include "rxvmintp.h"
#include "rxvm_jit_sites.h"
#include "rxvm_jit_owner_inline.h"
#include "rxjtable.h"
#include "rxflags.h"

#include <errno.h>
#include <inttypes.h>
#include <limits.h>
#include <stddef.h>
#include <time.h>

enum {
    WORD_INSTRUCTION = 1u,
    WORD_BRANCH = 2u,
    WORD_MULTIPLE_BRANCHES = 4u,
    WORD_HANDLER = 8u,
    WORD_PROCEDURE = 16u,
    WORD_TABLE = 32u
};

typedef struct opcode_layout {
    const char *operands;
    FlowType flow;
} opcode_layout;

/* The VM's normal switch build does not link the optional profiling table.
 * Generate this small view from the existing canonical opcode inventory. */
static const opcode_layout layouts[OP_MAX_INSTRUCTIONS] = {
#define X(name, opcode, format, flow, flags, description) [OP_##name] = {format, flow},
#include "rxops.h"
#undef X
};

typedef enum retired_exit_kind {
    RETIRED_NORMAL,
    RETIRED_SIDE,
    RETIRED_INTERRUPT,
    RETIRED_GUARD
} retired_exit_kind;

typedef struct retired_exit_bin {
    struct retired_exit_bin *next;
    retired_exit_kind kind;
    size_t pc;
    size_t retired;
    uint64_t count;
} retired_exit_bin;

typedef struct general_exit_bin {
    struct general_exit_bin *next;
    uint32_t reason;
    size_t pc, module_id, procedure_pc;
    int child;
    uint64_t count;
} general_exit_bin;

typedef struct general_call_refusal {
    struct general_call_refusal *next;
    const char *reason;
    size_t module_id, procedure_pc, call_pc, target_module_id, target_pc;
} general_call_refusal;

typedef struct site_record {
    rxvm_jit_site site;
    struct site_record *next;
    struct site_record *recursive_owner, *recursive_entries;
    const proc_runtime *procedure;
    size_t procedure_pc;
    size_t procedure_end;
    size_t blocked_target_pc;
    char *procedure_name;
    char *signal_name;
    int region_valid;
    uint64_t taken_backedges;
    uint64_t entries;
    uint64_t native_iterations;
    uint64_t normal_exits;
    uint64_t signal_exits;
    uint64_t interrupt_exits;
    uint64_t guard_exits;
    uint64_t runtime_guards;
    uint64_t attribute_links;
    uint64_t around_exits;
    uint64_t method_visits;
    uint64_t method_side_exits;
    uint64_t *method_side_exit_counts;
    uint64_t method_side_entries;
    uint64_t method_side_completions;
    uint64_t method_call_cache_hits;
    uint64_t method_call_handoffs;
    uint64_t caller_visits, caller_operations;
    uint64_t fused_installations, fused_frame_reservations, fused_frame_materializations;
    uint64_t fused_side_exits, fused_operations;
    uint64_t general_direct, general_helpers, general_max_iterations, general_multi_entries;
    uint64_t general_installations, general_strlen_direct, general_strlen_fallback;
    uint64_t general_calls, general_returns, general_nested_calls, general_nested_returns;
    uint64_t general_warm_calls;
    uint64_t general_call_guards, general_return_guards, general_call_refusals;
    size_t general_budget_retry_pc;
    size_t general_call_pc;
    uint64_t jit_compile_ns;
    uint64_t recursive_reentries, recursive_depth_bailouts;
    uint32_t recursive_peak_depth;
    size_t recursive_members, recursive_call_module, recursive_call_pc;
    general_exit_bin *general_exits;
    general_call_refusal *general_refusals;
    uint64_t fused_fast_mkref, fused_fast_ret;
    uint64_t fused_direct_mkref, fused_direct_ret;
    uint64_t fused_direct_mkref_fallback, fused_direct_ret_fallback;
    uint64_t fused_sweep_completed, fused_sweep_abs_exits;
    uint64_t fused_collision_arms[RXVM_JIT_SWEEP_ARMS];
    uint64_t fused_collided_balls, fused_corner_balls;
    uint64_t fused_runtime_guards[RXVM_JIT_FUSED_GUARD_REASON_COUNT];
    bin_code *patch_word;
    bin_code original_word;
    int patch_index, patch_opcode;
    retired_exit_bin *retired_exits;
    uint64_t retired_unknown;
    int method_profile, caller_profile, fused_profile, sweep;
    const char *refusal;
} site_record;

typedef struct module_sites {
    struct module_sites *next;
    const module *owner;
    const bin_code *canonical;
    const bin_code *execution;
    size_t ordinal;
    char *name;
    unsigned char *words;
    const char *layout_refusal;
    int checked;
    const char *refusal;
    site_record *sites;
} module_sites;

typedef struct method_lookup {
    const module *mod;
    const bin_code *canonical;
    const bin_code *execution;
    const proc_runtime *procedure;
    size_t start_pc;
    site_record *record;
} method_lookup;

typedef struct method_call_entry {
    const void *return_pc;
    const proc_runtime *procedure;
    size_t start_pc;
    site_record *record;
    int cacheable;
} method_call_entry;

typedef struct method_call_bucket {
    method_call_entry ways[2];
    unsigned int replace;
} method_call_bucket;

enum {
    RECURSIVE_CANDIDATE_SLOTS = 4096,
    RECURSIVE_CANDIDATE_PROBES = 8,
    RECURSIVE_STACK_LIMIT = 64,
    RECURSIVE_GROUP_LIMIT = 12,
    RECURSIVE_COMPILE_ATTEMPTS = 16
};

typedef struct recursive_candidate {
    const proc_runtime *procedure;
    site_record *record;
    uint64_t observed;
    int done;
} recursive_candidate;

struct rxvm_jit_sites {
    module_sites *modules;
    char *profile_path;
    const char *call_region_procedure;
    const char *recursive_procedure;
    const char *recursive_support;
    int recursive_cycle_entries, recursive_stack_mode, recursive_direct_root;
    int recursive_extended_group;
    int recursive_owner_checks;
    const char *recursive_owner_frame_chain;
    int recursive_owner_inline;
    int recursive_direct_pair, recursive_loadsettp2;
    int recursive_minlinkattr1;
    int recursive_reference_compare;
    rxvm_jit_call_entry_cache *call_entries;
    rxvm_jit_recursive_comparison *recursive_comparison;
    recursive_candidate *recursive_candidates;
    rxvm_jit_recursive_probe recursive_probes[RXVM_JIT_RECURSIVE_PROBE_SLOTS];
    size_t recursive_attempts;
    uint64_t recursive_candidate_misses, recursive_stack_misses;
    size_t call_region_name_length, call_region_start, call_region_call, call_region_end;
    size_t call_region_depth;
    uint64_t threshold;
    int method_mode;
    int cache_method_calls;
    int method_side_path;
    int caller_mode;
    int fused_mode, fused_header_poll, general_mode, general_direct, general_calls, sweep_mode;
    int general_reactivate, general_warm_call1;
    int general_stoi, general_fast_stoi;
    int general_nulln;
    rxvm_jit_itos_mode general_itos_mode;
    int fused_fast_mkref, fused_fast_ret;
    unsigned sweep_direct;
    site_record **patch_slots;
    size_t patch_count, patch_capacity;
    method_lookup methods[16];
    method_lookup callers[16];
    method_call_bucket calls[16];
#ifdef CREXX_RXVM_JIT_REJECT_STORAGE
    rxvm_jit_rejected_edge rejected[RXVM_JIT_REJECTED_SLOTS];
#endif
};

#include "rxvm_jit_call_entry_sites.inc"

#ifdef CREXX_RXVM_JIT_REJECT_STORAGE
rxvm_jit_rejected_edge *rxvm_jit_sites_rejected_edges(rxvm_jit_sites *sites)
{
    return sites->rejected;
}
#endif

static char *copy_string(const char *text)
{
    if (!text) return NULL;
    size_t size = strlen(text) + 1;
    char *copy = malloc(size);
    if (copy) memcpy(copy, text, size);
    return copy;
}

static uint64_t hot_threshold(void)
{
    const char *setting = getenv("CREXX_RXVM_JIT_HOT_THRESHOLD");
    if (!setting || !*setting || setting[strspn(setting, "0123456789")])
        return 32;
    errno = 0;
    uintmax_t value = strtoumax(setting, NULL, 10);
    return !errno && value && value <= UINT64_MAX ? (uint64_t)value : 32;
}

static uint64_t jit_profile_now_ns(void)
{
#ifdef CLOCK_MONOTONIC
    struct timespec now;
    if (clock_gettime(CLOCK_MONOTONIC, &now) == 0)
        return (uint64_t)now.tv_sec * UINT64_C(1000000000) + (uint64_t)now.tv_nsec;
#endif
    return 0;
}

static uint64_t recursive_comparison_now(const rxvm_jit_recursive_comparison *comparison)
{
    return comparison->clock ? jit_profile_now_ns() : 0;
}

static uint64_t elapsed_ns(uint64_t start, uint64_t end)
{
    return start && end >= start ? end - start : 0;
}

void rxvm_jit_recursive_comparison_finish(rxvm_jit_recursive_comparison *comparison)
{
    comparison->finished = recursive_comparison_now(comparison);
}

void rxvm_jit_recursive_comparison_retire(rxvm_jit_sites *sites,
        rxvm_jit_recursive_comparison *comparison, int early)
{
    const uint64_t start = recursive_comparison_now(comparison);
    rxvm_jit_sites_destroy(sites);
    comparison->retirement_ns = elapsed_ns(start, recursive_comparison_now(comparison));
    comparison->retired_early = early;
}

void rxvm_jit_recursive_comparison_report(const rxvm_jit_recursive_comparison *comparison, int rc)
{
    const uint64_t end = recursive_comparison_now(comparison);
    FILE *out = fopen(comparison->path, "w");
    if (!out) {
        fprintf(stderr, "RXVM recursive JIT comparison: cannot open %s\n", comparison->path);
        return;
    }
    fputs("mode,clock,decision,module,procedure_pc,call_module,call_pc,heat,threshold,"
          "members,bodies,compiled,patches,entered,retired_early,rc,prefix_ns,compile_ns,"
          "setup_ns,suffix_ns,retirement_ns,suffix_with_cleanup_ns\n", out);
    fprintf(out, "%s,%d,%s,%zu,%zu,%zu,%zu,%" PRIu64 ",%" PRIu64 ",%zu,%zu,%d,"
            "%zu,%d,%d,%d,%" PRIu64 ",%" PRIu64 ",%" PRIu64 ",%" PRIu64 ",%" PRIu64
            ",%" PRIu64 "\n",
            comparison->install ? "native" : "interpret", comparison->clock,
            comparison->decision ? comparison->decision : "cold", comparison->module,
            comparison->procedure_pc, comparison->call_module, comparison->call_pc,
            comparison->heat, comparison->threshold, comparison->members, comparison->bodies,
            comparison->compiled, comparison->patches, comparison->entered,
            comparison->retired_early, rc, elapsed_ns(comparison->armed, comparison->decided),
            elapsed_ns(comparison->decided, comparison->compiled_at),
            elapsed_ns(comparison->compiled_at, comparison->resumed),
            elapsed_ns(comparison->resumed, comparison->finished), comparison->retirement_ns,
            elapsed_ns(comparison->resumed, end));
    if (fclose(out) != 0)
        fprintf(stderr, "RXVM recursive JIT comparison: cannot write %s\n", comparison->path);
}

static void prepare_recursive_comparison(rxvm_jit_sites *sites, const char *profile,
        rxvm_jit_recursive_comparison *comparison)
{
    const char *mode = getenv("CREXX_RXVM_JIT_RECURSIVE_COMPARE");
    if (!mode || !*mode) return;
    const int install = strcmp(mode, "native") == 0;
    const char *path = getenv("CREXX_RXVM_JIT_RECURSIVE_COMPARE_OUTPUT");
    const char *backedges = getenv("CREXX_RXVM_JIT_RECURSIVE_BACKEDGES");
    if ((!install && strcmp(mode, "interpret") != 0) || !path || !*path ||
        !sites->recursive_procedure || (profile && *profile) ||
        (backedges && strcmp(backedges, "1") == 0)) {
        fputs("RXVM recursive JIT comparison requires interpret or native, a named procedure, "
              "an output path, and profiling and backedges disabled\n", stderr);
        return;
    }
    const char *clock = getenv("CREXX_RXVM_JIT_RECURSIVE_COMPARE_CLOCK");
    *comparison = (rxvm_jit_recursive_comparison){
        .path = path, .install = install, .clock = !clock || strcmp(clock, "0") != 0,
        .threshold = sites->threshold,
    };
    sites->recursive_comparison = comparison;
}

static void parse_call_region(rxvm_jit_sites *sites, const char *text)
{
    const char *name_end = text ? strchr(text, ':') : NULL;
    if (!name_end || name_end == text) return;
    const char *field = name_end + 1;
    size_t pcs[3];
    for (size_t i = 0; i < sizeof(pcs) / sizeof(*pcs); ++i) {
        if (*field < '0' || *field > '9') return;
        char *end;
        errno = 0;
        uintmax_t number = strtoumax(field, &end, 10);
        if (errno || number >= SIZE_MAX ||
            (i < 2 ? *end != ':' : *end != ':' && *end != '\0')) return;
        pcs[i] = (size_t)number;
        field = end;
        if (i < 2) ++field;
    }
    if (pcs[0] > pcs[1] || pcs[1] >= pcs[2]) return;
    size_t depth = 1;
    if (*field == ':') {
        ++field;
        if (*field < '1' || *field > '9') return;
        char *end;
        errno = 0;
        uintmax_t number = strtoumax(field, &end, 10);
        if (errno || *end != '\0' || number > RXVM_JIT_CALL_REGION_MAX_DEPTH) return;
        depth = (size_t)number;
    }
    sites->call_region_procedure = text;
    sites->call_region_name_length = (size_t)(name_end - text);
    sites->call_region_start = pcs[0];
    sites->call_region_call = pcs[1];
    sites->call_region_end = pcs[2];
    sites->call_region_depth = depth;
}

rxvm_jit_sites *rxvm_jit_sites_create(rxvm_jit_recursive_comparison *comparison)
{
    rxvm_jit_sites *sites = calloc(1, sizeof(*sites));
    if (sites) {
        const char *path = getenv("CREXX_RXVM_JIT_PROFILE");
        const char *mode = getenv("CREXX_RXVM_JIT");
        const char *side_path = getenv("CREXX_RXVM_JIT_SIDE_PATH");
        const char *caller_loop = getenv("CREXX_RXVM_JIT_CALLER_LOOP");
        const char *poll = getenv("CREXX_RXVM_JIT_POLL");
        const char *fast_mkref = getenv("CREXX_RXVM_JIT_FAST_MKREF");
        const char *fast_ret = getenv("CREXX_RXVM_JIT_FAST_RET");
        const char *sweep_direct = getenv("CREXX_RXVM_JIT_SWEEP_DIRECT");
        const char *general_direct = getenv("CREXX_RXVM_JIT_GENERAL_DIRECT");
        const char *general_calls = getenv("CREXX_RXVM_JIT_GENERAL_CALLS");
        const char *general_reactivate = getenv("CREXX_RXVM_JIT_GENERAL_REACTIVATE");
        const char *general_warm_call1 = getenv("CREXX_RXVM_JIT_GENERAL_WARM_CALL1");
        const char *general_nulln = getenv("CREXX_RXVM_JIT_GENERAL_NULLN");
        const char *stoi = getenv("CREXX_RXVM_JIT_GENERAL_STOI");
        const char *small_itos = getenv("CREXX_RXVM_JIT_GENERAL_SMALL_ITOS");
        const char *wide_itos = getenv("CREXX_RXVM_JIT_GENERAL_WIDE_ITOS");
        sites->threshold = hot_threshold();
        sites->cache_method_calls = mode && strcmp(mode, "methods") == 0;
        sites->method_mode = sites->cache_method_calls ||
                             (mode && strcmp(mode, "methods-uncached") == 0);
        sites->method_side_path = sites->method_mode &&
                                  side_path && strcmp(side_path, "1") == 0;
        sites->caller_mode = caller_loop && strcmp(caller_loop, "1") == 0;
        sites->sweep_mode = mode && strcmp(mode, "sweep") == 0;
        sites->fused_mode = sites->sweep_mode || (mode && strcmp(mode, "fused") == 0);
        const int call_region = mode && strcmp(mode, "call-region") == 0;
        const int recursive = mode && strcmp(mode, "recursive") == 0;
        if (call_region) parse_call_region(sites, getenv("CREXX_RXVM_JIT_CALL_REGION"));
        if (recursive) {
            const char *entries = getenv("CREXX_RXVM_JIT_RECURSIVE_ENTRIES");
            sites->recursive_cycle_entries = entries && strcmp(entries, "cycle") == 0;
            const char *stack_mode = getenv("CREXX_RXVM_JIT_RECURSIVE_STACK");
            sites->recursive_stack_mode = stack_mode && strcmp(stack_mode, "1") == 0;
            const char *direct_pair = getenv("CREXX_RXVM_JIT_RECURSIVE_DIRECT_PAIR");
            sites->recursive_direct_pair = direct_pair && strcmp(direct_pair, "1") == 0;
            const char *loadsettp2 = getenv("CREXX_RXVM_JIT_RECURSIVE_LOADSETTP2");
            sites->recursive_loadsettp2 = loadsettp2 && strcmp(loadsettp2, "1") == 0;
            const char *minlinkattr1 = getenv("CREXX_RXVM_JIT_RECURSIVE_MINLINKATTR1");
            sites->recursive_minlinkattr1 = minlinkattr1 && strcmp(minlinkattr1, "1") == 0;
            const char *call_entry = getenv("CREXX_RXVM_JIT_RECURSIVE_CALL_ENTRY");
            if (sites->recursive_stack_mode && call_entry && strcmp(call_entry, "1") == 0)
                sites->call_entries = create_call_entries();
            sites->recursive_candidates = calloc(RECURSIVE_CANDIDATE_SLOTS,
                                                  sizeof(*sites->recursive_candidates));
            sites->recursive_procedure = getenv("CREXX_RXVM_JIT_RECURSIVE_PROCEDURE");
            if (sites->recursive_procedure && !*sites->recursive_procedure)
                sites->recursive_procedure = NULL;
            if (sites->recursive_procedure) {
                const char *support = getenv("CREXX_RXVM_JIT_RECURSIVE_SUPPORT");
                if (support && *support) sites->recursive_support = support;
                const char *direct = getenv("CREXX_RXVM_JIT_RECURSIVE_DIRECT_ROOT");
                sites->recursive_direct_root = direct && strcmp(direct, "1") == 0;
                const char *extended = getenv("CREXX_RXVM_JIT_RECURSIVE_EXTENDED_GROUP");
                sites->recursive_extended_group = sites->recursive_direct_root &&
                    sites->recursive_support && extended && strcmp(extended, "1") == 0;
                const char *owner_checks = getenv("CREXX_RXVM_JIT_RECURSIVE_OWNER_CHECKS");
                sites->recursive_owner_checks = owner_checks && strcmp(owner_checks, "1") == 0;
                const char *owner_frames = getenv("CREXX_RXVM_JIT_RECURSIVE_OWNER_FRAMES");
                const char *inline_option = getenv("CREXX_RXVM_JIT_RECURSIVE_OWNER_INLINE");
                const int inline_owner = inline_option && !strcmp(inline_option, "1");
                const char *virtual_frames = getenv("CREXX_RXVM_JIT_RECURSIVE_VIRTUAL");
                if (sites->recursive_direct_root && sites->recursive_support &&
                    (inline_owner || (owner_frames && !strcmp(owner_frames, "1"))) &&
                    !sites->recursive_stack_mode && !sites->recursive_direct_pair &&
                    (!virtual_frames || strcmp(virtual_frames, "1"))) {
                    sites->recursive_owner_inline = inline_owner;
                    const char *chain = getenv("CREXX_RXVM_JIT_RECURSIVE_OWNER_FRAME_CHAIN");
                    sites->recursive_owner_frame_chain = chain ? chain :
                        "llirssa.persistent.ownerlive,llirgraph.index.matchesstamp,"
                        "llirgraph.index.valid,llir.module.identity";
                }
                const char *compare = getenv("CREXX_RXVM_JIT_RECURSIVE_REFERENCE_COMPARE");
                sites->recursive_reference_compare = compare && strcmp(compare, "1") == 0;
            }
            prepare_recursive_comparison(sites, path, comparison);
        }
        sites->general_mode = call_region || recursive || (mode && strcmp(mode, "general") == 0);
        if (sites->general_mode && stoi) {
            sites->general_fast_stoi = strcmp(stoi, "fast") == 0;
            sites->general_stoi = sites->general_fast_stoi || strcmp(stoi, "canonical") == 0;
        }
        sites->general_direct = sites->general_mode && general_direct &&
                                strcmp(general_direct, "1") == 0;
        sites->general_calls = sites->general_mode &&
                               (!general_calls || strcmp(general_calls, "0") != 0);
        sites->general_reactivate = sites->general_calls &&
                                    (!general_reactivate || strcmp(general_reactivate, "0") != 0);
        sites->general_warm_call1 = sites->general_reactivate &&
                                    (!general_warm_call1 || strcmp(general_warm_call1, "0") != 0);
        sites->general_nulln = sites->general_mode &&
                               (!general_nulln || strcmp(general_nulln, "0") != 0);
        if (sites->general_mode) {
            if (wide_itos && strcmp(wide_itos, "1") == 0)
                sites->general_itos_mode = RXVM_JIT_ITOS_WIDE;
            else if (small_itos && strcmp(small_itos, "1") == 0)
                sites->general_itos_mode = RXVM_JIT_ITOS_SMALL;
        }
        sites->fused_header_poll = !sites->sweep_mode && poll && strcmp(poll, "header") == 0;
        sites->fused_fast_mkref = sites->fused_mode && fast_mkref && strcmp(fast_mkref, "1") == 0;
        sites->fused_fast_ret = sites->fused_mode && fast_ret && strcmp(fast_ret, "1") == 0;
        if (sites->sweep_mode && sweep_direct) {
            const int both = strcmp(sweep_direct, "both") == 0;
            if (both || strcmp(sweep_direct, "mkref") == 0)
                sites->sweep_direct |= RXVM_JIT_SWEEP_DIRECT_MKREF;
            if (both || strcmp(sweep_direct, "ret") == 0)
                sites->sweep_direct |= RXVM_JIT_SWEEP_DIRECT_RET;
        }
        if (path && *path) sites->profile_path = copy_string(path);
    }
    return sites;
}

static int has_opcode(const bin_code *code, Opcode opcode, int operands)
{
    return code->instruction.opcode == (int)opcode &&
           code->instruction.no_ops == operands;
}

static const opcode_layout *instruction_layout(const bin_space *image, size_t pc)
{
    const bin_code *code = image->binary + pc;
    const int opcode = code->instruction.opcode;
    const int operands = code->instruction.no_ops;
    if (opcode < 0 || opcode >= OP_MAX_INSTRUCTIONS ||
        !layouts[opcode].operands || operands < 0 ||
        (size_t)operands >= image->inst_size - pc ||
        (size_t)operands != strlen(layouts[opcode].operands))
        return NULL;
    return &layouts[opcode];
}

static int is_direct_backedge(const bin_space *image, size_t from_pc, size_t pc)
{
    if (from_pc < pc || from_pc >= image->inst_size) return 0;
    const opcode_layout *layout = instruction_layout(image, from_pc);
    if (!layout || (layout->flow != FLOW_COND && layout->flow != FLOW_JUMP))
        return 0;
    const bin_code *code = image->binary + from_pc;
    for (size_t i = 0; layout->operands[i]; ++i) {
        if (layout->operands[i] == 'L' && code[i + 1].index == pc) return 1;
    }
    return 0;
}

static size_t procedure_end(const module *mod, const proc_runtime *procedure)
{
    size_t end = mod->segment.inst_size;
    for (size_t i = 0; i < mod->procedure_count; ++i) {
        const proc_runtime *other = &mod->procedures[i];
        if (other->binarySpace == &mod->segment && other->start > procedure->start &&
            other->start < end)
            end = other->start;
    }
    return end;
}

static int match_signal_loop(const bin_space *image, const site_record *record,
                             rxvm_jit_region *region)
{
    const size_t pc = record->site.region.header_pc;
    const size_t from_pc = record->site.region.latch_pc;
    const size_t latch_offset = 11;
    const size_t width = 15;
    if (record->procedure->locals <= 0 || image->inst_size - pc <= width ||
        from_pc != pc + latch_offset)
        return 0;

    const bin_code *code = image->binary + pc;
    if (!has_opcode(code, OP_IADD_REG_REG_INT, 3) ||
        !has_opcode(code + 4, OP_BNE_ID_REG_INT, 3) ||
        !has_opcode(code + 8, OP_SIGNAL_STRING_REG, 2) ||
        !has_opcode(code + latch_offset, OP_BLT_ID_REG_INT, 3))
        return 0;

    const size_t iv = code[1].index;
    /* VM frames put procedure locals first, then append module globals. */
    if (iv >= (size_t)record->procedure->locals || code[2].index != iv ||
        code[3].iconst <= 0 || code[5].index != from_pc ||
        code[6].index != iv ||
        code[10].index != iv || code[12].index != pc ||
        code[13].index != iv)
        return 0;

    *region = (rxvm_jit_region) {
        .header_pc = pc,
        .branch_pc = pc + 4,
        .signal_pc = pc + 8,
        .latch_pc = from_pc,
        .exit_pc = pc + width,
        .iv_reg = iv,
        .step = code[3].iconst,
        .signal_at = code[7].iconst,
        .limit = code[14].iconst,
        .kind = RXVM_JIT_SIGNAL_LOOP
    };
    return 1;
}

static int match_attribute_prefix(const bin_space *image, const site_record *record,
                                   rxvm_jit_region *region)
{
    enum {
        BRANCH_OFFSET = 4,
        ATTRIBUTE_OFFSET = 7,
        MKREF_OFFSET = 12,
        AFTER_MKREF_OFFSET = 15,
        LATCH_WIDTH = 3
    };
    const size_t pc = record->site.region.header_pc;
    const size_t latch = record->site.region.latch_pc;
    const size_t end = record->procedure_end;
    if (record->procedure->locals <= 0 || end - pc <= AFTER_MKREF_OFFSET ||
        latch - pc < AFTER_MKREF_OFFSET || end - latch <= LATCH_WIDTH)
        return 0;

    const bin_code *header = image->binary + pc;
    const bin_code *branch = header + BRANCH_OFFSET;
    const bin_code *attribute = header + ATTRIBUTE_OFFSET;
    const bin_code *mkref = header + MKREF_OFFSET;
    const bin_code *backedge = image->binary + latch;
    if (!has_opcode(header, OP_IGT_REG_REG_REG, 3) ||
        !has_opcode(branch, OP_BRT_ID_REG, 2) ||
        !has_opcode(attribute, OP_MINLINKATTR1_REG_REG_REG_INT, 4) ||
        !has_opcode(mkref, OP_MKREF_REG_REG, 2) ||
        !has_opcode(backedge, OP_BCTP_ID_REG, 2))
        return 0;

    const size_t condition = header[1].index;
    const size_t iv = header[2].index;
    const size_t bound = header[3].index;
    const size_t object = attribute[2].index;
    const size_t destination = attribute[1].index;
    const size_t locals = (size_t)record->procedure->locals;
    const size_t registers[] = {condition, iv, bound, object, destination};
    const size_t register_count = sizeof(registers) / sizeof(registers[0]);
    for (size_t i = 0; i < register_count; ++i) {
        if (registers[i] >= locals) return 0;
        for (size_t previous = 0; previous < i; ++previous) {
            if (registers[i] == registers[previous]) return 0;
        }
    }

    if (branch[1].index != latch + LATCH_WIDTH || branch[2].index != condition ||
        attribute[3].index != iv || mkref[1].index >= locals ||
        mkref[2].index != destination || backedge[1].index != pc ||
        backedge[2].index != iv)
        return 0;

    *region = (rxvm_jit_region) {
        .header_pc = pc,
        .branch_pc = pc + BRANCH_OFFSET,
        .latch_pc = latch,
        .exit_pc = pc + MKREF_OFFSET,
        .iv_reg = iv,
        .kind = RXVM_JIT_ATTRIBUTE_PREFIX,
        .attribute_pc = pc + ATTRIBUTE_OFFSET,
        .taken_pc = latch + LATCH_WIDTH,
        .condition_reg = condition,
        .bound_reg = bound,
        .object_reg = object,
        .destination_reg = destination,
        .offset = attribute[4].iconst
    };
    return 1;
}

static int match_shape(const bin_space *image, site_record *record)
{
    rxvm_jit_region *region = &record->site.region;
    switch (image->binary[region->header_pc].instruction.opcode) {
    case OP_IADD_REG_REG_INT:
        return match_signal_loop(image, record, region);
    case OP_IGT_REG_REG_REG:
        return match_attribute_prefix(image, record, region);
    default:
        return 0;
    }
}

static module_sites *get_module_sites(rxvm_jit_sites *sites, const module *mod)
{
    module_sites *found;
    for (found = sites->modules; found; found = found->next) {
        if (found->owner == mod && found->canonical == mod->segment.binary &&
            found->execution == mod->execution_image &&
            found->ordinal == mod->module_number)
            return found;
    }
    found = calloc(1, sizeof(*found));
    if (!found) return NULL;
    found->owner = mod;
    found->canonical = mod->segment.binary;
    found->execution = mod->execution_image;
    found->ordinal = mod->module_number;
    if (sites->profile_path) found->name = copy_string(mod->name);
    found->next = sites->modules;
    sites->modules = found;
    return found;
}

static const unsigned char *pool_payload(const bin_space *image, size_t offset,
        enum const_pool_type type, size_t *length)
{
    const size_t prefix = offsetof(string_constant, string);
    string_constant entry;
    if (!image->const_pool || offset > image->const_size ||
        image->const_size - offset < prefix)
        return NULL;
    memcpy(&entry, image->const_pool + offset, prefix);
    if (entry.base.type != type || entry.base.size_in_pool < prefix ||
        entry.base.size_in_pool > image->const_size - offset ||
        entry.string_len > entry.base.size_in_pool - prefix ||
        (type == STRING_CONST && entry.string_len == entry.base.size_in_pool - prefix))
        return NULL;
    *length = entry.string_len;
    return image->const_pool + offset + prefix;
}

static int mark_target(unsigned char *words, size_t count, size_t index,
                       unsigned char kind)
{
    if (index >= count || !(words[index] & WORD_INSTRUCTION)) return 0;
    if (kind == WORD_BRANCH && (words[index] & WORD_BRANCH))
        words[index] |= WORD_MULTIPLE_BRANCHES;
    words[index] |= kind;
    return 1;
}

static uint16_t read_u16(const unsigned char *bytes)
{
    return (uint16_t)((uint16_t)bytes[0] | ((uint16_t)bytes[1] << 8));
}

static uint32_t read_u32(const unsigned char *bytes)
{
    return (uint32_t)bytes[0] | ((uint32_t)bytes[1] << 8) |
           ((uint32_t)bytes[2] << 16) | ((uint32_t)bytes[3] << 24);
}

static int mark_acph_target(void *context, const unsigned char *key,
                            uint32_t key_length, uint32_t target)
{
    unsigned char *words = context;
    (void)key;
    (void)key_length;
    /* The shared walker already checked that target is within the image. */
    if (!(words[target] & WORD_INSTRUCTION)) return 0;
    words[target] |= WORD_TABLE;
    return 1;
}

static int mark_jump_table(const bin_space *image, size_t pool_index,
                           unsigned char *words)
{
    size_t length;
    const unsigned char *bytes = pool_payload(image, pool_index, BINARY_CONST, &length);
    if (!bytes || length < RX_JTABLE_HEADER_SIZE) return 0;

    const size_t header = read_u16(bytes + 2);
    const size_t cases = read_u32(bytes + 8);
    size_t rows, stride, key_field;
    if (cases == 0 || header > length) return 0;
    switch (bytes[0]) {
    case RX_JTABLE_ALG_LINEAR:
        if (header != RX_JTABLE_HEADER_SIZE) return 0;
        rows = cases;
        stride = RX_JTABLE_LINEAR_ENTRY_SIZE;
        key_field = 0;
        break;
    case RX_JTABLE_ALG_OPENHASH:
        if (header != RX_JTABLE_OPEN_HEADER_SIZE) return 0;
        rows = read_u32(bytes + 12);
        if (rows < 2 || (rows & (rows - 1)) != 0 || cases > rows / 2)
            return 0;
        stride = RX_JTABLE_OPEN_SLOT_SIZE;
        key_field = 4;
        break;
    case RX_JTABLE_ALG_ACPH:
        return rx_jtable_visit_acph(bytes, length, image->inst_size,
                                    mark_acph_target, words);
    default:
        return 0;
    }

    if (rows > (length - header) / stride) return 0;
    size_t found = 0;
    for (size_t row = 0; row < rows; ++row) {
        const unsigned char *fields = bytes + header + row * stride + key_field;
        const size_t key = read_u32(fields);
        if (key_field && key == RX_JTABLE_OPEN_EMPTY) continue;
        if (key > length || read_u32(fields + 4) > length - key ||
            !mark_target(words, image->inst_size, read_u32(fields + 8), WORD_TABLE))
            return 0;
        ++found;
    }
    return found == cases;
}

static int is_jump_table_opcode(int opcode)
{
    switch (opcode) {
    case OP_JUMPS_REG_BINARY:
    case OP_JUMPB_REG_BINARY:
    case OP_JUMPBS_REG_REG_BINARY:
    case OP_JUMPI_REG_BINARY:
    case OP_JUMPR_REG_BINARY:
    case OP_JUMPN_REG_BINARY:
        return 1;
    default:
        return 0;
    }
}

static const char *scan_module_layout(const module *mod, unsigned char *words)
{
    const bin_space *image = &mod->segment;
    const bin_code *code = image->binary;
    const size_t count = image->inst_size;
    for (size_t pc = 0; pc < count;) {
        if (!instruction_layout(image, pc))
            return "invalid-canonical-instruction";
        words[pc] = WORD_INSTRUCTION;
        pc += (size_t)code[pc].instruction.no_ops + 1;
    }

    for (size_t i = 0; i < mod->procedure_count; ++i) {
        const proc_runtime *procedure = &mod->procedures[i];
        if (procedure->binarySpace == image &&
            !mark_target(words, count, procedure->start, WORD_PROCEDURE))
            return "unresolved-procedure-entry";
    }

    return NULL;
}

static const char *scan_module_targets(const module *mod, unsigned char *words)
{
    const bin_space *image = &mod->segment;
    const bin_code *code = image->binary;
    const size_t count = image->inst_size;
    for (size_t pc = 0; pc < count;) {
        const opcode_layout *layout = &layouts[code[pc].instruction.opcode];
        const size_t operands = (size_t)code[pc].instruction.no_ops;
        int direct = 0;
        for (size_t i = 0; i < operands; ++i) {
            if (layout->operands[i] != 'L') continue;
            /* FLOW_NEXT label operands register an asynchronous entry root
             * (SIGBR, SIGBRV or SIGCALLBR), not a same-instruction transfer. */
            const unsigned char kind = layout->flow == FLOW_NEXT ?
                WORD_HANDLER : WORD_BRANCH;
            if (!mark_target(words, count, code[pc + i + 1].index, kind))
                return kind == WORD_HANDLER ? "unresolved-handler-entry" :
                                             "unresolved-branch-target";
            direct = 1;
        }
        if (!direct && (layout->flow == FLOW_COND || layout->flow == FLOW_JUMP)) {
            if (!is_jump_table_opcode(code[pc].instruction.opcode) ||
                !operands || layout->operands[operands - 1] != 'B')
                return "unresolved-transfer";
            if (!mark_jump_table(image, code[pc + operands].index, words))
                return "unresolved-jump-table";
        }
        pc += operands + 1;
    }
    return NULL;
}

static const char *interior_root_reason(unsigned char marks)
{
    if (marks & WORD_HANDLER) return "handler-interior-entry";
    if (marks & WORD_PROCEDURE) return "procedure-interior-entry";
    if (marks & WORD_TABLE) return "jump-table-interior-entry";
    return NULL;
}

/* The module scan has already checked every instruction boundary and direct target.
 * Keep source provenance here so branches within the interpreted tail can
 * reach the latch without turning it into an alternate loop entry. */
static size_t outside_loop_target(const bin_space *image,
                                  const rxvm_jit_region *region)
{
    for (size_t pc = 0; pc < image->inst_size;) {
        const bin_code *code = image->binary + pc;
        const opcode_layout *layout = &layouts[code->instruction.opcode];
        const size_t operands = (size_t)code->instruction.no_ops;
        if ((pc < region->header_pc || pc >= region->taken_pc) &&
            (layout->flow == FLOW_COND || layout->flow == FLOW_JUMP)) {
            for (size_t i = 0; i < operands; ++i) {
                if (layout->operands[i] != 'L') continue;
                const size_t target = code[i + 1].index;
                if (target > region->header_pc && target < region->taken_pc)
                    return target;
            }
        }
        pc += operands + 1;
    }
    return SIZE_MAX;
}

static const char *validate_attribute_prefix(const module_sites *image,
                                              site_record *record)
{
    const rxvm_jit_region *region = &record->site.region;
    const bin_space *binary = &image->owner->segment;
    const unsigned char *words = image->words;
    const size_t after_mkref = region->exit_pc +
        (size_t)binary->binary[region->exit_pc].instruction.no_ops + 1;
    if (!(words[after_mkref] & WORD_INSTRUCTION) ||
        !(words[region->taken_pc] & WORD_INSTRUCTION))
        return "unresolved-region-boundary";

    /* The native prefix has no internal direct branch targets. All roots of
     * the containing counted loop must also pass through its header. */
    for (size_t pc = region->header_pc + 1; pc < region->taken_pc; ++pc) {
        const unsigned char marks = words[pc];
        const char *refusal = interior_root_reason(marks);
        if (!refusal && pc < region->exit_pc && (marks & WORD_BRANCH))
            refusal = "external-interior-entry";
        if (refusal) {
            record->blocked_target_pc = pc;
            return refusal;
        }
    }
    record->blocked_target_pc = outside_loop_target(binary, region);
    if (record->blocked_target_pc != SIZE_MAX) return "external-interior-entry";
    return NULL;
}

static const char *prepare_module_layout(module_sites *image)
{
    if (!image->words && !image->layout_refusal) {
        image->words = calloc(image->owner->segment.inst_size, sizeof(*image->words));
        image->layout_refusal = image->words ? scan_module_layout(image->owner, image->words) :
                                              "validation-unavailable";
    }
    return image->layout_refusal;
}

static const char *prepare_module_targets(module_sites *image)
{
    if (!image->checked) {
        image->checked = 1;
        image->refusal = prepare_module_layout(image);
        if (!image->refusal) image->refusal = scan_module_targets(image->owner, image->words);
    }
    return image->refusal;
}

#include "rxvm_jit_general_decode.inc"
#include "rxvm_jit_recursive_decode.inc"

static const char *validate_site(module_sites *image, site_record *record)
{
    const char *refusal = prepare_module_targets(image);
    if (refusal) return refusal;

    const module *mod = image->owner;
    const rxvm_jit_region *region = &record->site.region;
    const unsigned char *words = image->words;
    if (!(words[region->header_pc] & WORD_INSTRUCTION) ||
        !(words[region->exit_pc] & WORD_INSTRUCTION))
        return "unresolved-region-boundary";
    if (region->kind == RXVM_JIT_ATTRIBUTE_PREFIX)
        return validate_attribute_prefix(image, record);

    /* The exact shape contains only one branch to its interior, the BNE
     * targeting the latch. With no other entry, the header dominates it.
     * A call return can only be the successor of a call; no region
     * instruction is a call or admits an outside fallthrough to its interior. */
    for (size_t pc = region->header_pc + 1; pc < region->exit_pc; ++pc) {
        const unsigned char marks = words[pc];
        const char *refusal = interior_root_reason(marks);
        if (!refusal && ((marks & WORD_MULTIPLE_BRANCHES) ||
                         ((marks & WORD_BRANCH) && pc != region->latch_pc)))
            refusal = "external-interior-entry";
        if (refusal) {
            record->blocked_target_pc = pc;
            return refusal;
        }
    }
    if (words[region->exit_pc] & WORD_PROCEDURE) return "procedure-exit-boundary";

    const bin_space *binary = &mod->segment;
    size_t length;
    const size_t name = binary->binary[region->signal_pc + 1].index;
    const unsigned char *payload = pool_payload(binary, name, STRING_CONST, &length);
    if (!payload || !length || payload[length] != 0 || memchr(payload, 0, length))
        return "unresolved-signal-literal";
    record->signal_name = copy_string((const char *)payload);
    return NULL;
}

static int compile_fused(rxvm_jit_sites *sites, const module *mod,
                         const proc_runtime *procedure, site_record *record) {
    rxvm_jit_region *region = &record->site.region;
    rxvm_jit_region decoded = *region;
    rxvm_jit_fused *fused = calloc(1, sizeof(*fused));
    rxvm_jit_caller *caller = calloc(1, sizeof(*caller));
    rxvm_jit_method *method = calloc(1, sizeof(*method));
    if (!fused || !caller || !method) {
        record->refusal = "validation-unavailable";
    } else {
        record->refusal = rxvm_jit_decode_fused(sites, mod, procedure, region->latch_pc,
                region->header_pc, sites->fused_header_poll, &decoded, caller, method, fused,
                &record->blocked_target_pc);
    }
    if (record->refusal) {
        if (fused) free((rxvm_jit_fused_sweep *)fused->sweep);
        free(fused);
        free(caller);
        free(method);
        return 0;
    }
    *region = decoded;
    fused->fast_mkref = sites->fused_fast_mkref;
    fused->fast_ret = sites->fused_fast_ret;
    fused->profile_fast_paths = record->fused_profile;
    fused->sweep_direct = sites->sweep_direct;
    fused->direct_value_size = sizeof(value);
    region->fused = fused;
    region->caller = caller;
    region->method = method;
    record->region_valid = 1;
    if (!rxvm_jit_compile(region, &record->site.program)) {
        record->refusal = "compile-failed";
        return 0;
    }
    return 1;
}

const rxvm_jit_site *rxvm_jit_site_visit(rxvm_jit_sites *sites,
        const module *mod, const proc_runtime *procedure, size_t from_pc,
        size_t pc, int *refused)
{
    if (refused) *refused = 0;
    if (!sites || sites->method_mode || !mod || !procedure || !mod->segment.binary ||
        procedure->binarySpace != &mod->segment || pc < procedure->start ||
        !is_direct_backedge(&mod->segment, from_pc, pc))
        return NULL;

    module_sites *image = get_module_sites(sites, mod);
    if (!image) return NULL;
    site_record *record = image->sites;
    while (record && (record->procedure != procedure ||
                      record->site.region.header_pc != pc ||
                      record->site.region.latch_pc != from_pc))
        record = record->next;
    if (!record) {
        const size_t end = procedure_end(mod, procedure);
        if (from_pc >= end) return NULL;
        record = calloc(1, sizeof(*record));
        if (!record) return NULL;
        record->site.region.header_pc = pc;
        record->site.region.latch_pc = from_pc;
        if (sites->fused_mode) {
            record->site.region.kind = RXVM_JIT_FUSED_LOOP;
            record->fused_profile = sites->profile_path != NULL;
            record->sweep = sites->sweep_mode;
        }
        if (sites->general_mode) record->site.region.kind = RXVM_JIT_GENERAL_LOOP;
        record->procedure = procedure;
        record->procedure_pc = procedure->start;
        record->procedure_end = end;
        record->blocked_target_pc = SIZE_MAX;
        record->general_budget_retry_pc = SIZE_MAX;
        if (sites->profile_path) record->procedure_name = copy_string(procedure->name);
        record->next = image->sites;
        image->sites = record;
    }

    if (record->taken_backedges < UINT64_MAX) ++record->taken_backedges;
    if (record->taken_backedges < sites->threshold) return NULL;
    if (record->refusal) {
        if (refused) *refused = 1;
        return NULL;
    }
    if (!record->site.program.entry) {
        if (sites->fused_mode || sites->general_mode) {
            const uint64_t started = sites->profile_path ? jit_profile_now_ns() : 0;
            const int compiled = sites->fused_mode
                    ? compile_fused(sites, mod, procedure, record)
                    : compile_general(sites, mod, procedure, record);
            if (started) {
                const uint64_t finished = jit_profile_now_ns();
                if (finished >= started) record->jit_compile_ns = finished - started;
            }
            if (refused) *refused = !compiled && record->refusal != NULL;
            return compiled ? &record->site : NULL;
        }
        if (!match_shape(&mod->segment, record)) {
            record->refusal = "unsupported-loop-shape";
            return NULL;
        }
        record->region_valid = 1;
        record->refusal = validate_site(image, record);
        if (record->refusal) return NULL;
        if (!rxvm_jit_compile(&record->site.region, &record->site.program)) {
            record->refusal = "compile-failed";
            return NULL;
        }
    }
    return &record->site;
}

int rxvm_jit_call_region_visit(rxvm_jit_sites *sites,
        const proc_runtime *caller, const proc_runtime *callee, const bin_code *return_pc,
        int private_opcode)
{
    if (!sites->call_region_procedure || !caller || !caller->name || !caller->binarySpace)
        return 0;
    const bin_space *space = caller->binarySpace;
    const module *mod = space->module;
    const size_t call = sites->call_region_call;
    const char *name = caller->name;
    if (strncmp(name, "§", sizeof("§") - 1) == 0 &&
        strncmp(sites->call_region_procedure, "§", sizeof("§") - 1) != 0)
        name += sizeof("§") - 1;
    if (!mod || space != &mod->segment || !mod->execution_image || !space->binary ||
        call < caller->start || call >= space->inst_size ||
        strncmp(name, sites->call_region_procedure, sites->call_region_name_length) ||
        name[sites->call_region_name_length] != '\0') return 0;

    const opcode_layout *layout = instruction_layout(space, call);
    if (!layout || general_cross_ops[space->binary[call].instruction.opcode] != RXVM_JIT_G_CALL ||
        call + (size_t)space->binary[call].instruction.no_ops + 1 >= space->inst_size ||
        return_pc != mod->execution_image + call + space->binary[call].instruction.no_ops + 1 ||
        mod->execution_image[call + 2].handler != callee) return 0;

    module_sites *image = get_module_sites(sites, mod);
    if (!image) return 1;
    site_record *record = image->sites;
    while (record && (record->procedure != caller || record->site.region.latch_pc != SIZE_MAX))
        record = record->next;
    if (!record) {
        const size_t end = procedure_end(mod, caller);
        if (sites->call_region_start < caller->start || sites->call_region_end >= end)
            return 1;
        record = calloc(1, sizeof(*record));
        if (!record) return 1;
        record->site.region = (rxvm_jit_region){
            .kind = RXVM_JIT_GENERAL_LOOP, .header_pc = sites->call_region_start,
            .latch_pc = SIZE_MAX, .exit_pc = sites->call_region_end,
        };
        record->general_call_pc = call;
        record->procedure = caller;
        record->procedure_pc = caller->start;
        record->procedure_end = end;
        record->blocked_target_pc = SIZE_MAX;
        record->general_budget_retry_pc = SIZE_MAX;
        if (sites->profile_path) record->procedure_name = copy_string(caller->name);
        record->next = image->sites;
        image->sites = record;
    }
    if (record->caller_visits < UINT64_MAX) ++record->caller_visits;
    if (record->caller_visits < sites->threshold) return 0;
    if (record->refusal) return 1;
    if (!record->site.program.entry) {
        const uint64_t started = sites->profile_path ? jit_profile_now_ns() : 0;
        const int compiled = compile_general(sites, mod, caller, record);
        if (started) {
            const uint64_t finished = jit_profile_now_ns();
            if (finished >= started) record->jit_compile_ns = finished - started;
        }
        if (!compiled) return 1;
    }
    if (!rxvm_jit_loop_install(sites, &record->site,
                mod->execution_image + record->site.region.header_pc, private_opcode))
        record->refusal = "caller-entry-installation";
    return 1;
}

int rxvm_jit_loop_install(rxvm_jit_sites *sites, const rxvm_jit_site *site,
        bin_code *word, int private_opcode) {
    site_record *record = (site_record *)site;
    if (record->patch_word && record->patch_word != word) return 0;
    if (record->patch_word && word->instruction.opcode == private_opcode &&
        word->instruction.no_ops == record->patch_index) return 1;
    if (site->region.kind == RXVM_JIT_GENERAL_LOOP) {
        /* A prepared R1/R2 rewrite must keep owning its original span. */
        const bin_code *canonical = record->procedure->binarySpace->binary + site->region.header_pc;
        if (word->instruction.opcode != canonical->instruction.opcode ||
            word->instruction.no_ops != canonical->instruction.no_ops) return 0;
    } else if (word->instruction.opcode != OP_IGT_REG_REG_REG || word->instruction.no_ops != 3) {
        return 0;
    }

    if (!record->patch_index) {
        if (sites->patch_count >= INT_MAX ||
            sites->patch_count >= SIZE_MAX / sizeof(*sites->patch_slots)) return 0;
        if (sites->patch_count == sites->patch_capacity) {
            size_t capacity = sites->patch_capacity ? sites->patch_capacity * 2 : 16;
            if (capacity > SIZE_MAX / sizeof(*sites->patch_slots) || capacity > INT_MAX)
                capacity = sites->patch_count + 1;
            site_record **slots = realloc(sites->patch_slots, capacity * sizeof(*slots));
            if (!slots) return 0;
            sites->patch_slots = slots;
            sites->patch_capacity = capacity;
        }
        sites->patch_slots[sites->patch_count++] = record;
        record->patch_index = (int)sites->patch_count;
    }
    record->original_word = *word;
    record->patch_word = word;
    record->patch_opcode = private_opcode;
    word->instruction.opcode = private_opcode;
    word->instruction.no_ops = record->patch_index;
    if (record->fused_profile && record->fused_installations < UINT64_MAX)
        ++record->fused_installations;
    if (site->region.kind == RXVM_JIT_GENERAL_LOOP && sites->profile_path &&
        record->general_installations < UINT64_MAX)
        ++record->general_installations;
    return 1;
}

const rxvm_jit_site *rxvm_jit_loop_installed(const rxvm_jit_sites *sites,
        const proc_runtime *procedure, const bin_code *word) {
    const int index = word->instruction.no_ops;
    if (!sites || index <= 0 || (size_t)index > sites->patch_count) return NULL;
    const site_record *record = sites->patch_slots[index - 1];
    const int same_procedure = record->procedure == procedure ||
        (record->site.region.recursive && recursive_same_procedure(record->procedure, procedure));
    return same_procedure && record->patch_word == word ? &record->site : NULL;
}

void rxvm_jit_loop_restore(const rxvm_jit_site *site) {
    site_record *record = (site_record *)site;
    bin_code *word = record->patch_word;
    if (word && word->instruction.opcode == record->patch_opcode &&
        word->instruction.no_ops == record->patch_index) *word = record->original_word;
    record->patch_word = NULL;
}

#include "rxvm_jit_recursive_sites.inc"

static const char *decode_caller(module_sites *image, site_record *record,
                                 rxvm_jit_caller *caller)
{
    enum { CALL_WIDTH = 4, COUNT_OFFSET = 3, LATCH_OFFSET = 7, TAIL_WIDTH = 10 };
    const bin_space *binary = &image->owner->segment;
    const size_t pc = record->site.region.header_pc;
    const size_t end = record->procedure_end;
    if (pc < record->procedure_pc || pc - record->procedure_pc < CALL_WIDTH ||
        pc >= end || end - pc <= TAIL_WIDTH || record->procedure->locals <= 0)
        return "unsupported-caller-shape";

    const size_t call_pc = pc - CALL_WIDTH;
    const size_t count_pc = pc + COUNT_OFFSET;
    const size_t latch_pc = pc + LATCH_OFFSET;
    const bin_code *call = binary->binary + call_pc;
    const bin_code *branch = binary->binary + pc;
    const bin_code *count = binary->binary + count_pc;
    const bin_code *latch = binary->binary + latch_pc;
    const unsigned char *words = image->words;
    if (!(words[call_pc] & WORD_INSTRUCTION) || !(words[pc] & WORD_INSTRUCTION) ||
        !(words[count_pc] & WORD_INSTRUCTION) || !(words[latch_pc] & WORD_INSTRUCTION) ||
        !has_opcode(call, OP_CALL1_REG_FUNC_REG, 3) ||
        !has_opcode(branch, OP_BRF_ID_REG, 2) ||
        !has_opcode(count, OP_IADD_REG_REG_INT, 3) ||
        !has_opcode(latch, OP_BCTP_ID_REG, 2) ||
        branch[1].index != latch_pc || branch[2].index != call[1].index ||
        count[2].index != count[1].index || count[3].iconst <= 0)
        return "unsupported-caller-shape";

    const proc_runtime *callee = image->execution ? image->execution[call_pc + 2].handler : NULL;
    if (!callee || !callee->binarySpace || callee->start >= callee->binarySpace->inst_size)
        return "caller-not-bytecode";

    const size_t loop_head = latch[1].index;
    if (loop_head < record->procedure_pc || loop_head >= call_pc ||
        !(words[loop_head] & WORD_INSTRUCTION))
        return "unsupported-caller-shape";

    /* Use the existing counted-prefix decoder and CFG proof for the next
     * trip. CALL1/BRF/IADD are still within that proven loop body. */
    site_record prefix = {
        .site.region = { .header_pc = loop_head, .latch_pc = latch_pc },
        .procedure = record->procedure,
        .procedure_end = end,
        .blocked_target_pc = SIZE_MAX
    };
    rxvm_jit_region *region = &prefix.site.region;
    if (!match_attribute_prefix(binary, &prefix, region) ||
        region->exit_pc + 3 > call_pc)
        return "unsupported-caller-prefix";
    const char *refusal = validate_attribute_prefix(image, &prefix);
    if (refusal) {
        record->blocked_target_pc = prefix.blocked_target_pc;
        return refusal;
    }

    const size_t registers[] = {
        branch[2].index, count[1].index, region->iv_reg, region->condition_reg,
        region->bound_reg, region->object_reg, region->destination_reg
    };
    const size_t locals = (size_t)record->procedure->locals;
    size_t max_reg = 0;
    for (size_t i = 0; i < sizeof(registers) / sizeof(registers[0]); ++i) {
        if (registers[i] >= locals) return "caller-register-range";
        if (max_reg < registers[i]) max_reg = registers[i];
    }

    *caller = (rxvm_jit_caller){
        .call_pc = call_pc, .count_pc = count_pc, .loop_head_pc = loop_head,
        .result_reg = branch[2].index, .count_reg = count[1].index, .max_reg = max_reg,
        .count_step = count[3].iconst,
        .int_offset = offsetof(value, int_value),
        .reference_payload_offset = offsetof(value, reference_payload),
        .native_ops_offset = offsetof(value, native_payload_ops),
        .attribute_count_offset = offsetof(value, num_attributes),
        .attributes_offset = offsetof(value, attributes),
#ifdef CREXX_RXVM_JIT_ASYNC_TEST
        .test_poll = 1,
#endif
    };
    region->header_pc = pc;
    region->kind = RXVM_JIT_CALLER_LOOP;
    region->caller = caller;
    record->site.region = *region;
    return NULL;
}

static site_record *find_caller_site(rxvm_jit_sites *sites, const module *mod,
        const proc_runtime *procedure, size_t return_pc)
{
    const bin_space *binary = &mod->segment;
    /* Uninteresting returns do not allocate. The full boundary map is
     * checked once the candidate has reached its compilation threshold. */
    if (return_pc < procedure->start || return_pc - procedure->start < 4 ||
        return_pc >= binary->inst_size ||
        !has_opcode(binary->binary + return_pc, OP_BRF_ID_REG, 2) ||
        !has_opcode(binary->binary + return_pc - 4, OP_CALL1_REG_FUNC_REG, 3))
        return NULL;
    module_sites *image = get_module_sites(sites, mod);
    if (!image) return NULL;
    for (site_record *record = image->sites; record; record = record->next) {
        if (record->site.region.kind == RXVM_JIT_CALLER_LOOP &&
            record->procedure == procedure && record->site.region.header_pc == return_pc)
            return record;
    }
    const size_t end = procedure_end(mod, procedure);
    if (return_pc >= end) return NULL;
    site_record *record = calloc(1, sizeof(*record));
    if (!record) return NULL;
    record->procedure = procedure;
    record->procedure_pc = procedure->start;
    record->procedure_end = end;
    record->blocked_target_pc = SIZE_MAX;
    record->site.region.kind = RXVM_JIT_CALLER_LOOP;
    record->site.region.header_pc = return_pc;
    record->caller_profile = sites->profile_path != NULL;
    if (record->caller_profile) record->procedure_name = copy_string(procedure->name);
    record->next = image->sites;
    image->sites = record;
    return record;
}

const rxvm_jit_site *rxvm_jit_caller_visit(rxvm_jit_sites *sites, const module *mod,
        const proc_runtime *procedure, size_t return_pc)
{
    if (!sites || !sites->caller_mode || !mod || !procedure || !mod->segment.binary ||
        procedure->binarySpace != &mod->segment)
        return NULL;
    const size_t slot = ((uintptr_t)procedure / sizeof(void *) + return_pc) %
                        (sizeof(sites->callers) / sizeof(sites->callers[0]));
    method_lookup *lookup = &sites->callers[slot];
    if (lookup->procedure != procedure || lookup->mod != mod ||
        lookup->start_pc != return_pc || lookup->canonical != mod->segment.binary ||
        lookup->execution != mod->execution_image) {
        *lookup = (method_lookup){
            .mod = mod, .canonical = mod->segment.binary, .execution = mod->execution_image,
            .procedure = procedure, .start_pc = return_pc,
            .record = find_caller_site(sites, mod, procedure, return_pc)
        };
    }
    site_record *record = lookup->record;
    if (!record) return NULL;
    if ((record->caller_profile || record->caller_visits < sites->threshold) &&
        record->caller_visits < UINT64_MAX)
        ++record->caller_visits;
    if (record->caller_visits < sites->threshold || record->refusal) return NULL;
    if (record->site.program.entry) return &record->site;

    module_sites *image = get_module_sites(sites, mod);
    record->refusal = image ? prepare_module_targets(image) : "validation-unavailable";
    if (record->refusal) return NULL;
    rxvm_jit_caller *caller = calloc(1, sizeof(*caller));
    if (!caller) {
        record->refusal = "validation-unavailable";
        return NULL;
    }
    record->refusal = decode_caller(image, record, caller);
    if (record->refusal) {
        free(caller);
        return NULL;
    }
    record->region_valid = 1;
    if (!rxvm_jit_compile(&record->site.region, &record->site.program)) {
        record->refusal = "compile-failed";
        return NULL;
    }
    return &record->site;
}

int rxvm_jit_valid_caller_exit(const rxvm_jit_region *region, uint32_t outcome,
                              const rxvm_jit_state *state)
{
    if (!region || !region->caller || !state || state->iterations) return 0;
    const rxvm_jit_caller *caller = region->caller;
    const size_t pc = state->exit_pc;
    const uint32_t completed = state->completed;
    if (outcome == RXVM_JIT_EXIT_RESUME) {
        if (pc == region->exit_pc) return completed == 5 || completed == 6;
        return pc == region->taken_pc && (completed == 4 || completed == 5);
    }
    if (outcome != RXVM_JIT_EXIT_GUARD && outcome != RXVM_JIT_EXIT_INTERRUPT)
        return 0;
    if (pc == region->header_pc) return completed == 0;
    if (pc == caller->count_pc) return completed == 1;
    if (pc == region->latch_pc) return completed == 1 || completed == 2;
    if (pc == caller->loop_head_pc) return completed == 2 || completed == 3;
    if (pc == region->branch_pc)
        return outcome == RXVM_JIT_EXIT_INTERRUPT && (completed == 3 || completed == 4);
    return pc == region->attribute_pc && (completed == 4 || completed == 5);
}

static int checked_method_receiver(const bin_space *image,
        const proc_runtime *procedure, size_t start_pc, size_t *receiver)
{
    if (procedure->locals <= 0 || image->globals < 0 ||
        start_pc >= image->inst_size || start_pc < procedure->start ||
        start_pc - procedure->start != 6)
        return 0;

    const bin_code *prologue = image->binary + procedure->start;
    if (!has_opcode(prologue, OP_ASSERTINITIALIZED_REG, 1) ||
        !has_opcode(prologue + 2, OP_NUMSCI_INT_INT_INT, 3))
        return 0;

    /* Frame storage puts a0 (the argument count) after locals and globals. */
    const size_t locals = (size_t)procedure->locals;
    const size_t globals = (size_t)image->globals;
    if (globals > SIZE_MAX - locals - 1) return 0;
    *receiver = locals + globals + 1;
    return prologue[1].index == *receiver;
}

static site_record *find_method_site(rxvm_jit_sites *sites, const module *mod,
        const proc_runtime *procedure, size_t start_pc)
{
    size_t receiver;
    if (!checked_method_receiver(&mod->segment, procedure, start_pc, &receiver))
        return NULL;

    module_sites *image = get_module_sites(sites, mod);
    if (!image) return NULL;
    for (site_record *record = image->sites; record; record = record->next) {
        if (record->procedure == procedure && record->site.region.header_pc == start_pc)
            return record;
    }

    const size_t end = procedure_end(mod, procedure);
    if (start_pc >= end) return NULL;
    site_record *record = calloc(1, sizeof(*record));
    if (!record) return NULL;
    record->procedure = procedure;
    record->procedure_pc = procedure->start;
    record->procedure_end = end;
    record->blocked_target_pc = SIZE_MAX;
    record->site.region.header_pc = start_pc;
    record->site.region.kind = RXVM_JIT_METHOD_TRACE;
    record->method_profile = sites->profile_path != NULL;
    if (record->method_profile) record->procedure_name = copy_string(procedure->name);
    record->next = image->sites;
    image->sites = record;
    return record;
}

static int method_slot_is_linked(const rxvm_jit_method *method, size_t slot)
{
    for (size_t i = method->count; i > 0; --i) {
        const rxvm_jit_method_op *op = &method->ops[i - 1];
        if (op->opcode == RXVM_JIT_M_LINKATTR && op->a == slot) return 1;
        if (op->opcode == RXVM_JIT_M_UNLINK && op->a == slot) return 0;
        if (op->opcode == RXVM_JIT_M_UNLINK2 && (op->a == slot || op->b == slot))
            return 0;
    }
    return 0;
}

static int method_field(rxvm_jit_method *method, int64_t field)
{
    if (field < 1 || (uint64_t)field > SIZE_MAX / sizeof(value *)) return 0;
    if ((size_t)field > method->max_attr) method->max_attr = (size_t)field;
    return 1;
}

enum {
    METHOD_READS_ATTRIBUTE = 1u,
    METHOD_WRITES_ATTRIBUTE = 2u,
    METHOD_ADDS_INTEGER = 4u
};

static const char *decode_method_op(rxvm_jit_method *method, const bin_code *code,
        size_t locals, rxvm_jit_method_op *op, unsigned int *work)
{
    if (code->instruction.no_ops) op->a = code[1].index;
    switch (code->instruction.opcode) {
    case OP_LOAD_REG_INT:
        op->opcode = RXVM_JIT_M_LOAD;
        op->literal = code[2].iconst;
        break;
    case OP_LINKATTR1_REG_REG_INT:
        op->opcode = RXVM_JIT_M_LINKATTR;
        op->b = code[2].index;
        op->literal = code[3].iconst;
        if (op->b != method->receiver_reg) return "method-receiver-mismatch";
        if (op->a >= locals) return "method-register-range";
        /* The literal LINKATTR1 handler narrows its index to int. */
        if (op->literal > INT_MAX || !method_field(method, op->literal))
            return "method-attribute-range";
        *work |= METHOD_READS_ATTRIBUTE;
        return NULL;
    case OP_IADD_REG_REG_REG:
        op->opcode = RXVM_JIT_M_ADD;
        op->b = code[2].index;
        op->c = code[3].index;
        if (op->b >= locals || op->c >= locals) return "method-register-range";
        *work |= METHOD_ADDS_INTEGER;
        break;
    case OP_UNLINKN_REG_REG:
        op->opcode = RXVM_JIT_M_UNLINK2;
        op->b = code[2].index;
        return op->a < locals && op->b < locals ? NULL : "method-register-range";
    case OP_ISETATTR1_REG_INT_REG:
        op->opcode = RXVM_JIT_M_SETATTR;
        op->b = code[3].index;
        op->literal = code[2].iconst;
        if (op->a != method->receiver_reg) return "method-receiver-mismatch";
        if (op->b >= locals) return "method-register-range";
        if (!method_field(method, op->literal)) return "method-attribute-range";
        *work |= METHOD_WRITES_ATTRIBUTE;
        return NULL;
    case OP_IGT_REG_REG_INT:
    case OP_ILT_REG_REG_INT:
        op->opcode = code->instruction.opcode == OP_IGT_REG_REG_INT ?
                     RXVM_JIT_M_GT : RXVM_JIT_M_LT;
        op->b = code[2].index;
        op->literal = code[3].iconst;
        if (op->b >= locals) return "method-register-range";
        break;
    case OP_UNLINK_REG:
        op->opcode = RXVM_JIT_M_UNLINK;
        return op->a < locals ? NULL : "method-register-range";
    case OP_BRF_ID_REG:
        op->opcode = RXVM_JIT_M_BRFALSE;
        op->a = code[2].index;
        op->b = code[1].index;
        op->c = op->pc + 3;
        return op->a < locals ? NULL : "method-register-range";
    default:
        return "unsupported-method-opcode";
    }

    if (op->a >= locals) return "method-register-range";
    if (method_slot_is_linked(method, op->a)) return "method-linked-write";
    return NULL;
}

static const char *decode_method(const module_sites *image, site_record *record,
                                 rxvm_jit_method *method)
{
    const bin_space *binary = &image->owner->segment;
    const size_t start = record->site.region.header_pc;
    const size_t end = record->procedure_end;
    const size_t locals = (size_t)record->procedure->locals;
    size_t receiver;
    if (!checked_method_receiver(binary, record->procedure, start, &receiver))
        return "unsupported-method-prologue";
    if (!(image->words[record->procedure_pc] & WORD_INSTRUCTION))
        return "invalid-method-instruction";

    method->receiver_reg = receiver;
    method->max_reg = receiver;
    method->int_offset = offsetof(value, int_value);
    method->reference_payload_offset = offsetof(value, reference_payload);
    method->native_ops_offset = offsetof(value, native_payload_ops);
#ifdef CREXX_RXVM_JIT_ASYNC_TEST
    method->test_poll = 1;
#endif

    unsigned int work = 0;
    size_t pc = start;
    while (pc < end) {
        const bin_code *code = binary->binary + pc;
        const unsigned char marks = image->words[pc];
        if (!(marks & WORD_INSTRUCTION) ||
            (size_t)code->instruction.no_ops >= end - pc)
            return "invalid-method-instruction";
        const char *root = interior_root_reason(marks);
        if (root) {
            record->blocked_target_pc = pc;
            return root;
        }
        if (code->instruction.opcode == OP_RET_REG) {
            if (code[1].index >= locals) return "method-register-range";
            if (work != (METHOD_READS_ATTRIBUTE | METHOD_WRITES_ATTRIBUTE |
                         METHOD_ADDS_INTEGER))
                return "insufficient-method-work";
            record->site.region.exit_pc = pc;
            return NULL;
        }
        if (method->count == sizeof(method->ops) / sizeof(method->ops[0]))
            return "method-trace-too-long";

        rxvm_jit_method_op *op = &method->ops[method->count];
        op->pc = pc;
        const char *refusal = decode_method_op(method, code, locals, op, &work);
        if (refusal) return refusal;
        ++method->count;

        if (op->opcode == RXVM_JIT_M_BRFALSE) {
            /* Follow the taken branch. The original fallthrough stays in the VM. */
            if (op->b <= op->c || op->b >= end ||
                !(image->words[op->b] & WORD_INSTRUCTION) ||
                !(image->words[op->c] & WORD_INSTRUCTION))
                return "method-branch-target";
            pc = op->b;
        } else {
            pc += (size_t)code->instruction.no_ops + 1;
        }
    }
    return "method-return-missing";
}

/* The stock Bounce census selected its first BRFALSE fallthrough. Apply the
 * same branch ordinal to traces with this clamp-and-argument shape. The
 * original SWAPCALL and its callee remain under the interpreter. */
static void decode_method_side(const module_sites *image, size_t locals,
                               rxvm_jit_method *method)
{
    size_t branch_index = 0;
    while (branch_index < method->count &&
           method->ops[branch_index].opcode != RXVM_JIT_M_BRFALSE) {
        ++branch_index;
    }
    if (branch_index == method->count) return;

    const bin_space *binary = &image->owner->segment;
    const rxvm_jit_method_op *branch = &method->ops[branch_index];
    const rxvm_jit_method_opcode expected[] = {
        RXVM_JIT_M_LOAD, RXVM_JIT_M_SETATTR, RXVM_JIT_M_LINKATTR, RXVM_JIT_M_LOAD
    };
    const size_t side_count = sizeof(expected) / sizeof(expected[0]);
    rxvm_jit_method path = *method;
    path.count = branch_index + 1;
    if (side_count > sizeof(path.ops) / sizeof(path.ops[0]) - path.count) return;

    size_t pc = branch->c;
    unsigned int work = 0;
    for (size_t i = 0; i < side_count; ++i) {
        if (pc >= branch->b || !instruction_layout(binary, pc) ||
            !(image->words[pc] & WORD_INSTRUCTION) ||
            (image->words[pc] & WORD_BRANCH) ||
            interior_root_reason(image->words[pc])) {
            return;
        }
        rxvm_jit_method_op *op = &path.ops[path.count];
        *op = (rxvm_jit_method_op){ .pc = pc };
        const bin_code *code = binary->binary + pc;
        if (decode_method_op(&path, code, locals, op, &work) ||
            op->opcode != expected[i]) {
            return;
        }
        ++path.count;
        pc += (size_t)code->instruction.no_ops + 1;
    }

    const rxvm_jit_method_op *side = path.ops + branch_index + 1;
    if (path.max_attr != method->max_attr ||
        side[1].b != side[0].a || side[3].literal != 1 ||
        pc >= branch->b || !instruction_layout(binary, pc) ||
        !(image->words[pc] & WORD_INSTRUCTION) ||
        !has_opcode(binary->binary + pc, OP_SWAPCALL_REG_FUNC_REG_REG_REG, 5) ||
        branch->b - pc < 6) {
        return;
    }
    const bin_code *call = binary->binary + pc;
    if (call[3].index != side[3].a || call[4].index != side[2].a ||
        call[5].index != side[3].a + 1 || call[5].index >= locals) {
        return;
    }

    method->side_branch = branch_index;
    method->side_resume_pc = pc;
    method->side_count = side_count;
    memcpy(method->side_ops, side, side_count * sizeof(side[0]));
}

const rxvm_jit_site *rxvm_jit_method_visit(rxvm_jit_sites *sites,
        const module *mod, const proc_runtime *procedure, size_t start_pc)
{
    if (!sites || !sites->method_mode || !mod || !procedure || !mod->segment.binary ||
        procedure->binarySpace != &mod->segment)
        return NULL;

    const size_t slot = ((uintptr_t)procedure / sizeof(void *) + start_pc) %
                        (sizeof(sites->methods) / sizeof(sites->methods[0]));
    method_lookup *lookup = &sites->methods[slot];
    if (lookup->procedure != procedure || lookup->mod != mod ||
        lookup->start_pc != start_pc || lookup->canonical != mod->segment.binary ||
        lookup->execution != mod->execution_image) {
        *lookup = (method_lookup) {
            .mod = mod,
            .canonical = mod->segment.binary,
            .execution = mod->execution_image,
            .procedure = procedure,
            .start_pc = start_pc,
            .record = find_method_site(sites, mod, procedure, start_pc)
        };
    }
    site_record *record = lookup->record;
    if (!record) return NULL;
    if ((record->method_profile || record->method_visits < sites->threshold) &&
        record->method_visits < UINT64_MAX)
        ++record->method_visits;
    if (record->method_visits < sites->threshold || record->refusal) return NULL;
    if (record->site.program.entry) return &record->site;

    module_sites *image = get_module_sites(sites, mod);
    record->refusal = image ? prepare_module_targets(image) : "validation-unavailable";
    if (record->refusal) return NULL;
    rxvm_jit_method *method = calloc(1, sizeof(*method));
    if (!method) {
        record->refusal = "validation-unavailable";
        return NULL;
    }
    record->refusal = decode_method(image, record, method);
    if (record->refusal) {
        free(method);
        return NULL;
    }
    if (sites->method_side_path) {
        decode_method_side(image, (size_t)procedure->locals, method);
    }
    record->site.region.method = method;
    record->region_valid = 1;
    if (!rxvm_jit_compile(&record->site.region, &record->site.program)) {
        record->refusal = "compile-failed";
        return NULL;
    }
    return &record->site;
}

static uint64_t add_count(uint64_t value, uint64_t add)
{
    return add > UINT64_MAX - value ? UINT64_MAX : value + add;
}

static int resolved_direct_call(const proc_runtime *caller, const void *return_pc,
                                const proc_runtime *callee)
{
    const bin_space *image = caller->binarySpace;
    if (!image || !image->module || !image->binary || !image->module->execution_image)
        return 0;

    const module *mod = image->module;
    const uintptr_t base = (uintptr_t)mod->execution_image;
    const uintptr_t address = (uintptr_t)return_pc;
    if (address < base || (address - base) % sizeof(bin_code)) return 0;
    const size_t return_word = (address - base) / sizeof(bin_code);
    if (return_word <= caller->start || return_word >= image->inst_size ||
        return_word >= procedure_end(mod, caller))
        return 0;

    /* Start at a known instruction boundary. A reverse match could mistake a
     * canonical operand word for the opcode preceding the return address. */
    for (size_t pc = caller->start; pc < return_word;) {
        if (!instruction_layout(image, pc)) return 0;
        const bin_code *code = image->binary + pc;
        const size_t next = pc + (size_t)code->instruction.no_ops + 1;
        if (next == return_word) {
            switch (code->instruction.opcode) {
            case OP_CALL_REG_FUNC_REG:
            case OP_CALL1_REG_FUNC_REG:
            case OP_CALL2_REG_FUNC_REG_REG:
            case OP_CALL3_REG_FUNC_REG_REG_REG:
            case OP_CALL4_REG_FUNC_REG_REG_REG_REG:
                return mod->execution_image[pc + 2].handler == callee;
            default:
                return 0;
            }
        }
        pc = next;
    }
    return 0;
}

static method_call_bucket *method_call_bucket_for(rxvm_jit_sites *sites,
                                                   const void *return_pc)
{
    const size_t slot = ((uintptr_t)return_pc / sizeof(bin_code)) %
                        (sizeof(sites->calls) / sizeof(sites->calls[0]));
    return &sites->calls[slot];
}

static method_call_entry *find_method_call(method_call_bucket *bucket,
        const void *return_pc, const proc_runtime *procedure, size_t start_pc)
{
    for (size_t way = 0; way < sizeof(bucket->ways) / sizeof(bucket->ways[0]); ++way) {
        method_call_entry *candidate = &bucket->ways[way];
        if (candidate->return_pc == return_pc && candidate->procedure == procedure &&
            candidate->start_pc == start_pc) {
            return candidate;
        }
    }
    return NULL;
}

const rxvm_jit_site *rxvm_jit_method_find_cached_call(rxvm_jit_sites *sites,
        const void *return_pc, const proc_runtime *procedure, size_t start_pc)
{
    if (!sites || !sites->cache_method_calls || !return_pc || !procedure)
        return NULL;
    method_call_entry *entry = find_method_call(method_call_bucket_for(sites, return_pc),
                                               return_pc, procedure, start_pc);
    return entry && entry->record ? &entry->record->site : NULL;
}

void rxvm_jit_method_record_handoff(const rxvm_jit_site *site, int entered)
{
    site_record *record = (site_record *)site;
    if (!record->method_profile) return;
    record->method_visits = add_count(record->method_visits, 1);
    record->method_call_cache_hits = add_count(record->method_call_cache_hits, 1);
    if (entered) record->method_call_handoffs = add_count(record->method_call_handoffs, 1);
}

const rxvm_jit_site *rxvm_jit_method_visit_at_call(rxvm_jit_sites *sites,
        const proc_runtime *caller, const void *return_pc, const module *callee_mod,
        const proc_runtime *procedure, size_t start_pc)
{
    if (!sites || !sites->cache_method_calls || !caller || !return_pc || !procedure)
        return rxvm_jit_method_visit(sites, callee_mod, procedure, start_pc);

    /* The return address and resolved procedure are generation-local.
     * The entry PC distinguishes the actual post-prologue dispatch. */
    method_call_bucket *bucket = method_call_bucket_for(sites, return_pc);
    method_call_entry *entry = find_method_call(bucket, return_pc, procedure, start_pc);
    if (entry && entry->record) {
        site_record *record = entry->record;
        if (record->method_profile) {
            record->method_visits = add_count(record->method_visits, 1);
            record->method_call_cache_hits = add_count(record->method_call_cache_hits, 1);
        }
        return &record->site;
    }

    if (!entry) {
        /* Remember the call shape before the callee is hot, and remember
         * unsupported shapes so they can fall back without another scan. */
        entry = &bucket->ways[bucket->replace];
        *entry = (method_call_entry) {
            .return_pc = return_pc,
            .procedure = procedure,
            .start_pc = start_pc,
            .cacheable = resolved_direct_call(caller, return_pc, procedure)
        };
        bucket->replace ^= 1;
    }
    const rxvm_jit_site *site = rxvm_jit_method_visit(sites, callee_mod, procedure, start_pc);
    if (site && entry->cacheable) entry->record = (site_record *)site;
    return site;
}

static void record_method_side_exit(site_record *record, const rxvm_jit_state *state,
                                    int side_completed)
{
    const rxvm_jit_method *method = record->site.region.method;
    const size_t completed = state->completed;
    record->method_side_exits = add_count(record->method_side_exits, 1);

    /* The VM validates the retired BRF and its exact interpreter continuation.
     * Reserve one additional slot for the completed side path's later resume. */
    if (!side_completed && (!completed || completed > method->count ||
                           method->ops[completed - 1].opcode != RXVM_JIT_M_BRFALSE ||
                           method->ops[completed - 1].c != state->exit_pc)) {
        free(record->method_side_exit_counts);
        record->method_side_exit_counts = NULL;
        return;
    }
    if (record->method_side_exits == 1)
        record->method_side_exit_counts = calloc(method->count + (method->side_count != 0),
                                                  sizeof(*record->method_side_exit_counts));
    if (record->method_side_exit_counts) {
        const size_t slot = side_completed ? method->count : completed - 1;
        uint64_t *count = &record->method_side_exit_counts[slot];
        *count = add_count(*count, 1);
    }
}

static int record_method_side_path(site_record *record, uint32_t outcome,
                                   const rxvm_jit_state *state, size_t *retired)
{
    const rxvm_jit_method *method = record->site.region.method;
    if (!method->side_count || state->completed < method->count) return 0;

    const size_t side_retired = state->completed - method->count;
    if (outcome == RXVM_JIT_EXIT_RESUME && side_retired == method->side_count &&
        state->exit_pc == method->side_resume_pc) {
        *retired = method->side_branch + 1 + side_retired;
        record->method_side_entries = add_count(record->method_side_entries, 1);
        record->method_side_completions = add_count(record->method_side_completions, 1);
        return 1;
    }
    if ((outcome == RXVM_JIT_EXIT_GUARD || outcome == RXVM_JIT_EXIT_INTERRUPT) &&
        side_retired < method->side_count &&
        side_retired < sizeof(method->side_ops) / sizeof(method->side_ops[0]) &&
        state->exit_pc == method->side_ops[side_retired].pc) {
        *retired = method->side_branch + 1 + side_retired;
        record->method_side_entries = add_count(record->method_side_entries, 1);
    }
    return 0;
}

static void record_retired_exit(site_record *record, uint32_t outcome,
                                 const rxvm_jit_state *state, size_t retired,
                                 int method)
{
    if (!state || (outcome != RXVM_JIT_EXIT_RESUME &&
                   outcome != RXVM_JIT_EXIT_INTERRUPT && outcome != RXVM_JIT_EXIT_GUARD)) {
        record->retired_unknown = add_count(record->retired_unknown, 1);
        return;
    }

    retired_exit_kind kind = RETIRED_NORMAL;
    if (outcome == RXVM_JIT_EXIT_INTERRUPT) kind = RETIRED_INTERRUPT;
    else if (outcome == RXVM_JIT_EXIT_GUARD) kind = RETIRED_GUARD;
    else if (method && state->exit_pc != record->site.region.exit_pc) kind = RETIRED_SIDE;

    for (retired_exit_bin *bin = record->retired_exits; bin; bin = bin->next) {
        if (bin->kind == kind && bin->pc == state->exit_pc && bin->retired == retired) {
            bin->count = add_count(bin->count, 1);
            return;
        }
    }
    retired_exit_bin *bin = malloc(sizeof(*bin));
    if (!bin) {
        record->retired_unknown = add_count(record->retired_unknown, 1);
        return;
    }
    *bin = (retired_exit_bin){
        .next = record->retired_exits, .kind = kind, .pc = state->exit_pc,
        .retired = retired, .count = 1
    };
    record->retired_exits = bin;
}

static void record_general_exit(site_record *record, const rxvm_jit_state *state)
{
    record->native_iterations = add_count(record->native_iterations, state->iterations);
    record->general_direct = add_count(record->general_direct, state->general_direct);
    record->general_helpers = add_count(record->general_helpers, state->general_helpers);
    record->general_strlen_direct = add_count(record->general_strlen_direct,
                                               state->general_strlen_direct);
    record->general_strlen_fallback = add_count(record->general_strlen_fallback,
                                                 state->general_strlen_fallback);
    record->general_calls = add_count(record->general_calls, state->general_calls);
    record->general_returns = add_count(record->general_returns, state->general_returns);
    record->general_nested_calls = add_count(record->general_nested_calls, state->general_nested_calls);
    record->general_warm_calls = add_count(record->general_warm_calls, state->general_warm_calls);
    record->general_nested_returns = add_count(record->general_nested_returns, state->general_nested_returns);
    if (state->general_exit_reason == RXVM_JIT_G_CALL_GUARD)
        record->general_call_guards = add_count(record->general_call_guards, 1);
    if (state->general_exit_reason == RXVM_JIT_G_RETURN_GUARD)
        record->general_return_guards = add_count(record->general_return_guards, 1);
    if (state->iterations > record->general_max_iterations)
        record->general_max_iterations = state->iterations;
    if (state->iterations > 1)
        record->general_multi_entries = add_count(record->general_multi_entries, 1);

    const rxvm_jit_general *general = record->site.region.general;
    const rxvm_jit_recursive *recursive = record->site.region.recursive;
    const int child = recursive ? state->recursive_depth != 0 || state->recursive_procedure != 0
                                : state->general_frame != 0;
    const proc_runtime *procedure = record->procedure;
    if (recursive) {
        procedure = recursive->procedures[state->recursive_procedure].frame.procedure;
        if (state->recursive_peak_depth > record->recursive_peak_depth)
            record->recursive_peak_depth = state->recursive_peak_depth;
        record->recursive_depth_bailouts = add_count(record->recursive_depth_bailouts,
                                                     state->recursive_depth_bailouts);
        /* A successful root RET resumes in its ordinary VM caller, outside
         * the group's canonical coordinates. It is counted as a normal exit. */
        if (state->general_exit_node == UINT32_MAX) return;
    } else if (child) {
        procedure = general->frames[state->general_frame].procedure;
    }
    const size_t module_id = procedure->binarySpace->module->module_number;
    general_exit_bin *bin = record->general_exits;
    while (bin && (bin->reason != state->general_exit_reason || bin->pc != state->exit_pc ||
                   bin->module_id != module_id || bin->procedure_pc != procedure->start ||
                   bin->child != child))
        bin = bin->next;
    if (bin) {
        bin->count = add_count(bin->count, 1);
    } else {
        bin = malloc(sizeof(*bin));
        if (bin) {
            *bin = (general_exit_bin){
                .next = record->general_exits, .reason = state->general_exit_reason,
                .pc = state->exit_pc, .module_id = module_id, .procedure_pc = procedure->start,
                .child = child, .count = 1,
            };
            record->general_exits = bin;
        }
    }
}

void rxvm_jit_site_record(const rxvm_jit_site *site, uint32_t outcome,
                          const rxvm_jit_state *state)
{
    /* site is the leading member of its private, mutable record. */
    site_record *record = (site_record *)site;
    if (record->recursive_owner) record = record->recursive_owner;
    const int method = site->region.kind == RXVM_JIT_METHOD_TRACE;
    const int caller = site->region.kind == RXVM_JIT_CALLER_LOOP;
    const int general = site->region.kind == RXVM_JIT_GENERAL_LOOP;
    if ((method && !record->method_profile) || (caller && !record->caller_profile) ||
        (general && !site->region.general->profile)) return;
    record->entries = add_count(record->entries, 1);
    size_t retired = state ? state->completed : 0;
    /* For a side path the VM's completion discriminator starts at main
     * count. The actual method work stopped at the branch into the side. */
    const int side_completed = method && state &&
        record_method_side_path(record, outcome, state, &retired);
    if (method || caller) record_retired_exit(record, outcome, state, retired, method);
    if (state && site->region.kind == RXVM_JIT_SIGNAL_LOOP)
        record->native_iterations = add_count(record->native_iterations, state->iterations);
    if (caller && state)
        record->caller_operations = add_count(record->caller_operations, state->completed);
    if (general && state) record_general_exit(record, state);
    switch (outcome) {
    case RXVM_JIT_EXIT_RESUME:
        if (method && state && state->exit_pc != site->region.exit_pc) {
            record_method_side_exit(record, state, side_completed);
            break;
        }
        record->normal_exits = add_count(record->normal_exits, 1);
        if (state && (caller || site->region.kind == RXVM_JIT_ATTRIBUTE_PREFIX)) {
            if (state->exit_pc == site->region.exit_pc && (caller || state->selected))
                record->attribute_links = add_count(record->attribute_links, 1);
            else if (state->exit_pc == site->region.taken_pc)
                record->around_exits = add_count(record->around_exits, 1);
        }
        break;
    case RXVM_JIT_EXIT_SIGNAL:
        record->signal_exits = add_count(record->signal_exits, 1);
        break;
    case RXVM_JIT_EXIT_INTERRUPT:
        record->interrupt_exits = add_count(record->interrupt_exits, 1);
        break;
    case RXVM_JIT_EXIT_GUARD:
        record->guard_exits = add_count(record->guard_exits, 1);
        break;
    }
}

void rxvm_jit_site_guard(const rxvm_jit_site *site)
{
    site_record *record = (site_record *)site;
    if (record->recursive_owner) record = record->recursive_owner;
    if (site->region.kind == RXVM_JIT_METHOD_TRACE && !record->method_profile) return;
    if (site->region.kind == RXVM_JIT_CALLER_LOOP && !record->caller_profile) return;
    if (site->region.kind == RXVM_JIT_FUSED_LOOP && !record->fused_profile) return;
    record->runtime_guards = add_count(record->runtime_guards, 1);
}

void rxvm_jit_fused_record(const rxvm_jit_site *site, uint32_t outcome,
        const rxvm_jit_state *state, int materialized) {
    site_record *record = (site_record *)site;
    if (!record->fused_profile) return;
    record->entries = add_count(record->entries, 1);
    record->fused_frame_reservations = add_count(record->fused_frame_reservations, 1);
    if (materialized)
        record->fused_frame_materializations = add_count(record->fused_frame_materializations,
                                                         (uint64_t)materialized);
    if (state) {
        record->native_iterations = add_count(record->native_iterations, state->iterations);
        record->fused_operations = add_count(record->fused_operations, state->fused_retired);
        record->fused_fast_mkref = add_count(record->fused_fast_mkref, state->fused_fast_mkref);
        record->fused_fast_ret = add_count(record->fused_fast_ret, state->fused_fast_ret);
        if (record->sweep) {
            record->fused_direct_mkref = add_count(record->fused_direct_mkref,
                                                  state->fused_direct_mkref);
            record->fused_direct_ret = add_count(record->fused_direct_ret,
                                                state->fused_direct_ret);
            record->fused_direct_mkref_fallback = add_count(record->fused_direct_mkref_fallback,
                                                           state->fused_direct_mkref_fallback);
            record->fused_direct_ret_fallback = add_count(record->fused_direct_ret_fallback,
                                                         state->fused_direct_ret_fallback);
            if (state->fused_in_callee == 2)
                record->fused_sweep_abs_exits = add_count(record->fused_sweep_abs_exits, 1);
            if (outcome == RXVM_JIT_EXIT_RESUME && !state->fused_in_callee &&
                state->exit_pc == site->region.taken_pc)
                record->fused_sweep_completed = add_count(record->fused_sweep_completed, 1);
            for (size_t i = 0; i < RXVM_JIT_SWEEP_ARMS; ++i)
                record->fused_collision_arms[i] = add_count(record->fused_collision_arms[i],
                                                            state->fused_sweep_collisions[i]);
            record->fused_collided_balls = add_count(record->fused_collided_balls,
                                                     state->fused_sweep_collided_balls);
            record->fused_corner_balls = add_count(record->fused_corner_balls,
                                                   state->fused_sweep_corner_balls);
        }
    }
    switch (outcome) {
    case RXVM_JIT_EXIT_RESUME:
        if (state && state->fused_in_callee)
            record->fused_side_exits = add_count(record->fused_side_exits, 1);
        else record->normal_exits = add_count(record->normal_exits, 1);
        break;
    case RXVM_JIT_EXIT_SIGNAL:
        record->signal_exits = add_count(record->signal_exits, 1);
        break;
    case RXVM_JIT_EXIT_INTERRUPT:
        record->interrupt_exits = add_count(record->interrupt_exits, 1);
        break;
    case RXVM_JIT_EXIT_GUARD:
        record->guard_exits = add_count(record->guard_exits, 1);
        break;
    }
}

void rxvm_jit_fused_guard(const rxvm_jit_site *site, rxvm_jit_fused_guard_reason reason) {
    site_record *record = (site_record *)site;
    if (!record->fused_profile) return;
    rxvm_jit_site_guard(site);
    record->fused_runtime_guards[reason] = add_count(record->fused_runtime_guards[reason], 1);
}

static void csv_text(FILE *out, const char *text)
{
    fputc('"', out);
    if (text) {
        for (; *text; ++text) {
            if (*text == '"') fputc('"', out);
            fputc((unsigned char)*text, out);
        }
    }
    fputc('"', out);
}

static void write_method_side_exit_counts(FILE *out, const site_record *record)
{
    if (!record->method_side_exits) return;
    if (!record->method_side_exit_counts) {
        fputs("unavailable", out);
        return;
    }

    const rxvm_jit_method *method = record->site.region.method;
    const char *separator = "";
    for (size_t i = 0; i < method->count; ++i) {
        const uint64_t count = record->method_side_exit_counts[i];
        if (count) {
            fprintf(out, "%s%zu=%" PRIu64, separator, method->ops[i].c, count);
            separator = "|";
        }
        if (method->side_count && i == method->side_branch) {
            const uint64_t side_count = record->method_side_exit_counts[method->count];
            if (side_count) {
                fprintf(out, "%s%zu=%" PRIu64, separator, method->side_resume_pc, side_count);
                separator = "|";
            }
        }
    }
}

static void write_retired_exits(FILE *out, const site_record *record)
{
    static const char *const names[] = {
        [RETIRED_NORMAL] = "normal", [RETIRED_SIDE] = "side",
        [RETIRED_INTERRUPT] = "interrupt", [RETIRED_GUARD] = "guard"
    };
    const char *separator = "";
    for (const retired_exit_bin *bin = record->retired_exits; bin; bin = bin->next) {
        fprintf(out, "%s%s@%zu:%zu=%" PRIu64, separator, names[bin->kind],
                bin->pc, bin->retired, bin->count);
        separator = "|";
    }
}

static void write_general_profile(FILE *out, const site_record *record)
{
    const rxvm_jit_general *general = record->site.region.general;
    fprintf(out, ",%zu,%zu,%zu,%" PRIu64 ",%" PRIu64 ",%" PRIu64 ",%" PRIu64 ",",
            general ? general->direct_nodes : 0, general ? general->helper_nodes : 0,
            general ? general->exit_edges : 0, record->general_direct, record->general_helpers,
            record->general_max_iterations, record->general_multi_entries);
    static const char *const reasons[] = {
        [RXVM_JIT_G_EDGE] = "edge",
        [RXVM_JIT_G_UNSUPPORTED] = "unsupported",
        [RXVM_JIT_G_POLL] = "poll",
        [RXVM_JIT_G_LAYOUT] = "layout",
        [RXVM_JIT_G_OVERFLOW] = "overflow",
        [RXVM_JIT_G_HELPER_GUARD] = "helper-guard",
        [RXVM_JIT_G_HELPER_SIGNAL] = "helper-signal",
        [RXVM_JIT_G_CALL_GUARD] = "call-guard",
        [RXVM_JIT_G_RETURN_GUARD] = "return-guard",
    };
    const char *separator = "";
    for (const general_exit_bin *bin = record->general_exits; bin; bin = bin->next) {
        fprintf(out, "%s%s@", separator, reasons[bin->reason]);
        if (bin->child) fprintf(out, "%zu:%zu:", bin->module_id, bin->procedure_pc);
        fprintf(out, "%zu=%" PRIu64, bin->pc, bin->count);
        separator = "|";
    }
    fprintf(out, ",%" PRIu64 ",%" PRIu64 ",%" PRIu64, record->general_installations,
            record->general_strlen_direct, record->general_strlen_fallback);
}

static void write_general_call_profile(FILE *out, const site_record *record)
{
    fprintf(out, ",%" PRIu64 ",%" PRIu64 ",%" PRIu64 ",%" PRIu64 ",%" PRIu64 ",%" PRIu64
            ",%" PRIu64 ",", record->general_calls, record->general_returns,
            record->general_nested_calls, record->general_nested_returns,
            record->general_call_guards, record->general_return_guards, record->general_call_refusals);
    const char *separator = "";
    for (const general_call_refusal *refusal = record->general_refusals; refusal; refusal = refusal->next) {
        fprintf(out, "%s%s@%zu:%zu:%zu", separator, refusal->reason, refusal->module_id,
                refusal->procedure_pc, refusal->call_pc);
        if (refusal->target_module_id != SIZE_MAX)
            fprintf(out, ">%zu:%zu", refusal->target_module_id, refusal->target_pc);
        separator = "|";
    }
    fprintf(out, ",%" PRIu64 ",", record->jit_compile_ns);
    if (record->site.region.kind == RXVM_JIT_GENERAL_LOOP && record->general_budget_retry_pc != SIZE_MAX)
        fprintf(out, "%zu", record->general_budget_retry_pc);
    const rxvm_jit_general *general = record->site.region.general;
    size_t clean = 0, partial = 0, full = 0;
    for (size_t i = 1; general && i < general->frame_count; ++i) {
        const rxvm_jit_general_frame_reset *reset = &general->frames[i].reset;
        if (reset->full) ++full;
        else if (reset->rebound_count || reset->permuted_count) ++partial;
        else ++clean;
    }
    fprintf(out, ",%zu,%zu,%zu,%" PRIu64, clean, partial, full, record->general_warm_calls);
    fputc(',', out);
    separator = "";
    for (size_t i = 1; general && general->frame_counts && i < general->frame_count; ++i) {
        const rxvm_jit_general_frame *frame = &general->frames[i];
        const rxvm_jit_general_frame_counts *counts = &general->frame_counts[i];
        const size_t caller_module = general->frame_counts[frame->parent].module_id;
        const size_t call_pc = general->nodes[frame->call_node].pc;
        fprintf(out, "%s%zu@%zu:%zu>%zu:%zu=%" PRIu64 ":%" PRIu64, separator, i,
                caller_module, call_pc, counts->module_id, frame->entry_pc,
                counts->calls, counts->returns);
        separator = "|";
    }
}

static void write_recursive_profile(FILE *out, const rxvm_jit_sites *sites,
                                    const site_record *record)
{
    if (!record->recursive_reentries) {
        fputs(",,,,,,,,,,,,,", out);
        return;
    }
    fprintf(out, ",%" PRIu64 ",%zu,%zu:%zu,%" PRIu32 ",%" PRIu64 ",%" PRIu64 ",%" PRIu64 ",",
            record->recursive_reentries, record->recursive_members, record->recursive_call_module,
            record->recursive_call_pc, record->recursive_peak_depth,
            record->recursive_depth_bailouts,
            sites->recursive_candidate_misses, sites->recursive_stack_misses);
    const rxvm_jit_recursive *group = record->site.region.recursive;
    const char *separator = "";
    for (size_t i = 0; group && i < group->count; ++i) {
        const proc_runtime *owner = group->procedures[i].frame.procedure;
        fprintf(out, "%s%zu:%zu", separator, owner->binarySpace->module->module_number, owner->start);
        separator = "|";
    }
    fputc(',', out);
    separator = "";
    for (size_t i = 0; group && i < group->count; ++i) {
        const rxvm_jit_recursive_procedure *member = &group->procedures[i];
        const proc_runtime *owner = member->frame.procedure;
        for (size_t n = 0; member->node_counts && n < member->general.count; ++n) {
            const rxvm_jit_general_node *node = &member->general.nodes[n];
            if (node->op != RXVM_JIT_G_CALL || node->recursive_callee >= group->count) continue;
            const proc_runtime *callee = group->procedures[node->recursive_callee].frame.procedure;
            fprintf(out, "%s%zu:%zu:%zu>%zu:%zu=%" PRIu64 ":%" PRIu64, separator,
                    owner->binarySpace->module->module_number, owner->start, node->pc,
                    callee->binarySpace->module->module_number, callee->start,
                    member->node_counts[n].calls, member->node_counts[n].returns);
            separator = "|";
        }
    }
    fputc(',', out);
    if (group && group->direct_pair) {
        const rxvm_jit_direct_pair *pair = group->direct_pair;
        const rxvm_jit_recursive_procedure *member = &group->procedures[pair->caller];
        const proc_runtime *owner = member->frame.procedure;
        for (size_t i = 0; i < RXVM_JIT_DIRECT_PAIR_SITES; ++i) {
            const rxvm_jit_direct_pair_counts *counts = &member->node_counts[pair->calls[i]].direct_pair;
            fprintf(out, "%s%zu:%zu:%zu=%" PRIu64 ":%" PRIu64 ":%" PRIu64 ":%" PRIu64,
                    i ? "|" : "", owner->binarySpace->module->module_number, owner->start,
                    member->general.nodes[pair->calls[i]].pc,
                    counts->admitted, counts->returns, counts->fallbacks, counts->exits);
        }
    }
    fputc(',', out);
    if (group && group->owner_inline) {
        const rxvm_jit_owner_inline *plan = group->owner_inline;
        for (size_t d = 0; d < RXVM_JIT_OWNER_EDGES; ++d) {
            const rxvm_jit_recursive_procedure *caller = &group->procedures[plan->members[d]];
            const proc_runtime *proc = caller->frame.procedure;
            const rxvm_jit_inline_counts *counts = &plan->counts[d];
            fprintf(out, "%s%zu:%zu:%zu=%" PRIu64 ":%" PRIu64 ":%" PRIu64 ":%" PRIu64,
                    d ? "|" : "", proc->binarySpace->module->module_number, proc->start,
                    caller->general.nodes[plan->calls[d]].pc,
                    counts->entered, counts->returned, counts->materialized, counts->complete_chain);
        }
    }
    fputc(',', out);
    separator = "";
    for (size_t i = 0; group && i < group->count; ++i) {
        const rxvm_jit_recursive_procedure *member = &group->procedures[i];
        const proc_runtime *owner = member->frame.procedure;
        const rxvm_jit_recursive_body_counts *counts = &member->body_counts;
        fprintf(out, "%s%zu:%zu=%" PRIu64 ":%" PRIu64 ":%" PRIu64 ":%" PRIu64,
                separator, owner->binarySpace->module->module_number, owner->start,
                counts->entries, counts->direct, counts->helpers, counts->returns);
        separator = "|";
    }
    fputc(',', out);
    separator = "";
    for (size_t i = 0; group && i < group->count; ++i) {
        const rxvm_jit_recursive_procedure *member = &group->procedures[i];
        const proc_runtime *owner = member->frame.procedure;
        for (size_t n = 0; member->node_counts && n < member->general.count; ++n) {
            const uint64_t rejoined = member->node_counts[n].rejoined_returns;
            if (!rejoined) continue;
            const rxvm_jit_general_node *node = &member->general.nodes[n];
            const proc_runtime *callee = group->procedures[node->recursive_callee].frame.procedure;
            fprintf(out, "%s%zu:%zu:%zu>%zu:%zu@%zu=%" PRIu64, separator,
                    owner->binarySpace->module->module_number, owner->start, node->pc,
                    callee->binarySpace->module->module_number, callee->start,
                    node->edges[0].pc, rejoined);
            separator = "|";
        }
    }
}

static void write_recursive_stretch(FILE *out, const site_record *record)
{
    const rxvm_jit_recursive *group = record->site.region.recursive;
    for (size_t p = 0; group && p < group->count; ++p) {
        const rxvm_jit_recursive_procedure *member = &group->procedures[p];
        const rxvm_jit_recursive_stretch *stretch = member->stretch;
        if (!stretch) continue;
        const proc_runtime *owner = member->frame.procedure;
        fprintf(out, ",%zu:%zu:", owner->binarySpace->module->module_number, owner->start);
        for (size_t i = 0; i < stretch->count; ++i)
            fprintf(out, "%s%zu=%" PRIu64, i ? "|" : "", stretch->pcs[i], stretch->reached[i]);
        fprintf(out, ",%" PRIu64 ",%" PRIu64 ",%" PRIu64, stretch->total_work,
                stretch->min_work, stretch->max_work);
        return;
    }
    fputs(",,,,", out);
}

static void write_profile(const rxvm_jit_sites *sites)
{
    if (!sites->profile_path) return;
    FILE *out = fopen(sites->profile_path, "w");
    if (!out) {
        fprintf(stderr, "RXVM JIT profile %s: %s\n", sites->profile_path, strerror(errno));
        return;
    }

    fputs("module_id,module,procedure,procedure_pc,header_pc,latch_pc,signal_pc,exit_pc,"
          "iv_reg,limit,signal_name,taken_backedges,hot_threshold,decision,reason,compiled,"
          "entries,native_iterations,exits,normal_exits,signals,interrupts,guards,"
          "runtime_guards,blocked_target_pc,region_kind,attribute_links,around_exits,"
          "attribute_pc,taken_pc,method_visits,method_side_exits,method_call_cache_hits,"
          "method_call_handoffs,"
          "method_side_exits_by_pc,method_side_entries,method_side_completions,"
          "caller_visits,caller_operations,native_retired_by_exit,native_retired_unknown,"
          "fused_installations,fused_frame_reservations,fused_frame_materializations,"
          "fused_side_exits,fused_operations,fused_max_unpolled,fused_runtime_guards_by_reason,"
          "fused_fast_mkref,fused_fast_ret,"
          "general_direct_nodes,general_helper_nodes,general_exit_edges,"
          "general_direct_operations,general_helper_operations,general_max_iterations,"
          "general_multi_iteration_entries,general_exits_by_pc,general_installations,"
          "general_strlen_direct,general_strlen_fallback,"
          "fused_sweep_completed,fused_sweep_abs_exits,fused_collision_x_high,"
          "fused_collision_x_low,fused_collision_y_high,fused_collision_y_low,"
          "fused_collided_balls,fused_corner_balls,"
          "fused_direct_mkref,fused_direct_ret,"
          "fused_direct_mkref_fallback,fused_direct_ret_fallback,"
          "general_calls,general_returns,general_nested_calls,general_nested_returns,"
          "general_call_guards,general_return_guards,general_call_refusals,"
          "general_call_refusals_by_pc,jit_compile_ns,general_budget_retry_pc,"
          "general_reactivation_clean_frames,general_reactivation_partial_frames,"
          "general_reactivation_full_frames,general_warm_call1_hits,general_frame_counts,"
          "native_source,recursive_reentries,recursive_members,recursive_trigger,"
          "recursive_peak_depth,recursive_depth_bailouts,"
          "recursive_candidate_misses,recursive_stack_misses,"
          "recursive_procedures,recursive_callsite_counts,recursive_direct_pair_counts,recursive_owner_inline_counts,"
          "recursive_body_counts,recursive_rejoined_returns,recursive_stretch_checkpoints,"
          "recursive_stretch_ops,recursive_stretch_min_ops,recursive_stretch_max_ops\n", out);
    for (const module_sites *image = sites->modules; image; image = image->next) {
        for (const site_record *record = image->sites; record; record = record->next) {
            const rxvm_jit_region *region = &record->site.region;
            const int prefix = record->region_valid && region->kind == RXVM_JIT_ATTRIBUTE_PREFIX;
            const int method = region->kind == RXVM_JIT_METHOD_TRACE;
            const int caller = region->kind == RXVM_JIT_CALLER_LOOP;
            const int fused = region->kind == RXVM_JIT_FUSED_LOOP;
            const int general = region->kind == RXVM_JIT_GENERAL_LOOP;
            const int general_call = general && region->latch_pc == SIZE_MAX;
            const int compiled = record->site.program.entry != NULL;
            const char *decision = compiled ? "compiled" :
                (record->refusal ? "refused" : "cold");
            const char *reason = compiled ? "eligible" :
                (record->refusal ? record->refusal : "below-threshold");
            fprintf(out, "%zu,", image->ordinal);
            csv_text(out, image->name);
            fputc(',', out);
            csv_text(out, record->procedure_name);
            fprintf(out, ",%zu,%zu,", record->procedure_pc, region->header_pc);
            if (!method && !general_call && (!caller || record->region_valid))
                fprintf(out, "%zu", region->latch_pc);
            fputc(',', out);
            if (prefix || ((caller || fused) && record->region_valid))
                fprintf(out, ",%zu,%zu,,", region->exit_pc, region->iv_reg);
            else if (general_call || (method && record->region_valid))
                fprintf(out, ",%zu,,,", region->exit_pc);
            else if (record->region_valid && !general)
                fprintf(out, "%zu,%zu,%zu,%" PRId64 ",",
                        region->signal_pc, region->exit_pc, region->iv_reg, region->limit);
            else
                fputs(",,,,", out);
            csv_text(out, record->signal_name);
            fprintf(out, ",%" PRIu64 ",%" PRIu64 ",%s,%s,%d,"
                    "%" PRIu64 ",%" PRIu64 ",%" PRIu64 ",%" PRIu64 ","
                    "%" PRIu64 ",%" PRIu64 ",%" PRIu64 ",%" PRIu64 ",",
                    record->taken_backedges, sites->threshold, decision, reason, compiled,
                    record->entries, record->native_iterations, record->entries,
                    record->normal_exits, record->signal_exits,
                    record->interrupt_exits, record->guard_exits, record->runtime_guards);
            if (record->blocked_target_pc != SIZE_MAX)
                fprintf(out, "%zu", record->blocked_target_pc);
            const char *kind = record->recursive_reentries ? "general-recursive" :
                general_call ? "general-call" : general ? "general-loop" :
                record->sweep ? "fused-sweep" :
                fused ? "fused-loop" :
                (caller ? "caller-loop" : (method ? "method-trace" :
                (prefix ? "attribute-prefix" : (record->region_valid ? "signal-loop" : ""))));
            fprintf(out, ",%s,%" PRIu64 ",%" PRIu64 ",",
                    kind, record->attribute_links, record->around_exits);
            if (prefix || ((caller || fused) && record->region_valid))
                fprintf(out, "%zu,%zu", region->attribute_pc, region->taken_pc);
            else
                fputc(',', out);
            fprintf(out, ",%" PRIu64 ",%" PRIu64 ",%" PRIu64 ",%" PRIu64 ",",
                    record->method_visits, record->method_side_exits,
                    record->method_call_cache_hits, record->method_call_handoffs);
            write_method_side_exit_counts(out, record);
            fprintf(out, ",%" PRIu64 ",%" PRIu64 ",%" PRIu64 ",%" PRIu64 ",",
                    record->method_side_entries, record->method_side_completions,
                    record->caller_visits, record->caller_operations);
            write_retired_exits(out, record);
            fprintf(out, ",%" PRIu64 ",%" PRIu64 ",%" PRIu64 ",%" PRIu64 ",%" PRIu64
                    ",%" PRIu64 ",%zu,", record->retired_unknown, record->fused_installations,
                    record->fused_frame_reservations, record->fused_frame_materializations,
                    record->fused_side_exits, record->fused_operations,
                    fused && region->fused ? (size_t)region->fused->max_unpolled : 0u);
            static const char *const guard_names[RXVM_JIT_FUSED_GUARD_REASON_COUNT] = {
                [RXVM_JIT_FUSED_ARGUMENT_LIFETIME] = "argument-lifetime",
                [RXVM_JIT_FUSED_CALLEE_CHANGED] = "callee-changed",
                [RXVM_JIT_FUSED_DECIMAL_PROVIDER] = "decimal-provider",
                [RXVM_JIT_FUSED_FRAME_LAYOUT] = "frame-layout",
                [RXVM_JIT_FUSED_NO_RECYCLED_FRAME] = "no-recycled-frame",
                [RXVM_JIT_FUSED_MODULE_INITIALIZATION] = "module-initialization",
            };
            const char *separator = "";
            for (size_t i = 0; fused && i < RXVM_JIT_FUSED_GUARD_REASON_COUNT; ++i) {
                if (!record->fused_runtime_guards[i]) continue;
                fprintf(out, "%s%s=%" PRIu64, separator, guard_names[i], record->fused_runtime_guards[i]);
                separator = "|";
            }
            fprintf(out, ",%" PRIu64 ",%" PRIu64, record->fused_fast_mkref, record->fused_fast_ret);
            write_general_profile(out, record);
            fprintf(out, ",%" PRIu64 ",%" PRIu64, record->fused_sweep_completed,
                    record->fused_sweep_abs_exits);
            for (size_t i = 0; i < RXVM_JIT_SWEEP_ARMS; ++i)
                fprintf(out, ",%" PRIu64, record->fused_collision_arms[i]);
            fprintf(out, ",%" PRIu64 ",%" PRIu64, record->fused_collided_balls,
                    record->fused_corner_balls);
            fprintf(out, ",%" PRIu64 ",%" PRIu64 ",%" PRIu64 ",%" PRIu64,
                    record->fused_direct_mkref, record->fused_direct_ret,
                    record->fused_direct_mkref_fallback, record->fused_direct_ret_fallback);
            write_general_call_profile(out, record);
            fprintf(out, ",%s", compiled ? (record->site.program.prebuilt ? "prebuilt" : "orc") : "");
            write_recursive_profile(out, sites, record);
            write_recursive_stretch(out, record);
            fputc('\n', out);
        }
    }
    if (fclose(out) != 0)
        fprintf(stderr, "RXVM JIT profile %s: %s\n", sites->profile_path, strerror(errno));
}

void rxvm_jit_sites_destroy(rxvm_jit_sites *sites)
{
    if (!sites) return;
    for (size_t i = 0; i < sites->patch_count; ++i)
        rxvm_jit_loop_restore(&sites->patch_slots[i]->site);
    free(sites->patch_slots);
    free(sites->recursive_candidates);
    destroy_call_entries(sites->call_entries);
    write_profile(sites);
    module_sites *image = sites->modules;
    while (image) {
        module_sites *next_image = image->next;
        site_record *record = image->sites;
        while (record) {
            site_record *next_record = record->next;
            rxvm_jit_dispose(&record->site.program);
            free((rxvm_jit_method *)record->site.region.method);
            free((rxvm_jit_caller *)record->site.region.caller);
            if (record->site.region.fused)
                free((rxvm_jit_fused_sweep *)record->site.region.fused->sweep);
            free((rxvm_jit_fused *)record->site.region.fused);
            const rxvm_jit_general *general = record->site.region.general;
            if (record->site.region.recursive) {
                site_record *entry = record->recursive_entries;
                while (entry) {
                    site_record *next = entry->next;
                    free(entry);
                    entry = next;
                }
                free_recursive(record->site.region.recursive);
            } else if (general) {
                free((rxvm_jit_general_node *)general->nodes);
                free((rxvm_jit_general_frame *)general->frames);
                free(general->frame_counts);
                free((rxvm_jit_general *)general);
            }
            general_call_refusal *refusal = record->general_refusals;
            while (refusal) {
                general_call_refusal *next_refusal = refusal->next;
                free(refusal);
                refusal = next_refusal;
            }
            general_exit_bin *general_bin = record->general_exits;
            while (general_bin) {
                general_exit_bin *next_bin = general_bin->next;
                free(general_bin);
                general_bin = next_bin;
            }
            free(record->method_side_exit_counts);
            retired_exit_bin *bin = record->retired_exits;
            while (bin) {
                retired_exit_bin *next_bin = bin->next;
                free(bin);
                bin = next_bin;
            }
            free(record->procedure_name);
            free(record->signal_name);
            free(record);
            record = next_record;
        }
        free(image->name);
        free(image->words);
        free(image);
        image = next_image;
    }
    free(sites->profile_path);
    free(sites);
}

#include "rxvm_jit_fused_decode.inc"

/* Included by the profiling backend. Build one selected natural loop per callable.
 * A normal edge u -> header is a backedge exactly when header dominates u.
 * Remove header and traverse from entry to test this without building full
 * dominator sets. Flood predecessors of the admitted latches up to header. */
#include "rxvmprofile_loop.h"
#include <errno.h>

enum { LOOP_BODY = 1, LOOP_HEADER = 2, LOOP_LATCH = 4 };
typedef struct loop_node {
    size_t succ[2], first_pred;
    unsigned char count, instruction, reachable, bypass;
} loop_node;
typedef struct loop_pred { size_t src, next; } loop_pred;

static void loop_reach(loop_node *g, size_t *stack, size_t header, int bypass) {
    size_t length = 0;
    if (bypass && header == 0) return;
    if (bypass) g[0].bypass = 1; else g[0].reachable = 1;
    stack[length++] = 0;
    while (length) {
        loop_node *node = &g[stack[--length]];
        for (unsigned j = 0; j < node->count; ++j) {
            size_t to = node->succ[j];
            unsigned char *seen = bypass ? &g[to].bypass : &g[to].reachable;
            if (!*seen && !(bypass && to == header)) {
                *seen = 1;
                stack[length++] = to;
            }
        }
    }
}

static int loop_number(const char *value, size_t *number) {
    char *end;
    unsigned long long result;
    if (!value || *value < '0' || *value > '9') return 0;
    errno = 0;
    result = strtoull(value, &end, 0);
    if (errno || *end || result > SIZE_MAX) return 0;
    *number = (size_t)result;
    return 1;
}

void rxvm_loop_prepare(rxvm_loop_owner *owner, const proc_runtime *proc, const char *name,
                       rxvm_profile_state *profile, int *clock_open) {
    const char *selection = getenv("CREXX_PROFILE_LOOP");
    const char *sample = getenv("CREXX_PROFILE_LOOP_TIME");
    if (!selection || !*selection) return;
    owner->name = name;
    owner->profile = profile;
    owner->clock_open = clock_open;
    owner->status = "no_bytecode";
    if (!proc || !proc->binarySpace || proc->end <= proc->start ||
            proc->end > proc->binarySpace->inst_size) return;
    const bin_code *code = proc->binarySpace->binary + proc->start;
    size_t extent = proc->end - proc->start;
    size_t header = SIZE_MAX, stride = 0;
    int automatic = strcmp(selection, "first") == 0;
    owner->base = proc->start;
    owner->extent = extent;
    owner->status = "invalid_selection";
    if (!automatic && (!loop_number(selection, &header) || header >= extent)) return;
    if (sample && (!loop_number(sample, &stride) || stride > UINT32_MAX ||
                   (stride && (stride & (stride - 1))))) return;
    owner->stride = (unsigned int)stride;
    owner->random = 827857u;
    owner->status = "allocation_failed";
    if (extent > SIZE_MAX / (2 * sizeof(loop_pred)) ||
            extent > SIZE_MAX / sizeof(loop_node)) return;
    loop_node *graph = calloc(extent, sizeof(*graph));
    loop_pred *pred = calloc(extent * 2, sizeof(*pred));
    size_t *stack = calloc(extent, sizeof(*stack));
    unsigned char *map = calloc(extent, 1);
    size_t edges = 0;
    if (!graph || !pred || !stack || !map) goto done;
    owner->status = "unresolved_cfg";
    for (size_t pc = 0; pc < extent;) {
        int op = code[pc].instruction.opcode;
        size_t n = code[pc].instruction.no_ops;
        if (op < 0 || op >= OP_MAX_INSTRUCTIONS || n >= extent - pc) goto done;
        OpFormat format = rxbin_opcode_format(op);
        if (rxop_format_operand_count(format) != n) goto done;
        int normal = rxop_normal_successors(op);
        if (normal == -2) goto done;
        size_t next = pc + 1 + n;
        loop_node *node = &graph[pc];
        node->instruction = 1;
        if ((normal == -1 || rxop_normal_fallthrough(op)) && next < extent)
            node->succ[node->count++] = next;
        if (normal > 0) {
            RxOpEffects effects = rxop_effects(op);
            for (size_t i = 0; i < n; ++i) {
                if (!rxop_effect_branch_target_operand(&effects, i)) continue;
                size_t to = code[pc + i + 1].index;
                if (rxop_format_operand_type(format, i) != OP_ID ||
                        to < proc->start || to >= proc->end || node->count == 2) goto done;
                node->succ[node->count++] = to - proc->start;
            }
        }
        pc = next;
    }
    for (size_t pc = 0; pc < extent; ++pc) {
        for (unsigned j = 0; j < graph[pc].count; ++j) {
            size_t to = graph[pc].succ[j];
            if (!graph[to].instruction) goto done;
            pred[edges].src = pc;
            pred[edges].next = graph[to].first_pred;
            graph[to].first_pred = ++edges; /* 1-based linked list */
        }
    }
    loop_reach(graph, stack, 0, 0);
    if (automatic) {
        for (size_t pc = 0; pc < extent; ++pc) {
            if (!graph[pc].reachable) continue;
            for (unsigned j = 0; j < graph[pc].count; ++j) {
                size_t to = graph[pc].succ[j];
                if (to <= pc && to < header) header = to;
            }
        }
    }
    owner->status = "no_natural_loop";
    if (header >= extent || !graph[header].reachable) goto done;
    loop_reach(graph, stack, header, 1);
    size_t length = 0;
    map[header] = LOOP_HEADER | LOOP_BODY;
    int latches = 0;
    for (size_t p = graph[header].first_pred; p; p = pred[p-1].next) {
        size_t src = pred[p-1].src;
        if (!graph[src].reachable || graph[src].bypass || (map[src] & LOOP_LATCH)) continue;
        if (src != header) stack[length++] = src;
        map[src] |= LOOP_LATCH | LOOP_BODY;
        latches = 1;
    }
    if (!latches) goto done;
    while (length) {
        size_t pc = stack[--length];
        for (size_t p = graph[pc].first_pred; p; p = pred[p-1].next) {
            size_t src = pred[p-1].src;
            if (!graph[src].reachable || map[src]) continue;
            map[src] = LOOP_BODY;
            stack[length++] = src;
        }
    }
    owner->map = map;
    map = NULL;
    owner->header = header + proc->start;
    owner->status = "complete";
    if (stride) {
        for (unsigned i = 0; i < 1000; ++i) {
            uint64_t before = rxvm_profile_now_ns();
            rxvm_profile_add_total(profile, &owner->clock_pair_ns,
                                   rxvm_profile_elapsed(before, rxvm_profile_now_ns()));
            rxvm_profile_increment(profile, &owner->clock_pairs);
        }
    }
done:
    free(map); free(stack); free(pred); free(graph);
}

static void loop_finish_span(rxvm_loop_owner *o, rxvm_loop_frame *f, int cycle) {
    if (cycle) {
        rxvm_profile_increment(o->profile, &o->backedges);
        rxvm_profile_add_total(o->profile, &o->cycle_instructions, f->cycle_work);
    }
    if (f->sampling) {
        uint64_t elapsed = rxvm_profile_elapsed(f->since, rxvm_profile_now_ns());
        *o->clock_open = 0;
        if (cycle) { rxvm_profile_increment(o->profile, &o->sample_cycles); rxvm_profile_add_total(o->profile, &o->cycle_ns, elapsed); }
        else { rxvm_profile_increment(o->profile, &o->sample_exits); rxvm_profile_add_total(o->profile, &o->exit_ns, elapsed); }
    }
    f->sampling = 0;
    f->cycle_work = 0;
}

void rxvm_loop_visit(rxvm_loop_owner *o, rxvm_loop_frame *f, size_t index) {
    size_t offset = index - o->base;
    unsigned char membership = offset < o->extent ? o->map[offset] : 0;
    if (!membership) {
        if (f->inside) {
            loop_finish_span(o, f, 0);
            rxvm_profile_increment(o->profile, &o->exits);
            memset(f, 0, sizeof(*f));
        }
        return;
    }
    if (membership & LOOP_HEADER) {
        if (f->inside && f->from_header && f->latch) loop_finish_span(o, f, 1);
        else {
            if (f->inside) loop_finish_span(o, f, 0);
            else rxvm_profile_increment(o->profile, &o->entries);
        }
        f->from_header = 1;
        if (o->stride) {
            o->random ^= o->random << 13;
            o->random ^= o->random >> 17;
            o->random ^= o->random << 5;
            if ((o->random & (o->stride - 1)) == 0) {
                if (*o->clock_open) rxvm_profile_increment(o->profile, &o->suppressed);
                else {
                    f->sampling = 1;
                    *o->clock_open = 1;
                    f->since = rxvm_profile_now_ns();
                }
            }
        }
    } else if (!f->inside) {
        rxvm_profile_increment(o->profile, &o->side_entries); /* An exceptional entry can bypass the header. */
    }
    f->inside = 1;
    f->latch = membership & LOOP_LATCH;
    rxvm_profile_increment(o->profile, &f->cycle_work);
    rxvm_profile_increment(o->profile, &o->instructions);
}

void rxvm_loop_close(rxvm_loop_owner *o, rxvm_loop_frame *f, int completed) {
    if (f->inside) {
        loop_finish_span(o, f, 0);
        if (completed) rxvm_profile_increment(o->profile, &o->returns); else rxvm_profile_increment(o->profile, &o->unwinds);
    }
    memset(f, 0, sizeof(*f));
}

void rxvm_loop_report(const rxvm_loop_owner *o, FILE *out) {
    if (!o->status) return;
    const struct { const char *name; uint64_t value; } metrics[] = {
        {"entries", o->entries}, {"side_entries", o->side_entries},
        {"completed_backedges", o->backedges}, {"exits", o->exits},
        {"return_exits", o->returns}, {"unwind_exits", o->unwinds},
        {"exclusive_instructions", o->instructions},
        {"completed_cycle_instructions", o->cycle_instructions},
        {"nested_samples_suppressed", o->suppressed},
        {"timed_cycles", o->sample_cycles}, {"sample_cycle_total_ns", o->cycle_ns},
        {"timed_exit_segments", o->sample_exits}, {"sample_exit_total_ns", o->exit_ns},
        {"calibration_pairs", o->clock_pairs}, {"calibration_total_ns", o->clock_pair_ns}
    };
    size_t rows = o->map ? sizeof(metrics)/sizeof(*metrics) : 1;
    for (size_t i = 0; i < rows; ++i) {
        fputs("loop,", out); rxvm_profile_csv_string(out, o->name);
        fprintf(out, ",%s,%zu,%" PRIu64 ",0,0,0,0,0,,,,,,,,,,,,,,%s\n",
                o->map ? metrics[i].name : "status", o->header, metrics[i].value,
                o->profile->overflowed ? "overflowed" : o->status);
    }
}

void rxvm_loop_free(rxvm_loop_owner *o) {
    free(o->map);
    memset(o, 0, sizeof(*o));
}

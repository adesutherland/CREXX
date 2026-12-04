/* Count-only selected bytecode owners. Included by rxvmprofile.c. */
#define RXVM_PANEL_HISTOGRAM 65u
#define RXVM_PANEL_TAIL 8u
#define RXVM_PANEL_STAGE_WINDOW 8u
#define RXVM_PANEL_STAGE_ARGS 32u
#define RXVM_PANEL_STAGE_COPIES 8u

typedef struct rxvm_panel_counter {
    uint64_t count, bytes;
} rxvm_panel_counter;

typedef struct rxvm_panel_work {
    uint64_t instructions;
    rxvm_panel_counter metrics[RXVM_PANEL_METRIC_COUNT];
    uint64_t returns[RXVM_PROFILE_RETURN_PLACEMENT_COUNT][RXVM_PROFILE_VALUE_SHAPE_COUNT];
} rxvm_panel_work;

typedef struct rxvm_panel_sample {
    uint64_t ordinal, instructions, depth, copied, moved;
    size_t site;
    int completed;
} rxvm_panel_sample;

typedef struct rxvm_panel_owner {
    rxvm_panel_work work;
    rxvm_loop_owner loops;
    size_t module, start;
    uint64_t calls, completed, unwound, max_depth;
    uint64_t active, recursive_entries, max_active;
    uint64_t depths[RXVM_PANEL_HISTOGRAM];
    uint64_t invocation_sizes[RXVM_PANEL_HISTOGRAM];
    rxvm_panel_sample tail[RXVM_PANEL_TAIL];
    size_t tail_count;
} rxvm_panel_owner;

typedef enum rxvm_panel_row_kind {
    RXVM_PANEL_INCOMING, RXVM_PANEL_STAGED, RXVM_PANEL_EDGE
} rxvm_panel_row_kind;

typedef struct rxvm_panel_key {
    size_t proc, module, index, target_module, target_index;
    rxvm_panel_row_kind kind;
} rxvm_panel_key;

typedef struct rxvm_panel_row {
    rxvm_panel_key key;
    rxvm_panel_work work;
    uint64_t count, completed, unwound;
} rxvm_panel_row;

typedef struct rxvm_panel_staged {
    const value *dest;
    rxvm_panel_counter copy;
    int simple;
} rxvm_panel_staged;

typedef struct rxvm_panel_frame {
    const stack_frame *frame;
    size_t proc, site;
    uint64_t ordinal;
    rxvm_panel_work work;
    rxvm_loop_frame loops;
    rxvm_panel_staged staging[RXVM_PANEL_STAGE_COPIES];
    size_t staging_count;
    unsigned int staged_age;
    int completed;
} rxvm_panel_frame;

struct rxvm_profile_panel {
    rxvm_panel_owner *owners;
    size_t owner_count;
    rxvm_panel_frame *frames;
    size_t capacity, depth, omitted_depth;
    uint64_t max_depth, entered, retired;
    rxvm_panel_row *rows;
    size_t row_count, row_capacity;
    size_t *index;
    size_t index_capacity;
    rxvm_panel_work unattributed;
    size_t instruction_proc;
    int partial, loop_clock_open;
};

static const char *const rxvm_panel_metric_names[RXVM_PANEL_METRIC_COUNT] = {
    "value_copy_logical_flat_bytes", "value_move_logical_flat_bytes",
    "body_copy_actual_bytes", "result_copy_actual_bytes", "external_argument_copy_actual_bytes",
    "body_copy_candidate_actual_bytes", "staged_argument_copy_actual_bytes",
    "binary_move_actual_bytes", "binary_zero_fill_actual_bytes",
    "binary_backing_growth", "binary_backing_reuse", "binary_backing_relocation_actual_bytes",
    "binary_backing_release", "value_reset_reuse", "value_clear_contents",
    "frame_release", "reference_owned_slots", "reference_active_children",
    "reference_inactive_children", "reference_identities_released", "reference_payloads_released",
    "reference_ancestor_probes", "reference_ancestor_writes",
    "argument_pointer_bindings", "native_copy_hooks", "frame_reuse", "native_finalizer_hooks", "value_move_actual_bytes",
    "method_dispatch_cache_hit", "method_dispatch_cache_miss", "method_dispatch_cache_bypass",
    "factory_target_cache_hit", "factory_binding_cache_hit",
    "factory_dispatch_cache_miss", "factory_dispatch_cache_bypass", "factory_general_resolution"
};

static size_t rxvm_panel_bucket(uint64_t value) {
    size_t bucket = 0;
    while (value) {
        value >>= 1;
        ++bucket;
    }
    return bucket;
}

static size_t rxvm_panel_key_hash(rxvm_panel_key key, size_t capacity) {
    size_t coordinates[] = {key.proc, key.module, key.index,
                            key.target_module, key.target_index, (size_t)key.kind};
    uint64_t hash = UINT64_C(14695981039346656037);
    size_t i;
    for (i = 0; i < sizeof(coordinates) / sizeof(*coordinates); ++i) {
        hash ^= (uint64_t)coordinates[i];
        hash *= UINT64_C(1099511628211);
        hash ^= hash >> 32u;
    }
    return (size_t)hash & (capacity - 1u);
}

static int rxvm_panel_same_key(rxvm_panel_key left, rxvm_panel_key right) {
    return left.proc == right.proc && left.module == right.module &&
           left.index == right.index && left.target_module == right.target_module &&
           left.target_index == right.target_index && left.kind == right.kind;
}

static int rxvm_panel_rehash(struct rxvm_profile_panel *panel, size_t capacity) {
    size_t *index;
    size_t i;
    if (capacity > SIZE_MAX / sizeof(*index)) return 0;
    index = (size_t *)calloc(capacity, sizeof(*index));
    if (!index) return 0;
    for (i = 0; i < panel->row_count; ++i) {
        size_t position = rxvm_panel_key_hash(panel->rows[i].key, capacity);
        while (index[position]) position = (position + 1) & (capacity - 1);
        index[position] = i + 1;
    }
    free(panel->index);
    panel->index = index;
    panel->index_capacity = capacity;
    return 1;
}

static size_t rxvm_panel_row_for(struct rxvm_profile_panel *panel, rxvm_panel_key key) {
    size_t position, capacity;
    if (!panel->index_capacity && !rxvm_panel_rehash(panel, 64u)) goto unavailable;
    capacity = panel->index_capacity;
    position = rxvm_panel_key_hash(key, capacity);
    while (panel->index[position]) {
        size_t id = panel->index[position] - 1;
        if (rxvm_panel_same_key(panel->rows[id].key, key)) return id;
        position = (position + 1) & (capacity - 1);
    }
    if (panel->row_count >= capacity - capacity / 4) {
        if (capacity > SIZE_MAX / 2 || !rxvm_panel_rehash(panel, 2 * capacity))
            goto unavailable;
        capacity = panel->index_capacity;
        position = rxvm_panel_key_hash(key, capacity);
        while (panel->index[position]) position = (position + 1) & (capacity - 1);
    }
    if (panel->row_count == panel->row_capacity) {
        rxvm_panel_row *rows;
        size_t next = panel->row_capacity ? 2 * panel->row_capacity : 32;
        if (next < panel->row_capacity || next > SIZE_MAX / sizeof(*rows)) goto unavailable;
        rows = (rxvm_panel_row *)realloc(panel->rows, next * sizeof(*rows));
        if (!rows) goto unavailable;
        panel->rows = rows;
        panel->row_capacity = next;
    }
    memset(&panel->rows[panel->row_count], 0, sizeof(*panel->rows));
    panel->rows[panel->row_count].key = key;
    panel->index[position] = panel->row_count + 1;
    return panel->row_count++;

unavailable:
    panel->partial = 1;
    return SIZE_MAX;
}

static rxvm_panel_frame *rxvm_panel_current(rxvm_profile_state *state) {
    struct rxvm_profile_panel *panel = state->panel;
    if (!panel->depth || panel->omitted_depth) return NULL;
    return &panel->frames[panel->depth - 1];
}

static void rxvm_panel_add_metric(rxvm_profile_state *state, rxvm_panel_work *work,
                                 rxvm_panel_metric metric, uint64_t count, uint64_t bytes) {
    rxvm_profile_add_total(state, &work->metrics[metric].count, count);
    rxvm_profile_add_total(state, &work->metrics[metric].bytes, bytes);
}

static void rxvm_panel_merge_work(rxvm_profile_state *state, rxvm_panel_work *target,
                                  const rxvm_panel_work *source) {
    size_t i, j;
    rxvm_profile_add_total(state, &target->instructions, source->instructions);
    for (i = 0; i < RXVM_PANEL_METRIC_COUNT; ++i)
        if (source->metrics[i].count)
            rxvm_panel_add_metric(state, target, (rxvm_panel_metric)i,
                                  source->metrics[i].count, source->metrics[i].bytes);
    for (i = 0; i < RXVM_PROFILE_RETURN_PLACEMENT_COUNT; ++i)
        for (j = 0; j < RXVM_PROFILE_VALUE_SHAPE_COUNT; ++j)
            if (source->returns[i][j])
                rxvm_profile_add_total(state, &target->returns[i][j], source->returns[i][j]);
}

static int rxvm_panel_is_selected(const rxvm_profile_state *state, size_t id) {
    return id < state->panel->owner_count;
}

static void rxvm_panel_set_owner(rxvm_profile_state *state) {
    rxvm_panel_frame *frame = rxvm_panel_current(state);
    state->panel_selected = frame && rxvm_panel_is_selected(state, frame->proc);
}

void rxvm_profile_panel_activate(rxvm_profile_state *state, const void *frame_ptr,
                                 size_t proc, rxvm_transition_reason reason) {
    struct rxvm_profile_panel *panel = state->panel;
    const stack_frame *frame = (const stack_frame *)frame_ptr;
    rxvm_panel_frame *activation = rxvm_panel_current(state);
    rxvm_panel_owner *owner;
    uint64_t depth;
    size_t m = 0, i = 0;
    if (reason == RXVM_TRANSITION_RETURN) return; /* Retire after result and cleanup. */
    if (reason != RXVM_TRANSITION_CALL && reason != RXVM_TRANSITION_EXTERNAL_ENTRY &&
            reason != RXVM_TRANSITION_INTERRUPT_ENTRY) return;
    if (activation && activation->frame == frame) return; /* In-frame signal branch. */
    rxvm_profile_increment(state, &panel->entered);
    if (panel->omitted_depth) goto omit;
    if (panel->depth == panel->capacity) {
        size_t capacity = panel->capacity ? 2 * panel->capacity : 16;
        rxvm_panel_frame *frames;
        if (capacity < panel->capacity || capacity > SIZE_MAX / sizeof(*frames)) goto omit;
        frames = (rxvm_panel_frame *)realloc(panel->frames, capacity * sizeof(*frames));
        if (!frames) goto omit;
        panel->frames = frames;
        panel->capacity = capacity;
    }
    activation = &panel->frames[panel->depth++];
    activation->frame = frame;
    activation->proc = proc;
    depth = (uint64_t)panel->depth;
    if (depth > panel->max_depth) panel->max_depth = depth;
    state->panel_selected = rxvm_panel_is_selected(state, proc);
    if (!state->panel_selected) return;
    owner = &panel->owners[proc];
    rxvm_profile_increment(state, &owner->calls);
    if (owner->active) rxvm_profile_increment(state, &owner->recursive_entries);
    ++owner->active; /* Bounded by the number of tracked frames. */
    if (owner->active > owner->max_active) owner->max_active = owner->active;
    if (depth > owner->max_depth) owner->max_depth = depth;
    rxvm_profile_increment(state, &owner->depths[rxvm_panel_bucket(depth)]);
    if (reason != RXVM_TRANSITION_EXTERNAL_ENTRY) {
        m = state->active_module_id;
        i = state->active_instruction_index;
    }
    activation->site = rxvm_panel_row_for(
            panel, (rxvm_panel_key){proc, m, i, 0, 0, RXVM_PANEL_INCOMING});
    activation->ordinal = owner->calls;
    memset(&activation->work, 0, sizeof(activation->work));
    memset(&activation->loops, 0, sizeof(activation->loops));
    activation->completed = 0;
    activation->staging_count = 0;
    activation->staged_age = 0;
    if (state->last_frame_disposition == RXVM_PROFILE_FRAME_REUSED)
        rxvm_panel_add_metric(state, &activation->work, RXVM_PANEL_FRAME_REUSE, 1, 0);
    if (frame->parent)
        rxvm_panel_add_metric(state, &activation->work, RXVM_PANEL_ARGUMENT_BINDINGS,
                              frame->number_args, 0);
    return;

omit:
    panel->omitted_depth++;
    panel->partial = 1;
    state->panel_selected = 0;
}

static void rxvm_panel_store_sample(rxvm_profile_state *state, rxvm_panel_owner *owner,
                                    const rxvm_panel_frame *activation) {
    rxvm_panel_sample sample;
    size_t i, smallest = 0;
    sample.ordinal = activation->ordinal;
    sample.instructions = activation->work.instructions;
    sample.depth = state->panel->depth;
    sample.copied = activation->work.metrics[RXVM_PANEL_BODY_COPY].bytes;
    rxvm_profile_add_total(state, &sample.copied,
                           activation->work.metrics[RXVM_PANEL_RESULT_COPY].bytes);
    rxvm_profile_add_total(state, &sample.copied,
                           activation->work.metrics[RXVM_PANEL_EXTERNAL_ARG_COPY].bytes);
    sample.moved = activation->work.metrics[RXVM_PANEL_BINARY_MOVE].bytes;
    rxvm_profile_add_total(state, &sample.moved,
                           activation->work.metrics[RXVM_PANEL_VALUE_MOVE].bytes);
    sample.site = activation->site;
    sample.completed = activation->completed;
    if (owner->tail_count < RXVM_PANEL_TAIL) {
        owner->tail[owner->tail_count++] = sample;
        return;
    }
    for (i = 1; i < owner->tail_count; ++i)
        if (owner->tail[i].instructions < owner->tail[smallest].instructions) smallest = i;
    if (sample.instructions > owner->tail[smallest].instructions) owner->tail[smallest] = sample;
}

void rxvm_profile_panel_frame_released(const void *frame_pointer) {
    rxvm_profile_state *state = rxvm_active_allocation_profile;
    struct rxvm_profile_panel *panel;
    rxvm_panel_frame *activation;
    if (!state || !state->panel) return;
    panel = state->panel;
    rxvm_profile_increment(state, &panel->retired);
    if (panel->omitted_depth) {
        panel->omitted_depth--;
        rxvm_panel_set_owner(state);
        return;
    }
    activation = rxvm_panel_current(state);
    if (!activation || activation->frame != frame_pointer) {
        panel->partial = 1;
        return;
    }
    if (state->panel_selected) {
        rxvm_panel_owner *owner = &panel->owners[activation->proc];
        --owner->active;
        if (owner->loops.map) rxvm_loop_close(&owner->loops, &activation->loops, activation->completed);
        rxvm_panel_add_metric(state, &activation->work, RXVM_PANEL_FRAME_RELEASE, 1, 0);
        rxvm_panel_merge_work(state, &owner->work, &activation->work);
        rxvm_profile_increment(state, activation->completed ? &owner->completed : &owner->unwound);
        rxvm_profile_increment(state, &owner->invocation_sizes[rxvm_panel_bucket(activation->work.instructions)]);
        rxvm_panel_store_sample(state, owner, activation);
        if (activation->site != SIZE_MAX) {
            rxvm_panel_row *row = &panel->rows[activation->site];
            rxvm_profile_increment(state, &row->count);
            rxvm_profile_increment(state, activation->completed ? &row->completed : &row->unwound);
            rxvm_panel_merge_work(state, &row->work, &activation->work);
        }
    } else {
        rxvm_panel_add_metric(state, &panel->unattributed, RXVM_PANEL_FRAME_RELEASE, 1, 0);
    }
    panel->depth--;
    rxvm_panel_set_owner(state);
}

void rxvm_profile_panel_instruction(rxvm_profile_state *state, int opcode, size_t index) {
    struct rxvm_profile_panel *panel = state->panel;
    rxvm_panel_frame *activation = rxvm_panel_current(state);
    rxvm_panel_owner *owner = &panel->owners[activation->proc];
    rxvm_profile_increment(state, &activation->work.instructions);
    panel->instruction_proc = activation->proc;
    state->panel_edge = rxvm_profile_is_branch_opcode(opcode);
    if (owner->loops.map) rxvm_loop_visit(&owner->loops, &activation->loops, index);
    if (activation->staging_count && ++activation->staged_age <= RXVM_PANEL_STAGE_WINDOW) {
        switch (opcode) {
            case OP_COPY_REG_REG:
            case OP_SWAP_REG_REG:
            case OP_SWAPN_REG_REG_REG_REG:
            case OP_SWAPN_REG_REG_REG_REG_REG_REG:
            case OP_SWAPN_REG_REG_REG_REG_REG_REG_REG_REG:
            case OP_CALL_REG_FUNC_REG:
            case OP_DCALL_REG_REG_REG:
            case OP_SWAPCALL_REG_FUNC_REG_REG_REG:
                return;
            default: break;
        }
    }
    activation->staging_count = 0;
}

void rxvm_profile_panel_edge(rxvm_profile_state *state, size_t module, size_t index) {
    struct rxvm_profile_panel *panel = state->panel;
    size_t id = rxvm_panel_row_for(panel, (rxvm_panel_key){
            panel->instruction_proc, state->active_module_id,
            state->active_instruction_index, module, index, RXVM_PANEL_EDGE});
    if (id != SIZE_MAX) rxvm_profile_increment(state, &panel->rows[id].count);
}

void rxvm_profile_panel_candidate(const value *dest, const value *source) {
    rxvm_profile_state *state = rxvm_active_allocation_profile;
    rxvm_panel_frame *activation;
    size_t i;
    int simple;
    if (!state || !state->panel_selected) return;
    activation = rxvm_panel_current(state);
    if (dest == source) {
        activation->staging_count = 0;
        return;
    }
    if (dest->num_attributes || source->num_attributes ||
            dest->reference_payload || source->reference_payload ||
            rxvm_value_native_ops(dest) || rxvm_value_native_ops(source)) {
        activation->staging_count = 0;
        if (rxvm_value_native_ops(dest) || rxvm_value_native_ops(source)) return;
        simple = 0;
    } else {
        simple = 1;
        for (i = 0; i < activation->staging_count; ++i) {
            if (!activation->staging[i].simple) {
                activation->staging_count = 0;
                break;
            }
            if (activation->staging[i].dest == dest) {
                activation->staging[i] = activation->staging[--activation->staging_count];
                break;
            }
        }
    }
    if (activation->staging_count == RXVM_PANEL_STAGE_COPIES)
        activation->staging_count = 0;
    if (!activation->staging_count) activation->staged_age = 0;
    activation->staging[activation->staging_count++] =
            (rxvm_panel_staged){dest, {0, 0}, simple};
}

static void rxvm_panel_call(rxvm_profile_state *state, const stack_frame *caller,
                            size_t module, size_t index, size_t arg_base,
                            int64_t arity, int has_window, rxvm_profile_call_outcome outcome) {
    rxvm_panel_frame *activation;
    size_t i, j, bindings, id = SIZE_MAX;
    int reported = 0;
    if (!state->panel_selected) return;
    activation = rxvm_panel_current(state);
    if (activation->staging_count && outcome == RXVM_PROFILE_CALL_SUCCESS &&
            caller && caller == activation->frame && has_window &&
            arity > 0 && arg_base < caller->number_locals &&
            (uint64_t)arity <= caller->number_locals - arg_base) {
        bindings = (size_t)arity < RXVM_PANEL_STAGE_ARGS ? (size_t)arity : RXVM_PANEL_STAGE_ARGS;
        for (i = 0; i < activation->staging_count; ++i) {
            const rxvm_panel_staged *stage = &activation->staging[i];
            for (j = 0; j < bindings; ++j) {
                if (caller->locals[arg_base + j] != stage->dest) continue;
                if (!reported) {
                    id = rxvm_panel_row_for(state->panel, (rxvm_panel_key){
                            activation->proc, module, index, 0, 0, RXVM_PANEL_STAGED});
                    if (id != SIZE_MAX) rxvm_profile_increment(state, &state->panel->rows[id].count);
                    reported = 1;
                }
                rxvm_panel_add_metric(state, &activation->work, RXVM_PANEL_STAGED_ARG_COPY,
                                      stage->copy.count, stage->copy.bytes);
                if (id != SIZE_MAX)
                    rxvm_panel_add_metric(state, &state->panel->rows[id].work, RXVM_PANEL_STAGED_ARG_COPY,
                                          stage->copy.count, stage->copy.bytes);
                break;
            }
        }
    }
    activation->staging_count = 0;
}

static rxvm_panel_work *rxvm_panel_work_for(rxvm_profile_state *state) {
    return state->panel_selected ? &rxvm_panel_current(state)->work : &state->panel->unattributed;
}

void rxvm_profile_panel_metric(rxvm_panel_metric metric, uint64_t count, uint64_t bytes) {
    rxvm_profile_state *state = rxvm_active_allocation_profile;
    if (state && state->panel) {
        rxvm_panel_add_metric(state, rxvm_panel_work_for(state), metric, count, bytes);
        if ((metric == RXVM_PANEL_NATIVE_COPY || metric == RXVM_PANEL_NATIVE_FINALIZE) && state->panel_selected)
            rxvm_panel_current(state)->staging_count = 0;
    }
}

static void rxvm_panel_actual_copy(rxvm_profile_state *state, size_t bytes) {
    rxvm_panel_metric metric = (rxvm_panel_metric)state->panel_copy_role;
    rxvm_panel_work *work = rxvm_panel_work_for(state);
    rxvm_panel_add_metric(state, work, metric, 1, bytes);
    if (state->panel_selected && metric == RXVM_PANEL_BODY_COPY &&
            state->active_opcode == OP_COPY_REG_REG) {
        rxvm_panel_frame *activation = rxvm_panel_current(state);
        rxvm_panel_add_metric(state, work, RXVM_PANEL_COPY_CANDIDATE, 1, bytes);
        if (activation->staging_count) {
            rxvm_panel_counter *copy = &activation->staging[activation->staging_count - 1].copy;
            rxvm_profile_increment(state, &copy->count);
            rxvm_profile_add_total(state, &copy->bytes, bytes);
        }
    }
}

void rxvm_profile_panel_copy_bytes(size_t bytes) {
    rxvm_profile_state *state = rxvm_active_allocation_profile;
    if (state && state->panel) rxvm_panel_actual_copy(state, bytes);
}

void rxvm_profile_panel_copy_role(rxvm_panel_metric role) {
    rxvm_profile_state *state = rxvm_active_allocation_profile;
    if (state && state->panel) state->panel_copy_role = role;
}

void rxvm_profile_panel_return(rxvm_profile_state *state, rxvm_profile_return_placement placement,
                               const value *payload, rxvm_profile_value_shape immediate) {
    rxvm_panel_frame *activation = rxvm_panel_current(state);
    if (!activation) return;
    activation->completed = 1;
    if (state->panel_selected) {
        rxvm_profile_value_shape shape = payload ? rxvm_profile_value_payload_shape(payload) : immediate;
        rxvm_profile_increment(state, &activation->work.returns[placement][shape]);
    }
}

void rxvm_profile_panel_cancel_return(void) {
    rxvm_profile_state *state = rxvm_active_allocation_profile;
    rxvm_panel_frame *activation = state && state->panel ? rxvm_panel_current(state) : NULL;
    if (activation) activation->completed = 0;
}

static int rxvm_panel_matches(const char *selectors, const char *name, size_t length,
                              uint32_t *found) {
    const char *start = selectors;
    unsigned int ordinal = 0;
    int matched = 0;
    while (start && ordinal < 32) {
        const char *end = strchr(start, ',');
        size_t count = end ? (size_t)(end - start) : strlen(start);
        if (count == length && !memcmp(start, name, length)) {
            *found |= UINT32_C(1) << ordinal;
            matched = 1;
        }
        start = end ? end + 1 : NULL;
        ++ordinal;
    }
    return matched;
}

static size_t rxvm_panel_procedure(rxvm_profile_state *state, const proc_runtime *runtime,
                                   const char *name, const char *type, const char *args) {
    const module *mod = runtime->binarySpace->module;
    size_t id;
    for (id = 0; id < state->panel->owner_count; ++id) {
        const rxvm_panel_owner *owner = &state->panel->owners[id];
        const rxvm_profile_procedure *procedure = &state->procedures[id];
        if (owner->module == mod->module_number && owner->start == runtime->start &&
                strcmp(procedure->name, name) == 0 &&
                strcmp(procedure->return_type, type) == 0 &&
                strcmp(procedure->args, args) == 0)
            return id;
    }
    return rxvm_profile_append_procedure(state, mod->name, name, type, args, 0,
                                          rxvm_profile_symbol_kind(state->context, name));
}

static void rxvm_panel_catalog(rxvm_profile_state *state, rxvm_context *context) {
    struct rxvm_profile_panel *panel = state->panel;
    const char *selectors = context->profile_select;
    uint32_t found = 0;
    size_t m, index;
    unsigned int selector_count = 1;
    const char *comma = selectors;
    while ((comma = strchr(comma, ',')) != NULL) { ++selector_count; ++comma; }
    for (m = 0; m < context->num_modules; ++m) {
        module *mod = context->modules[m];
        for (index = 0; index < mod->procedure_count; ++index)
            mod->procedures[index].profile_id = SIZE_MAX;
    }
    for (m = 0; m < context->num_modules; ++m) {
        module *mod = context->modules[m];
        int next = mod->meta_head;
        while (next != -1) {
            meta_entry *meta = (meta_entry *)(mod->segment.const_pool + next);
            next = meta->next;
            if (meta->base.type == META_FUNC) {
                meta_func_constant *func = (meta_func_constant *)meta;
                string_constant *symbol = rxvm_profile_string_constant(mod, func->symbol);
                proc_runtime *runtime;
                string_constant *type, *args;
                size_t id, j, k;
                char *name, *return_type, *signature;
                uint32_t matches = 0;
                if (!symbol || !rxvm_panel_matches(selectors, symbol->string,
                                                    symbol->string_len, &matches)) continue;
                runtime = rxvm_get_module_runtime_procedure(mod, func->func);
                if (!runtime || !runtime->binarySpace || runtime->start == SIZE_MAX) continue;
                type = rxvm_profile_string_constant(mod, func->type);
                args = rxvm_profile_string_constant(mod, func->args);
                if (!type || !args) continue;
                name = rxvm_profile_copy_string(symbol->string, symbol->string_len);
                return_type = rxvm_profile_copy_string(type->string, type->string_len);
                signature = rxvm_profile_copy_string(args->string, args->string_len);
                id = SIZE_MAX;
                if (name && return_type && signature)
                    id = rxvm_panel_procedure(state, runtime, name, return_type, signature);
                free(name);
                free(return_type);
                free(signature);
                if (id == SIZE_MAX) { panel->partial = 1; continue; }
                if (state->procedure_count > panel->owner_count) {
                    rxvm_panel_owner *owners = (rxvm_panel_owner *)realloc(
                            panel->owners, state->procedure_count * sizeof(*owners));
                    if (!owners) { panel->partial = 1; continue; }
                    panel->owners = owners;
                    while (panel->owner_count < state->procedure_count)
                        memset(&owners[panel->owner_count++], 0, sizeof(*owners));
                }
                found |= matches;
                panel->owners[id].module = runtime->binarySpace->module->module_number;
                panel->owners[id].start = runtime->start;
                for (j = 0; j < context->num_modules; ++j) {
                    module *alias_module = context->modules[j];
                    for (k = 0; k < alias_module->procedure_count; ++k) {
                        proc_runtime *alias = &alias_module->procedures[k];
                        if (alias->binarySpace == runtime->binarySpace && alias->start == runtime->start) {
                            if (alias->profile_id != SIZE_MAX && alias->profile_id != id)
                                panel->partial = 1;
                            alias->profile_id = id;
                            if (!panel->owners[id].loops.status && alias_module == runtime->binarySpace->module)
                                rxvm_loop_prepare(&panel->owners[id].loops, alias, state->procedures[id].name,
                                                  state, &panel->loop_clock_open);
                        }
                    }
                }
                if (!panel->owners[id].loops.status)
                    rxvm_loop_prepare(&panel->owners[id].loops, runtime, state->procedures[id].name,
                                      state, &panel->loop_clock_open);
            }
        }
    }
    if (!selector_count || selector_count > 32 ||
            found != (UINT32_MAX >> (32u - selector_count))) {
        fprintf(stderr, "ERROR: VM profile selector has unresolved bytecode callables: '%s'\n", selectors);
        context->profile_panel_error = 1;
        panel->partial = 1;
    }
}

static struct rxvm_profile_panel *rxvm_panel_create(void) {
    return (struct rxvm_profile_panel *)calloc(1, sizeof(struct rxvm_profile_panel));
}

static void rxvm_panel_free(struct rxvm_profile_panel *panel) {
    size_t i;
    for (i = 0; i < panel->owner_count; ++i) rxvm_loop_free(&panel->owners[i].loops);
    free(panel->owners);
    free(panel->frames);
    free(panel->rows);
    free(panel->index);
    free(panel);
}

/* Keep common CSV columns. Non-summary panel rows use selected for the
 * procedure ID, entries/resumes for the source coordinate and terminals/
 * high_water for its target. Procedure summary uses coordinate zero. */
static void rxvm_panel_csv(FILE *out, const rxvm_profile_state *state,
                           const char *section, rxvm_panel_key key, const char *metric,
                           uint64_t id, uint64_t count, uint64_t bytes,
                           uint64_t completed, uint64_t unwound) {
    const rxvm_profile_procedure *proc =
            key.proc < state->procedure_count ? &state->procedures[key.proc] : NULL;
    fprintf(out, "%s,", section);
    rxvm_profile_csv_string(out, proc ? proc->name : "unattributed");
    fprintf(out, ",%s,%" PRIu64 ",%" PRIu64 ",0,0,0,0,0,%zu,%zu,%zu,%zu,",
            metric, id, count, key.proc == SIZE_MAX ? 0 : key.proc + 1,
            key.module, key.index, key.target_module);
    rxvm_profile_csv_string(out, proc ? proc->module_name : "");
    fputc(',', out);
    if (proc) fputs(rxvm_profile_callable_kind_name(proc), out);
    fprintf(out, ",%" PRIu64 ",%" PRIu64 ",", completed, unwound);
    rxvm_profile_csv_string(out, proc ? proc->return_type : "");
    fputc(',', out);
    rxvm_profile_csv_string(out, proc ? proc->args : "");
    fprintf(out, ",%" PRIu64 ",0,%zu,%s\n", bytes, key.target_index,
            state->overflowed ? "overflowed" : state->panel->partial ? "partial" : "complete");
}

static void rxvm_panel_write_work(FILE *out, const rxvm_profile_state *state,
                                  const char *section, rxvm_panel_key key, const rxvm_panel_work *work) {
    size_t i, j;
    if (work->instructions)
        rxvm_panel_csv(out, state, section, key, "exclusive_instructions", 0, work->instructions, 0, 0, 0);
    for (i = 0; i < RXVM_PANEL_METRIC_COUNT; ++i) {
        const rxvm_panel_counter *counter = &work->metrics[i];
        if (counter->count || counter->bytes)
            rxvm_panel_csv(out, state, section, key, rxvm_panel_metric_names[i],
                           0, counter->count, counter->bytes, 0, 0);
    }
    {
        const rxvm_panel_counter *body = &work->metrics[RXVM_PANEL_BODY_COPY];
        const rxvm_panel_counter *candidate = &work->metrics[RXVM_PANEL_COPY_CANDIDATE];
        const rxvm_panel_counter *stage = &work->metrics[RXVM_PANEL_STAGED_ARG_COPY];
        if (key.proc != SIZE_MAX && key.kind == RXVM_PANEL_INCOMING &&
                body->bytes >= candidate->bytes && candidate->bytes >= stage->bytes &&
                body->count >= candidate->count && candidate->count >= stage->count) {
            rxvm_panel_csv(out, state, section, key, "other_body_copy_actual_bytes", 0,
                           body->count - candidate->count, body->bytes - candidate->bytes, 0, 0);
            rxvm_panel_csv(out, state, section, key, "unresolved_copy_candidate_actual_bytes", 0,
                           candidate->count - stage->count, candidate->bytes - stage->bytes, 0, 0);
        }
    }
    for (i = 0; i < RXVM_PROFILE_RETURN_PLACEMENT_COUNT; ++i)
        for (j = 0; j < RXVM_PROFILE_VALUE_SHAPE_COUNT; ++j)
            if (work->returns[i][j])
                rxvm_panel_csv(out, state, "panel_return", key, rxvm_profile_return_placement_names[i],
                               j, work->returns[i][j], 0, 0, 0);
}

static void rxvm_panel_report(FILE *out, const rxvm_profile_state *state, int result) {
    const struct rxvm_profile_panel *panel = state->panel;
    const rxvm_panel_key unattributed = {SIZE_MAX, 0, 0, 0, 0, RXVM_PANEL_INCOMING};
    uint64_t selected = 0;
    size_t i, j;
    fputs("section,name,value,id,count,total_ns,average_ns,min_ns,max_ns,percent,"
          "selected,entries,resumes,terminals,module,kind,completed,unwound,"
          "return_type,args,bytes,max_bytes,high_water,status\n"
          "summary,schema_version,6,,0,0,0,0,0,0,,,,,,,,,,,,,,\n"
          "summary,profile_mode,panel,,0,0,0,0,0,0,,,,,,,,,,,,,,\n"
          "summary,instruction_scope,program_root_bytecode,,0,0,0,0,0,0,,,,,,,,,,,,,,\n", out);
    for (i = 0; i < panel->owner_count; ++i) {
        const rxvm_panel_owner *owner = &panel->owners[i];
        rxvm_panel_key key = {i, 0, 0, 0, 0, RXVM_PANEL_INCOMING};
        selected += owner->work.instructions;
        rxvm_panel_csv(out, state, "panel_procedure", key, "calls", owner->max_depth,
                       owner->calls, 0, owner->completed, owner->unwound);
        rxvm_panel_csv(out, state, "panel_procedure", key, "recursive_entries", 0,
                       owner->recursive_entries, 0, 0, 0);
        rxvm_panel_csv(out, state, "panel_procedure", key, "max_simultaneous_activations", 0,
                       owner->max_active, 0, 0, 0);
        rxvm_panel_csv(out, state, "panel_procedure",
                       (rxvm_panel_key){i, owner->module, owner->start, 0, 0, RXVM_PANEL_INCOMING},
                       "entry_coordinate", 0, 0, 0, 0, 0);
        rxvm_panel_write_work(out, state, "panel_procedure", key, &owner->work);
        for (j = 0; j < RXVM_PANEL_HISTOGRAM; ++j) {
            if (owner->depths[j])
                rxvm_panel_csv(out, state, "panel_depth", key, "entry_depth_bit_length",
                               j, owner->depths[j], 0, 0, 0);
            if (owner->invocation_sizes[j])
                rxvm_panel_csv(out, state, "panel_invocation", key, "exclusive_instructions_bit_length",
                               j, owner->invocation_sizes[j], 0, 0, 0);
        }
        rxvm_panel_csv(out, state, "panel_sample", key, "eligible",
                       0, owner->completed + owner->unwound, 0, 0, 0);
        rxvm_panel_csv(out, state, "panel_sample", key, "sampled_max_exclusive_work",
                       0, owner->tail_count, 0, 0, 0);
        for (j = 0; j < owner->tail_count; ++j) {
            const rxvm_panel_sample *sample = &owner->tail[j];
            rxvm_panel_key sample_key = sample->site < panel->row_count ? panel->rows[sample->site].key : key;
            rxvm_panel_csv(out, state, "panel_sample", sample_key, "exclusive_instructions",
                           sample->ordinal, sample->instructions, 0, sample->completed, !sample->completed);
            rxvm_panel_csv(out, state, "panel_sample", sample_key, "copy_bytes",
                           sample->ordinal, 0, sample->copied, 0, 0);
            rxvm_panel_csv(out, state, "panel_sample", sample_key, "move_bytes",
                           sample->ordinal, 0, sample->moved, 0, 0);
            rxvm_panel_csv(out, state, "panel_sample", sample_key, "entry_depth",
                           sample->ordinal, sample->depth, 0, 0, 0);
        }
        rxvm_loop_report(&owner->loops, out);
    }
    for (i = 0; state->context && i < state->context->num_modules; ++i) {
        const module *mod = state->context->modules[i];
        fprintf(out, "panel_module,");
        rxvm_profile_csv_string(out, mod->name);
        fprintf(out, ",canonical_words,%zu,0,0,0,0,0,0,,,,,,,,,,,,,,\n", mod->module_number);
    }
    for (i = 0; i < panel->row_count; ++i) {
        const rxvm_panel_row *row = &panel->rows[i];
        const char *section = row->key.kind == RXVM_PANEL_EDGE ? "panel_edge" :
                              row->key.kind == RXVM_PANEL_STAGED ? "panel_staged_call" : "panel_call";
        rxvm_panel_csv(out, state, section, row->key,
                       row->key.kind == RXVM_PANEL_EDGE ? "transfers" : "calls",
                       0, row->count, 0, row->completed, row->unwound);
        rxvm_panel_write_work(out, state, section, row->key, &row->work);
    }
    rxvm_panel_csv(out, state, "panel_run", unattributed, "result", (uint64_t)(unsigned int)result, 0, 0, 0, 0);
    rxvm_panel_csv(out, state, "panel_run", unattributed, "exclusive_instructions", 0,
                   state->panel_instruction_count, 0, 0, 0);
    rxvm_panel_csv(out, state, "panel_run", unattributed, "selected_exclusive_instructions", 0,
                   selected, 0, 0, 0);
    if (state->panel_instruction_count >= selected)
        rxvm_panel_csv(out, state, "panel_unattributed", unattributed, "exclusive_instructions", 0,
                       state->panel_instruction_count - selected, 0, 0, 0);
    rxvm_panel_csv(out, state, "panel_run", unattributed, "bytecode_activations", panel->max_depth,
                   panel->entered, 0, panel->retired, 0);
    rxvm_panel_write_work(out, state, "panel_unattributed", unattributed, &panel->unattributed);
}

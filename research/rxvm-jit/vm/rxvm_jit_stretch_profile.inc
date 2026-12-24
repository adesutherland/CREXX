/* A cursor belongs to one generated function invocation. A fresh native
 * entry therefore cannot finish a stretch interrupted by a VM side exit. */
static uint64_t add_count(uint64_t value, uint64_t add);

static void visit_recursive_stretch(rxvm_jit_recursive_stretch *stretch,
        rxvm_jit_stretch_cursor *cursor, const rxvm_jit_state *state, size_t point)
{
    if (point && cursor->next != point) {
        cursor->next = 0;
        return;
    }
    /* Boxed CALL and RET already retire one helper apiece. Their separate
     * edge counters describe the same instructions. */
    const uint64_t work = state->general_direct + state->general_helpers;
    if (!point) cursor->start_work = work;
    stretch->reached[point] = add_count(stretch->reached[point], 1);
    cursor->next = point + 1;
    if (cursor->next == stretch->count) {
        const uint64_t retired = work - cursor->start_work;
        stretch->total_work = add_count(stretch->total_work, retired);
        if (stretch->reached[point] == 1 || retired < stretch->min_work)
            stretch->min_work = retired;
        if (retired > stretch->max_work) stretch->max_work = retired;
        cursor->next = 0;
    }
}

static void bind_recursive_stretch(recursive_builder *builder, const char *spec)
{
    if (!spec) return;
    size_t fields[2 + RXVM_JIT_STRETCH_MAX_POINTS], used = 0;
    for (;;) {
        if (used == sizeof(fields) / sizeof(fields[0]) || *spec < '0' || *spec > '9')
            return;
        char *end;
        errno = 0;
        const uintmax_t value = strtoumax(spec, &end, 10);
        if (errno || value >= SIZE_MAX) return;
        fields[used++] = (size_t)value;
        if (!*end) break;
        if (*end != (used <= 2 ? ':' : ',')) return;
        spec = end + 1;
    }
    if (used < 4) return;
    for (size_t p = 0; p < builder->count; ++p) {
        rxvm_jit_recursive_procedure *member = &builder->procedures[p];
        const proc_runtime *owner = member->frame.procedure;
        if (owner->binarySpace->module->module_number != fields[0] || owner->start != fields[1])
            continue;
        for (size_t i = 2; i < used; ++i) {
            for (size_t j = 2; j < i; ++j)
                if (fields[j] == fields[i]) return;
            size_t n = 0;
            while (n < member->general.count && member->general.nodes[n].pc != fields[i]) ++n;
            if (n == member->general.count) return;
        }
        rxvm_jit_recursive_stretch *stretch = calloc(1, sizeof(*stretch));
        if (!stretch) return;
        stretch->visit = visit_recursive_stretch;
        stretch->count = used - 2;
        memcpy(stretch->pcs, fields + 2, stretch->count * sizeof(stretch->pcs[0]));
        member->stretch = stretch;
        return;
    }
}

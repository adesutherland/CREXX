#include "rxvm_jit_region.h"

#include <algorithm>
#include <array>
#include <cinttypes>
#include <cstdint>
#include <cstdio>

namespace {

struct Poll {
    size_t stop;
    std::array<size_t, 64> observed{};
    size_t size = 0;
};

int poll_opcode(void *opaque, size_t pc) {
    auto &poll = *static_cast<Poll *>(opaque);
    if (poll.size == poll.observed.size()) {
        return 1;
    }
    poll.observed[poll.size++] = pc;
    return pc == poll.stop;
}

struct ExpectedExit {
    const char *name;
    int64_t initial_iv;
    size_t stop_pc;
    uint32_t outcome;
    size_t exit_pc;
    int64_t iv;
    uint64_t iterations;
};

bool check_exit(const rxvm_jit_program &program, const ExpectedExit &expected, Poll &poll) {
    rxvm_jit_state state{};
    state.iv = expected.initial_iv;
    state.iterations = UINT64_MAX;
    state.exit_pc = SIZE_MAX;
    uint32_t outcome = program.entry(&state, poll_opcode, &poll);
    if (outcome != expected.outcome || state.exit_pc != expected.exit_pc ||
        state.iv != expected.iv || state.iterations != expected.iterations) {
        std::fprintf(stderr, "FAIL: %s (outcome=%" PRIu32 " pc=%zu iv=%" PRId64
                             " increments=%" PRIu64 ")\n",
                     expected.name, outcome, state.exit_pc, state.iv, state.iterations);
        return false;
    }
    if (outcome == RXVM_JIT_EXIT_INTERRUPT &&
        (poll.size == 0 || poll.observed[poll.size - 1] != expected.stop_pc)) {
        std::fprintf(stderr, "FAIL: %s did not stop at the requested opcode\n", expected.name);
        return false;
    }
    return true;
}

bool check_regular_exits(const rxvm_jit_program &program) {
    constexpr ExpectedExit cases[] = {
        {"signal", 1, 0, RXVM_JIT_EXIT_SIGNAL, 108, 10, 3},
        {"natural", 2, 0, RXVM_JIT_EXIT_RESUME, 115, 23, 7},
        {"pending at IADD", 1, 100, RXVM_JIT_EXIT_INTERRUPT, 100, 1, 0},
        {"pending at BNE", 1, 104, RXVM_JIT_EXIT_INTERRUPT, 104, 4, 1},
        {"pending at SIGNAL", 7, 108, RXVM_JIT_EXIT_INTERRUPT, 108, 10, 1},
        {"pending at BLT", 1, 111, RXVM_JIT_EXIT_INTERRUPT, 111, 4, 1},
        {"overflow on first add", INT64_MAX - 1, 0, RXVM_JIT_EXIT_GUARD, 100, INT64_MAX - 1, 0},
    };
    for (const auto &test : cases) {
        Poll poll{test.stop_pc};
        if (!check_exit(program, test, poll)) {
            return false;
        }
        if (test.outcome == RXVM_JIT_EXIT_SIGNAL) {
            constexpr std::array<size_t, 9> order{100, 104, 111, 100, 104, 111, 100, 104, 108};
            if (poll.size != order.size() ||
                !std::equal(order.begin(), order.end(), poll.observed.begin())) {
                std::fprintf(stderr, "FAIL: native signal did not respect canonical poll order\n");
                return false;
            }
        }
    }

    rxvm_jit_state state{};
    state.iv = 1;
    state.iterations = UINT64_MAX;
    state.exit_pc = SIZE_MAX;
    if (program.entry(&state, nullptr, nullptr) != RXVM_JIT_EXIT_GUARD ||
        state.iv != 1 || state.iterations != 0 || state.exit_pc != 100) {
        std::fprintf(stderr, "FAIL: missing poll did not decline at the original header\n");
        return false;
    }
    return true;
}

struct ExpectedPrefixExit {
    const char *name;
    int64_t iv;
    int64_t bound;
    int64_t count;
    const void *table;
    size_t poll_stop;
    uint32_t outcome;
    size_t pc;
    uint32_t completed;
    int64_t condition;
    void *selected;
};

bool check_prefix_exit(const rxvm_jit_program &program, const ExpectedPrefixExit &expected) {
    rxvm_jit_state state{};
    state.iv = expected.iv;
    state.bound = expected.bound;
    state.attribute_count = expected.count;
    state.attributes = expected.table;
    state.iterations = UINT64_MAX;
    state.exit_pc = SIZE_MAX;
    state.completed = UINT32_MAX;
    state.condition = INT64_MIN;
    state.selected = &state;

    Poll poll{expected.poll_stop};
    const bool no_poll = expected.poll_stop == SIZE_MAX;
    uint32_t outcome = program.entry(&state, no_poll ? nullptr : poll_opcode, &poll);
    if (outcome != expected.outcome || state.exit_pc != expected.pc ||
        state.completed != expected.completed || state.condition != expected.condition ||
        state.selected != expected.selected || state.iv != expected.iv || state.iterations != 0) {
        std::fprintf(stderr, "FAIL: %s (outcome=%" PRIu32 " pc=%zu completed=%" PRIu32
                             " condition=%" PRId64 " selected=%p)\n",
                     expected.name, outcome, state.exit_pc, state.completed,
                     state.condition, state.selected);
        return false;
    }

    constexpr std::array<size_t, 3> canonical_order{100, 104, 107};
    size_t polls = expected.completed;
    if (!no_poll && expected.outcome != RXVM_JIT_EXIT_RESUME) {
        ++polls;
    }
    if (poll.size != polls ||
        !std::equal(poll.observed.begin(), poll.observed.begin() + poll.size,
                    canonical_order.begin())) {
        std::fprintf(stderr, "FAIL: %s did not poll at the expected original PCs\n", expected.name);
        return false;
    }
    return true;
}

bool check_attribute_prefix(const rxvm_jit_program &program) {
    int first = 11;
    int second = 22;
    int replacement = 33;
    void *table[] = {&first, &second, nullptr};
    const ExpectedPrefixExit cases[] = {
        {"taken without table", 3, 2, 0, nullptr, 0, RXVM_JIT_EXIT_RESUME, 300, 2, 1, nullptr},
        {"bound equality", 0, 0, 3, table, 0, RXVM_JIT_EXIT_RESUME, 112, 3, 0, &second},
        {"signed bound", -1, 0, 3, table, 0, RXVM_JIT_EXIT_RESUME, 112, 3, 0, &first},
        {"zero index", -2, 0, 3, table, 0, RXVM_JIT_EXIT_GUARD, 107, 2, 0, nullptr},
        {"requires growth", 2, 2, 3, table, 0, RXVM_JIT_EXIT_GUARD, 107, 2, 0, nullptr},
        {"missing table", 0, 0, 3, nullptr, 0, RXVM_JIT_EXIT_GUARD, 107, 2, 0, nullptr},
        {"null slot", 1, 1, 3, table, 0, RXVM_JIT_EXIT_GUARD, 107, 2, 0, nullptr},
        {"index overflow", INT64_MAX, INT64_MAX, 3, table, 0,
         RXVM_JIT_EXIT_GUARD, 107, 2, 0, nullptr},
        {"pending at IGT", 3, 2, 3, table, 100, RXVM_JIT_EXIT_INTERRUPT, 100, 0, 0, nullptr},
        {"pending at BRT", 3, 2, 3, table, 104, RXVM_JIT_EXIT_INTERRUPT, 104, 1, 1, nullptr},
        {"pending at MINLINKATTR1", 0, 0, 3, table, 107,
         RXVM_JIT_EXIT_INTERRUPT, 107, 2, 0, nullptr},
        {"missing poll", 3, 2, 3, table, SIZE_MAX, RXVM_JIT_EXIT_GUARD, 100, 0, 0, nullptr},
    };
    for (const auto &test : cases) {
        if (!check_prefix_exit(program, test)) {
            return false;
        }
    }

    table[1] = &replacement;
    const ExpectedPrefixExit relinked{
        "relinked live slot", 0, 0, 3, table, 0, RXVM_JIT_EXIT_RESUME, 112, 3, 0, &replacement
    };
    return check_prefix_exit(program, relinked);
}

struct MethodCell {
    int64_t integer;
    const void *reference_payload = nullptr;
    const void *native_ops = nullptr;
};

bool check_method_trace() {
    rxvm_jit_method method{};
    method.count = 4;
    method.receiver_reg = 0;
    method.max_attr = 1;
    method.max_reg = 6;
    method.int_offset = offsetof(MethodCell, integer);
    method.reference_payload_offset = offsetof(MethodCell, reference_payload);
    method.native_ops_offset = offsetof(MethodCell, native_ops);
    method.ops[0] = {RXVM_JIT_M_LOAD, 100, 1, 0, 0, 13};
    method.ops[1] = {RXVM_JIT_M_ADD, 103, 2, 3, 4, 0};
    method.ops[2] = {RXVM_JIT_M_BRFALSE, 107, 5, 113, 110, 0};
    method.ops[3] = {RXVM_JIT_M_LOAD, 113, 6, 0, 0, 31};

    rxvm_jit_region region{};
    region.kind = RXVM_JIT_METHOD_TRACE;
    region.method = &method;
    region.header_pc = 100;
    region.exit_pc = 116;
    rxvm_jit_program program{};
    if (!rxvm_jit_compile(&region, &program) || !program.entry) {
        std::fprintf(stderr, "FAIL: could not compile the method trace\n");
        rxvm_jit_dispose(&program);
        return false;
    }

    struct Case {
        const char *name;
        int64_t left, right, condition;
        bool reference_payload, native_ops;
        sig_atomic_t pending;
        uint32_t outcome;
        size_t pc;
        uint32_t completed;
        int64_t first, sum, last;
    };
    constexpr Case cases[] = {
        {"hot return", 20, -4, 0, false, false, 0, RXVM_JIT_EXIT_RESUME, 116, 4, 13, 16, 31},
        {"cold fallthrough", 20, -4, -1, false, false, 0, RXVM_JIT_EXIT_RESUME, 110, 3, 13, 16, -9},
        {"signed overflow", INT64_MAX, 1, 0, false, false, 0, RXVM_JIT_EXIT_GUARD, 103, 1, 13, -2, -9},
        {"owning reference", 20, -4, 0, true, false, 0, RXVM_JIT_EXIT_GUARD, 103, 1, 13, -2, -9},
        {"owning native payload", 20, -4, 0, false, true, 0, RXVM_JIT_EXIT_GUARD, 103, 1, 13, -2, -9},
        {"direct pending word", 20, -4, 0, false, false, 1, RXVM_JIT_EXIT_INTERRUPT, 100, 0, -1, -2, -9},
    };
    for (const auto &test : cases) {
        MethodCell cells[] = {{0}, {-1}, {-2}, {test.left}, {test.right}, {test.condition}, {-9}};
        if (test.reference_payload) cells[2].reference_payload = &cells[0];
        if (test.native_ops) cells[2].native_ops = &cells[0];
        const std::array<void *, 7> base{
            &cells[0], &cells[1], &cells[2], &cells[3], &cells[4], &cells[5], &cells[6]
        };
        auto locals = base;
        void *attributes[] = {&cells[0]};
        volatile sig_atomic_t pending = test.pending;
        rxvm_jit_state state{};
        state.locals = locals.data();
        state.base_locals = base.data();
        state.attributes = attributes;
        state.pending = &pending;
        state.completed = UINT32_MAX;
        state.exit_pc = SIZE_MAX;
        state.iterations = UINT64_MAX;

        const auto outcome = program.entry(&state, nullptr, nullptr);
        if (outcome != test.outcome || state.exit_pc != test.pc || state.completed != test.completed ||
            state.iterations != 0 || cells[1].integer != test.first || cells[2].integer != test.sum ||
            cells[6].integer != test.last || pending != test.pending ||
            cells[2].reference_payload != (test.reference_payload ? &cells[0] : nullptr) ||
            cells[2].native_ops != (test.native_ops ? &cells[0] : nullptr)) {
            std::fprintf(stderr, "FAIL: method %s (outcome=%" PRIu32 " pc=%zu completed=%" PRIu32 ")\n",
                         test.name, outcome, state.exit_pc, state.completed);
            rxvm_jit_dispose(&program);
            return false;
        }
    }
    rxvm_jit_dispose(&program);

    method.ops[2].c = 111;
    if (rxvm_jit_compile(&region, &program) || program.entry || program.owner) {
        std::fprintf(stderr, "FAIL: accepted a noncanonical BRF fallthrough\n");
        rxvm_jit_dispose(&program);
        return false;
    }
    return true;
}

} // namespace

int main() {
    rxvm_jit_program program{};
    // Deliberately use different literals from the RXBIN integration fixture.
    rxvm_jit_region region{};
    region.header_pc = 100;
    region.branch_pc = 104;
    region.signal_pc = 108;
    region.latch_pc = 111;
    region.exit_pc = 115;
    region.iv_reg = 3;
    region.step = 3;
    region.signal_at = 10;
    region.limit = 21;
    region.kind = RXVM_JIT_SIGNAL_LOOP;
    if (!rxvm_jit_compile(&region, &program) || !program.entry) {
        std::fprintf(stderr, "FAIL: could not compile the decoded region with LLVM ORC\n");
        rxvm_jit_dispose(&program);
        return 1;
    }

    const bool regular_exits = check_regular_exits(program);
    rxvm_jit_dispose(&program);
    if (!regular_exits || program.owner || program.entry) {
        std::fprintf(stderr, "FAIL: regular exits or disposal\n");
        return 1;
    }

    auto limit_region = region;
    limit_region.limit = INT64_MAX;
    if (!rxvm_jit_compile(&limit_region, &program) || !program.entry) {
        std::fprintf(stderr, "FAIL: could not compile an independent decoded limit\n");
        rxvm_jit_dispose(&program);
        return 1;
    }

    Poll poll{0};
    const ExpectedExit later_overflow{
        "overflow after a prior write", INT64_MAX - 5, 0,
        RXVM_JIT_EXIT_GUARD, 100, INT64_MAX - 2, 1
    };
    const bool overflow_exit = check_exit(program, later_overflow, poll);
    rxvm_jit_dispose(&program);
    if (!overflow_exit) {
        return 1;
    }

    auto invalid = region;
    invalid.step = 0;
    if (rxvm_jit_compile(&invalid, &program) || program.owner || program.entry) {
        std::fprintf(stderr, "FAIL: invalid descriptor installed executable code\n");
        rxvm_jit_dispose(&program);
        return 1;
    }
    rxvm_jit_region prefix{};
    prefix.kind = RXVM_JIT_ATTRIBUTE_PREFIX;
    prefix.header_pc = 100;
    prefix.branch_pc = 104;
    prefix.attribute_pc = 107;
    prefix.exit_pc = 112;
    prefix.latch_pc = 280;
    prefix.taken_pc = 300;
    prefix.offset = 2;
    if (!rxvm_jit_compile(&prefix, &program) || !program.entry) {
        std::fprintf(stderr, "FAIL: could not compile a counted attribute prefix\n");
        rxvm_jit_dispose(&program);
        return 1;
    }
    const bool attribute_exits = check_attribute_prefix(program);
    rxvm_jit_dispose(&program);
    if (!attribute_exits || !check_method_trace()) {
        return 1;
    }

    std::puts("PASS: native exits, canonical polling, live attributes, method state and disposal");
    return 0;
}

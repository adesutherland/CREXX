#include "rxvm_jit_region.h"

#include <algorithm>
#include <array>
#include <cinttypes>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>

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

struct BindingSnapshot {
    size_t pc;
    void *first;
    void *second;
    int64_t attribute;
    int64_t copied;
    int64_t base;
};

struct BindingPoll {
    const BindingSnapshot *snapshots;
    size_t count;
    void *const *locals;
    const MethodCell &attribute;
    const MethodCell &copied;
    const MethodCell &base;
    size_t stop_pc;
    size_t deferred_polls;
    size_t visits = 0;
    bool exact = true;
};

int poll_bindings(void *opaque, size_t pc) {
    auto &poll = *static_cast<BindingPoll *>(opaque);
    if (poll.visits == poll.count) {
        poll.exact = false;
        return 1;
    }
    const auto &logical = poll.snapshots[poll.visits++];
    // This observation is test-only. A real poll reads only the pending
    // word and the interpreter sees the materialized frame after the exit.
    const auto &physical = poll.visits <= poll.deferred_polls ? poll.snapshots[0] : logical;
    poll.exact &= pc == logical.pc && poll.locals[1] == physical.first &&
                  poll.locals[2] == physical.second && poll.attribute.integer == logical.attribute &&
                  poll.copied.integer == logical.copied && poll.base.integer == logical.base;
    return pc == poll.stop_pc;
}

struct BindingExit {
    const char *name;
    size_t stop_pc;
    bool overflow, cold;
    uint32_t outcome;
    size_t pc;
    uint32_t completed;
};

bool check_binding_exit(const rxvm_jit_program &program, bool deferred, const BindingExit &expected) {
    const int64_t initial = expected.overflow ? INT64_MAX - 2 : 17;
    constexpr int64_t copied_initial = -88;
    constexpr int64_t base_initial = 45;
    constexpr int64_t alias_initial = 71;
    MethodCell receiver{0}, first_base{base_initial}, second_base{53}, step{5},
        condition{expected.cold ? 1 : 0}, entry_alias{alias_initial},
        attribute{initial}, copied{copied_initial};
    const std::array<void *, 5> base{&receiver, &first_base, &second_base, &step, &condition};
    auto locals = base;
    locals[1] = &entry_alias;
    void *attributes[] = {&attribute, &copied};

    const int64_t advanced = expected.overflow ? initial : 22;
    const BindingSnapshot snapshots[] = {
        {200, &entry_alias, &second_base, initial, copied_initial, base_initial},
        {204, &attribute, &second_base, initial, copied_initial, base_initial},
        {208, &attribute, &attribute, initial, copied_initial, base_initial},
        {212, &attribute, &attribute, advanced, copied_initial, base_initial},
        {216, &attribute, &attribute, advanced, advanced, base_initial},
        {222, &attribute, &attribute, advanced, advanced, base_initial},
        {225, &first_base, &second_base, advanced, advanced, base_initial},
        {228, &first_base, &second_base, advanced, advanced, 31},
    };
    BindingPoll poll{snapshots, 7, locals.data(), attribute, copied, first_base,
                     expected.stop_pc, deferred ? 7u : 0u};
    rxvm_jit_state state{};
    state.locals = locals.data();
    state.base_locals = base.data();
    state.attributes = attributes;
    state.completed = UINT32_MAX;
    state.exit_pc = SIZE_MAX;
    state.iterations = UINT64_MAX;

    const auto outcome = program.entry(&state, poll_bindings, &poll);
    const auto &snapshot = snapshots[expected.completed];
    const size_t expected_visits = expected.completed + (expected.outcome != RXVM_JIT_EXIT_RESUME);
    if (!poll.exact || poll.visits != expected_visits || outcome != expected.outcome ||
        state.exit_pc != expected.pc || state.completed != expected.completed || state.iterations != 0 ||
        locals[1] != snapshot.first || locals[2] != snapshot.second ||
        attribute.integer != snapshot.attribute || copied.integer != snapshot.copied ||
        first_base.integer != snapshot.base || second_base.integer != 53 ||
        entry_alias.integer != alias_initial) {
        std::fprintf(stderr, "FAIL: %s (deferred=%d snapshots=%d visits=%zu outcome=%" PRIu32
                             " pc=%zu completed=%" PRIu32 ")\n",
                     expected.name, deferred, poll.exact, poll.visits, outcome,
                     state.exit_pc, state.completed);
        return false;
    }
    return true;
}

bool check_method_bindings() {
    rxvm_jit_method method{};
    method.count = 7;
    method.receiver_reg = 0;
    method.max_attr = 2;
    method.max_reg = 4;
    method.int_offset = offsetof(MethodCell, integer);
    method.reference_payload_offset = offsetof(MethodCell, reference_payload);
    method.native_ops_offset = offsetof(MethodCell, native_ops);
    method.test_poll = 1;
    method.ops[0] = {RXVM_JIT_M_LINKATTR, 200, 1, 0, 0, 1};
    method.ops[1] = {RXVM_JIT_M_LINKATTR, 204, 2, 0, 0, 1};
    method.ops[2] = {RXVM_JIT_M_ADD, 208, 1, 2, 3, 0};
    method.ops[3] = {RXVM_JIT_M_SETATTR, 212, 0, 2, 0, 2};
    method.ops[4] = {RXVM_JIT_M_BRFALSE, 216, 4, 222, 219, 0};
    method.ops[5] = {RXVM_JIT_M_UNLINK2, 222, 1, 2, 0, 0};
    method.ops[6] = {RXVM_JIT_M_LOAD, 225, 1, 0, 0, 31};
    rxvm_jit_region region{};
    region.kind = RXVM_JIT_METHOD_TRACE;
    region.method = &method;
    region.header_pc = 200;
    region.exit_pc = 228;
    rxvm_jit_program program{};
    if (!rxvm_jit_compile(&region, &program) || !program.entry) {
        std::fprintf(stderr, "FAIL: could not compile method binding snapshots\n");
        rxvm_jit_dispose(&program);
        return false;
    }

    const char *setting = std::getenv("CREXX_RXVM_JIT_PRIVATE_TEMP");
    const bool deferred = setting && std::strcmp(setting, "1") == 0;
    bool passed = true;
    for (uint32_t i = 0; i < method.count; ++i) {
        const size_t pc = method.ops[i].pc;
        passed = check_binding_exit(program, deferred,
            {"interrupt at original boundary", pc, false, false, RXVM_JIT_EXIT_INTERRUPT, pc, i}) && passed;
    }
    constexpr BindingExit exits[] = {
        {"normal return restores both base bindings", 0, false, false, RXVM_JIT_EXIT_RESUME, 228, 7},
        {"cold BRF materializes both live aliases", 0, false, true, RXVM_JIT_EXIT_RESUME, 219, 5},
        {"overflow materializes earlier aliases", 0, true, false, RXVM_JIT_EXIT_GUARD, 208, 2},
    };
    for (const auto &expected : exits) {
        passed = check_binding_exit(program, deferred, expected) && passed;
    }
    rxvm_jit_dispose(&program);
    return passed;
}

enum class SideFault { none, reference, missing_store, missing_link, native_payload };

struct SideExit {
    const char *name;
    bool hot;
    SideFault fault;
    bool interrupt;
    uint32_t outcome;
    size_t pc;
    uint32_t operations;
};

bool check_side_exit(const rxvm_jit_program &program, bool deferred, const SideExit &expected) {
    MethodCell receiver{0}, first_base{45}, scratch{-2}, condition{expected.hot ? 0 : 1},
        last{-9}, entry_alias{71}, attribute{17}, copied{-88}, linked{39};
    const std::array<void *, 5> base{&receiver, &first_base, &scratch, &condition, &last};
    auto locals = base;
    locals[1] = &entry_alias;
    void *attributes[] = {&attribute, &copied, &linked};
    if (expected.fault == SideFault::reference) scratch.reference_payload = &receiver;
    if (expected.fault == SideFault::missing_store) attributes[1] = nullptr;
    if (expected.fault == SideFault::missing_link) attributes[2] = nullptr;
    if (expected.fault == SideFault::native_payload) last.native_ops = &receiver;

    const BindingSnapshot hot[] = {
        {400, &entry_alias, &scratch, 17, -88, -2},
        {404, &attribute, &scratch, 17, -88, -2},
        {435, &attribute, &scratch, 17, -88, -2},
        {437, &first_base, &scratch, 17, -88, -2},
        {440, &first_base, &scratch, 17, -88, 79},
    };
    const BindingSnapshot side[] = {
        {400, &entry_alias, &scratch, 17, -88, -2},
        {404, &attribute, &scratch, 17, -88, -2},
        {407, &attribute, &scratch, 17, -88, -2},
        {410, &attribute, &scratch, 17, -88, 41},
        {414, &attribute, &scratch, 17, 17, 41},
        {418, &attribute, &linked, 17, 17, 41},
        {421, &attribute, &linked, 17, 17, 41},
    };
    const auto *snapshots = expected.hot ? hot : side;
    const size_t retired_callbacks = expected.hot ? 4 : 2 + expected.operations;
    const size_t expected_polls = retired_callbacks + (expected.outcome != RXVM_JIT_EXIT_RESUME);
    const uint32_t completed = expected.hot ? 4 : 4 + expected.operations;
    BindingPoll poll{snapshots, expected.hot ? 4u : 6u, locals.data(), attribute, copied,
                     scratch, expected.interrupt ? expected.pc : 0, deferred ? (expected.hot ? 4u : 2u) : 0u};
    rxvm_jit_state state{};
    state.locals = locals.data();
    state.base_locals = base.data();
    state.attributes = attributes;
    state.completed = UINT32_MAX;
    state.exit_pc = SIZE_MAX;
    state.iterations = UINT64_MAX;

    const auto outcome = program.entry(&state, poll_bindings, &poll);
    const auto &snapshot = snapshots[retired_callbacks];
    if (!poll.exact || poll.visits != expected_polls || outcome != expected.outcome ||
        state.exit_pc != expected.pc || state.completed != completed || state.iterations != 0 ||
        locals[1] != snapshot.first || locals[2] != snapshot.second ||
        attribute.integer != snapshot.attribute || copied.integer != snapshot.copied ||
        scratch.integer != snapshot.base || (last.integer != (expected.operations == 4 && !expected.hot ? 89 : -9)) ||
        scratch.reference_payload != (expected.fault == SideFault::reference ? &receiver : nullptr) ||
        last.native_ops != (expected.fault == SideFault::native_payload ? &receiver : nullptr) ||
        entry_alias.integer != 71 || linked.integer != 39) {
        std::fprintf(stderr, "FAIL: %s (deferred=%d snapshots=%d visits=%zu outcome=%" PRIu32
                             " pc=%zu completed=%" PRIu32 ")\n",
                     expected.name, deferred, poll.exact, poll.visits, outcome,
                     state.exit_pc, state.completed);
        return false;
    }
    return true;
}

bool check_method_side() {
    rxvm_jit_method method{};
    method.count = 4;
    method.receiver_reg = 0;
    method.max_attr = 3;
    method.max_reg = 4;
    method.int_offset = offsetof(MethodCell, integer);
    method.reference_payload_offset = offsetof(MethodCell, reference_payload);
    method.native_ops_offset = offsetof(MethodCell, native_ops);
    method.test_poll = 1;
    method.ops[0] = {RXVM_JIT_M_LINKATTR, 400, 1, 0, 0, 1};
    method.ops[1] = {RXVM_JIT_M_BRFALSE, 404, 3, 435, 407, 0};
    method.ops[2] = {RXVM_JIT_M_UNLINK, 435, 1, 0, 0, 0};
    method.ops[3] = {RXVM_JIT_M_LOAD, 437, 2, 0, 0, 79};
    method.side_branch = 1;
    method.side_count = 4;
    method.side_resume_pc = 421;
    method.side_ops[0] = {RXVM_JIT_M_LOAD, 407, 2, 0, 0, 41};
    method.side_ops[1] = {RXVM_JIT_M_SETATTR, 410, 0, 1, 0, 2};
    method.side_ops[2] = {RXVM_JIT_M_LINKATTR, 414, 2, 0, 0, 3};
    method.side_ops[3] = {RXVM_JIT_M_LOAD, 418, 4, 0, 0, 89};
    rxvm_jit_region region{};
    region.kind = RXVM_JIT_METHOD_TRACE;
    region.method = &method;
    region.header_pc = 400;
    region.exit_pc = 440;
    rxvm_jit_program program{};
    if (!rxvm_jit_compile(&region, &program) || !program.entry) {
        std::fprintf(stderr, "FAIL: could not compile the method side path\n");
        rxvm_jit_dispose(&program);
        return false;
    }

    const char *setting = std::getenv("CREXX_RXVM_JIT_PRIVATE_TEMP");
    const bool deferred = setting && std::strcmp(setting, "1") == 0;
    constexpr SideExit exits[] = {
        {"opposite hot branch", true, SideFault::none, false, RXVM_JIT_EXIT_RESUME, 440, 4},
        {"side continuation", false, SideFault::none, false, RXVM_JIT_EXIT_RESUME, 421, 4},
        {"side LOAD owning reference", false, SideFault::reference, false, RXVM_JIT_EXIT_GUARD, 407, 0},
        {"side SETATTR missing cell", false, SideFault::missing_store, false, RXVM_JIT_EXIT_GUARD, 410, 1},
        {"side LINKATTR missing cell", false, SideFault::missing_link, false, RXVM_JIT_EXIT_GUARD, 414, 2},
        {"side LOAD owning native payload", false, SideFault::native_payload, false, RXVM_JIT_EXIT_GUARD, 418, 3},
    };
    bool passed = true;
    for (const auto &expected : exits) {
        passed = check_side_exit(program, deferred, expected) && passed;
    }
    for (uint32_t i = 0; i < method.side_count; ++i) {
        passed = check_side_exit(program, deferred,
            {"interrupt before side opcode", false, SideFault::none, true,
             RXVM_JIT_EXIT_INTERRUPT, method.side_ops[i].pc, i}) && passed;
    }
    rxvm_jit_dispose(&program);

    method.side_ops[2].opcode = RXVM_JIT_M_LOAD;
    if (rxvm_jit_compile(&region, &program) || program.entry || program.owner) {
        std::fprintf(stderr, "FAIL: accepted an unsupported side descriptor\n");
        rxvm_jit_dispose(&program);
        return false;
    }
    return passed;
}

struct CallerCell {
    int64_t integer;
    const void *reference_payload = nullptr;
    const void *native_ops = nullptr;
    size_t attribute_count = 0;
    void **attributes = nullptr;
};

bool check_caller_loop() {
    const rxvm_jit_caller caller{
        /* call_pc, count_pc, loop_head_pc */ 120, 127, 100,
        /* result_reg, count_reg, max_reg */ 1, 2, 6,
        /* count_step */ 3,
        offsetof(CallerCell, integer), offsetof(CallerCell, reference_payload),
        offsetof(CallerCell, native_ops), offsetof(CallerCell, attribute_count),
        offsetof(CallerCell, attributes), 1
    };
    rxvm_jit_region region{};
    region.kind = RXVM_JIT_CALLER_LOOP;
    region.caller = &caller;
    region.header_pc = 124;
    region.latch_pc = 131;
    region.branch_pc = 104;
    region.attribute_pc = 107;
    region.exit_pc = 112;
    region.taken_pc = 134;
    region.iv_reg = 3;
    region.bound_reg = 4;
    region.condition_reg = 5;
    region.object_reg = 0;
    region.destination_reg = 6;
    rxvm_jit_program program{};
    if (!rxvm_jit_compile(&region, &program) || !program.entry) {
        std::fprintf(stderr, "FAIL: could not compile caller continuation\n");
        rxvm_jit_dispose(&program);
        return false;
    }

    struct Case {
        const char *name;
        int64_t flag, initial_count, initial_iv, bound;
        size_t attribute_count, stop_pc;
        bool alias_count_to_iv;
        uint32_t outcome;
        size_t exit_pc;
        uint32_t completed;
        int64_t count, iv, condition;
        size_t selected_index;  // zero means no attribute binding
    };
    constexpr Case cases[] = {
        {"zero result skips IADD", 0, 10, 1, 3, 3, 0, false,
         RXVM_JIT_EXIT_RESUME, 112, 5, 10, 2, 0, 2},
        {"nonzero result increments", -1, 10, 1, 3, 3, 0, false,
         RXVM_JIT_EXIT_RESUME, 112, 6, 13, 2, 0, 2},
        {"equal bound stays in loop", 1, 10, 2, 3, 3, 0, false,
         RXVM_JIT_EXIT_RESUME, 112, 6, 13, 3, 0, 3},
        {"past bound skips MINLINK", 1, 10, 3, 3, 3, 0, false,
         RXVM_JIT_EXIT_RESUME, 134, 5, 13, 4, 1, 0},
        {"zero result and loop exit", 0, 10, 3, 3, 3, 0, false,
         RXVM_JIT_EXIT_RESUME, 134, 4, 10, 4, 1, 0},
        {"attribute growth guard", 1, 10, 1, 3, 1, 0, false,
         RXVM_JIT_EXIT_GUARD, 107, 5, 13, 2, 0, 0},
        {"counter overflow guard", 1, INT64_MAX - 1, 1, 3, 3, 0, false,
         RXVM_JIT_EXIT_GUARD, 127, 1, INT64_MAX - 1, 1, -7, 0},
        {"BCTP overflow after count", 1, 10, INT64_MAX, INT64_MAX, 3, 0, false,
         RXVM_JIT_EXIT_GUARD, 131, 2, 13, INT64_MAX, -7, 0},
        {"pending at caller latch", 1, 10, 1, 3, 3, 131, false,
         RXVM_JIT_EXIT_INTERRUPT, 131, 2, 13, 1, -7, 0},
        {"pending at loop header", 1, 10, 1, 3, 3, 100, false,
         RXVM_JIT_EXIT_INTERRUPT, 100, 3, 13, 2, -7, 0},
        {"pending before MINLINK", 1, 10, 1, 3, 3, 107, false,
         RXVM_JIT_EXIT_INTERRUPT, 107, 5, 13, 2, 0, 0},
        {"count and index share live cell", 1, 10, 1, 5, 5, 0, true,
         RXVM_JIT_EXIT_RESUME, 112, 6, 5, 5, 0, 5},
    };
    bool passed = true;
    for (const auto &test : cases) {
        CallerCell children[] = {{25}, {26}, {27}, {28}, {29}};
        void *attributes[] = {&children[0], &children[1], &children[2], &children[3], &children[4]};
        CallerCell object{0, nullptr, nullptr, test.attribute_count, attributes};
        CallerCell flag{test.flag}, counter{test.initial_count}, index{test.initial_iv},
            bound{test.bound}, condition{-7}, destination{-48};
        auto *live_count = test.alias_count_to_iv ? &index : &counter;
        void *locals[] = {&object, &flag, live_count, &index, &bound, &condition, &destination};
        rxvm_jit_state state{};
        state.locals = locals;
        state.completed = UINT32_MAX;
        state.exit_pc = SIZE_MAX;
        state.iterations = UINT64_MAX;

        Poll poll{test.stop_pc};
        const uint32_t outcome = program.entry(&state, poll_opcode, &poll);
        auto *selected = test.selected_index ? attributes[test.selected_index - 1] : &destination;
        const std::array<size_t, 6> nonzero{124, 127, 131, 100, 104, 107};
        const std::array<size_t, 5> zero{124, 131, 100, 104, 107};
        const size_t visits = test.completed + (test.outcome != RXVM_JIT_EXIT_RESUME);
        const size_t *order = test.flag ? nonzero.data() : zero.data();
        if (outcome != test.outcome || state.exit_pc != test.exit_pc ||
            state.completed != test.completed || state.iterations != 0 ||
            live_count->integer != test.count || index.integer != test.iv ||
            condition.integer != test.condition || locals[6] != selected ||
            (test.alias_count_to_iv && counter.integer != test.initial_count) ||
            destination.integer != -48 || poll.size != visits ||
            !std::equal(poll.observed.begin(), poll.observed.begin() + visits, order)) {
            std::fprintf(stderr, "FAIL: caller %s (outcome=%" PRIu32 " pc=%zu operations=%" PRIu32
                                 " count=%" PRId64 " index=%" PRId64 ")\n",
                         test.name, outcome, state.exit_pc, state.completed,
                         live_count->integer, index.integer);
            passed = false;
        }
    }
    rxvm_jit_dispose(&program);
    return passed;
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
    if (!attribute_exits || !check_method_trace() || !check_method_bindings() || !check_method_side() ||
        !check_caller_loop()) {
        return 1;
    }

    std::puts("PASS: native exits, canonical polling, live attributes, method state and disposal");
    return 0;
}

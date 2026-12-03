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
    rxvm_jit_state state{expected.initial_iv, UINT64_MAX, SIZE_MAX};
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

    rxvm_jit_state state{1, UINT64_MAX, SIZE_MAX};
    if (program.entry(&state, nullptr, nullptr) != RXVM_JIT_EXIT_GUARD ||
        state.iv != 1 || state.iterations != 0 || state.exit_pc != 100) {
        std::fprintf(stderr, "FAIL: missing poll did not decline at the original header\n");
        return false;
    }
    return true;
}

} // namespace

int main() {
    rxvm_jit_program program{};
    // Deliberately use different literals from the RXBIN integration fixture.
    const rxvm_jit_region region{100, 104, 108, 111, 115, 3, 3, 10, 21};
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
    std::puts("PASS: native exits, canonical polling, guard state and disposal");
    return 0;
}

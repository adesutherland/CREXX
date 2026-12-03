#include "async_signal.h"
#include "rxsignal.h"

#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

static void fail_gate(const char *message)
{
    fprintf(stderr, "FAIL: asynchronous signal test gate: %s\n", message);
    exit(EXIT_FAILURE);
}

void rxvm_jit_async_test_gate(volatile sig_atomic_t *pending, size_t pc,
                             int native)
{
    static int initialized;
    static int ready_fd = -1;
    static size_t target_pc;
    static unsigned int visits;
    static int target_native;
    static int both_signals;

    if (!initialized) {
        const char *config = getenv("CREXX_RXVM_JIT_ASYNC_GATE");
        initialized = 1;
        if (config) {
            int consumed = 0;
            if (sscanf(config, "%d:%zu:%u:%d%n", &ready_fd, &target_pc,
                       &visits, &target_native, &consumed) != 4 ||
                (config[consumed] && strcmp(config + consumed, ":both") != 0) ||
                ready_fd < 3 || visits == 0 ||
                (target_native != 0 && target_native != 1)) {
                fail_gate("invalid rendezvous configuration");
            }
            both_signals = config[consumed] != 0;
        }
    }

    if (ready_fd < 0 || pc != target_pc || native != target_native || --visits != 0) {
        return;
    }

    sig_atomic_t expected = rxsignal_mask(RXSIGNAL_POSIX_USR1);
    if (both_signals) expected |= rxsignal_mask(RXSIGNAL_POSIX_USR2);
    if (__atomic_load_n(pending, __ATOMIC_ACQUIRE) & expected) {
        fail_gate("signal was already pending before sender notification");
    }

    /* The external parent may send as soon as it reads this byte. Wait for
     * RXVM's real OS signal handler to publish the pending bit. */
    ssize_t written;
    do {
        written = write(ready_fd, "R", 1);
    } while (written < 0 && errno == EINTR);
    if (written != 1) fail_gate("cannot notify sender");
    close(ready_fd);
    ready_fd = -1;

    struct timespec start;
    if (clock_gettime(CLOCK_MONOTONIC, &start) != 0) fail_gate("cannot read clock");
    const struct timespec pause = {0, 1000000};
    while ((__atomic_load_n(pending, __ATOMIC_ACQUIRE) & expected) != expected) {
        struct timespec now;
        if (clock_gettime(CLOCK_MONOTONIC, &now) != 0)
            fail_gate("cannot read clock");
        if (now.tv_sec - start.tv_sec >= 10)
            fail_gate("external signals did not become pending");
        if (nanosleep(&pause, NULL) < 0 && errno != EINTR)
            fail_gate("cannot wait for sender");
    }
}

#ifndef RXVM_JIT_TEST_ASYNC_SIGNAL_H
#define RXVM_JIT_TEST_ASYNC_SIGNAL_H

#include <signal.h>
#include <stddef.h>

/* Test executable only. Rendezvous without setting or clearing a signal. */
void rxvm_jit_async_test_gate(volatile sig_atomic_t *pending, size_t pc,
                             int native);

#endif

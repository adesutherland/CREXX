/* cREXX License (MIT). Portable C99 intra-context cooperative frame fibers (rxfiber). */
#ifndef CREXX_RXVMFIBER_H
#define CREXX_RXVMFIBER_H

#include <stddef.h>
#include <stdint.h>
#include "../platform/rxinteger.h"

struct rxvm_context;
struct stack_frame;
struct proc_runtime;
struct value;

enum {
    RXVM_FIBER_OK = 0,
    RXVM_FIBER_TIMEOUT = 1,
    RXVM_FIBER_ERR_C_PINNED = -1,
    RXVM_FIBER_ERR_INVALID_MODE = -2,
    RXVM_FIBER_ERR_NO_CALLER = -3,
    RXVM_FIBER_ERR_NO_MEMORY = -4
};

enum {
    RXVM_FIBER_FORK_REPLY_PARENT_FIRST = 0,
    RXVM_FIBER_FORK_REPLY_CHILD_FIRST = 1
};

typedef void (*rxvm_fiber_frame_visitor)(struct stack_frame *frame, void *userdata);

/* Fork via REPLY frame split (FIBERFORK_REG_REG_INT_REG, RRIR).
 * On success returns 0 and updates *io_frame / *out_next_pc_index to the next
 * executing fiber (either parent caller or detached child according to mode).
 * On failure returns a RXSIGNAL_* code (> 0) with *out_error_msg populated and
 * writes a negative RXVM_FIBER_ERR_* status into status_reg. */
int rxvm_fiber_fork_reply(struct rxvm_context *context,
                          struct stack_frame **io_frame,
                          size_t child_next_pc_index,
                          size_t status_reg_idx,
                          size_t child_id_reg_idx,
                          rxinteger mode,
                          struct value *payload_val,
                          size_t *out_next_pc_index,
                          const char **out_error_msg);

/* Fork via async procedure spawn (FIBERFORK_REG_REG_PROC_REG, RRPR).
 * Allocates an independent child fiber rooted at entry_proc(payload) and
 * queues it runnable in FIFO order while continuing the caller fiber. */
int rxvm_fiber_fork_spawn(struct rxvm_context *context,
                          struct stack_frame *caller_frame,
                          struct proc_runtime *entry_proc,
                          const struct value *payload_val,
                          struct value *status_reg,
                          struct value *child_id_reg,
                          const char **out_error_msg);

/* Park active fiber on wake_tag (> 0) and/or timeout_us (> 0) (FIBERPARK_REG_REG_REG, RRR).
 * Selects the next runnable fiber (draining expired deadlines or sleeping briefly
 * when timed/external CHAN* waits are pending). Raises catchable RXSIGNAL_FAILURE
 * deadlock immediately if runnable == 0 && timed_waiters == 0 && external_waits == 0. */
int rxvm_fiber_park(struct rxvm_context *context,
                    struct stack_frame **io_frame,
                    size_t resume_pc_index,
                    size_t status_reg_idx,
                    rxinteger wake_tag,
                    rxinteger timeout_us,
                    size_t *out_next_pc_index,
                    const char **out_error_msg);

/* Wake any fibers parked on wake_tag (when wake_tag != 0) and rotate the
 * active fiber to the tail of the FIFO runnable queue (FIBERYIELD_REG_REG, RR). */
int rxvm_fiber_yield(struct rxvm_context *context,
                     struct stack_frame **io_frame,
                     size_t resume_pc_index,
                     struct value *status_reg,
                     rxinteger wake_tag,
                     size_t *out_next_pc_index,
                     const char **out_error_msg);

/* Called when a root stack_frame (frame->parent == NULL) executes RET*.
 * Returns 1 if another fiber has been scheduled into *out_next_frame and
 * *out_next_pc_index (or *out_deadlock_signal != 0 on deadlock), or 0 when
 * all fibers have completed and *io_rc holds the final program return code. */
int rxvm_fiber_on_root_return(struct rxvm_context *context,
                              struct stack_frame *returning_root_frame,
                              int frame_rc,
                              int *io_rc,
                              struct stack_frame **out_next_frame,
                              size_t *out_next_pc_index,
                              int *out_deadlock_signal,
                              const char **out_error_msg);

/* Returns non-zero if the currently active fiber is a spawned/detached child
 * fiber (so its root frame owns heap-cloned arguments). */
int rxvm_fiber_active_is_child(const struct rxvm_context *context);

/* Visit every stack_frame chain of non-active (RUNNABLE or PARKED) fibers for
 * exact _rxroots.collect_handles root enumeration. */
void rxvm_fiber_scan_frames(const struct rxvm_context *context,
                            rxvm_fiber_frame_visitor visitor,
                            void *userdata);

/* Release all remaining RUNNABLE/PARKED fiber frame chains and free the table
 * when the owning outer VM execution finishes or exits. */
void rxvm_fiber_cleanup_execution(struct rxvm_context *context);

#endif

#ifndef BOUNCE_KERNEL_H
#define BOUNCE_KERNEL_H

#include <stdint.h>

enum {
    BOUNCE_BALLS = 100,
    BOUNCE_STEPS = 50,
    BOUNCE_FIELDS = 4,
    BOUNCE_STATE_FIELDS = BOUNCE_BALLS * BOUNCE_FIELDS,
    BOUNCE_HEADER_FIELDS = 2,
    BOUNCE_RESULT_FIELDS = BOUNCE_HEADER_FIELDS + BOUNCE_STATE_FIELDS + BOUNCE_STEPS
};

typedef int64_t (*bounce_kernel_fn)(int64_t *state, int64_t *step_counts);

int64_t bounce_kernel(int64_t *state, int64_t *step_counts);

#endif

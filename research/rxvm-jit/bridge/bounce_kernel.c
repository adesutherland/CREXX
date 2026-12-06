#include "bounce_kernel.h"

static inline int64_t magnitude(int64_t value)
{
    return value < 0 ? -value : value;
}

/* The bridge validates the bounded state before calling this entry point. */
int64_t bounce_kernel(int64_t *state, int64_t *step_counts)
{
    int64_t total = 0;
    for (int step = 0; step < BOUNCE_STEPS; ++step) {
        int64_t count = 0;
        for (int i = 0; i < BOUNCE_STATE_FIELDS; i += BOUNCE_FIELDS) {
            int64_t dx = state[i + 2];
            int64_t dy = state[i + 3];
            int64_t x = state[i] + dx;
            int64_t y = state[i + 1] + dy;
            int bounced = 0;

            if (x > 500) {
                x = 500;
                dx = -magnitude(dx);
                bounced = 1;
            }
            if (x < 0) {
                x = 0;
                dx = magnitude(dx);
                bounced = 1;
            }
            if (y > 500) {
                y = 500;
                dy = -magnitude(dy);
                bounced = 1;
            }
            if (y < 0) {
                y = 0;
                dy = magnitude(dy);
                bounced = 1;
            }

            state[i] = x;
            state[i + 1] = y;
            state[i + 2] = dx;
            state[i + 3] = dy;
            count += bounced;
        }
        step_counts[step] = count;
        total += count;
    }
    return total;
}

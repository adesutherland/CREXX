/* Ball step from CREXX tests/benchmarks/awfy_bounce.crexx.
 * Derived from the SOM benchmark suite under the MIT license.
 */
#include "kernels.h"

void bounce_kernel(int64_t count, int64_t state[5]) {
    int64_t x = state[0];
    int64_t y = state[1];
    int64_t vx = state[2];
    int64_t vy = state[3];
    int64_t bounces = 0;

    for (int64_t step = 0; step < count; ++step) {
        int bounced = 0;
        x += vx;
        y += vy;
        if (x > 500) {
            x = 500;
            vx = -vx;
            bounced = 1;
        }
        if (x < 0) {
            x = 0;
            vx = -vx;
            bounced = 1;
        }
        if (y > 500) {
            y = 500;
            vy = -vy;
            bounced = 1;
        }
        if (y < 0) {
            y = 0;
            vy = -vy;
            bounced = 1;
        }
        bounces += bounced;
    }
    state[0] = x;
    state[1] = y;
    state[2] = vx;
    state[3] = vy;
    state[4] = bounces;
}

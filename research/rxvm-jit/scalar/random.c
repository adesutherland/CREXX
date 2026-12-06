/* Seed recurrence from CREXX tests/benchmarks/awfy_bounce.crexx.
 * Derived from the SOM benchmark suite under the MIT license.
 */
#include "kernels.h"

void random_kernel(int64_t count, int64_t state[5]) {
    uint64_t seed = (uint64_t)state[0];
    int64_t checksum = 0;
    for (int64_t i = 0; i < count; ++i) {
        seed = (seed * 1309 + 13849) % 65536;
        checksum += (int64_t)seed;
    }
    state[0] = (int64_t)seed;
    state[1] = checksum;
}

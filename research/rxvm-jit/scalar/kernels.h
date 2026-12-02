#ifndef LOOP_KERNELS_H
#define LOOP_KERNELS_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Validated inputs only. count=0..20000000.
 * Random state: initial seed=0..1000000; writes seed and checksum.
 * Bounce state: x,y=0..500; vx,vy=-150..149; writes x,y,vx,vy,bounces.
 * Each result count/checksum starts from zero. Only listed words are used.
 */
typedef void (*LoopKernel)(int64_t count, int64_t state[5]);
void random_kernel(int64_t count, int64_t state[5]);
void bounce_kernel(int64_t count, int64_t state[5]);

#ifdef __cplusplus
}
#endif

#endif

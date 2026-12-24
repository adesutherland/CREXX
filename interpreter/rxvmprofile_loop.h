/* Selected natural-loop census in the loaded module's canonical word coordinates. */
#ifndef CREXX_RXVMPROFILE_LOOP_H
#define CREXX_RXVMPROFILE_LOOP_H

#include <stddef.h>
#include <stdint.h>
#include <stdio.h>

struct proc_runtime;
struct rxvm_profile_state;
typedef struct rxvm_loop_owner {
    struct rxvm_profile_state *profile;
    int *clock_open;
    unsigned char *map;
    const char *name, *status;
    size_t base, extent, header;
    unsigned int stride, random;
    uint64_t entries, side_entries, backedges, exits, returns, unwinds;
    uint64_t instructions, cycle_instructions, sample_cycles, cycle_ns;
    uint64_t sample_exits, exit_ns, clock_pairs, clock_pair_ns, suppressed;
} rxvm_loop_owner;

typedef struct rxvm_loop_frame {
    uint64_t cycle_work, since;
    unsigned char inside, from_header, latch, sampling;
} rxvm_loop_frame;

void rxvm_loop_prepare(rxvm_loop_owner *, const struct proc_runtime *, const char *name,
                       struct rxvm_profile_state *, int *clock_open);
void rxvm_loop_visit(rxvm_loop_owner *, rxvm_loop_frame *, size_t index);
void rxvm_loop_close(rxvm_loop_owner *, rxvm_loop_frame *, int completed);
void rxvm_loop_report(const rxvm_loop_owner *, FILE *);
void rxvm_loop_free(rxvm_loop_owner *);
#endif

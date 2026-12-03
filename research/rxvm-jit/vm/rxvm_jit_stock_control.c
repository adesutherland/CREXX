#include "rxvm_jit_sites.h"

/* Resolve the dormant decoder's interpreter hook. This executable links the
 * stock switch owner, which cannot enter or install a compiled region. */
rxvm_jit_general_helper rxvm_jit_general_helper_for(int opcode, int small_itos) {
    (void)opcode;
    (void)small_itos;
    return NULL;
}

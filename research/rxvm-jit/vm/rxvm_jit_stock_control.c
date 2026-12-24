#include "rxvm_jit_sites.h"

/* Resolve the dormant decoder's interpreter hook. This executable links the
 * stock switch owner, which cannot enter or install a compiled region. */
rxvm_jit_general_helper rxvm_jit_general_helper_for(int opcode, rxvm_jit_itos_mode itos_mode, int fast_stoi) {
    (void)opcode;
    (void)itos_mode;
    (void)fast_stoi;
    return NULL;
}

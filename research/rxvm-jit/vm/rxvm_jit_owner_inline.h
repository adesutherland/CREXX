/* Private to one compiled group and its execution. These are operand maps
 * for the statically cloned CFGs. No row is an RXVM or native call frame. */
#ifndef RXVM_JIT_OWNER_INLINE_H
#define RXVM_JIT_OWNER_INLINE_H
#include "../../../interpreter/rxvalue.h"

enum { RXVM_JIT_OWNER_EDGES = 3, RXVM_JIT_INLINE_REGISTERS = 64 };

typedef struct rxvm_jit_inline_counts {
    uint64_t entered, returned, materialized, complete_chain;
} rxvm_jit_inline_counts;

typedef struct rxvm_jit_inline_slots {
    value *base[RXVM_JIT_INLINE_REGISTERS], *locals[RXVM_JIT_INLINE_REGISTERS];
    uint32_t identities[RXVM_JIT_INLINE_REGISTERS];
    numeric_context numeric;
    void *target;
    value *result;
    unsigned char lifetime;
} rxvm_jit_inline_slots;

typedef struct rxvm_jit_owner_inline {
    size_t members[RXVM_JIT_OWNER_EDGES + 1], calls[RXVM_JIT_OWNER_EDGES], arity[RXVM_JIT_OWNER_EDGES];
    rxvm_jit_inline_counts counts[RXVM_JIT_OWNER_EDGES];
    rxvm_jit_inline_slots slots[RXVM_JIT_OWNER_EDGES];
    value *owned;
    size_t owned_count, entry_count;
    void (*dispose)(struct rxvm_jit_owner_inline *);
    void *anchor;
    unsigned depth, reached;
} rxvm_jit_owner_inline;
#endif

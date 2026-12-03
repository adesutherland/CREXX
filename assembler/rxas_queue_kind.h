/* cREXX License (MIT). Shared queue identities and local-window bounds. */
#ifndef CREXX_RXAS_QUEUE_KIND_H
#define CREXX_RXAS_QUEUE_KIND_H

/* Keyhole Optimiser
 *
 * Keep a deliberately bounded local fixed-point stage ahead of procedure
 * CFG/SSA construction.  One hundred records gives locally provable rules
 * generous lookahead without turning the rule matcher into a procedure-wide
 * flow solver. */
#define OPTIMISER_TARGET_MAX_QUEUE_SIZE 100
/* We add 40 slots for any instruction growth caused by rules */
#define OPTIMISER_QUEUE_EXTRA_BUFFER_SIZE 40

enum queue_item_type {
    EMPTY, ASM_LABEL, OP_CODE, SRC_STEP,
    FUNC_META, REG_META, CONST_META, CLEAR_META,
    CLASS_META, ATTR_META, INTERFACE_META, IMPLEMENTS_META, MEMBER_META, INLINE_META, TRACE_EVENT,
    INLINE_FRAME_META, INLINE_MAP_META, INLINED_PRIVATE_META,
    INLINE_REGION_META, INLINE_RANGE_META, INLINE_EXIT_META
};


#endif

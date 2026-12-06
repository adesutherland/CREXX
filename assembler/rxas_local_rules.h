/* cREXX License (MIT). Shared declarative native/L local RXAS rules.
 * This header owns data only. Native and Level L keep their own execution
 * algorithms; the build-time catalogue exports these exact patterns once. */
#ifndef CREXX_RXAS_LOCAL_RULES_H
#define CREXX_RXAS_LOCAL_RULES_H
#include <stddef.h>
#include "rxas_queue_kind.h"

/* This defines an instruction to be searched for or as a template output */
typedef struct instruction_pattern {
    enum queue_item_type inst_type;
    char* instruction;
    char optype1;
    size_t opnum1;
    char optype2;
    size_t opnum2;
    char optype3;
    size_t opnum3;
} instruction_pattern;

typedef struct operand_pattern {
    char type;
    size_t number;
} operand_pattern;

typedef struct extended_instruction_pattern {
    const operand_pattern *operands;
    size_t operand_count;
} extended_instruction_pattern;

/* Existing rule initializers retain their three inline operand pairs.  A '*'
 * in the first pair selects a variable-length pattern from this side table. */
#define EXTENDED_PATTERN '*'

enum extended_pattern_id {
    EXT_WIDE_CNOP,
    EXT_RRRR,
    EXT_RRRRRR,
    EXT_RRRRRRRR,
    EXT_RIRI,
    EXT_RIRIR,
    EXT_RRRI,
    EXT_RRRIR,
    EXT_RIRR,
    EXT_RIRRR
};

static const operand_pattern wide_cnop_pattern[] = {
    {'r', 0}, {'r', 1}, {'r', 2}, {'r', 3}, {'r', 4},
    {'r', 5}, {'r', 6}, {'r', 7}, {'r', 8}
};
static const operand_pattern pattern_rrrr[] = {
    {'r', 0}, {'r', 1}, {'r', 2}, {'r', 3}
};
static const operand_pattern pattern_rrrrrr[] = {
    {'r', 0}, {'r', 1}, {'r', 2}, {'r', 3}, {'r', 4}, {'r', 5}
};
static const operand_pattern pattern_rrrrrrrr[] = {
    {'r', 0}, {'r', 1}, {'r', 2}, {'r', 3},
    {'r', 4}, {'r', 5}, {'r', 6}, {'r', 7}
};
static const operand_pattern pattern_riri[] = {
    {'r', 0}, {'i', 10}, {'r', 1}, {'i', 11}
};
static const operand_pattern pattern_ririr[] = {
    {'r', 0}, {'i', 10}, {'r', 1}, {'i', 11}, {'r', 2}
};
static const operand_pattern pattern_rrri[] = {
    {'r', 0}, {'r', 1}, {'r', 2}, {'i', 10}
};
static const operand_pattern pattern_rrrir[] = {
    {'r', 0}, {'r', 1}, {'r', 2}, {'i', 10}, {'r', 3}
};
static const operand_pattern pattern_rirr[] = {
    {'r', 0}, {'i', 10}, {'r', 1}, {'r', 2}
};
static const operand_pattern pattern_rirrr[] = {
    {'r', 0}, {'i', 10}, {'r', 1}, {'r', 2}, {'r', 3}
};

static const extended_instruction_pattern extended_patterns[] = {
    {wide_cnop_pattern, sizeof(wide_cnop_pattern) / sizeof(wide_cnop_pattern[0])},
    {pattern_rrrr, sizeof(pattern_rrrr) / sizeof(pattern_rrrr[0])},
    {pattern_rrrrrr, sizeof(pattern_rrrrrr) / sizeof(pattern_rrrrrr[0])},
    {pattern_rrrrrrrr, sizeof(pattern_rrrrrrrr) / sizeof(pattern_rrrrrrrr[0])},
    {pattern_riri, sizeof(pattern_riri) / sizeof(pattern_riri[0])},
    {pattern_ririr, sizeof(pattern_ririr) / sizeof(pattern_ririr[0])},
    {pattern_rrri, sizeof(pattern_rrri) / sizeof(pattern_rrri[0])},
    {pattern_rrrir, sizeof(pattern_rrrir) / sizeof(pattern_rrrir[0])},
    {pattern_rirr, sizeof(pattern_rirr) / sizeof(pattern_rirr[0])},
    {pattern_rirrr, sizeof(pattern_rirrr) / sizeof(pattern_rirrr[0])}
};

static size_t pattern_operand_count(const instruction_pattern *pattern) {
    if (pattern->optype1 == EXTENDED_PATTERN) {
        return extended_patterns[pattern->opnum1].operand_count;
    }
    if (pattern->optype3) return 3;
    if (pattern->optype2) return 2;
    if (pattern->optype1) return 1;
    return 0;
}

static operand_pattern pattern_operand(const instruction_pattern *pattern,
                                       size_t operand_index) {
    operand_pattern operand = {0, 0};
    if (pattern->optype1 == EXTENDED_PATTERN) {
        const extended_instruction_pattern *extended =
                &extended_patterns[pattern->opnum1];
        if (operand_index < extended->operand_count) {
            return extended->operands[operand_index];
        }
        return operand;
    }
    switch (operand_index) {
        case 0: operand.type = pattern->optype1; operand.number = pattern->opnum1; break;
        case 1: operand.type = pattern->optype2; operand.number = pattern->opnum2; break;
        case 2: operand.type = pattern->optype3; operand.number = pattern->opnum3; break;
        default: break;
    }
    return operand;
}

/* This defines the rule flag */
typedef enum
{
    END_OF_RULE,    /* Marks the end of a rule                                            */
    NO_GAP,         /* No instruction between the last match and this instruction         */
    NO_HAZARD,      /* No hazard instruction (like a branch) before this instruction      */
                    /* This is used for non-branch rules                                  */
    ANY_GAP         /* Any instructions are allowed before this matched instruction       */
                    /* This is for branch rules                                           */
}   rule_flag;

typedef struct rule {
    rule_flag flag;
    instruction_pattern in;
    instruction_pattern out;
    instruction_pattern out2;
} rule;

rule rules[] =

        {
            /* Fixed-register arithmetic shortcuts */
            {NO_HAZARD, OP_CODE,"inc", 'R', 0, 0, 0, 0, 0,
                        OP_CODE,"inc0", 0, 0, 0, 0, 0, 0},
            {END_OF_RULE},
            {NO_HAZARD, OP_CODE,"dec", 'R', 0, 0, 0, 0, 0,
                        OP_CODE,"dec0", 0, 0, 0, 0, 0, 0},
            {END_OF_RULE},
            {NO_HAZARD, OP_CODE,"inc", 'R', 1, 0, 0, 0, 0,
                        OP_CODE,"inc1", 0, 0, 0, 0, 0, 0},
            {END_OF_RULE},
            {NO_HAZARD, OP_CODE,"dec", 'R', 1, 0, 0, 0, 0,
                        OP_CODE,"dec1", 0, 0, 0, 0, 0, 0},
            {END_OF_RULE},
            {NO_HAZARD, OP_CODE,"inc", 'R', 2, 0, 0, 0, 0,
                        OP_CODE,"inc2", 0, 0, 0, 0, 0, 0},
            {END_OF_RULE},
            {NO_HAZARD, OP_CODE,"dec", 'R', 2, 0, 0, 0, 0,
                        OP_CODE,"dec2", 0, 0, 0, 0, 0, 0},
            {END_OF_RULE},

            /* A following zero-operand CNOP is redundant.  This harmless rule
             * is also the rule-engine regression for wide input/output maps. */
            {NO_GAP, OP_CODE,"cnop", EXTENDED_PATTERN, EXT_WIDE_CNOP, 0, 0, 0, 0,
                     OP_CODE,"cnop", EXTENDED_PATTERN, EXT_WIDE_CNOP, 0, 0, 0, 0},
            {NO_GAP, OP_CODE,"cnop", 0, 0, 0, 0, 0, 0,
                     0},
            {END_OF_RULE},

            /* NR-09 Class 1: collect adjacent independent swaps. */
            {NO_GAP, OP_CODE,"swap", 'r', 0, 'r', 1, 0, 0,
                         0},
            {NO_GAP, OP_CODE,"swap", 'r', 2, 'r', 3, 0, 0,
                         OP_CODE,"swapn", EXTENDED_PATTERN, EXT_RRRR, 0, 0, 0, 0},
            {END_OF_RULE},

            {NO_GAP, OP_CODE,"swapn", EXTENDED_PATTERN, EXT_RRRR, 0, 0, 0, 0,
                         0},
            {NO_GAP, OP_CODE,"swap", 'r', 4, 'r', 5, 0, 0,
                         OP_CODE,"swapn", EXTENDED_PATTERN, EXT_RRRRRR, 0, 0, 0, 0},
            {END_OF_RULE},

            {NO_GAP, OP_CODE,"swapn", EXTENDED_PATTERN, EXT_RRRRRR, 0, 0, 0, 0,
                         0},
            {NO_GAP, OP_CODE,"swap", 'r', 6, 'r', 7, 0, 0,
                         OP_CODE,"swapn", EXTENDED_PATTERN, EXT_RRRRRRRR, 0, 0, 0, 0},
            {END_OF_RULE},

            /* NR-09 Class 1: call-window preparation. */
            {NO_GAP, OP_CODE,"settp", 'r', 0, 'i', 10, 0, 0,
                         0},
            {NO_GAP, OP_CODE,"swap", 'r', 1, 'r', 0, 0, 0,
                         OP_CODE,"settpswap", 'r', 0, 'i', 10, 'r', 1},
            {END_OF_RULE},

            {NO_GAP, OP_CODE,"load", 'r', 0, 'i', 10, 0, 0,
                         0},
            {NO_GAP, OP_CODE,"settp", 'r', 1, 'i', 11, 0, 0,
                         OP_CODE,"loadsettp2", EXTENDED_PATTERN, EXT_RIRI, 0, 0, 0, 0},
            {END_OF_RULE},

            {NO_GAP, OP_CODE,"loadsettp2", EXTENDED_PATTERN, EXT_RIRI, 0, 0, 0, 0,
                         0},
            {NO_GAP, OP_CODE,"swap", 'r', 2, 'r', 1, 0, 0,
                         OP_CODE,"loadsettpswap", EXTENDED_PATTERN, EXT_RIRIR, 0, 0, 0, 0},
            {END_OF_RULE},

            {NO_GAP, OP_CODE,"swap", 'r', 0, 'r', 1, 0, 0,
                         0},
            {NO_GAP, OP_CODE,"settp", 'r', 2, 'i', 10, 0, 0,
                         OP_CODE,"swapsettp", EXTENDED_PATTERN, EXT_RRRI, 0, 0, 0, 0},
            {END_OF_RULE},

            {NO_GAP, OP_CODE,"swapsettp", EXTENDED_PATTERN, EXT_RRRI, 0, 0, 0, 0,
                         0},
            {NO_GAP, OP_CODE,"swap", 'r', 3, 'r', 2, 0, 0,
                         OP_CODE,"swapsettpswap", EXTENDED_PATTERN, EXT_RRRIR, 0, 0, 0, 0},
            {END_OF_RULE},

            {NO_GAP, OP_CODE,"settpswap", 'r', 0, 'i', 10, 'r', 1,
                         0},
            {NO_GAP, OP_CODE,"settpswap", 'r', 2, 'i', 10, 'r', 3,
                         OP_CODE,"settpswapsettpswap", EXTENDED_PATTERN, EXT_RIRRR, 0, 0, 0, 0},
            {END_OF_RULE},

            /* NR-09 Class 1: collect clears and constant loads. */
            {NO_GAP, OP_CODE,"null", 'r', 0, 0, 0, 0, 0,
                         0},
            {NO_GAP, OP_CODE,"null", 'r', 1, 0, 0, 0, 0,
                         OP_CODE,"nulln", 'r', 0, 'r', 1, 0, 0},
            {END_OF_RULE},

            {NO_GAP, OP_CODE,"nulln", 'r', 0, 'r', 1, 0, 0,
                         0},
            {NO_GAP, OP_CODE,"null", 'r', 2, 0, 0, 0, 0,
                         OP_CODE,"nulln", 'r', 0, 'r', 1, 'r', 2},
            {END_OF_RULE},

            {NO_GAP, OP_CODE,"nulln", 'r', 0, 'r', 1, 'r', 2,
                         0},
            {NO_GAP, OP_CODE,"null", 'r', 3, 0, 0, 0, 0,
                         OP_CODE,"nulln", EXTENDED_PATTERN, EXT_RRRR, 0, 0, 0, 0},
            {END_OF_RULE},

            /* Full copy already copies status flags; drop redundant acopy. */
            {NO_GAP, OP_CODE,"copy", 'r', 0, 'r', 1, 0, 0,
                        OP_CODE,"copy", 'r', 0, 'r', 1, 0, 0},
            {NO_GAP, OP_CODE,"acopy", 'r', 0, 'r', 1, 0, 0,
                         0},
            {END_OF_RULE},

            /* sconcat to sappend: sconcat r0,r0,r1 to sappend r0,r1 */
            {NO_HAZARD, OP_CODE,"sconcat", 'r', 0, 'r', 0, 'r', 1,
                        OP_CODE,"sappend", 'r', 0, 'r', 1, 0, 0},
            {END_OF_RULE},

            /* concat to append: concat r0,r0,r1 to append r0,r1 */
            {NO_HAZARD, OP_CODE,"concat", 'r', 0, 'r', 0, 'r', 1,
                        OP_CODE,"append", 'r', 0, 'r', 1, 0, 0},
            {END_OF_RULE},

                /*  do loop increase ctr+1 and branch to start   inc rx; br dostart */
            {NO_GAP,   OP_CODE, "inc",   'r', 1, 0, 0, 0, 0},
            {NO_GAP,   OP_CODE, "br",   'b', 2, 0, 0,  0,  0,
                                OP_CODE, "bctp", 'b', 2, 'r', 1, 0, 0},
            {END_OF_RULE},
            /* NOTE Branch to unconditional branch is optimised later anyway so
             * no rule needed for these scenarios */

            /* End of all rules marker */
            {END_OF_RULE}
        };


#endif

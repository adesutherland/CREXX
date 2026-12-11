/*
 * cREXX License (MIT)
 *
 * Copyright (c) 2020-2026 Adrian Sutherland, Peter Jacob, René Jansen
 *
 * Permission is hereby granted, free of charge, to any person obtaining a copy
 * of this software and associated documentation files (the "Software"), to deal
 * in the Software without restriction, including without limitation the rights
 * to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
 * copies of the Software, and to permit persons to whom the Software is
 * furnished to do so, subject to the following conditions:
 *
 * The above copyright notice and this permission notice shall be included in all
 * copies or substantial portions of the Software.
 *
 * THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
 * IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
 * FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
 * AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
 * LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
 * OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE
 * SOFTWARE.
 */

/*
 * RXAS - Keyhole Optimiser Logic
 */

#include "rxasassm.h"
#include "rxas_flow_graph.h"
#include "rxastree.h"
#include "rxdefs.h"

#include <ctype.h>
#include <stdlib.h>
#include "string.h"

Assembler_Token *rxas_queue_operand(const instruction_queue *item, size_t operand_index) {
    if (!item) return 0;
    if (item->instrType == OP_CODE && item->operandTokens) {
        return operand_index < item->operandCount ? item->operandTokens[operand_index] : 0;
    }
    switch (operand_index) {
        case 0: return item->operand1Token;
        case 1: return item->operand2Token;
        case 2: return item->operand3Token;
        case 3: return item->operand4Token;
        case 4: return item->operand5Token;
        case 5: return item->operand6Token;
        case 6: return item->operand7Token;
        case 7: return item->operand8Token;
        case 8: return item->operand9Token;
        case 9: return item->operand10Token;
        default: return 0;
    }
}

void rxas_free_queue_item(instruction_queue *item) {
    if (!item) return;
    free(item->operandTokens);
    item->operandTokens = 0;
    item->operandCount = 0;
}

static void set_named_opcode_operands(instruction_queue *item) {
    item->operand1Token = rxas_queue_operand(item, 0);
    item->operand2Token = rxas_queue_operand(item, 1);
    item->operand3Token = rxas_queue_operand(item, 2);
    item->operand4Token = rxas_queue_operand(item, 3);
    item->operand5Token = rxas_queue_operand(item, 4);
    item->operand6Token = rxas_queue_operand(item, 5);
    item->operand7Token = rxas_queue_operand(item, 6);
    item->operand8Token = rxas_queue_operand(item, 7);
    item->operand9Token = rxas_queue_operand(item, 8);
    item->operand10Token = rxas_queue_operand(item, 9);
}

void rxas_set_queue_operands(Assembler_Context *context,
                             instruction_queue *item,
                             Assembler_Token *const *operandTokens,
                             size_t operandCount) {
    rxas_free_queue_item(item);
    if (operandCount) {
        item->operandTokens = malloc(operandCount * sizeof(*item->operandTokens));
        if (!item->operandTokens) {
            RX_PANIC_OOM("malloc rxas queued opcode operands",
                         operandCount * sizeof(*item->operandTokens),
                         context && context->file_name ? context->file_name : 0);
        }
        memcpy(item->operandTokens, operandTokens,
               operandCount * sizeof(*item->operandTokens));
    }
    item->operandCount = operandCount;
    set_named_opcode_operands(item);
}

#include "rxas_local_rules.h"

typedef struct op_capture {
   size_t reg;
   char regtp;
   rxinteger integer;
   unsigned char *string;
   unsigned char character;
   double real;
   char *branch;
   char *label;
   char *proc;

   Assembler_Token *reg_token;
   Assembler_Token *integer_token;
   Assembler_Token *string_token;
   Assembler_Token *binary_token;
   Assembler_Token *decimal_token;
   Assembler_Token *character_token;
   Assembler_Token *real_token;
   Assembler_Token *branch_token;
   Assembler_Token *label_token;
   Assembler_Token *proc_token;
} op_capture;

typedef struct literal_register_capture {
   Assembler_Token *token;
   size_t reg;
   char regtp;
} literal_register_capture;

/* Rules Operands Mapping */
typedef struct op_map {
   op_capture *captures;
   size_t capture_count;
   size_t capture_capacity;
   literal_register_capture *literal_registers;
   size_t literal_register_count;
   size_t literal_register_capacity;

   /* Instructions matched in the rules */
   rule *inst_mapped[OPTIMISER_TARGET_MAX_QUEUE_SIZE + OPTIMISER_QUEUE_EXTRA_BUFFER_SIZE];
} op_map;

static op_capture *op_map_capture(op_map *map, size_t capture_number) {
    size_t required = capture_number + 1;
    if (required > map->capture_capacity) {
        size_t new_capacity = map->capture_capacity ? map->capture_capacity : 8;
        op_capture *new_captures;
        while (new_capacity < required) new_capacity *= 2;
        new_captures = realloc(map->captures, new_capacity * sizeof(*new_captures));
        if (!new_captures) {
            RX_PANIC_OOM("realloc rxas optimiser captures",
                         new_capacity * sizeof(*new_captures), 0);
        }
        memset(new_captures + map->capture_capacity, 0,
               (new_capacity - map->capture_capacity) * sizeof(*new_captures));
        map->captures = new_captures;
        map->capture_capacity = new_capacity;
    }
    if (required > map->capture_count) {
        memset(map->captures + map->capture_count, 0,
               (required - map->capture_count) * sizeof(*map->captures));
        map->capture_count = required;
    }
    return &map->captures[capture_number];
}

static void op_map_reset(op_map *map) {
    if (map->capture_count) {
        memset(map->captures, 0, map->capture_count * sizeof(*map->captures));
    }
    map->capture_count = 0;
    map->literal_register_count = 0;
    memset(map->inst_mapped, 0, sizeof(map->inst_mapped));
}

static void op_map_free(op_map *map) {
    free(map->captures);
    free(map->literal_registers);
    memset(map, 0, sizeof(*map));
}

/* The COVID-Opt Keyhole Optimiser Rules
 *
 * Each rule set is made up of a number of instructions mappings (individual
 * rules). A rule set ends with a rule flagged END_OF_RULE. The rule sets as a
 * whole end with a rule set just made up of a rule flagged END_OF_RULE
 *
 * Each rule has
 * a) a flag indicating
 * - END_OF_RULE described above
 * - NO_GAP There can be no instructions before this rule in the ruleset
 * - NO_HAZARD There can be non-hazardous instructions before matching this rule
 * - ANY_GAP There can be any instructions before matching this rule
 *
 * b) The input mapping which is used to map a rule to an instruction.
 * c) 0,1, or 2 output template mappings that are used to replace the
 *    mapped instruction.
 * d) syntax of the mapping rules
 * *          *  flag type   type     inst    op1 v1  op2  v2 op3  v3
 * input    *  {NO_HAZARD, OP_CODE, "instruction", 'r', 0, 'r', 0, 'r', 1,
 * output 1 *              OP_CODE, "instruction", 'r', 0, 'r', 1,  0, 0},
 * output 2 *
 * input    *  {END_OF_RULE},  ...
 *
 *  op1/op2/op3 are the parameter types of the instruction, r: register capture, R/G/A: literal local/global/arg register,
 *                                                          l: label, b: branch, s: string, d: decimal,
 *                                                          h: hex (binary), c: character, f: float
 *  v1/v2/v3 is the temporary variable number in which the parameter content is kept, for the optimising statement.
 *     0:    parameter is not kept
 *     1-10: parameter is kept in the specified variable
 *     This number can be used in the optimised template and allows to merge parts of several input templates
 *     For R/G/A operands this is a literal register number, not a capture slot.
 * e) the variable must also be used to make sure that instructions belong together, assume we want to replace
 *    the 2 following instructions by a new instruction:
 *    1. we can optimise
 *       igt r0,r3,r1
 *       brt l15doend,r0
 *
 *    2. we can't optimise
 *       igt r99,r3,r1
 *       brt l15doend,r7
 *       as r99 is set in igt, but r7 is used to invoke the branch.
 *    We therefore need to setup the rule as:
 *        {ANY_GAP,   OP_CODE, "igt",   'r', 4, 'r', 1, 'r', 2},
 *        {NO_GAP,   OP_CODE, "brt",   'b', 3, 'r', 4,  0,  0,
 *                   OP_CODE, "igtbr", 'b', 3, 'r', 1, 'r', 2},
 *    we must save the boolean register (variable 4), which then is used in the brt rule to make sure the instruction
 *    sequence is matching to above sample 1
 *
 * All the rules of a ruleset need to map to instructions correctly. When they do
 * all the mapped instructions are replaced by the output templates.
 *
 * Each instruction mapping can have a type of
 * OP_CODE - INSTRUCTION (a normal instruction)
 * ASM_LABEL - LABEL (a label instruction)
 *
 * The operand matching is done by mapping the actual register to the rules register number,
 * when that actual register is found again it keeps the same mapping. So each
 * input rule much match the instruction and operands. See examples!
 *
 * NO_HAZARD
 * In this mode, there may be other instructions in the source code between the
 * matched input instructions as long as they do not block the rule. Blocking
 * instructions include control-flow barriers, procedure calls, explicit
 * optimiser barriers from the instruction database, and instructions that use
 * a register involved in the rule. Again see examples!
 *
 * The optimiser gets control-flow and barrier metadata from rxops.h:
 * - non-FLOW_NEXT instructions are barriers
 * - FLG_OPT_BARRIER marks FLOW_NEXT instructions that must not be skipped
 * - FLG_IMPLICIT_REG_USE marks instructions such as inc0/dec0 whose register
 *   use is not visible as a normal operand
 *
 * If there is a match then each found instruction is removed from the queue
 * and replaced with the output instruction templates (if any).
 *
 * NOTE that a branch to an unconditional branch is optimised later, as part of
 * the assembler branch address backpacking logic, so no rules are needed for
 * these scenarios
 *
 * Annotated Examples (see after this comment block for the actual rule declarations)
 *
 * Cancelling SWAP pairs are no longer a rule-table authority. K01 sends the
 * complete procedure to the immutable storage-permutation proof service, which
 * verifies restored bindings plus every intervening observation and write.
 *
 * 1. Rule for converting a concat to a faster append
 *    concat r0,r0,r1 to append r0,r1
 *
 *          *  flag type   type     inst      op1     op2     op3
 * input    *  {NO_HAZARD, OP_CODE, "concat", 'r', 0, 'r', 0, 'r', 1,
 * output 1 *              OP_CODE, "append", 'r', 0, 'r', 1,  0, 0},
 * output 2 *
 * input    *  {END_OF_RULE},
 *
 * Example 2.1
 *   concat r4,r4,r8
 *
 * Rule matches - rule r0 maps to register r4, and rule r1 maps to register r8
 * noting that the first two operands are the same register
 * Output - concat is removed and replaced with the faster append
 *   append r4,r8
 *
 *
 * 2. Rule for optimising an unconditional branch (br) to a branch true (brt),
 *    converting this to a brtf, and reducing the number of branches program flow
 *    needs to go through
 *
 *    This is a complex ruleset and one of 3 rulesets (currently) designed to improve
 *    performance by reducing branches to branches
 *
 *          *  flag type   type     inst    op1     op2     op3
 * input    *  {ANY_GAP,   OP_CODE, "br",    'b', 0,  0,  0,  0,  0,
 * output 1 *              OP_CODE, "brtf",  'b', 1, 'b', 2, 'r', 0},
 * output 2 *
 * input    *  {ANY_GAP,   ASM_LABEL,0,       'l', 0,  0,  0,  0,  0,
 * output 1 *              ASM_LABEL,0,       'l', 0,  0,  0,  0,  0},
 * output 2 *
 * input    *  {NO_GAP,    OP_CODE, "brt",   'b', 1, 'r', 0,  0,  0,
 * output 1 *              OP_CODE, "brt",   'b', 1, 'r', 0,  0,  0,
 * output 2 *              ASM_LABEL,0,       'l', 2,  0,  0,  0,  0},
 * input    *  {END_OF_RULE},
 *
 * Especially with control statements (like IF) the compiler glues the
 * different logic blocks together with branches, this leads to scenarios
 * where a branch jumps directly to another branch.
 *
 * Rule 1 matches an unconditional branch which it proposes to change to a conditional
 *        direct branch to the two eventual destinations
 * Rule 2 matches to a label which is the destination of the previous matched br.
 *        ANY_GAP is used as intervening instruction can be safely ignored
 *        The output template shows this label is unchanged
 * Rule 3 matches the brt. The NO_GAP indicated that the brt must directly
 *        follow the label above. The output of this rule is the brt followed
 *        by a new label (to be used by the new brtf, from rule 1)
 *
 * The important details is the 'l' and 'b' mappings. These are intrinsically linked
 * ('b' 0  branches to label 'l' 0). So
 *   b0 (rule 1) maps to l0 (rule 2)
 *   b1 (rule 3) is the branch true target and is used in the rule 1 output
 *   b2 is special - there is no input b2 so the system creates a new unique
 *      label for it. Rule 1 uses this as the branch false destination, and rule
 *      3's output 2 makes the required label instruction.
 *
 * NOTE that by the nature of a keyhole optimiser this optimisation only works when
 * the branches are near (currently upto 20 instructions or so apart) each other.
 *
 * Example 3.1
 *
 *     br lb1
 *     ...
 *   lb1:
 *     brt lb2,r3
 *     instf
 *     ...
 *   lb2:
 *     instt
 *
 * As can be seen the control flow from "br lb1" either ends up at
 *   "instt" if r3 is true, or "instf" but requires two branches.
 *
 * The output from the ruleset is:
 *
 *     brtf lb2,lbnew,r3
 *     ...
 *   lb1:
 *     brt lb2,r3
 *   lbnew:
 *     instf
 *     ...
 *   lb2:
 *     instt
 *
 * As can be seen the branch now goes directly to the eventual destinations. The
 * rest of the code is unchanged as other logic may be branching to lb1 and lb2
 * by leaving this alone we know we are not breaking other areas. (Note that after
 * disassembly lp1 may be removed if it is not used by anu other code)
 *
 */
/* The rule array predates stable diagnostic identities.  Hash the complete
 * input/output shape of one rule set so a retained baseline can identify the
 * same tactical rule even after unrelated rules are migrated or reordered.
 * This is diagnostic identity only; it never participates in matching. */
static unsigned int rule_signature_uint(unsigned int hash,
                                        unsigned int value) {
    size_t byte_index;
    for (byte_index = 0; byte_index < 4; byte_index++) {
        hash ^= (value >> (byte_index * 8)) & 0xffu;
        hash *= 16777619u;
    }
    return hash;
}

static unsigned int rule_signature_text(unsigned int hash,
                                        const char *text) {
    if (!text) return rule_signature_uint(hash, 0u);
    while (*text) {
        hash ^= (unsigned char)*text++;
        hash *= 16777619u;
    }
    return rule_signature_uint(hash, 0xffu);
}

static unsigned int rule_signature_pattern(
        unsigned int hash, const instruction_pattern *pattern) {
    size_t operand_index;
    size_t operand_count;
    hash = rule_signature_uint(hash, (unsigned int)pattern->inst_type);
    hash = rule_signature_text(hash, pattern->instruction);
    operand_count = pattern_operand_count(pattern);
    hash = rule_signature_uint(hash, (unsigned int)operand_count);
    for (operand_index = 0; operand_index < operand_count; operand_index++) {
        operand_pattern operand;
        operand = pattern_operand(pattern, operand_index);
        hash = rule_signature_uint(hash, (unsigned int)(unsigned char)operand.type);
        hash = rule_signature_uint(hash, (unsigned int)operand.number);
    }
    return hash;
}

static unsigned int rule_signature(const rule *start) {
    const rule *entry;
    unsigned int hash;
    hash = 2166136261u;
    for (entry = start; ; entry++) {
        hash = rule_signature_uint(hash, (unsigned int)entry->flag);
        if (entry->flag == END_OF_RULE) break;
        hash = rule_signature_pattern(hash, &entry->in);
        hash = rule_signature_pattern(hash, &entry->out);
        hash = rule_signature_pattern(hash, &entry->out2);
    }
    return hash;
}

static void debug_rule_accept(Assembler_Context *context, const op_map *map,
                              const rule *start) {
    size_t index;
    int first;
    if (!context || !context->debug_mode || !map || !start) return;
    fprintf(stderr,
            "PERF3 legacy-rule procedure=%s signature=%08x first=%s records=",
            context->current_proc_name ? context->current_proc_name
                                       : "(directives)",
            rule_signature(start),
            start->in.instruction ? start->in.instruction : "label");
    first = 1;
    for (index = 0; index < context->optimiser_queue_items; index++) {
        if (!map->inst_mapped[index]) continue;
        if (!first) platform_text_putc(',', stderr);
        fprintf(stderr, "%llu", (unsigned long long)index);
        first = 0;
    }
    platform_text_putc('\n', stderr);
}

/* Assembler_Token to reg type */
static char reg_type(Assembler_Token *opToken) {
    switch(opToken->token_type) {
        case RREG:
            return 'r';
        case GREG:
            return 'g';
        case AREG:
            return 'a';
        default: return 0;
    }
}

static int literal_reg_type_matches(Assembler_Token *opToken, char op_type) {
    switch (op_type) {
        case 'R':
            return opToken->token_type == RREG;
        case 'G':
            return opToken->token_type == GREG;
        case 'A':
            return opToken->token_type == AREG;
        default:
            return 0;
    }
}

static char literal_reg_type(char op_type) {
    switch (op_type) {
        case 'R':
            return 'r';
        case 'G':
            return 'g';
        case 'A':
            return 'a';
        default:
            return 0;
    }
}

static int can_map_literal_register(Assembler_Token *opToken, char op_type, size_t op_num) {
    if (!literal_reg_type_matches(opToken, op_type)) return 0;
    return opToken->token_value.integer == op_num;
}

static int map_literal_register(op_map *map, Assembler_Token *opToken, char op_type, size_t op_num) {
    size_t i;
    char regtp;

    if (!can_map_literal_register(opToken, op_type, op_num)) return 0;

    regtp = literal_reg_type(op_type);
    for (i = 0; i < map->literal_register_count; i++) {
        if (map->literal_registers[i].regtp == regtp &&
            map->literal_registers[i].reg == op_num) {
            return 1;
        }
    }

    if (map->literal_register_count == map->literal_register_capacity) {
        size_t new_capacity = map->literal_register_capacity
                ? map->literal_register_capacity * 2 : 8;
        literal_register_capture *new_registers = realloc(
                map->literal_registers, new_capacity * sizeof(*new_registers));
        if (!new_registers) {
            RX_PANIC_OOM("realloc rxas optimiser literal registers",
                         new_capacity * sizeof(*new_registers), 0);
        }
        map->literal_registers = new_registers;
        map->literal_register_capacity = new_capacity;
    }
    map->literal_registers[map->literal_register_count].token = opToken;
    map->literal_registers[map->literal_register_count].regtp = regtp;
    map->literal_registers[map->literal_register_count].reg = op_num;
    map->literal_register_count++;
    return 1;
}

static OperandType operand_type(Assembler_Token *opToken) {
    if (!opToken) return OP_NONE;

    switch(opToken->token_type) {
        case ID:
            return OP_ID;
        case RREG:
        case GREG:
        case AREG:
            return OP_REG;
        case FUNC:
            return OP_FUNC;
        case INT:
            return OP_INT;
        case FLOAT:
            return OP_FLOAT;
        case CHAR:
            return OP_CHAR;
        case STRING:
            return OP_STRING;
        case DECIMAL:
            return OP_DECIMAL;
        case HEX:
            return OP_BINARY;
        default:
            return OP_NONE;
    }
}

static int op_operands_match(OpFormat format,
                             Assembler_Token *const *operandTokens,
                             size_t operandCount) {
    size_t i;

    if (rxop_format_operand_count(format) != operandCount) return 0;
    for (i = 0; i < operandCount; i++) {
        if (rxop_format_operand_type(format, i) != operand_type(operandTokens[i])) return 0;
    }
    return 1;
}

static int mnemonic_matches(const char *mnemonic, const char *table_name) {
    int i = 0;
    while (mnemonic[i]) {
        if (toupper((unsigned char)mnemonic[i]) != table_name[i]) return 0;
        i++;
    }
    if (table_name[i] == 0 || table_name[i] == '_') return 1;
    return 0;
}

static const OpInfo *find_optimiser_opcode(const instruction_queue *instruction) {
    const char *mnemonic;
    int i;

    if (!instruction || !instruction->instrToken || instruction->instrType != OP_CODE) return 0;

    mnemonic = (const char *) instruction->instrToken->token_value.string;

    for (i = 0; op_table[i].mnemonic != NULL; i++) {
        if (!rxop_is_source_mnemonic(op_table[i].mnemonic)) continue;
        if (op_operands_match(op_table[i].format,
                              instruction->operandTokens,
                              instruction->operandCount) &&
            mnemonic_matches(mnemonic, op_table[i].mnemonic)) {
            return &op_table[i];
        }
    }

    return 0;
}

/* Check if a skipped instruction is a hard barrier for NO_HAZARD rules. */
static int is_rule_barrier(const instruction_queue *instruction) {
    const OpInfo *op_info;
    size_t i;

    if (instruction->instrType == OP_CODE) {
        op_info = find_optimiser_opcode(instruction);
        if (op_info) {
            if (op_info->flow != FLOW_NEXT) return 1;
            if (op_info->flags & FLG_OPT_BARRIER) return 1;
        }

        /* Calls or branches */
        for (i = 0; i < instruction->operandCount; i++) {
            Assembler_Token *operand = rxas_queue_operand(instruction, i);
            if (operand && (operand->token_type == ID || operand->token_type == FUNC)) return 1;
        }
    }

    else if (instruction->instrType == ASM_LABEL) return 1;

    return 0;
}

static int map_has_register(op_map *map, char reg_type, size_t reg_num) {
    size_t i;

    for (i = 0; i < map->capture_count; i++) {
        if (map->captures[i].reg_token &&
            map->captures[i].regtp == reg_type &&
            map->captures[i].reg == reg_num) {
            return 1;
        }
    }
    for (i = 0; i < map->literal_register_count; i++) {
        if (map->literal_registers[i].regtp == reg_type &&
            map->literal_registers[i].reg == reg_num) {
            return 1;
        }
    }

    return 0;
}

static int implicit_int_register_relevant(op_map *map, Assembler_Token *token, char reg_type) {
    if (!token || token->token_type != INT) return 0;
    if (token->token_value.integer < 0) return 0;
    return map_has_register(map, reg_type, (size_t) token->token_value.integer);
}

static int implicit_register_range_relevant(op_map *map, Assembler_Token *base_token) {
    char base_type;
    size_t base_number;
    size_t i;

    if (!base_token) return 0;
    base_type = reg_type(base_token);
    if (!base_type) return 0;
    base_number = (size_t)base_token->token_value.integer;

    for (i = 0; i < map->capture_count; i++) {
        if (map->captures[i].reg_token &&
            map->captures[i].regtp == base_type &&
            map->captures[i].reg > base_number) {
            return 1;
        }
    }
    for (i = 0; i < map->literal_register_count; i++) {
        if (map->literal_registers[i].regtp == base_type &&
            map->literal_registers[i].reg > base_number) {
            return 1;
        }
    }

    return 0;
}

static int implicit_register_relevant(op_map *map,
                                      const OpInfo *op_info,
                                      Assembler_Token *operand1Token,
                                      Assembler_Token *operand2Token,
                                      Assembler_Token *operand3Token) {
    RxOpEffects effects;

    if (!op_info) return 1;
    effects = rxop_effects(op_info->opcode);
    if (effects.state != RXOP_EFFECT_CLASSIFIED) return 1;
    if (effects.implicit == RXOP_IMPLICIT_NONE) return 0;

    switch (effects.implicit) {
        case RXOP_IMPLICIT_LOCAL_COPY:
            return implicit_int_register_relevant(map, operand1Token, 'r') ||
                   implicit_int_register_relevant(map, operand2Token, 'r');
        case RXOP_IMPLICIT_LOCAL_TARGET:
            return implicit_int_register_relevant(map, operand1Token, 'r');
        case RXOP_IMPLICIT_LOCAL_R0_READ_WRITE:
            return map_has_register(map, 'r', 0);
        case RXOP_IMPLICIT_LOCAL_R1_READ_WRITE:
            return map_has_register(map, 'r', 1);
        case RXOP_IMPLICIT_LOCAL_R2_READ_WRITE:
            return map_has_register(map, 'r', 2);
        case RXOP_IMPLICIT_ARGUMENT_INDEX:
            return implicit_int_register_relevant(map, operand2Token, 'a');
        case RXOP_IMPLICIT_LOCAL_RANGE_AFTER_OP3:
            return implicit_register_range_relevant(map, operand3Token);
        case RXOP_IMPLICIT_NONE:
        default:
            return 1;
    }
}

/*
 * Return 1 if the instrToken is relevant.
 * Relevant means it uses a mapped register
 */
static int is_relevant(op_map *map, Assembler_Token *opToken) {
    char r_tp;

    if (!opToken) return 0;
    r_tp = reg_type(opToken);
    if (!r_tp) return 0;

    return map_has_register(map, r_tp, (size_t) opToken->token_value.integer);
}

static int string_token_equals(const Assembler_Token *token, const char *value) {
    return token &&
           token->token_type == STRING &&
           strcmp((const char *)token->token_value.string, value) == 0;
}

static int string_token_has_single_char(const Assembler_Token *token) {
    return token &&
           token->token_type == STRING &&
           token->token_value.string[0] &&
           token->token_value.string[1] == 0;
}

static int instruction_is_relevant(op_map *map, instruction_queue *instruction) {
    const OpInfo *op_info;
    Assembler_Token *value_source;
    Assembler_Token *register_type_token;
    Assembler_Token *value_ref;
    char register_type;

    if (instruction->instrType == TRACE_EVENT) {
        value_source = instruction->operand2Token;
        register_type_token = instruction->operand4Token;
        value_ref = instruction->operand5Token;

        if (string_token_equals(value_source, "R") &&
            string_token_has_single_char(register_type_token) &&
            value_ref &&
            value_ref->token_type == INT &&
            value_ref->token_value.integer >= 0) {
            register_type = (char)tolower((unsigned char)register_type_token->token_value.string[0]);
            if (map_has_register(map, register_type, (size_t)value_ref->token_value.integer)) {
                return 1;
            }
        }
    }

    if (instruction->instrType == OP_CODE) {
        size_t i;
        for (i = 0; i < instruction->operandCount; i++) {
            if (is_relevant(map, rxas_queue_operand(instruction, i))) return 1;
        }
    } else if (is_relevant(map, instruction->operand1Token) ||
               is_relevant(map, instruction->operand2Token) ||
               is_relevant(map, instruction->operand3Token)) {
        return 1;
    }

    if (instruction->instrType != OP_CODE) return 0;

    op_info = find_optimiser_opcode(instruction);
    return implicit_register_relevant(map,
                                      op_info,
                                      instruction->operand1Token,
                                      instruction->operand2Token,
                                      instruction->operand3Token);
}

static int trace_event_matches_mapped_register(op_map *map,
                                               instruction_queue *instruction,
                                               char op_type,
                                               size_t op_num) {
    Assembler_Token *value_source;
    Assembler_Token *register_type_token;
    Assembler_Token *value_ref;
    char register_type;
    op_capture *capture;

    if (instruction->instrType != TRACE_EVENT) return 0;
    if (op_type == 0) return 1;
    if (op_type != 'r') return 0;
    capture = op_map_capture(map, op_num);
    if (!capture->reg_token) return 0;

    value_source = instruction->operand2Token;
    register_type_token = instruction->operand4Token;
    value_ref = instruction->operand5Token;

    if (!string_token_equals(value_source, "R") ||
        !string_token_has_single_char(register_type_token) ||
        !value_ref ||
        value_ref->token_type != INT ||
        value_ref->token_value.integer < 0) {
        return 0;
    }

    register_type = (char)tolower((unsigned char)register_type_token->token_value.string[0]);
    return capture->regtp == register_type &&
           capture->reg == (size_t)value_ref->token_value.integer;
}

/* Checks if a instrToken can map against an op_type
 * This checks the operand type and number is consistent with existing mapped operands
 * returns 1 if it can map, otherwise 0
 * NOTE: The *map structure is NOT updated
 * See map_operand() */
static int can_map_operand(op_map *map, Assembler_Token *opToken, char op_type, size_t op_num) {
    op_capture *capture;

    if (!opToken) {
        if (op_type) return 0;
        else return 1;
    }
    capture = op_map_capture(map, op_num);

    switch(op_type) {
        case 'r': /* Register */
            if ( !(opToken->token_type == RREG ||
                   opToken->token_type == GREG ||
                   opToken->token_type == AREG ) ) return 0; /* Wrong Type */

            if (capture->reg_token) { /* Already Mapped - checked consistent */
                if (capture->regtp != reg_type(opToken) ||
                    capture->reg != opToken->token_value.integer)
                    return 0; /* Wrong register */
            }
            return 1;

        case 'R': /* Literal local register */
        case 'G': /* Literal global register */
        case 'A': /* Literal argument register */
            return can_map_literal_register(opToken, op_type, op_num);

        case 'i': /* Integer */
            if (opToken->token_type != INT ) return 0; /* Wrong Type */
            if (capture->integer_token) { /* Already Mapped - checked consistent */
                if (capture->integer != opToken->token_value.integer)
                    return 0; /* Wrong value */
            }
            return 1;

        case 's': /* String */
            if (opToken->token_type != STRING ) return 0; /* Wrong Type */
            if (capture->string_token) { /* Already Mapped - checked consistent */
                if (capture->string != opToken->token_value.string) // TODO - Shouldn't this be strcmp?
                    return 0; /* Wrong value */
            }
            return 1;

        case 'h': /* Hex (Binary) */
            if (opToken->token_type != HEX ) return 0; /* Wrong Type */
            if (capture->binary_token) { /* Already Mapped - checked consistent */
                if (capture->string != opToken->token_value.string) // TODO - Shouldn't this be strcmp?
                    return 0; /* Wrong value */
            }
            return 1;

        case 'd': /* Decimal */
            if (opToken->token_type != DECIMAL ) return 0; /* Wrong Type */
            if (capture->decimal_token) { /* Already Mapped - checked consistent */
                if (capture->string != opToken->token_value.string) // TODO - Shouldn't this be strcmp?
                    return 0; /* Wrong value */
            }
            return 1;

        case 'c': /* Char */
            if (opToken->token_type != CHAR ) return 0; /* Wrong Type */
            if (capture->character_token) { /* Already Mapped - checked consistent */
                if (capture->character != opToken->token_value.character)
                    return 0; /* Wrong value */
            }
            return 1;

        case 'f': /* Float */
            if (opToken->token_type != FLOAT ) return 0; /* Wrong Type */
            if (capture->real_token) { /* Already Mapped - checked consistent */
                if (capture->real != opToken->token_value.real)
                    return 0; /* Wrong value */
            }
            return 1;

        case 'l': /* Label */
            /* The l and b tokens are intrinsically linked - "quantum!" - different
             * token types but have matching values */
            if (opToken->token_type != LABEL ) return 0; /* Wrong Type */
            if (capture->label_token) { /* Already Mapped - checked consistent */
                if (strcmp(capture->label, (char*)opToken->token_value.string) != 0)
                    return 0; /* Wrong value */
            }
            else if (capture->branch_token) { /* Already Mapped branch - checked consistent */
                if (strcmp(capture->branch, (char*)opToken->token_value.string) != 0)
                    return 0; /* Wrong value */
            }

            return 1;

        case 'b': /* BRANCH */
            /* The l and b tokens are intrinsically linked - "quantum!" - different
             * token types but have matching values */
            if (opToken->token_type != ID ) return 0; /* Wrong Type */
            if (capture->branch_token) { /* Already Mapped - checked consistent */
                if (strcmp(capture->branch, (char*)opToken->token_value.string) != 0)
                    return 0; /* Wrong value */
            }
            else if (capture->label_token) { /* Already Mapped - checked consistent */
                if (strcmp(capture->label, (char*)opToken->token_value.string) != 0)
                    return 0; /* Wrong value */
            }
            return 1;

        case 'p': /* PROCEDURE */
            if (opToken->token_type != FUNC ) return 0; /* Wrong Type */
            if (capture->proc_token) { /* Already Mapped - checked consistent */
                if (strcmp(capture->proc, (char*)opToken->token_value.string) != 0)
                    return 0; /* Wrong value */
            }
            return 1;

        case 0:  /* Check nulls match - We know opToken is not null so not a match */
        default: /* Something is wrong */
            return 0;
    }
}

/* Maps an instrToken against an op_type and op_num
 * This checks the operand is consistent with existing mapped operands
 * returns 1 if is does mapped successfully, otherwise 0
 * NOTE: if it does map the *map structure is updated
 * See can_map_operand() */
static int map_operand(op_map *map, Assembler_Token *opToken, char op_type, size_t op_num) {
    op_capture *capture;

    if (!opToken) {
        if (op_type) return 0;
        else return 1;
    }
    capture = op_map_capture(map, op_num);

    switch(op_type) {
        case 'r': /* Register */
            if ( !(opToken->token_type == RREG ||
                   opToken->token_type == GREG ||
                   opToken->token_type == AREG ) ) return 0; /* Wrong Type */

            if (capture->reg_token) { /* Already Mapped - checked consistent */
                if (capture->regtp != reg_type(opToken) ||
                    capture->reg != opToken->token_value.integer)
                    return 0; /* Wrong register */
            }
            else { /* Not mapped yet - map it */
                capture->reg_token = opToken;
                capture->regtp = reg_type(opToken);
                capture->reg = opToken->token_value.integer;
            }
            return 1;

        case 'R': /* Literal local register */
        case 'G': /* Literal global register */
        case 'A': /* Literal argument register */
            return map_literal_register(map, opToken, op_type, op_num);

        case 'i': /* Integer */
            if (opToken->token_type != INT ) return 0; /* Wrong Type */
            if (capture->integer_token) { /* Already Mapped - checked consistent */
                if (capture->integer != opToken->token_value.integer)
                    return 0; /* Wrong value */
            }
            else { /* Not mapped yet - map it */
                capture->integer_token = opToken;
                capture->integer = opToken->token_value.integer;
            }
            return 1;

        case 's': /* String */
            if (opToken->token_type != STRING ) return 0; /* Wrong Type */
            if (capture->string_token) { /* Already Mapped - checked consistent */
                if (capture->string != opToken->token_value.string) // TODO - Shouldn't this be strcmp?
                    return 0; /* Wrong value */
            }
            else { /* Not mapped yet - map it */
                capture->string_token = opToken;
                capture->string = opToken->token_value.string;
            }
            return 1;

        case 'h': /* Hex (Binary) */
            if (opToken->token_type != HEX ) return 0; /* Wrong Type */
            if (capture->binary_token) { /* Already Mapped - checked consistent */
                if (capture->string != opToken->token_value.string) // TODO - Shouldn't this be strcmp?
                    return 0; /* Wrong value */
            }
            else { /* Not mapped yet - map it */
                capture->binary_token = opToken;
                capture->string = opToken->token_value.string;
            }
            return 1;

        case 'd': /* Decimal */
            if (opToken->token_type != DECIMAL ) return 0; /* Wrong Type */
            if (capture->decimal_token) { /* Already Mapped - checked consistent */
                if (capture->string != opToken->token_value.string) // TODO - Shouldn't this be strcmp?
                    return 0; /* Wrong value */
            }
            else { /* Not mapped yet - map it */
                capture->decimal_token = opToken;
                capture->string = opToken->token_value.string;
            }
            return 1;

        case 'c': /* Char */
            if (opToken->token_type != CHAR ) return 0; /* Wrong Type */
            if (capture->character_token) { /* Already Mapped - checked consistent */
                if (capture->character != opToken->token_value.character)
                    return 0; /* Wrong value */
            }
            else { /* Not mapped yet - map it */
                capture->character_token = opToken;
                capture->character = opToken->token_value.character;
            }
            return 1;

        case 'f': /* Float */
            if (opToken->token_type != FLOAT ) return 0; /* Wrong Type */
            if (capture->real_token) { /* Already Mapped - checked consistent */
                if (capture->real != opToken->token_value.real)
                    return 0; /* Wrong value */
            }
            else { /* Not mapped yet - map it */
                capture->real_token = opToken;
                capture->real = opToken->token_value.real;
            }
            return 1;

        case 'l': /* Label */
            /* The l and b tokens are intrinsically linked - "quantum!" - different
             * token types but have matching values */
            if (opToken->token_type != LABEL ) return 0; /* Wrong Type */
            if (capture->label_token) { /* Already Mapped - checked consistent */
                if (strcmp(capture->label, (char*)opToken->token_value.string) != 0)
                    return 0; /* Wrong value */
            }
            else { /* Not mapped yet - map it */
                if (capture->branch_token) { /* Already Mapped branch - checked consistent */
                    if (strcmp(capture->branch, (char*)opToken->token_value.string) != 0)
                        return 0; /* Wrong value */
                }
                capture->label_token = opToken;
                capture->label = (char*)opToken->token_value.string;
            }
            return 1;

        case 'b': /* BRANCH */
            /* The l and b tokens are intrinsically linked - "quantum!" - different
             * token types but have matching values */
            if (opToken->token_type != ID ) return 0; /* Wrong Type */
            if (capture->branch_token) { /* Already Mapped - checked consistent */
                if (strcmp(capture->branch, (char*)opToken->token_value.string) != 0)
                    return 0; /* Wrong value */
            }
            else { /* Not mapped yet - map it */
                if (capture->label_token) { /* Already Mapped - checked consistent */
                    if (strcmp(capture->label, (char*)opToken->token_value.string) != 0)
                        return 0; /* Wrong value */
                }
                capture->branch_token = opToken;
                capture->branch = (char*)opToken->token_value.string;
            }
            return 1;

        case 'p': /* PROCEDURE */
            if (opToken->token_type != FUNC ) return 0; /* Wrong Type */
            if (capture->proc_token) { /* Already Mapped - checked consistent */
                if (strcmp(capture->proc, (char*)opToken->token_value.string) != 0)
                    return 0; /* Wrong value */
            }
            else { /* Not mapped yet - map it */
                capture->proc_token = opToken;
                capture->proc = (char*)opToken->token_value.string;
            }
            return 1;

        case 0:  /* Check nulls match - We know opToken is not null so not a match */
        default: /* Something is wrong */
            return 0;
    }
}

/* Checks if an instruction can map a rule
 * return 1 if it can map, 0 otherwise */
static int can_map_instruction(op_map *map, instruction_queue *instruction, rule *rule) {
    size_t operand_count;
    size_t operand_index;

    switch (rule->in.inst_type) {
        case OP_CODE:
            if (instruction->instrType != OP_CODE)
                return 0; /* Not a normal instruction */

            if (strcmp((char *) (instruction->instrToken->token_value.string), rule->in.instruction) != 0)
                return 0; /* Not the right instruction */

            operand_count = pattern_operand_count(&rule->in);
            if (instruction->operandCount != operand_count) return 0;
            for (operand_index = 0; operand_index < operand_count; operand_index++) {
                operand_pattern operand = pattern_operand(&rule->in, operand_index);
                if (!can_map_operand(map,
                                     rxas_queue_operand(instruction, operand_index),
                                     operand.type, operand.number)) return 0;
            }

            return 1;

        case ASM_LABEL:
            if (instruction->instrType != ASM_LABEL)
                return 0; /* Not a label */

            if (!can_map_operand(map, instruction->instrToken,
                             'l', rule->in.opnum1))
                return 0;
            return 1;

        case TRACE_EVENT:
            return trace_event_matches_mapped_register(map, instruction, rule->in.optype1, rule->in.opnum1);

        default:
            return 0;
    }
}

/* Maps an instruction against a rule
 * Returns 1 on success, 0 if the map fails. *map may be changed on either case */
static int map_instruction(op_map *map, instruction_queue *instruction, rule *rule) {
    size_t operand_count;
    size_t operand_index;

    switch (rule->in.inst_type) {
        case OP_CODE:
            if (instruction->instrType != OP_CODE)
                return 0; /* Not a normal instruction */

            if (strcmp((char *) (instruction->instrToken->token_value.string), rule->in.instruction) != 0)
                return 0; /* Not the right instruction */

            operand_count = pattern_operand_count(&rule->in);
            if (instruction->operandCount != operand_count) return 0;
            for (operand_index = 0; operand_index < operand_count; operand_index++) {
                operand_pattern operand = pattern_operand(&rule->in, operand_index);
                if (!map_operand(map,
                                 rxas_queue_operand(instruction, operand_index),
                                 operand.type, operand.number)) return 0;
            }

            return 1;

        case ASM_LABEL:
            if (instruction->instrType != ASM_LABEL)
                return 0; /* Not a label */

            if (!map_operand(map, instruction->instrToken,
                                 'l', rule->in.opnum1))
                return 0;
            return 1;

        case TRACE_EVENT:
            return trace_event_matches_mapped_register(map, instruction, rule->in.optype1, rule->in.opnum1);

        default:
            return 0;
    }
}

/* Returns the mapped token for a rule */
static Assembler_Token* mapped_token(Assembler_Context *context, op_map *map, char op_type, size_t op_num) {
    Assembler_Token *t;
    op_capture *capture = op_map_capture(map, op_num);
    char buffer[20];

    switch(op_type) {
        case 'r': /* Register */
            return capture->reg_token;

        case 'i': /* Integer */
            return capture->integer_token;

        case 's': /* String */
            return capture->string_token;

        case 'h': /* Hex (Binary) */
            return capture->binary_token;

        case 'd': /* Decimal */
            return capture->decimal_token;

        case 'c': /* Char */
            return capture->character_token;

        case 'f': /* Float */
            return capture->real_token;

        case 'l': /* Label == Branch */
            t = capture->label_token;
            if (t == 0) {
                /* Special functionality for labels / branches
                 * if label has not been defined in an input rule then a
                 * unique label token is created */

                /* If the intrinsically linked branch id is set make a pair */
                t = capture->branch_token;
                if (t) t = rxas_tid(context, t, (char *) t->token_value.string);

                    /* Otherwise make a unique label - note that as it does not start with
                     * a letter, it cannot be a duplicate of a label from the
                     * rxas source file */
                else {
                    snprintf(buffer, 20, "%d", context->optimiser_counter++);
                    t = rxas_tid(context, NULL, buffer);
                }
                /* Store the created token */
                t->token_type = LABEL;
                capture->label_token = t;
            }
            return t;

        case 'b': /* Branch == Label */
            t = capture->branch_token;
            if (t == 0) {
                /* Special functionality for labels / branches
                 * if branch id has not been defined in an input rule then a
                 * unique branch token is created */

                /* If the intrinsically linked label is set make a pair */
                t = capture->label_token;
                if (t) t = rxas_tid(context, t, (char *) t->token_value.string);

                /* Otherwise make a unique label - note that as it does not start with
                 * a letter, it cannot be a duplicate of a label from the
                 * rxas source file */
                else {
                    snprintf(buffer, 20, "%d", context->optimiser_counter++);
                    t = rxas_tid(context, NULL, buffer);
                }
                /* Store the created token */
                capture->branch_token = t;
            }
            return t;

        case 'p': /* Procedure */
            return capture->proc_token;

        case 0:   /* Check nulls match */
        default:  /* Something wrong */
            return 0;
    }
}

static Assembler_Token **mapped_pattern_tokens(Assembler_Context *context,
                                               op_map *map,
                                               const instruction_pattern *pattern,
                                               size_t *operand_count_out) {
    size_t operand_count = pattern_operand_count(pattern);
    Assembler_Token **tokens = 0;
    size_t i;

    if (operand_count) {
        tokens = malloc(operand_count * sizeof(*tokens));
        if (!tokens) {
            RX_PANIC_OOM("malloc rxas optimiser output operands",
                         operand_count * sizeof(*tokens), 0);
        }
        for (i = 0; i < operand_count; i++) {
            operand_pattern operand = pattern_operand(pattern, i);
            tokens[i] = mapped_token(context, map, operand.type, operand.number);
        }
    }
    *operand_count_out = operand_count;
    return tokens;
}

/* Optimise a rule starting from a specific instruction
 * returns 1 if the rule was successfully applied */
static int optimise_rule(Assembler_Context *context, op_map *map, rule *r, int inst_no) {
    int inst_no2;
    rule *start_rule;

    start_rule = r;

    /* Clear Map */
    op_map_reset(map);

    /* First check if the current instruction maps to the first rule  */
    if (map_instruction(map, &context->optimiser_queue[inst_no], r) != 1)
        return 0;

    map->inst_mapped[inst_no] = r;
    r++;

    /* Process next input rules */
    while (r->flag != END_OF_RULE && inst_no < context->optimiser_queue_items) {
        for (inst_no++; inst_no < context->optimiser_queue_items; inst_no++) {
            /* Check if it can match */
            if (can_map_instruction(map, &context->optimiser_queue[inst_no],r) == 1) {
                /* Can match - so make it so! */
                map_instruction(map, &context->optimiser_queue[inst_no], r);
                map->inst_mapped[inst_no] = r;
                r++;
            } else {
                /* Not a match - we need to check that skipping the instruction does not break the rule */
                if ((r->flag == NO_GAP || r->flag == NO_HAZARD) &&
                    instruction_is_relevant(map, &context->optimiser_queue[inst_no])) {
                    return 0;
                }

                if (    context->optimiser_queue[inst_no].instrType == OP_CODE ||
                        context->optimiser_queue[inst_no].instrType == ASM_LABEL ) {
                    /* Non-value metadata is ignored; relevant metadata was handled above. */

                    if (r->flag == NO_GAP) return 0; /* No gap allowed! */
                    if (r->flag == NO_HAZARD) {
                        /* Is it a barrier instruction like a branch or procedure call? */
                        if (is_rule_barrier(&context->optimiser_queue[inst_no]))
                            return 0;

                        /* Is the instruction relevant (using some of the mapped registers) this
                         * also blocks the rule. */
                        if (instruction_is_relevant(map, &context->optimiser_queue[inst_no]))
                            return 0;
                    }
                }
            }
        }
    }

    if (r->flag == END_OF_RULE) {
        debug_rule_accept(context, map, start_rule);

        /* A match! We need to apply the output rule */
        /* Make sure inst_no is in range */
        if (inst_no >= context->optimiser_queue_items)
            inst_no = (int)context->optimiser_queue_items - 1;
        while (inst_no >= 0) {
            r = map->inst_mapped[inst_no];
            if (r) {
                /* Main output instruction */
                /*   r->in.instruction    which will be replaced
                 *   r->out.instruction   replacement instruction(s)
                 */
                switch (r->out.inst_type) {
                    case OP_CODE:
                    {
                        Assembler_Token **replacementOperands;
                        size_t replacementOperandCount;
                        context->optimiser_queue[inst_no].instrType = OP_CODE;
                        context->optimiser_queue[inst_no].instrToken =
                                rxas_tid(context,
                                         context->optimiser_queue[inst_no].instrToken,
                                         r->out.instruction);
                        replacementOperands = mapped_pattern_tokens(
                                context, map, &r->out, &replacementOperandCount);
                        rxas_set_queue_operands(context,
                                                &context->optimiser_queue[inst_no],
                                                replacementOperands,
                                                replacementOperandCount);
                        free(replacementOperands);
                        break;
                    }

                    case ASM_LABEL:
                    {
                        Assembler_Token *labelToken = mapped_token(context, map, 'l', r->out.opnum1);
                        rxas_free_queue_item(&context->optimiser_queue[inst_no]);
                        memset(&context->optimiser_queue[inst_no], 0, sizeof(instruction_queue));
                        context->optimiser_queue[inst_no].instrType = ASM_LABEL;
                        context->optimiser_queue[inst_no].instrToken = labelToken;
                        break;
                    }

                    default:
                        /* No - output rule so remove instruction from the queue */
                        rxas_free_queue_item(&context->optimiser_queue[inst_no]);
                        if ((int)context->optimiser_queue_items - (int)inst_no - 1 > 0) {
                            memmove(&context->optimiser_queue[inst_no],
                                    &context->optimiser_queue[inst_no + 1],
                                    sizeof(instruction_queue) *
                                    (context->optimiser_queue_items - inst_no - 1));
                        }
                        /* One less instruction in the queue */
                        context->optimiser_queue_items--;
                        memset(&context->optimiser_queue[context->optimiser_queue_items], 0,
                               sizeof(instruction_queue));
                }

                /* Secondary output instruction */
                switch (r->out2.inst_type) {
                    case OP_CODE:
                    {
                        Assembler_Token *baseToken = context->optimiser_queue[inst_no].instrToken;
                        Assembler_Token **replacementOperands;
                        size_t replacementOperandCount;
                        /* Insert instruction in the queue */
                        inst_no2 = inst_no + 1;
                        if ((int)context->optimiser_queue_items - inst_no2 > 0) {
                            memmove(&context->optimiser_queue[inst_no2 + 1],
                                    &context->optimiser_queue[inst_no2],
                                    sizeof(instruction_queue) *
                                    (context->optimiser_queue_items - inst_no2));
                        }
                        context->optimiser_queue_items++;

                        /* Add the instruction */
                        memset(&context->optimiser_queue[inst_no2], 0, sizeof(instruction_queue));
                        context->optimiser_queue[inst_no2].instrType = OP_CODE;
                        context->optimiser_queue[inst_no2].instrToken =
                                rxas_tid(context, baseToken, r->out2.instruction);
                        replacementOperands = mapped_pattern_tokens(
                                context, map, &r->out2, &replacementOperandCount);
                        rxas_set_queue_operands(context,
                                                &context->optimiser_queue[inst_no2],
                                                replacementOperands,
                                                replacementOperandCount);
                        free(replacementOperands);
                        break;
                    }

                    case ASM_LABEL:
                    {
                        Assembler_Token *labelToken = mapped_token(context, map, 'l', r->out2.opnum1);
                        /* Insert instruction in the queue */
                        inst_no2 = inst_no + 1;
                        if ((int)context->optimiser_queue_items - inst_no2 > 0) {
                            memmove(&context->optimiser_queue[inst_no2 + 1],
                                    &context->optimiser_queue[inst_no2],
                                    sizeof(instruction_queue) *
                                    (context->optimiser_queue_items - inst_no2));
                        }
                        context->optimiser_queue_items++;

                        /* Add the instruction */
                        memset(&context->optimiser_queue[inst_no2], 0, sizeof(instruction_queue));
                        context->optimiser_queue[inst_no2].instrType = ASM_LABEL;
                        context->optimiser_queue[inst_no2].instrToken = labelToken;
                        break;
                    }

                    default: ; /* No secondary instruction - nothing to be done */
                }

            }
            inst_no--;
        }
        return 1;
    }

    return 0; /* Not a match - ran out of instructions */
}

/* Optimise a rule across the queue of instructions
 * Updates the rule pointer to the start of the next rule
 * returns 1 if the rule was successfully applied */
static int optimise_rule_in_queue(Assembler_Context *context, rule **r ) {
    int i;
    op_map map = {0};
    int result = 0;

    /* Work down each instruction as a start point */
    for (i=0; i<context->optimiser_queue_items; i++) {
        if (!strcmp((char*)(context->optimiser_queue[i].instrToken->token_value.string),
                    (*r)->in.instruction)) {
           if (optimise_rule(context, &map, *r, i)) {
               result = 1;
               break;
           }
        }
    }

    /* Skip to the next rule start */
    while ((*r)->flag != END_OF_RULE) (*r)++;
    (*r)++;

    op_map_free(&map);
    return result;
}

/* The metadata owner admits only nonfailing integer-component identities.
 * No payload/alias/point theorem is needed; register tokens keep their banks.
 * Source/TRACE/control records stay in place when a self-identity disappears. */
static int optimise_integer_identities(Assembler_Context *context) {
    size_t i, kept = 0, count = context->optimiser_queue_items;
    int changed = 0;
    for (i = 0; i < count; i++) {
        instruction_queue *item = &context->optimiser_queue[i];
        Assembler_Token *destination, *source, *literal;
        Assembler_Token *replacement[2];
        const OpInfo *op;
        unsigned int identity, source_operand, literal_operand;
        if (item->instrType != OP_CODE ||
                item->operandCount != 3) goto keep;
        destination = rxas_queue_operand(item, 0);
        source = rxas_queue_operand(item, 1);
        literal = rxas_queue_operand(item, 2);
        if (operand_type(destination) != OP_REG || operand_type(source) != OP_REG ||
                !literal || literal->token_type != INT ||
                (literal->token_value.integer != 0 && literal->token_value.integer != 1))
            goto keep;
        op = find_optimiser_opcode(item);
        identity = op ? rxop_integer_identity(op->opcode) : 0u;
        if (!identity) goto keep;
        source_operand = identity & RXOP_INTEGER_IDENTITY_SOURCE_MASK;
        literal_operand = (identity >> RXOP_INTEGER_IDENTITY_LITERAL_SHIFT) & 15u;
        if (!source_operand || source_operand > item->operandCount ||
                !literal_operand || literal_operand > item->operandCount)
            goto keep;
        source = rxas_queue_operand(item, source_operand - 1u);
        literal = rxas_queue_operand(item, literal_operand - 1u);
        if (literal->token_value.integer !=
                (rxinteger)(identity >> RXOP_INTEGER_IDENTITY_VALUE_SHIFT))
            goto keep;
        changed = 1;
        if (destination->token_type == source->token_type &&
                destination->token_value.integer == source->token_value.integer) {
            rxas_free_queue_item(item);
            continue;
        }
        replacement[0] = destination; replacement[1] = source;
        item->instrToken = rxas_tid(context, item->instrToken, "icopy");
        rxas_set_queue_operands(context, item, replacement, 2);
keep:
        if (kept != i) context->optimiser_queue[kept] = *item;
        kept++;
    }
    /* One stable compaction preserves every metadata/control row and avoids
     * shifting a large queue once for each self-identity in a run. */
    if (kept != count) {
        memset(&context->optimiser_queue[kept], 0, sizeof(*context->optimiser_queue) * (count - kept));
        context->optimiser_queue_items = kept;
    }
    return changed;
}

static void optimise(Assembler_Context *context) {
    rule *r;
    int changed;
    do {
        changed = optimise_integer_identities(context);
        r = &rules[0];
        while (r->flag != END_OF_RULE)
            if (optimise_rule_in_queue(context, &r)) changed = 1;
    } while (changed);
}

/* Execute Queued Item */
static void executeQueuedItem(Assembler_Context *context, instruction_queue *item) {

    switch  (item->instrType) {
        case ASM_LABEL:
            rxaslabl(context, item->instrToken);
            break;
        case OP_CODE:
            rxasgenv(context, item->instrToken, item->operandTokens, item->operandCount);
            break;
        case FUNC_META:
            /* Queue Function Metadata */
            rxasmefu(context, item->instrToken, item->operand1Token, item->operand2Token,
                     item->operand3Token, item->operand4Token);
            break;
        case CONST_META:
            /* Queue Constant Metadata */
            rxasmect(context, item->instrToken, item->operand1Token, item->operand2Token,
                     item->operand3Token);
            break;
        case CLEAR_META:
            /* Queue Clear Metadata */
            rxasmecl(context, item->instrToken);
            break;
        case REG_META:
            /* Queue Register Metadata */
            rxasmere(context, item->instrToken, item->operand1Token, item->operand2Token,
                     item->operand3Token);
            break;
        case CLASS_META:
            /* Queue Class Metadata */
            rxasmeclss(context, item->instrToken, item->operand1Token, item->operand2Token);
            break;
        case ATTR_META:
            /* Queue Attribute Metadata */
            rxasmeattr(context, item->instrToken, item->operand1Token, item->operand2Token, item->operand3Token);
            break;
        case INTERFACE_META:
            rxasmeintf(context, item->instrToken, item->operand1Token, item->operand2Token);
            break;
        case IMPLEMENTS_META:
            rxasmeimpl(context, item->instrToken, item->operand1Token);
            break;
        case MEMBER_META:
            rxasmememb(context, item->instrToken, item->operand1Token, item->operand2Token, item->operand3Token, item->operand4Token);
            break;
        case INLINE_META:
            rxasmeil(context, item->instrToken, item->operand1Token, item->operand2Token);
            break;
        case SRC_STEP:
            /* Queue Source Step */
            rxasmestp(context, item->instrToken, item->operand1Token, item->operand2Token,
                      item->operand3Token, item->operand4Token, item->operand5Token,
                      item->operand6Token, item->operand7Token);
            break;
        case TRACE_EVENT:
            /* Queue Trace Event */
            rxasmete(context, item->instrToken, item->operand1Token, item->operand2Token,
                     item->operand3Token, item->operand4Token, item->operand5Token,
                     item->operand6Token, item->operand7Token, item->operand8Token,
                     item->operand9Token, item->operand10Token);
            break;
        default:;
    }
}

void rxas_reserve_procedure_queue(Assembler_Context *context, size_t required) {
    size_t new_capacity;
    instruction_queue *new_queue;

    if (required <= context->procedure_queue_capacity) return;
    new_capacity = context->procedure_queue_capacity
            ? context->procedure_queue_capacity : 64;
    while (new_capacity < required) new_capacity *= 2;
    new_queue = realloc(context->procedure_queue,
                        new_capacity * sizeof(*new_queue));
    if (!new_queue) {
        RX_PANIC_OOM("realloc rxas procedure optimiser stream",
                     new_capacity * sizeof(*new_queue),
                     context && context->file_name ? context->file_name : 0);
    }
    memset(new_queue + context->procedure_queue_capacity, 0,
           (new_capacity - context->procedure_queue_capacity) * sizeof(*new_queue));
    context->procedure_queue = new_queue;
    context->procedure_queue_capacity = new_capacity;
}

/* Move the stable head of the bounded local peephole into the transient
 * procedure stream. The variable operand vector moves with the record. */
static void retire_oldest_queue_item(Assembler_Context *context) {
    instruction_queue *destination;

    if (!context->optimiser_queue_items) return;
    rxas_reserve_procedure_queue(context, context->procedure_queue_items + 1);
    destination = &context->procedure_queue[context->procedure_queue_items++];
    *destination = context->optimiser_queue[0];

    if (context->optimiser_queue_items > 1) {
        memmove(&context->optimiser_queue[0],
                &context->optimiser_queue[1],
                sizeof(instruction_queue) * (context->optimiser_queue_items - 1));
    }
    context->optimiser_queue_items--;
    memset(&context->optimiser_queue[context->optimiser_queue_items], 0,
           sizeof(instruction_queue));
}

static void queue_instruction_ext_full(Assembler_Context *context, enum queue_item_type type,
                                       Assembler_Token *instrToken, Assembler_Token *operand1Token, Assembler_Token *operand2Token,
                                       Assembler_Token *operand3Token, Assembler_Token *operand4Token, Assembler_Token *operand5Token,
                                       Assembler_Token *operand6Token, Assembler_Token *operand7Token,
                                       Assembler_Token *operand8Token, Assembler_Token *operand9Token,
                                       Assembler_Token *operand10Token) {

    /* Remove old instructions to get queue down to the target length */
    /* Note that instruction rules can add instructions to the queue  */
    while (context->optimiser_queue_items >= OPTIMISER_TARGET_MAX_QUEUE_SIZE) {
        retire_oldest_queue_item(context);
    }

    /* Add to the end of the queue */
    memset(&context->optimiser_queue[context->optimiser_queue_items], 0,
           sizeof(instruction_queue));
    context->optimiser_queue[context->optimiser_queue_items].instrType = type;
    context->optimiser_queue[context->optimiser_queue_items].instrToken = instrToken;
    context->optimiser_queue[context->optimiser_queue_items].operand1Token = operand1Token;
    context->optimiser_queue[context->optimiser_queue_items].operand2Token = operand2Token;
    context->optimiser_queue[context->optimiser_queue_items].operand3Token = operand3Token;
    context->optimiser_queue[context->optimiser_queue_items].operand4Token = operand4Token;
    context->optimiser_queue[context->optimiser_queue_items].operand5Token = operand5Token;
    context->optimiser_queue[context->optimiser_queue_items].operand6Token = operand6Token;
    context->optimiser_queue[context->optimiser_queue_items].operand7Token = operand7Token;
    context->optimiser_queue[context->optimiser_queue_items].operand8Token = operand8Token;
    context->optimiser_queue[context->optimiser_queue_items].operand9Token = operand9Token;
    context->optimiser_queue[context->optimiser_queue_items].operand10Token = operand10Token;
    context->optimiser_queue_items++;

    /* Optimise */
    optimise(context);
}

static void queue_opcode(Assembler_Context *context,
                         Assembler_Token *instrToken,
                         Assembler_Token *const *operandTokens,
                         size_t operandCount) {
    instruction_queue *item;

    while (context->optimiser_queue_items >= OPTIMISER_TARGET_MAX_QUEUE_SIZE) {
        retire_oldest_queue_item(context);
    }

    item = &context->optimiser_queue[context->optimiser_queue_items++];
    memset(item, 0, sizeof(*item));
    item->instrType = OP_CODE;
    item->instrToken = instrToken;
    rxas_set_queue_operands(context, item, operandTokens, operandCount);
    optimise(context);
}

static void queue_instruction_ext(Assembler_Context *context, enum queue_item_type type,
                                  Assembler_Token *instrToken, Assembler_Token *operand1Token, Assembler_Token *operand2Token,
                                  Assembler_Token *operand3Token, Assembler_Token *operand4Token, Assembler_Token *operand5Token,
                                  Assembler_Token *operand6Token, Assembler_Token *operand7Token) {
    queue_instruction_ext_full(context, type, instrToken, operand1Token, operand2Token,
                               operand3Token, operand4Token, operand5Token,
                               operand6Token, operand7Token, 0, 0, 0);
}

static void queue_trace_event(Assembler_Context *context,
                              Assembler_Token *kind, Assembler_Token *mode_mask,
                              Assembler_Token *value_source, Assembler_Token *value_type,
                              Assembler_Token *register_type, Assembler_Token *value_ref,
                              Assembler_Token *source_step, Assembler_Token *clause,
                              Assembler_Token *flags, Assembler_Token *symbol,
                              Assembler_Token *resolved_name) {
    queue_instruction_ext_full(context, TRACE_EVENT, kind, mode_mask, value_source, value_type,
                               register_type, value_ref, source_step, clause,
                               flags, symbol, resolved_name);
}

static void queue_instruction(Assembler_Context *context, enum queue_item_type type,
                              Assembler_Token *instrToken, Assembler_Token *operand1Token, Assembler_Token *operand2Token,
                              Assembler_Token *operand3Token, Assembler_Token *operand4Token, Assembler_Token *operand5Token) {
    queue_instruction_ext(context, type, instrToken, operand1Token, operand2Token,
                          operand3Token, operand4Token, operand5Token, 0, 0);
}

/* Queue code for the keyhole optimiser */
void rxasquev(Assembler_Context *context, Assembler_Token *instrToken,
              Assembler_Token *const *operandTokens, size_t operandCount) {
    promote_floats_to_decimalsv(instrToken, operandTokens, operandCount);
    if (context->optimise) {
        queue_opcode(context, instrToken, operandTokens, operandCount);
    } else {
        rxasgenv(context, instrToken, operandTokens, operandCount);
    }
}

void rxasque_span(Assembler_Context *context, Assembler_Token *instrToken,
                  Assembler_Token *lastOperandToken) {
    Assembler_Token **operands = 0;
    Assembler_Token *operand = instrToken ? instrToken->token_next : 0;
    size_t operandCount = 0;
    size_t capacity = 0;

    while (operand) {
        if (operandCount == capacity) {
            size_t newCapacity = capacity ? capacity * 2 : 4;
            Assembler_Token **newOperands = realloc(operands,
                                                     newCapacity * sizeof(*newOperands));
            if (!newOperands) {
                free(operands);
                RX_PANIC_OOM("realloc rxas parsed operands",
                             newCapacity * sizeof(*newOperands),
                             context && context->file_name ? context->file_name : 0);
            }
            operands = newOperands;
            capacity = newCapacity;
        }
        operands[operandCount++] = operand;
        if (operand == lastOperandToken) break;
        operand = operand->token_next;
        if (operand) operand = operand->token_next; /* Skip the comma. */
    }

    rxasquev(context, instrToken, operands, operandCount);
    free(operands);
}

/* Queue opcode  */
void rxasque0(Assembler_Context *context, Assembler_Token *instrToken) {
    rxasquev(context, instrToken, 0, 0);
}

/* Queue opcode  */
void rxasque1(Assembler_Context *context, Assembler_Token *instrToken, Assembler_Token *operand1Token) {
    Assembler_Token *operands[] = {operand1Token};
    rxasquev(context, instrToken, operands, 1);
}

/* Queue opcode  */
void rxasque2(Assembler_Context *context, Assembler_Token *instrToken, Assembler_Token *operand1Token,
              Assembler_Token *operand2Token) {
    Assembler_Token *operands[] = {operand1Token, operand2Token};
    rxasquev(context, instrToken, operands, 2);
}

/* Queue opcode  */
void rxasque3(Assembler_Context *context, Assembler_Token *instrToken, Assembler_Token *operand1Token,
              Assembler_Token *operand2Token, Assembler_Token *operand3Token) {
    Assembler_Token *operands[] = {operand1Token, operand2Token, operand3Token};
    rxasquev(context, instrToken, operands, 3);
}

/* Queue Label */
void rxasqlbl(Assembler_Context *context, Assembler_Token *labelToken) {
    if (context->optimise) {
        queue_instruction(context, ASM_LABEL, labelToken, 0, 0, 0, 0, 0);
    }
    else rxaslabl(context, labelToken);
}

/* Queue Source Step */
void rxasqmstp(Assembler_Context *context, Assembler_Token *step, Assembler_Token *clause, Assembler_Token *flags,
               Assembler_Token *file, Assembler_Token *line, Assembler_Token *start, Assembler_Token *end,
               Assembler_Token *source) {
    if (context->optimise) {
        queue_instruction_ext(context, SRC_STEP, step, clause, flags, file, line, start, end, source);
    }
    else rxasmestp(context, step, clause, flags, file, line, start, end, source);
}

static int rxas_ascii_eq_ci(const char *a, const char *b) {
    if (!a || !b) return 0;
    while (*a && *b) {
        unsigned char ca = (unsigned char)*a++;
        unsigned char cb = (unsigned char)*b++;
        if (ca >= 'A' && ca <= 'Z') ca = (unsigned char)(ca - 'A' + 'a');
        if (cb >= 'A' && cb <= 'Z') cb = (unsigned char)(cb - 'A' + 'a');
        if (ca != cb) return 0;
    }
    return *a == 0 && *b == 0;
}

void rxasqmline(Assembler_Context *context, Assembler_Token *lineToken, Assembler_Token *fileToken) {
    uint32_t step_num;
    Assembler_Token *step, *clause, *flags, *zero, *empty;

    if (!lineToken || lineToken->token_value.integer < 1 ||
        (uint64_t)lineToken->token_value.integer > UINT32_MAX) {
        rxaserat(context, lineToken, ".line number must be in 1..4294967295");
        return;
    }
    if (fileToken) {
        context->last_line_file = fileToken;
    } else if (!context->last_line_file) {
        context->last_line_file = rxas_tstr(
                context, lineToken, context->file_name ? context->file_name : "");
    }
    if (context->next_line_step_id < UINT32_MAX) {
        context->next_line_step_id++;
    }
    step_num = context->next_line_step_id;
    step = rxas_tint(context, lineToken, (rxinteger)step_num);
    clause = rxas_tint(context, lineToken, (rxinteger)step_num);
    flags = rxas_tint(context, lineToken,
                      (rxinteger)(RXBIN_SOURCE_AUTHORED | RXBIN_SOURCE_EXACT));
    zero = rxas_tint(context, lineToken, 0);
    empty = rxas_tstr(context, lineToken, "");
    rxasqmstp(context, step, clause, flags, context->last_line_file,
              lineToken, zero, zero, empty);
}

void rxasqmtask(Assembler_Context *context, Assembler_Token *symbol, Assembler_Token *kindToken) {
    const char *option_str = ".task1";
    Assembler_Token *option_tok;

    if (!symbol || ((const char *)symbol->token_value.string)[0] == '\0') {
        rxaserat(context, symbol, ".task requires a non-empty callable symbol");
        return;
    }
    if (kindToken) {
        if (kindToken->token_type == INT) {
            if (kindToken->token_value.integer == 1) option_str = ".task1";
            else if (kindToken->token_value.integer == 2) option_str = ".task2";
            else if (kindToken->token_value.integer == 3) option_str = ".task3";
            else {
                rxaserat(context, kindToken,
                         "Task target kind must be 1 (procedure), 2 (method) or 3 (factory)");
                return;
            }
        } else {
            const char *k = (const char *)kindToken->token_value.string;
            if (rxas_ascii_eq_ci(k, "procedure") || strcmp(k, "1") == 0 || strcmp(k, ".task1") == 0) {
                option_str = ".task1";
            } else if (rxas_ascii_eq_ci(k, "method") || strcmp(k, "2") == 0 || strcmp(k, ".task2") == 0) {
                option_str = ".task2";
            } else if (rxas_ascii_eq_ci(k, "factory") || strcmp(k, "3") == 0 || strcmp(k, ".task3") == 0) {
                option_str = ".task3";
            } else {
                rxaserat(context, kindToken,
                         "Task target kind must be procedure, method, factory or 1..3");
                return;
            }
        }
    }
    option_tok = rxas_tstr(context, symbol, option_str);
    rxasqmil(context, symbol, option_tok, 0);
}

/* Queue Trace Event */
void rxasqmte(Assembler_Context *context, Assembler_Token *kind, Assembler_Token *mode_mask,
              Assembler_Token *value_source, Assembler_Token *value_type, Assembler_Token *register_type,
              Assembler_Token *value_ref, Assembler_Token *source_step, Assembler_Token *clause,
              Assembler_Token *flags, Assembler_Token *symbol, Assembler_Token *resolved_name) {
    if (!rxas_trace_source_allowed(context, value_source)) return;
    if (context->optimise) {
        queue_trace_event(context, kind, mode_mask, value_source, value_type, register_type, value_ref,
                          source_step, clause, flags, symbol, resolved_name);
    }
    else rxasmete(context, kind, mode_mask, value_source, value_type, register_type, value_ref,
                  source_step, clause, flags, symbol, resolved_name);
}

/* Queue Function Metadata */
void rxasqmfu(Assembler_Context *context, Assembler_Token *symbol, Assembler_Token *option, Assembler_Token *type, Assembler_Token *func, Assembler_Token *args) {
    if (context->optimise) {
        queue_instruction(context, FUNC_META, symbol, option, type, func, args, 0);
    }
    else rxasmefu(context, symbol, option, type, func, args);
}

/* Queue Register Metadata */
void rxasqmre(Assembler_Context *context, Assembler_Token *symbol, Assembler_Token *option, Assembler_Token *type, Assembler_Token *reg) {
    if (context->optimise) {
        queue_instruction(context, REG_META, symbol, option, type, reg, 0, 0);
    }
    else rxasmere(context, symbol, option, type, reg);
}

/* Queue Constant Metadata */
void rxasqmct(Assembler_Context *context, Assembler_Token *symbol, Assembler_Token *option, Assembler_Token *type, Assembler_Token *constant) {
    if (context->optimise) {
        queue_instruction(context, CONST_META, symbol, option, type, constant, 0, 0);
    }
    else rxasmect(context, symbol, option, type, constant);
}

/* Queue Class Metadata */
void rxasqmclss(Assembler_Context *context, Assembler_Token *symbol, Assembler_Token *option, Assembler_Token *type) {
    if (context->optimise) {
        queue_instruction(context, CLASS_META, symbol, option, type, 0, 0, 0);
    }
    else rxasmeclss(context, symbol, option, type);
}

/* Queue Attribute Metadata */
void rxasqmattr(Assembler_Context *context, Assembler_Token *symbol, Assembler_Token *option, Assembler_Token *type, Assembler_Token *reg) {
    if (context->optimise) {
        queue_instruction(context, ATTR_META, symbol, option, type, reg, 0, 0);
    }
    else rxasmeattr(context, symbol, option, type, reg);
}

void rxasqmintf(Assembler_Context *context, Assembler_Token *symbol, Assembler_Token *option, Assembler_Token *type) {
    if (context->optimise) {
        queue_instruction(context, INTERFACE_META, symbol, option, type, 0, 0, 0);
    }
    else rxasmeintf(context, symbol, option, type);
}

void rxasqmimpl(Assembler_Context *context, Assembler_Token *symbol, Assembler_Token *interface_symbol) {
    if (context->optimise) {
        queue_instruction(context, IMPLEMENTS_META, symbol, interface_symbol, 0, 0, 0, 0);
    }
    else rxasmeimpl(context, symbol, interface_symbol);
}

void rxasqmmemb(Assembler_Context *context, Assembler_Token *owner, Assembler_Token *kind, Assembler_Token *member, Assembler_Token *type, Assembler_Token *args) {
    if (context->optimise) {
        queue_instruction(context, MEMBER_META, owner, kind, member, type, args, 0);
    }
    else rxasmememb(context, owner, kind, member, type, args);
}

/* Queue Inline Metadata */
void rxasqmil(Assembler_Context *context, Assembler_Token *symbol, Assembler_Token *option, Assembler_Token *payload) {
    if (context->optimise) {
        queue_instruction(context, INLINE_META, symbol, option, payload, 0, 0, 0);
    }
    else rxasmeil(context, symbol, option, payload);
}

/* Queue Clear Metadata */
void rxasqmcl(Assembler_Context *context, Assembler_Token *symbol) {
    if (context->optimise) {
        queue_instruction(context, CLEAR_META, symbol, 0, 0, 0, 0, 0);
    }
    else rxasmecl(context, symbol);
}

static int bytecopy_is_passive_record(enum queue_item_type type, int allow_labels) {
    switch (type) {
        case EMPTY:
        case SRC_STEP:
        case TRACE_EVENT:
        case REG_META:
        case CLEAR_META:
            return 1;
        case ASM_LABEL:
            return allow_labels != 0;
        default:
            return 0;
    }
}

static int bytecopy_prev_opcode(const instruction_queue *items, size_t from,
                                int allow_labels, size_t *out_idx) {
    size_t i = from;
    while (i > 0) {
        i--;
        if (items[i].instrType == OP_CODE) {
            *out_idx = i;
            return 1;
        }
        if (!bytecopy_is_passive_record(items[i].instrType, allow_labels)) {
            return 0;
        }
    }
    return 0;
}

static int bytecopy_reg_equal(const Assembler_Token *a, const Assembler_Token *b) {
    if (!a || !b || a->token_type != b->token_type) return 0;
    if (a->token_type != RREG && a->token_type != AREG && a->token_type != GREG) {
        return 0;
    }
    return a->token_value.integer == b->token_value.integer;
}

static int bytecopy_is_owned_local(const Assembler_Context *context,
                                   const Assembler_Token *tok) {
    return tok && tok->token_type == RREG &&
           tok->token_value.integer >= 0 &&
           tok->token_value.integer < (rxinteger)context->current_locals;
}

static int bytecopy_is_owned_or_arg(const Assembler_Context *context,
                                    const Assembler_Token *tok) {
    return bytecopy_is_owned_local(context, tok) ||
           (tok && tok->token_type == AREG && tok->token_value.integer >= 1);
}

static int bytecopy_label_equal(const Assembler_Token *a, const Assembler_Token *b) {
    if (!a || !b) return 0;
    if ((a->token_type != ID && a->token_type != LABEL) ||
        (b->token_type != ID && b->token_type != LABEL)) {
        return 0;
    }
    return strcmp((const char *)a->token_value.string,
                  (const char *)b->token_value.string) == 0;
}

static int bytecopy_find_label_record(const instruction_queue *items, size_t count,
                                      const Assembler_Token *target,
                                      size_t *out_rec) {
    size_t i;
    if (!target || (target->token_type != ID && target->token_type != LABEL)) {
        return 0;
    }
    for (i = 0; i < count; i++) {
        if (items[i].instrType == ASM_LABEL &&
            bytecopy_label_equal(items[i].instrToken, target)) {
            *out_rec = i;
            return 1;
        }
    }
    return 0;
}

static void bytecopy_init_op(Assembler_Context *context,
                             instruction_queue *item,
                             Assembler_Token *from_tok,
                             const char *mnemonic,
                             Assembler_Token *op0,
                             Assembler_Token *op1,
                             Assembler_Token *op2) {
    Assembler_Token *ops[3];
    size_t n = 0;
    memset(item, 0, sizeof(*item));
    item->instrType = OP_CODE;
    item->instrToken = rxas_tid(context, from_tok, (char *)mnemonic);
    if (op0) ops[n++] = op0;
    if (op1) ops[n++] = op1;
    if (op2) ops[n++] = op2;
    rxas_set_queue_operands(context, item, ops, n);
}

static void bytecopy_init_label(instruction_queue *item,
                                Assembler_Token *label_tok) {
    memset(item, 0, sizeof(*item));
    item->instrType = ASM_LABEL;
    item->instrToken = label_tok;
}

static int bytecopy_check_entry(Assembler_Context *context,
                                const instruction_queue *items,
                                size_t count,
                                size_t resize_rec,
                                size_t hdr_rec,
                                size_t tail_rec) {
    size_t rec;
    for (rec = 0; rec < count; rec++) {
        const instruction_queue *item = &items[rec];
        if (item->instrType == ASM_LABEL && rec <= tail_rec && item->instrToken) {
            size_t tree_idx = 0;
            if (src_node(context->label_constants_tree,
                         (char *)item->instrToken->token_value.string,
                         &tree_idx)) {
                return 0;
            }
        }
        if (item->instrType != OP_CODE) continue;
        {
            const OpInfo *op = rxas_flow_resolve_opcode(context, item);
            RxOpEffects effects;
            RxOpSignalContract sig;
            size_t j;
            if (!op) return 0;
            effects = rxop_effects(op->opcode);
            sig = rxop_execution_signal_contract(op->opcode);
            if (effects.state != RXOP_EFFECT_CLASSIFIED) return 0;
            if ((effects.semantics & RXOP_SEM_INDIRECT_BRANCH) != 0) return 0;
            if (op->opcode == OP_METALOADCALLERADDR_REG ||
                op->opcode == OP_BPON_FUNC ||
                op->opcode == OP_BPON) {
                return 0;
            }
            if (rec < resize_rec) {
                if (effects.implicit != RXOP_IMPLICIT_NONE) return 0;
                if ((effects.semantics &
                     (RXOP_SEM_ALIAS_CREATE | RXOP_SEM_ALIAS_RELEASE |
                      RXOP_SEM_REFERENCE_CREATE | RXOP_SEM_REFERENCE_WRITE |
                      RXOP_SEM_CALL | RXOP_SEM_DYNAMIC_CALL)) != 0) {
                    return 0;
                }
                if ((sig.properties & RXOP_SIGNAL_PROP_POLICY_WRITE) != 0) {
                    return 0;
                }
            }
            for (j = 0; j < item->operandCount; j++) {
                size_t target_rec = 0;
                if (!rxop_effect_branch_target_operand(&effects, j)) continue;
                if (!bytecopy_find_label_record(
                        items, count, rxas_queue_operand(item, j), &target_rec)) {
                    return 0;
                }
                if (rec == tail_rec && target_rec == hdr_rec) continue;
                if (target_rec <= tail_rec &&
                    (target_rec >= resize_rec || rec > tail_rec)) {
                    return 0;
                }
            }
        }
    }
    return 1;
}

static int bytecopy_try_widen_at(Assembler_Context *context, size_t tail_rec,
                                 size_t *out_resize_rec) {
    instruction_queue *items = context->procedure_queue;
    size_t count = context->procedure_queue_items;
    size_t write_rec = 0, read_rec = 0, prev1_rec = 0, prev2_rec = 0;
    size_t test_after_rec = 0, test_rec = 0, compare_rec = 0;
    size_t bound_rec = 0, init_rec = 0, prev_m_rec = 0, resize_rec = 0;
    size_t hdr_rec = 0, exit_rec = 0, k;
    const OpInfo *op_tail, *op_write, *op_read, *op_test, *op_cmp, *op_bound;
    const OpInfo *op_init, *op_prev_m, *op_resize;
    int has_pos = 0, has_base = 0, has_measure = 0;
    rxinteger offset = 0;
    Assembler_Token *hdr_branch, *exit_branch;
    Assembler_Token *dst, *size, *idx, *lim, *chk, *pos = 0, *base = 0;
    Assembler_Token *oct, *input, *len_r = 0, *read_pos;
    rxinteger owned_regs[10];
    size_t owned_count = 0;
    instruction_queue inserted[32];
    size_t ins_count = 0;
    char wide_name[24];
    Assembler_Token *wide_branch, *wide_label, *from_tok;

    op_tail = rxas_flow_resolve_opcode(context, &items[tail_rec]);
    if (!op_tail || op_tail->opcode != OP_BCTP_ID_REG) return 0;

    if (!bytecopy_prev_opcode(items, tail_rec, 1, &write_rec)) return 0;
    op_write = rxas_flow_resolve_opcode(context, &items[write_rec]);
    if (!op_write || op_write->opcode != OP_BSETU8_REG_REG_REG) return 0;

    if (!bytecopy_prev_opcode(items, write_rec, 0, &read_rec)) return 0;
    op_read = rxas_flow_resolve_opcode(context, &items[read_rec]);
    if (!op_read || op_read->opcode != OP_BGETU8_REG_REG_REG) return 0;

    hdr_branch = rxas_queue_operand(&items[tail_rec], 0);
    idx = rxas_queue_operand(&items[tail_rec], 1);
    dst = rxas_queue_operand(&items[write_rec], 0);
    oct = rxas_queue_operand(&items[read_rec], 0);
    input = rxas_queue_operand(&items[read_rec], 1);
    read_pos = rxas_queue_operand(&items[read_rec], 2);

    if (!bytecopy_reg_equal(rxas_queue_operand(&items[write_rec], 1), idx) ||
        !bytecopy_reg_equal(rxas_queue_operand(&items[write_rec], 2), oct)) {
        return 0;
    }

    if (bytecopy_reg_equal(read_pos, idx)) {
        has_pos = 0;
        has_base = 0;
        offset = 0;
        test_after_rec = read_rec;
    } else {
        const OpInfo *op_p1;
        if (!bytecopy_prev_opcode(items, read_rec, 0, &prev1_rec)) return 0;
        op_p1 = rxas_flow_resolve_opcode(context, &items[prev1_rec]);
        if (!op_p1 || op_p1->opcode != OP_IADD_REG_REG_REG) return 0;
        pos = rxas_queue_operand(&items[prev1_rec], 0);
        if (!bytecopy_reg_equal(pos, read_pos)) return 0;
        {
            Assembler_Token *a1 = rxas_queue_operand(&items[prev1_rec], 1);
            Assembler_Token *a2 = rxas_queue_operand(&items[prev1_rec], 2);
            Assembler_Token *other = 0;
            if (bytecopy_reg_equal(a2, idx)) other = a1;
            else if (bytecopy_reg_equal(a1, idx)) other = a2;
            else return 0;

            if (bytecopy_reg_equal(other, pos)) {
                const OpInfo *op_p2;
                Assembler_Token *off_tok;
                if (!bytecopy_prev_opcode(items, prev1_rec, 0, &prev2_rec)) return 0;
                op_p2 = rxas_flow_resolve_opcode(context, &items[prev2_rec]);
                if (!op_p2 || op_p2->opcode != OP_IADD_REG_REG_INT) return 0;
                if (!bytecopy_reg_equal(rxas_queue_operand(&items[prev2_rec], 0), pos)) {
                    return 0;
                }
                base = rxas_queue_operand(&items[prev2_rec], 1);
                off_tok = rxas_queue_operand(&items[prev2_rec], 2);
                if (!off_tok || off_tok->token_type != INT ||
                    off_tok->token_value.integer < 0) {
                    return 0;
                }
                has_pos = 1;
                has_base = 1;
                offset = off_tok->token_value.integer;
                test_after_rec = prev2_rec;
            } else {
                has_pos = 1;
                has_base = 1;
                base = other;
                offset = 0;
                test_after_rec = prev1_rec;
            }
        }
    }

    if (!bytecopy_prev_opcode(items, test_after_rec, 0, &test_rec)) return 0;
    op_test = rxas_flow_resolve_opcode(context, &items[test_rec]);
    if (!op_test || op_test->opcode != OP_BRT_ID_REG) return 0;

    if (!bytecopy_prev_opcode(items, test_rec, 0, &compare_rec)) return 0;
    op_cmp = rxas_flow_resolve_opcode(context, &items[compare_rec]);
    if (!op_cmp || op_cmp->opcode != OP_IGT_REG_REG_REG) return 0;

    if (!bytecopy_prev_opcode(items, compare_rec, 1, &bound_rec)) return 0;
    op_bound = rxas_flow_resolve_opcode(context, &items[bound_rec]);
    if (!op_bound || op_bound->opcode != OP_ISUB_REG_REG_INT) return 0;

    if (!bytecopy_prev_opcode(items, bound_rec, 0, &init_rec)) return 0;
    op_init = rxas_flow_resolve_opcode(context, &items[init_rec]);
    if (!op_init || op_init->opcode != OP_LOAD_REG_INT) return 0;

    if (!bytecopy_prev_opcode(items, init_rec, 0, &prev_m_rec)) return 0;
    op_prev_m = rxas_flow_resolve_opcode(context, &items[prev_m_rec]);
    if (!op_prev_m) return 0;
    if (op_prev_m->opcode == OP_BLEN_REG_REG &&
        bytecopy_reg_equal(rxas_queue_operand(&items[prev_m_rec], 1), dst)) {
        has_measure = 1;
        len_r = rxas_queue_operand(&items[prev_m_rec], 0);
        if (!bytecopy_prev_opcode(items, prev_m_rec, 0, &resize_rec)) return 0;
    } else {
        has_measure = 0;
        resize_rec = prev_m_rec;
    }
    op_resize = rxas_flow_resolve_opcode(context, &items[resize_rec]);
    if (!op_resize || op_resize->opcode != OP_BRESIZE_REG_REG) return 0;

    if (!bytecopy_reg_equal(rxas_queue_operand(&items[resize_rec], 0), dst)) return 0;
    size = rxas_queue_operand(&items[resize_rec], 1);
    lim = rxas_queue_operand(&items[bound_rec], 0);
    chk = rxas_queue_operand(&items[compare_rec], 0);
    exit_branch = rxas_queue_operand(&items[test_rec], 0);

    if (!bytecopy_reg_equal(rxas_queue_operand(&items[init_rec], 0), idx)) return 0;
    if (rxas_queue_operand(&items[init_rec], 1)->token_value.integer != 0) return 0;
    if (!bytecopy_reg_equal(rxas_queue_operand(&items[bound_rec], 1), size)) return 0;
    if (rxas_queue_operand(&items[bound_rec], 2)->token_value.integer != 1) return 0;
    if (!bytecopy_reg_equal(rxas_queue_operand(&items[compare_rec], 1), idx) ||
        !bytecopy_reg_equal(rxas_queue_operand(&items[compare_rec], 2), lim) ||
        !bytecopy_reg_equal(rxas_queue_operand(&items[test_rec], 1), chk)) {
        return 0;
    }

    hdr_rec = SIZE_MAX;
    for (k = bound_rec + 1; k < compare_rec; k++) {
        if (items[k].instrType == ASM_LABEL &&
            bytecopy_label_equal(items[k].instrToken, hdr_branch)) {
            hdr_rec = k;
            break;
        }
    }
    if (hdr_rec == SIZE_MAX) return 0;
    for (k = hdr_rec + 1; k < compare_rec; k++) {
        if (!bytecopy_is_passive_record(items[k].instrType, 1)) return 0;
    }
    if (!bytecopy_find_label_record(items, count, exit_branch, &exit_rec) ||
        exit_rec <= tail_rec) {
        return 0;
    }

    if (!bytecopy_is_owned_local(context, dst) ||
        !bytecopy_is_owned_local(context, idx) ||
        !bytecopy_is_owned_local(context, lim) ||
        !bytecopy_is_owned_local(context, chk) ||
        !bytecopy_is_owned_local(context, oct)) {
        return 0;
    }
    owned_regs[owned_count++] = dst->token_value.integer;
    owned_regs[owned_count++] = idx->token_value.integer;
    owned_regs[owned_count++] = lim->token_value.integer;
    owned_regs[owned_count++] = chk->token_value.integer;
    owned_regs[owned_count++] = oct->token_value.integer;
    if (has_pos) {
        if (!bytecopy_is_owned_local(context, pos)) return 0;
        owned_regs[owned_count++] = pos->token_value.integer;
    }
    if (has_measure) {
        if (!bytecopy_is_owned_local(context, len_r)) return 0;
        owned_regs[owned_count++] = len_r->token_value.integer;
    }
    if (!bytecopy_is_owned_or_arg(context, input) ||
        !bytecopy_is_owned_or_arg(context, size) ||
        (has_base && !bytecopy_is_owned_or_arg(context, base))) {
        return 0;
    }
    if (input->token_type == RREG) owned_regs[owned_count++] = input->token_value.integer;
    if (size->token_type == RREG) owned_regs[owned_count++] = size->token_value.integer;
    if (has_base && base->token_type == RREG) {
        owned_regs[owned_count++] = base->token_value.integer;
    }
    {
        size_t i, j;
        for (i = 0; i < owned_count; i++) {
            for (j = 0; j < i; j++) {
                if (owned_regs[i] == owned_regs[j]) return 0;
            }
        }
    }
    for (k = resize_rec; k <= tail_rec; k++) {
        size_t j;
        if (items[k].instrType != OP_CODE) continue;
        for (j = 0; j < items[k].operandCount; j++) {
            Assembler_Token *tok = rxas_queue_operand(&items[k], j);
            if (tok && tok->token_type == GREG) return 0;
        }
    }

    if (!bytecopy_check_entry(context, items, count, resize_rec, hdr_rec, tail_rec)) {
        return 0;
    }

    from_tok = items[read_rec].instrToken;
    snprintf(wide_name, sizeof(wide_name), "%d", context->optimiser_counter++);
    wide_branch = rxas_tid(context, from_tok, wide_name);
    wide_label = rxas_tid(context, from_tok, wide_name);
    wide_label->token_type = LABEL;

    /* Guarded pre-header entry before hdr_rec: any failed check branches
     * directly to hdr_branch (whose first instruction `igt chk, idx, lim`
     * restores `chk`). Leaving 1..8 tail bytes to the scalar loop preserves
     * every live-out register and facet value identically. */
    bytecopy_init_op(context, &inserted[ins_count++], from_tok, "bne",
                     hdr_branch, idx, rxas_tint(context, from_tok, 0));
    bytecopy_init_op(context, &inserted[ins_count++], from_tok, "blt",
                     hdr_branch, size, rxas_tint(context, from_tok, 256));
    if (has_base) {
        bytecopy_init_op(context, &inserted[ins_count++], from_tok, "blt",
                         hdr_branch, base, rxas_tint(context, from_tok, 0));
    }
    bytecopy_init_op(context, &inserted[ins_count++], from_tok, "isub",
                     chk, size, rxas_tint(context, from_tok, 1));
    bytecopy_init_op(context, &inserted[ins_count++], from_tok, "bne",
                     hdr_branch, chk, lim);
    bytecopy_init_op(context, &inserted[ins_count++], from_tok, "blen",
                     chk, dst, 0);
    bytecopy_init_op(context, &inserted[ins_count++], from_tok, "bne",
                     hdr_branch, chk, size);
    bytecopy_init_op(context, &inserted[ins_count++], from_tok, "blen",
                     chk, input, 0);
    bytecopy_init_op(context, &inserted[ins_count++], from_tok, "blt",
                     hdr_branch, chk, size);
    if (offset > 0 || has_base) {
        bytecopy_init_op(context, &inserted[ins_count++], from_tok, "isub",
                         chk, chk, size);
        if (offset > 0) {
            bytecopy_init_op(context, &inserted[ins_count++], from_tok, "blt",
                             hdr_branch, chk, rxas_tint(context, from_tok, offset));
            if (has_base) {
                bytecopy_init_op(context, &inserted[ins_count++], from_tok, "isub",
                                 chk, chk, rxas_tint(context, from_tok, offset));
                bytecopy_init_op(context, &inserted[ins_count++], from_tok, "blt",
                                 hdr_branch, chk, base);
            }
        } else {
            bytecopy_init_op(context, &inserted[ins_count++], from_tok, "blt",
                             hdr_branch, chk, base);
        }
    }

    if (has_pos) {
        if (offset > 0) {
            bytecopy_init_op(context, &inserted[ins_count++], from_tok, "iadd",
                             pos, base, rxas_tint(context, from_tok, offset));
        } else {
            bytecopy_init_op(context, &inserted[ins_count++], from_tok, "icopy",
                             pos, base, 0);
        }
        bytecopy_init_op(context, &inserted[ins_count++], from_tok, "iadd",
                         pos, pos, idx);
        bytecopy_init_op(context, &inserted[ins_count++], from_tok, "bgetu8",
                         oct, input, pos);
        bytecopy_init_op(context, &inserted[ins_count++], from_tok, "bsetu8",
                         dst, idx, oct);
        bytecopy_init_op(context, &inserted[ins_count++], from_tok, "inc",
                         idx, 0, 0);
        bytecopy_init_op(context, &inserted[ins_count++], from_tok, "iadd",
                         pos, pos, rxas_tint(context, from_tok, 1));
        bytecopy_init_label(&inserted[ins_count++], wide_label);
        bytecopy_init_op(context, &inserted[ins_count++], from_tok, "isub",
                         chk, size, idx);
        bytecopy_init_op(context, &inserted[ins_count++], from_tok, "blt",
                         hdr_branch, chk, rxas_tint(context, from_tok, 9));
        bytecopy_init_op(context, &inserted[ins_count++], from_tok, "bgeti64",
                         chk, input, pos);
        bytecopy_init_op(context, &inserted[ins_count++], from_tok, "bseti64",
                         dst, idx, chk);
        bytecopy_init_op(context, &inserted[ins_count++], from_tok, "iadd",
                         idx, idx, rxas_tint(context, from_tok, 8));
        bytecopy_init_op(context, &inserted[ins_count++], from_tok, "iadd",
                         pos, pos, rxas_tint(context, from_tok, 8));
        bytecopy_init_op(context, &inserted[ins_count++], from_tok, "br",
                         wide_branch, 0, 0);
    } else {
        bytecopy_init_op(context, &inserted[ins_count++], from_tok, "bgetu8",
                         oct, input, idx);
        bytecopy_init_op(context, &inserted[ins_count++], from_tok, "bsetu8",
                         dst, idx, oct);
        bytecopy_init_op(context, &inserted[ins_count++], from_tok, "inc",
                         idx, 0, 0);
        bytecopy_init_label(&inserted[ins_count++], wide_label);
        bytecopy_init_op(context, &inserted[ins_count++], from_tok, "isub",
                         chk, size, idx);
        bytecopy_init_op(context, &inserted[ins_count++], from_tok, "blt",
                         hdr_branch, chk, rxas_tint(context, from_tok, 9));
        bytecopy_init_op(context, &inserted[ins_count++], from_tok, "bgeti64",
                         chk, input, idx);
        bytecopy_init_op(context, &inserted[ins_count++], from_tok, "bseti64",
                         dst, idx, chk);
        bytecopy_init_op(context, &inserted[ins_count++], from_tok, "iadd",
                         idx, idx, rxas_tint(context, from_tok, 8));
        bytecopy_init_op(context, &inserted[ins_count++], from_tok, "br",
                         wide_branch, 0, 0);
    }

    rxas_reserve_procedure_queue(context, count + ins_count);
    items = context->procedure_queue;
    memmove(&items[hdr_rec + ins_count], &items[hdr_rec],
            (count - hdr_rec) * sizeof(*items));
    memcpy(&items[hdr_rec], inserted, ins_count * sizeof(*items));
    context->procedure_queue_items = count + ins_count;
    *out_resize_rec = resize_rec;
    return 1;
}

static void rxas_widen_counted_byte_copies(Assembler_Context *context) {
    size_t i;
    int has_bctp = 0;
    if (!context || !context->optimise || !context->current_proc_name ||
        context->current_locals <= 0 || !context->procedure_queue ||
        context->procedure_queue_items < 8) {
        return;
    }
    for (i = 0; i < context->procedure_queue_items; i++) {
        const instruction_queue *item = &context->procedure_queue[i];
        const char *m;
        if (item->instrType != OP_CODE || !item->instrToken) continue;
        m = (const char *)item->instrToken->token_value.string;
        if ((m[0] == 'b' || m[0] == 'B') &&
            (m[1] == 'c' || m[1] == 'C') &&
            (m[2] == 't' || m[2] == 'T') &&
            (m[3] == 'p' || m[3] == 'P') &&
            m[4] == '\0') {
            has_bctp = 1;
            break;
        }
    }
    if (!has_bctp) return;

    i = context->procedure_queue_items;
    while (i > 0) {
        size_t resize_rec = 0;
        i--;
        if (context->procedure_queue[i].instrType != OP_CODE) continue;
        if (bytecopy_try_widen_at(context, i, &resize_rec)) {
            i = resize_rec;
        }
    }
}

/* Flush the optimiser queue */
void flushopt(Assembler_Context *context) {
    size_t i;
    if (context->optimise) {
        while (context->optimiser_queue_items) {
            retire_oldest_queue_item(context);
        }

        rxas_widen_counted_byte_copies(context);
        rxas_flow_optimise(context);

        /* Emit the analysed stream through the unchanged assembler path.
         * EMPTY records are deliberate whole-procedure removals. */
        for (i = 0; i < context->procedure_queue_items; i++) {
            executeQueuedItem(context, context->procedure_queue + i);
            rxas_free_queue_item(context->procedure_queue + i);
            memset(context->procedure_queue + i, 0, sizeof(instruction_queue));
        }
        context->procedure_queue_items = 0;
    }
}

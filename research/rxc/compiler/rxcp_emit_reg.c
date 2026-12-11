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

/**
 * Code Generator / RXAS Emitter - Register Allocation
 */

#include <stdlib.h>
#include <string.h>
#include "rxcpmain.h"
#include "rxcp_emit.h"
#include "rxcp_val.h"

static int symbol_is_class_attribute(Symbol *symbol) {
    return symbol &&
           symbol->scope &&
           (symbol->scope->type == SCOPE_CLASS ||
            (symbol->scope->defining_node &&
             symbol->scope->defining_node->node_type == CLASS_DEF));
}

static int class_attribute_register_index(Symbol *symbol) {
    int i;

    if (!symbol) return -1;
    for (i = 0; i < (int)sym_nond(symbol); i++) {
        ASTNode *def_node = sym_trnd(symbol, i)->node;
        if (def_node && def_node->parent && def_node->parent->node_type == DEFINE) {
            ASTNode *nr = ast_chld(def_node->parent, NODE_REGISTER, 0);
            if (nr) {
                ASTNode *idx = ast_chld(nr, INTEGER, 0);
                if (idx) return node_to_integer(idx);
                if (nr->int_value) return (int)nr->int_value;
                if (nr->child && nr->child->token) {
                    return (int)strtol(nr->child->token->token_string, NULL, 10);
                }
                if (nr->child && nr->child->node_string && nr->child->node_string_length) {
                    char *buffer = malloc(nr->child->node_string_length + 1);
                    int result;

                    if (!buffer) return -1;
                    memcpy(buffer, nr->child->node_string, nr->child->node_string_length);
                    buffer[nr->child->node_string_length] = 0;
                    result = (int)strtol(buffer, NULL, 10);
                    free(buffer);
                    return result;
                }
            }
        }
    }
    return -1;
}

static ASTNode *class_attribute_register_view(Symbol *symbol) {
    int i;

    if (!symbol) return 0;
    for (i = 0; i < (int)sym_nond(symbol); i++) {
        ASTNode *def_node = sym_trnd(symbol, i)->node;
        ASTNode *nr;
        ASTNode *child;

        if (!def_node || !def_node->parent || def_node->parent->node_type != DEFINE) continue;
        nr = ast_chld(def_node->parent, NODE_REGISTER, 0);
        if (!nr) continue;
        for (child = nr->child; child; child = child->sibling) {
            if (child->node_type == INTEGER || child->node_type == CONSTANT) continue;
            return child;
        }
    }
    return 0;
}

static int class_attribute_is_flag_view(Symbol *symbol) {
    ASTNode *view = class_attribute_register_view(symbol);

    return view &&
           view->node_string &&
           view->node_string_length > 6 &&
           strncasecmp(view->node_string, "flags.", 6) == 0;
}

static int class_attribute_is_complex(Symbol *symbol) {
    int index;
    Symbol **symbols;
    int i;

    if (!symbol_is_class_attribute(symbol)) return 0;
    index = class_attribute_register_index(symbol);
    if (index == 0) return 1;
    if (index < 0 || !symbol->scope) return 0;

    symbols = scp_syms(symbol->scope);
    if (!symbols) return 0;

    for (i = 0; symbols[i]; i++) {
        Symbol *other = symbols[i];

        if (other == symbol) continue;
        if (other->symbol_type != VARIABLE_SYMBOL) continue;
        if (class_attribute_register_index(other) == index) {
            free(symbols);
            return 1;
        }
    }

    free(symbols);
    return 0;
}

static int class_attribute_needs_read_link_register(Symbol *symbol) {
    if (!class_attribute_is_flag_view(symbol)) return class_attribute_is_complex(symbol);
    return class_attribute_register_index(symbol) > 0;
}

static int use_symbol_reg(ASTNode* node);

static int value_type_in_promotion_matrix(ValueType type) {
    return type >= TP_UNKNOWN && type <= TP_REFERENCE;
}

static int node_is_detached_class_attribute_read(ASTNode *node) {
    Symbol *symbol;

    if (!node || node->node_type != VAR_SYMBOL || node->child) return 0;
    if (!node->symbolNode || !node->symbolNode->symbol) return 0;

    symbol = node->symbolNode->symbol;
    if (!symbol_is_class_attribute(symbol)) return 0;
    if (typed_attribute_access_prefix(node)) return 1;
    if (class_attribute_is_flag_view(symbol)) return 1;
    return class_attribute_is_complex(symbol);
}

static int cast_can_share_detached_attribute_read(ASTNode *node) {
    ASTNode *child;

    if (!node || node->node_type != OP_TYPE_CAST) return 0;
    child = node->child;
    if (!node_is_detached_class_attribute_read(child)) return 0;
    if (!value_type_in_promotion_matrix(child->value_type) ||
        !value_type_in_promotion_matrix(node->target_type)) {
        return 0;
    }
    if (!emit_promotion[child->value_type][node->target_type]) return 0;
    return 1;
}

static int node_has_concrete_register(ASTNode *node) {
    return node && node->register_num >= 0;
}

static void assign_cast_child_to_result_register(ASTNode *node) {
    ASTNode *child;

    if (!cast_can_share_detached_attribute_read(node)) return;
    if (!node_has_concrete_register(node)) return;

    child = node->child;
    child->register_num = node->register_num;
    child->register_type = node->register_type ? node->register_type : 'r';
}

static int assign_cast_result_to_target_register(ASTNode *cast_node, ASTNode *target_node) {
    Symbol *symbol;

    if (!cast_can_share_detached_attribute_read(cast_node)) return 0;
    if (!use_symbol_reg(target_node)) return 0;
    if (!target_node->symbolNode || !target_node->symbolNode->symbol) return 0;

    symbol = target_node->symbolNode->symbol;
    if (symbol->register_num < 0) return 0;

    cast_node->register_num = symbol->register_num;
    cast_node->register_type = symbol->register_type;
    return 1;
}

/* Tests if a node uses a symbol register */
static int use_symbol_reg(ASTNode* node) {
    if (    node->symbolNode                 // It's a symbol
            && node->symbolNode->symbol->symbol_type != FUNCTION_SYMBOL   // It's not a function
            && node->node_type != OP_ARG_EXISTS // If it's not OP_ARG_EXISTS (if this list becomes long we need a better way ...)
            && !(node->child)           // It's not an array element
            && !symbol_is_class_attribute(node->symbolNode->symbol) // It's not an attribute
        ) return 1;
    else return 0;
}

static Scope *effective_register_scope(Scope *scope) {
    return scope && scope->reg_scope ? scope->reg_scope : scope;
}

static int is_call_node(ASTNode *node) {
    return node && (node->node_type == FUNCTION ||
                    node->node_type == MEMBER_CALL ||
                    node->node_type == FACTORY_CALL);
}

static int is_callable_definition(ASTNode *node) {
    return node && (node->node_type == PROCEDURE ||
                    node->node_type == METHOD ||
                    node->node_type == FACTORY ||
                    node->node_type == MATCH);
}

static Symbol *call_affinity_symbol(ASTNode *argument, Scope *procedure_scope) {
    Symbol *symbol;

    if (!argument || !use_symbol_reg(argument) ||
        !argument->symbolNode || !argument->symbolNode->symbol) return 0;
    symbol = argument->symbolNode->symbol;
    if (symbol->symbol_type != VARIABLE_SYMBOL ||
        symbol->scope != procedure_scope ||
        symbol->exposed || symbol->is_this || symbol->is_factory ||
        (symbol->is_arg && (symbol->is_ref_arg || symbol->is_const_arg))) return 0;
    return symbol;
}

static int symbol_precedes_argument(ASTNode *first, ASTNode *argument, Symbol *symbol) {
    ASTNode *current;

    for (current = first; current && current != argument; current = current->sibling) {
        if (current->symbolNode && current->symbolNode->symbol == symbol) return 1;
    }
    return 0;
}

static void preassign_call_affinity_group(ASTNode *call, Scope *procedure_scope) {
    ASTNode *argument;
    int arity = 0;
    int eligible = 0;
    int base;
    int position;

    if (!is_call_node(call)) return;
    for (argument = call->child; argument; argument = argument->sibling) {
        Symbol *symbol = call_affinity_symbol(argument, procedure_scope);
        arity++;
        if (symbol && symbol->register_num == UNSET_REGISTER &&
            !symbol_precedes_argument(call->child, argument, symbol)) eligible++;
    }
    if (!arity || !eligible) return;

    base = get_reg_perm(procedure_scope);
    for (position = 1; position <= arity; position++) {
        int allocated = get_reg_perm(procedure_scope);
        (void)allocated;
    }
    ret_reg(procedure_scope, base); /* argument count */

    position = 1;
    for (argument = call->child; argument; argument = argument->sibling, position++) {
        Symbol *symbol = call_affinity_symbol(argument, procedure_scope);
        int slot = base + position;

        if (symbol && symbol->register_num == UNSET_REGISTER &&
            !symbol_precedes_argument(call->child, argument, symbol)) {
            symbol->register_num = slot;
            symbol->register_type = 'r';
        } else {
            ret_reg(procedure_scope, slot);
        }
    }
}

static void preassign_call_affinities_in_tree(ASTNode *node, Scope *procedure_scope) {
    ASTNode *current;

    for (current = node; current; current = current->sibling) {
        if (is_callable_definition(current)) continue;
        if (is_call_node(current) &&
            effective_register_scope(current->scope) == effective_register_scope(procedure_scope)) {
            preassign_call_affinity_group(current, procedure_scope);
        }
        if (current->child) preassign_call_affinities_in_tree(current->child, procedure_scope);
    }
}

static void preassign_call_affinity_registers(ASTNode *owner) {
    if (!owner || !owner->context || !owner->context->optimise || !owner->scope) return;
    preassign_call_affinities_in_tree(owner->child, owner->scope);
}

static int call_argument_symbol_register(ASTNode *argument) {
    Symbol *symbol;

    if (!argument || !use_symbol_reg(argument) ||
        !argument->symbolNode || !argument->symbolNode->symbol) return UNSET_REGISTER;
    symbol = argument->symbolNode->symbol;
    if (symbol->register_type != 'r' || symbol->register_num < 0) return UNSET_REGISTER;
    return symbol->register_num;
}

static int reserve_call_window_at(ASTNode *call, int base) {
    ASTNode *argument;
    int *reserved;
    int reserved_count = 0;
    int position = 1;
    int slot;

    if (!call || base < 0 || call->num_additional_registers <= 0) return 0;
    reserved = malloc(sizeof(int) * call->num_additional_registers);
    if (!reserved) return 0;

    if (!take_reg_exact(call->scope, base)) goto failed;
    reserved[reserved_count++] = base;

    for (argument = call->child; argument; argument = argument->sibling, position++) {
        slot = base + position;
        if (call_argument_symbol_register(argument) == slot) continue;
        if (!take_reg_exact(call->scope, slot)) goto failed;
        reserved[reserved_count++] = slot;
    }

    free(reserved);
    return 1;

failed:
    while (reserved_count) ret_reg(call->scope, reserved[--reserved_count]);
    free(reserved);
    return 0;
}

static int get_call_window(ASTNode *call) {
    ASTNode *argument;
    ASTNode *ancestor;
    int position = 1;
    int previous_base = -1;

    /* Value actuals are captured as they are evaluated, before later actuals
     * can change their sources. Their slots must not overlap caller symbols.
     * This is the existing disjoint window, not a second snapshot arena. */
    for (argument = call ? call->child : NULL; argument; argument = argument->sibling) {
        if (ast_argument_passing_mode(call, argument) == AST_ARGUMENT_VALUE)
            return get_regs(call->scope, call->num_additional_registers);
    }

    /* An UNTIL expression runs on each loop back edge. A call window that
     * aliases a captured caller symbol can destroy a value required on the
     * next iteration, so use the disjoint window for this shape. */
    for (ancestor = call ? call->parent : NULL; ancestor; ancestor = ancestor->parent) {
        if (ancestor->node_type == UNTIL)
            return get_regs(call->scope, call->num_additional_registers);
    }

    if (call && call->context && call->context->optimise) {
        for (argument = call->child; argument; argument = argument->sibling, position++) {
            int symbol_register = call_argument_symbol_register(argument);
            int base;

            if (symbol_register < 0) continue;
            base = symbol_register - position;
            if (base == previous_base) continue;
            previous_base = base;
            if (reserve_call_window_at(call, base)) return base;
        }
    }
    return get_regs(call->scope, call->num_additional_registers);
}

static int defer_reg_return(ASTNode* node);

static void return_statement_deferred_registers(ASTNode *node) {
    if (!node) return;
    ret_reg_deferred_since(node->scope, node->deferred_register_mark);
}

static int node_is_block_expr_leave(ASTNode *node) {
    ASTNode *parent;

    if (!node || node->node_type != LEAVE_WITH) return 0;
    parent = node->parent;
    return parent &&
           parent->node_type == INSTRUCTIONS &&
           parent->parent &&
           parent->parent->node_type == BLOCK_EXPR;
}

/*
 * A candidate-local cleanup winner may place a scalar BLOCK_EXPR result in
 * the assignment destination's owned local register.  The strict inline cost
 * gate marks only candidates with a proved AST reduction; aggregates,
 * references, objects, binary values, indexed/class targets and unpruned
 * block expressions retain the established separate result register.
 */
static int inline_block_expr_assignment_target_register(ASTNode *node,
                                                        int *register_num,
                                                        char *register_type) {
    ASTNode *assign;
    ASTNode *target;
    Symbol *symbol;
    NodeType association_type;

    if (!node || node->node_type != BLOCK_EXPR || !node->is_inline_pruned ||
        !node->parent || node->parent->node_type != ASSIGN || !node->association) return 0;

    association_type = node->association->node_type;
    if (association_type != PROCEDURE && association_type != METHOD &&
        association_type != FACTORY) return 0;

    assign = node->parent;
    target = assign->child;
    if (!target || target->sibling != node || target->node_type != VAR_TARGET ||
        target->child || !target->symbolNode || !target->symbolNode->symbol) return 0;
    if (node->value_dims || node->value_type == TP_OBJECT ||
        node->value_type == TP_REFERENCE || node->value_type == TP_BINARY) return 0;

    symbol = target->symbolNode->symbol;
    if (symbol_is_class_attribute(symbol) || symbol->register_num < 0) return 0;

    if (register_num) *register_num = symbol->register_num;
    if (register_type) *register_type = symbol->register_type;
    return 1;
}

typedef struct InlineOwnedReturnScan {
    ASTNode *block_expr;
    Symbol *symbol;
    size_t leave_count;
    int invalid;
} InlineOwnedReturnScan;

static void inline_scan_owned_block_return(ASTNode *node,
                                           InlineOwnedReturnScan *scan) {
    ASTNode *child;
    Symbol *symbol;

    if (!node || !scan || scan->invalid) return;
    if (node != scan->block_expr &&
        (node->node_type == PROCEDURE || node->node_type == METHOD ||
         node->node_type == FACTORY || node->node_type == MATCH)) return;

    if (node->node_type == LEAVE_WITH && node->association == scan->block_expr) {
        child = node->child;
        scan->leave_count++;
        if (!child || child->sibling || child->node_type != VAR_SYMBOL ||
            child->child || child->flow_substitute_symbol || !child->symbolNode ||
            !(symbol = child->symbolNode->symbol)) {
            scan->invalid = 1;
            return;
        }
        if (scan->symbol && scan->symbol != symbol) {
            scan->invalid = 1;
            return;
        }
        scan->symbol = symbol;
        return;
    }

    for (child = node->child; child; child = child->sibling) {
        inline_scan_owned_block_return(child, scan);
    }
}

/* A real call transfers a callee-owned return local into the caller. Preserve
 * that ownership plan when a single-return callable becomes a BLOCK_EXPR:
 * make the block result be the returned local's register, so LEAVE_WITH emits
 * no deep copy. Caller storage, formals, aliases, aggregates and reference
 * values retain the established copy path. */
static int inline_block_expr_owned_return_register(ASTNode *node,
                                                   int *register_num,
                                                   char *register_type) {
    InlineOwnedReturnScan scan;
    Symbol *symbol;
    NodeType association_type;

    if (!node || node->node_type != BLOCK_EXPR || !node->association || !node->scope) return 0;
    association_type = node->association->node_type;
    if (association_type != PROCEDURE && association_type != METHOD &&
        association_type != FACTORY) return 0;

    memset(&scan, 0, sizeof(scan));
    scan.block_expr = node;
    inline_scan_owned_block_return(node, &scan);
    if (scan.invalid || scan.leave_count != 1 || !(symbol = scan.symbol)) return 0;

    if (symbol->symbol_type != VARIABLE_SYMBOL || symbol->scope != node->scope ||
        symbol->register_type != 'r' || symbol->register_num < 0 ||
        symbol->inline_value_alias || symbol->exposed || symbol->is_global_var ||
        symbol->is_arg || symbol->is_ref_arg || symbol->is_this || symbol->is_factory ||
        symbol->has_reference_target || symbol_is_class_attribute(symbol) ||
        symbol->value_dims || node->value_dims ||
        symbol->type != node->value_type ||
        symbol->type == TP_OBJECT || symbol->type == TP_REFERENCE ||
        symbol->type == TP_BINARY) return 0;

    if (register_num) *register_num = symbol->register_num;
    if (register_type) *register_type = symbol->register_type;
    return 1;
}

static int block_expr_scope_is_generated_lifetime_boundary(Scope *scope) {
    Scope *current;

    for (current = scope; current; current = current->parent) {
        if (current->type != SCOPE_PROCEDURE) continue;
        if (!current->name) return 0;
        return strncmp(current->name, "__inline", 8) == 0 ||
               strncmp(current->name, "__rxtrace", 9) == 0;
    }
    return 0;
}

/* Match the runtime-affecting portion of scope cleanup emitted by
 * rxcp_emit_flow.c.  Metadata-only cleanup cannot damage a BLOCK_EXPR result
 * and should not force an otherwise unnecessary result-register reservation. */
static int block_expr_scope_has_runtime_cleanup(Scope *scope) {
    Symbol **symbols;
    size_t i;
    int has_cleanup = 0;

    if (!scope || scope->type != SCOPE_LOCAL) return 0;
    if (scp_dereference_symbol_count(scope) != 0) return 1;

    symbols = scp_syms(scope);
    if (!symbols) return 0;
    for (i = 0; symbols[i]; i++) {
        Symbol *symbol = symbols[i];

        if (!symbol || symbol->symbol_type != VARIABLE_SYMBOL ||
            symbol->inline_value_alias || symbol->exposed || symbol->is_arg ||
            symbol->is_ref_arg || symbol->is_this || symbol->is_factory ||
            symbol->register_type != 'r' || symbol->register_num < 0 ||
            (symbol->name && strncmp(symbol->name, "__inline", 8) == 0)) {
            continue;
        }

        if (block_expr_scope_is_generated_lifetime_boundary(symbol->scope) ||
            symbol->has_reference_target || symbol->value_dims != 0) {
            has_cleanup = 1;
            break;
        }

        switch (symbol->type) {
            case TP_BOOLEAN:
            case TP_INTEGER:
            case TP_FLOAT:
            case TP_DECIMAL:
            case TP_STRING:
                break;
            default:
                has_cleanup = 1;
                break;
        }
        if (has_cleanup) break;
    }
    free(symbols);
    return has_cleanup;
}

static int block_expr_has_crossed_cleanup_exit(ASTNode *node,
                                               ASTNode *block_expr) {
    ASTNode *child;

    if (!node || !block_expr) return 0;
    if (node->node_type == LEAVE_WITH && node->association == block_expr) {
        ASTNode *ancestor;
        ASTNode *crossed_child;

        for (crossed_child = node, ancestor = node->parent;
             ancestor && ancestor != block_expr;
             crossed_child = ancestor, ancestor = ancestor->parent) {
            ASTNode *repeat = ancestor->node_type == DO ?
                              ast_chdn(ancestor, 0) : 0;

            /* A branch exit must unlink its still-live IF condition. Reserve
             * the block result before those condition/helper registers are
             * allocated, just as for crossed repeat expressions. */
            if ((ancestor->node_type == IF &&
                 crossed_child != ast_chdn(ancestor, 0)) ||
                (repeat && repeat->node_type == REPEAT) ||
                (ancestor->scope &&
                 ancestor->scope->defining_node == ancestor &&
                 block_expr_scope_has_runtime_cleanup(ancestor->scope))) {
                return 1;
            }
        }
    }

    for (child = node->child; child; child = child->sibling) {
        if (block_expr_has_crossed_cleanup_exit(child, block_expr)) return 1;
    }
    return 0;
}

/* A final detached scalar producer already owns the exact BLOCK_EXPR value.
 * Preserve a selected owned capture target, or donate the producer temporary;
 * neither route needs a second component transfer at the block boundary. */
static int final_scalar_producer_result_register(ASTNode *node, int *result_register) {
    ASTNode *instrs;
    ASTNode *block_expr;
    ASTNode *value;
    Symbol *target;
    int assignment_register;
    char assignment_type;
    int typed_attribute;

    if (!node || node->node_type != LEAVE_WITH || node->sibling ||
        !(instrs = node->parent) || instrs->node_type != INSTRUCTIONS ||
        !(block_expr = instrs->parent) || block_expr->node_type != BLOCK_EXPR ||
        node->association != block_expr || block_expr->register_num != UNSET_REGISTER ||
        block_expr->value_dims != 0 ||
        !(value = node->child) || value->sibling ||
        value->value_dims != 0 || value->value_type != block_expr->value_type ||
        value->register_num < 0 || value->register_type != 'r' ||
        block_expr_has_crossed_cleanup_exit(block_expr, block_expr)) {
        return 0;
    }
    typed_attribute = typed_attribute_access_prefix(value) && !value->cleanup &&
                      value->target_type == value->value_type;
    if (value->node_type == OP_PACKED_AT) {
        if (block_expr->value_type != TP_INTEGER && block_expr->value_type != TP_FLOAT)
            return 0;
    } else if (!typed_attribute) {
        return 0;
    }
    if (inline_block_expr_assignment_target_register(block_expr,
                                                     &assignment_register,
                                                     &assignment_type)) {
        /* Keep the existing assignment winner and its reservation. A fresh
         * compiler-owned VALUE capture is already safe receiving storage;
         * direct GET placement preserves that snapshot and its later binding. */
        target = block_expr->parent->child->symbolNode->symbol;
        if (!typed_attribute || assignment_type != 'r' || !target->inline_owned_formal ||
            target->value_dims || target->type != value->value_type ||
            target->is_arg || target->is_ref_arg || target->is_this || target->is_factory ||
            target->exposed || target->is_global_var || target->has_reference_target ||
            target->inline_value_alias) return 0;
        *result_register = assignment_register;
    } else {
        *result_register = value->register_num;
    }
    return 1;
}

static void assign_block_expr_result_register(ASTNode *node) {
    if (!node || node->node_type != BLOCK_EXPR ||
        node->register_num != UNSET_REGISTER) return;

    if (!inline_block_expr_assignment_target_register(node,
                                                      &node->register_num,
                                                      &node->register_type) &&
        !inline_block_expr_owned_return_register(node,
                                                 &node->register_num,
                                                 &node->register_type)) {
        node->register_num = get_reg(node->scope);
        node->register_type = 'r';
    }
}

static int scope_assigns_named_registers(Scope *scope) {
    ASTNode *owner;

    if (!scope || scope->type != SCOPE_LOCAL) return 0;
    owner = scope->defining_node;
    if (!owner) return 0;
    return 1;
}

static int scope_recycles_named_registers(Scope *scope) {
    ASTNode *owner;

    if (!scope_assigns_named_registers(scope)) return 0;
    owner = scope->defining_node;
    if (owner->inherit_parent_reg_scope) return 0;
    return 1;
}

static int symbol_name_starts_with(Symbol *symbol, const char *prefix) {
    size_t len;

    if (!symbol || !symbol->name || !prefix) return 0;
    len = strlen(prefix);
    return strncmp(symbol->name, prefix, len) == 0;
}

static int symbol_has_recyclable_local_storage_type(Symbol *symbol) {
    if (!symbol) return 0;

    switch (symbol->type) {
        case TP_UNKNOWN:
        case TP_BOOLEAN:
        case TP_INTEGER:
        case TP_FLOAT:
        case TP_DECIMAL:
        case TP_STRING:
        case TP_BINARY:
        case TP_OBJECT:
        case TP_REFERENCE:
            return 1;
        default:
            return 0;
    }
}

static int symbol_uses_scoped_register(Symbol *symbol) {
    if (!symbol || symbol->symbol_type != VARIABLE_SYMBOL) return 0;
    if (symbol->inline_value_alias) return 0;
    if (!scope_recycles_named_registers(symbol->scope)) return 0;
    if (symbol->exposed || symbol->is_arg || symbol->is_ref_arg ||
        (symbol->is_this && !symbol->inline_borrowed_receiver) ||
        symbol->is_factory) return 0;
    if (symbol->has_reference_target) return 0;
    if (symbol_name_starts_with(symbol, "__inline")) return 0;
    if (symbol_name_starts_with(symbol, "__rxtrace")) return 0;
    return symbol_has_recyclable_local_storage_type(symbol);
}

/* Inline captures live until their own local boundary, whether it is a normal
 * BLOCK_EXPR scope or an inherited generated block. Recycle only owned scalar
 * captures whose uses stay inside it and cannot expose their storage to
 * surviving calls or authored assembler. Reference/aggregate and result
 * lifetimes stay separate. */
static int symbol_uses_inline_capture_register(Symbol *symbol) {
    ASTNode *owner;
    size_t i;

    if (!symbol || !symbol->inline_owned_formal ||
        symbol->symbol_type != VARIABLE_SYMBOL || !symbol->scope ||
        symbol->scope->type != SCOPE_LOCAL || symbol->value_dims ||
        symbol->inline_value_alias || symbol->exposed || symbol->is_global_var ||
        symbol->is_arg || symbol->is_ref_arg || symbol->is_this ||
        symbol->is_factory || symbol->has_reference_target) return 0;
    /* Ordinary named locals already have their own allocation/release path. */
    if (symbol_uses_scoped_register(symbol)) return 0;
    owner = symbol->scope->defining_node;
    if (!owner) return 0;
    switch (symbol->type) {
        case TP_BOOLEAN: case TP_INTEGER: case TP_FLOAT:
        case TP_DECIMAL: case TP_STRING: case TP_BINARY:
            break;
        default:
            return 0;
    }
    for (i = 0; i < sym_nond(symbol); ++i) {
        ASTNode *use = sym_trnd(symbol, i)->node;
        if (!use) return 0;
        while (use && use != owner) {
            if (is_call_node(use) || use->node_type == ASSEMBLER ||
                use->node_type == OP_REFERENCE) return 0;
            use = use->parent;
        }
        if (use != owner) return 0;
    }
    return 1;
}

/* RXAS has immediate SAY/RETURN forms only for integer, float and string
 * operands.  Other constants (notably binary and decimal values) must retain
 * their allocated register so the expression emitter materialises them with
 * LOAD before the control instruction consumes the register. */
static int constant_has_direct_control_operand(ASTNode *node) {
    if (!node || !is_constant(node)) return 0;

    switch (node->target_type) {
        case TP_BOOLEAN:
        case TP_INTEGER:
        case TP_FLOAT:
        case TP_STRING:
            return 1;
        default:
            return 0;
    }
}

static void assign_symbol_registers_worker(Symbol *symbol, void *payload) {
    walker_payload *pl = (walker_payload*)payload;
    if (symbol->symbol_type == VARIABLE_SYMBOL) {
        if (symbol->register_num == UNSET_REGISTER) {
            if (symbol->inline_value_alias) {
                if (symbol->inline_value_alias->register_num == UNSET_REGISTER) {
                    assign_symbol_registers_worker(symbol->inline_value_alias, payload);
                }
                symbol->register_num = symbol->inline_value_alias->register_num;
                symbol->register_type = symbol->inline_value_alias->register_type;
            } else if (symbol->exposed) {
                symbol->register_num = pl->globals++;
                symbol->register_type = 'g';
            } else if (!(symbol->scope &&
                         symbol->scope->defining_node &&
                         symbol->scope->defining_node->node_type == CLASS_DEF)) {
                if (symbol_uses_scoped_register(symbol) ||
                    symbol_uses_inline_capture_register(symbol) ||
                    symbol->inline_borrowed_receiver) {
                    symbol->register_num = get_reg(symbol->scope);
                } else {
                    symbol->register_num = get_reg_perm(symbol->scope);
                }
                symbol->register_type = 'r';
            }
        }
    }
}

static void assign_registers_in_scope(Scope *scope, walker_payload *payload) {
    if (!scope) return;
    scp_4all(scope, assign_symbol_registers_worker, payload);
}

static void assign_scoped_registers_for_node(ASTNode *node, walker_payload *payload) {
    if (!node || !scope_assigns_named_registers(node->scope)) return;
    if (node->scope->defining_node != node) return;
    assign_registers_in_scope(node->scope, payload);
}

static int int_compare(const void *left, const void *right) {
    int l = *(const int *)left;
    int r = *(const int *)right;

    if (l < r) return -1;
    if (l > r) return 1;
    return 0;
}

static void release_scoped_registers_for_node(ASTNode *node) {
    Scope *scope;
    Symbol **symbols;
    int *registers;
    size_t count;
    size_t i;

    if (!node) return;
    scope = node->scope;
    if (!scope_recycles_named_registers(scope)) return;
    if (scope->defining_node != node) return;

    symbols = scp_syms(scope);
    if (!symbols) return;

    count = 0;
    for (i = 0; symbols[i]; i++) {
        Symbol *symbol = symbols[i];

        if (!symbol_uses_scoped_register(symbol)) continue;
        if (symbol->register_type != 'r' || symbol->register_num < 0) continue;
        if (node->register_type == symbol->register_type &&
            node->register_num == symbol->register_num) continue;
        count++;
    }

    if (!count) {
        free(symbols);
        return;
    }

    registers = malloc(sizeof(int) * count);
    if (!registers) {
        free(symbols);
        return;
    }

    count = 0;
    for (i = 0; symbols[i]; i++) {
        Symbol *symbol = symbols[i];

        if (!symbol_uses_scoped_register(symbol)) continue;
        if (symbol->register_type != 'r' || symbol->register_num < 0) continue;
        if (node->register_type == symbol->register_type &&
            node->register_num == symbol->register_num) continue;
        registers[count++] = symbol->register_num;
    }

    qsort(registers, count, sizeof(int), int_compare);
    for (i = 0; i < count; i++) {
        if (i && registers[i] == registers[i - 1]) continue;
        ret_reg(scope, registers[i]);
    }

    free(registers);
    free(symbols);
}

/* A live-linked inline receiver borrows caller storage and is explicitly
 * unlinked on every exit. Compiler-generated inline blocks inherit their
 * parent's register scope, so they intentionally bypass ordinary named-local
 * recycling; return only these ownership-marked receiver registers when the
 * generated lifetime boundary closes. */
static void release_borrowed_receiver_registers_for_node(ASTNode *node) {
    Symbol **symbols;
    size_t i;

    if (!node || !node->scope || node->scope->defining_node != node) return;

    symbols = scp_syms(node->scope);
    if (!symbols) return;
    for (i = 0; symbols[i]; i++) {
        Symbol *symbol = symbols[i];

        if (!symbol->inline_borrowed_receiver ||
            symbol->register_type != 'r' || symbol->register_num < 0) {
            continue;
        }
        if (node->register_type == symbol->register_type &&
            node->register_num == symbol->register_num) {
            continue;
        }
        ret_reg(node->scope, symbol->register_num);
    }
    free(symbols);
}

static void release_inline_capture_registers_for_node(ASTNode *node) {
    Symbol **symbols;
    size_t i;

    if (!node || !node->scope || node->scope->defining_node != node) return;
    symbols = scp_syms(node->scope);
    if (!symbols) return;
    for (i = 0; symbols[i]; ++i) {
        Symbol *symbol = symbols[i];
        if (!symbol_uses_inline_capture_register(symbol) ||
            symbol->register_type != 'r' || symbol->register_num < 0) continue;
        /* A BLOCK_EXPR result can still be consumed by its enclosing node. */
        if (node->register_type == symbol->register_type &&
            node->register_num == symbol->register_num) continue;
        ret_reg(node->scope, symbol->register_num);
    }
    free(symbols);
}

/* Returns a child's register to the pool, potentially deferring it if linked */
static void return_child_reg(ASTNode* child) {
    if (!child || child->register_num == DONT_ASSIGN_REGISTER || child->register_num == UNSET_REGISTER) return;
    if (use_symbol_reg(child)) return;
    ret_reg_later(child->scope, child->register_num);
}

static void return_child_reg_after_parent(ASTNode* parent, ASTNode* child) {
    if (!parent || !child) return;
    if (parent->register_num == child->register_num &&
        parent->register_type == child->register_type) {
        return;
    }
    return_child_reg(child);
}

static void return_binary_memory_operand_regs(ASTNode *node) {
    ASTNode *base = 0;
    ASTNode *offset = 0;
    ASTNode *length = 0;

    if (!rxcp_binary_memory_at_parts(node, 0, &base, &offset)) return;
    if (node && node->node_type == OP_BINARY_FOR) length = ast_chdn(node, 1);
    return_child_reg(base);
    return_child_reg(offset);
    return_child_reg(length);
}

/* Returns a child's register ONLY if it is not deferred */
static void return_child_reg_now(ASTNode* child) {
    if (!child || child->register_num == DONT_ASSIGN_REGISTER || child->register_num == UNSET_REGISTER) return;
    if (use_symbol_reg(child)) return;
    if (!defer_reg_return(child)) {
        ret_reg(child->scope, child->register_num);
    }
}

static void return_additional_regs_later(ASTNode *node) {
    int i;

    if (!node || node->additional_registers < 0 || node->num_additional_registers <= 0) return;
    for (i = 0; i < node->num_additional_registers; i++) {
        ret_reg_later(node->scope, node->additional_registers + i);
    }
}

static int allocate_call_result_reg(ASTNode *node) {
    int reg;
    int range_start;
    int range_end;
    int *skipped;
    size_t skipped_count;

    if (!node) return UNSET_REGISTER;

    range_start = node->additional_registers;
    range_end = node->additional_registers + (int)node->num_additional_registers - 1;
    skipped = NULL;
    skipped_count = 0;

    reg = get_reg(node->scope);
    while (reg >= range_start && reg <= range_end) {
        int *new_skipped;

        new_skipped = realloc(skipped, sizeof(int) * (skipped_count + 1));
        if (!new_skipped) {
            RX_PANIC_OOM("realloc call-result register reservations",
                         sizeof(int) * (skipped_count + 1), 0);
        }

        skipped = new_skipped;
        skipped[skipped_count++] = reg;
        reg = get_reg(node->scope);
    }

    while (skipped_count) {
        skipped_count--;
        ret_reg(node->scope, skipped[skipped_count]);
    }
    if (skipped) free(skipped);

    return reg;
}

/* This function returns 1 if the node register should not be used by the parent (it should be returned AFTER the
 * parent has finished with it) */
static int defer_reg_return(ASTNode* node) {

    ASTNode* child1 = node->child;
    switch (node->node_type)
    {
        case VAR_SYMBOL:
            if (node->child && node->child->node_type != NOVAL) return 1;
            if (typed_attribute_access_prefix(node)) return 0;
            if (node->symbolNode && symbol_is_class_attribute(node->symbolNode->symbol)) return 1;
            break;

        case VAR_TARGET:
            if (node->child) return 1;
            break;

        case OP_ARG_VALUE:
            return 1;

        default: ;
    }
    return 0;
}

static int indexed_variable_helper_count(ASTNode *node) {
    ASTNode *index;
    int base;
    int unlink_needed = 0;
    int needs_extra_reg = 0;
    int property_regs = 0;

    if (!node || !node->child || !node->symbolNode ||
        !node->symbolNode->symbol) return 0;

    base = node->symbolNode->symbol->dim_base[ast_chdi(node->child)];
    for (index = node->child; index && !needs_extra_reg; index = index->sibling) {
        if (node->node_type == VAR_SYMBOL && index->node_type == NOVAL) {
            if (unlink_needed &&
                !node->symbolNode->symbol->dim_elements[ast_chdi(index)]) {
                needs_extra_reg = 1;
            }
            break;
        }
        if (!(index->node_type == INTEGER || index->node_type == CONSTANT || base == 1)) {
            needs_extra_reg = 1;
        }
        unlink_needed = 1;
    }

    if (symbol_is_class_attribute(node->symbolNode->symbol)) {
        property_regs = class_attribute_is_complex(node->symbolNode->symbol) ? 2 : 1;
    }
    return needs_extra_reg + property_regs;
}

/* Assign registers */
walker_result register_walker(walker_direction direction,
                                 ASTNode* node,
                                 void *pl) {
    walker_payload *payload = (walker_payload*) pl;
    ASTNode *child1, *child2, *child3, *c;
    int a, i;

    child1 = node->child;
    if (child1) child2 = child1->sibling;
    else child2 = NULL;
    if (child2) child3 = child2->sibling;
    else child3 = NULL;

    if (direction == in) {
        /* IN - TOP DOWN */
        if (node->parent && node->parent->node_type == INSTRUCTIONS &&
            !node_is_block_expr_leave(node)) {
            node->deferred_register_mark = deferred_reg_mark(node->scope);
        }

        switch (node->node_type) {
            case PROGRAM_FILE:
            case IMPORTED_FILE:
                if (node->scope) scp_4all(node->scope, assign_symbol_registers_worker, payload);
                break;

            case FACTORY:
            case MATCH:
            case METHOD:
            case PROCEDURE:
                /* Return Type */
                c = ast_type_child(node);
                if (c) c->register_num = DONT_ASSIGN_REGISTER;

                /* Pre-assign call-affinity groups before ordinary procedure locals. */
                if (node->scope) {
                    preassign_call_affinity_registers(node);
                    assign_registers_in_scope(node->scope, payload);
                }

                if (node->node_type == FACTORY) {
                    /* Assign r_this from symbol §factory */
                    ASTNode star_node;
                    memset(&star_node, 0, sizeof(ASTNode));
                    star_node.node_string = "\xc2\xa7" "factory";
                    star_node.node_string_length = 9;
                    Symbol *star_sym = sym_lrsv(node->scope, &star_node);
                    if (star_sym && star_sym->register_num == UNSET_REGISTER) {
                        star_sym->register_num = get_reg_perm(node->scope);
                        star_sym->register_type = 'r';
                    }
                } else if (node->node_type == METHOD) {
                    /* Associate symbol "§this" with a1 */
                    ASTNode this_node;
                    memset(&this_node, 0, sizeof(ASTNode));
                    this_node.node_string = "\xc2\xa7" "this";
                    this_node.node_string_length = 6;
                    Symbol *this_sym = sym_lrsv(node->scope, &this_node);
                    if (this_sym) {
                        this_sym->register_num = 1;
                        this_sym->register_type = 'a';
                    }
                }

                break;

            case DO:
            case SIGNAL_BLOCK:
            case INSTRUCTIONS:
                assign_scoped_registers_for_node(node, payload);
                break;

            case BLOCK_EXPR:
                assign_scoped_registers_for_node(node, payload);
                if (integer_if_literal_block(node)) {
                    node->register_num = DONT_ASSIGN_REGISTER;
                    break;
                }
                /* A block result written by an early exit must remain distinct
                 * from linked condition/repeat registers cleaned up on that
                 * path. Reserve it before allocating the crossed subtree;
                 * ordinary block expressions retain the established late
                 * allocation and register reuse. */
                if (block_expr_has_crossed_cleanup_exit(node, node)) {
                    assign_block_expr_result_register(node);
                }
                break;

            case LEAVE_WITH:
                if (integer_if_literal_leave(node)) {
                    child1->register_num = DONT_ASSIGN_REGISTER;
                }
                break;

            case ARGS:
                /*
                 * Assign Argument registers to Arguments
                 */
                /* Loop through arguments setting the symbol register */
                c = node->child;
                if (node->parent->node_type == METHOD) a = 2; /* a1 is reserved for "this" */
                else a = 1;
                while (c) {
                    if (c->child->node_type == VAR_TARGET || c->child->node_type == VAR_REFERENCE) {
                        c->register_num = a;
                        c->register_type = 'a';
                        if (ast_argument_passing_mode(NULL, c) == AST_ARGUMENT_LIVE) {
                            /* EXPOSE retains the selected caller cell. Ordinary
                             * formals have callee-local storage even when read
                             * only; an owned snapshot can be consumed into it. */
                            c->child->symbolNode->symbol->register_num = a;
                            c->child->symbolNode->symbol->register_type = 'a';
                        }
                        /* Otherwise, a register will be assigned to the symbol later */
                        a++;
                    }
                    c = c->sibling;
                }
                break;

            case CONSTANT_DEF:
                break;

            case OPT_DISPATCH_CASE:
                if (child1 && is_constant(child1)) child1->register_num = DONT_ASSIGN_REGISTER;
                break;

            case DEFINE:
            case ASSIGN:
                if (node->node_type == ASSIGN && rxcp_binary_memory_is_access(child1)) {
                    break;
                }
                if (node->node_type == ASSIGN && typed_attribute_access_prefix(child1)) {
                    /* The setter consumes an exact typed literal directly.
                     * Converted expressions still evaluate and promote first. */
                    if (is_constant(child2) && child2->value_type == child1->value_type &&
                        child2->target_type == child1->value_type)
                        child2->register_num = DONT_ASSIGN_REGISTER;
                    break;
                }
                /*
                 * If an assignment from an expression (rather than a symbol) then
                 * mark the register as don't assign (DONT_ASSIGN_REGISTER) so we can assign
                 * it to the target register on the way out (bottom up) and save
                 * a copy instruction
                 */
                if (use_symbol_reg(child1) &&
                    child2->node_type != BLOCK_EXPR &&
                    (!use_symbol_reg(child2) || is_constant(child2))) {
                    if (!assign_cast_result_to_target_register(child2, child1))
                        child2->register_num = DONT_ASSIGN_REGISTER; /* DONT_ASSIGN_REGISTER Don't assign register */
                }
                break;

            case ARG:
                /*
                 * If there is a default value (not CLASS node) and if it is
                 * from an expression then mark the register as don't assign
                 * (DONT_ASSIGN_REGISTER) so we can assign it to the target
                 * register on the way out (bottom up) and save a copy instruction
                 */
                if (child2->node_type != BLOCK_EXPR && (!use_symbol_reg(child2) || is_constant(child2)))
                    child2->register_num = DONT_ASSIGN_REGISTER; /* DONT_ASSIGN_REGISTER Don't assign register */
                break;

            case FACTORY_CALL:
            case MEMBER_CALL:
            case FUNCTION:
                /* Additional Registers for Arguments - need to be assigned now */
                i = 0;
                if (node->node_type == MEMBER_CALL) {
                    c = child2; /* Skip instance */
                    i = 1;      /* For instance */
                } else {
                    c = child1;
                }
                while (c) {
                    i++;
                    c = c->sibling;
                }
                node->num_additional_registers = i + 1;
                node->additional_registers = get_call_window(node);

                /* The children register need to be assigned */
                if (node->node_type == MEMBER_CALL) {
                    /* Instance */
                    if (child1->node_type != BLOCK_EXPR &&
                        (!use_symbol_reg(child1) || is_constant(child1)))
                        child1->register_num = DONT_ASSIGN_REGISTER;
                    c = child2;
                    i = node->additional_registers + 2; /* First is argc, second is instance */
                } else {
                    c = child1;
                    i = node->additional_registers + 1; /* First one is the number of arguments */
                }

                while (c) {
                    /* DONT_ASSIGN_REGISTER if it makes sense to directly assign
                     * the register later from the call sequence of registers
                     * used in the call instruction
                     * 1. A live symbol can occupy its own argument slot.
                     *    VALUE slots must remain distinct from their sources.
                     * In this case we try to set the symbol register */
                    if (c->symbolNode &&
                        ast_argument_passing_mode(node, c) == AST_ARGUMENT_LIVE) {
                        /* If the register has not been assigned a register set it
                         * to the arguments register - later the node will therefore be giving
                         * this register too */

                        /* NOTE This does nothing as the symbols have always
                         * already been assigned :-( TODO to solve this */

                        if (c->symbolNode->symbol->register_num == UNSET_REGISTER && !(c->symbolNode->symbol->exposed))
                            c->symbolNode->symbol->register_num = i;
                    }

                     /* 2. If it is a non-symbol expression we set the register later */
                    else if (c->node_type != BLOCK_EXPR && c->node_type != OP_DEREFERENCE &&
                             (!use_symbol_reg(c) || is_constant(c)))
                        c->register_num = DONT_ASSIGN_REGISTER;

                    c = c->sibling;
                    i++;
                }
                break;

            case SAY:
            case RETURN:
                /*
                 * RXAS can handle only its supported immediate operand types
                 * directly.  Binary, decimal and other values need a register.
                 */
                if (constant_has_direct_control_operand(child1))
                    child1->register_num = DONT_ASSIGN_REGISTER;
                break;


            case ASSEMBLER:
                /*
                * Constants do not need a register
                */
                for (c = node->child; c; c = c->sibling) {
                    if (c->node_type == FUNC_SYMBOL || is_constant(c)) {
                        c->register_num = DONT_ASSIGN_REGISTER;
                    }
                }
                break;

                /* The order of the operands of these instructions are not order
                 * specific but the instructions only support operand 3 being a
                 * constant */
            case OP_COMPARE_EQUAL:
            case OP_COMPARE_NEQ:
            case OP_COMPARE_S_EQ:
            case OP_COMPARE_S_NEQ:
            case OP_ADD:
            case OP_MULT:
            case OP_BIT_AND:
            case OP_BIT_OR:
            case OP_BIT_XOR:
            case OP_FLAG_HAS:
                if (is_constant(child2)) child2->register_num = DONT_ASSIGN_REGISTER;
                else if (is_constant(child1)) {
                    /* We need to swap the two children round because the last one needs
                     * to be the constant */
                    child1->parent->child = child2;
                    child2 = child1;
                    child2->sibling = 0;
                    child1 = child2->parent->child;
                    child1->sibling = child2;

                    child2->register_num = DONT_ASSIGN_REGISTER;
                }
                break;

                /* The order of the operands of these instructions are significant
                 * however the instructions do not support both being a constant */
            case OP_COMPARE_GT:
            case OP_COMPARE_LT:
            case OP_COMPARE_GTE:
            case OP_COMPARE_LTE:
            case OP_COMPARE_S_GT:
            case OP_COMPARE_S_LT:
            case OP_COMPARE_S_GTE:
            case OP_COMPARE_S_LTE:
            case OP_MINUS:
            case OP_POWER:
            case OP_DIV:
            case OP_IDIV:
            case OP_MOD:
                /* one or the other can be a constant - not both */
                if (node->value_type != TP_BINARY && node->target_type != TP_BINARY) {
                    if (is_constant(child1)) child1->register_num = DONT_ASSIGN_REGISTER;
                    else if (is_constant(child2)) child2->register_num = DONT_ASSIGN_REGISTER;
                }
                break;

            case OP_CONCAT:
            case OP_SCONCAT:
                /* Text concat accepts an immediate even when its result is
                 * subsequently promoted into a binary destination. */
                if (node->value_type != TP_BINARY) {
                    if (is_constant(child1)) child1->register_num = DONT_ASSIGN_REGISTER;
                    else if (is_constant(child2)) child2->register_num = DONT_ASSIGN_REGISTER;
                }
                break;

            case OP_BIT_SHL:
            case OP_BIT_SHR:
                if (is_constant(child2)) child2->register_num = DONT_ASSIGN_REGISTER;
                break;

            case OP_BIT_NOT:
                if (is_constant(child1)) child1->register_num = DONT_ASSIGN_REGISTER;
                break;

            case OP_AND:
            case OP_OR:
                /*  These should not have constants if the optimiser has been run and
                  * anyway the instructions cannot accept constants
                  * But we do want this node and all children to have the
                  * same register if possible to avoid register copies */
                if (child1->node_type != BLOCK_EXPR &&
                    !use_symbol_reg(child1)
                && !defer_reg_return(child1))
                    child1->register_num = DONT_ASSIGN_REGISTER;
                if (child2->node_type != BLOCK_EXPR &&
                    !use_symbol_reg(child2) &&
                    !defer_reg_return(child2)) child2->register_num = DONT_ASSIGN_REGISTER;
                break;

            case VAR_SYMBOL:
            case VAR_TARGET:
            case VAR_REFERENCE:
                /* On-demand register allocation for symbols */
                if (node->symbolNode && node->symbolNode->symbol) {
                    Symbol *symbol = node->symbolNode->symbol;
                    if (symbol->register_num == UNSET_REGISTER && symbol->register_type != 'a') {
                        /* Check if it's an attribute */
                        if (!symbol_is_class_attribute(symbol)) {
                            if (symbol->exposed) {
                                symbol->register_num = payload->globals++;
                                symbol->register_type = 'g';
                            } else {
                                if (symbol_uses_scoped_register(symbol)) {
                                    symbol->register_num = get_reg(symbol->scope);
                                } else {
                                    symbol->register_num = get_reg_perm(symbol->scope);
                                }
                                symbol->register_type = 'r';
                            }
                        }
                    }
                }

                if (child1 && node->parent->node_type != DEFINE) {
                    /* The first linked dimension stays live while later
                     * index expressions run. Reserve its result before their
                     * temporaries and call windows can claim that storage. */
                    if (child1->sibling) {
                        node->register_num = get_reg(node->scope);
                    }
                    /* Array-attribute emission links the receiver before
                     * evaluating any index. Its helpers therefore interfere
                     * with every descendant, including an earlier nested
                     * call result already recycled by the bottom-up walk. */
                    if (node->symbolNode &&
                        symbol_is_class_attribute(node->symbolNode->symbol)) {
                        node->num_additional_registers = indexed_variable_helper_count(node);
                        node->additional_registers = get_regs(node->scope,
                                                              node->num_additional_registers);
                    }
                }

                for (c=child1; c; c = c->sibling) {
                    if (is_constant(c)) c->register_num = DONT_ASSIGN_REGISTER; /* Don't assign register */
                }
                break;

            case OP_ARG_VALUE:
            case OP_ARG_IX_EXISTS:
                if (is_constant(child1)) child1->register_num = DONT_ASSIGN_REGISTER; /* Don't assign register */
                break;

            case OP_SIZEOF:
                if (child1) child1->register_num = DONT_ASSIGN_REGISTER;
                break;

            case OP_BINARY_LENGTH:
                if (child1 && is_constant(child1)) child1->register_num = DONT_ASSIGN_REGISTER;
                break;

            case OP_BINARY_COMPARE: {
                ASTNode *type_node = child1;
                ASTNode *memory = child2;
                ASTNode *offset = child3;
                ASTNode *third = ast_chdn(node, 3);
                ASTNode *fourth = ast_chdn(node, 4);
                RxcpBinaryStorageInfo info;
                int is_fixed = type_node && rxcp_binary_storage_info(type_node, &info) && info.is_fixed;

                if (type_node) type_node->register_num = DONT_ASSIGN_REGISTER;
                if (memory && is_constant(memory)) memory->register_num = DONT_ASSIGN_REGISTER;
                if (!is_fixed && offset && is_constant(offset)) offset->register_num = DONT_ASSIGN_REGISTER;
                if (third && !fourth && is_constant(third)) third->register_num = DONT_ASSIGN_REGISTER;
                if (fourth && is_constant(fourth)) fourth->register_num = DONT_ASSIGN_REGISTER;
                break;
            }

            case OP_BINARY_AT:
            case OP_PACKED_AT:
                if (child1) child1->register_num = DONT_ASSIGN_REGISTER;
                if (node->node_type == OP_BINARY_AT &&
                    (!node->parent || node->parent->node_type != OP_BINARY_FOR) &&
                    child2 && is_constant(child2)) {
                    child2->register_num = DONT_ASSIGN_REGISTER;
                }
                break;

            case OP_BINARY_FOR:
                if (child1) child1->register_num = DONT_ASSIGN_REGISTER;
                break;

            case OP_TYPE_IS:
            case OP_TYPE_CAST:
                if (child2) child2->register_num = DONT_ASSIGN_REGISTER;
                if (node->node_type == OP_TYPE_CAST &&
                    cast_can_share_detached_attribute_read(node)) {
                    if (node->register_num == UNSET_REGISTER) {
                        node->register_num = get_reg(node->scope);
                        node->register_type = 'r';
                    }
                    assign_cast_child_to_result_register(node);
                }
                break;

            default:
                ;
        }
    }
    else {
        /* OUT - BOTTOM UP */
        switch (node->node_type) {

            /* The order of the operands if these instructions are not order
             * specific but the instructions only support operand 3 being a
             * constant */
            case OP_COMPARE_EQUAL:
            case OP_COMPARE_NEQ:
            case OP_XOR:
            case OP_ADD:
            case OP_MULT:
            case OP_BIT_AND:
            case OP_BIT_OR:
            case OP_BIT_XOR:
            case OP_BIT_SHL:
            case OP_BIT_SHR:
            case OP_FLAG_HAS:
            case OP_REFSAME:

            /* The order of the operands of these instructions are significant
             * however the instructions do not support both being a constant */
            case OP_COMPARE_GT:
            case OP_COMPARE_LT:
            case OP_COMPARE_GTE:
            case OP_COMPARE_LTE:
            case OP_COMPARE_S_EQ:
            case OP_COMPARE_S_NEQ:
            case OP_COMPARE_S_GT:
            case OP_COMPARE_S_LT:
            case OP_COMPARE_S_GTE:
            case OP_COMPARE_S_LTE:
            case OP_MINUS:
            case OP_POWER:
            case OP_DIV:
            case OP_IDIV:
            case OP_MOD:
            case OP_CONCAT:
            case OP_SCONCAT:

                /* If it is a temporary mark the register for reuse - if the register CAN be resued by this node */
                return_child_reg_now(child1);
                return_child_reg_now(child2);

                /* Set result temporary register */
                /* DONT_ASSIGN_REGISTER means that the register number will be set later  but this must be overrider
                 * if we have deferred register actions (unlink) */
                if (integer_if_comparison(node)) {
                    node->register_num = DONT_ASSIGN_REGISTER;
                } else if (node->register_num != DONT_ASSIGN_REGISTER
                    || defer_reg_return(child1)
                    || defer_reg_return(child2))
                        node->register_num = get_reg(node->scope);

                /* If it is a temporary mark the register for reuse - if the register CANNOT be resued by this node */
                return_child_reg_after_parent(node, child1);
                return_child_reg_after_parent(node, child2);

                break;

            case OP_AND:
            case OP_OR:
                /* What we try and do here is use the same register for the
                 * node and children to avoid copies */
                if ( (!defer_reg_return(child1) && child1->register_num == DONT_ASSIGN_REGISTER) ||
                     (!defer_reg_return(child2) && child2->register_num == DONT_ASSIGN_REGISTER) ) {
                    /* If we are assigning a register to either children we
                     * will assign to this node and children, overriding/ignoring
                     * any DONT_ASSIGN_REGISTER flag for this node
                     * Only children without deferred cleanup may share it. */
                    node->register_num = get_reg(node->scope);
                    if (!defer_reg_return(child1) && child1->register_num == DONT_ASSIGN_REGISTER)
                        child1->register_num = node->register_num;
                    /* Test the right child's lifetime independently: a linked
                     * left attribute must not leave the right result at -2. */
                    if (!defer_reg_return(child2) && child2->register_num == DONT_ASSIGN_REGISTER)
                        child2->register_num = node->register_num;
                }
                else {
                    /* Else both children have a register assigned (and must be symbols)
                     * so just set the node's register */
                    if (node->register_num != DONT_ASSIGN_REGISTER)
                        /* DONT_ASSIGN_REGISTER means that the register number will be set later */
                        node->register_num = get_reg(node->scope);
                }
                break;

            case OP_NOT:
            case OP_BIT_NOT:
            case OP_NEG:
            case OP_PLUS:
            case OP_REFERENCE:
            case OP_DEREFERENCE:
            case OP_SNAPSHOT:
            case OP_REFVALID:
            case OP_INITIALIZED:
                /* Set result temporary register */
                if (node->register_num != DONT_ASSIGN_REGISTER)
                    /* DONT_ASSIGN_REGISTER means that the register number will be set later */
                    node->register_num = get_reg(node->scope);

                /* If it is a temporary mark the register for reuse */
                return_child_reg_after_parent(node, child1);
                break;

            case OP_ARG_EXISTS:
                /* This node needs an array for the result but we also have to make sure the symbol has a register */
                /* Symbol register should have been assigned already by PROCEDURE entry */
                /* Set result temporary register */
                if (node->register_num != DONT_ASSIGN_REGISTER)
                    /* DONT_ASSIGN_REGISTER means that the register number will be set later */
                    node->register_num = get_reg(node->scope);
                break;

            case VAR_SYMBOL:
            case VAR_TARGET:
            case VAR_REFERENCE:
                /* Symbol register should have been assigned already by PROCEDURE entry */

                /* If we are a define no code is generated so no registers needed */
                if (node->parent->node_type == DEFINE) break;

                if (node->child) {
                    /* If it has a child it is an array element - so we need registers for the node */
                    if (!child1->sibling) {
                        node->register_num = get_reg(node->scope);
                    }

                    if (!node->num_additional_registers) {
                        node->num_additional_registers = indexed_variable_helper_count(node);
                    }
                    if (node->num_additional_registers &&
                        !symbol_is_class_attribute(node->symbolNode->symbol)) {
                        node->additional_registers = get_regs(node->scope, node->num_additional_registers);
                    }
                    /* Array/property helpers may stay linked until the parent emits cleanup. */
                    return_additional_regs_later(node);

                    /* Release child registers */
                    c = node->child;
                    while (c) {
                        /* release the temporary register */
                        return_child_reg(c);
                        c = c->sibling;
                    }
                }
                else {
                    /* The node uses the symbol register number */
                    if (node->symbolNode && symbol_is_class_attribute(node->symbolNode->symbol)) {
                        if (node->node_type == VAR_TARGET && typed_attribute_access_prefix(node)) {
                            /* A direct store names the receiver and slot, not
                             * a temporary linked to the destination field. */
                            node->register_num = DONT_ASSIGN_REGISTER;
                            node->register_type = 'r';
                            break;
                        }
                        /* Attribute - needs a temporary register */
                        if (node->register_num == UNSET_REGISTER ||
                            node->register_num == DONT_ASSIGN_REGISTER) {
                            node->register_num = get_reg(node->scope);
                            node->register_type = 'r';
                        } else if (!node->register_type) {
                            node->register_type = 'r';
                        }
                        if (!typed_attribute_access_prefix(node) &&
                            class_attribute_needs_read_link_register(node->symbolNode->symbol)) {
                            node->num_additional_registers = 1;
                            node->additional_registers = get_reg(node->scope);
                            ret_reg(node->scope, node->additional_registers);
                        }
                    } else if (node->symbolNode && node->symbolNode->symbol) {
                        Symbol *register_symbol = node->flow_substitute_symbol ?
                                                  node->flow_substitute_symbol :
                                                  node->symbolNode->symbol;
                        node->register_num = register_symbol->register_num;
                        node->register_type = register_symbol->register_type;
                    }
                }
                break;

            case OP_ARG_VALUE:
                /* We need a register for the node
                 * Note we ignore DONT_ASSIGN_REGISTER - we always want our own so we can link/unlink it without
                 * any weird side effects */
                node->register_num = get_reg(node->scope);

                /* Release child registers */
                return_child_reg(child1);
                break;

            case OP_ARG_IX_EXISTS:
                if (node->register_num != DONT_ASSIGN_REGISTER)
                    /* DONT_ASSIGN_REGISTER means that the register number will be set later (or is not needed) */
                    node->register_num = get_reg(node->scope);

                /* Release child registers */
                return_child_reg(child1);
                break;

            case OP_TYPE_IS:
            case OP_TYPEOF:
                if (node->register_num != DONT_ASSIGN_REGISTER)
                    node->register_num = get_reg(node->scope);
                return_child_reg_after_parent(node, child1);
                break;

            case OP_SIZEOF:
                if (node->register_num != DONT_ASSIGN_REGISTER)
                    node->register_num = get_reg(node->scope);
                break;

            case OP_BINARY_LENGTH:
                if (node->register_num != DONT_ASSIGN_REGISTER)
                    node->register_num = get_reg(node->scope);
                return_child_reg(child1);
                break;

            case OP_BINARY_COMPARE: {
                ASTNode *type_node = child1;
                ASTNode *memory = child2;
                ASTNode *offset = child3;
                ASTNode *third = ast_chdn(node, 3);
                ASTNode *fourth = ast_chdn(node, 4);
                RxcpBinaryStorageInfo info;

                if (node->register_num != DONT_ASSIGN_REGISTER)
                    node->register_num = get_reg(node->scope);
                if (type_node &&
                    rxcp_binary_storage_info(type_node, &info) &&
                    info.is_fixed) {
                    node->num_additional_registers = 1;
                    node->additional_registers = get_reg(node->scope);
                    return_additional_regs_later(node);
                }
                return_child_reg(memory);
                return_child_reg(offset);
                return_child_reg(third);
                return_child_reg(fourth);
                break;
            }

            case OP_BINARY_AT:
            case OP_PACKED_AT:
                if (!rxcp_binary_memory_is_lhs(node) &&
                    (!node->parent || node->parent->node_type != OP_BINARY_FOR) &&
                    node->register_num != DONT_ASSIGN_REGISTER) {
                    node->register_num = get_reg(node->scope);
                }
                if (!rxcp_binary_memory_is_lhs(node) &&
                    (!node->parent || node->parent->node_type != OP_BINARY_FOR)) {
                    return_binary_memory_operand_regs(node);
                }
                break;

            case OP_BINARY_FOR:
                if (!rxcp_binary_memory_is_lhs(node) &&
                    node->register_num != DONT_ASSIGN_REGISTER) {
                    node->register_num = get_reg(node->scope);
                }
                if (!rxcp_binary_memory_is_lhs(node)) {
                    return_binary_memory_operand_regs(node);
                }
                break;

            case OP_TYPE_CAST:
                if (node->register_num == UNSET_REGISTER)
                    node->register_num = get_reg(node->scope);
                return_child_reg_after_parent(node, child1);
                break;

            case NOVAL:
                if (node->parent->node_type == VAR_SYMBOL) {
                    /* If parent is a variable this is a request for the array length
                     * So we need a temporary register to hold the length */
                    node->register_num = get_reg(node->scope);
                }
                break;

            case OP_ARGS:
                /* Set result temporary register */
                if (node->register_num != DONT_ASSIGN_REGISTER)
                    /* DONT_ASSIGN_REGISTER means that the register number will be set later (or is not needed) */
                    node->register_num = get_reg(node->scope);
                break;

            case FLOAT:
            case DECIMAL:
            case INTEGER:
            case STRING:
            case BINARY:
            case CONSTANT:
            case CONST_SYMBOL:
            case CLASS:
                /* Set result temporary register */
                if (node->parent->node_type != RANGE && node->register_num != DONT_ASSIGN_REGISTER)
                    /* DONT_ASSIGN_REGISTER means that the register number will be set later (or is not needed) */
                    node->register_num = get_reg(node->scope);
                break;

            case FACTORY_CALL:
            case MEMBER_CALL:
            case FUNCTION:
                /* Assign additional Registers for arguments if assignment was deferred  */
                if (node->node_type == MEMBER_CALL) {
                    if (child1->register_num == DONT_ASSIGN_REGISTER) {
                        child1->register_num = node->additional_registers + 1;
                        child1->register_type = 'r';
                    }
                    c = child2;
                    i = node->additional_registers + 2;
                } else {
                    c = child1;
                    i = node->additional_registers + 1; /* First one is the number of arguments */
                }
                while (c) {
                    if (c->register_num == DONT_ASSIGN_REGISTER) {
                        c->register_num = i;
                        c->register_type = 'r';
                    }
                    i++;
                    c = c->sibling;
                }

                /* Resolve actual bindings before sharing the emitter's call
                 * route decision. Reserve hazardous results while the window
                 * is still live: Boolean/assignment/default parents must not
                 * later place RETURN into a borrowed slot before its UNLINK. */
                if (node->register_num != DONT_ASSIGN_REGISTER ||
                    call_result_needs_private_register(node))
                    node->register_num = allocate_call_result_reg(node);

                /* Free registers except where it has been given to a symbol */
                ret_reg(node->scope, node->additional_registers); /* First one is the number of arguments */
                if (node->node_type == MEMBER_CALL) {
                    if ( !(use_symbol_reg(child1) &&
                           child1->symbolNode && child1->symbolNode->symbol &&
                           child1->symbolNode->symbol->register_num == node->additional_registers + 1 &&
                           child1->symbolNode->symbol->register_type == 'r') )
                        ret_reg(node->scope, node->additional_registers + 1);
                    if (child1->register_num != node->additional_registers + 1) {
                        return_child_reg(child1);
                    }
                    c = child2;
                    i = node->additional_registers + 2;
                } else {
                    c = child1;
                    i = node->additional_registers + 1;
                }
                while (c) {
                    /* If it is a symbol with the same register as i don't return the register */
                    if ( !(use_symbol_reg(c) &&
                           c->symbolNode && c->symbolNode->symbol &&
                           c->symbolNode->symbol->register_num == i &&
                           c->symbolNode->symbol->register_type == 'r') )
                        ret_reg(node->scope, i);

                    if (c->register_num != i) {
                        return_child_reg(c);
                    }

                    i++;
                    c = c->sibling;
                }

                break;

            case CONSTANT_DEF:
                break;

            case DEFINE:
            case ASSIGN: {
                int propagated = 0;
                if (node->node_type == ASSIGN && rxcp_binary_memory_is_access(child1)) {
                    return_child_reg(child2);
                    return_binary_memory_operand_regs(child1);
                    break;
                }
                if (node->node_type == ASSIGN && typed_attribute_access_prefix(child1)) {
                    return_child_reg(child2);
                    break;
                }
                if (child2->register_num == DONT_ASSIGN_REGISTER) {
                    /* Move the RHS temporary register to the target symbol register */
                    child2->register_num = child1->register_num;
                    child2->register_type = child1->register_type;
                    propagated = 1;
                }
                else if (child2->register_num == child1->register_num &&
                         child2->register_type == child1->register_type) {
                    propagated = 1;
                }
                else {
                    return_child_reg(child2);
                }
                node->register_num = child1->register_num;
                node->register_type = child1->register_type;
                /* IMPORTANT: if we propagated the RHS temp to the LHS symbol, do NOT free it */
                if (!propagated) {
                    if (node->parent->node_type != REPEAT) return_child_reg(child1);
                }
                break;
            }

            case ARRAY_APPEND:
                node->num_additional_registers = 2;
                node->additional_registers = get_regs(node->scope, node->num_additional_registers);
                return_additional_regs_later(node);
                return_child_reg(child2);
                break;

            case ARRAY_INSERT:
                node->num_additional_registers = 1;
                node->additional_registers = get_regs(node->scope, node->num_additional_registers);
                return_additional_regs_later(node);
                return_child_reg(child2);
                return_child_reg(child3);
                break;

            case ARRAY_REMOVE:
                return_child_reg(child2);
                return_child_reg(child3);
                break;

            case ARRAY_REMOVE_RANGE:
                node->num_additional_registers = 2;
                node->additional_registers = get_regs(node->scope, node->num_additional_registers);
                return_additional_regs_later(node);
                return_child_reg(child2);
                return_child_reg(child3);
                break;

            case ARRAY_CLEAR:
                break;

            case ARG:
                if (child2->register_num == DONT_ASSIGN_REGISTER) {
                    /* Marked earlier so set the register to the target register */
                    child2->register_num = child1->register_num;
                    child2->register_type = child1->register_type;
                }
                else {
                    return_child_reg(child2);
                }
                break;

            case CALL:
                /* The statement form discards its call expression result. */
                return_child_reg(child1);
                break;

            case SAY:
                node->register_num = child1->register_num;
                node->register_type = child1->register_type;
                /* Return temporary registers */
                return_child_reg(child1);
                break;

            case RETURN:
                if (child1) {
                    node->register_num = child1->register_num;
                    node->register_type = child1->register_type;
                    /* If a register is needed at all ... */
                    if (node->register_num != DONT_ASSIGN_REGISTER) {
                        /* Then if it is a temporary mark the register for reuse */
                        return_child_reg(child1);
                    }
                }
                break;

            case LEAVE_WITH: {
                int result_register;
                if (integer_if_literal_leave(node)) break;
                /*
                 * LEAVE_WITH is the statement form used by BLOCK_EXPR returns.
                 * The value child is copied/loaded into the block result by the
                 * emitter, so only the child temporary is safe to release here.
                 * Do not flush deferred block-scope locals: object/reference
                 * locals may still be needed by the copied block result.
                 */
                if (child1 && final_scalar_producer_result_register(node, &result_register)) {
                    if (child1->register_num != result_register) {
                        ret_reg(child1->scope, child1->register_num);
                        child1->register_num = result_register;
                    }
                    node->association->register_num = result_register;
                    node->association->register_type = child1->register_type;
                } else if (child1) {
                    return_child_reg(child1);
                }
                break;
            }

            case BLOCK_EXPR:
                if (!integer_if_literal_block(node)) assign_block_expr_result_register(node);
                break;

            case IF:
                node->register_num = child1->register_num;
                node->register_type = child1->register_type;
                /* If it is a temporary mark the register for reuse */
                return_child_reg(child1);
                break;

            case OPT_DISPATCH:
            case OPT_DISPATCH_CASE:
            case OPT_DISPATCH_DEFAULT:
                break;

            case TO:
                /* Set the register number based on child */
                if (node->child) {
                    node->register_num = node->child->register_num;
                    node->register_type = node->child->register_type;
                }
                /* Additional register for comparison result (was hardcoded r0) */
                node->num_additional_registers = 1;
                node->additional_registers = get_reg(node->scope);
                break;

            case BY:
            case UNTIL:
            case WHILE:
                /* Set the register number based on child */
                if (node->child) {
                    node->register_num = node->child->register_num;
                    node->register_type = node->child->register_type;
                }
                break;

            case FOR:
                if (!use_symbol_reg(node->child)) {
                    /* Not a symbol - use the temp register */
                    node->register_num = node->child->register_num;
                    node->register_type = node->child->register_type;
                }
                /* Else new register for copy */
                else node->register_num = get_reg(node->scope);
                break;

            case REPEAT:
                /* Set the register number to the assignment register number
                 * (if the assignment node exists) */
                c = child1;
                while (c) {
                    if (c->node_type == ASSIGN) {
                        node->register_num = c->register_num;
                        node->register_type = c->register_type;
                        break;
                    }
                    c = c->sibling;
                }
                break;

            case DO:
                /* We need to free temporary registers for the children of the
                 * REPEAT Node at this (the DO) level - because they need to retained
                 * while the do loop is in progress.
                 * Nodes TO/BY/FOR/UNTIL/WHILE or ASSIGN are under REPEAT (child1) */

                c = child1->child; /* The first child under the REPEAT */
                while (c) {
                    if (c->node_type == FOR || (c->child && !use_symbol_reg(c->child))) {
                        ret_reg(node->scope, c->register_num);
                    }
                    if (c->node_type == TO && c->num_additional_registers) {
                        ret_reg(node->scope, c->additional_registers);
                    }
                    c = c->sibling;
                }
                break;

            /* NOTE than ASSEMBLER children should never have temporary registers
             * than need returning as they are either symbols or constants,
             * so we do not have a case ASSEMBLER: */
            default:;
        }

        /* Release this statement's deferred registers while retaining any
         * prefix owned by an enclosing statement. */
        if (node->parent && node->parent->node_type == INSTRUCTIONS &&
            !node_is_block_expr_leave(node)) {
            if (is_call_node(node) && node->register_num >= 0) {
                ret_reg(node->scope, node->register_num);
            }
            return_statement_deferred_registers(node);
        }

        release_scoped_registers_for_node(node);
        release_borrowed_receiver_registers_for_node(node);
        release_inline_capture_registers_for_node(node);
    }

    return result_normal;
}

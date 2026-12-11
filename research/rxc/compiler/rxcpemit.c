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
 * Code Generator / RXAS Emitter
 */

#include <stdlib.h>
#include <stdio.h>
#include <stdarg.h>
#include <string.h>
#include <ctype.h>
#include <limits.h>
#include "rxcpmain.h"
#include "rxcp_tokens.h"
#include "rxcp_emit.h"
#include "rxcp_val.h"
#include "rxcp_util.h"

#define UNSET_REGISTER (-1)
#define DONT_ASSIGN_REGISTER (-2)

static int printf_string_precision(size_t length) {
    return length > (size_t)INT_MAX ? INT_MAX : (int)length;
}

static int is_large_value(ASTNode *node) {
    if (!node) return 0;

    if (node->value_dims || node->target_dims) return 1;

    return node->value_type == TP_STRING ||
           node->value_type == TP_OBJECT ||
           node->value_type == TP_BINARY ||
           node->value_type == TP_REFERENCE ||
           node->target_type == TP_STRING ||
           node->target_type == TP_OBJECT ||
           node->target_type == TP_BINARY ||
           node->target_type == TP_REFERENCE;
}

static void append_symbol_trace_event(OutputFragment *output,
                                      char kind,
                                      unsigned int mode_mask,
                                      ASTNode *symbol_node,
                                      ASTNode *value_node,
                                      unsigned int source_step_id,
                                      unsigned int clause_id) {
    char *symbol_name;

    if (ast_semantic_context_kind(symbol_node) == AST_SEMANTIC_CONTEXT_INTERNAL_OPERAND) return;
    symbol_name = trace_symbol_name_malloc(symbol_node);
    output_append_trace_event_register(output,
                                       kind,
                                       mode_mask,
                                       value_node,
                                       source_step_id,
                                       clause_id,
                                       symbol_name,
                                       "");
    if (symbol_name) free(symbol_name);
}

static void append_compound_trace_event(OutputFragment *output,
                                        ASTNode *compound_node,
                                        ASTNode *tail_node,
                                        unsigned int source_step_id,
                                        unsigned int clause_id) {
    char *symbol_name;

    /* An omitted array-length selector has no resolved tail value to observe. */
    if (!tail_node || tail_node->node_type == NOVAL || tail_node->register_num < 0) return;
    symbol_name = trace_symbol_name_malloc(compound_node);
    output_append_trace_event_register(output,
                                       RXBIN_TRACE_KIND_COMPOUND,
                                       RXBIN_TRACE_MODE_I,
                                       tail_node,
                                       source_step_id,
                                       clause_id,
                                       symbol_name,
                                       "");
    if (symbol_name) free(symbol_name);
}

static Symbol *current_procedure_symbol(ASTNode *node) {
    ASTNode *proc_node;

    proc_node = ast_proc(node);
    if (!proc_node || !proc_node->symbolNode) return 0;
    return proc_node->symbolNode->symbol;
}

static int uses_implicit_main_args(ASTNode *node) {
    Symbol *symbol = current_procedure_symbol(node);
    return symbol && symbol->is_implicit_main;
}

static int output_has_text(OutputFragment *fragment) {
    while (fragment) {
        if (fragment->output && fragment->output[0]) return 1;
        fragment = fragment->after;
    }
    return 0;
}

static void emit_statement_source_metadata(ASTNode *node,
                                           unsigned int *trace_step_id,
                                           unsigned int *trace_clause_id) {
    char *comment_meta;

    comment_meta = get_metaline(node);
    if (trace_step_id) *trace_step_id = trace_source_step_id_from_metaline(comment_meta);
    if (trace_clause_id) *trace_clause_id = trace_clause_id_from_metaline(comment_meta);
    if (node->output) output_prepend_text(comment_meta, node->output);
    else node->output = output_fs(comment_meta);
    free(comment_meta);
}

static char *register_operand(ASTNode *node, ValueType fallback_type) {
    ValueType type;

    if (!node) return strdup("0");
    if (node->register_num == DONT_ASSIGN_REGISTER) {
        type = node->target_type != TP_UNKNOWN ? node->target_type : node->value_type;
        if (type == TP_UNKNOWN) type = fallback_type;
        return format_constant(type, node);
    }
    return mprintf("%c%d", node->register_type ? node->register_type : 'r', node->register_num);
}

static char *array_value_copy_prefix(ASTNode *value_node, ASTNode *target_node) {
    ValueType value_type;

    value_type = value_node && value_node->target_type != TP_UNKNOWN ?
                 value_node->target_type :
                 (target_node ? target_node->value_type : TP_UNKNOWN);
    return type_to_prefix(value_type);
}

static void node_cleanup_replace_text(ASTNode *node, char *text) {
    if (!node || !text) return;
    if (node->cleanup) {
        f_output(node->cleanup);
        node->cleanup = 0;
    }
    if (node->branch_cleanup) {
        f_output(node->branch_cleanup);
        node->branch_cleanup = 0;
    }
    node->cleanup = output_fs(text);
    node->branch_cleanup = output_fs(text);
}

static void node_cleanup_prepend_text(ASTNode *node, char *text) {
    if (!node || !text) return;
    if (node->cleanup) {
        output_prepend_text(text, node->cleanup);
    } else {
        node->cleanup = output_fs(text);
    }
    if (node->branch_cleanup) {
        output_prepend_text(text, node->branch_cleanup);
    } else {
        node->branch_cleanup = output_fs(text);
    }
}

static int visible_fixed_arg_count(ASTNode *node) {
    Symbol *symbol = current_procedure_symbol(node);
    int fixed_args;

    if (!symbol) return 0;

    fixed_args = (int)symbol->fixed_args;

    /* Explicit main() with no declared parameters still receives the hidden argv array. */
    if (symbol->is_main && !symbol->is_implicit_main && symbol->fixed_args == 0) fixed_args++;

    return fixed_args;
}

static ASTNode *class_owner_for_attribute_symbol(Symbol *symbol) {
    ASTNode *node;

    if (!symbol) return 0;

    if (symbol->scope && symbol->scope->defining_node &&
        symbol->scope->defining_node->node_type == CLASS_DEF) {
        return symbol->scope->defining_node;
    }

    node = symbol->creation_node;
    while (node) {
        if (node->node_type == CLASS_DEF) return node;
        node = node->parent;
    }

    if (symbol->shadowed_symbol && symbol->shadowed_symbol != symbol) {
        return class_owner_for_attribute_symbol(symbol->shadowed_symbol);
    }

    return 0;
}

static ASTNode *class_owner_for_callable(ASTNode *node) {
    while (node) {
        if (node->node_type == CLASS_DEF) return node;
        node = node->parent;
    }
    return 0;
}

static int class_owners_match(ASTNode *left, ASTNode *right) {
    if (!left || !right) return 0;
    if (left == right) return 1;
    if (left->scope && right->scope && left->scope->name && right->scope->name) {
        return strcmp(left->scope->name, right->scope->name) == 0;
    }
    return 0;
}

static Symbol *inline_instance_symbol_for_attribute(ASTNode *scope_anchor,
                                                    ASTNode *attribute_node) {
    Scope *scope;
    ASTNode *attribute_class;

    if (!scope_anchor) return 0;

    attribute_class = attribute_node && attribute_node->symbolNode ?
                      class_owner_for_attribute_symbol(attribute_node->symbolNode->symbol) :
                      0;

    scope = scope_anchor->scope;
    while (scope) {
        ASTNode *defining_node;
        ASTNode *association;

        defining_node = scope->defining_node;
        association = defining_node ? defining_node->association : 0;
        if (association &&
            (association->node_type == METHOD || association->node_type == FACTORY)) {
            ASTNode lookup_node;
            ASTNode *association_class;
            const char *name;

            association_class = class_owner_for_callable(association);
            if (attribute_class && association_class &&
                !class_owners_match(association_class, attribute_class)) {
                scope = scope->parent;
                continue;
            }

            name = association->node_type == FACTORY ? "\xc2\xa7" "factory" : "\xc2\xa7" "this";
            memset(&lookup_node, 0, sizeof(lookup_node));
            lookup_node.node_string = (char *)name;
            lookup_node.node_string_length = strlen(name);
            return sym_lrsv(scope, &lookup_node);
        }

        scope = scope->parent;
    }

    return 0;
}

static void attribute_owner_register(ASTNode *scope_anchor,
                                     ASTNode *attribute_node,
                                     char *reg_type,
                                     int *reg_num) {
    Symbol *inline_symbol;
    ASTNode *proc;

    if (reg_type) *reg_type = 'a';
    if (reg_num) *reg_num = 1;
    if (!scope_anchor || !reg_type || !reg_num) return;

    inline_symbol = inline_instance_symbol_for_attribute(scope_anchor, attribute_node);
    if (inline_symbol) {
        *reg_type = inline_symbol->register_type;
        *reg_num = inline_symbol->register_num;
        return;
    }

    proc = ast_proc(scope_anchor);
    if (proc && proc->node_type == FACTORY) {
        ASTNode star_node;
        Symbol *star_sym;

        memset(&star_node, 0, sizeof(star_node));
        star_node.node_string = "\xc2\xa7" "factory";
        star_node.node_string_length = 9;
        star_sym = sym_lrsv(proc->scope, &star_node);
        if (star_sym) {
            *reg_type = star_sym->register_type;
            *reg_num = star_sym->register_num;
        }
    }
}

static int class_attribute_register_index(Symbol *symbol) {
    int i;

    if (!symbol) return 0;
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

                    if (!buffer) return 0;
                    memcpy(buffer, nr->child->node_string, nr->child->node_string_length);
                    buffer[nr->child->node_string_length] = 0;
                    result = (int)strtol(buffer, NULL, 10);
                    free(buffer);
                    return result;
                }
            }
        }
    }
    return 0;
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

static int class_attribute_view_equals(Symbol *symbol, const char *value) {
    ASTNode *view = class_attribute_register_view(symbol);
    size_t i;
    size_t length;

    if (!view || !view->node_string || !value) return 0;
    length = strlen(value);
    if (view->node_string_length != length) return 0;
    for (i = 0; i < length; i++) {
        if ((char)tolower((unsigned char)view->node_string[i]) !=
            (char)tolower((unsigned char)value[i])) {
            return 0;
        }
    }
    return 1;
}

static int class_attribute_is_flag_view(Symbol *symbol) {
    ASTNode *view = class_attribute_register_view(symbol);

    return view &&
           view->node_string &&
           view->node_string_length > 6 &&
           strncasecmp(view->node_string, "flags.", 6) == 0;
}

static unsigned int class_attribute_flag_mask(Symbol *symbol) {
    if (class_attribute_view_equals(symbol, "flags.vm")) return RXFLAG_VM_PRIVATE_MASK;
    if (class_attribute_view_equals(symbol, "flags.compiler")) return RXFLAG_COMPILER_MASK;
    if (class_attribute_view_equals(symbol, "flags.language")) return RXFLAG_LANGUAGE_MASK;
    if (class_attribute_view_equals(symbol, "flags.library")) return RXFLAG_LIBRARY_MASK;
    if (class_attribute_view_equals(symbol, "flags.user")) return RXFLAG_USER_MASK;
    if (class_attribute_view_equals(symbol, "flags.public")) return RXFLAG_SOURCE_WRITABLE_MASK;
    if (class_attribute_view_equals(symbol, "flags.readable")) return RXFLAG_READABLE_MASK;
    return 0;
}

static int class_attribute_is_complex(Symbol *symbol) {
    int index;
    Symbol **symbols;
    int i;

    if (!symbol) return 0;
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

static int class_attribute_is_binary_memory_base(ASTNode *node) {
    ASTNode *base = 0;
    ASTNode *parent;

    if (!node || !node->symbolNode || !node->symbolNode->symbol) return 0;
    if (!class_owner_for_attribute_symbol(node->symbolNode->symbol)) return 0;

    parent = node->parent;
    if (!rxcp_binary_memory_is_access(parent) ||
        !rxcp_binary_memory_at_parts(parent, 0, &base, 0)) {
        return 0;
    }
    return base == node;
}

static int class_attribute_is_reference_target(ASTNode *node) {
    return node && node->parent && node->parent->node_type == OP_REFERENCE;
}

const char *typed_attribute_access_prefix(ASTNode *node) {
    Symbol *symbol;
    ASTNode *parent;

    if (!node || node->child || !node->symbolNode ||
        !(symbol = node->symbolNode->symbol) ||
        !class_owner_for_attribute_symbol(symbol) ||
        symbol->value_dims || node->value_dims || node->target_dims ||
        class_attribute_register_index(symbol) < 1 ||
        class_attribute_is_flag_view(symbol)) return NULL;

    parent = node->parent;
    if (!parent) return NULL;
    if (node->node_type == VAR_TARGET) {
        if (parent->node_type != ASSIGN || parent->child != node ||
            (parent->parent && parent->parent->node_type == REPEAT)) return NULL;
    } else if (node->node_type == VAR_SYMBOL) {
        /* These contexts select storage, even when the declared payload is a
         * primitive. Keep their once-selected locator and scoped cleanup. */
        if (parent->node_type == ASSEMBLER || parent->node_type == OP_REFERENCE ||
            parent->node_type == DEFINE || node->is_ref_arg ||
            ((parent->node_type == FUNCTION || parent->node_type == MEMBER_CALL ||
              parent->node_type == FACTORY_CALL) &&
             ast_argument_passing_mode(parent, node) == AST_ARGUMENT_LIVE)) return NULL;
    } else {
        return NULL;
    }

    switch (symbol->type) {
        case TP_BOOLEAN: case TP_INTEGER: return "i";
        case TP_FLOAT: return "f";
        case TP_STRING: return "s";
        default: return NULL;
    }
}

static walker_result emit_walker(walker_direction direction,
                                  ASTNode* node,
                                  void *pl) {
    walker_payload *payload = (walker_payload*) pl;
    ASTNode *child1, *child2, *child3, *n;
    char *op;
    char *tp_prefix;
    OutputFragment *o;
    char *temp1;
    char *temp2;
    char *comment_meta;
    size_t i;
    int j, k;
    int flag;
    int fixed_arg_count;
    int implicit_main_args;
    char ret_type;
    int ret_num;
    unsigned int trace_step_id;
    unsigned int trace_clause_id;

    child1 = node->child;
    if (child1) child2 = child1->sibling;
    else child2 = NULL;
    if (child2) child3 = child2->sibling;
    else child3 = NULL;
    fixed_arg_count = visible_fixed_arg_count(node);
    implicit_main_args = uses_implicit_main_args(node);

    if (direction == out) {
        /* OUT - BOTTOM UP */

        /* Operator and type prefix */
        op = 0;
        if (node->value_dims) tp_prefix = "";
        else tp_prefix = type_to_prefix(node->value_type);

        switch (node->node_type) {

            case REXX_UNIVERSE:
                emit_proc(node, pl);
                break;

            case PROGRAM_FILE:
                emit_proc(node, pl);
                break;

            case IMPORTED_FILE:
            {
                int has_imported_output = 0;

                if (!node->output) node->output = output_f();

                n = child1;
                while (n) {
                    if (output_has_text(n->output) || output_has_text(n->cleanup)) {
                        has_imported_output = 1;
                    }
                    if (n->output) output_concat(node->output, n->output);
                    if (n->cleanup) output_concat(node->output, n->cleanup);
                    n = n->sibling;
                }

                if (has_imported_output) {
                    char *buf = mprintf("\n/* Imported Declaration from file: %s */\n",
                                        node->file_name);
                    output_prepend_text(buf, node->output);
                    free(buf);
                }
            }
            break;

            case CLASS_DEF:
            case INTERFACE_DEF:
            case FACTORY:
            case MATCH:
            case METHOD:
            case PROCEDURE:
                emit_proc(node, pl);
                break;

            case ARGS:
            case INSTRUCTIONS:
                emit_flow(node, pl);
                break;

            case ARG:
                /* Add source metadata */
                comment_meta = get_metaline(node);
                if (node->output) output_prepend_text(comment_meta, node->output);
                else node->output = output_fs(comment_meta);
                free(comment_meta);
                if (child1->node_type == VAR_TARGET || child1->node_type == VAR_REFERENCE) {
                    /* Add Variable Metadata */
                    add_variable_metadata(node);

                    if (node->is_opt_arg) { /* Optional Argument */
                        /* If the register flag is set then an argument was specified */
                        temp1 = mprintf("   brtpandt l%da,%c%d,%d\n",
                                        child1->node_number,
                                        node->register_type,
                                        node->register_num,
                                        REGTP_VAL);
                        output_append_text(node->output, temp1);
                        free(temp1);

                        /* Set the default value */
                        output_concat(node->output, child2->output);

                        if (child1->register_num != child2->register_num ||
                            child1->register_type != child2->register_type) {
                            temp1 = mprintf("   copy %c%d,%c%d\n",
                                            child1->register_type,
                                            child1->register_num,
                                            child2->register_type,
                                            child2->register_num);
                            output_append_text(node->output, temp1);
                            free(temp1);
                        }
                        temp1 = mprintf("   settp %c%d,0\n",
                                        child1->register_type,
                                        child1->register_num);
                        output_append_text(node->output, temp1);
                        free(temp1);

                        /* End of logic */
                        if (ast_argument_passing_mode(NULL, node) == AST_ARGUMENT_LIVE) {
                            /* EXPOSE already names the selected caller cell. */
                            temp1 = mprintf("l%da:\n", child1->node_number);
                            output_append_text(node->output, temp1);
                            free(temp1);
                        } else {
                            /* Writable by-value formals still need an isolated
                             * local register when the caller value must be
                             * preserved. */

                            /* Only worry about it if it is a big register */
                            if (is_large_value(node)) {
                                temp1 = mprintf(
                                        "   br l%dd\n"
                                        "l%da:\n"
                                        "   brtpandt l%dc,%c%d,%d\n"
                                        "   %scopy %c%d,%c%d\n"
                                        "   settp %c%d,%d\n"
                                        "   br l%dd\n"
                                        "l%dc:\n"
                                        "   swap %c%d,%c%d\n"
                                        "l%dd:\n",
                                        child1->node_number,
                                        child1->node_number,
                                        child1->node_number, node->register_type, node->register_num, REGTP_NOTSYM,
                                        tp_prefix,
                                        child1->register_type, child1->register_num,
                                        node->register_type, node->register_num,
                                        child1->register_type, child1->register_num, REGTP_VAL,
                                        child1->node_number,
                                        child1->node_number,
                                        child1->register_type, child1->register_num,
                                        node->register_type, node->register_num,
                                        child1->node_number);
                                output_append_text(node->output, temp1);
                                free(temp1);
                            } else {
                                temp1 = mprintf("   br l%db\n"
                                                "l%da:\n"
                                                "   %scopy %c%d,%c%d\n"
                                                "   settp %c%d,%d\n"
                                                "l%db:\n",
                                                child1->node_number, /* br l%db */
                                                child1->node_number, /* l%da: */

                                                /* %scopy %c%d,%c%d */
                                                tp_prefix,
                                                child1->register_type, child1->register_num,
                                                node->register_type, node->register_num,

                                                /* settp %c%d,%d */
                                                child1->register_type, child1->register_num, REGTP_VAL,

                                                child1->node_number); /* l%db: */
                                output_append_text(node->output, temp1);
                                free(temp1);
                            }
                        }
                    } else if (ast_argument_passing_mode(NULL, node) == AST_ARGUMENT_VALUE &&
                               !node->flow_skip_arg_copy) {
                        /* The formal owns a value regardless of body writes.
                         * An owned caller snapshot moves via the established
                         * NOTSYM path; other ingress is copied defensively. */

                        /* Only worry about it if it is a big register */
                        if (is_large_value(node)) {
                            temp1 = mprintf("   brtpandt l%dc,%c%d,%d\n"
                                            "   %scopy %c%d,%c%d\n"
                                            "   br l%dd\n"
                                            "l%dc:\n"
                                            "   swap %c%d,%c%d\n"
                                            "l%dd:\n",
                                            child1->node_number,
                                            node->register_type, node->register_num,
                                            REGTP_NOTSYM,
                                            tp_prefix,
                                            child1->register_type, child1->register_num,
                                            node->register_type, node->register_num,
                                            child1->node_number,
                                            child1->node_number,
                                            child1->register_type, child1->register_num,
                                            node->register_type, node->register_num,
                                            child1->node_number);
                            output_append_text(node->output, temp1);
                            free(temp1);
                        } else {
                            /* Just need to copy register */
                            temp1 = mprintf("   %scopy %c%d,%c%d\n",
                                            tp_prefix, child1->register_type,
                                            child1->register_num,
                                            node->register_type, node->register_num);
                            output_append_text(node->output, temp1);
                            free(temp1);
                        }
                    }
                }
                break;

            case CALL:
                /* Add source metadata */
                comment_meta = get_metaline(node);
                trace_step_id = trace_source_step_id_from_metaline(comment_meta);
                trace_clause_id = trace_clause_id_from_metaline(comment_meta);
                if (node->output) output_prepend_text(comment_meta, node->output);
                else node->output = output_fs(comment_meta);
                free(comment_meta);

                /* Add Variable Metadata */
                add_variable_metadata(node);

                /* TODO - set result */
                output_concat(node->output, child1->output);
                output_apply_trace_source_ids(node->output, trace_step_id, trace_clause_id);
                if (child1->cleanup) output_concat(node->output, child1->cleanup);
                break;

            case FACTORY_CALL:
            case MEMBER_CALL:
            case FUNCTION:
                emit_expression(node, payload);
                break;

            case OP_CONCAT:
                /* REMOVED CONCAT */
            case OP_SCONCAT:
                /* REMOVED SCONCAT */
                emit_expression(node, payload);
                break;

            /* These operators have a prefix type of that of the first child */
            case OP_COMPARE_EQUAL:
            case OP_COMPARE_NEQ:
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
            case OP_XOR:

            /* These operators use the type prefix already set (i.e. of their type) */
            case OP_ADD:
            case OP_MULT:
            case OP_MINUS:
            case OP_POWER:
            case OP_DIV:
            case OP_IDIV:
            case OP_MOD:
            case OP_BIT_AND:
            case OP_BIT_OR:
            case OP_BIT_XOR:
            case OP_BIT_SHL:
            case OP_BIT_SHR:
            case OP_FLAG_HAS:
            case OP_REFSAME:
                emit_expression(node, payload);
                break;

            case OP_AND:
            case OP_OR:
                emit_expression(node, payload);
                break;

            case OP_ARG_EXISTS:
                if (!node->output) node->output = output_f();
                temp1 = mprintf("   getandtp %c%d,%c%d,%d\n",
                                node->register_type,
                                node->register_num,
                                node->symbolNode->symbol->register_type,
                                node->symbolNode->symbol->register_num,
                                REGTP_VAL);
                output_append_text(node->output, temp1);
                free(temp1);
                type_promotion(node);
                break;

            case OP_ARGS:
                if (!node->output) node->output = output_f();
                if (implicit_main_args) {
                    temp1 = mprintf("   getattrs %c%d,a1,0\n",
                                    node->register_type,
                                    node->register_num);
                } else {
                    /* Get the total args and subtract the visible fixed args of the procedure we are in. */
                    temp1 = mprintf("   icopy %c%d,a0\n"
                                    "   isub %c%d,%c%d,%d\n",
                                    node->register_type,
                                    node->register_num,
                                    node->register_type,
                                    node->register_num,
                                    node->register_type,
                                    node->register_num,
                                    fixed_arg_count
                    );
                }
                output_append_text(node->output, temp1);
                free(temp1);
                type_promotion(node);
                break;

            case OP_ARG_VALUE:
                if (!node->output) node->output = output_f();

                if (implicit_main_args) {
                    if (child1->register_num == DONT_ASSIGN_REGISTER) {
                        /* Child is a constant. */
                        temp2 = format_constant(child1->value_type, child1);
                        temp1 = mprintf("   getattrs %c%d,a1,0\n"
                                        "   ichkrng %s,1,%c%d\n"
                                        "   linkattr1 %c%d,a1,%s\n",
                                        node->register_type, node->register_num,
                                        temp2,
                                        node->register_type, node->register_num,
                                        node->register_type, node->register_num,
                                        temp2);
                        free(temp2);
                    } else {
                        /* Child is a register. */
                        temp1 = mprintf("   getattrs %c%d,a1,0\n"
                                        "   ichkrng %c%d,1,%c%d\n"
                                        "   linkattr1 %c%d,a1,%c%d\n",
                                        node->register_type, node->register_num,
                                        child1->register_type, child1->register_num,
                                        node->register_type, node->register_num,
                                        node->register_type, node->register_num,
                                        child1->register_type, child1->register_num);
                    }
                } else if (child1->register_num == DONT_ASSIGN_REGISTER) {
                    /* Child is a constant. */

                    /* Needed to calculate the argument number taking into account the number of visible fixed args. */
                    temp2 = format_constant(child1->value_type, child1);
                    {
                        int arg_ix = atoi(temp2) + fixed_arg_count;
                        temp1 = mprintf("   icopy %c%d,a0\n" /* Total number of arguments */
                                        "   isub %c%d,%c%d,%d\n"    /* Deduct # fixed arguments */
                                        "   ichkrng %s,1,%c%d\n"    /* Validate Range */
                                        "   linkarg %c%d,%d\n",     /* Link to argument (with added # fixed arguments) */

                                        node->register_type, node->register_num,

                                        node->register_type,
                                        node->register_num,
                                        node->register_type,
                                        node->register_num,
                                        fixed_arg_count,

                                        temp2,
                                        node->register_type, node->register_num,

                                        node->register_type, node->register_num,
                                        arg_ix);
                    }
                    free(temp2);
                } else {
                    /* Child is a register. */
                    temp1 = mprintf("   icopy %c%d,a0\n"    /* Total number of arguments */
                                    "   isub %c%d,%c%d,%d\n"       /* Deduct # of fixed arguments */
                                    "   ichkrng %c%d,1,%c%d\n"     /* Validate Range */
                                    "   linkarg %c%d,%c%d,%d\n",   /* Link to argument (third param adds # fixed arguments) */

                                    node->register_type, node->register_num,

                                    node->register_type,
                                    node->register_num,
                                    node->register_type,
                                    node->register_num,
                                    fixed_arg_count,

                                    child1->register_type, child1->register_num,
                                    node->register_type, node->register_num,

                                    node->register_type, node->register_num,
                                    child1->register_type, child1->register_num,
                                    fixed_arg_count);
                }

                output_append_text(node->output, temp1);
                free(temp1);

                /* Call child cleanup action */
                if (child1->cleanup) output_concat(node->output, child1->cleanup);

                /* Type Promotion */
                type_promotion(node);

                /* Set cleanup action */
                temp1 = mprintf("   unlink r%d\n", node->register_num);
                node_cleanup_replace_text(node, temp1);
                free(temp1);
                break;

            case OP_ARG_IX_EXISTS:
                if (!node->output) node->output = output_f();

                /* This is really a compatability operator - if the argument number given is smaller or equal
                 * to the number of variable arguments then it does exist otherwise it doesn't. If smaller than 1
                 * a signal should be thrown */
                if (implicit_main_args) {
                    if (child1->register_num == DONT_ASSIGN_REGISTER) {
                        /* Child is a constant. */
                        temp2 = format_constant(child1->value_type, child1);
                        temp1 = mprintf("   getattrs %c%d,a1,0\n"
                                        "   ilte %c%d,%s,%c%d\n",
                                        node->register_type, node->register_num,
                                        node->register_type, node->register_num,
                                        temp2,
                                        node->register_type, node->register_num);
                        free(temp2);
                    } else {
                        /* Child is a register. */
                        temp1 = mprintf("   ilt %c%d,%c%d,1\n"
                                        "   signalt \"OUT_OF_RANGE\",%c%d\n"
                                        "   getattrs %c%d,a1,0\n"
                                        "   ilte %c%d,%c%d,%c%d\n",
                                        node->register_type, node->register_num,
                                        child1->register_type, child1->register_num,
                                        node->register_type, node->register_num,
                                        node->register_type, node->register_num,
                                        node->register_type, node->register_num,
                                        child1->register_type, child1->register_num,
                                        node->register_type, node->register_num);
                    }
                } else if (child1->register_num == DONT_ASSIGN_REGISTER) {
                    /* Child is a constant. */
                    /* < 1 will already be checked */

                    /* Needed to calculate the argument number by adding #fixed args. */
                    temp2 = format_constant(child1->value_type, child1);
                    {
                        int arg_ix = atoi(temp2) + fixed_arg_count;
                        temp1 = mprintf("   icopy %c%d,a0\n"       /* Total number of arguments (fixed and variable) */
                                        "   ilte %c%d,%d,%c%d\n",  /* `Is <= number of registers? */

                                        node->register_type, node->register_num,

                                        node->register_type, node->register_num,
                                        arg_ix,
                                        node->register_type, node->register_num);
                    }
                    free(temp2);
                } else {
                    /* Child is a register. */
                    temp1 = mprintf("   ilt %c%d,%c%d,1\n"         /* Is parm < 1? */
                                    "   signalt \"OUT_OF_RANGE\",%c%d\n"   /* Signal if so */
                                    "   icopy %c%d,a0\n"           /* Total number of arguments */
                                    "   isub %c%d,%c%d,%d\n"       /* Deduct # of fixed arguments */
                                    "   ilte %c%d,%c%d,%c%d\n",    /* Is <= number of registers? */

                                    node->register_type, node->register_num,
                                    child1->register_type, child1->register_num,

                                    node->register_type, node->register_num,

                                    node->register_type, node->register_num,

                                    node->register_type, node->register_num,
                                    node->register_type, node->register_num,
                                    fixed_arg_count,

                                    node->register_type, node->register_num,
                                    child1->register_type, child1->register_num,
                                    node->register_type, node->register_num);
                }

                output_append_text(node->output, temp1);
                free(temp1);

                /* Call child cleanup action */
                if (child1->cleanup) output_concat(node->output, child1->cleanup);

                /* Type Promotion */
                type_promotion(node);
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
            case OP_TYPE_CAST:
            case OP_TYPE_IS:
            case OP_SIZEOF:
            case OP_BINARY_LENGTH:
            case OP_BINARY_AT:
            case OP_PACKED_AT:
            case OP_BINARY_FOR:
            case OP_BINARY_COMPARE:
            case OP_TYPEOF:
                emit_expression(node, payload);
                break;

	            case VAR_SYMBOL:
	            case VAR_TARGET:
                /* If we are a define no code is generated */
                if (node->parent->node_type == DEFINE) break;

                if (!node->output) node->output = output_f();

                if (node->node_type == VAR_SYMBOL && !child1 &&
                    node->symbolNode && node->symbolNode->symbol && node->symbolNode->symbol->scope &&
                    node->symbolNode->symbol->scope->defining_node &&
                    node->symbolNode->symbol->scope->defining_node->node_type == CLASS_DEF) {
                    /* Attribute Read */
                    int index = class_attribute_register_index(node->symbolNode->symbol);
                    char this_type = 'a'; int this_num = 1; /* Default for METHOD */
                    attribute_owner_register(node, node, &this_type, &this_num);

                    const char *typed_prefix = typed_attribute_access_prefix(node);
                    if (typed_prefix) {
                        temp1 = mprintf("   %sgetattr1 %c%d,%d,%c%d\n",
                                        typed_prefix,
                                        node->register_type, node->register_num,
                                        index, this_type, this_num);
                        output_append_text(node->output, temp1);
                        free(temp1);
                    } else if (class_attribute_is_flag_view(node->symbolNode->symbol)) {
                        unsigned int mask = class_attribute_flag_mask(node->symbolNode->symbol);

                        if (index == 0) {
                            temp1 = mprintf("   getandtp %c%d,%c%d,%u\n",
                                            node->register_type, node->register_num,
                                            this_type, this_num,
                                            mask);
                        } else {
                            temp1 = mprintf("   linkattr1 r%d,%c%d,%d\n"
                                            "   getandtp %c%d,r%d,%u\n"
                                            "   unlink r%d\n",
                                            node->additional_registers,
                                            this_type, this_num, index,
                                            node->register_type, node->register_num,
                                            node->additional_registers,
                                            mask,
                                            node->additional_registers);
                        }
                        output_append_text(node->output, temp1);
                        free(temp1);
                    } else {
                        int complex = class_attribute_is_complex(node->symbolNode->symbol);
                        int binary_memory_base =
                                complex && class_attribute_is_binary_memory_base(node);
                        int reference_target =
                                complex && class_attribute_is_reference_target(node);
                        int transient_component = binary_memory_base || reference_target;
                        int direct_component_owner =
                                index == 0 &&
                                (reference_target ||
                                 (binary_memory_base &&
                                  node->symbolNode->symbol->type == TP_BINARY &&
                                  class_attribute_view_equals(node->symbolNode->symbol, "binary")));
                        int link_reg_num = complex && !transient_component ?
                                           node->additional_registers : node->register_num;
                        char link_reg_type = complex && !transient_component ?
                                             'r' : node->register_type;

                        if (direct_component_owner) {
                            /*
                             * register.0.binary is the binary component of the
                             * receiver itself. A binary-memory operation has an
                             * exact component contract, so use that storage as a
                             * transient non-escaping borrow. This avoids both the
                             * typed-view payload copy and an unnecessary local
                             * link/unlink pair. An explicit reference to any
                             * register.0 view likewise targets the receiver's
                             * physical value rather than a detached local copy.
                             */
                            node->register_type = this_type;
                            node->register_num = this_num;
                        } else if (index == 0) {
                            temp1 = mprintf("   link %c%d,%c%d\n",
                                            link_reg_type, link_reg_num,
                                            this_type, this_num);
                            output_append_text(node->output, temp1);
                            free(temp1);
                        } else {
                            temp1 = mprintf("   linkattr1 %c%d,%c%d,%d\n",
                                            link_reg_type, link_reg_num,
                                            this_type, this_num, index);
                            output_append_text(node->output, temp1);
                            free(temp1);
                        }

                        if (direct_component_owner) {
                            /* The owner register remains bound for its normal lifetime. */
                        } else if (transient_component) {
                            /*
                             * A binary-memory operation borrows the selected
                             * component only until that operation has consumed
                             * it. An explicit reference similarly captures the
                             * underlying linked locator before cleanup instead
                             * of referring to a detached temporary. Stores
                             * therefore mutate the owner in place, while reads
                             * avoid detaching and copying the whole binary merely
                             * to consume one bounded value.
                             */
                            temp1 = mprintf("   unlink %c%d\n",
                                            node->register_type,
                                            node->register_num);
                            node_cleanup_replace_text(node, temp1);
                            free(temp1);
                        } else if (complex) {
                            temp1 = mprintf("   %scopy %c%d,r%d\n"
                                            "   unlink r%d\n",
                                            tp_prefix,
                                            node->register_type, node->register_num,
                                            link_reg_num,
                                            link_reg_num);
                            output_append_text(node->output, temp1);
                            free(temp1);
                        } else {
                            /* Cleanup */
                            temp1 = mprintf("   unlink %c%d\n", node->register_type, node->register_num);
                            node_cleanup_replace_text(node, temp1);
                            free(temp1);
                        }
                    }

	                    type_promotion(node);
	                    append_symbol_trace_event(node->output,
	                                              RXBIN_TRACE_KIND_VARIABLE,
	                                              RXBIN_TRACE_MODE_R | RXBIN_TRACE_MODE_I,
	                                              node,
	                                              node,
	                                              0,
	                                              0);
	                    break;
	                } else if (child1) {
                    /* We are an array */
                    /* Essentially, we are linking the found array element as the nodes result - which will need unlinking later */
                    char from_reg_type = node->symbolNode->symbol->register_type;
                    int from_reg_num = node->symbolNode->symbol->register_num;
                    char unlink_needed = 0;

                    char property_regs = 0;
                    if (node->symbolNode && node->symbolNode->symbol &&
                        node->symbolNode->symbol->scope &&
                        node->symbolNode->symbol->scope->defining_node &&
                        node->symbolNode->symbol->scope->defining_node->node_type == CLASS_DEF) {
                        int complex;
                        int link_reg_num;
                        int base_reg_num;
                        
                        /* Attribute Read - link the array into the first additional register */
                        int index = class_attribute_register_index(node->symbolNode->symbol);

                        char this_type = 'a'; int this_num = 1; /* Default for METHOD */
                        attribute_owner_register(node, node, &this_type, &this_num);
                        complex = class_attribute_is_complex(node->symbolNode->symbol);
                        property_regs = complex ? 2 : 1;
                        link_reg_num = node->additional_registers;
                        base_reg_num = complex ? node->additional_registers + 1 : node->additional_registers;

                        if (index == 0) {
                            temp1 = mprintf("   link r%d,%c%d\n",
                                            link_reg_num,
                                            this_type, this_num);
                        } else {
                            temp1 = mprintf("   linkattr1 r%d,%c%d,%d\n",
                                            link_reg_num,
                                            this_type, this_num, index);
                        }
                        output_append_text(node->output, temp1);
                        free(temp1);

                        if (complex) {
                            temp1 = mprintf("   copy r%d,r%d\n"
                                            "   unlink r%d\n",
                                            base_reg_num,
                                            link_reg_num,
                                            link_reg_num);
                            output_append_text(node->output, temp1);
                            free(temp1);
                        } else {
                            /* Add cleanup to unlink this property reference */
                            temp1 = mprintf("   unlink r%d\n", base_reg_num);
                            node_cleanup_replace_text(node, temp1);
                            free(temp1);
                        }

                        from_reg_type = 'r';
                        from_reg_num = base_reg_num;
                    }
                    int math_reg = node->additional_registers + property_regs;

                    /* Now we need to link the array elements */
	                    while (child1) {
	                        int base = node->symbolNode->symbol->dim_base[ast_chdi(child1)];

	                        if (child1->output) output_concat(node->output, child1->output);
	                        append_compound_trace_event(node->output, node, child1, 0, 0);

	                        if (node->node_type == VAR_SYMBOL && child1->node_type == NOVAL) {
                            /* This is the logic for getting the number of elements in an array */
                            /* This is last parameter - we may have done earlier parameters */

                            if (!unlink_needed) {
                                /* No unlinking funny business - i.e. we are the first dimension */
                                if (node->symbolNode->symbol->dim_elements[ast_chdi(child1)]) {
                                    /* For fixed arrays we just return the upperbound (taking into the base) */
                                    temp1 = mprintf("   load r%d,%d\n",
                                                    node->register_num,
                                                    node->symbolNode->symbol->dim_elements[ast_chdi(child1)] +
                                                    base - 1);
                                } else {
                                    /* Return the max array element taking into account the array base */
                                    temp1 = mprintf("   getattrs r%d,%c%d,%d\n",
                                                    node->register_num,
                                                    from_reg_type,
                                                    from_reg_num,
                                                    base - 1);
                                }
                            } else {
                                /* The register of the attribute is linked so ... */
                                unlink_needed = 0;   /* ... we will unlink it here */
                                if (node->symbolNode->symbol->dim_elements[ast_chdi(child1)]) {
                                    /* For fixed arrays we just return the upperbound (taking into the base) */
                                    /* We have linked and worked though all the dimensions to get here and then
                                     * don't actually use the linked register (!), but we have checked all the parameters
                                     * to this point so actually IT IS valid to do this */
                                    temp1 = mprintf(
                                            "   unlink r%d\n"
                                            "   load r%d,%d\n",
                                                    node->register_num,
                                                    node->register_num,
                                                    node->symbolNode->symbol->dim_elements[ast_chdi(child1)] +
                                                    base - 1);
                                } else {
                                    /* Return the max array element taking into account the array base */
                                    /* We need to copy via the additional register so we can unlink correctly */
                                    temp1 = mprintf("   getattrs r%d,%c%d,%d\n"
                                                    "   unlink r%d\n"
                                                    "   icopy r%d,r%d\n",
                                                    math_reg,
                                                    from_reg_type,
                                                    from_reg_num,
                                                    base - 1,

                                                    node->register_num,

                                                    node->register_num,
                                                    math_reg);
                                }
                            }
                            output_append_text(node->output, temp1);
                            free(temp1);

                            /* Call child cleanup action */
                            if (child1->cleanup) output_concat(node->output, child1->cleanup);

                            /* Should be no more dimensions so we are done */
                            goto var_symbol_end;
                        }

                        /* This is the logic to get the register attribute for this parameter (child1) */

                        /* Make temp2 the base 1 element index number */
                        if (child1->node_type == INTEGER || child1->node_type == CONSTANT || child1->node_type == STRING) {
                            /* Make temp2 the base 1 element index number */
                            temp2 = format_constant(child1->value_type, child1);
                            if (base != 1 && (child1->node_type == INTEGER || child1->node_type == CONSTANT)) {
                                int ix = atoi(temp2) + 1 - base;
                                free(temp2);
                                temp2 = mprintf("%d", ix);
                            }
                        } else temp2 = 0;

                        /* Capacity and one-based link are one semantic array access.
                         * Keep the compiler-only adjusted index out of the emitted
                         * register file and let the VM perform the unit directly. */
                        if (child1->node_type == INTEGER ||
                            child1->node_type == CONSTANT ||
                            child1->node_type == STRING) {
                            if (child1->value_type != TP_INTEGER) {
                                mknd_err(child1, "BAD_CONVERSION");
                            }
                            if (node->symbolNode->symbol->dim_elements[ast_chdi(child1)]) {
                                temp1 = mprintf("   setattrs %c%d,%d\n"
                                                "   linkattr1 r%d,%c%d,%s\n",
                                                from_reg_type, from_reg_num,
                                                node->symbolNode->symbol->dim_elements[ast_chdi(child1)],
                                                node->register_num,
                                                from_reg_type, from_reg_num,
                                                temp2);
                            } else {
                                temp1 = mprintf("   minlinkattr1 r%d,%c%d,%s\n",
                                                node->register_num,
                                                from_reg_type, from_reg_num,
                                                temp2);
                            }
                        } else if (node->symbolNode->symbol->dim_elements[ast_chdi(child1)]) {
                            if (base == 1) {
                                temp1 = mprintf("   setlinkattr1 r%d,%c%d,%d,%c%d\n",
                                                node->register_num,
                                                from_reg_type, from_reg_num,
                                                node->symbolNode->symbol->dim_elements[ast_chdi(child1)],
                                                child1->register_type, child1->register_num);
                            } else {
                                temp1 = mprintf("   setlinkattr1 r%d,%c%d,%d,%c%d,%d\n",
                                                node->register_num,
                                                from_reg_type, from_reg_num,
                                                node->symbolNode->symbol->dim_elements[ast_chdi(child1)],
                                                child1->register_type, child1->register_num,
                                                1 - base);
                            }
                        } else {
                            temp1 = mprintf("   minlinkattr1 r%d,%c%d,%c%d,%d\n",
                                            node->register_num,
                                            from_reg_type, from_reg_num,
                                            child1->register_type, child1->register_num,
                                            1 - base);
                        }

                        unlink_needed = 1; /* We will need to define a cleanup action to unlink */
                        output_append_text(node->output, temp1);
                        free(temp1);
                        if (temp2) free(temp2);

                        /* Call child cleanup action */
                        if (child1->cleanup) output_concat(node->output, child1->cleanup);

                        /* Loop round to the next parameter */
                        from_reg_type = 'r';
                        from_reg_num = node->register_num;
                        child1 = child1->sibling;
                    }

                    /* Set cleanup action */
                    if (unlink_needed) {
                        temp1 = mprintf("   unlink r%d\n", node->register_num);
                        node_cleanup_prepend_text(node, temp1);
                        free(temp1);
                    }
                }
	                var_symbol_end:

	                if (node->node_type == VAR_SYMBOL) {
	                    type_promotion(node);
	                    append_symbol_trace_event(node->output,
	                                              RXBIN_TRACE_KIND_VARIABLE,
	                                              RXBIN_TRACE_MODE_R | RXBIN_TRACE_MODE_I,
	                                              node,
	                                              node,
	                                              0,
	                                              0);
	                }
	                break;

            case VAR_REFERENCE:
                break;

            case NOVAL:
                /* Set the node output as null */
                if (!node->output) node->output = output_f();
                break;

            case CLASS:
                /* A scalar object class literal is a typed but uninitialized object.
                 * Scalar built-ins and arrays keep the historical null/default value. */
                if (!node->output) node->output = output_f();
                ret_type = node->register_type;
                ret_num = node->register_num;
                if (ret_num < 0 &&
                    node->parent &&
                    (node->parent->node_type == DEFINE ||
                     node->parent->node_type == ASSIGN ||
                     node->parent->node_type == ARG)) {
                    ASTNode *target_node = ast_chdn(node->parent, 0);
                    if (target_node) {
                        ret_type = target_node->register_type;
                        ret_num = target_node->register_num;
                        if (ret_num < 0 &&
                            target_node->symbolNode &&
                            target_node->symbolNode->symbol) {
                            ret_type = target_node->symbolNode->symbol->register_type;
                            ret_num = target_node->symbolNode->symbol->register_num;
                        }
                    }
                }
                if (node->value_type == TP_OBJECT && node->value_dims == 0) {
                    char *class_name = node->value_class ? strdup(node->value_class) :
                            rxcp_normalize_source_symbol_name(node->node_string,
                                                              node->node_string_length,
                                                              1,
                                                              0);
                    temp1 = mprintf("   setobjuninit %c%d,\"%s\"\n",
                                    ret_type,
                                    ret_num,
                                    class_name ? class_name : "");
                    if (class_name) free(class_name);
                } else {
                    temp1 = mprintf("   null %c%d\n", ret_type, ret_num);
                }
                output_append_text(node->output, temp1);
                free(temp1);
                break;

            case CONSTANT:
            case CONST_SYMBOL:
            case STRING:
            case BINARY:
            case FLOAT:
            case DECIMAL:
            case INTEGER:
            case BLOCK_EXPR:
                emit_expression(node, payload);
                break;

            case CONSTANT_DEF:
                break;

            case ASSEMBLER: {
                ASTNode *operand;
                char *line;
                int first_operand = 1;

                /* Add source metadata */
                comment_meta = get_metaline(node);
                if (node->output) output_prepend_text(comment_meta, node->output);
                else node->output = output_fs(comment_meta);
                free(comment_meta);

                /* Add Variable Metadata */
                add_variable_metadata(node);

                /* We will build the assembler instruction */
                /* First the command */
                char* inst = mprintf("   %.*s",
                                     printf_string_precision(node->node_string_length), node->node_string);

                /* Lower case the instruction */
                int l;
                for (l = 0; inst[l]; l++) {
                    inst[l] = (char)tolower(inst[l]);
                }

                line = inst;
                inst = 0;
                for (operand = node->child; operand; operand = operand->sibling) {
                    char *arg;
                    char *next_line;
                    if (operand->node_type == FUNC_SYMBOL) {
                        arg = mprintf("%.*s()",
                                      printf_string_precision(operand->node_string_length),
                                      operand->node_string);
                    } else if (operand->register_num == DONT_ASSIGN_REGISTER) {
                        arg = format_constant(operand->target_type, operand);
                    } else {
                        output_concat(node->output, operand->output);
                        arg = mprintf("%c%d", operand->register_type, operand->register_num);
                    }
                    next_line = mprintf("%s%s%s", line, first_operand ? " " : ",", arg);
                    free(line);
                    free(arg);
                    line = next_line;
                    first_operand = 0;
                }
                /* Evaluating a SIGNAL payload can inline a getter from a
                 * library source file. Restore the causing clause before the
                 * instruction so the VM records the authored SIGL. */
                if (node->node_string_length == 6 &&
                    strncasecmp(node->node_string, "signal", 6) == 0 &&
                    node->child) {
                    comment_meta = get_metaline(node);
                    output_append_text(node->output, comment_meta);
                    free(comment_meta);
                }
                if (node->source_provenance == AST_SOURCE_SYNTHETIC &&
                    node->node_string_length == 4 &&
                    strncasecmp(node->node_string, "copy", 4) == 0 &&
                    node->child && node->child->sibling &&
                    !node->child->sibling->sibling &&
                    node->child->register_num >= 0 &&
                    node->child->register_type == node->child->sibling->register_type &&
                    node->child->register_num == node->child->sibling->register_num) {
                    temp1 = strdup("");
                } else {
                    temp1 = mprintf("%s\n", line);
                }
                free(line);

                /* Finally, append it to the output */
                output_append_text(node->output, temp1);

                /* Canonical inline EXPOSE bindings use an existing LINK AST.
                 * These flags survive template import/cloning, so rebuild the
                 * scoped pointer cleanup here rather than serialize a list.
                 * The formal borrows its cell; it never owns caller lifetime. */
                if (node->is_compiler_added && node->node_string &&
                    node->node_string_length == 4 &&
                    strncasecmp(node->node_string, "link", 4) == 0 &&
                    node->child && !node->child->child &&
                    node->child->register_type == 'r' &&
                    node->child->symbolNode && node->child->symbolNode->symbol) {
                    Symbol *formal = node->child->symbolNode->symbol;
                    if (formal->scope == node->scope && formal->is_arg &&
                        formal->is_ref_arg && !formal->is_this &&
                        !formal->inline_value_alias) {
                        scp_add_dereference_symbol(node->scope, formal);
                    }
                }

                /* The receiver-storage inliner emits explicit live links and
                 * a matching normal-path unlink.  Retain the same cleanup as
                 * a detached non-local branch action so a surrounding SIGNAL
                 * handler cannot bypass it. */
                if (node->source_provenance == AST_SOURCE_SYNTHETIC &&
                    node->child && node->child->register_type == 'r' &&
                    node->child->register_num >= 0 && node->node_string &&
                    ((node->node_string_length == 7 &&
                      strncasecmp(node->node_string, "linkref", 7) == 0) ||
                     (node->node_string_length == 9 &&
                      strncasecmp(node->node_string, "linkattr1", 9) == 0))) {
                    char *unlink_line;

                    if (node->branch_cleanup) f_output(node->branch_cleanup);
                    unlink_line = mprintf("   unlink r%d\n",
                                          node->child->register_num);
                    node->branch_cleanup = output_fs(unlink_line);
                    free(unlink_line);
                }

                for (operand = node->child; operand; operand = operand->sibling) {
                    if (operand->cleanup) output_concat(node->output, operand->cleanup);
                }

                /* Clean up */
                free(temp1);
                free(inst);
            }
            break;

            case DEFINE:
                if (node->scope &&
                    node->scope->type != SCOPE_CLASS &&
                    child1 &&
                    child2 &&
                    child2->node_type == CLASS &&
                    child2->value_type == TP_OBJECT &&
                    child2->value_dims == 0) {
                    char *class_name;
                    if (!node->output) node->output = output_f();
                    class_name = child2->value_class ? strdup(child2->value_class) :
                            rxcp_normalize_source_symbol_name(child2->node_string,
                                                              child2->node_string_length,
                                                              1,
                                                              0);
                    temp1 = mprintf("   setobjuninit %c%d,\"%s\"\n",
                                    child1->register_num < 0 && child1->symbolNode && child1->symbolNode->symbol ?
                                            child1->symbolNode->symbol->register_type : child1->register_type,
                                    child1->register_num < 0 && child1->symbolNode && child1->symbolNode->symbol ?
                                            child1->symbolNode->symbol->register_num : child1->register_num,
                                    class_name ? class_name : "");
                    output_append_text(node->output, temp1);
                    free(temp1);
                    if (class_name) free(class_name);
                }
                break;

	            case ASSIGN: {
	                int trace_assignment_event = 1;
	                /* Add source metadata */
	                comment_meta = get_metaline(node);
	                trace_step_id = trace_source_step_id_from_metaline(comment_meta);
	                trace_clause_id = trace_clause_id_from_metaline(comment_meta);
	                if (node->output) output_prepend_text(comment_meta, node->output);
	                else node->output = output_fs(comment_meta);
	                free(comment_meta);

                /* Add Variable Metadata */
                add_variable_metadata(node);
		                output_concat(node->output, child1->output);
		                output_concat(node->output, child2->output);
		                output_apply_trace_source_ids(node->output, trace_step_id, trace_clause_id);

	                if (rxcp_binary_memory_is_access(child1)) {
                    RxcpBinaryStorageInfo info;
                    ASTNode *type_node = 0;
                    ASTNode *base = 0;
                    ASTNode *offset = 0;

                    if (rxcp_binary_memory_at_parts(child1, &type_node, &base, &offset) &&
                        (child1->node_type == OP_PACKED_AT
                             ? rxcp_packed_storage_info(type_node, &info)
                             : rxcp_binary_storage_info(type_node, &info)) &&
                        base &&
                        offset) {
                        if (info.is_fixed) {
                            temp1 = mprintf("   %s %c%d,%c%d,%c%d\n",
                                            info.rxas_set,
                                            base->register_type,
                                            base->register_num,
                                            offset->register_type,
                                            offset->register_num,
                                            child2->register_type,
                                            child2->register_num);
                            output_append_text(node->output, temp1);
                            free(temp1);
                        } else if ((info.value_type == TP_STRING || info.value_type == TP_DECIMAL) &&
                                   child1->node_type == OP_BINARY_AT) {
                            char *value_operand = register_operand(child2, TP_STRING);
                            if (info.value_type == TP_DECIMAL) {
                                temp1 = mprintf("   dtos %c%d\n",
                                                child2->register_type,
                                                child2->register_num);
                                output_append_text(node->output, temp1);
                                free(temp1);
                            }
                            temp1 = mprintf("   bsets %c%d,%c%d,%s\n",
                                            base->register_type,
                                            base->register_num,
                                            offset->register_type,
                                            offset->register_num,
                                            value_operand);
                            output_append_text(node->output, temp1);
                            free(temp1);
                            free(value_operand);
                        }
                    }
                    trace_assignment_event = 0;
	                } else if (child1->symbolNode && child1->symbolNode->symbol && child1->symbolNode->symbol->scope &&
                    !child1->child &&
                    child1->symbolNode->symbol->scope->defining_node &&
                    child1->symbolNode->symbol->scope->defining_node->node_type == CLASS_DEF) {
                    /* Attribute Write */
                    int index = class_attribute_register_index(child1->symbolNode->symbol);

                    char this_type = 'a'; int this_num = 1; /* Default for METHOD */
                    attribute_owner_register(child1, child1, &this_type, &this_num);
                    const char *typed_prefix = typed_attribute_access_prefix(child1);
                    if (typed_prefix) {
                        char *source = register_operand(child2, child1->value_type);
                        temp1 = mprintf("   %ssetattr1 %c%d,%d,%s\n",
                                        typed_prefix, this_type, this_num,
                                        index, source);
                        free(source);
                    } else if (class_attribute_is_flag_view(child1->symbolNode->symbol)) {
                        unsigned int mask = class_attribute_flag_mask(child1->symbolNode->symbol);

                        if (index == 0) {
                            temp1 = mprintf("   settpmask %c%d,%c%d,%u\n",
                                            this_type, this_num,
                                            child2->register_type, child2->register_num,
                                            mask);
                        } else {
                            temp1 = mprintf("   linkattr1 %c%d,%c%d,%d\n"
                                            "   settpmask %c%d,%c%d,%u\n"
                                            "   unlink %c%d\n",
                                            child1->register_type, child1->register_num,
                                            this_type, this_num,
                                            index,
                                            child1->register_type, child1->register_num,
                                            child2->register_type, child2->register_num,
                                            mask,
                                            child1->register_type, child1->register_num);
                        }
                    } else if (index == 0) {
                        if (class_attribute_is_complex(child1->symbolNode->symbol)) {
                            temp1 = mprintf("   link %c%d,%c%d\n"
                                            "   %scopy %c%d,%c%d\n"
                                            "   unlink %c%d\n",
                                            child1->register_type, child1->register_num,
                                            this_type, this_num,
                                            tp_prefix,
                                            child1->register_type, child1->register_num,
                                            child2->register_type, child2->register_num,
                                            child1->register_type, child1->register_num);
                        } else {
                            temp1 = mprintf("   link %c%d,%c%d\n"
                                            "   %scopy %c%d,%c%d\n"
                                            "   unlink %c%d\n",
                                            child1->register_type, child1->register_num,
                                            this_type, this_num,
                                            tp_prefix,
                                            child1->register_type, child1->register_num,
                                            child2->register_type, child2->register_num,
                                            child1->register_type, child1->register_num);
                        }
                    } else if (strcmp(tp_prefix, "i") == 0) {
                        temp1 = mprintf("   isetattr1 %c%d,%d,%c%d\n",
                                        this_type, this_num,
                                        index,
                                        child2->register_type, child2->register_num);
                    } else {
                        if (class_attribute_is_complex(child1->symbolNode->symbol)) {
                            temp1 = mprintf("   linkattr1 %c%d,%c%d,%d\n"
                                            "   %scopy %c%d,%c%d\n"
                                            "   unlink %c%d\n",
                                            child1->register_type, child1->register_num,
                                            this_type, this_num,
                                            index,
                                            tp_prefix,
                                            child1->register_type, child1->register_num,
                                            child2->register_type, child2->register_num,
                                            child1->register_type, child1->register_num);
                        } else {
                            temp1 = mprintf("   linkattr1 %c%d,%c%d,%d\n"
                                            "   %scopy %c%d,%c%d\n"
                                            "   unlink %c%d\n",
                                            child1->register_type, child1->register_num,
                                            this_type, this_num,
                                            index,
                                            tp_prefix,
                                            child1->register_type, child1->register_num,
                                            child2->register_type, child2->register_num,
                                            child1->register_type, child1->register_num);
                        }
                    }
                    output_append_text(node->output, temp1);
                    free(temp1);
                    trace_assignment_event = 0;
	                } else if (!node->flow_skip_assignment_store &&
                    (child1->register_num != child2->register_num ||
                     child1->register_type != child2->register_type)) {
                    int aggregate_assign =
                            !child1->child &&
                            (child1->value_dims > 0 || child1->target_dims > 0 ||
                             child2->value_dims > 0 || child2->target_dims > 0 ||
                             child1->value_type == TP_REFERENCE || child1->target_type == TP_REFERENCE ||
                             child2->value_type == TP_REFERENCE || child2->target_type == TP_REFERENCE);

                    if (aggregate_assign) {
                        temp1 = mprintf("   copy %c%d,%c%d\n",
                                        child1->register_type,
                                        child1->register_num,
                                        child2->register_type,
                                        child2->register_num);
                    } else {
                        temp1 = mprintf("   %scopy %c%d,%c%d\n",
                                        tp_prefix,
                                        child1->register_type,
                                        child1->register_num,
                                        child2->register_type,
                                        child2->register_num);
                    }
	                    output_append_text(node->output, temp1);
	                    free(temp1);
	                }
	                if (trace_assignment_event) {
	                    append_symbol_trace_event(node->output,
	                                              RXBIN_TRACE_KIND_ASSIGNMENT,
	                                              RXBIN_TRACE_MODE_R | RXBIN_TRACE_MODE_I,
	                                              child1,
	                                              node->flow_skip_assignment_store ? child2 : child1,
	                                              trace_step_id,
	                                              trace_clause_id);
	                }
	                output_concat(node->output, child2->cleanup);
                if (node->parent->node_type == REPEAT) {
                    /* Defer cleanup for repeat - the inc/to needs the register */
                    node->cleanup = child1->cleanup;
                    child1->cleanup = 0;
                }
                else output_concat(node->output, child1->cleanup);
                break;
            }

                case ARRAY_APPEND: {
                    int index_reg;
                    int link_reg;
                    char *value_prefix;

                    emit_statement_source_metadata(node, &trace_step_id, &trace_clause_id);
                    output_concat(node->output, child1->output);
                    output_concat(node->output, child2->output);
                    output_apply_trace_source_ids(node->output, trace_step_id, trace_clause_id);

                    index_reg = node->additional_registers;
                    link_reg = node->additional_registers + 1;
                    value_prefix = array_value_copy_prefix(child2, child1);
                    temp1 = mprintf("   getattrs r%d,%c%d,0\n"
                                    "   iadd r%d,r%d,1\n"
                                    "   insattrs1 %c%d,r%d,1\n"
                                    "   linkattr1 r%d,%c%d,r%d\n"
                                    "   %scopy r%d,%c%d\n"
                                    "   unlink r%d\n",
                                    index_reg,
                                    child1->register_type, child1->register_num,
                                    index_reg, index_reg,
                                    child1->register_type, child1->register_num, index_reg,
                                    link_reg, child1->register_type, child1->register_num, index_reg,
                                    value_prefix, link_reg, child2->register_type, child2->register_num,
                                    link_reg);
                    output_append_text(node->output, temp1);
                    free(temp1);
                    output_concat(node->output, child2->cleanup);
                    output_concat(node->output, child1->cleanup);
                    break;
                }

                case ARRAY_INSERT: {
                    int link_reg;
                    char *value_prefix;
                    char *index;

                    emit_statement_source_metadata(node, &trace_step_id, &trace_clause_id);
                    output_concat(node->output, child1->output);
                    output_concat(node->output, child2->output);
                    output_concat(node->output, child3->output);
                    output_apply_trace_source_ids(node->output, trace_step_id, trace_clause_id);

                    link_reg = node->additional_registers;
                    value_prefix = array_value_copy_prefix(child2, child1);
                    index = register_operand(child3, TP_INTEGER);
                    temp1 = mprintf("   insattrs1 %c%d,%s,1\n"
                                    "   linkattr1 r%d,%c%d,%s\n"
                                    "   %scopy r%d,%c%d\n"
                                    "   unlink r%d\n",
                                    child1->register_type, child1->register_num, index,
                                    link_reg, child1->register_type, child1->register_num, index,
                                    value_prefix, link_reg, child2->register_type, child2->register_num,
                                    link_reg);
                    output_append_text(node->output, temp1);
                    free(temp1);
                    free(index);
                    output_concat(node->output, child3->cleanup);
                    output_concat(node->output, child2->cleanup);
                    output_concat(node->output, child1->cleanup);
                    break;
                }

                case ARRAY_REMOVE: {
                    char *index;
                    char *count;

                    emit_statement_source_metadata(node, &trace_step_id, &trace_clause_id);
                    output_concat(node->output, child1->output);
                    output_concat(node->output, child2->output);
                    if (child3) output_concat(node->output, child3->output);
                    output_apply_trace_source_ids(node->output, trace_step_id, trace_clause_id);

                    index = register_operand(child2, TP_INTEGER);
                    count = child3 ? register_operand(child3, TP_INTEGER) : strdup("1");
                    temp1 = mprintf("   delattrs1 %c%d,%s,%s\n",
                                    child1->register_type, child1->register_num,
                                    index, count);
                    output_append_text(node->output, temp1);
                    free(temp1);
                    free(index);
                    free(count);
                    if (child3) output_concat(node->output, child3->cleanup);
                    output_concat(node->output, child2->cleanup);
                    output_concat(node->output, child1->cleanup);
                    break;
                }

                case ARRAY_REMOVE_RANGE: {
                    int count_reg;
                    int bool_reg;
                    char *first;
                    char *last;

                    emit_statement_source_metadata(node, &trace_step_id, &trace_clause_id);
                    output_concat(node->output, child1->output);
                    output_concat(node->output, child2->output);
                    output_concat(node->output, child3->output);
                    output_apply_trace_source_ids(node->output, trace_step_id, trace_clause_id);

                    count_reg = node->additional_registers;
                    bool_reg = node->additional_registers + 1;
                    first = register_operand(child2, TP_INTEGER);
                    last = register_operand(child3, TP_INTEGER);
                    temp1 = mprintf("   isub r%d,%s,%s\n"
                                    "   iadd r%d,r%d,1\n"
                                    "   ilte r%d,r%d,0\n"
                                    "   brt l%darrayremoveend,r%d\n"
                                    "   delattrs1 %c%d,%s,r%d\n"
                                    "l%darrayremoveend:\n",
                                    count_reg, last, first,
                                    count_reg, count_reg,
                                    bool_reg, count_reg,
                                    node->node_number, bool_reg,
                                    child1->register_type, child1->register_num, first, count_reg,
                                    node->node_number);
                    output_append_text(node->output, temp1);
                    free(temp1);
                    free(first);
                    free(last);
                    output_concat(node->output, child3->cleanup);
                    output_concat(node->output, child2->cleanup);
                    output_concat(node->output, child1->cleanup);
                    break;
                }

                case ARRAY_CLEAR:
                    emit_statement_source_metadata(node, &trace_step_id, &trace_clause_id);
                    output_concat(node->output, child1->output);
                    output_apply_trace_source_ids(node->output, trace_step_id, trace_clause_id);
                    temp1 = mprintf("   setattrs %c%d,0\n",
                                    child1->register_type, child1->register_num);
                    output_append_text(node->output, temp1);
                    free(temp1);
                    output_concat(node->output, child1->cleanup);
                    break;

            case NOP:
            case TRACE_CLAUSE:
            case FRAME_LABEL:
            case FRAME_BRANCH:
            case FRAME_HANDLER_ON:
            case FRAME_HANDLER_OFF:
                emit_flow(node, pl);
                break;

            case SAY:
                emit_flow(node, pl);
                break;

            case RETURN:
                emit_flow(node, pl);
                break;

            case LEAVE_WITH:
                emit_flow(node, pl);
                break;

            case IF:
                emit_flow(node, pl);
                break;

            case OPT_DISPATCH:
                emit_flow(node, pl);
                break;

            case DO: /* DO LOOP */
            case SIGNAL_BLOCK:
                emit_flow(node, pl);
                break;

            case REPEAT:
                emit_flow(node, pl);
                break;

            case FOR:
                emit_flow(node, pl);
                break;

            case TO:
                emit_flow(node, pl);
                break;

            case BY:
                emit_flow(node, pl);
                break;

            case WHILE:
                emit_flow(node, pl);
                break;

            case UNTIL:
                emit_flow(node, pl);
                break;

            case LEAVE:
                emit_flow(node, pl);
                break;

            case ITERATE:
                emit_flow(node, pl);
                break;

            default:;
        }
    }

    else {
        /* IN - TOP DOWN */

        switch (node->node_type) {
            case INSTRUCTIONS:
                if (!node->output) node->output = output_f();
                add_scope_initiators(node);
                break;

            default:
                break;
        }
    }

    return result_normal;
}

static void reset_constant_alias(Symbol *symbol, void *payload) {
    (void)payload;
    if (!symbol || !symbol->constant_alias) return;
    symbol->constant_alias->used = 0;
    symbol->constant_alias->emitted = 0;
}

static void reset_constant_aliases(Scope *scope) {
    size_t i;

    if (!scope) return;
    scp_4all(scope, reset_constant_alias, 0);
    for (i = 0; i < scp_noch(scope); i++) {
        reset_constant_aliases(scp_chd(scope, i));
    }
}

void emit(Context *context, FILE *output) {
    walker_payload payload;

    payload.context = context;
    payload.file = output;
    payload.globals = 0;
    payload.emitted_native_dependencies = dpa_f();

    if (context->ast && context->ast->scope) {
        reset_constant_aliases(context->ast->scope);
    }
    ast_wlkr(context->ast, register_walker, (void *) &payload);

    reset_metaline_source_file(context->file_name);
    ast_wlkr(context->ast, emit_walker, (void *) &payload);
    free_dpa(payload.emitted_native_dependencies);
}

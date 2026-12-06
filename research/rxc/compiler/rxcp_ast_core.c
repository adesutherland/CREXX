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
 * AST Node Management and Memory Operations
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>
#include "rxcpmain.h"
#include "rxcp_tokens.h"
#include "rxcp_source_tree.h"
#include "rxcp_contract.h"
#ifndef NUTF8
#include "utf.h"
#endif

ASTArgumentPassingMode ast_argument_passing_mode(const ASTNode *call,
                                                const ASTNode *argument) {
    if (argument && (argument->is_ref_arg ||
        (call && call->node_type == MEMBER_CALL && call->child == argument))) {
        return AST_ARGUMENT_LIVE;
    }
    return AST_ARGUMENT_VALUE;
}

static void ast_copy_reporting_anchors(ASTNode *dest, ASTNode *src) {
    size_t i;

    if (!dest || !src) return;

    dest->emit_primary_reporting_anchor = src->emit_primary_reporting_anchor;
    for (i = 0; i < src->reporting_source_count; i++) {
        ast_add_reporting_source_node(dest, src->reporting_source_nodes[i]);
    }
}

static int ast_origin_is_internal_diagnostic(ASTNode *node) {
    ASTNode *current;

    if (!node) return 0;
    if (node->context && node->context->in_exit_bridge) return 1;

    current = node;
    while (current) {
        if (current->mark_internal_diagnostics) return 1;
        current = current->parent;
    }

    return 0;
}

void ast_set_primary_source_node(ASTNode *node, SourceNode *source_node, ASTSourceProvenance provenance) {
    if (!node) return;

    node->source_node = source_node;
    if (source_node && provenance != AST_SOURCE_NONE) node->source_provenance = (char)provenance;
    else node->source_provenance = AST_SOURCE_NONE;
}

void ast_enable_primary_reporting_anchor(ASTNode *node) {
    if (!node) return;
    node->emit_primary_reporting_anchor = 1;
}

int ast_add_reporting_source_node(ASTNode *node, SourceNode *source_node) {
    SourceNode **new_nodes;
    size_t i;

    if (!node || !source_node) return 0;
    if (node->source_node == source_node) return 1;

    for (i = 0; i < node->reporting_source_count; i++) {
        if (node->reporting_source_nodes[i] == source_node) return 1;
    }

    if (node->reporting_source_count == node->reporting_source_capacity) {
        size_t new_capacity;

        new_capacity = node->reporting_source_capacity == 0 ? 2 : node->reporting_source_capacity * 2;
        new_nodes = realloc(node->reporting_source_nodes, sizeof(SourceNode *) * new_capacity);
        if (!new_nodes) return 0;

        node->reporting_source_nodes = new_nodes;
        node->reporting_source_capacity = new_capacity;
    }

    node->reporting_source_nodes[node->reporting_source_count++] = source_node;
    return 1;
}

void ast_clear_reporting_source_nodes(ASTNode *node) {
    if (!node) return;
    if (node->reporting_source_nodes) free(node->reporting_source_nodes);
    node->reporting_source_nodes = 0;
    node->reporting_source_count = 0;
    node->reporting_source_capacity = 0;
    node->emit_primary_reporting_anchor = 0;
}

void ast_copy_source_anchor(ASTNode *node, ASTNode *source_node, ASTSourceProvenance provenance) {
    if (!node || !source_node) return;

    node->file_name = source_node->file_name;
    node->token = source_node->token;
    node->line = source_node->line;
    node->column = source_node->column;
    node->token_start = source_node->token_start;
    node->token_end = source_node->token_end;
    node->source_start = source_node->source_start;
    node->source_end = source_node->source_end;

    if (source_node->source_node) ast_set_primary_source_node(node, source_node->source_node, provenance);
    else ast_set_primary_source_node(node, 0, AST_SOURCE_NONE);

    ast_copy_reporting_anchors(node, source_node);
    rxcp_contract_copy_anchor(node, source_node);
}

/* Token Factory */
Token *token_f(Context *context, int type) {
    Token *token = malloc(sizeof(Token));
    token->token_type = type;

    /* Link it up */
    if (context->token_tail) {
        token->token_next = 0;
        token->token_prev = context->token_tail;
        context->token_tail->token_next = token;
        context->token_tail = token;
    } else {
        context->token_head = token;
        context->token_tail = token;
        token->token_next = 0;
        token->token_prev = 0;
    }
    token->token_number = ++(context->token_counter);
    token->token_subtype = 0; /* TODO */

    if (token->token_type == TK_EOL) {
        /* EOL Special processing to get line / column number right */
        token->length = context->cursor - context->top;
        token->line = context->line - 1;
        token->column = context->top - context->prev_linestart + 1;
    }
    else {
        token->length = context->cursor - context->top;
        token->line = context->line;
        token->column = context->top - context->linestart + 1;
    }
    if (token->column < 0) token->column = 0;
    token->token_string = context->top;
    context->top = context->cursor;

    return token;
}

/* Split a token - returns the first token (token->token_next) points to the next twin; */
/* the first token has len characters, the second twin as the remaining characters.       */
/* The caller can then change the tokens' types as needed.                              */
Token *tok_splt(Context *context, Token *token, int len) {
    int n;
    Token *t;

    /* Copy token to make twin */
    Token *twin = malloc(sizeof(Token));
    memcpy(twin, token, sizeof(Token));

    /* Fix up linked list - the twin comes before token */
    twin->token_next = token;
    token->token_prev = twin;
    if (twin->token_prev) twin->token_prev->token_next = twin;
    else context->token_head = twin;

    /* Fix up token numbers */
    n = twin->token_number;
    t = twin->token_next;
    while (t) {
        t->token_number = ++n;
        t = t->token_next;
    }
    context->token_counter = n;

    /* Fix up token lengths / pos / string */
    twin->length = len;
    token->length -= len;
    token->column += len;
    token->token_string += len;

    return twin;
}

/* Remove the last (tail) token */
void token_r(Context *context) {
    Token *tail = context->token_tail;
    Token *new_tail;

    /* Unlink the tail token */
    if (tail) {
        new_tail = tail->token_prev;
        if (new_tail) {
            new_tail->token_next = 0;
            context->token_tail = new_tail;
        } else {
            context->token_head = 0;
            context->token_tail = 0;
        }
        free(tail);
        context->token_counter--;
    }
}

void prnt_tok(Token *token) {
/*
    printf("%d.%d %s \"%.*s\"",token->line+1,token->column+1,
           token_type_name(token->token_type),token->length,token->token_string);
*/
/*    printf("(%d \"", token->token_type); */
    printf("(");
    prt_unex(stdout, token->token_string, (int) token->length);
    printf(") ");
}

void free_tok(Context *context) {
    Token *t = context->token_head;
    Token *n;
    while (t) {
        n = t->token_next;
        free(t);
        t = n;
    }
    context->token_head = 0;
    context->token_tail = 0;
    context->token_counter = 0;
}

/* ASTNode Factory - With node type*/
ASTNode *ast_ft(Context* context, NodeType type) {
    ASTNode *node = malloc(sizeof(ASTNode));
    if (!node) RX_PANIC_OOM("malloc compiler AST node", sizeof(ASTNode), 0);
    node->context = context;
    node->file_name = context->file_name;
    node->parent = 0;
    node->child = 0;
    node->sibling = 0;
    node->association = 0;
    node->semantic_context = 0;
    node->token = 0;
    node->symbolNode = 0;
    node->scope = 0;
    node->output = 0;
    node->cleanup = 0;
    node->loopstartchecks = 0;
    node->loopinc = 0;
    node->loopendchecks = 0;
    node->branch_cleanup = 0;
    node->is_duplicate_warning = 0;
    node->node_type = type;
    node->value_type = TP_UNKNOWN;
    node->value_dims = 0;
    node->value_dim_base = 0;
    node->value_dim_elements = 0;
    node->value_class = 0;
    node->value_reference_type = TP_UNKNOWN;
    node->value_reference_dims = 0;
    node->value_reference_dim_base = 0;
    node->value_reference_dim_elements = 0;
    node->value_reference_class = 0;
    node->target_type = TP_UNKNOWN;
    node->target_dims = 0;
    node->target_dim_base = 0;
    node->target_dim_elements = 0;
    node->target_class = 0;
    node->target_reference_type = TP_UNKNOWN;
    node->target_reference_dims = 0;
    node->target_reference_dim_base = 0;
    node->target_reference_dim_elements = 0;
    node->target_reference_class = 0;
    node->node_string = "";
    node->node_string_length = 0;
    node->free_node_string = 0;
    node->diagnostic = 0;
    node->int_value = 0;
    node->bool_value = 0;
    node->float_value = 0;
    node->decimal_value = 0; /* Decimal value as a string - malloced */
    node->exit_obj_reg = -1;
    node->register_num = -1;
    node->register_type = 'r';
    node->additional_registers = -1;
    node->num_additional_registers = 0;
    node->deferred_register_mark = 0;
    node->is_ref_arg = 0;
    node->is_const_arg = 0;
    node->is_opt_arg = 0;
    node->is_varg = 0;
    node->is_compiler_added = 0;
    node->from_inline_literal = 0;
    node->is_levelc_external_call = 0;
    node->is_select_dispatch = 0;
    node->dispatch_kind = DISPATCH_NONE;
    node->is_implicit_main = 0;
    node->is_interface_default_method = 0;
    node->is_task_callable = 0;
    node->is_initializer = 0;
    node->is_equivalence_operator = 0;
    node->is_internal_diagnostic = 0;
    node->is_source_diagnostic_recorded = 0;
    node->mark_internal_diagnostics = 0;
    node->force_local_scope = 0;
    node->inherit_parent_scope = 0;
    node->inherit_parent_reg_scope = 0;
    node->suppress_shadow_warnings = 0;
    node->suppress_symbol_metadata = 0;
    node->skip_exit_dispatch = 0;
    node->emit_primary_reporting_anchor = 0;
    node->is_inline_pruned = 0;
    node->inline_receiver_effect_known = 0;
    node->inline_receiver_attribute_write = 0;
    node->flow_skip_arg_copy = 0;
    node->flow_skip_assignment_store = 0;
    node->flow_substitute_symbol = 0;
    node->free_list = context->free_list;
    node->source_node = 0;
    node->source_provenance = AST_SOURCE_NONE;
    node->is_metadata_declaration = 0;
    node->reporting_source_nodes = 0;
    node->reporting_source_count = 0;
    node->reporting_source_capacity = 0;
    if (node->free_list) node->node_number = node->free_list->node_number + 1;
    else node->node_number = 1;
    context->free_list = node;

    /*  Note that ordinal is only set before optimisation - new nodes have value -1 */
    node->high_ordinal = -1;
    node->low_ordinal = -1;

    /* These values are normally set by the set_source_location walker
     *  However nodes (e.g. unspecified optional arguments) can be added after
     *  the walker has been run - so we have added logic to add_ast() and add_sbtr()
     *  to set these in this situation
     * */
    node->token_start = 0;
    node->token_end = 0;
    node->source_start = 0;
    node->source_end = 0;
    node->line = -1;
    node->column = -1;
    return node;
}

/* ASTNode Factory */
ASTNode *ast_f(Context* context, NodeType type, Token *token) {
    ASTNode *node = ast_ft(context, type);
    node->token = token;
    if (token) {
        if (type == INTEGER && token->length > 2 &&
            token->token_string[0] == '0' &&
            (token->token_string[1] == 'x' || token->token_string[1] == 'X')) {
            char *end = 0;
            unsigned long long value = strtoull(token->token_string + 2, &end, 16);
            char buffer[64];
            (void)end;
            snprintf(buffer, sizeof(buffer), "%llu", value);
            node->node_string = malloc(strlen(buffer) + 1);
            strcpy(node->node_string, buffer);
            node->node_string_length = strlen(buffer);
            node->free_node_string = 1;
            node->int_value = (rxinteger)value;
        } else {
            node->node_string = token->token_string;
            node->node_string_length = token->length;
        }
    } else {
        node->node_string = "";
        node->node_string_length = 0;
    }
    return node;
}

/* Factory to create a duplicated AST node into a new context
 * - context is the target context
 * - node is the node to be duplicated
 *
 * A number of aspects are NOT copied
 * - Symbols
 * - Scope
 * - Associated Nodes
 * - Tree position (child, sibling, parent)
 * - Emitter output fragments
 * - Ordinals
 */
ASTNode *ast_dup(Context* new_context, ASTNode *node) {
    ASTNode *new_node = ast_ft(new_context, node->node_type);

    /* Context and Node Number already set by ast_ft */
    new_node->value_type = node->value_type;
    new_node->value_dims = node->value_dims;
    if (node->value_dim_base) {
        new_node->value_dim_base = malloc(sizeof(int) * node->value_dims);
        memcpy(new_node->value_dim_base, node->value_dim_base, sizeof(int) * node->value_dims);
    }
    if (node->value_dim_elements) {
        new_node->value_dim_elements = malloc(sizeof(int) * node->value_dims);
        memcpy(new_node->value_dim_elements, node->value_dim_elements, sizeof(int) * node->value_dims);
    }
    if (node->value_class) {
        new_node->value_class = malloc(strlen(node->value_class) + 1);
        strcpy(new_node->value_class, node->value_class);
    }
    ast_copy_value_reference_type_from_value(new_node, node);

    new_node->target_type = node->target_type;
    new_node->target_dims = node->target_dims;
    if (node->target_dim_base) {
        new_node->target_dim_base = malloc(sizeof(int) * node->target_dims);
        memcpy(new_node->target_dim_base, node->target_dim_base, sizeof(int) * node->target_dims);
    }
    if (node->target_dim_elements) {
        new_node->target_dim_elements = malloc(sizeof(int) * node->target_dims);
        memcpy(new_node->target_dim_elements, node->target_dim_elements, sizeof(int) * node->target_dims);
    }
    if (node->target_class) {
        new_node->target_class = malloc(strlen(node->target_class) + 1);
        strcpy(new_node->target_class, node->target_class);
    }
    ast_copy_target_reference_type_from_target(new_node, node);

    new_node->register_num = node->register_num;
    new_node->register_type = node->register_type;
    new_node->additional_registers = node->additional_registers;
    new_node->num_additional_registers = node->num_additional_registers;

    new_node->is_ref_arg = node->is_ref_arg;
    new_node->is_opt_arg = node->is_opt_arg;
    new_node->is_const_arg = node->is_const_arg;
    new_node->is_varg = node->is_varg;
    new_node->is_compiler_added = node->is_compiler_added;
    new_node->from_inline_literal = node->from_inline_literal;
    new_node->is_levelc_external_call = node->is_levelc_external_call;
    new_node->is_select_dispatch = node->is_select_dispatch;
    new_node->dispatch_kind = node->dispatch_kind;
    new_node->is_implicit_main = node->is_implicit_main;
    new_node->is_interface_default_method = node->is_interface_default_method;
    new_node->is_task_callable = node->is_task_callable;
    new_node->is_initializer = node->is_initializer;
    new_node->is_equivalence_operator = node->is_equivalence_operator;
    new_node->is_internal_diagnostic = node->is_internal_diagnostic;
    new_node->mark_internal_diagnostics = node->mark_internal_diagnostics;
    new_node->force_local_scope = node->force_local_scope;
    new_node->inherit_parent_scope = node->inherit_parent_scope;
    new_node->inherit_parent_reg_scope = node->inherit_parent_reg_scope;
    new_node->suppress_shadow_warnings = node->suppress_shadow_warnings;
    new_node->suppress_symbol_metadata = node->suppress_symbol_metadata;
    new_node->skip_exit_dispatch = node->skip_exit_dispatch;
    new_node->is_inline_pruned = node->is_inline_pruned;
    new_node->inline_receiver_effect_known = node->inline_receiver_effect_known;
    new_node->inline_receiver_attribute_write = node->inline_receiver_attribute_write;
    new_node->flow_skip_arg_copy = 0;
    new_node->flow_skip_assignment_store = 0;
    new_node->flow_substitute_symbol = 0;
    new_node->source_node = node->source_node;
    new_node->source_provenance = node->source_provenance;
    new_node->is_metadata_declaration = node->is_metadata_declaration;
    ast_copy_reporting_anchors(new_node, node);

    new_node->token = node->token;
    new_node->diagnostic = rxcp_diag_clone(node->diagnostic);
    if (node->free_node_string) {
        new_node->node_string = malloc(node->node_string_length + 1);
        memcpy(new_node->node_string, node->node_string, node->node_string_length);
        new_node->node_string[node->node_string_length] = 0;
        new_node->node_string_length = node->node_string_length;
        new_node->free_node_string = 1;
    }
    else {
        new_node->node_string = node->node_string;
        new_node->node_string_length = node->node_string_length;
        new_node->free_node_string = 0;
    }

    new_node->int_value = node->int_value;
    new_node->bool_value = node->bool_value;
    new_node->float_value = node->float_value;
    if (node->decimal_value) {
        new_node->decimal_value = malloc(strlen(node->decimal_value) + 1);
        strcpy(new_node->decimal_value, node->decimal_value);
    }

    new_node->token_start = node->token_start;
    new_node->token_end = node->token_end;
    new_node->source_start = node->source_start;
    new_node->source_end = node->source_end;
    new_node->line = node->line;
    new_node->column = node->column;
    new_node->file_name = node->file_name;
    if (node->semantic_context) {
        new_node->semantic_context = ast_dup_subtree(new_context, node->semantic_context);
    }

    rxcp_contract_copy_anchor(new_node, node);

    return new_node;
}

ASTNode *ast_make_semantic_context(Context *context,
                                   ASTSemanticContextKind kind,
                                   ASTNode *source_node,
                                   const char *label) {
    ASTNode *semantic_context;

    semantic_context = ast_ft(context, AST_SEMANTIC_CONTEXT);
    semantic_context->int_value = (rxinteger)kind;
    if (label) ast_sstr(semantic_context, strdup(label), strlen(label));
    if (source_node) ast_copy_source_anchor(semantic_context, source_node, AST_SOURCE_EXACT);
    return semantic_context;
}

void ast_attach_semantic_context(ASTNode *node, ASTNode *semantic_context) {
    if (!node) return;
    node->semantic_context = semantic_context;
}

ASTSemanticContextKind ast_semantic_context_kind(ASTNode *node) {
    if (!node || !node->semantic_context ||
        node->semantic_context->node_type != AST_SEMANTIC_CONTEXT) {
        return AST_SEMANTIC_CONTEXT_NONE;
    }
    return (ASTSemanticContextKind)node->semantic_context->int_value;
}

void ast_mark_compiler_generated_block(ASTNode *node) {
    if (!node) return;
    node->is_compiler_added = 1;
    node->force_local_scope = 1;
    node->inherit_parent_reg_scope = 1;
    node->suppress_shadow_warnings = 1;
    node->skip_exit_dispatch = 1;
    if (node->source_node) node->source_provenance = AST_SOURCE_SYNTHETIC;
}

/* Structure for add_dast() walker handler context */
struct add_dast_context {
    ASTNode *source;
    ASTNode *dest;
    ASTNode *insert_point;
};

walker_result add_dast_walker_handler1(walker_direction direction,
                                        ASTNode* node, void *payload) {
    ASTNode* new_node;
    struct add_dast_context *context = (struct add_dast_context *)payload;
    char *fqname;
    Symbol *new_symbol;
    Symbol *symbol;

    if (direction == in) {
        /* Top Down */
        new_node = ast_dup(context->dest->context, node);
        if (node == context->source) {
            /* Top node */
            add_ast(context->dest, new_node);
            context->insert_point = new_node;
        }
        else {
            add_ast(context->insert_point, new_node);
            context->insert_point = new_node;
        }

        /* Duplicate Scope */
        if (node->scope) {
            fqname = scp_frnm(node->scope);
            new_symbol = sym_rfqn(context->dest, fqname);
            if (new_symbol) {
                if (!new_symbol->defines_scope) {
                    fprintf(stderr, "INTERNAL ERROR: Duplicating AST - Found Symbol is a not a Scope\n");
                    exit(100);
                }
                new_node->scope = new_symbol->defines_scope;
            }
            else {
                /* Need to make a new symbol */
                /* Class named factory/match labels contain a literal dot.
                 * Recreate their symbol in the already-copied class scope;
                 * sym_afqn would invent a namespace inside §factory/§match,
                 * corrupting the default factory's scope on later attachment. */
                if ((node->node_type == FACTORY || node->node_type == MATCH) &&
                    node->scope->type == SCOPE_PROCEDURE &&
                    new_node->parent->scope &&
                    new_node->parent->scope->type == SCOPE_CLASS) {
                    new_symbol = sym_fn(new_node->parent->scope,
                                         node->scope->name, strlen(node->scope->name));
                } else {
                    new_symbol = sym_afqn(context->dest, fqname);
                }
                new_node->scope = scp_f(new_node->context, new_node->parent->scope, new_node, new_symbol, node->scope->type);
                if (node->scope->type == SCOPE_NAMESPACE) {
                    new_symbol->symbol_type = NAMESPACE_SYMBOL;
                    new_symbol->status = SYM_STATUS_LOCAL_DEF;
                }
                else if (node->scope->type == SCOPE_CLASS) {
                    new_symbol->symbol_type = CLASS_SYMBOL;
                    new_symbol->status = SYM_STATUS_LOCAL_DEF;
                }
                else {
                    new_symbol->symbol_type = FUNCTION_SYMBOL;
                    new_symbol->status = SYM_STATUS_LOCAL_DEF;
                }
                new_symbol->defines_scope = new_node->scope;
                //new_symbol->scope->defining_node
            }
            free(fqname);
        }

        /* Duplicate Linked Symbol */
        if (node->symbolNode) {
            symbol = node->symbolNode->symbol;
            fqname = sym_frnm(symbol);

            new_symbol = sym_rfqn(context->dest, fqname);
            if (!new_symbol) {
                new_symbol = sym_afqn(context->dest, fqname);
            }
            if (new_symbol) {
                new_symbol->symbol_type = symbol->symbol_type;
                new_symbol->status = symbol->status;
                new_symbol->type = symbol->type;
                new_symbol->exposed = symbol->exposed;
                new_symbol->fixed_args = symbol->fixed_args;
                new_symbol->has_vargs = symbol->has_vargs;
                new_symbol->is_arg = symbol->is_arg;
                new_symbol->is_ref_arg = symbol->is_ref_arg;
                new_symbol->is_const_arg = symbol->is_const_arg;
                new_symbol->is_opt_arg = symbol->is_opt_arg;
                new_symbol->has_reference_target = symbol->has_reference_target;
                new_symbol->inline_borrowed_receiver = symbol->inline_borrowed_receiver;
                new_symbol->inline_owned_formal = symbol->inline_owned_formal;

                sym_adnd(new_symbol, new_node, node->symbolNode->readUsage, node->symbolNode->writeUsage);
            } else {
                fprintf(stderr, "INTERNAL ERROR: Duplicating AST - Could not find or create symbol %s\n", fqname);
                /* We can't really recover easily here without leaving the AST in a broken state, but let's at least not crash */
            }
            free(fqname);
        }
    }
    else {
        /* Bottom Up */
        context->insert_point = context->insert_point->parent;
    }

    return result_normal;
}

/* Add a duplicate of the tree headed by the source node as a child to dest
 * This handles the nodes, scopes and symbols, and associated nodes
 * Note that symbols and associated nodes out of the scope of the original child tree are removed */
/* TODO Associated nodes */
ASTNode *add_dast(ASTNode *dest, ASTNode *source) {
    struct add_dast_context context;
    ASTNode *node;

    context.dest = dest;
    context.source = source;

    ast_wlkr(source, add_dast_walker_handler1, &context);

    /* Return the added child (the last sibling) */
    node = context.dest->child;
    if (node) {
        while (node->sibling) node = node->sibling;
    }
    return node;
}

static int ast_is_valid_utf8_string_literal(const unsigned char *bytes, size_t length) {
#ifndef NUTF8
    size_t chars;

    return utf8nvalid_count(bytes, length, &chars) == 0;
#else
    (void)bytes;
    (void)length;
    return 1;
#endif
}

static char *ast_escape_bytes_for_rxas(const unsigned char *bytes,
                                       size_t byte_length,
                                       size_t *processed_length) {
    char *processed_string;
    char *buffer;
    char *escaped_char;
    size_t i;

    *processed_length = 0;
    processed_string = malloc(byte_length * 4);
    buffer = processed_string;

    for (i = 0; i < byte_length; i++) {
        escaped_char = escape_character(bytes[i]);
        while (*escaped_char) {
            (*processed_length)++;
            *(buffer++) = *(escaped_char++);
        }
    }

    return processed_string;
}

static char *ast_binary_literal_from_bytes(const unsigned char *bytes,
                                           size_t byte_length,
                                           size_t *processed_length) {
    static const char hex[] = "0123456789abcdef";
    char *processed_string;
    size_t i;

    *processed_length = 2 + (byte_length * 2);
    processed_string = malloc(*processed_length + 1);
    processed_string[0] = '0';
    processed_string[1] = 'x';
    for (i = 0; i < byte_length; i++) {
        processed_string[2 + (i * 2)] = hex[(bytes[i] >> 4) & 0x0f];
        processed_string[3 + (i * 2)] = hex[bytes[i] & 0x0f];
    }
    processed_string[*processed_length] = 0;
    return processed_string;
}

static char ast_string_token_suffix(Token *token) {
    unsigned char separator;
    char last;

    if (!token || !token->token_string || token->length < 2) return 'n';
    separator = (unsigned char) token->token_string[0];
    last = token->token_string[token->length - 1];
    if ((unsigned char) last == separator) return 'n';
    if (last == 'x' || last == 'X') return 'x';
    return 'b';
}

static size_t ast_string_token_body_length(Token *token) {
    char suffix;

    if (!token || token->length < 2) return 0;
    suffix = ast_string_token_suffix(token);
    if (suffix == 'n') return (size_t) token->length - 2;
    if (token->length < 3) return 0;
    return (size_t) token->length - 3;
}

static size_t ast_string_token_escaped_body_length(Token *token, unsigned char target_separator) {
    unsigned char source_separator;
    char *raw;
    size_t raw_length;
    size_t i;
    size_t length;

    if (!token || !token->token_string) return 0;
    source_separator = (unsigned char) token->token_string[0];
    raw = token->token_string + 1;
    raw_length = ast_string_token_body_length(token);
    length = 0;

    for (i = 0; i < raw_length; i++) {
        unsigned char ch;

        ch = (unsigned char) raw[i];
        if (ch == source_separator && i + 1 < raw_length &&
            (unsigned char) raw[i + 1] == source_separator) {
            i++;
        }
        length += (ch == target_separator) ? 2 : 1;
    }

    return length;
}

static void ast_string_token_copy_escaped_body(Token *token, unsigned char target_separator, char **target) {
    unsigned char source_separator;
    char *raw;
    size_t raw_length;
    size_t i;

    if (!token || !token->token_string || !target || !*target) return;
    source_separator = (unsigned char) token->token_string[0];
    raw = token->token_string + 1;
    raw_length = ast_string_token_body_length(token);

    for (i = 0; i < raw_length; i++) {
        unsigned char ch;

        ch = (unsigned char) raw[i];
        if (ch == source_separator && i + 1 < raw_length &&
            (unsigned char) raw[i + 1] == source_separator) {
            i++;
        }
        *(*target)++ = (char) ch;
        if (ch == target_separator) *(*target)++ = (char) ch;
    }
}

ASTNode *ast_fstr_chain(Context* context, Token *first_token) {
    ASTNode *node;
    Token *token;
    Token *last_token;
    Token synthetic;
    char suffix;
    unsigned char separator;
    char *combined;
    char *target;
    size_t combined_body_length;
    size_t combined_length;
    int last_token_number;

    if (!first_token) return ast_ft(context, STRING);
    if (!first_token->token_subtype) return ast_fstr(context, first_token);

    last_token_number = first_token->token_subtype;
    last_token = first_token;
    for (token = first_token; token && token->token_number <= last_token_number; token = token->token_next) {
        if (token->token_type != TK_STRING && token->token_type != TK_STRING_CONTINUATION) continue;
        if (token->token_number < last_token_number && ast_string_token_suffix(token) != 'n') {
            return mknd_err(ast_f(context, STRING, token), "LITERAL_CONTINUATION_SUFFIX");
        }
        last_token = token;
    }

    suffix = ast_string_token_suffix(last_token);
    separator = first_token && first_token->token_string ? (unsigned char) first_token->token_string[0] : '"';
    combined_body_length = 0;
    for (token = first_token; token && token->token_number <= last_token_number; token = token->token_next) {
        if (token->token_type != TK_STRING && token->token_type != TK_STRING_CONTINUATION) continue;
        combined_body_length += ast_string_token_escaped_body_length(token, separator);
    }

    combined_length = 2 + combined_body_length + (suffix == 'n' ? 0 : 1);
    combined = malloc(combined_length + 1);
    if (!combined) return mknd_err(ast_f(context, STRING, first_token), "OUT_OF_MEMORY");

    target = combined;
    *target++ = (char) separator;
    for (token = first_token; token && token->token_number <= last_token_number; token = token->token_next) {
        if (token->token_type != TK_STRING && token->token_type != TK_STRING_CONTINUATION) continue;
        ast_string_token_copy_escaped_body(token, separator, &target);
    }
    *target++ = (char) separator;
    if (suffix != 'n') *target++ = suffix;
    *target = 0;

    synthetic = *first_token;
    synthetic.token_string = combined;
    synthetic.length = (int) combined_length;
    synthetic.token_type = TK_STRING;

    node = ast_fstr(context, &synthetic);
    node->token = first_token;
    node->token_start = first_token;
    node->token_end = last_token;
    node->line = first_token ? first_token->line : -1;
    node->column = first_token ? first_token->column : -1;
    if (first_token) node->source_start = first_token->token_string;
    if (last_token) node->source_end = last_token->token_string + last_token->length;

    free(combined);
    return node;
}

/* ASTNode Factory - adds a STRING token removing the leading & trailing speech marks
 * and decoding / encoding the string nicely - or converting to an error string */
#define ADD_CHAR_TO_BUFFER(ch) { processed_length++; *(buffer++) = (ch); }
ASTNode *ast_fstr(Context* context, Token *token) {
    unsigned char separator;
    char* raw_string;
    size_t raw_length;
    size_t hex_bin_length;
    size_t decoded_length;
    size_t decoded_index;
    unsigned char *decoded_string;
    char *processed_string;
    char *buffer;
    char c;
    size_t i;
    size_t processed_length;
    char hex_bin_buffer[9];
    size_t hex_buffer_len;
    char string_type;
    char *escaped_char;

    /* Make the token */
    ASTNode *node = ast_ft(context, STRING);
    node->token = token;

    /* Prepare for processing string */
    separator = token->token_string[0];
    raw_string = token->token_string + 1;
    if (token->token_string[token->length - 1] != separator) {
        if ( token->token_string[token->length - 1] == 'x' ||
             token->token_string[token->length - 1] == 'X') string_type = 'x'; /* Hex */
        else string_type = 'b'; /* Binary */
        raw_length = token->length - 3; /* I.e. There "must" be an X or B suffix */
    }
    else {
        string_type = 'n'; /* Normal */
        raw_length = token->length - 2;
    }

    if (!raw_length) {
        /* Zero Length String */
        node->node_string = 0;
        node->node_string_length = 0;
        node->free_node_string = 0;
        return node;
    }

    /* Code String - basically RexxAssembler uses C type escapes */
    if (string_type == 'n') { /* Normal String */
        processed_length = 0;
        processed_string = malloc(raw_length * 4); /* Worse case */
        buffer = processed_string;

        while (raw_length) {
            /* Decode REXX style */
            if (*raw_string == separator) {
                /* Just skip to the repeated speech mark */
                raw_string++;
                raw_length--;
            }

            /* Encode C style */
            escaped_char = escape_character(*raw_string);
            while (*escaped_char) ADD_CHAR_TO_BUFFER(*(escaped_char++));
            raw_string++;
            raw_length--;
        }
    }

    else if (string_type == 'x') { /* Hex String */
        /* Validate hex string and work out length */
        for (hex_bin_length = 0, i = 0; i < raw_length; i++) {
            c = raw_string[i];
            if (isspace((unsigned char)c)) continue;
            if ( !( (c >= '0' && c <= '9') ||
                    (c >= 'a' && c <= 'f') ||
                    (c >= 'A' && c <= 'F') ) ) {
                mknd_err(node, "INVALID_HEX");
                return node;
            }
            hex_bin_length++;
        }

        decoded_length = (hex_bin_length + 1) / 2;
        decoded_string = malloc(decoded_length);
        decoded_index = 0;

        /* Output the hex string */
        if (hex_bin_length % 2) { /* Odd number of digits - add a leading zero */
            hex_buffer_len = 1;
            hex_bin_buffer[0] = '0';
        }
        else hex_buffer_len = 0;

        for (i = 0; i < raw_length; i++) {
            if (!isspace((unsigned char)raw_string[i])) {
                hex_bin_buffer[hex_buffer_len] = (char)tolower(raw_string[i]);
                hex_buffer_len++;
                if (hex_buffer_len == 2) {
                    decoded_string[decoded_index++] = (unsigned char)(
                            (hexchar2int(hex_bin_buffer[0]) * 16) +
                            hexchar2int(hex_bin_buffer[1]));
                    hex_buffer_len = 0;
                }
            }
        }

        if (!ast_is_valid_utf8_string_literal(decoded_string, decoded_index)) {
            node->node_type = BINARY;
            processed_string = ast_binary_literal_from_bytes(decoded_string, decoded_index, &processed_length);
            free(decoded_string);
            node->node_string = processed_string;
            node->node_string_length = processed_length;
            node->free_node_string = 1;
            return node;
        }

        processed_string = ast_escape_bytes_for_rxas(decoded_string, decoded_index, &processed_length);
        free(decoded_string);
    }

    else  { /* Binary String */
        /* Validate binary string and work out length */
        for (hex_bin_length = 0, i = 0; i < raw_length; i++) {
            c = raw_string[i];
            if (isspace((unsigned char)c)) continue;
            if (c != '0' && c != '1') {
                mknd_err(node, "INVALID_BIN");
                return node;
            }
            hex_bin_length++;
        }

        decoded_length = (hex_bin_length + 7) / 8;
        decoded_string = malloc(decoded_length);
        decoded_index = 0;

        /* Output the bin string */
        /* Add leaving '0's */
        hex_buffer_len = (hex_bin_length % 8) ? 8 - (int)(hex_bin_length % 8) : 0;
        for (i=0;i<hex_buffer_len;i++) hex_bin_buffer[i]='0';

        for (i = 0; i < raw_length; i++) {
            if (!isspace((unsigned char)raw_string[i])) {
                hex_bin_buffer[hex_buffer_len] = (char)tolower(raw_string[i]);
                hex_buffer_len++;
                if (hex_buffer_len == 8) {
                    decoded_string[decoded_index++] = (unsigned char)(
                            (binchar2int(hex_bin_buffer) * 16) +
                            binchar2int(hex_bin_buffer + 4));
                    hex_buffer_len = 0;
                }
            }
        }

        if (!ast_is_valid_utf8_string_literal(decoded_string, decoded_index)) {
            node->node_type = BINARY;
            processed_string = ast_binary_literal_from_bytes(decoded_string, decoded_index, &processed_length);
            free(decoded_string);
            node->node_string = processed_string;
            node->node_string_length = processed_length;
            node->free_node_string = 1;
            return node;
        }

        processed_string = ast_escape_bytes_for_rxas(decoded_string, decoded_index, &processed_length);
        free(decoded_string);
    }

    /* Get rid of excess memory */
    processed_string = realloc(processed_string, processed_length);

    /* Fix up token */
    node->node_string = processed_string;
    node->node_string_length = processed_length;
    node->free_node_string = 1; /* So the malloced buffer is freed */
    return node;
}
#undef ADD_CHAR_TO_BUFFER

/* ASTNode Factory - adds a DECIMAL token removing the trailing d if it exists */
ASTNode *ast_fdec(Context* context, Token *token) {
    /* Make the token */
    ASTNode *node = ast_f(context, DECIMAL, token);

    /* If the last character is a 'd' then remove it */
    if (node->node_string[node->node_string_length - 1] == 'd' ||
        node->node_string[node->node_string_length - 1] == 'D') {
        node->node_string_length--;
    }
    return node;
}

/* ASTNode Factory - With node type and string value */
ASTNode * ast_ftt(Context* context, NodeType type, char *string) {
    ASTNode *node = ast_ft(context, type);
    node->node_string = string;
    node->node_string_length = strlen(string);
    return node;
}

/* ASTNode Factory - With node type and string value copied from another node */
ASTNode *ast_fstk(Context* context, ASTNode *source_node) {
    ASTNode *node = ast_ft(context, source_node->node_type);
    node->node_string = source_node->node_string;
    node->node_string_length = source_node->node_string_length;
    ast_copy_source_anchor(node, source_node, AST_SOURCE_EXACT);
    return node;
}

static ASTNode *ast_make_diagnostic_node(ASTNode *node, NodeType type, RxcpDiagnostic *diagnostic) {
    ASTNode *diag_node;

    if (!node || !diagnostic) {
        rxcp_diag_free(diagnostic);
        return node;
    }

    diag_node = ast_ft(node->context, type);
    ast_set_diagnostic(diag_node, diagnostic);

    diag_node->line = node->line;
    diag_node->column = node->column;
    diag_node->file_name = node->file_name;
    diag_node->source_start = node->source_start;
    diag_node->source_end = node->source_end;
    diag_node->is_internal_diagnostic = ast_origin_is_internal_diagnostic(node);
    if (node->source_node) ast_set_primary_source_node(diag_node, node->source_node, AST_SOURCE_INHERITED);

    add_ast(node, diag_node);
    if (node->context && node->context->source_tree) source_tree_record_diagnostic(node->context, diag_node);

    return node;
}

static RxcpDiagnostic *rxcp_diag_from_params(const char *code,
                                             const char *name1, const char *value1,
                                             const char *name2, const char *value2,
                                             const char *name3, const char *value3,
                                             const char *name4, const char *value4,
                                             const char *name5, const char *value5) {
    RxcpDiagnostic *diag;

    diag = rxcp_diag_create(code);
    if (!diag) return 0;
    if (name1 && name1[0]) rxcp_diag_add_param(diag, name1, value1);
    if (name2 && name2[0]) rxcp_diag_add_param(diag, name2, value2);
    if (name3 && name3[0]) rxcp_diag_add_param(diag, name3, value3);
    if (name4 && name4[0]) rxcp_diag_add_param(diag, name4, value4);
    if (name5 && name5[0]) rxcp_diag_add_param(diag, name5, value5);
    return diag;
}

static int ast_has_diagnostic_child(ASTNode *node, RxcpDiagnostic *diagnostic) {
    ASTNode *child;

    if (!node || !diagnostic) return 0;
    child = node->child;
    while (child) {
        if (child->node_type == ERROR && rxcp_diag_equal(child->diagnostic, diagnostic)) return 1;
        child = child->sibling;
    }
    return 0;
}

/* Add error node to parent node */
ASTNode *ast_err(Context* context, const char *code, Token *token) {
    ASTNode *newNode = ast_f(context, TOKEN, token);
    mknd_err(newNode, code);
    return newNode;
}

/* Add warning node to parent node */
ASTNode *ast_war(Context* context, const char *code, Token *token) {
    ASTNode *newNode = ast_f(context, TOKEN, token);
    mknd_war(newNode, code);
    return newNode;
}

/* Add an ERROR node to a node - returns node for chaining */
ASTNode* mknd_err(ASTNode* node, const char *code) {
    return ast_make_diagnostic_node(node, ERROR, rxcp_diag_create(code));
}

ASTNode *mknd_err1(ASTNode* node, const char *code, const char *name1, const char *value1) {
    return ast_make_diagnostic_node(node, ERROR,
                                    rxcp_diag_from_params(code, name1, value1, 0, 0, 0, 0, 0, 0, 0, 0));
}

ASTNode *mknd_err2(ASTNode* node, const char *code, const char *name1, const char *value1,
                   const char *name2, const char *value2) {
    return ast_make_diagnostic_node(node, ERROR,
                                    rxcp_diag_from_params(code, name1, value1, name2, value2, 0, 0, 0, 0, 0, 0));
}

ASTNode *mknd_err3(ASTNode* node, const char *code, const char *name1, const char *value1,
                   const char *name2, const char *value2, const char *name3, const char *value3) {
    return ast_make_diagnostic_node(node, ERROR,
                                    rxcp_diag_from_params(code, name1, value1, name2, value2, name3, value3, 0, 0, 0, 0));
}

ASTNode *mknd_err5(ASTNode* node, const char *code, const char *name1, const char *value1,
                   const char *name2, const char *value2, const char *name3, const char *value3,
                   const char *name4, const char *value4, const char *name5, const char *value5) {
    return ast_make_diagnostic_node(node, ERROR,
                                    rxcp_diag_from_params(code, name1, value1, name2, value2, name3, value3,
                                                          name4, value4, name5, value5));
}

/* Add an ERROR node only if it doesn't already exist as a child with the same diagnostic */
ASTNode* mknd_err_unique(ASTNode* node, const char *code) {
    RxcpDiagnostic *diag;

    diag = rxcp_diag_create(code);
    if (ast_has_diagnostic_child(node, diag)) {
        rxcp_diag_free(diag);
        return node;
    }
    return ast_make_diagnostic_node(node, ERROR, diag);
}

ASTNode* mknd_err_unique1(ASTNode* node, const char *code, const char *name1, const char *value1) {
    RxcpDiagnostic *diag;

    diag = rxcp_diag_from_params(code, name1, value1, 0, 0, 0, 0, 0, 0, 0, 0);
    if (ast_has_diagnostic_child(node, diag)) {
        rxcp_diag_free(diag);
        return node;
    }
    return ast_make_diagnostic_node(node, ERROR, diag);
}

ASTNode* mknd_err_unique2(ASTNode* node, const char *code, const char *name1, const char *value1,
                          const char *name2, const char *value2) {
    RxcpDiagnostic *diag;

    diag = rxcp_diag_from_params(code, name1, value1, name2, value2, 0, 0, 0, 0, 0, 0);
    if (ast_has_diagnostic_child(node, diag)) {
        rxcp_diag_free(diag);
        return node;
    }
    return ast_make_diagnostic_node(node, ERROR, diag);
}

/* Add a WARNING node to a node - returns node for chaining */
ASTNode* mknd_war(ASTNode* node, const char *code) {
    return ast_make_diagnostic_node(node, WARNING, rxcp_diag_create(code));
}

ASTNode *mknd_war1(ASTNode* node, const char *code, const char *name1, const char *value1) {
    return ast_make_diagnostic_node(node, WARNING,
                                    rxcp_diag_from_params(code, name1, value1, 0, 0, 0, 0, 0, 0, 0, 0));
}

ASTNode *mknd_war2(ASTNode* node, const char *code, const char *name1, const char *value1,
                   const char *name2, const char *value2) {
    return ast_make_diagnostic_node(node, WARNING,
                                    rxcp_diag_from_params(code, name1, value1, name2, value2, 0, 0, 0, 0, 0, 0));
}

ASTNode *mknd_war3(ASTNode* node, const char *code, const char *name1, const char *value1,
                   const char *name2, const char *value2, const char *name3, const char *value3) {
    return ast_make_diagnostic_node(node, WARNING,
                                    rxcp_diag_from_params(code, name1, value1, name2, value2, name3, value3, 0, 0, 0, 0));
}

void ast_set_diagnostic(ASTNode *node, RxcpDiagnostic *diagnostic) {
    char *rendered;

    if (!node) {
        rxcp_diag_free(diagnostic);
        return;
    }

    if (node->diagnostic) rxcp_diag_free(node->diagnostic);
    node->diagnostic = diagnostic;

    if (node->free_node_string) free(node->node_string);

    if (!diagnostic) {
        node->node_string = "";
        node->node_string_length = 0;
        node->free_node_string = 0;
        return;
    }

    rendered = rxcp_diag_render(diagnostic, diagnostic->code);
    if (!rendered) rendered = strdup(diagnostic->code ? diagnostic->code : "UNKNOWN_DIAGNOSTIC");
    node->node_string = rendered;
    node->node_string_length = rendered ? strlen(rendered) : 0;
    node->free_node_string = 1;
}

void ast_str(ASTNode* node, char *string) {
    if (node->free_node_string) {
        free(node->node_string);
    }
    node->node_string = string;
    node->free_node_string = 0;
    node->node_string_length = strlen(string);
}

void ast_sstr(ASTNode *node, char* string, size_t length) {
    if (node->free_node_string) {
        free(node->node_string);
    }
    node->node_string = string;
    node->free_node_string = 1; /* So the malloced buffer is freed when cleaning up */
    node->node_string_length = length;
}

void ast_copy_str(ASTNode* node, char *string) {
    if (node->free_node_string) {
        free(node->node_string);
    }
    node->node_string = strdup(string);
    node->free_node_string = 1; /* So the malloced buffer is freed when cleaning up */
    node->node_string_length = strlen(string);
}

static int ast_is_significant_anchor_token(Token *token) {
    if (!token) return 0;

    return token->token_type != TK_EOC &&
           token->token_type != TK_EOS &&
           token->token_type != TK_BADCOMMENT &&
           token->token_type != TK_EOL;
}

static Token *ast_errh_anchor(Context *context) {
    Token *token;

    if (!context) return 0;

    token = context->syntax_error_clause_token;
    if (ast_is_significant_anchor_token(token)) return token;

    token = context->syntax_error_token;
    if (ast_is_significant_anchor_token(token)) return token;

    token = context->current_parser_token;
    if (ast_is_significant_anchor_token(token)) return token;

    token = context->next_parser_token;
    if (ast_is_significant_anchor_token(token)) return token;

    token = context->token_tail;
    while (token && !ast_is_significant_anchor_token(token)) {
        token = token->token_prev;
    }

    if (token) return token;
    return context->token_tail;
}

/* ASTNode Factory - Error at last Node */
ASTNode *ast_errh(Context* context, char *error_string) {
    Token *anchor;
    ASTNode *errorAST = ast_ft(context, ERROR);
    ast_set_diagnostic(errorAST, rxcp_diag_create(error_string));
    anchor = ast_errh_anchor(context);
    if (anchor) add_ast(errorAST, ast_f(context, TOKEN, anchor));

    if (context->debug_mode >= 2) print_error(errorAST, stdout, "DEBUG: Error in");
    return errorAST;
}

/* Returns the number of children of a node */
size_t ast_nchd(ASTNode* node) {
    size_t n = 0;
    ASTNode* c;

    if (!node) return 0;

    c = node->child;
    while (c) {
        if (c->node_type != ERROR && c->node_type != WARNING) n++;
        c = c->sibling;
    }

    return n;
}

/* Returns the nearest enclosing callable ASTNode of an AST node */
ASTNode* ast_proc(ASTNode *node) {
    /* Prefer Scope hierarchy if available and linked to a defining node */
    if (node && node->scope) {
        Scope *s = node->scope;
        while (s) {
            if (s->type == SCOPE_PROCEDURE) return s->defining_node;
            s = s->parent;
        }
    }
    /* Fallback to AST hierarchy */
    while (node) {
        if (node->node_type == PROCEDURE || node->node_type == METHOD || node->node_type == FACTORY || node->node_type == MATCH) return node;
        node = node->parent;
    }
    return 0;
}

/* Returns the nearest enclosing CLASS ASTNode */
ASTNode* ast_class(ASTNode *node) {
    if (node && node->scope) {
        Scope *s = node->scope;
        while (s) {
            if (s->type == SCOPE_CLASS) return s->defining_node;
            s = s->parent;
        }
    }
    while (node) {
        if (node->node_type == CLASS_DEF) return node;
        node = node->parent;
    }
    return 0;
}

/* Returns the nearest enclosing NAMESPACE ASTNode */
ASTNode* ast_ns(ASTNode *node) {
    if (node && node->scope) {
        Scope *s = node->scope;
        while (s) {
            if (s->type == SCOPE_NAMESPACE) return s->defining_node;
            s = s->parent;
        }
    }
    while (node) {
        if (node->node_type == NAMESPACE || node->node_type == PROGRAM_FILE) return node;
        node = node->parent;
    }
    return 0;
}

/* Returns the nearest enclosing DO ASTNode */
ASTNode* ast_do(ASTNode *node) {
    while (node) {
        if (node->node_type == DO) return node;
        node = node->parent;
    }
    return 0;
}

const char *ast_ndtp(NodeType type) {
    switch (type) {
        case ABS_POS:
            return "ABS_POS";
        case IMPLICIT_CMD:
            return "IMPLICIT_CMD";
        case ARG:
            return "ARG";
        case ARGS:
            return "ARGS";
        case ASSIGN:
            return "ASSIGN";
        case ARRAY_APPEND:
            return "ARRAY_APPEND";
        case ARRAY_CLEAR:
            return "ARRAY_CLEAR";
        case ARRAY_INSERT:
            return "ARRAY_INSERT";
        case ARRAY_REMOVE:
            return "ARRAY_REMOVE";
        case ARRAY_REMOVE_RANGE:
            return "ARRAY_REMOVE_RANGE";
        case ASSEMBLER:
            return "ASSEMBLER";
        case BY:
            return "BY";
        case CALL:
            return "CALL";
        case CLASS:
            return "CLASS";
        case CONST_SYMBOL:
            return "CONST_SYMBOL";
        case DEC_CASE:
            return "DEC_CASE";
        case DEC_DIGITS:
            return "DEC_DIGITS";
        case DEC_FUZZ:
            return "DEC_FUZZ";
        case DEC_FORM:
            return "DEC_FORM";
        case DEC_STANDARD:
            return "DEC_STANDARD";
        case DEFINE:
            return "DEFINE";
        case CONSTANT_DEF:
            return "CONSTANT_DEF";
        case DO:
            return "DO";
        case ENVIRONMENT:
            return "ENVIRONMENT";
        case ERROR:
            return "ERROR";
        case EXPOSED:
            return "EXPOSED";
        case FOR:
            return "FOR";
        case WARNING:
            return "WARNING";
        case WHILE:
            return "WHILE";
        case UNTIL:
            return "UNTIL";
        case FUNCTION:
            return "FUNCTION";
        case FUNC_SYMBOL:
            return "FUNC_SYMBOL";
        case IF:
            return "IF";
        case IMPORT:
            return "IMPORT";
        case IMPORTED_FILE:
            return "IMPORTED_FILE";
        case INSTRUCTIONS:
            return "INSTRUCTIONS";
        case ITERATE:
            return "ITERATE";
        case LABEL:
            return "LABEL";
        case FRAME_LABEL:
            return "FRAME_LABEL";
        case TRACE_CLAUSE:
            return "TRACE_CLAUSE";
        case FRAME_BRANCH:
            return "FRAME_BRANCH";
        case FRAME_HANDLER_ON:
            return "FRAME_HANDLER_ON";
        case FRAME_HANDLER_OFF:
            return "FRAME_HANDLER_OFF";
        case LEAVE:
            return "LEAVE";
        case LITERAL:
            return "LITERAL";
        case FLOAT:
            return "FLOAT";
        case DECIMAL:
            return "DECIMAL";
        case INTEGER:
            return "INTEGER";
        case OP_MAKE_ARRAY:
            return "OP_MAKE_ARRAY";
        case NAMESPACE:
            return "NAMESPACE";
        case NOP:
            return "NOP";
        case NOVAL:
            return "NOVAL";
        case OP_ADD:
            return "OP_ADD";
        case OP_MINUS:
            return "OP_MINUS";
        case OP_AND:
            return "OP_AND";
        case OP_ARGS:
            return "OP_ARGS";
        case OP_ARG_VALUE:
            return "OP_ARG_VALUE";
        case OP_ARG_EXISTS:
            return "OP_ARG_EXISTS";
        case OP_ARG_IX_EXISTS:
            return "OP_ARG_IX_EXISTS";
        case OP_CONCAT:
            return "OP_CONCAT";
        case OP_MULT:
            return "OP_MULT";
        case OP_DIV:
            return "OP_DIV";
        case OP_IDIV:
            return "OP_IDIV";
        case OP_MOD:
            return "OP_MOD";
        case OP_OR:
            return "OP_OR";
        case OP_XOR:
            return "OP_XOR";
        case OP_POWER:
            return "OP_POWER";
        case OP_NOT:
            return "OP_NOT";
        case OP_NEG:
            return "OP_NEG";
        case OP_PLUS:
            return "OP_PLUS";
        case OP_COMPARE_EQUAL:
            return "OP_COMPARE_EQUAL";
        case OP_COMPARE_NEQ:
            return "OP_COMPARE_NEQ";
        case OP_COMPARE_GT:
            return "OP_COMPARE_GT";
        case OP_COMPARE_LT:
            return "OP_COMPARE_LT";
        case OP_COMPARE_GTE:
            return "OP_COMPARE_GTE";
        case OP_COMPARE_LTE:
            return "OP_COMPARE_LTE";
        case OP_COMPARE_S_EQ:
            return "OP_COMPARE_S_EQ";
        case OP_COMPARE_S_NEQ:
            return "OP_COMPARE_S_NEQ";
        case OP_COMPARE_S_GT:
            return "OP_COMPARE_S_GT";
        case OP_COMPARE_S_LT:
            return "OP_COMPARE_S_LT";
        case OP_COMPARE_S_GTE:
            return "OP_COMPARE_S_GTE";
        case OP_COMPARE_S_LTE:
            return "OP_COMPARE_S_LTE";
        case INTRINSIC:
            return "INTRINSIC";
        case INTRINSIC_PATH:
            return "INTRINSIC_PATH";
        case INTRINSIC_TYPES:
            return "INTRINSIC_TYPES";
        case INTRINSIC_ARGS:
            return "INTRINSIC_ARGS";
        case OP_BIT_AND:
            return "OP_BIT_AND";
        case OP_BIT_OR:
            return "OP_BIT_OR";
        case OP_BIT_XOR:
            return "OP_BIT_XOR";
        case OP_BIT_NOT:
            return "OP_BIT_NOT";
        case OP_BIT_SHL:
            return "OP_BIT_SHL";
        case OP_BIT_SHR:
            return "OP_BIT_SHR";
        case OP_FLAG_HAS:
            return "OP_FLAG_HAS";
        case OP_TYPE_IS:
            return "OP_TYPE_IS";
        case OP_TYPE_CAST:
            return "OP_TYPE_CAST";
        case OP_BINARY_AT:
            return "OP_BINARY_AT";
        case OP_BINARY_FOR:
            return "OP_BINARY_FOR";
        case OP_BINARY_LENGTH:
            return "OP_BINARY_LENGTH";
        case OP_BINARY_COMPARE:
            return "OP_BINARY_COMPARE";
        case OP_PACKED_AT:
            return "OP_PACKED_AT";
        case OP_SIZEOF:
            return "OP_SIZEOF";
        case OP_TYPEOF:
            return "OP_TYPEOF";
        case OP_REFERENCE:
            return "OP_REFERENCE";
        case OP_DEREFERENCE:
            return "OP_DEREFERENCE";
        case OP_SNAPSHOT:
            return "OP_SNAPSHOT";
        case OP_REFVALID:
            return "OP_REFVALID";
        case OP_REFSAME:
            return "OP_REFSAME";
        case OP_EQ:
            return "OP_EQ";
        case OP_INITIALIZED:
            return "OP_INITIALIZED";
        case OP_SCONCAT:
            return "OP_SCONCAT";
        case OPTIONS:
            return "OPTIONS";
        case PARSE:
            return "PARSE";
        case PATTERN:
            return "PATTERN";
        case PROCEDURE:
            return "PROCEDURE";
        case PROGRAM_FILE:
            return "PROGRAM_FILE";
        case PULL:
            return "PULL";
        case REL_POS:
            return "REL_POS";
        case RANGE:
            return "RANGE";
        case REPEAT:
            return "REPEAT";
        case RETURN:
            return "RETURN";
        case EXIT:
            return "EXIT";
        case REXX_OPTIONS:
            return "REXX_OPTIONS";
        case REXX_UNIVERSE:
            return "REXX_UNIVERSE";
        case SAY:
            return "SAY";
        case SIGN:
            return "SIGN";
        case STRING:
            return "STRING";
        case BINARY:
            return "BINARY";
        case TARGET:
            return "TARGET";
        case TEMPLATES:
            return "TEMPLATES";
        case TO:
            return "TO";
        case TOKEN:
            return "TOKEN";
        case UPPER:
            return "UPPER";
        case VAR_REFERENCE:
            return "VAR_REFERENCE";
        case VAR_SYMBOL:
            return "VAR_SYMBOL";
        case VAR_TARGET:
            return "VAR_TARGET";
        case VARG:
            return "VARG";
        case VARG_REFERENCE:
            return "VARG_REFERENCE";
        case CONSTANT:
            return "CONSTANT";
        case VOID:
            return "VOID";
        case FACTORY:
            return "FACTORY";
        case MATCH:
            return "MATCH";
        case METHOD:
            return "METHOD";
        case WITH:
            return "WITH";
        case NODE_REGISTER:
            return "NODE_REGISTER";
        case OF:
            return "OF";
        case CLASS_DEF:
            return "CLASS_DEF";
        case INTERFACE_DEF:
            return "INTERFACE_DEF";
        case IMPLEMENTS:
            return "IMPLEMENTS";
        case MEMBER_CALL:
            return "MEMBER_CALL";
        case FACTORY_CALL:
            return "FACTORY_CALL";
        case BLOCK_EXPR:
            return "BLOCK_EXPR";
        case TASK_DECL:
            return "TASK_DECL";
        case TASK_TARGET:
            return "TASK_TARGET";
        case PARALLEL_DO:
            return "PARALLEL_DO";
        case PARALLEL_BLOCK_EXPR:
            return "PARALLEL_BLOCK_EXPR";
        case LEAVE_WITH:
            return "LEAVE_WITH";
        case EXIT_EXTENDED:
            return "EXIT_EXTENDED";
        case EXIT_TOKEN:
            return "EXIT_TOKEN";
        case SELECT:
            return "SELECT";
        case SWITCH:
            return "SWITCH";
        case WHEN:
            return "WHEN";
        case OTHERWISE:
            return "OTHERWISE";
        case SIGNAL_BLOCK:
            return "SIGNAL_BLOCK";
        case SIGNAL_HANDLER:
            return "SIGNAL_HANDLER";
        case SIGNAL_NAMES:
            return "SIGNAL_NAMES";
        case SIGNAL_NAME:
            return "SIGNAL_NAME";
        case AST_SEMANTIC_CONTEXT:
            return "AST_SEMANTIC_CONTEXT";
        case TYPE_REFERENCE:
            return "TYPE_REFERENCE";
        case LEVELC_ADDRESS:
            return "LEVELC_ADDRESS";
        case LEVELC_ARG:
            return "LEVELC_ARG";
        case LEVELC_DROP:
            return "LEVELC_DROP";
        case LEVELC_INTERPRET:
            return "LEVELC_INTERPRET";
        case LEVELC_NUMERIC:
            return "LEVELC_NUMERIC";
        case LEVELC_PROCEDURE:
            return "LEVELC_PROCEDURE";
        case LEVELC_PUSH:
            return "LEVELC_PUSH";
        case LEVELC_QUEUE:
            return "LEVELC_QUEUE";
        case LEVELC_SIGNAL:
            return "LEVELC_SIGNAL";
        case LEVELC_SIGNAL_VALUE:
            return "LEVELC_SIGNAL_VALUE";
        case LEVELC_TRACE:
            return "LEVELC_TRACE";
        case LEVELC_TRACE_VALUE:
            return "LEVELC_TRACE_VALUE";
        default: return "*UNKNOWN*";
    }
}

static void fix_ast_line_number(ASTNode *node) {
    ASTNode *older = 0;
    ASTNode *n;

    if (node->is_metadata_declaration) return;

    /* If the node has already got a line number there is nothing needed */
    if (node->line != -1) return;

    /* If the parent has not got a line number then the walker has not been run
     * so nothing is needed */
    if (!node->parent || node->parent->line == -1) return;

    /* We need to fix up the line number etc. */
    if (node->node_type == ERROR || node->node_type == WARNING) {
        node->line = node->parent->line;
        node->column = node->parent->column;
        node->source_start = node->parent->source_start;
        node->source_end = node->parent->source_end;
        node->token_start = node->parent->token_start;
        node->token_end = node->parent->token_end;
        return;
    }

    /* If we have a token then use it */
    if (node->token) {
        node->token_start = node->token;
        node->token_end = node->token;
        node->source_start = node->token_start->token_string;
        node->source_end = node->token_end->token_string +
                           node->token_end->length - 1;
        node->line = node->token_start->line;
        node->column = node->token_start->column;
        return;
    }

    /* Older Sibling ? */
    n = node->parent->child;
    while (n != node) {
        if (!n) {
            /* Internal Error - bail */
            fprintf(stderr, "Internal Error: Node is not one of its parent's children\n");
            exit(1);
        }
        older = n;
        n = n->sibling;
    }
    if (older && older->line != -1) { /* Check If the older has valid line number (it should!) */
        node->token_start = 0;
        node->token_end = 0;
        node->source_start = older->source_end + 1;
        node->source_end = node->source_start ? (node->source_start - 1) : 0;
        node->line = older->line;
        node->column = older->column + (int)(older->source_end - older->source_start) + 1;
    }
    else {
        /* No older sibling - use the parent */
        node->token_start = 0;
        node->token_end = 0;
        node->source_start = node->parent->source_end + 1;
        node->source_end = node->source_start ? (node->source_start - 1) : 0;
        node->line = node->parent->line;
        node->column = node->parent->column + (int)(node->parent->source_end - node->parent->source_start) + 1;
    }
}

/* Add Child - Returns child for chaining
 * Note - This assumes the child has only got younger siblings and moved them as well
 *        older siblings are left hanging ... */
ASTNode *add_ast(ASTNode *parent, ASTNode *child) {
    ASTNode *c;

    if (child == 0) return child;

    /* Adds as the youngest sibling */
    ASTNode *s = parent->child;
    if (s) {
        while (s->sibling) s = s->sibling;
        s->sibling = child;
    } else parent->child = child;

    /* Sets the parent of the child and any younger siblings of the child */
    s = child;
    while (s) {
        s->parent = parent;
        s = s->sibling;
    }

    c = child;
    while (c) {
        if (!c->source_node && parent->source_node) {
            ast_set_primary_source_node(c, parent->source_node, AST_SOURCE_INHERITED);
        }
        c = c->sibling;
    }

    /* Fix line numbers */
    fix_ast_line_number(child);

    return child;
}

/* Add sibling - Returns younger for chaining */
ASTNode *add_sbtr(ASTNode *older, ASTNode *younger) {
    ASTNode *n;

    if (younger == 0 || older == 0) return younger;
    ASTNode *parent = older->parent;
    while (older->sibling) older = older->sibling;
    older->sibling = younger;
    n = younger;
    while (n) {
        n->parent = parent;
        if (!n->source_node && older->source_node) {
            ast_set_primary_source_node(n, older->source_node, AST_SOURCE_INHERITED);
        }
        n = n->sibling;
    }
    fix_ast_line_number(younger);
    return younger;
}

/* Replace replaced_node with new_node in the tree
 * note that replaced_node should not be a descendant or direct relation of
 * new_node (else we might get a loop in the tree)! */
void ast_rpl(ASTNode* replaced_node, ASTNode* new_node) {
    ASTNode *younger_sibling;

    if (!new_node->source_node && replaced_node->source_node) {
        ast_set_primary_source_node(new_node, replaced_node->source_node, AST_SOURCE_INHERITED);
    }

    /* Make the new node point to the right parent and younger sibling */
    new_node->sibling = replaced_node->sibling;
    new_node->parent = replaced_node->parent;

    /* Update younger sibling */
    younger_sibling = replaced_node->parent->child;
    while (younger_sibling) {
        if (younger_sibling->sibling == replaced_node) {
            younger_sibling->sibling = new_node;
            break;
        }
        younger_sibling = younger_sibling->sibling;
    }

    /* Update Parent */
    if (replaced_node->parent->child == replaced_node)
        replaced_node->parent->child = new_node;

    /* Orphan the replaced node */
    replaced_node->parent = NULL;
    replaced_node->sibling = NULL;
}

/* Delete / Remove node (i.e. the whole subtree) from the tree */
void ast_del(ASTNode* node) {
    ASTNode *younger_sibling;

    /* Update younger sibling */
    younger_sibling = node->parent->child;
    while (younger_sibling) {
        if (younger_sibling->sibling == node) {
            younger_sibling->sibling = node->sibling;
            break;
        }
        younger_sibling = younger_sibling->sibling;
    }

    /* Update Parent */
    if (node->parent->child == node)
        node->parent->child = node->sibling;

    /* Orphan the deleted node */
    node->parent = NULL;
    node->sibling = NULL;
}

void ast_disconnect_symbols(Context *context) {
    ASTNode *node;

    if (!context) return;

    for (node = context->free_list; node; node = node->free_list) {
        if (node->symbolNode && node->symbolNode->symbol) {
            sym_dno(node->symbolNode->symbol, node);
        }
    }
}

void free_ast(Context *context) {
    ASTNode *t = context->free_list;
    ASTNode *n;
    while (t) {
        n = t->free_list;
        if (t->free_node_string) free(t->node_string);
        if (t->decimal_value) free(t->decimal_value);
        if (t->value_dim_base) free(t->value_dim_base);
        if (t->value_dim_elements) free(t->value_dim_elements);
        if (t->value_class) free(t->value_class);
        if (t->value_reference_dim_base) free(t->value_reference_dim_base);
        if (t->value_reference_dim_elements) free(t->value_reference_dim_elements);
        if (t->value_reference_class) free(t->value_reference_class);
        if (t->target_dim_base) free(t->target_dim_base);
        if (t->target_dim_elements) free(t->target_dim_elements);
        if (t->target_class) free(t->target_class);
        if (t->target_reference_dim_base) free(t->target_reference_dim_base);
        if (t->target_reference_dim_elements) free(t->target_reference_dim_elements);
        if (t->target_reference_class) free(t->target_reference_class);
        if (t->reporting_source_nodes) free(t->reporting_source_nodes);
        if (t->diagnostic) rxcp_diag_free(t->diagnostic);
        if (t->output) f_output(t->output);
        if (t->cleanup) f_output(t->cleanup);
        if (t->loopstartchecks) f_output(t->loopstartchecks);
        if (t->loopinc) f_output(t->loopinc);
        if (t->loopendchecks) f_output(t->loopendchecks);
        if (t->branch_cleanup) f_output(t->branch_cleanup);
        free(t);
        t = n;
    }
    context->ast = 0;
    context->free_list = 0;
}

/* Returns a malloced string of the array part of a symbols/type
 * (it returns a null terminated string if there is no array part - still needs a free() */
char *ast_astr(size_t dims, int* base, int* num_elements) {
    char* result;
    size_t result_size;
    int i, c;
    if (!dims) {
        result = malloc(1);
        result[0] = 0;
        return result;
    }
    /* Each dim could be "xxxx..xx to xxxx..xx," (each number upto 11 chars) = 11+11+5 = 27 chars plus 3 for the [, ], and terminator */
    result_size = (dims * 27) + 3;
    result = malloc(result_size);

    result[0] = '[';
    c = 1;
    for (i=0; i<dims; i++) {

        if (base[i] == 1 && num_elements[i] == 0) {
            result[c++] = '*';
        }
        else if (base[i] == 1) {
            c += snprintf(result + c, result_size - (size_t)c, "%d", num_elements[i]);
        }
        else if (num_elements[i] == 0) {
            c += snprintf(result + c, result_size - (size_t)c, "%d to *", base[i]);
        }
        else {
            c += snprintf(result + c, result_size - (size_t)c, "%d to %d", base[i], base[i] + num_elements[i] - 1);
        }

        if (i + 1 != dims) {
            result[c++] = ',';
        }
    }
    result[c++] = ']';
    result[c++] = 0;

    return result;
}

/* Returns the type of a node as a text string in a malloced buffer */
char* ast_n2tp(ASTNode *node) {
    char *buffer = 0;
    char *array;
    char *result;
    ValueType type = node->value_type;
    int dims = node->value_dims;
    int* dim_base = node->value_dim_base;
    int* dim_elements = node->value_dim_elements;

    if (type == TP_UNKNOWN && node->symbolNode && node->symbolNode->symbol) {
        Symbol *s = node->symbolNode->symbol;
        if (s->type != TP_UNKNOWN) {
            type = s->type;
            dims = s->value_dims;
            dim_base = s->dim_base;
            dim_elements = s->dim_elements;
        }
    }

    if (type == TP_REFERENCE) {
        ValueType ref_type = node->value_reference_type;
        size_t ref_dims = node->value_reference_dims;
        int *ref_dim_base = node->value_reference_dim_base;
        int *ref_dim_elements = node->value_reference_dim_elements;
        const char *ref_class = node->value_reference_class;
        char *ref_base;
        char *ref_array;
        int free_ref_base = 0;

        if (node->symbolNode && node->symbolNode->symbol &&
            node->symbolNode->symbol->type == TP_REFERENCE &&
            ref_type == TP_UNKNOWN) {
            Symbol *s = node->symbolNode->symbol;
            ref_type = s->reference_type;
            ref_dims = s->reference_dims;
            ref_dim_base = s->reference_dim_base;
            ref_dim_elements = s->reference_dim_elements;
            ref_class = s->reference_class;
        }

        if (ref_class) {
            ref_base = rxcp_internal_name_to_source_qualified(ref_class, 1);
            free_ref_base = 1;
        } else {
            ref_base = type_nm(ref_type);
        }

        ref_array = ast_astr(ref_dims, ref_dim_base, ref_dim_elements);
        result = malloc(strlen("reference ") + strlen(ref_base) + strlen(ref_array) + 1);
        strcpy(result, "reference ");
        strcat(result, ref_base);
        strcat(result, ref_array);
        if (free_ref_base) free(ref_base);
        free(ref_array);
        return result;
    }

    if (type == TP_OBJECT) {
        buffer = ast_nsrc(node);
        if (buffer[0] == 0) {  /* I.e. an empty line */
            free(buffer); /* set to .OBJECT below */
            buffer = 0;
        }
    }
    if (!buffer) {
        buffer = malloc(sizeof(".BOOLEAN") + 1); /* Make it long enough for the longest option */
        switch (type) {
            case TP_BOOLEAN:
                strcpy(buffer, ".boolean");
                break;
            case TP_INTEGER:
                strcpy(buffer, ".int");
                break;
            case TP_FLOAT:
                strcpy(buffer, ".float");
                break;
            case TP_DECIMAL:
                strcpy(buffer, ".decimal");
                break;
            case TP_STRING:
                strcpy(buffer, ".string");
                break;
            case TP_BINARY:
                strcpy(buffer, ".binary");
                break;
            case TP_OBJECT:
                strcpy(buffer, ".object");
                break;
            case TP_VOID:
                strcpy(buffer, ".void");
                break;
            default:
                strcpy(buffer, ".unknown");
        }
    }

    array = ast_astr(dims, dim_base, dim_elements);

    result = malloc(strlen(buffer) + strlen(array) + 1);
    strcpy(result, buffer);
    strcat(result, array);
    free(buffer);
    free(array);

    return result;
}

/* Returns the source code of a node in a malloced buffer with formatting removed / cleaned */
char *ast_nsrc(ASTNode *node) {
    Token *t;
    size_t buffer_len;
    char *buffer, *b;
    size_t i;

    /* Calculate required buffer length */
    buffer_len = 0;
    for  (t = node->token_start; t; t = t->token_next) {
        buffer_len += t->length + 1; /* +1 for space */
        if (t == node->token_end) break;
    }

    /* Empty Source Line */
    if (!buffer_len) {
        buffer = malloc(1);
        buffer[0] = 0;
        return buffer;
    }

    /* Create and write to buffer */
    b = buffer = malloc(buffer_len);
    for  (t = node->token_start; t; t = t->token_next) {
        if (t->token_type != TK_STRING)  {
            /* Lower case it */
            for (i = 0; i < t->length; i++) {
                *(b++) = (char)tolower(t->token_string[i]);
            }
        }
        else {
            memcpy(b, t->token_string, t->length);
            b += t->length;
        }
        *(b++) = ' '; /* Add Space */
        if (t == node->token_end) break;
    }

    /* Turn the last space to a terminating null */
    *(--b) = 0;

    return buffer;
}

/* Get the child node of a certain type1 or type2 (or null) */
ASTNode * ast_chld(ASTNode *parent, NodeType type1, NodeType type2) {
    ASTNode *n = parent->child;
    while (n) {
        if (n->node_type == type1) return n;
        if (type2 && n->node_type == type2) return n;
        n = n->sibling;
    }
    return 0;
}

/* Get a child node that represents a type definition (or null) */
ASTNode * ast_type_child(ASTNode *parent) {
    ASTNode *n = parent ? parent->child : 0;
    while (n) {
        if (n->node_type == CLASS ||
            n->node_type == VOID ||
            n->node_type == TYPE_REFERENCE) return n;
        n = n->sibling;
    }
    return 0;
}

/* Returns 1 if the node is an error or warning node, or has any descendant error or warning node */
int ast_hase(ASTNode *node) {
    if (node->node_type == ERROR || node->node_type == WARNING) return 1;

    ASTNode *n = node->child;
    while (n) {
        if (ast_hase(n)) return 1;
        n = n->sibling;
    }
    return 0;
}

/* Prune all nodes except ERRORs and WARNINGs */
void ast_prun(ASTNode *node) {
    ASTNode *n = node->child;
    ASTNode *next;
    while (n) {
        next = n->sibling;
        if (ast_hase(n)) ast_prun(n); /* If it has error nodes just prune it (recursive) */
        else ast_del(n); /* Else delete it */
        n = next;
    }
    if (!node->child && node->node_type != ERROR && node->node_type != WARNING) ast_del(node);
}

/* Prune all children nodes except ERRORs and WARNINGs */
void ast_prnc(ASTNode *node) {
    ASTNode *n = node->child;
    ASTNode *next;
    while (n) {
        next = n->sibling;
        if (ast_hase(n)) ast_prun(n); /* If it has error nodes just prune it (recursive) */
        else ast_del(n); /* Else delete it */
        n = next;
    }
}

/* Utility to check is a node (typically an IDENTIFIER) is a certain value */
/* Case-insensitive and only checks the first 14 characters of the value   */
/* Returns 1 if it is, 0 if not */
int nodeis(ASTNode *node, const char* value) {
    char text_buffer[15];
    int val;
    int i;
    const char *text;

    if (!node || !value) return 0;
    /* Neutral metadata declarations have owned spelling rather than a parser
     * token. Preserve source-token matching for authored nodes. */
    text = node->token && node->token->token_string ?
            node->token->token_string : node->node_string;
    if (!text) return 0;

    val = (int)strlen(value);
    if (val > 14) val = 14;
    strncpy(text_buffer, text, val);
    // lowercase the buffer
    for (i = 0; i < val; i++) {
        text_buffer[i] = (char)tolower(text_buffer[i]);
    }
    text_buffer[val] = 0;

    if (strcmp(text_buffer, value) == 0) return 1;
    return 0;
}

static void ast_set_reference_type_fields(ValueType *type,
                                          size_t *dims,
                                          int **dim_base,
                                          int **dim_elements,
                                          char **class_name,
                                          ValueType new_type,
                                          size_t new_dims,
                                          const int *new_dim_base,
                                          const int *new_dim_elements,
                                          const char *new_class_name) {
    size_t i;

    if (*dim_base) {
        free(*dim_base);
        *dim_base = 0;
    }
    if (*dim_elements) {
        free(*dim_elements);
        *dim_elements = 0;
    }
    if (*class_name) {
        free(*class_name);
        *class_name = 0;
    }

    *type = new_type;
    *dims = new_dims;

    if (new_dims > 0) {
        *dim_base = malloc(sizeof(int) * new_dims);
        *dim_elements = malloc(sizeof(int) * new_dims);
        for (i = 0; i < new_dims; i++) {
            (*dim_base)[i] = new_dim_base ? new_dim_base[i] : 1;
            (*dim_elements)[i] = new_dim_elements ? new_dim_elements[i] : 0;
        }
    }

    if (new_class_name) *class_name = strdup(new_class_name);
}

void ast_clear_value_reference_type(ASTNode *node) {
    if (!node) return;
    ast_set_reference_type_fields(&node->value_reference_type,
                                  &node->value_reference_dims,
                                  &node->value_reference_dim_base,
                                  &node->value_reference_dim_elements,
                                  &node->value_reference_class,
                                  TP_UNKNOWN, 0, 0, 0, 0);
}

void ast_clear_target_reference_type(ASTNode *node) {
    if (!node) return;
    ast_set_reference_type_fields(&node->target_reference_type,
                                  &node->target_reference_dims,
                                  &node->target_reference_dim_base,
                                  &node->target_reference_dim_elements,
                                  &node->target_reference_class,
                                  TP_UNKNOWN, 0, 0, 0, 0);
}

void ast_set_value_reference_type(ASTNode *node, ValueType type, size_t dims,
                                  const int *dim_base, const int *dim_elements,
                                  const char *class_name) {
    if (!node) return;
    ast_set_reference_type_fields(&node->value_reference_type,
                                  &node->value_reference_dims,
                                  &node->value_reference_dim_base,
                                  &node->value_reference_dim_elements,
                                  &node->value_reference_class,
                                  type, dims, dim_base, dim_elements, class_name);
}

void ast_set_target_reference_type(ASTNode *node, ValueType type, size_t dims,
                                   const int *dim_base, const int *dim_elements,
                                   const char *class_name) {
    if (!node) return;
    ast_set_reference_type_fields(&node->target_reference_type,
                                  &node->target_reference_dims,
                                  &node->target_reference_dim_base,
                                  &node->target_reference_dim_elements,
                                  &node->target_reference_class,
                                  type, dims, dim_base, dim_elements, class_name);
}

void ast_copy_value_reference_type_from_symbol(ASTNode *node, const Symbol *symbol) {
    if (!node || !symbol) return;
    ast_set_value_reference_type(node, symbol->reference_type, symbol->reference_dims,
                                 symbol->reference_dim_base, symbol->reference_dim_elements,
                                 symbol->reference_class);
}

void ast_copy_target_reference_type_from_symbol(ASTNode *node, const Symbol *symbol) {
    if (!node || !symbol) return;
    ast_set_target_reference_type(node, symbol->reference_type, symbol->reference_dims,
                                  symbol->reference_dim_base, symbol->reference_dim_elements,
                                  symbol->reference_class);
}

void ast_copy_value_reference_type_from_value(ASTNode *node, const ASTNode *from_node) {
    if (!node || !from_node) return;
    ast_set_value_reference_type(node, from_node->value_reference_type, from_node->value_reference_dims,
                                 from_node->value_reference_dim_base, from_node->value_reference_dim_elements,
                                 from_node->value_reference_class);
}

void ast_copy_value_reference_type_from_target(ASTNode *node, const ASTNode *from_node) {
    if (!node || !from_node) return;
    ast_set_value_reference_type(node, from_node->target_reference_type, from_node->target_reference_dims,
                                 from_node->target_reference_dim_base, from_node->target_reference_dim_elements,
                                 from_node->target_reference_class);
}

void ast_copy_target_reference_type_from_value(ASTNode *node, const ASTNode *from_node) {
    if (!node || !from_node) return;
    ast_set_target_reference_type(node, from_node->value_reference_type, from_node->value_reference_dims,
                                  from_node->value_reference_dim_base, from_node->value_reference_dim_elements,
                                  from_node->value_reference_class);
}

void ast_copy_target_reference_type_from_target(ASTNode *node, const ASTNode *from_node) {
    if (!node || !from_node) return;
    ast_set_target_reference_type(node, from_node->target_reference_type, from_node->target_reference_dims,
                                  from_node->target_reference_dim_base, from_node->target_reference_dim_elements,
                                  from_node->target_reference_class);
}

/* Set Node Value and Target Type from Symbol */
void ast_svtp(ASTNode* node, Symbol* symbol) {
    node->value_type = symbol->type;
    node->value_dims = symbol->value_dims;
    node->target_type = symbol->type;
    node->target_dims = symbol->value_dims;

    if (node->value_dim_base) free(node->value_dim_base);
    if (node->value_dim_elements) free(node->value_dim_elements);
    if (node->value_dims) {
        node->value_dim_base = malloc(sizeof(int) * node->value_dims);
        memcpy(node->value_dim_base, symbol->dim_base, sizeof(int) * node->value_dims);
        node->value_dim_elements = malloc(sizeof(int) * node->target_dims);
        memcpy(node->value_dim_elements, symbol->dim_elements, sizeof(int) * node->value_dims);
    }
    else {
        node->value_dim_base = 0;
        node->value_dim_elements = 0;
    }

    if (node->target_dim_base) free(node->target_dim_base);
    if (node->target_dim_elements) free(node->target_dim_elements);
    if (node->target_dims) {
        node->target_dim_base = malloc(sizeof(int) * node->target_dims);
        memcpy(node->target_dim_base, symbol->dim_base, sizeof(int) * node->target_dims);

        node->target_dim_elements = malloc(sizeof(int) * node->target_dims);
        memcpy(node->target_dim_elements, symbol->dim_elements, sizeof(int) * node->target_dims);
    }
    else {
        node->target_dim_base = 0;
        node->target_dim_elements = 0;
    }

    if (node->value_class) free(node->value_class);
    if (symbol->value_class) {
        node->value_class = malloc(strlen(symbol->value_class) + 1);
        strcpy(node->value_class, symbol->value_class);
    } else node->value_class = 0;

    if (node->target_class) free(node->target_class);
    if (symbol->value_class) {
        node->target_class = malloc(strlen(symbol->value_class) + 1);
        strcpy(node->target_class, symbol->value_class);
    } else node->target_class = 0;

    ast_copy_value_reference_type_from_symbol(node, symbol);
    ast_copy_target_reference_type_from_symbol(node, symbol);
}

/* Set Node Target Value Type from Symbol */
/* Note: Does not validate promotion */
void ast_sttp(ASTNode* node, Symbol* symbol) {
    node->target_type = symbol->type;
    node->target_dims = symbol->value_dims;

    if (node->target_dim_base) free(node->target_dim_base);
    if (node->target_dim_elements) free(node->target_dim_elements);
    if (node->target_dims) {
        node->target_dim_base = malloc(sizeof(int) * node->target_dims);
        memcpy(node->target_dim_base, symbol->dim_base, sizeof(int) * node->target_dims);

        node->target_dim_elements = malloc(sizeof(int) * node->target_dims);
        memcpy(node->target_dim_elements, symbol->dim_elements, sizeof(int) * node->target_dims);
    }
    else {
        node->target_dim_base = 0;
        node->target_dim_elements = 0;
    }

    if (node->target_class) free(node->target_class);
    if (symbol->value_class) {
        node->target_class = malloc(strlen(symbol->value_class) + 1);
        strcpy(node->target_class, symbol->value_class);
    } else node->target_class = 0;

    ast_copy_target_reference_type_from_symbol(node, symbol);
}

/* Set Node Target Value Type from Target Type of from_node */
/* Note: Does not validate promotion */
void ast_sttn(ASTNode* node, ASTNode* from_node) {
    node->target_type = from_node->target_type;
    node->target_dims = from_node->target_dims;

    if (node->target_dim_base) free(node->target_dim_base);
    if (node->target_dim_elements) free(node->target_dim_elements);
    if (node->target_dims) {
        node->target_dim_base = malloc(sizeof(int) * node->target_dims);
        memcpy(node->target_dim_base, from_node->target_dim_base, sizeof(int) * node->target_dims);

        node->target_dim_elements = malloc(sizeof(int) * node->target_dims);
        memcpy(node->target_dim_elements, from_node->target_dim_elements, sizeof(int) * node->target_dims);
    }
    else {
        node->target_dim_base = 0;
        node->target_dim_elements = 0;
    }

    if (node->target_class) free(node->target_class);
    if (from_node->target_class) {
        node->target_class = malloc(strlen(from_node->target_class) + 1);
        strcpy(node->target_class, from_node->target_class);
    } else node->target_class = 0;

    ast_copy_target_reference_type_from_target(node, from_node);
}

/* Set Node Value (and Target) Type from the from_node target type */
void ast_svtn(ASTNode* node, ASTNode* from_node) {
    node->value_type = from_node->target_type;
    node->value_dims = from_node->target_dims;
    node->target_type = from_node->target_type;
    node->target_dims = from_node->target_dims;

    if (node->value_dim_base) free(node->value_dim_base);
    if (node->value_dim_elements) free(node->value_dim_elements);
    if (node->value_dims) {
        node->value_dim_base = malloc(sizeof(int) * node->value_dims);
        memcpy(node->value_dim_base, from_node->target_dim_base, sizeof(int) * node->value_dims);
        node->value_dim_elements = malloc(sizeof(int) * node->target_dims);
        memcpy(node->value_dim_elements, from_node->target_dim_elements, sizeof(int) * node->value_dims);
    }
    else {
        node->value_dim_base = 0;
        node->value_dim_elements = 0;
    }

    if (node->target_dim_base) free(node->target_dim_base);
    if (node->target_dim_elements) free(node->target_dim_elements);
    if (node->target_dims) {
        node->target_dim_base = malloc(sizeof(int) * node->target_dims);
        memcpy(node->target_dim_base, from_node->target_dim_base, sizeof(int) * node->target_dims);

        node->target_dim_elements = malloc(sizeof(int) * node->target_dims);
        memcpy(node->target_dim_elements, from_node->target_dim_elements, sizeof(int) * node->target_dims);
    }
    else {
        node->target_dim_base = 0;
        node->target_dim_elements = 0;
    }

    if (node->value_class) free(node->value_class);
    if (node->target_class) free(node->target_class);
    if (from_node->target_class) {
        node->value_class = malloc(strlen(from_node->target_class) + 1);
        strcpy(node->value_class, from_node->target_class);
        node->target_class = malloc(strlen(from_node->target_class) + 1);
        strcpy(node->target_class, from_node->target_class);
    } else {
        node->value_class = 0;
        node->target_class = 0;
    }

    ast_copy_value_reference_type_from_target(node, from_node);
    ast_copy_target_reference_type_from_target(node, from_node);
}

/* Reset Node Target Type to be the same as the node value type */
void ast_rttp(ASTNode* node) {
    node->target_type = node->value_type;
    node->target_dims = node->value_dims;

    if (node->target_dim_base) free(node->target_dim_base);
    if (node->target_dim_elements) free(node->target_dim_elements);
    if (node->target_dims) {
        node->target_dim_base = malloc(sizeof(int) * node->target_dims);
        memcpy(node->target_dim_base, node->value_dim_base, sizeof(int) * node->target_dims);

        node->target_dim_elements = malloc(sizeof(int) * node->target_dims);
        memcpy(node->target_dim_elements, node->value_dim_elements, sizeof(int) * node->target_dims);
    }
    else {
        node->target_dim_base = 0;
        node->target_dim_elements = 0;
    }

    if (node->target_class) free(node->target_class);
    if (node->value_class) {
        node->target_class = malloc(strlen(node->value_class) + 1);
        strcpy(node->target_class, node->value_class);
    } else node->target_class = 0;

    ast_copy_target_reference_type_from_value(node, node);
}

/* Returns the index number of a child of its parent (or -1 on error) */
int ast_chdi(ASTNode* node) {
    int i;
    ASTNode* n;

    if (!node->parent) return -1;

    for (i = 0, n = node->parent->child; n; n = n->sibling) {
        if (n == node) return i;
        if (n->node_type != ERROR && n->node_type != WARNING) i++;
    }
    return -1;
}

/* Returns the nth child of a parent (or 0 on error), skipping ERROR/WARNING nodes */
ASTNode* ast_chdn(ASTNode* parent, size_t n) {
    size_t i;
    ASTNode* c;

    if (!parent) return 0;

    c = parent->child;
    for (i = 0; c; c = c->sibling) {
        if (c->node_type != ERROR && c->node_type != WARNING) {
            if (i == n) return c;
            i++;
        }
    }

    return 0;
}

/* Returns the next sibling a node (or 0 on error), skipping ERROR/WARNING nodes */
ASTNode* ast_nsib(ASTNode* node) {
    ASTNode* s;

    if (!node) return 0;

    s = node->sibling;
    while (s) {
        if (s->node_type != ERROR && s->node_type != WARNING) return s;
        s = s->sibling;
    }

    return 0;
}


void ast_set_file_name(Context *context, char *file_name) {
    ASTNode *t = context->free_list;
    while (t) {
        t->file_name = file_name;
        t = t->free_list;
    }
}
ASTNode *ast_dup_subtree(Context* new_context, ASTNode *node) {
    if (!node) return NULL;
    ASTNode *new_node = ast_dup(new_context, node);
    ASTNode *child = node->child;
    while (child) {
        add_ast(new_node, ast_dup_subtree(new_context, child));
        child = child->sibling;
    }
    return new_node;
}

static void ast_dup_subtree_with_symbols_recursive(Context* new_context, ASTNode *node, ASTNode *new_node, Scope *current_new_scope) {
    ASTNode *child = node->child;
    ASTNode *new_child;
    Scope *node_new_scope = current_new_scope;

    /* If the node has a scope, duplicate it */
    if (node->scope && node->scope->defining_node == node) {
        node_new_scope = scp_dup(new_context, node->scope, current_new_scope, new_node);
        new_node->scope = node_new_scope;
    } else if (node->scope) {
        /* This node is in a scope but doesn't define it. 
         * We need to find the duplicated version of this scope.
         * For simplicity in inlining, we assume we only duplicate subtrees that are within one procedure.
         */
        new_node->scope = current_new_scope;
    }

    /* Link symbols */
    if (node->symbolNode && node->symbolNode->symbol) {
        Symbol *old_sym = node->symbolNode->symbol;
        Symbol *new_sym = NULL;
        
        /* Look for the symbol in the new scope hierarchy */
        char *fqn = sym_frnm(old_sym);
        new_sym = sym_rfqn(new_context->ast, fqn); /* Search from root of new tree */
        free(fqn);

        if (new_sym) {
            sym_adnd(new_sym, new_node, node->symbolNode->readUsage, node->symbolNode->writeUsage);
        } else {
            /* If not found in new tree, it might be a global/external symbol. Link to original. */
            sym_adnd(old_sym, new_node, node->symbolNode->readUsage, node->symbolNode->writeUsage);
        }
    }

    while (child) {
        new_child = ast_dup(new_context, child);
        add_ast(new_node, new_child);
        ast_dup_subtree_with_symbols_recursive(new_context, child, new_child, node_new_scope);
        child = child->sibling;
    }
}

ASTNode *ast_dup_subtree_with_symbols(Context* new_context, ASTNode *node, Scope *new_parent_scope) {
    if (!node) return NULL;
    ASTNode *new_node = ast_dup(new_context, node);
    ast_dup_subtree_with_symbols_recursive(new_context, node, new_node, new_parent_scope);
    return new_node;
}

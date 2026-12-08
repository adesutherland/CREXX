/*
 * Private inline implementation fragment.
 * Included by rxcp_inline.c; not compiled separately.
 */

static Symbol *inline_find_mapped_symbol(InlineCloneState *state, Symbol *old_symbol) {
    size_t i;

    if (!state || !old_symbol) return NULL;

    for (i = 0; i < state->symbol_count; i++) {
        if (state->symbol_entries[i].old_symbol == old_symbol) return state->symbol_entries[i].new_symbol;
    }

    return NULL;
}

static Scope *inline_find_mapped_scope(InlineCloneState *state, Scope *old_scope) {
    size_t i;

    if (!state || !old_scope) return NULL;

    for (i = 0; i < state->scope_count; i++) {
        if (state->scope_entries[i].old_scope == old_scope) return state->scope_entries[i].new_scope;
    }

    return NULL;
}

static ASTNode *inline_find_mapped_node(InlineCloneState *state, ASTNode *old_node) {
    size_t i;

    if (!state || !old_node) return NULL;

    /*
     * A transformed argument can be cloned more than once while an enclosing
     * call is expanded.  Associations inside the clone belong to the newest
     * owner clone, not an earlier capture of the same source node.
     */
    for (i = state->node_count; i > 0; i--) {
        if (state->node_entries[i - 1].old_node == old_node) {
            return state->node_entries[i - 1].new_node;
        }
    }

    return NULL;
}

static int inline_append_symbol_map_entry(InlineCloneState *state, Symbol *old_symbol, Symbol *new_symbol) {
    InlineSymbolMapEntry *new_entries;

    if (!state || !old_symbol || !new_symbol) return 0;

    new_entries = realloc(state->symbol_entries,
                          sizeof(InlineSymbolMapEntry) * (state->symbol_count + 1));
    if (!new_entries) return 0;

    state->symbol_entries = new_entries;
    state->symbol_entries[state->symbol_count].old_symbol = old_symbol;
    state->symbol_entries[state->symbol_count].new_symbol = new_symbol;
    state->symbol_count++;
    return 1;
}

static ASTNode *inline_formal_target(ASTNode *param_arg) {
    return param_arg ? ast_chdn(param_arg, 0) : NULL;
}

static int inline_node_is_callable_def(ASTNode *node) {
    return node &&
           (node->node_type == PROCEDURE ||
            node->node_type == METHOD ||
            node->node_type == FACTORY);
}

static int inline_symbol_has_callable_template(Symbol *symbol) {
    return symbol &&
           symbol->ast_template &&
           inline_node_is_callable_def(symbol->ast_template);
}

static int inline_symbol_uses_imported_template(Symbol *symbol) {
    ASTNode *def_node;

    if (!symbol || !symbol->ast_template) return 0;
    def_node = sym_proc(symbol);
    return def_node && symbol->ast_template != def_node;
}

static int inline_symbol_is_task_callable(Symbol *symbol) {
    size_t i;

    if (!symbol) return 0;
    for (i = 0; i < sym_nond(symbol); i++) {
        SymbolNode *link = sym_trnd(symbol, i);
        if (link && link->node && link->node->is_task_callable) return 1;
    }
    return 0;
}

int inline_node_is_inlineable_call(ASTNode *node, Symbol **proc_sym_out) {
    Symbol *proc_sym;

    if (proc_sym_out) *proc_sym_out = NULL;
    if (!node ||
        (node->node_type != FUNCTION &&
         node->node_type != MEMBER_CALL &&
         node->node_type != FACTORY_CALL)) {
        return 0;
    }

    proc_sym = node->symbolNode ? node->symbolNode->symbol : NULL;
    if (!proc_sym || !proc_sym->is_inlinable ||
        inline_symbol_is_task_callable(proc_sym) ||
        !inline_symbol_has_callable_template(proc_sym)) return 0;

    if (proc_sym_out) *proc_sym_out = proc_sym;
    return 1;
}

static ASTNode *inline_call_receiver(ASTNode *call_node) {
    if (!call_node || call_node->node_type != MEMBER_CALL) return NULL;
    return call_node->child;
}

static ASTNode *inline_enclosing_callable(ASTNode *node) {
    for (; node; node = node->parent) {
        if (inline_node_is_callable_def(node)) return node;
    }
    return NULL;
}

static int inline_callable_has_unstructured_entry(ASTNode *node,
                                                  ASTNode *callable) {
    ASTNode *child;

    if (!node) return 0;
    if (node != callable && inline_node_is_callable_def(node)) return 0;
    if (node->node_type == LABEL || node->node_type == LEVELC_SIGNAL ||
        node->node_type == FRAME_LABEL || node->node_type == FRAME_BRANCH ||
        node->node_type == FRAME_HANDLER_ON ||
        node->node_type == FRAME_HANDLER_OFF) return 1;
    for (child = node->child; child; child = child->sibling) {
        if (inline_callable_has_unstructured_entry(child, callable)) return 1;
    }
    return 0;
}

static int inline_node_is_direct_method_receiver(ASTNode *node) {
    return node && node->node_type == VAR_SYMBOL && !node->child &&
           node->parent && node->parent->node_type == MEMBER_CALL &&
           inline_call_receiver(node->parent) == node;
}

/* Find the sole binding write which constructs an object local. Method
 * receiver links may be marked writable because their components can change,
 * but a successful method cannot turn an initialized receiver into an
 * uninitialized binding. Every other write/alias shape fails closed. */
static ASTNode *inline_symbol_factory_assignment(Symbol *symbol) {
    ASTNode *factory_assignment = NULL;
    size_t i;

    if (!symbol || symbol->symbol_type != VARIABLE_SYMBOL ||
        symbol->type != TP_OBJECT || symbol->value_dims != 0 ||
        symbol->is_arg || symbol->is_ref_arg || symbol->is_this ||
        symbol->is_factory || symbol->exposed || symbol->is_global_var ||
        symbol->has_reference_target) {
        return NULL;
    }

    for (i = 0; i < sym_nond(symbol); i++) {
        SymbolNode *link = sym_trnd(symbol, i);
        ASTNode *node;
        ASTNode *assignment;
        ASTNode *rhs;

        if (!link || !link->writeUsage || !(node = link->node)) continue;
        if (inline_node_is_direct_method_receiver(node)) continue;
        assignment = node->parent;
        rhs = assignment && assignment->node_type == ASSIGN &&
              assignment->child == node ? node->sibling : NULL;
        if (node->node_type != VAR_TARGET || !rhs || rhs->node_type != FACTORY_CALL ||
            factory_assignment) {
            return NULL;
        }
        factory_assignment = assignment;
    }

    return factory_assignment;
}

static int inline_statement_is_after(ASTNode *earlier,
                                     ASTNode *later_node) {
    ASTNode *instructions;
    ASTNode *later_statement;
    ASTNode *statement;
    int saw_earlier = 0;

    if (!earlier || !(instructions = earlier->parent) ||
        instructions->node_type != INSTRUCTIONS) {
        return 0;
    }
    for (later_statement = later_node;
         later_statement && later_statement->parent != instructions;
         later_statement = later_statement->parent) {
    }
    if (!later_statement || later_statement == earlier) return 0;

    for (statement = instructions->child; statement; statement = statement->sibling) {
        if (statement == earlier) saw_earlier = 1;
        if (statement == later_statement) return saw_earlier;
    }
    return 0;
}

/* A normal method call must preserve OBJECT_NOT_INITIALIZED. The one allowed
 * elision is an exact scalar accessor whose direct receiver is either a
 * factory expression or a non-aliased local with one dominating factory
 * binding. Labels and dynamic SIGNAL entry make the structural dominance
 * proof insufficient and therefore retain the runtime guard. */
static int inline_exact_receiver_is_proven_initialized(ASTNode *call_node,
                                                       ASTNode *proc_def) {
    ASTNode *receiver;
    ASTNode *callable;
    ASTNode *factory_assignment;
    Symbol *symbol;

    if (!call_node || !proc_def ||
        inline_exact_scalar_accessor_kind(proc_def) == INLINE_SCALAR_ACCESSOR_NONE ||
        !(receiver = inline_call_receiver(call_node))) {
        return 0;
    }
    if (receiver->node_type == FACTORY_CALL) return 1;
    if (receiver->node_type != VAR_SYMBOL || receiver->child ||
        !receiver->symbolNode || !(symbol = receiver->symbolNode->symbol) ||
        !(callable = inline_enclosing_callable(call_node)) ||
        inline_callable_has_unstructured_entry(callable, callable) ||
        !(factory_assignment = inline_symbol_factory_assignment(symbol)) ||
        inline_enclosing_callable(factory_assignment) != callable) {
        return 0;
    }
    return inline_statement_is_after(factory_assignment, call_node);
}

static ASTNode *inline_call_first_user_actual(ASTNode *call_node) {
    if (!call_node) return NULL;
    if (call_node->node_type == MEMBER_CALL) {
        return call_node->child ? call_node->child->sibling : NULL;
    }
    return call_node->child;
}

static ASTNode *inline_formal_default(ASTNode *param_arg) {
    ASTNode *formal_target;

    formal_target = inline_formal_target(param_arg);
    return formal_target ? formal_target->sibling : NULL;
}

static int inline_is_missing_actual(ASTNode *actual_arg) {
    return actual_arg && actual_arg->node_type == NOVAL;
}

static int inline_is_supported_ref_actual(ASTNode *actual_arg) {
    if (!actual_arg) return 0;
    if (!actual_arg->symbolNode || !actual_arg->symbolNode->symbol) return 0;
    if (actual_arg->node_type != VAR_SYMBOL &&
        actual_arg->node_type != VAR_TARGET &&
        actual_arg->node_type != VAR_REFERENCE) return 0;

    return 1;
}

static InlineRefActualEntry *inline_find_ref_actual(InlineCloneState *state, Symbol *formal_symbol) {
    size_t i;

    if (!state || !formal_symbol) return NULL;

    for (i = 0; i < state->ref_count; i++) {
        if (state->ref_entries[i].formal_symbol == formal_symbol) return &state->ref_entries[i];
    }

    return NULL;
}

static InlineOptionalPresenceEntry *inline_find_optional_presence(InlineCloneState *state, Symbol *formal_symbol) {
    size_t i;

    if (!state || !formal_symbol) return NULL;

    for (i = 0; i < state->optional_presence_count; i++) {
        if (state->optional_presence_entries[i].formal_symbol == formal_symbol) {
            return &state->optional_presence_entries[i];
        }
    }

    return NULL;
}

static int inline_register_optional_presence(InlineCloneState *state,
                                             ASTNode *formal_target,
                                             int present) {
    Symbol *formal_symbol;
    InlineOptionalPresenceEntry *entry;
    InlineOptionalPresenceEntry *new_entries;

    if (!state || !formal_target) return 0;
    if (!formal_target->symbolNode || !formal_target->symbolNode->symbol) return 0;

    formal_symbol = formal_target->symbolNode->symbol;
    entry = inline_find_optional_presence(state, formal_symbol);
    if (entry) {
        entry->present = present ? 1 : 0;
        return 1;
    }

    new_entries = realloc(state->optional_presence_entries,
                          sizeof(InlineOptionalPresenceEntry) * (state->optional_presence_count + 1));
    if (!new_entries) return 0;

    state->optional_presence_entries = new_entries;
    state->optional_presence_entries[state->optional_presence_count].formal_symbol = formal_symbol;
    state->optional_presence_entries[state->optional_presence_count].present = present ? 1 : 0;
    state->optional_presence_count++;
    return 1;
}

static InlineRefActualEntry *inline_find_ref_varg_actual(InlineCloneState *state, size_t index) {
    if (!state || !state->varg_ref_entries) return NULL;
    if (index < 1 || index > state->varg_count) return NULL;

    return &state->varg_ref_entries[index - 1];
}

static int inline_node_has_array_shape(ASTNode *node) {
    if (!node) return 0;
    return node->value_dims > 0 || node->target_dims > 0;
}

static int inline_node_requires_local_scope(ASTNode *node) {
    if (!node) return 0;

    if (node->node_type == BLOCK_EXPR || node->node_type == DO) return 1;
    if (node->node_type != INSTRUCTIONS) return 0;
    if (node->force_local_scope) return 1;

    return node->parent &&
           (node->parent->node_type == IF || node->parent->node_type == INSTRUCTIONS);
}

static int inline_node_is_plain_object(ASTNode *node) {
    if (!node) return 0;
    return node->value_type == TP_OBJECT &&
           node->target_type == TP_OBJECT &&
           !inline_node_has_array_shape(node);
}

static int inline_is_direct_symbol_actual(ASTNode *node) {
    if (!node || !node->symbolNode || !node->symbolNode->symbol || node->child) return 0;

    return node->node_type == VAR_SYMBOL ||
           node->node_type == VAR_TARGET ||
           node->node_type == VAR_REFERENCE;
}

static int inline_symbol_is_class_attribute(Symbol *symbol) {
    return symbol &&
           symbol->symbol_type == VARIABLE_SYMBOL &&
           symbol->scope &&
           (symbol->scope->type == SCOPE_CLASS ||
            (symbol->scope->defining_node &&
             symbol->scope->defining_node->node_type == CLASS_DEF));
}

static Symbol *inline_resolve_class_symbol(Context *context, Scope *scope, const char *class_name) {
    ASTNode lookup_node;
    Symbol *class_symbol;
    const char *lookup_name;
    Scope *namespace_scope;
    char *fq_name;

    if (!context || !context->ast || !class_name || !*class_name) return NULL;

    lookup_name = class_name;
    while (*lookup_name == '.') lookup_name++;

    class_symbol = sym_rfqn(context->ast, lookup_name);
    if (class_symbol) return class_symbol;
    if (context->master_context && context->master_context != context &&
        context->master_context->ast) {
        class_symbol = sym_rfqn(context->master_context->ast, lookup_name);
        if (class_symbol) return class_symbol;
    }

    if (strchr(lookup_name, '.')) return NULL;

    namespace_scope = scope;
    while (namespace_scope && namespace_scope->type != SCOPE_NAMESPACE) {
        namespace_scope = namespace_scope->parent;
    }
    if (!namespace_scope || !namespace_scope->name || !*namespace_scope->name) return NULL;

    /* Imported binary declarations can be attached before their class
     * symbols are visible through the compilation-unit AST's fully-qualified
     * registry.  The independently parsed namespace scope is already the
     * authoritative declaration context, so consult it before failing the
     * concrete-class proof. */
    memset(&lookup_node, 0, sizeof(lookup_node));
    lookup_node.node_string = (char *)lookup_name;
    lookup_node.node_string_length = strlen(lookup_name);
    class_symbol = sym_lrsv(namespace_scope, &lookup_node);
    if (class_symbol && class_symbol->symbol_type == CLASS_SYMBOL) return class_symbol;

    fq_name = mprintf("%s.%s", namespace_scope->name, lookup_name);
    if (!fq_name) return NULL;
    class_symbol = sym_rfqn(context->ast, fq_name);
    if (!class_symbol && context->master_context &&
        context->master_context != context && context->master_context->ast) {
        class_symbol = sym_rfqn(context->master_context->ast, fq_name);
    }
    if (!class_symbol) {
        class_symbol = ensure_class_imported(context,
                                             fq_name,
                                             strlen(fq_name));
    }
    free(fq_name);
    return class_symbol;
}

static int inline_class_has_reference_attribute(Context *context, Scope *scope, const char *class_name) {
    Symbol *class_symbol;
    Symbol **symbols;
    size_t i;
    int result = 0;

    class_symbol = inline_resolve_class_symbol(context, scope, class_name);
    if (!class_symbol || !class_symbol->defines_scope) return 0;

    symbols = scp_syms(class_symbol->defines_scope);
    if (!symbols) return 0;

    for (i = 0; symbols[i]; i++) {
        if (inline_symbol_is_class_attribute(symbols[i]) &&
            symbols[i]->type == TP_REFERENCE) {
            result = 1;
            break;
        }
    }

    free(symbols);
    return result;
}

static ASTNode *inline_class_attribute_register_view(Symbol *symbol) {
    int i;

    if (!symbol) return NULL;
    for (i = 0; i < (int)sym_nond(symbol); i++) {
        ASTNode *node = sym_trnd(symbol, i)->node;
        ASTNode *reg_node;
        ASTNode *child;

        if (!node || !node->parent || node->parent->node_type != DEFINE) continue;
        reg_node = ast_chld(node->parent, NODE_REGISTER, 0);
        if (!reg_node) continue;

        for (child = reg_node->child; child; child = child->sibling) {
            if (child->node_type == INTEGER || child->node_type == CONSTANT) continue;
            return child;
        }
    }

    return NULL;
}

static int inline_class_attribute_is_flag_view(Symbol *symbol) {
    ASTNode *view = inline_class_attribute_register_view(symbol);

    return view &&
           view->node_string &&
           view->node_string_length > 6 &&
           strncasecmp(view->node_string, "flags.", 6) == 0;
}

static int inline_class_attribute_register_num(Symbol *symbol);

static int inline_class_attribute_is_binary_register_zero_view(Symbol *symbol) {
    ASTNode *view;

    if (!symbol || symbol->type != TP_BINARY ||
        inline_class_attribute_register_num(symbol) != 0) {
        return 0;
    }

    view = inline_class_attribute_register_view(symbol);
    return view && view->node_string &&
           view->node_string_length == 6 &&
           strncasecmp(view->node_string, "binary", 6) == 0;
}

static int inline_class_attribute_shape_is_i6_portable(Symbol *symbol) {
    if (!inline_symbol_is_class_attribute(symbol)) return 1;
    if (symbol->is_this || symbol->is_factory) return 1;
    if (symbol->value_dims > 0) return 0;
    if (inline_class_attribute_is_flag_view(symbol)) return 0;

    switch (symbol->type) {
        case TP_INTEGER:
        case TP_BOOLEAN:
        case TP_FLOAT:
        case TP_STRING:
            return 1;
        case TP_BINARY:
            /*
             * I6 plus META_ATTR reconstructs this exact containing-value
             * layout as `.binary with register.0.binary`. Wider binary and
             * aggregate layouts retain the existing fail-closed boundary.
             */
            return inline_class_attribute_is_binary_register_zero_view(symbol);
        default:
            return 0;
    }
}

static int inline_object_node_is_concrete(Context *context, ASTNode *node) {
    const char *class_name;
    Symbol *class_symbol;
    Symbol *symbol;

    symbol = node && node->symbolNode ? node->symbolNode->symbol : NULL;
    if (!context || !node || node->value_type != TP_OBJECT ||
        node->value_dims != 0 || node->target_type == TP_REFERENCE ||
        (symbol && (symbol->type != TP_OBJECT || symbol->is_ref_arg ||
                    symbol->has_reference_target))) {
        return 0;
    }

    class_name = node->value_class;
    if ((!class_name || !*class_name) && symbol) class_name = symbol->value_class;
    if (!class_name || !*class_name) return 0;

    class_symbol = inline_resolve_class_symbol(context, node->scope, class_name);
    if (!class_symbol) {
        class_symbol = ensure_class_imported(context,
                                             class_name,
                                             strlen(class_name));
    }
    return class_symbol && class_symbol->defines_scope &&
           !inline_class_has_reference_attribute(context, node->scope, class_name);
}

static int inline_class_attribute_index_is_direct(ASTNode *node) {
    ASTNode *index;

    if (!node || (node->node_type != VAR_SYMBOL && node->node_type != VAR_TARGET) ||
        !(index = node->child) || index->sibling || index->value_dims != 0 ||
        index->value_type != TP_INTEGER) {
        return 0;
    }
    return 1;
}

static int inline_class_attribute_array_access_is_portable(Context *context,
                                                           ASTNode *node,
                                                           Symbol *symbol) {
    if (!context || !node || !symbol || symbol->value_dims != 1 ||
        symbol->is_ref_arg || symbol->has_reference_target ||
        !inline_class_attribute_index_is_direct(node)) {
        return 0;
    }

    switch (symbol->type) {
        case TP_INTEGER:
        case TP_BOOLEAN:
        case TP_FLOAT:
        case TP_STRING:
            return 1;
        case TP_OBJECT:
            return inline_object_node_is_concrete(context, node);
        default:
            return 0;
    }
}

static int inline_class_attribute_binary_access_is_bounded(ASTNode *node,
                                                           Symbol *symbol) {
    ASTNode *access;

    if (!node || !symbol || symbol->type != TP_BINARY ||
        symbol->value_dims != 0 || symbol->is_ref_arg ||
        symbol->has_reference_target || node->node_type != VAR_SYMBOL ||
        node->child || !node->symbolNode ||
        (!node->symbolNode->readUsage && !node->symbolNode->writeUsage) ||
        !(access = node->parent) ||
        (access->node_type != OP_BINARY_AT &&
         access->node_type != OP_PACKED_AT)) {
        return 0;
    }

    /* Portable <at..type> and host-native <packed..type> accesses have
     * distinct operator nodes.  In either case the binary is borrowed only
     * for the one bounds-checked load/store and cannot escape the expression. */
    if (!node->symbolNode->writeUsage) return 1;

    /* A write is portable only when the bounded access is the complete
     * assignment target.  In particular, this does not admit returning,
     * passing, or replacing the child binary itself. */
    return access->parent && access->parent->node_type == ASSIGN &&
           access->parent->child == access && access->sibling;
}

static int inline_class_attribute_access_is_portable(Context *context,
                                                     ASTNode *node) {
    Symbol *symbol;

    if (!node || !node->symbolNode || !(symbol = node->symbolNode->symbol) ||
        !inline_symbol_is_class_attribute(symbol)) {
        return 1;
    }
    if (symbol->is_this || symbol->is_factory) return 1;
    if (inline_class_attribute_is_flag_view(symbol)) return 0;
    if (inline_class_attribute_shape_is_i6_portable(symbol)) return 1;

    if (symbol->value_dims > 0) {
        return inline_class_attribute_array_access_is_portable(context, node, symbol);
    }
    if (symbol->type == TP_OBJECT) {
        return node->node_type == VAR_SYMBOL && !node->child &&
               node->symbolNode->readUsage && !node->symbolNode->writeUsage &&
               node->parent && node->parent->node_type == MEMBER_CALL &&
               inline_call_receiver(node->parent) == node &&
               inline_object_node_is_concrete(context, node);
    }
    if (symbol->type == TP_BINARY) {
        return inline_class_attribute_binary_access_is_bounded(node, symbol);
    }
    return 0;
}

static int inline_class_attribute_register_num(Symbol *symbol) {
    int i;

    if (!inline_symbol_is_class_attribute(symbol)) return symbol ? symbol->register_num : UNSET_REGISTER;

    for (i = 0; i < (int)sym_nond(symbol); i++) {
        ASTNode *node = sym_trnd(symbol, i)->node;
        ASTNode *reg_node;
        ASTNode *idx;

        if (!node || !node->parent || node->parent->node_type != DEFINE) continue;
        reg_node = ast_chld(node->parent, NODE_REGISTER, 0);
        if (!reg_node) continue;

        idx = ast_chld(reg_node, INTEGER, 0);
        if (idx) return node_to_integer(idx);
        if (reg_node->int_value) return (int)reg_node->int_value;
        if (reg_node->child && reg_node->child->token) {
            return (int)strtol(reg_node->child->token->token_string, NULL, 10);
        }
        if (reg_node->child && reg_node->child->node_string && reg_node->child->node_string_length) {
            char *buffer = malloc(reg_node->child->node_string_length + 1);
            int result;

            if (!buffer) return UNSET_REGISTER;
            memcpy(buffer, reg_node->child->node_string, reg_node->child->node_string_length);
            buffer[reg_node->child->node_string_length] = 0;
            result = (int)strtol(buffer, NULL, 10);
            free(buffer);
            return result;
        }
    }

    return symbol->register_num;
}

static int inline_is_direct_receiver_copyback_target(ASTNode *node) {
    if (!inline_is_direct_symbol_actual(node)) return 0;
    return !inline_symbol_is_class_attribute(node->symbolNode->symbol);
}

static int inline_is_class_attribute_receiver_copyback_target(ASTNode *node) {
    Symbol *symbol;

    if (!inline_is_direct_symbol_actual(node) || node->node_type != VAR_SYMBOL ||
        node->value_type != TP_OBJECT || node->value_dims != 0 ||
        node->target_type == TP_REFERENCE) {
        return 0;
    }
    symbol = node->symbolNode->symbol;
    return inline_symbol_is_class_attribute(symbol) &&
           symbol->type == TP_OBJECT && symbol->value_dims == 0 &&
           !symbol->is_ref_arg && !symbol->has_reference_target;
}

static int inline_is_locator_receiver_copyback_target(ASTNode *node) {
    if (!inline_is_supported_ref_actual(node)) return 0;
    if (!node->child) return 0;
    return !inline_symbol_is_class_attribute(node->symbolNode->symbol);
}

static int inline_is_supported_receiver_copyback_target(ASTNode *node) {
    return inline_is_direct_receiver_copyback_target(node) ||
           inline_is_class_attribute_receiver_copyback_target(node) ||
           inline_is_locator_receiver_copyback_target(node);
}

static int inline_is_direct_single_value_consumer(ASTNode *node) {
    ASTNode *parent;

    if (!node) return 0;

    parent = node->parent;
    if (!parent || parent->child != node) return 0;

    switch (parent->node_type) {
        case SAY:
        case RETURN:
        case IF:
        case WHILE:
        case UNTIL:
        case FOR:
        case TO:
        case BY:
            return 1;

        default:
            return 0;
    }
}

static int inline_parent_is_eager_operator(ASTNode *parent) {
    if (!parent) return 0;

    switch (parent->node_type) {
        case OP_ADD:
        case OP_MINUS:
        case OP_MULT:
        case OP_DIV:
        case OP_IDIV:
        case OP_MOD:
        case OP_POWER:
        case OP_CONCAT:
        case OP_SCONCAT:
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
        case OP_NEG:
        case OP_PLUS:
        case OP_NOT:
        case OP_BIT_AND:
        case OP_BIT_OR:
        case OP_BIT_XOR:
        case OP_BIT_NOT:
        case OP_BIT_SHL:
        case OP_BIT_SHR:
        case OP_FLAG_HAS:
            return 1;

        default:
            return 0;
    }
}

static int inline_node_is_constant_literal(ASTNode *node) {
    if (!node) return 0;

    switch (node->node_type) {
        case CONSTANT:
        case CONST_SYMBOL:
        case STRING:
        case FLOAT:
        case DECIMAL:
        case BINARY:
        case INTEGER:
        case CLASS:
            return node->value_type == node->target_type;

        default:
            return 0;
    }
}

static int inline_node_is_plain_stable_value(ASTNode *node) {
    Symbol *symbol;

    if (!node || node->node_type != VAR_SYMBOL || node->child) return 0;
    if (!node->symbolNode || !node->symbolNode->symbol) return 0;

    symbol = node->symbolNode->symbol;
    if (symbol->symbol_type == FUNCTION_SYMBOL) return 0;
    return !inline_symbol_is_class_attribute(symbol);
}

static int inline_eager_operator_context_is_safe(ASTNode *node) {
    ASTNode *parent;

    if (!node) return 0;

    parent = node->parent;
    if (!inline_parent_is_eager_operator(parent)) return 0;

    if (parent->child == node) return 1;

    return inline_node_is_constant_literal(parent->child) ||
           inline_node_is_plain_stable_value(parent->child);
}

int inline_rhs_eager_operator_needs_left_capture(ASTNode *node) {
    ASTNode *parent;
    ASTNode *left;

    if (!node) return 0;

    parent = node->parent;
    if (!inline_parent_is_eager_operator(parent)) return 0;

    left = parent->child;
    if (!left || left == node) return 0;
    if (left->sibling != node || node->sibling) return 0;

    return !inline_eager_operator_context_is_safe(node);
}

static int inline_parent_is_short_circuit_operator(ASTNode *parent) {
    return parent &&
           (parent->node_type == OP_AND ||
            parent->node_type == OP_OR);
}

static int inline_node_is_call_argument(ASTNode *node) {
    ASTNode *parent;

    if (!node || !node->parent) return 0;

    parent = node->parent;
    switch (parent->node_type) {
        case FUNCTION:
        case FACTORY_CALL:
            return 1;

        case MEMBER_CALL:
            return parent->child != node;

        default:
            return 0;
    }
}

static int inline_node_needs_attr_copy(ASTNode *node) {
    if (!node) return 0;

    if (inline_node_has_array_shape(node)) return 1;

    return node->value_type == TP_OBJECT ||
           node->value_type == TP_BINARY ||
           node->value_type == TP_REFERENCE ||
           node->target_type == TP_OBJECT ||
           node->target_type == TP_BINARY ||
           node->target_type == TP_REFERENCE;
}

static int inline_formal_needs_isolated_copy(ASTNode *formal_target, ASTNode *param_arg) {
    if (!formal_target) return 0;
    if (inline_node_has_array_shape(formal_target)) return 1;
    if (formal_target->value_type == TP_BINARY || formal_target->target_type == TP_BINARY ||
        formal_target->value_type == TP_REFERENCE || formal_target->target_type == TP_REFERENCE) return 1;

    return inline_node_is_plain_object(formal_target) && !(param_arg && param_arg->is_const_arg);
}

/*
 * The isolated-copy shortcut operates on already-compatible register values.
 * A string actual bound to a binary formal still needs the normal assignment
 * emitter to insert the supported stobin promotion before the callee-private
 * value is used.  This is the only scalar promotion admitted by an isolated
 * binary formal; aggregate, object and reference bindings remain exact-shape.
 */
static int inline_isolated_binding_needs_typed_assignment(ASTNode *formal_target,
                                                          ASTNode *bind_rhs) {
    if (!formal_target || !bind_rhs) return 0;

    return formal_target->value_dims == 0 &&
           bind_rhs->value_dims == 0 &&
           (formal_target->value_type == TP_BINARY || formal_target->target_type == TP_BINARY) &&
           bind_rhs->value_type == TP_STRING;
}

/*
 * The normal call path permits a proved read-only numeric or binary formal to
 * share its incoming value. Preserve that fact at an inline site only for a
 * direct caller-local scalar with no optional/default, reference, aggregate,
 * object, class-attribute or captured-expression obligation.
 */
static int inline_readonly_value_formal_can_share_actual(ASTNode *param_arg,
                                                         ASTNode *formal_target,
                                                         ASTNode *actual_arg,
                                                         Symbol *proc_sym,
                                                         size_t formal_index,
                                                         Symbol *captured_actual_symbol) {
    const InlineCallableSummary *summary;
    const InlineFormalSummary *formal_summary;
    Symbol *actual_symbol;
    int type;

    if (!param_arg || !formal_target || !actual_arg || !proc_sym || captured_actual_symbol) return 0;
    summary = proc_sym->inline_summary;
    if (!summary || summary->schema_version != RXCP_INLINE_CALLABLE_SUMMARY_SCHEMA ||
        formal_index >= summary->formal_count || !summary->formals) return 0;
    formal_summary = &summary->formals[formal_index];
    if (!(formal_summary->flags & RXCP_INLINE_FORMAL_READ_ONLY) ||
        !(formal_summary->flags & RXCP_INLINE_FORMAL_EXACT_SHAPE) ||
        (formal_summary->flags & (RXCP_INLINE_FORMAL_BY_REF |
                                  RXCP_INLINE_FORMAL_OPTIONAL |
                                  RXCP_INLINE_FORMAL_HAS_DEFAULT |
                                  RXCP_INLINE_FORMAL_VARG |
                                  RXCP_INLINE_FORMAL_WRITTEN |
                                  RXCP_INLINE_FORMAL_ESCAPES))) return 0;
    /* The immutable callable summary is the proof surface.  The legacy
     * is_const_arg emitter hint may be absent from an imported body and is not
     * required once the body-validated summary proves read-only use. */
    if (param_arg->is_ref_arg || param_arg->is_opt_arg) return 0;
    if (inline_is_missing_actual(actual_arg) || !inline_is_direct_symbol_actual(actual_arg)) return 0;
    if (inline_subtree_reads_class_attribute(actual_arg) || inline_node_has_array_shape(formal_target)) return 0;

    actual_symbol = actual_arg->symbolNode->symbol;
    type = formal_target->value_type;
    if (type != TP_BOOLEAN && type != TP_INTEGER &&
        type != TP_FLOAT && type != TP_DECIMAL && type != TP_BINARY) {
        return 0;
    }
    if (formal_summary->type != type || formal_summary->dims != 0) return 0;

    /* A promoted value needs its own conversion result. Reference-backed or
     * externally visible storage can change during the inline body and would
     * violate the by-value snapshot even though this formal is read-only. */
    if (actual_arg->node_type != VAR_SYMBOL ||
        actual_arg->value_type != type ||
        actual_arg->value_dims != 0 ||
        actual_symbol->symbol_type != VARIABLE_SYMBOL ||
        actual_symbol->type != type ||
        actual_symbol->value_dims != 0 ||
        actual_symbol->exposed ||
        actual_symbol->is_global_var ||
        actual_symbol->is_ref_arg ||
        (actual_symbol->has_reference_target && type != TP_BINARY)) {
        return 0;
    }

    return 1;
}

static ASTNode *inline_materialize_capture_clone(Context *context,
                                                 ASTNode *source_node,
                                                 Scope *scope,
                                                 void *user_data) {
    InlineCloneState *state;

    (void)scope;
    state = (InlineCloneState *)user_data;
    return inline_clone_subtree(context, source_node, state);
}

static ASTNode *inline_create_temp_value_ref(Context *context,
                                             ASTNode *instr_list,
                                             Scope *inline_scope,
                                             ASTNode *source_node,
                                             InlineCloneState *state,
                                             const char *prefix,
                                             size_t suffix) {
    if (!context || !instr_list || !inline_scope || !source_node || !state || !prefix) return NULL;

    return rxcp_remap_capture_once(context,
                                   instr_list,
                                   inline_scope,
                                   source_node,
                                   prefix,
                                   suffix,
                                   inline_materialize_capture_clone,
                                   state,
                                   NULL,
                                   NULL);
}

static int inline_should_capture_scoped_actual(ASTNode *param_arg, ASTNode *actual_arg) {
    ASTNode *formal_target;

    if (!param_arg || !actual_arg) return 0;
    if (inline_is_missing_actual(actual_arg)) return 0;
    if (param_arg->is_ref_arg) return 0;
    if (!inline_subtree_reads_class_attribute(actual_arg)) return 0;

    formal_target = inline_formal_target(param_arg);
    if (inline_node_is_plain_object(formal_target) && param_arg->is_const_arg) return 0;

    return 1;
}

static int inline_subtree_reads_class_attribute(ASTNode *node) {
    ASTNode *child;

    if (!node) return 0;
    if (inline_node_is_callable_def(node)) return 0;

    if (node->node_type == VAR_SYMBOL &&
        node->symbolNode &&
        inline_symbol_is_class_attribute(node->symbolNode->symbol)) {
        return 1;
    }

    child = node->child;
    while (child) {
        if (inline_subtree_reads_class_attribute(child)) return 1;
        child = child->sibling;
    }

    return 0;
}

static int inline_sibling_list_reads_class_attribute(ASTNode *node) {
    while (node) {
        if (inline_subtree_reads_class_attribute(node)) return 1;
        node = node->sibling;
    }

    return 0;
}

static Scope *inline_find_callsite_instance_scope(ASTNode *call_node) {
    ASTNode *node;

    node = call_node;
    while (node) {
        ASTNode *association;

        association = node->association;
        if (association &&
            (inline_callable_is_method(association) || association->node_type == FACTORY) &&
            node->scope) {
            ASTNode lookup_node;
            Scope *scope;
            const char *name;

            name = association->node_type == FACTORY ? "\xc2\xa7" "factory" : "\xc2\xa7" "this";
            memset(&lookup_node, 0, sizeof(lookup_node));
            lookup_node.node_string = (char *)name;
            lookup_node.node_string_length = strlen(name);

            /* A caller capture can live in a nested DO/IF scope without its
             * own reserved instance symbol. Keep its explicit callable
             * association authoritative before considering a generated
             * callee block further up the AST. Only a scope owned by that
             * callable (or its inline clone) can supply the instance. */
            for (scope = node->scope; scope; scope = scope->parent) {
                ASTNode *defining_node;

                defining_node = scope->defining_node;
                if (defining_node &&
                    (defining_node == association ||
                     defining_node->association == association) &&
                    sym_lrsv(scope, &lookup_node)) return scope;
                if (inline_node_is_callable_def(defining_node)) break;
            }
        }

        node = node->parent;
    }

    return call_node ? call_node->scope : NULL;
}

static Symbol *inline_find_instance_source_symbol(ASTNode *proc_def);

static Symbol *inline_find_callsite_instance_symbol(ASTNode *call_node) {
    ASTNode *callable;
    ASTNode lookup_node;
    Scope *scope;
    Symbol *symbol;
    const char *names[2];
    size_t i;

    scope = inline_find_callsite_instance_scope(call_node);
    if (!scope) return NULL;

    names[0] = "\xc2\xa7" "this";
    names[1] = "\xc2\xa7" "factory";
    for (i = 0; i < 2; i++) {
        memset(&lookup_node, 0, sizeof(lookup_node));
        lookup_node.node_string = (char *)names[i];
        lookup_node.node_string_length = strlen(names[i]);
        symbol = sym_lrsv(scope, &lookup_node);
        if (symbol && symbol->symbol_type == VARIABLE_SYMBOL) return symbol;
    }

    /* An original (not yet cloned) nested expression can carry a transient
     * expression scope which does not resolve reserved instance names.  Its
     * lexical callable remains authoritative for the same receiver owner. */
    callable = inline_enclosing_callable(call_node);
    return inline_find_instance_source_symbol(callable);
}

static ASTNode *inline_scope_callable_association(Scope *scope) {
    while (scope) {
        ASTNode *defining_node;

        defining_node = scope->defining_node;
        if (inline_node_is_callable_def(defining_node)) return defining_node;
        if (defining_node && inline_node_is_callable_def(defining_node->association)) {
            return defining_node->association;
        }

        scope = scope->parent;
    }

    return NULL;
}

static int inline_scoped_call_needs_actual_capture(ASTNode *proc_def, ASTNode *call_node) {
    ASTNode *param_list;
    ASTNode *param_arg;
    ASTNode *actual_arg;
    ASTNode *varg_arg;

    if (!proc_def || !call_node) return 0;
    if (proc_def->node_type != FACTORY && !inline_callable_is_method(proc_def)) return 0;

    param_list = ast_chld(proc_def, ARGS, 0);
    param_arg = param_list ? param_list->child : NULL;
    actual_arg = inline_call_first_user_actual(call_node);
    varg_arg = inline_find_varg_arg(proc_def);

    while (param_arg && actual_arg) {
        if (param_arg == varg_arg) {
            if (param_arg->is_ref_arg) return 0;
            return inline_sibling_list_reads_class_attribute(actual_arg);
        }

        if (inline_should_capture_scoped_actual(param_arg, actual_arg)) return 1;

        param_arg = param_arg->sibling;
        actual_arg = actual_arg->sibling;
    }

    return 0;
}

static Symbol *inline_find_instance_symbol(ASTNode *proc_def,
                                           InlineCloneState *state);

static int inline_capture_locator_method_receiver_reference(
        Context *context,
        ASTNode *instr_list,
        Scope *inline_scope,
        ASTNode *receiver,
        InlineCloneState *clone_state) {
    ASTNode *selected_value;
    ASTNode *reference_expr;
    Symbol *reference_symbol;
    ASTNode *capture_assign;
    ASTNode *capture_lhs;

    if (!context || !instr_list || !inline_scope || !receiver || !clone_state)
        return 0;
    if (!rxcp_remap_capture_locator_once(context,
                                         instr_list,
                                         inline_scope,
                                         receiver,
                                         "__inline_receiver_ref",
                                         inline_materialize_capture_clone,
                                         clone_state,
                                         &clone_state->method_receiver_copyback_locator)) {
        return 0;
    }

    selected_value = rxcp_remap_materialise_selected_value(
            context,
            inline_scope,
            &clone_state->method_receiver_copyback_locator,
            receiver,
            VAR_SYMBOL,
            1,
            0);
    if (!selected_value) return 0;
    reference_expr = rxcp_remap_create_reference_expr(context,
                                                      receiver,
                                                      selected_value);
    if (!reference_expr) return 0;
    reference_expr->scope = inline_scope;
    ast_set_value_type(0, reference_expr, TP_REFERENCE, 0, 0, 0, 0);
    ast_set_target_type(0, reference_expr, TP_REFERENCE, 0, 0, 0, 0);
    ast_set_value_reference_type(reference_expr,
                                 receiver->value_type,
                                 receiver->value_dims,
                                 receiver->value_dim_base,
                                 receiver->value_dim_elements,
                                 receiver->value_class);
    ast_set_target_reference_type(reference_expr,
                                  receiver->value_type,
                                  receiver->value_dims,
                                  receiver->value_dim_base,
                                  receiver->value_dim_elements,
                                  receiver->value_class);

    reference_symbol = inline_create_temp_symbol(context,
                                                 inline_scope,
                                                 reference_expr,
                                                 "__inline_receiver_storage",
                                                 0,
                                                 clone_state);
    if (!reference_symbol) return 0;
    sym_set_reference_type(reference_symbol,
                           receiver->value_type,
                           receiver->value_dims,
                           receiver->value_dim_base,
                           receiver->value_dim_elements,
                           receiver->value_class);

    capture_assign = rxcp_remap_create_assignment_node(context,
                                                       inline_scope,
                                                       receiver,
                                                       reference_expr);
    capture_lhs = rxcp_remap_create_symbol_node(context,
                                                inline_scope,
                                                receiver,
                                                reference_symbol,
                                                VAR_TARGET,
                                                0,
                                                1);
    if (!capture_assign || !capture_lhs) return 0;
    rxcp_remap_append_assignment_node(instr_list,
                                      capture_assign,
                                      capture_lhs,
                                      reference_expr);

    clone_state->method_receiver_source_symbol = receiver->symbolNode->symbol;
    clone_state->method_receiver_live_reference_symbol = reference_symbol;
    clone_state->method_receiver_uses_live_locator_link = 1;
    return 1;
}

static int inline_link_locator_method_receiver(Context *context,
                                               ASTNode *instr_list,
                                               Scope *inline_scope,
                                               ASTNode *proc_def,
                                               ASTNode *call_node,
                                               InlineCloneState *clone_state) {
    Symbol *this_symbol;
    ASTNode *link_target;
    ASTNode *reference_ref;
    ASTNode *link_instr;

    if (!context || !instr_list || !inline_scope || !proc_def ||
        !call_node || !clone_state ||
        !clone_state->method_receiver_live_reference_symbol) return 0;

    this_symbol = inline_find_instance_symbol(proc_def, clone_state);
    if (!this_symbol) return 0;
    this_symbol->inline_borrowed_receiver = 1;
    link_target = rxcp_remap_create_symbol_node(context,
                                                inline_scope,
                                                call_node,
                                                this_symbol,
                                                VAR_TARGET,
                                                0,
                                                1);
    reference_ref = rxcp_remap_create_symbol_node(
            context,
            inline_scope,
            call_node,
            clone_state->method_receiver_live_reference_symbol,
            VAR_SYMBOL,
            1,
            0);
    if (!link_target || !reference_ref) return 0;
    link_instr = rxcp_remap_create_assembler_instr(context,
                                                   inline_scope,
                                                   call_node,
                                                   "reflink",
                                                   link_target,
                                                   reference_ref,
                                                   NULL);
    if (!link_instr) return 0;
    add_ast(instr_list, link_instr);

    clone_state->method_receiver_local_symbol = this_symbol;
    clone_state->method_receiver_needs_copyback = 1;
    return 1;
}

/* Bind an object-valued class attribute exactly as an ordinary method call
 * does: keep the callee receiver local linked to the caller's attribute slot
 * for the whole inline body.  A full RXAS copy recursively duplicates object
 * storage and is both unnecessarily expensive and semantically wrong for
 * mutations performed through residual calls. */
static int inline_link_class_attribute_method_receiver(Context *context,
                                                       ASTNode *instr_list,
                                                       Scope *inline_scope,
                                                       ASTNode *proc_def,
                                                       ASTNode *call_node,
                                                       InlineCloneState *clone_state) {
    ASTNode *receiver;
    Symbol *attribute_symbol;
    Symbol *owner_symbol;
    Symbol *this_symbol;
    ASTNode *link_target;
    ASTNode *owner_ref;
    ASTNode *attribute_index;
    ASTNode *link_instr;
    int index;

    if (!context || !instr_list || !inline_scope || !proc_def ||
        !call_node || !clone_state) return 0;

    receiver = inline_call_receiver(call_node);
    if (!inline_is_class_attribute_receiver_copyback_target(receiver) ||
        !receiver->symbolNode) return 0;
    attribute_symbol = receiver->symbolNode->symbol;
    this_symbol = inline_find_instance_symbol(proc_def, clone_state);
    /* A nested call can live inside a previously cloned inline body.  Its AST
     * procedure is then the outer caller, but its call-site scope retains the
     * mapped §this/§factory symbol that actually owns this attribute slot. */
    owner_symbol = inline_find_callsite_instance_symbol(call_node);
    index = inline_class_attribute_register_num(attribute_symbol);
    if (!attribute_symbol || !this_symbol || !owner_symbol || index <= 0) return 0;
    this_symbol->inline_borrowed_receiver = 1;

    link_target = rxcp_remap_create_symbol_node(context,
                                                inline_scope,
                                                receiver,
                                                this_symbol,
                                                VAR_TARGET,
                                                0,
                                                1);
    owner_ref = rxcp_remap_create_symbol_node(context,
                                              inline_scope,
                                              receiver,
                                              owner_symbol,
                                              VAR_SYMBOL,
                                              1,
                                              0);
    attribute_index = rxcp_remap_create_integer_constant(context,
                                                         receiver,
                                                         index,
                                                         TP_INTEGER);
    if (!link_target || !owner_ref || !attribute_index) return 0;
    attribute_index->scope = inline_scope;

    link_instr = rxcp_remap_create_assembler_instr(context,
                                                   inline_scope,
                                                   receiver,
                                                   "attrlink",
                                                   link_target,
                                                   owner_ref,
                                                   attribute_index);
    if (!link_instr) return 0;
    add_ast(instr_list, link_instr);

    clone_state->method_receiver_source_symbol = attribute_symbol;
    clone_state->method_receiver_local_symbol = this_symbol;
    clone_state->method_receiver_needs_copyback = 1;
    clone_state->method_receiver_uses_live_attribute_link = 1;
    return 1;
}

static Symbol *inline_capture_method_receiver_for_scoped_args(Context *context,
                                                              ASTNode *instr_list,
                                                              Scope *caller_scope,
                                                              Scope *inline_scope,
                                                              ASTNode *proc_def,
                                                              ASTNode *call_node,
                                                              InlineCloneState *clone_state) {
    ASTNode *receiver;
    Symbol *temp_symbol;
    Scope *capture_lhs_scope;
    ASTNode *capture_assign;
    ASTNode *capture_lhs;
    ASTNode *capture_rhs;

    if (!context || !instr_list || !caller_scope || !inline_scope ||
        !proc_def || !call_node || !clone_state) return NULL;
    if (!inline_callable_is_method(proc_def)) return NULL;

    receiver = inline_call_receiver(call_node);
    if (!receiver) return NULL;

    if (inline_is_class_attribute_receiver_copyback_target(receiver)) {
        if (!inline_link_class_attribute_method_receiver(context,
                                                         instr_list,
                                                         inline_scope,
                                                         proc_def,
                                                         call_node,
                                                         clone_state)) {
            return NULL;
        }
        return clone_state->method_receiver_local_symbol;
    }
    if (clone_state->method_receiver_uses_live_locator_link) {
        return inline_find_instance_symbol(proc_def, clone_state);
    }

    capture_lhs_scope = caller_scope;
    if (inline_is_direct_receiver_copyback_target(receiver)) {
        temp_symbol = inline_find_instance_symbol(proc_def, clone_state);
        capture_lhs_scope = inline_scope;
    } else {
        temp_symbol = inline_create_temp_symbol(context,
                                                caller_scope,
                                                receiver,
                                                "__inline_method_receiver",
                                                0,
                                                clone_state);
    }
    if (!temp_symbol) return NULL;

    capture_assign = rxcp_remap_create_assignment_node(context, caller_scope, receiver, receiver);
    if (!capture_assign) return NULL;
    capture_assign->association = inline_scope_callable_association(caller_scope);
    capture_assign->inherit_parent_scope = 1;

    capture_lhs = rxcp_remap_create_symbol_node(context,
                                            capture_lhs_scope,
                                            receiver,
                                            temp_symbol,
                                            VAR_TARGET,
                                            0,
                                            1);
    capture_rhs = inline_clone_subtree_in_scope(context, receiver, clone_state, caller_scope);
    if (!capture_lhs || !capture_rhs) return NULL;

    rxcp_remap_append_assignment_node(instr_list, capture_assign, capture_lhs, capture_rhs);

    return temp_symbol;
}

static int inline_capture_scoped_call_actuals(Context *context,
                                              ASTNode *instr_list,
                                              Scope *inline_scope,
                                              ASTNode *proc_def,
                                              ASTNode *call_node,
                                              InlineCloneState *clone_state,
                                              Symbol **captured_receiver_out,
                                              Symbol ***captured_symbols_out,
                                              size_t *captured_count_out) {
    Scope *caller_scope;
    ASTNode *param_list;
    ASTNode *param_arg;
    ASTNode *actual_arg;
    ASTNode *varg_arg;
    Symbol **captured_symbols;
    size_t actual_count;
    size_t actual_index;
    int capture_varg_actuals;

    if (captured_receiver_out) *captured_receiver_out = NULL;
    if (captured_symbols_out) *captured_symbols_out = NULL;
    if (captured_count_out) *captured_count_out = 0;

    if (!context || !instr_list || !inline_scope || !proc_def || !call_node || !clone_state ||
        !captured_receiver_out || !captured_symbols_out || !captured_count_out) {
        return 0;
    }
    if (proc_def->node_type != FACTORY && !inline_callable_is_method(proc_def)) return 1;
    if (!inline_scoped_call_needs_actual_capture(proc_def, call_node)) return 1;

    actual_arg = inline_call_first_user_actual(call_node);
    actual_count = inline_count_siblings(actual_arg);
    if (actual_count == 0) return 1;

    caller_scope = inline_find_callsite_instance_scope(call_node);
    if (!caller_scope) caller_scope = call_node->scope ? call_node->scope : inline_scope->parent;
    if (!caller_scope) return 0;

    if (inline_callable_is_method(proc_def)) {
        *captured_receiver_out = inline_capture_method_receiver_for_scoped_args(context,
                                                                               instr_list,
                                                                               caller_scope,
                                                                               inline_scope,
                                                                               proc_def,
                                                                               call_node,
                                                                               clone_state);
        if (!*captured_receiver_out) return 0;
    }

    captured_symbols = calloc(actual_count, sizeof(Symbol *));
    if (!captured_symbols) return 0;

    param_list = ast_chld(proc_def, ARGS, 0);
    param_arg = param_list ? param_list->child : NULL;
    varg_arg = inline_find_varg_arg(proc_def);
    actual_index = 0;
    capture_varg_actuals = 0;

    while (param_arg && actual_arg) {
        ASTNode *capture_assign;
        ASTNode *capture_lhs;
        ASTNode *capture_rhs;
        Symbol *temp_symbol;

        if (param_arg == varg_arg && param_arg->is_ref_arg) break;

        if (param_arg != varg_arg && !inline_should_capture_scoped_actual(param_arg, actual_arg)) {
            param_arg = param_arg->sibling;
            actual_arg = actual_arg->sibling;
            actual_index++;
            continue;
        }
        if (param_arg == varg_arg && !capture_varg_actuals) {
            capture_varg_actuals = inline_sibling_list_reads_class_attribute(actual_arg);
        }
        if (param_arg == varg_arg &&
            (inline_is_missing_actual(actual_arg) || !capture_varg_actuals)) {
            actual_arg = actual_arg->sibling;
            actual_index++;
            continue;
        }

        temp_symbol = inline_create_temp_symbol(context,
                                                caller_scope,
                                                actual_arg,
                                                "__inline_scoped_arg",
                                                actual_index,
                                                clone_state);
        if (!temp_symbol) {
            free(captured_symbols);
            return 0;
        }

        capture_assign = rxcp_remap_create_assignment_node(context, caller_scope, actual_arg, actual_arg);
        if (!capture_assign) {
            free(captured_symbols);
            return 0;
        }
        capture_assign->association = inline_scope_callable_association(caller_scope);
        capture_assign->inherit_parent_scope = 1;

        capture_lhs = rxcp_remap_create_symbol_node(context,
                                                caller_scope,
                                                actual_arg,
                                                temp_symbol,
                                                VAR_TARGET,
                                                0,
                                                1);
        capture_rhs = inline_clone_subtree_in_scope(context, actual_arg, clone_state, caller_scope);
        if (!capture_lhs || !capture_rhs) {
            free(captured_symbols);
            return 0;
        }

        rxcp_remap_append_assignment_node(instr_list, capture_assign, capture_lhs, capture_rhs);

        captured_symbols[actual_index] = temp_symbol;
        if (param_arg != varg_arg) param_arg = param_arg->sibling;
        actual_arg = actual_arg->sibling;
        actual_index++;
    }

    *captured_symbols_out = captured_symbols;
    *captured_count_out = actual_count;
    return 1;
}

static int inline_capture_varg_captured_actuals(Context *context,
                                                ASTNode *instr_list,
                                                Scope *inline_scope,
                                                ASTNode *varg_arg,
                                                ASTNode *actual_arg,
                                                InlineCloneState *state,
                                                Symbol **captured_symbols,
                                                size_t captured_count,
                                                size_t first_actual_index) {
    ASTNode *varg_type;
    ASTNode *source_template;
    size_t child_index;

    if (!context || !instr_list || !inline_scope || !varg_arg || !state) return 0;

    varg_type = inline_formal_default(varg_arg);
    source_template = varg_type ? varg_type : varg_arg;

    if (!actual_arg) {
        state->varg_symbols = NULL;
        state->varg_count = 0;
        return inline_initialise_varg_array(context, instr_list, inline_scope, varg_arg, source_template, state);
    }

    source_template = varg_type ? varg_type : actual_arg;
    state->varg_count = inline_count_siblings(actual_arg);
    state->varg_symbols = calloc(state->varg_count, sizeof(Symbol *));
    if (!state->varg_symbols) return 0;

    child_index = 0;
    while (actual_arg) {
        Symbol *captured_symbol;

        if (actual_arg->node_type == NOVAL) return 0;
        if (first_actual_index + child_index >= captured_count) return 0;

        captured_symbol = captured_symbols ? captured_symbols[first_actual_index + child_index] : NULL;
        if (!captured_symbol) return 0;

        state->varg_symbols[child_index] = captured_symbol;
        child_index++;
        actual_arg = actual_arg->sibling;
    }

    return inline_initialise_varg_array(context, instr_list, inline_scope, varg_arg, source_template, state);
}

static int inline_varg_actuals_are_captured(Symbol **captured_symbols,
                                            size_t captured_count,
                                            size_t first_actual_index,
                                            ASTNode *actual_arg) {
    size_t actual_index;

    if (!captured_symbols || !actual_arg) return 0;

    actual_index = first_actual_index;
    while (actual_arg) {
        if (actual_arg->node_type == NOVAL) return 0;
        if (actual_index >= captured_count || !captured_symbols[actual_index]) return 0;
        actual_arg = actual_arg->sibling;
        actual_index++;
    }

    return 1;
}

static ASTNode *inline_find_varg_arg(ASTNode *proc_def) {
    ASTNode *args;
    ASTNode *arg;

    if (!proc_def) return NULL;

    args = ast_chld(proc_def, ARGS, 0);
    arg = args ? args->child : NULL;
    while (arg) {
        if (arg->is_varg) return arg;
        arg = arg->sibling;
    }

    return NULL;
}

static int inline_call_arity_matches(ASTNode *call_node, Symbol *proc_sym, size_t *varg_count_out) {
    size_t actual_count;

    if (varg_count_out) *varg_count_out = 0;
    if (!call_node || !proc_sym) return 0;

    actual_count = inline_count_siblings(inline_call_first_user_actual(call_node));
    if (actual_count < proc_sym->fixed_args) return 0;
    if (!proc_sym->has_vargs && actual_count != proc_sym->fixed_args) return 0;

    if (varg_count_out && actual_count >= proc_sym->fixed_args) {
        *varg_count_out = actual_count - proc_sym->fixed_args;
    }

    return 1;
}

static ASTNode *inline_formal_for_actual_index(ASTNode *proc_def, size_t actual_index) {
    ASTNode *args;
    ASTNode *arg;
    size_t formal_index;

    if (!proc_def) return NULL;

    args = ast_chld(proc_def, ARGS, 0);
    arg = args ? args->child : NULL;
    formal_index = 0;
    while (arg) {
        if (arg->is_varg || formal_index == actual_index) return arg;
        arg = arg->sibling;
        formal_index++;
    }
    return NULL;
}

/* The established call path has observable entry-order semantics when one
 * caller variable is supplied to both a by-value and an `arg expose` formal.
 * Until the inline binder models those semantics explicitly, retain the call
 * rather than choosing a different snapshot point. */
static int inline_call_has_mixed_value_ref_actual_alias(ASTNode *proc_def,
                                                        ASTNode *call_node) {
    ASTNode *outer_actual;
    size_t outer_index;

    if (!proc_def || !call_node) return 1;

    outer_actual = inline_call_first_user_actual(call_node);
    outer_index = 0;
    while (outer_actual) {
        ASTNode *outer_formal;
        ASTNode *inner_actual;
        Symbol *outer_symbol;
        size_t inner_index;

        outer_formal = inline_formal_for_actual_index(proc_def, outer_index);
        if (!outer_formal) return 1;
        if (inline_is_missing_actual(outer_actual) ||
            !inline_is_supported_ref_actual(outer_actual)) {
            outer_actual = outer_actual->sibling;
            outer_index++;
            continue;
        }

        outer_symbol = outer_actual->symbolNode->symbol;
        inner_actual = outer_actual->sibling;
        inner_index = outer_index + 1;
        while (inner_actual) {
            ASTNode *inner_formal;

            inner_formal = inline_formal_for_actual_index(proc_def, inner_index);
            if (!inner_formal) return 1;
            if (!inline_is_missing_actual(inner_actual) &&
                inline_is_supported_ref_actual(inner_actual) &&
                inner_actual->symbolNode->symbol == outer_symbol &&
                outer_formal->is_ref_arg != inner_formal->is_ref_arg) {
                return 1;
            }
            inner_actual = inner_actual->sibling;
            inner_index++;
        }

        outer_actual = outer_actual->sibling;
        outer_index++;
    }
    return 0;
}

static int inline_varg_index_from_node(ASTNode *node, size_t *index_out) {
    int value;

    if (index_out) *index_out = 0;
    if (!node) return 0;

    switch (node->node_type) {
        case INTEGER:
        case CONSTANT:
            break;

        default:
            return 0;
    }

    value = node_to_integer(node);
    if (value < 1) return 0;

    if (index_out) *index_out = (size_t)value;
    return 1;
}

static walker_result inline_varg_usage_walker(walker_direction direction, ASTNode *node, void *payload) {
    InlinableCheck *check;
    size_t index;

    check = (InlinableCheck *)payload;
    if (!check || direction == in) return result_normal;

    if (node->node_type == OP_ARG_VALUE) {
        if (!node->child) {
            check->has_unsupported_varg_access = 1;
            return result_normal;
        }

        if (inline_varg_index_from_node(node->child, &index)) {
            if (index > check->max_required_varg_index) check->max_required_varg_index = index;
        } else {
            check->has_unsupported_varg_access = 1;
        }
    } else if (node->node_type == OP_ARG_IX_EXISTS) {
        if (!node->child) {
            check->has_unsupported_varg_access = 1;
        } else if (!inline_varg_index_from_node(node->child, &index)) {
            check->has_unsupported_varg_access = 1;
        }
    }

    return result_normal;
}

static int inline_analyse_varg_usage(ASTNode *proc_def, int *unsupported_out, size_t *max_required_index_out) {
    InlinableCheck check;
    ASTNode *varg_arg;

    if (unsupported_out) *unsupported_out = 0;
    if (max_required_index_out) *max_required_index_out = 0;
    if (!proc_def) return 0;

    memset(&check, 0, sizeof(check));
    varg_arg = inline_find_varg_arg(proc_def);
    check.ref_varg_mode = varg_arg && varg_arg->is_ref_arg;
    ast_wlkr(proc_def, inline_varg_usage_walker, &check);

    if (unsupported_out) *unsupported_out = check.has_unsupported_varg_access;
    if (max_required_index_out) *max_required_index_out = check.max_required_varg_index;

    return 1;
}

static ASTNode *inline_clone_ref_actual(Context *context,
                                        ASTNode *formal_node,
                                        Scope *current_scope,
                                        InlineRefActualEntry *ref_entry,
                                        InlineCloneState *state) {
    ASTNode *replacement;
    ASTNode *formal_child;

    if (!context || !formal_node || !current_scope || !ref_entry || !ref_entry->locator.source_node) return NULL;

    replacement = rxcp_remap_materialise_selected_value(context,
                                                        current_scope,
                                                        &ref_entry->locator,
                                                        formal_node,
                                                        formal_node->node_type,
                                                        formal_node->symbolNode ? formal_node->symbolNode->readUsage : 0,
                                                        formal_node->symbolNode ? formal_node->symbolNode->writeUsage : 0);
    if (!replacement) return NULL;

    formal_child = formal_node->child;
    while (formal_child) {
        ASTNode *cloned_child;

        cloned_child = inline_clone_subtree_in_scope(context, formal_child, state, current_scope);
        if (!cloned_child) return NULL;

        add_ast(replacement, cloned_child);
        formal_child = formal_child->sibling;
    }

    rxcp_remap_copy_node_semantics(replacement, formal_node);
    return replacement;
}

static ASTNode *inline_clone_ref_varg_actual(Context *context,
                                             ASTNode *source_node,
                                             Scope *current_scope,
                                             InlineRefActualEntry *ref_entry,
                                             InlineCloneState *state) {
    ASTNode *replacement;

    if (!context || !source_node || !current_scope || !ref_entry || !ref_entry->locator.source_node) return NULL;

    replacement = rxcp_remap_materialise_selected_value(context,
                                                        current_scope,
                                                        &ref_entry->locator,
                                                        source_node,
                                                        ref_entry->locator.source_node->node_type,
                                                        1,
                                                        0);
    if (!replacement) return NULL;
    /* Mark forwarded `.ref` vararg actuals so later call-site checks can keep
     * them as normal calls rather than recursively inlining aliasing through a
     * synthetic locator model. */
    replacement->is_varg = 1;
    replacement->is_compiler_added = 1;
    return replacement;
}

static int inline_capture_ref_entry(Context *context,
                                    ASTNode *instr_list,
                                    Scope *inline_scope,
                                    ASTNode *actual_arg,
                                    InlineCloneState *state,
                                    InlineRefActualEntry *entry,
                                    const char *prefix) {
    Symbol *formal_symbol;

    if (!context || !instr_list || !inline_scope || !actual_arg || !state || !entry || !prefix) return 0;
    if (!inline_is_supported_ref_actual(actual_arg)) return 0;

    formal_symbol = entry->formal_symbol;
    memset(entry, 0, sizeof(*entry));
    entry->formal_symbol = formal_symbol;

    return rxcp_remap_capture_locator_once(context,
                                           instr_list,
                                           inline_scope,
                                           actual_arg,
                                           prefix,
                                           inline_materialize_capture_clone,
                                           state,
                                           &entry->locator);
}

static int inline_prepare_method_receiver_copyback(Context *context,
                                                   ASTNode *instr_list,
                                                   Scope *inline_scope,
                                                   ASTNode *proc_def,
                                                   ASTNode *call_node,
                                                   InlineCloneState *clone_state) {
    ASTNode *receiver;

    if (!context || !instr_list || !inline_scope || !proc_def || !call_node || !clone_state) return 0;
    if (!inline_callable_is_method(proc_def)) return 1;

    receiver = inline_call_receiver(call_node);
    if (!receiver) return 0;
    if (inline_is_locator_receiver_copyback_target(receiver)) {
        return inline_capture_locator_method_receiver_reference(context,
                                                                instr_list,
                                                                inline_scope,
                                                                receiver,
                                                                clone_state);
    }
    if (!inline_method_writes_class_attribute(proc_def)) return 1;
    if (inline_is_direct_receiver_copyback_target(receiver) ||
        inline_is_class_attribute_receiver_copyback_target(receiver)) return 1;
    return 0;
}

static int inline_symbol_has_generated_storage_scope(Symbol *symbol);

static int inline_register_ref_actual(Context *context,
                                      ASTNode *instr_list,
                                      Scope *inline_scope,
                                      ASTNode *formal_target,
                                      ASTNode *actual_arg,
                                      InlineCloneState *state) {
    InlineRefActualEntry *new_entries;
    InlineRefActualEntry *entry;
    if (!context || !instr_list || !inline_scope || !formal_target || !actual_arg || !state) return 0;
    if (!formal_target->symbolNode || !formal_target->symbolNode->symbol) return 0;
    if (actual_arg->is_varg && actual_arg->is_compiler_added) return 0;
    if (!inline_is_supported_ref_actual(actual_arg)) return 0;

    entry = inline_find_ref_actual(state, formal_target->symbolNode->symbol);
    if (entry) return 1;

    new_entries = realloc(state->ref_entries, sizeof(InlineRefActualEntry) * (state->ref_count + 1));
    if (!new_entries) return 0;

    state->ref_entries = new_entries;
    entry = &state->ref_entries[state->ref_count];
    entry->formal_symbol = formal_target->symbolNode->symbol;
    if (!inline_capture_ref_entry(context,
                                  instr_list,
                                  inline_scope,
                                  actual_arg,
                                  state,
                                  entry,
                                  "__inline_ref")) {
        return 0;
    }

    state->ref_count++;
    if (entry->locator.captured_count == 0 &&
        entry->locator.source_node &&
        entry->locator.source_node->node_type == VAR_SYMBOL &&
        !entry->locator.source_node->child &&
        entry->locator.source_node->symbolNode) {
        Symbol *actual_sym = entry->locator.source_node->symbolNode->symbol;
        Symbol *mapped_formal = inline_find_mapped_symbol(state, entry->formal_symbol);
        if (actual_sym && actual_sym->inline_value_alias &&
            !actual_sym->inline_borrowed_receiver) {
            actual_sym = actual_sym->inline_value_alias;
        }
        if (actual_sym && actual_sym->symbol_type == VARIABLE_SYMBOL &&
            actual_sym->type == TP_OBJECT && actual_sym->value_dims == 0 &&
            !actual_sym->is_ref_arg && !inline_symbol_is_class_attribute(actual_sym) &&
            (actual_sym->is_this ||
             (!inline_symbol_has_generated_storage_scope(actual_sym) &&
              !actual_sym->inline_value_alias))) {
            size_t si;
            for (si = 0; si < state->symbol_count; si++) {
                Symbol *mapped = state->symbol_entries[si].new_symbol;
                if (mapped && mapped != actual_sym &&
                    (mapped->inline_value_alias == entry->formal_symbol ||
                     (mapped_formal && mapped->inline_value_alias == mapped_formal))) {
                    mapped->inline_value_alias = actual_sym;
                }
            }
        }
    }
    return 1;
}

static int inline_capture_varg_actuals(Context *context,
                                       ASTNode *instr_list,
                                       Scope *inline_scope,
                                       ASTNode *varg_arg,
                                       ASTNode *actual_arg,
                                       InlineCloneState *state) {
    ASTNode *varg_type;
    ASTNode *source_template;
    size_t child_index;

    if (!context || !instr_list || !inline_scope || !varg_arg || !state) return 0;

    varg_type = inline_formal_default(varg_arg);
    source_template = varg_type ? varg_type : varg_arg;

    if (!actual_arg) {
        state->varg_symbols = NULL;
        state->varg_count = 0;
        return inline_initialise_varg_array(context, instr_list, inline_scope, varg_arg, source_template, state);
    }

    source_template = varg_type ? varg_type : actual_arg;
    state->varg_count = inline_count_siblings(actual_arg);
    state->varg_symbols = calloc(state->varg_count, sizeof(Symbol *));
    if (!state->varg_symbols) return 0;

    child_index = 0;
    while (actual_arg) {
        Symbol *temp_symbol;
        ASTNode *capture_assign;
        ASTNode *capture_lhs;
        ASTNode *capture_rhs;

        if (actual_arg->node_type == NOVAL) return 0;

        temp_symbol = inline_create_temp_symbol(context,
                                                inline_scope,
                                                varg_type ? varg_type : actual_arg,
                                                "__inline_varg",
                                                child_index,
                                                state);
        if (!temp_symbol) return 0;

        capture_assign = rxcp_remap_create_assignment_node(context, inline_scope, actual_arg, actual_arg);
        if (!capture_assign) return 0;
        capture_assign->value_type = temp_symbol->type;
        capture_assign->target_type = temp_symbol->type;

        capture_lhs = rxcp_remap_create_symbol_node(context,
                                                inline_scope,
                                                actual_arg,
                                                temp_symbol,
                                                VAR_TARGET,
                                                0,
                                                1);
        capture_rhs = inline_clone_subtree(context, actual_arg, state);
        if (!capture_lhs || !capture_rhs) return 0;

        rxcp_remap_append_assignment_node(instr_list, capture_assign, capture_lhs, capture_rhs);

        state->varg_symbols[child_index] = temp_symbol;
        child_index++;
        actual_arg = actual_arg->sibling;
    }

    return inline_initialise_varg_array(context, instr_list, inline_scope, varg_arg, source_template, state);
}

static int inline_capture_ref_varg_actuals(Context *context,
                                           ASTNode *instr_list,
                                           Scope *inline_scope,
                                           ASTNode *actual_arg,
                                           InlineCloneState *state) {
    size_t child_index;

    if (!context || !instr_list || !inline_scope || !state) return 0;

    if (!actual_arg) {
        state->varg_count = 0;
        state->varg_ref_entries = NULL;
        return 1;
    }

    state->varg_count = inline_count_siblings(actual_arg);
    state->varg_ref_entries = calloc(state->varg_count, sizeof(InlineRefActualEntry));
    if (!state->varg_ref_entries) return 0;

    child_index = 0;
    while (actual_arg) {
        if (actual_arg->node_type == NOVAL) return 0;
        if (actual_arg->symbolNode) actual_arg->symbolNode->writeUsage = 1;
        if (!inline_capture_ref_entry(context,
                                      instr_list,
                                      inline_scope,
                                      actual_arg,
                                      state,
                                      &state->varg_ref_entries[child_index],
                                      "__inline_ref_varg")) {
            return 0;
        }
        child_index++;
        actual_arg = actual_arg->sibling;
    }

    return 1;
}

static Symbol *inline_create_varg_array_symbol(Context *context,
                                               Scope *inline_scope,
                                               ASTNode *template_node,
                                               ASTNode *source_node,
                                               size_t count) {
    Symbol *array_symbol;
    int *old_base;
    int *old_elements;
    int old_dims;
    int new_dims;
    int i;
    char temp_name[80];

    if (!context || !inline_scope || !source_node) return NULL;

    snprintf(temp_name, sizeof(temp_name), "__inline_varg_array_%d", source_node->node_number);
    array_symbol = sym_fn(inline_scope, temp_name, strlen(temp_name));
    if (!array_symbol) return NULL;

    array_symbol->symbol_type = VARIABLE_SYMBOL;
    array_symbol->status = SYM_STATUS_LOCAL_VAR;
    array_symbol->register_num = UNSET_REGISTER;
    array_symbol->register_type = 'r';
    array_symbol->meta_emitted = 0;
    array_symbol->init_emitted = 0;
    array_symbol->needs_default_initiation = 1;

    if (!rxcp_remap_copy_node_value_shape_to_symbol(array_symbol, template_node ? template_node : source_node)) return NULL;

    old_base = array_symbol->dim_base;
    old_elements = array_symbol->dim_elements;
    old_dims = array_symbol->value_dims;
    new_dims = old_dims + 1;

    array_symbol->dim_base = calloc((size_t)new_dims, sizeof(int));
    array_symbol->dim_elements = calloc((size_t)new_dims, sizeof(int));
    if (!array_symbol->dim_base || !array_symbol->dim_elements) return NULL;

    array_symbol->value_dims = new_dims;
    array_symbol->dim_base[0] = 1;
    array_symbol->dim_elements[0] = (int)(count > 0 ? count : 1);

    for (i = 0; i < old_dims; i++) {
        array_symbol->dim_base[i + 1] = old_base ? old_base[i] : 1;
        array_symbol->dim_elements[i + 1] = old_elements ? old_elements[i] : 1;
    }

    free(old_base);
    free(old_elements);

    return array_symbol;
}

static ASTNode *inline_create_varg_array_slot(Context *context,
                                              Scope *scope,
                                              ASTNode *source_node,
                                              Symbol *array_symbol,
                                              ASTNode *index_node,
                                              NodeType node_type,
                                              ValueType element_type,
                                              int element_dims,
                                              int *element_base,
                                              int *element_elements,
                                              char *element_class) {
    ASTNode *slot_node;

    if (!context || !scope || !source_node || !array_symbol || !index_node) return NULL;

    slot_node = rxcp_remap_create_symbol_node(context, scope, source_node, array_symbol, node_type, 1, node_type == VAR_TARGET ? 1 : 0);
    if (!slot_node) return NULL;

    add_ast(slot_node, index_node);
    ast_set_value_type(0, slot_node, element_type, element_dims, element_base, element_elements, element_class);
    ast_set_target_type(0, slot_node, element_type, element_dims, element_base, element_elements, element_class);

    return slot_node;
}

static int inline_initialise_varg_array(Context *context,
                                        ASTNode *instr_list,
                                        Scope *inline_scope,
                                        ASTNode *varg_arg,
                                        ASTNode *source_node,
                                        InlineCloneState *state) {
    ASTNode *template_node;
    size_t i;

    if (!context || !instr_list || !inline_scope || !source_node || !state) return 0;
    if (state->varg_array_symbol) return 1;

    template_node = inline_formal_default(varg_arg);
    if (!template_node) template_node = source_node;

    state->varg_array_symbol = inline_create_varg_array_symbol(context,
                                                               inline_scope,
                                                               template_node,
                                                               source_node,
                                                               state->varg_count);
    if (!state->varg_array_symbol) return 0;

    for (i = 0; i < state->varg_count; i++) {
        ASTNode *assign_node;
        ASTNode *lhs;
        ASTNode *rhs;
        ASTNode *index_node;

        if (!state->varg_symbols || !state->varg_symbols[i]) return 0;

        assign_node = rxcp_remap_create_assignment_node(context, inline_scope, source_node, source_node);
        if (!assign_node) return 0;
        assign_node->value_type = state->varg_symbols[i]->type;
        assign_node->target_type = state->varg_symbols[i]->type;

        index_node = rxcp_remap_create_integer_constant(context, source_node, (int)(i + 1), TP_INTEGER);
        rhs = rxcp_remap_create_symbol_node(context,
                                        inline_scope,
                                        source_node,
                                        state->varg_symbols[i],
                                        VAR_SYMBOL,
                                        1,
                                        0);
        if (!index_node || !rhs) return 0;
        index_node->scope = inline_scope;

        lhs = inline_create_varg_array_slot(context,
                                            inline_scope,
                                            source_node,
                                            state->varg_array_symbol,
                                            index_node,
                                            VAR_TARGET,
                                            state->varg_symbols[i]->type,
                                            state->varg_symbols[i]->value_dims,
                                            state->varg_symbols[i]->dim_base,
                                            state->varg_symbols[i]->dim_elements,
                                            state->varg_symbols[i]->value_class);
        if (!lhs) return 0;

        rxcp_remap_append_assignment_node(instr_list, assign_node, lhs, rhs);
    }

    return 1;
}

static Symbol *inline_find_instance_source_symbol(ASTNode *proc_def) {
    ASTNode lookup_node;
    Symbol *symbol;
    const char *names[2];
    size_t name_count;
    size_t i;

    if (!proc_def || !proc_def->scope) return NULL;

    if (proc_def->node_type == METHOD) {
        names[0] = "\xc2\xa7" "this";
        name_count = 1;
    } else if (proc_def->node_type == FACTORY) {
        names[0] = "\xc2\xa7" "factory";
        name_count = 1;
    } else if (proc_def->node_type == PROCEDURE) {
        /* Binary procedure records do not encode METHOD/FACTORY as a node
         * kind.  Their direct reserved instance symbol is the independently
         * reconstructed declaration evidence. */
        names[0] = "\xc2\xa7" "this";
        names[1] = "\xc2\xa7" "factory";
        name_count = 2;
    } else {
        return NULL;
    }

    for (i = 0; i < name_count; i++) {
        memset(&lookup_node, 0, sizeof(lookup_node));
        lookup_node.node_string = (char *)names[i];
        lookup_node.node_string_length = strlen(names[i]);
        symbol = sym_lrsv(proc_def->scope, &lookup_node);
        if (symbol && symbol->scope == proc_def->scope) return symbol;
    }

    return NULL;
}

static int inline_callable_is_method(ASTNode *proc_def) {
    Symbol *instance;
    Symbol *callable_symbol;

    if (!proc_def) return 0;
    if (proc_def->node_type == METHOD) return 1;
    if (proc_def->node_type != PROCEDURE) return 0;

    instance = inline_find_instance_source_symbol(proc_def);
    if (instance && instance->name &&
        strcmp(instance->name, "\xc2\xa7" "this") == 0) return 1;

    /* A binary callable record is reconstructed as PROCEDURE even when its
     * independently parsed declaration scope is a class member.  Factories
     * retain their reserved callable name; every other callable directly
     * owned by that class scope is a method. */
    callable_symbol = proc_def->symbolNode ? proc_def->symbolNode->symbol : NULL;
    return proc_def->scope && proc_def->scope->parent &&
           proc_def->scope->parent->type == SCOPE_CLASS &&
           (!callable_symbol || !callable_symbol->name ||
            strcmp(callable_symbol->name, "\xc2\xa7" "factory") != 0);
}

static Symbol *inline_find_instance_symbol(ASTNode *proc_def,
                                           InlineCloneState *state) {
    Symbol *old_symbol;
    Symbol *new_symbol;

    if (!state) return NULL;

    old_symbol = inline_find_instance_source_symbol(proc_def);
    if (!old_symbol) return NULL;

    new_symbol = inline_find_mapped_symbol(state, old_symbol);
    if (!new_symbol) return NULL;

    return new_symbol;
}

static int inline_symbol_has_generated_storage_scope(Symbol *symbol) {
    Scope *scope;

    if (!symbol) return 1;
    for (scope = symbol->scope; scope; scope = scope->parent) {
        if (scope->type != SCOPE_PROCEDURE) continue;
        if (!scope->name) return 1;
        if (strncmp(scope->name, "__inline", 8) == 0 ||
            strncmp(scope->name, "__rxtrace", 9) == 0) return 1;
    }
    return 0;
}

/* C1b-R1 / LB-COPY-01 shape proof for multi-return read-only §this sharing.
 * A guard predicate may read at most one non-reference scalar or 1D scalar-array
 * receiver attribute when it is the condition of a top-level IF whose body is
 * an immediate scalar return.  The clone builder detaches each guard condition
 * into a statement-complete scalar snapshot before the branch so no receiver
 * link remains live across any early LEAVE_WITH exit. */
static int inline_type_is_detached_guard_scalar(ValueType type) {
    return type == TP_BOOLEAN || type == TP_INTEGER || type == TP_FLOAT ||
           type == TP_DECIMAL || type == TP_STRING;
}

static int inline_receiver_guard_condition_walk(ASTNode *node,
                                                size_t *attribute_reads);

static int inline_receiver_guard_scalar_return(ASTNode *node) {
    ASTNode *value;
    size_t return_attr_reads = 0;

    if (!node || node->node_type != RETURN || node->sibling ||
        !inline_type_is_detached_guard_scalar(node->value_type) ||
        node->value_dims != 0) {
        return 0;
    }

    value = node->child;
    if (!value || value->sibling || value->value_dims != 0 ||
        !inline_type_is_detached_guard_scalar(value->value_type)) {
        return 0;
    }
    return inline_receiver_guard_condition_walk(value, &return_attr_reads) &&
           return_attr_reads <= 1;
}

static int inline_receiver_guard_condition_walk(ASTNode *node,
                                                size_t *attribute_reads) {
    ASTNode *child;
    Symbol *symbol;

    if (!node || !attribute_reads) return 0;

    switch (node->node_type) {
        case FUNCTION:
        case MEMBER_CALL:
        case FACTORY_CALL:
        case CALL:
        case INTRINSIC:
        case ASSEMBLER:
        case DO:
        case REPEAT:
        case WHILE:
        case UNTIL:
        case FOR:
        case SELECT:
        case SWITCH:
        case WHEN:
        case OTHERWISE:
        case SIGNAL_BLOCK:
        case SIGNAL_HANDLER:
        case LEVELC_SIGNAL:
        case BLOCK_EXPR:
        case VAR_REFERENCE:
            return 0;
        default:
            break;
    }

    symbol = node->symbolNode ? node->symbolNode->symbol : NULL;
    if (node->value_type == TP_REFERENCE || node->target_type == TP_REFERENCE ||
        (symbol && (symbol->type == TP_REFERENCE || symbol->is_ref_arg ||
                    symbol->has_reference_target))) {
        return 0;
    }

    if (symbol && inline_symbol_is_class_attribute(symbol)) {
        ASTNode *index;

        if (node->node_type != VAR_SYMBOL ||
            !node->symbolNode->readUsage || node->symbolNode->writeUsage ||
            !inline_type_is_detached_guard_scalar(node->value_type) || node->value_dims != 0 ||
            !inline_type_is_detached_guard_scalar(symbol->type) ||
            (symbol->value_dims != 0 && symbol->value_dims != 1)) {
            return 0;
        }
        if (symbol->value_dims == 1) {
            index = node->child;
            if (!index || index->sibling || index->value_dims != 0 ||
                index->value_type != TP_INTEGER) {
                return 0;
            }
        } else if (node->child) {
            return 0;
        }
        (*attribute_reads)++;
    }

    for (child = node->child; child; child = child->sibling) {
        if (!inline_receiver_guard_condition_walk(child, attribute_reads)) return 0;
    }
    return 1;
}

static int inline_receiver_guard_if_shape(ASTNode *node) {
    ASTNode *condition;
    ASTNode *then_statement;
    size_t attribute_reads;

    if (!node || node->node_type != IF) return 0;
    condition = node->child;
    then_statement = condition ? condition->sibling : NULL;
    if (!condition || !then_statement || then_statement->sibling ||
        condition->value_type != TP_BOOLEAN || condition->value_dims != 0 ||
        !inline_receiver_guard_scalar_return(then_statement)) {
        return 0;
    }

    attribute_reads = 0;
    return inline_receiver_guard_condition_walk(condition, &attribute_reads) &&
           attribute_reads <= 1;
}

static int inline_receiver_guard_args_are_scalar_values(ASTNode *proc_def) {
    ASTNode *args;
    ASTNode *arg;

    args = proc_def ? ast_chld(proc_def, ARGS, 0) : NULL;
    if (!args) return 0;

    for (arg = args->child; arg; arg = arg->sibling) {
        ASTNode *formal;
        Symbol *symbol;

        formal = inline_formal_target(arg);
        symbol = formal && formal->symbolNode ? formal->symbolNode->symbol : NULL;
        if (!formal || !symbol || arg->is_ref_arg || arg->is_opt_arg || arg->is_varg ||
            formal->value_dims != 0 || formal->value_type == TP_UNKNOWN ||
            formal->value_type == TP_OBJECT || formal->value_type == TP_REFERENCE ||
            symbol->is_ref_arg || symbol->has_reference_target) {
            return 0;
        }
    }
    return 1;
}

static int inline_subtree_contains_local_signal(ASTNode *node,
                                                ASTNode *root_callable) {
    ASTNode *child;

    if (!node) return 0;
    if (node != root_callable && inline_node_is_callable_def(node)) return 0;
    if (node->node_type == SIGNAL_BLOCK || node->node_type == SIGNAL_HANDLER ||
        node->node_type == LEVELC_SIGNAL ||
        node->node_type == FRAME_HANDLER_ON ||
        node->node_type == FRAME_HANDLER_OFF) {
        return 1;
    }
    for (child = node->child; child; child = child->sibling) {
        if (inline_subtree_contains_local_signal(child, root_callable)) return 1;
    }
    return 0;
}

static int inline_receiver_guard_template_shape(ASTNode *proc_def,
                                                size_t *guard_count_out) {
    ASTNode *instrs;
    ASTNode *statement;
    size_t guard_count;

    if (guard_count_out) *guard_count_out = 0;
    if (!proc_def || !inline_callable_is_method(proc_def) ||
        !inline_type_is_detached_guard_scalar(proc_def->value_type) ||
        proc_def->value_dims != 0 ||
        !inline_receiver_guard_args_are_scalar_values(proc_def)) {
        return 0;
    }

    instrs = ast_chld(proc_def, INSTRUCTIONS, 0);
    if (!instrs || inline_subtree_contains_local_signal(instrs, proc_def)) return 0;

    guard_count = 0;
    statement = instrs->child;
    while (statement && statement->sibling) {
        if (!inline_receiver_guard_if_shape(statement)) return 0;
        guard_count++;
        statement = statement->sibling;
    }
    if (guard_count == 0 || !inline_receiver_guard_scalar_return(statement)) return 0;

    if (guard_count_out) *guard_count_out = guard_count;
    return 1;
}

static int inline_method_receiver_has_detached_guard_shape(
        ASTNode *proc_def,
        ASTNode *call_node,
        const InlineCallableSummary *summary,
        size_t *guard_count_out) {
    ASTNode *caller;
    ASTNode *caller_instrs;
    size_t guard_count;

    if (guard_count_out) *guard_count_out = 0;
    if (!proc_def || !call_node || !summary ||
        !inline_type_is_detached_guard_scalar(proc_def->value_type) ||
        proc_def->value_dims != 0 ||
        summary->result_type != proc_def->value_type || summary->result_dims != 0 ||
        !(summary->result_flags & RXCP_INLINE_RESULT_MULTIPLE) ||
        !(summary->result_flags & RXCP_INLINE_RESULT_EXACT_SCALAR) ||
        (summary->result_flags & (RXCP_INLINE_RESULT_FALLTHROUGH |
                                  RXCP_INLINE_RESULT_AGGREGATE |
                                  RXCP_INLINE_RESULT_REFERENCE)) ||
        (summary->control_flags & RXCP_INLINE_CONTROL_RECEIVER_ATTRIBUTE_WRITE) ||
        summary->assignments != 0 || summary->calls != 0 ||
        summary->inline_temp_definitions != 0 ||
        !inline_receiver_guard_template_shape(proc_def, &guard_count)) {
        return 0;
    }
    if (summary->branches != guard_count) return 0;

    caller = ast_proc(call_node);
    caller_instrs = caller ? ast_chld(caller, INSTRUCTIONS, 0) : NULL;
    if (!caller || !caller_instrs ||
        inline_subtree_contains_local_signal(caller_instrs, caller)) {
        return 0;
    }

    if (guard_count_out) *guard_count_out = guard_count;
    return 1;
}

/* A multi-return nested receiver that is call-free and never reads or writes
 * a receiver attribute cannot create a receiver-owned link, so it needs
 * neither a private receiver nor detached per-exit cleanup. */
static int inline_method_receiver_is_unused(
        ASTNode *proc_def,
        const InlineCallableSummary *summary) {
    ASTNode *instrs;

    if (!proc_def || !summary || summary->calls != 0 ||
        (summary->control_flags & RXCP_INLINE_CONTROL_RECEIVER_ATTRIBUTE_WRITE)) {
        return 0;
    }

    instrs = ast_chld(proc_def, INSTRUCTIONS, 0);
    return instrs && !inline_subtree_reads_class_attribute(instrs);
}

/* A real Rexx method call binds the caller's receiver value pointer directly
 * as a1.  Once an I6 summary reconstructed from the validated method body
 * proves that this is the method receiver, a direct object symbol can use the
 * identical storage in the inline instance.  This also applies to an enclosing
 * method's direct §this whenever the reconstructed result proof has at most
 * one explicit return: its a1 mapping, or its already-proved inline alias, is
 * the same receiver storage across arbitrary internal branches and calls, and
 * the single-exit/fallthrough rewrite keeps receiver-owned link cleanup on one
 * path.  Three bounded production proofs extend that path: an attribute-free
 * unused receiver, the detached Boolean guard above, and an already-isolated
 * by-value object formal.  The established ordinary direct-object path does
 * not need this nested-§this exit restriction.  Computed and class-attribute
 * receivers still need their existing evaluate-once locator/copyback path. */
static int inline_method_receiver_can_share_actual(ASTNode *proc_def,
                                                   ASTNode *receiver,
                                                   Symbol **storage_out,
                                                   size_t *detached_guard_count_out) {
    Symbol *proc_symbol;
    Symbol *receiver_symbol;
    const InlineCallableSummary *summary;
    size_t detached_guard_count;

    if (storage_out) *storage_out = NULL;
    if (detached_guard_count_out) *detached_guard_count_out = 0;

    if (!proc_def || !inline_callable_is_method(proc_def) ||
        !inline_is_direct_receiver_copyback_target(receiver) ||
        receiver->node_type != VAR_SYMBOL || inline_node_has_array_shape(receiver) ||
        receiver->value_type != TP_OBJECT || !receiver->symbolNode) {
        return 0;
    }

    proc_symbol = proc_def->symbolNode ? proc_def->symbolNode->symbol : NULL;
    receiver_symbol = receiver->symbolNode->symbol;
    summary = proc_symbol ? proc_symbol->inline_summary : NULL;
    if (!receiver_symbol || receiver_symbol->symbol_type != VARIABLE_SYMBOL ||
        receiver_symbol->type != TP_OBJECT || receiver_symbol->value_dims != 0 ||
        receiver_symbol->is_ref_arg ||
        (!receiver_symbol->is_this &&
         (inline_symbol_has_generated_storage_scope(receiver_symbol) ||
          receiver_symbol->inline_value_alias)) ||
        receiver->flow_substitute_symbol ||
        !summary || summary->schema_version != RXCP_INLINE_CALLABLE_SUMMARY_SCHEMA ||
        !(summary->control_flags & RXCP_INLINE_CONTROL_METHOD_RECEIVER)) {
        return 0;
    }

    detached_guard_count = 0;
    if (receiver_symbol->is_this &&
        (summary->result_flags & RXCP_INLINE_RESULT_MULTIPLE)) {
        if (inline_method_receiver_has_detached_guard_shape(proc_def,
                                                            receiver->parent,
                                                            summary,
                                                            &detached_guard_count)) {
            /* The clone builder revalidates and detaches every guard. */
        }
        else if (inline_method_receiver_is_unused(proc_def, summary)) {
            /* No receiver-owned link exists to balance. */
        }
        else {
            return 0;
        }
    }

    if (storage_out) *storage_out = receiver_symbol;
    if (detached_guard_count_out) *detached_guard_count_out = detached_guard_count;
    return 1;
}

static int inline_count_factory_attributes(ASTNode *factory_def) {
    ASTNode *class_node;
    int count;

    if (!factory_def) return 0;

    class_node = factory_def->parent;
    while (class_node && class_node->node_type != CLASS_DEF) class_node = class_node->parent;
    if (!class_node) return 0;

    {
        Scope *class_scope = 0;

        if (class_node->symbolNode && class_node->symbolNode->symbol) {
            class_scope = class_node->symbolNode->symbol->defines_scope;
        }
        if (!class_scope) class_scope = class_node->scope;

        if (class_scope) {
            Symbol **symbols = scp_syms(class_scope);
            if (symbols) {
                int i;

                count = 0;
                for (i = 0; symbols[i]; i++) {
                    Symbol *s = symbols[i];
                    int index;

                    if (s->symbol_type != VARIABLE_SYMBOL) continue;
                    index = inline_class_attribute_register_num(s);
                    if (index == 0) {
                        /* register.0 is the containing value, not a child slot. */
                    } else if (index >= count) count = index + 1;
                    else if (index == UNSET_REGISTER) count++;
                }
                free(symbols);
                return count;
            }
        }
    }

    count = 0;
    {
        ASTNode *attr = class_node->child;
        while (attr) {
            if (attr->node_type == DEFINE) {
                int index;
                ASTNode *nr;

                index = -1;
                nr = ast_chld(attr, NODE_REGISTER, 0);
                if (nr) {
                    ASTNode *idx;

                    idx = ast_chld(nr, INTEGER, 0);
                    if (idx) index = node_to_integer(idx);
                    else if (nr->int_value) index = (int)nr->int_value;
                    else if (nr->child && nr->child->token) index = (int)strtol(nr->child->token->token_string, NULL, 10);
                }

                if (index == 0) {
                    /* register.0 is the containing value, not a child slot. */
                } else if (index >= count) count = index + 1;
                else if (index == -1) count++;
            }
            attr = attr->sibling;
        }
    }

    return count;
}

static int inline_bind_method_receiver(Context *context,
                                       ASTNode *instr_list,
                                       Scope *inline_scope,
                                       ASTNode *proc_def,
                                       ASTNode *call_node,
                                       InlineCloneState *clone_state,
                                       Symbol *captured_receiver_symbol) {
    Symbol *this_symbol;
    ASTNode *receiver;
    ASTNode *assign_node;
    ASTNode *assign_lhs;
    ASTNode *assign_rhs;
    int method_needs_receiver_copyback;
    int receiver_shares_actual;
    Symbol *receiver_storage;
    size_t detached_guard_count;

    if (!context || !instr_list || !inline_scope || !proc_def || !call_node || !clone_state) return 0;
    if (!inline_callable_is_method(proc_def)) return 1;

    receiver = inline_call_receiver(call_node);
    if (!receiver) return 0;

    this_symbol = inline_find_instance_symbol(proc_def, clone_state);
    if (!this_symbol) return 0;
    method_needs_receiver_copyback = inline_method_writes_class_attribute(proc_def);

    if (clone_state->method_receiver_uses_live_locator_link) {
        if (captured_receiver_symbol && captured_receiver_symbol != this_symbol)
            return 0;
        return inline_link_locator_method_receiver(context,
                                                   instr_list,
                                                   inline_scope,
                                                   proc_def,
                                                   call_node,
                                                   clone_state);
    }

    if (inline_is_class_attribute_receiver_copyback_target(receiver)) {
        if (clone_state->method_receiver_uses_live_attribute_link) {
            return captured_receiver_symbol == this_symbol;
        }
        return inline_link_class_attribute_method_receiver(context,
                                                           instr_list,
                                                           inline_scope,
                                                           proc_def,
                                                           call_node,
                                                           clone_state);
    }

    receiver_storage = NULL;
    detached_guard_count = 0;
    receiver_shares_actual = inline_method_receiver_can_share_actual(proc_def,
                                                                     receiver,
                                                                     &receiver_storage,
                                                                     &detached_guard_count);
    if (receiver_shares_actual) {
        this_symbol->inline_value_alias = receiver_storage;
        clone_state->cleanup_coalesced_bindings++;
        if (detached_guard_count) {
            clone_state->method_receiver_detach_guards = 1;
            clone_state->method_receiver_detached_guard_expected = detached_guard_count;
        }
    }

    assign_node = rxcp_remap_create_assignment_node(context, inline_scope, receiver, receiver);
    if (!assign_node) return 0;

    assign_lhs = rxcp_remap_create_symbol_node(context,
                                           inline_scope,
                                           receiver,
                                           this_symbol,
                                           VAR_TARGET,
                                           0,
                                           1);
    if (captured_receiver_symbol) {
        assign_rhs = rxcp_remap_create_symbol_node(context,
                                               inline_scope,
                                               receiver,
                                               captured_receiver_symbol,
                                               VAR_SYMBOL,
                                               1,
                                               0);
    } else {
        assign_rhs = inline_clone_subtree(context, receiver, clone_state);
    }
    if (!assign_lhs || !assign_rhs) return 0;

    rxcp_remap_append_assignment_node(instr_list, assign_node, assign_lhs, assign_rhs);

    if (method_needs_receiver_copyback &&
        inline_is_direct_receiver_copyback_target(receiver) &&
        receiver->symbolNode &&
        receiver->symbolNode->symbol) {
        clone_state->method_receiver_source_symbol = receiver->symbolNode->symbol;
        clone_state->method_receiver_local_symbol = this_symbol;
        clone_state->method_receiver_needs_copyback = 1;
    }

    return 1;
}

/* A normal method enters through an emitted ASSERTINITIALIZED before its body.
 * Inlining must retain that signal boundary after receiver and argument
 * evaluation; attribute operations alone can otherwise turn the required
 * OBJECT_NOT_INITIALIZED signal into an incidental OUT_OF_RANGE signal. */
static int inline_append_method_receiver_initialized_assert(Context *context,
                                                            ASTNode *instr_list,
                                                            Scope *inline_scope,
                                                            ASTNode *proc_def,
                                                            ASTNode *call_node,
                                                            InlineCloneState *clone_state) {
    Symbol *this_symbol;
    ASTNode *receiver_ref;
    ASTNode *assert_instr;

    if (!context || !instr_list || !inline_scope || !proc_def || !clone_state) return 0;
    if (!inline_callable_is_method(proc_def)) return 1;
    if (inline_exact_receiver_is_proven_initialized(call_node, proc_def)) return 1;

    this_symbol = inline_find_instance_symbol(proc_def, clone_state);
    if (!this_symbol) return 0;

    receiver_ref = rxcp_remap_create_symbol_node(context,
                                                  inline_scope,
                                                  proc_def,
                                                  this_symbol,
                                                  VAR_SYMBOL,
                                                  1,
                                                  0);
    if (!receiver_ref) return 0;

    assert_instr = rxcp_remap_create_assembler_instr(context,
                                                      inline_scope,
                                                      proc_def,
                                                      "checkinit",
                                                      receiver_ref,
                                                      NULL,
                                                      NULL);
    if (!assert_instr) return 0;
    add_ast(instr_list, assert_instr);
    return 1;
}

static int inline_initialise_factory_instance(Context *context,
                                              ASTNode *instr_list,
                                              Scope *inline_scope,
                                              ASTNode *proc_def,
                                              InlineCloneState *clone_state) {
    Symbol *factory_symbol;
    ASTNode *class_node;
    ASTNode *null_target;
    ASTNode *null_instr;
    ASTNode *factory_target;
    ASTNode *attrs_count;
    ASTNode *setattrs_instr;
    ASTNode *setobjtype_target;
    ASTNode *class_name_node;
    ASTNode *setobjtype_instr;
    char *class_fq;

    if (!context || !instr_list || !inline_scope || !proc_def || !clone_state) return 0;
    if (proc_def->node_type != FACTORY) return 1;

    factory_symbol = inline_find_instance_symbol(proc_def, clone_state);
    if (!factory_symbol) return 0;

    /* Actuals that read the caller's receiver have already been captured.
       Clear only the new factory receiver before allocating its attributes. */
    null_target = rxcp_remap_create_symbol_node(context,
                                              inline_scope,
                                              proc_def,
                                              factory_symbol,
                                              VAR_TARGET,
                                              0,
                                              1);
    if (!null_target) return 0;
    null_instr = rxcp_remap_create_assembler_instr(context,
                                                  inline_scope,
                                                  proc_def,
                                                  "null",
                                                  null_target,
                                                  NULL,
                                                  NULL);
    if (!null_instr) return 0;
    add_ast(instr_list, null_instr);

    factory_target = rxcp_remap_create_symbol_node(context,
                                               inline_scope,
                                               proc_def,
                                               factory_symbol,
                                               VAR_TARGET,
                                               0,
                                               1);
    attrs_count = rxcp_remap_create_integer_constant(context,
                                                 proc_def,
                                                 inline_count_factory_attributes(proc_def),
                                                 TP_INTEGER);
    if (!factory_target || !attrs_count) return 0;
    attrs_count->scope = inline_scope;

    setattrs_instr = rxcp_remap_create_assembler_instr(context,
                                                   inline_scope,
                                                   proc_def,
                                                   "setattrs",
                                                   factory_target,
                                                   attrs_count,
                                                   NULL);
    if (!setattrs_instr) return 0;
    add_ast(instr_list, setattrs_instr);

    class_node = proc_def->parent;
    while (class_node && class_node->node_type != CLASS_DEF) class_node = class_node->parent;
    if (!class_node || !class_node->symbolNode || !class_node->symbolNode->symbol) return 1;

    class_fq = sym_frnm(class_node->symbolNode->symbol);
    if (!class_fq) return 0;

    setobjtype_target = rxcp_remap_create_symbol_node(context,
                                                  inline_scope,
                                                  proc_def,
                                                  factory_symbol,
                                                  VAR_TARGET,
                                                  0,
                                                  1);
    class_name_node = rxcp_remap_create_string_constant(context, proc_def, class_fq);
    free(class_fq);
    if (!setobjtype_target || !class_name_node) return 0;
    class_name_node->scope = inline_scope;

    setobjtype_instr = rxcp_remap_create_assembler_instr(context,
                                                     inline_scope,
                                                     proc_def,
                                                     "objtype",
                                                     setobjtype_target,
                                                     class_name_node,
                                                     NULL);
    if (!setobjtype_instr) return 0;
    add_ast(instr_list, setobjtype_instr);

    return 1;
}

typedef struct {
    ASTNode *instr_list;
    Scope *inline_scope;
    ASTNode *source_node;
    InlineCloneState *clone_state;
} InlineReceiverCopybackService;

static int inline_append_method_receiver_copyback_impl(Context *context,
                                                       ASTNode *instr_list,
                                                       Scope *inline_scope,
                                                       ASTNode *source_node,
                                                       InlineCloneState *clone_state) {
    ASTNode *copy_lhs;
    ASTNode *copy_rhs;
    ASTNode *value_copy;

    if (!context || !instr_list || !inline_scope || !source_node || !clone_state) return 0;
    if (!clone_state->method_receiver_needs_copyback) return 1;
    if (!clone_state->method_receiver_source_symbol || !clone_state->method_receiver_local_symbol) return 0;

    if (clone_state->method_receiver_uses_live_attribute_link ||
        clone_state->method_receiver_uses_live_locator_link) {
        ASTNode *linked_receiver;
        ASTNode *unlink_instr;

        linked_receiver = rxcp_remap_create_symbol_node(context,
                                                        inline_scope,
                                                        source_node,
                                                        clone_state->method_receiver_local_symbol,
                                                        VAR_TARGET,
                                                        0,
                                                        1);
        if (!linked_receiver) return 0;
        unlink_instr = rxcp_remap_create_assembler_instr(context,
                                                         inline_scope,
                                                         source_node,
                                                         "unlink",
                                                         linked_receiver,
                                                         NULL,
                                                         NULL);
        if (!unlink_instr) return 0;
        add_ast(instr_list, unlink_instr);
        return 1;
    }

    copy_lhs = rxcp_remap_create_symbol_node(context,
                                         inline_scope,
                                         source_node,
                                         clone_state->method_receiver_source_symbol,
                                         VAR_TARGET,
                                         0,
                                         1);
    copy_rhs = rxcp_remap_create_symbol_node(context,
                                         inline_scope,
                                         source_node,
                                         clone_state->method_receiver_local_symbol,
                                         VAR_SYMBOL,
                                         1,
                                         0);
    if (!copy_lhs || !copy_rhs) return 0;

    value_copy = rxcp_remap_create_register_copy_instr(context, inline_scope, "copy", copy_lhs, copy_rhs);
    if (!value_copy) return 0;

    add_ast(instr_list, value_copy);
    return 1;
}

static int inline_receiver_copyback_service(Context *context, void *payload) {
    InlineReceiverCopybackService *service;

    service = (InlineReceiverCopybackService *)payload;
    if (!service) return 0;

    return inline_append_method_receiver_copyback_impl(context,
                                                       service->instr_list,
                                                       service->inline_scope,
                                                       service->source_node,
                                                       service->clone_state);
}

static int inline_append_method_receiver_copyback(Context *context,
                                                  ASTNode *instr_list,
                                                  Scope *inline_scope,
                                                  ASTNode *source_node,
                                                  InlineCloneState *clone_state) {
    InlineReceiverCopybackService service;
    RxcpRemapResult result;
    Symbol *symbol;

    service.instr_list = instr_list;
    service.inline_scope = inline_scope;
    service.source_node = source_node;
    service.clone_state = clone_state;
    symbol = clone_state ? clone_state->method_receiver_source_symbol : NULL;

    result = rxcp_remap_run_service(context,
                                    rxcp_inline_receiver_copyback_rule(),
                                    source_node,
                                    symbol,
                                    inline_receiver_copyback_service,
                                    &service,
                                    rxcp_inline_remap_trace_hooks());
    return result == RXCP_REMAP_APPLIED;
}

static ASTNode *inline_build_dynamic_varg_value(Context *context,
                                                ASTNode *node,
                                                Scope *current_scope,
                                                InlineCloneState *state) {
    ASTNode *block_expr;
    ASTNode *instr_list;
    Scope *inline_scope;
    Symbol *index_symbol;
    ASTNode *assign_node;
    ASTNode *assign_lhs;
    ASTNode *assign_rhs;
    ASTNode *leave_node;
    ASTNode *slot_node;
    ASTNode *index_ref;

    if (!context || !node || !current_scope || !state || !state->varg_array_symbol || !node->child) return NULL;

    block_expr = rxcp_remap_create_block_expr(context,
                                              current_scope,
                                              node,
                                              NULL,
                                              &inline_scope,
                                              &instr_list);
    if (!block_expr) return NULL;

    index_symbol = inline_create_temp_symbol(context,
                                             inline_scope,
                                             node->child,
                                             "__inline_arg_ix",
                                             0,
                                             state);
    if (!index_symbol) return NULL;

    assign_node = rxcp_remap_create_assignment_node(context, inline_scope, node, node->child);
    if (!assign_node) return NULL;
    assign_node->value_type = TP_INTEGER;
    assign_node->target_type = TP_INTEGER;

    assign_lhs = rxcp_remap_create_symbol_node(context, inline_scope, node->child, index_symbol, VAR_TARGET, 0, 1);
    assign_rhs = inline_clone_subtree_in_scope(context, node->child, state, inline_scope);
    if (!assign_lhs || !assign_rhs) return NULL;
    rxcp_remap_append_assignment_node(instr_list, assign_node, assign_lhs, assign_rhs);

    index_ref = rxcp_remap_create_symbol_node(context, inline_scope, node, index_symbol, VAR_SYMBOL, 1, 0);
    if (!index_ref) return NULL;

    slot_node = inline_create_varg_array_slot(context,
                                              inline_scope,
                                              node,
                                              state->varg_array_symbol,
                                              index_ref,
                                              VAR_SYMBOL,
                                              node->value_type,
                                              node->value_dims,
                                              node->value_dim_base,
                                              node->value_dim_elements,
                                              node->value_class);
    if (!slot_node) return NULL;

    leave_node = rxcp_remap_append_leave_with(context,
                                              instr_list,
                                              inline_scope,
                                              node,
                                              block_expr,
                                              slot_node);
    if (!leave_node) return NULL;
    return block_expr;
}

static ASTNode *inline_build_dynamic_varg_exists(Context *context,
                                                 ASTNode *node,
                                                 Scope *current_scope,
                                                 InlineCloneState *state) {
    ASTNode *block_expr;
    ASTNode *instr_list;
    Scope *inline_scope;
    Symbol *index_symbol;
    ASTNode *assign_node;
    ASTNode *assign_lhs;
    ASTNode *assign_rhs;
    ASTNode *leave_node;
    ASTNode *index_ref;
    ASTNode *const_one;
    ASTNode *const_max;
    ASTNode *gte_node;
    ASTNode *lte_node;
    ASTNode *and_node;

    if (!context || !node || !current_scope || !state || !node->child) return NULL;

    block_expr = rxcp_remap_create_block_expr(context,
                                              current_scope,
                                              node,
                                              NULL,
                                              &inline_scope,
                                              &instr_list);
    if (!block_expr) return NULL;

    index_symbol = inline_create_temp_symbol(context,
                                             inline_scope,
                                             node->child,
                                             "__inline_arg_ix",
                                             1,
                                             state);
    if (!index_symbol) return NULL;

    assign_node = rxcp_remap_create_assignment_node(context, inline_scope, node, node->child);
    if (!assign_node) return NULL;
    assign_node->value_type = TP_INTEGER;
    assign_node->target_type = TP_INTEGER;

    assign_lhs = rxcp_remap_create_symbol_node(context, inline_scope, node->child, index_symbol, VAR_TARGET, 0, 1);
    assign_rhs = inline_clone_subtree_in_scope(context, node->child, state, inline_scope);
    if (!assign_lhs || !assign_rhs) return NULL;
    rxcp_remap_append_assignment_node(instr_list, assign_node, assign_lhs, assign_rhs);

    index_ref = rxcp_remap_create_symbol_node(context, inline_scope, node, index_symbol, VAR_SYMBOL, 1, 0);
    const_one = rxcp_remap_create_integer_constant(context, node, 1, TP_INTEGER);
    const_max = rxcp_remap_create_integer_constant(context, node, (int)state->varg_count, TP_INTEGER);
    if (!index_ref || !const_one || !const_max) return NULL;
    index_ref->scope = inline_scope;
    const_one->scope = inline_scope;
    const_max->scope = inline_scope;

    gte_node = ast_f(context, OP_COMPARE_GTE, node->token);
    lte_node = ast_f(context, OP_COMPARE_LTE, node->token);
    and_node = ast_f(context, OP_AND, node->token);
    if (!gte_node || !lte_node || !and_node) return NULL;

    gte_node->scope = inline_scope;
    lte_node->scope = inline_scope;
    and_node->scope = inline_scope;

    ast_set_value_type(0, gte_node, TP_BOOLEAN, 0, 0, 0, 0);
    ast_set_target_type(0, gte_node, TP_BOOLEAN, 0, 0, 0, 0);
    ast_set_value_type(0, lte_node, TP_BOOLEAN, 0, 0, 0, 0);
    ast_set_target_type(0, lte_node, TP_BOOLEAN, 0, 0, 0, 0);
    ast_set_value_type(0, and_node, TP_BOOLEAN, 0, 0, 0, 0);
    ast_set_target_type(0, and_node, TP_BOOLEAN, 0, 0, 0, 0);

    add_ast(gte_node, index_ref);
    add_ast(gte_node, const_one);

    index_ref = rxcp_remap_create_symbol_node(context, inline_scope, node, index_symbol, VAR_SYMBOL, 1, 0);
    if (!index_ref) return NULL;
    add_ast(lte_node, index_ref);
    add_ast(lte_node, const_max);

    add_ast(and_node, gte_node);
    add_ast(and_node, lte_node);
    leave_node = rxcp_remap_append_leave_with(context,
                                              instr_list,
                                              inline_scope,
                                              node,
                                              block_expr,
                                              and_node);
    if (!leave_node) return NULL;

    return block_expr;
}

typedef struct {
    ASTNode *instr_list;
    Scope *inline_scope;
    ASTNode *proc_def;
    ASTNode *call_node;
    Symbol *proc_sym;
    InlineCloneState *clone_state;
} InlineBindActualsService;

static int inline_bind_call_arguments_impl(Context *context,
                                           ASTNode *instr_list,
                                           Scope *inline_scope,
                                           ASTNode *proc_def,
                                           ASTNode *call_node,
                                           Symbol *proc_sym,
                                           InlineCloneState *clone_state) {
    ASTNode *param_list;
    ASTNode *param_arg;
    ASTNode *actual_arg;
    ASTNode *varg_arg;
    Symbol *captured_method_receiver;
    Symbol **captured_scoped_actuals;
    size_t captured_scoped_actual_count;
    size_t actual_index;

#define INLINE_BIND_RETURN(value) do { \
    free(captured_scoped_actuals); \
    return (value); \
} while (0)

    if (!context || !instr_list || !inline_scope || !proc_def || !call_node || !proc_sym || !clone_state) return 0;

    captured_scoped_actuals = NULL;
    captured_method_receiver = NULL;
    captured_scoped_actual_count = 0;
    actual_index = 0;

    if (!inline_call_arity_matches(call_node, proc_sym, NULL)) INLINE_BIND_RETURN(0);
    if (inline_call_has_mixed_value_ref_actual_alias(proc_def, call_node)) INLINE_BIND_RETURN(0);
    if (!inline_prepare_method_receiver_copyback(context,
                                                 instr_list,
                                                 inline_scope,
                                                 proc_def,
                                                 call_node,
                                                 clone_state)) {
        INLINE_BIND_RETURN(0);
    }
    if (!inline_capture_scoped_call_actuals(context,
                                            instr_list,
                                            inline_scope,
                                            proc_def,
                                            call_node,
                                            clone_state,
                                            &captured_method_receiver,
                                            &captured_scoped_actuals,
                                            &captured_scoped_actual_count)) {
        INLINE_BIND_RETURN(0);
    }
    if (!inline_initialise_factory_instance(context, instr_list, inline_scope, proc_def, clone_state)) INLINE_BIND_RETURN(0);
    if (!inline_bind_method_receiver(context,
                                     instr_list,
                                     inline_scope,
                                     proc_def,
                                     call_node,
                                     clone_state,
                                     captured_method_receiver)) {
        INLINE_BIND_RETURN(0);
    }

    param_list = ast_chld(proc_def, ARGS, 0);
    param_arg = param_list ? param_list->child : NULL;
    actual_arg = inline_call_first_user_actual(call_node);
    varg_arg = inline_find_varg_arg(proc_def);

    while (param_arg) {
        ASTNode *formal_target;
        ASTNode *formal_default;
        ASTNode *bind_assign;
        ASTNode *bind_lhs;
        ASTNode *bind_rhs;
        ASTNode *bind_source;
        Symbol *captured_actual_symbol;

        if (param_arg == varg_arg) break;

        formal_target = inline_formal_target(param_arg);
        formal_default = inline_formal_default(param_arg);
        captured_actual_symbol = actual_index < captured_scoped_actual_count ?
                                 captured_scoped_actuals[actual_index] : NULL;
        if (!formal_target || !actual_arg) INLINE_BIND_RETURN(0);

        if (param_arg->is_opt_arg &&
            !inline_register_optional_presence(clone_state,
                                               formal_target,
                                               !inline_is_missing_actual(actual_arg))) {
            INLINE_BIND_RETURN(0);
        }

        if (param_arg->is_ref_arg && !inline_is_missing_actual(actual_arg)) {
            if (!inline_register_ref_actual(context, instr_list, inline_scope, formal_target, actual_arg, clone_state)) {
                INLINE_BIND_RETURN(0);
            }
            param_arg = param_arg->sibling;
            actual_arg = actual_arg->sibling;
            actual_index++;
            continue;
        }

        if (inline_is_missing_actual(actual_arg)) {
            if (!param_arg->is_opt_arg || !formal_default) INLINE_BIND_RETURN(0);
        }

        if (inline_node_is_plain_object(formal_target) &&
            param_arg->is_const_arg &&
            !inline_is_missing_actual(actual_arg) &&
            inline_is_supported_ref_actual(actual_arg)) {
            if (!inline_register_ref_actual(context, instr_list, inline_scope, formal_target, actual_arg, clone_state)) {
                INLINE_BIND_RETURN(0);
            }
            param_arg = param_arg->sibling;
            actual_arg = actual_arg->sibling;
            actual_index++;
            continue;
        }

        /* Computed read-only object actuals own a value rather than a caller
         * locator. The ordinary assignment below evaluates them once and
         * keeps their formal storage alive through the cloned inline body. */
        if (inline_readonly_value_formal_can_share_actual(param_arg,
                                                          formal_target,
                                                          actual_arg,
                                                          proc_sym,
                                                          actual_index,
                                                          captured_actual_symbol)) {
            Symbol *cloned_formal;

            cloned_formal = inline_find_mapped_symbol(clone_state,
                                                       formal_target->symbolNode->symbol);
            if (!cloned_formal) INLINE_BIND_RETURN(0);
            cloned_formal->inline_value_alias = actual_arg->symbolNode->symbol;
            clone_state->cleanup_coalesced_bindings++;
        }

        bind_assign = rxcp_remap_create_assignment_node(context, inline_scope, formal_target, formal_target);
        if (!bind_assign) INLINE_BIND_RETURN(0);

        bind_lhs = inline_clone_subtree(context, formal_target, clone_state);
        if (inline_is_missing_actual(actual_arg)) {
            bind_source = formal_default;
        } else if (captured_actual_symbol) {
            bind_source = actual_arg;
        } else {
            bind_source = actual_arg;
        }

        if (captured_actual_symbol) {
            bind_rhs = rxcp_remap_create_symbol_node(context,
                                                 inline_scope,
                                                 actual_arg,
                                                 captured_actual_symbol,
                                                 VAR_SYMBOL,
                                                 1,
                                                 0);
        } else if (inline_formal_needs_isolated_copy(formal_target, param_arg) &&
            !inline_is_direct_symbol_actual(bind_source)) {
            bind_rhs = inline_create_temp_value_ref(context,
                                                    instr_list,
                                                    inline_scope,
                                                    bind_source,
                                                    clone_state,
                                                    "__inline_bind",
                                                    0);
        } else if (inline_is_missing_actual(actual_arg)) {
            bind_rhs = inline_clone_subtree(context, formal_default, clone_state);
            bind_source = formal_default;
        } else {
            bind_rhs = inline_clone_subtree(context, actual_arg, clone_state);
            bind_source = actual_arg;
        }

        if (!bind_lhs || !bind_rhs) INLINE_BIND_RETURN(0);

        if (inline_formal_needs_isolated_copy(formal_target, param_arg) &&
            !inline_isolated_binding_needs_typed_assignment(formal_target, bind_rhs)) {
            ASTNode *bind_copy;

            bind_copy = rxcp_remap_create_register_copy_instr(context, inline_scope, "copy", bind_lhs, bind_rhs);
            if (!bind_copy) INLINE_BIND_RETURN(0);

            add_ast(instr_list, bind_copy);
        } else {
            rxcp_remap_append_assignment_node(instr_list, bind_assign, bind_lhs, bind_rhs);
        }

        param_arg = param_arg->sibling;
        actual_arg = actual_arg->sibling;
        actual_index++;
    }

    if (varg_arg) {
        if (varg_arg->is_ref_arg) {
            if (!inline_capture_ref_varg_actuals(context, instr_list, inline_scope, actual_arg, clone_state)) {
                INLINE_BIND_RETURN(0);
            }
        } else if ((proc_def->node_type == FACTORY || inline_callable_is_method(proc_def)) &&
                   inline_varg_actuals_are_captured(captured_scoped_actuals,
                                                    captured_scoped_actual_count,
                                                    actual_index,
                                                    actual_arg)) {
            if (!inline_capture_varg_captured_actuals(context,
                                                      instr_list,
                                                      inline_scope,
                                                      varg_arg,
                                                      actual_arg,
                                                      clone_state,
                                                      captured_scoped_actuals,
                                                      captured_scoped_actual_count,
                                                      actual_index)) {
                INLINE_BIND_RETURN(0);
            }
        } else {
            if (!inline_capture_varg_actuals(context, instr_list, inline_scope, varg_arg, actual_arg, clone_state)) {
                INLINE_BIND_RETURN(0);
            }
        }
        actual_arg = NULL;
        param_arg = varg_arg ? varg_arg->sibling : param_arg;
    }

    if (actual_arg || param_arg) INLINE_BIND_RETURN(0);

    if (!inline_append_method_receiver_initialized_assert(context,
                                                          instr_list,
                                                          inline_scope,
                                                          proc_def,
                                                          call_node,
                                                          clone_state)) {
        INLINE_BIND_RETURN(0);
    }

    INLINE_BIND_RETURN(1);
#undef INLINE_BIND_RETURN
}

static int inline_bind_call_arguments_service(Context *context, void *payload) {
    InlineBindActualsService *service;

    service = (InlineBindActualsService *)payload;
    if (!service) return 0;

    return inline_bind_call_arguments_impl(context,
                                           service->instr_list,
                                           service->inline_scope,
                                           service->proc_def,
                                           service->call_node,
                                           service->proc_sym,
                                           service->clone_state);
}

static int inline_bind_call_arguments(Context *context,
                                      ASTNode *instr_list,
                                      Scope *inline_scope,
                                      ASTNode *proc_def,
                                      ASTNode *call_node,
                                      Symbol *proc_sym,
                                      InlineCloneState *clone_state) {
    InlineBindActualsService service;
    RxcpRemapResult result;

    service.instr_list = instr_list;
    service.inline_scope = inline_scope;
    service.proc_def = proc_def;
    service.call_node = call_node;
    service.proc_sym = proc_sym;
    service.clone_state = clone_state;

    result = rxcp_remap_run_service(context,
                                    rxcp_inline_bind_actuals_rule(),
                                    call_node,
                                    proc_sym,
                                    inline_bind_call_arguments_service,
                                    &service,
                                    rxcp_inline_remap_trace_hooks());
    return result == RXCP_REMAP_APPLIED;
}

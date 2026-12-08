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
 * Compiler Optimization Pass
 */

/*
 * ===================================================================
 * LEVEL C COMPATIBILITY & DESIGN NOTES (StrictAnsiArithmetic Flag)
 * ===================================================================
 * This section documents the arithmetic behaviour that must change when
 * the `StrictAnsiArithmetic` flag is enabled for Level C compatibility.
 *
 * -------------------------------------------------------------------
 * 1. Decimal Arithmetic (% and // operators on `.decimal` type)
 * -------------------------------------------------------------------
 * For Level C, the ANSI "Integer Magnitude-Precision Constraint"
 * must be enforced.
 *
 * CHECK: After calculating the intermediate division result, but
 * before finalizing it, the following check is required:
 *
 * IF LENGTH(TRUNC(intermediate_result)) > DIGITS() THEN
 * RAISE SYNTAX Error 26.11
 *
 * -------------------------------------------------------------------
 * 2. Float Arithmetic (% and // operators on `.float` and `.decimal` types)
 * -------------------------------------------------------------------
 * The current design implements a "Float-First" model:
 *
 * 1. Perform the division using native floating-point arithmetic.
 * 2. Truncate the final result to its integer part.
 *
 * This was chosen over an "Integer-First" model where operands
 * would be truncated to integers *before* the division.
 */

#include <string.h>
#include <stdlib.h>
#include <errno.h>
#include <ctype.h>
#include <math.h>
#include "platform.h"
#include "rxcpmain.h"
#include "rxcp_tokens.h"
#include "rxvmplugin_framework.h"
#include "rxbin.h" /* Needed for rxvmvars.h */
#include "rxcp_val.h"
#include "rxcp_util.h"
#include "rxcp_constant.h"
#include "rxcp_partial_call.h"
#include "rxcp_remap_build.h"
#include "rxvmvars.h"
#include "rxvalue.h"

#define INLINE_MAX_PASSES 8

/* Optimiser payload */
typedef struct Payload {
    Context *context;
    Scope *current_scope;
    char changed;
    char explicit_constants_only;
    char post_inline;
} Payload;

static void rewrite_to_string_constant(ASTNode* node, Payload* payload, char* string, size_t length);
static void rewrite_to_float_constant(ASTNode* node, Payload* payload, double value);
static void rewrite_to_decimal_constant(ASTNode* node, Payload* payload, char* value);
static void rewrite_to_integer_constant(ASTNode* node, Payload* payload, rxinteger value);
static void rewrite_to_boolean_constant(ASTNode* node, Payload* payload, int value);
static void binary_to_type(ASTNode* node, ValueType new_type);
static void rewrite_to_binary_constant(ASTNode* node, Payload* payload, char* string, size_t length);
static void rewrite_to_parsed_literal_constant(ASTNode* node, Payload* payload, ASTNode* literal, ValueType literal_type);
static int strict_string_compare_operand(ASTNode *node);

static walker_result partial_call_walker(walker_direction direction,
                                         ASTNode *node,
                                         void *pload);

static int semantic_context_is_internal_operand(ASTNode *node) {
    return ast_semantic_context_kind(node) == AST_SEMANTIC_CONTEXT_INTERNAL_OPERAND;
}

static int folded_concat_is_internal_operand(ASTNode *node) {
    ASTNode *child;

    if (!node) return 0;
    if (semantic_context_is_internal_operand(node)) return 1;
    if (node->node_type != OP_CONCAT && node->node_type != OP_SCONCAT) return 0;

    child = node->child;
    if (!child) return 0;
    while (child) {
        if (!folded_concat_is_internal_operand(child)) return 0;
        child = child->sibling;
    }
    return 1;
}

static void preserve_folded_semantic_context(ASTNode *node, Payload *payload) {
    if (!node || !payload || !payload->context) return;
    if (!folded_concat_is_internal_operand(node)) return;
    if (semantic_context_is_internal_operand(node)) return;

    ast_attach_semantic_context(node,
                                ast_make_semantic_context(payload->context,
                                                          AST_SEMANTIC_CONTEXT_INTERNAL_OPERAND,
                                                          node,
                                                          "semantic-folded-key"));
}

/*
 * Create a number_context of a node
 * The returned context is a static parameter - do not free it or expect it to be thread safe, etc.
 */
static numeric_context* node_to_num_context(ASTNode* node) {
    static numeric_context num_context;
    if (!node->scope) {
        printf("INTERNAL WARNING: node_to_num_context() called with node with no scope. Please report this warning\n");
        /* Not a numeric context - so use defaults */
        num_context.digits = DEFAULT_NUMERIC_DIGITS;
        num_context.fuzz = DEFAULT_NUMERIC_FUZZ;
        num_context.form = DEFAULT_NUMERIC_FORM;
        num_context.casetype = DEFAULT_NUMERIC_CASE;
        if (node->context->numeric_standard)
            num_context.standard = NUMERIC_STANDARD_CLASSIC;
        else
            num_context.standard = NUMERIC_STANDARD_COMMON;
        return &num_context;
    }
    return &(node->scope->num_context);
}

/*
 * Create a value from a node
 * The returned value is a static parameter - do not free it or expect it to be thread safe, etc.
 * However, it is essential that clear_value() is called on the returned value when it is no longer necessary
 * to avoid memory leaks
 */
static value* node_to_value(ASTNode* node) {
    static value v;
    static int initialised = 0;

    if (!initialised) {
        value_init(&v);
        initialised = 1;
    }
    else {
        clear_value(&v);
    }

    switch (node->value_type) {
        case TP_INTEGER:
            // v.status.type_int = 1; TODO This will be correct but only when the status values are defined and used correctly
            v.int_value = node->int_value;
            break;
        case TP_FLOAT:
            // v.status.type_float = 1;
            v.float_value = node->float_value;
            break;
        case TP_DECIMAL:
            // v.status.type_decimal = 1;
            if (node->decimal_value) {
                size_t decimal_length = strlen(node->decimal_value);
                void *decimal = rxvm_value_reserve_decimal(
                        &v, decimal_length + 1u);
                if (!decimal) RX_PANIC_OOM(
                        "reserve compiler decimal sidecar",
                        decimal_length + 1u, "constant value");
                strcpy(decimal, node->decimal_value);
                rxvm_value_set_decimal_length(&v, decimal_length);
            }
            break;
        case TP_STRING:
            // v.status.type_string = 1;
            if (node->node_string && node->node_string_length) {
                set_string(&v, node->node_string, node->node_string_length);
                null_terminate_string_buffer(&v);
#ifndef NUTF8
                rxvm_value_set_string_chars_known(
                        &v, utf8nlen(v.string_value, v.string_length)); /* SLOW! */
#endif
            }
            break;
        case TP_BOOLEAN:
            // v.status.type_boolean = 1;
            v.int_value = node->int_value;
            break;
        default:
            /* Leave it as a zeroed value */
            break;
    }
    return &v;
}

/* Update the string representation if a CONSTANT node */
static void update_string(ASTNode* node) {
    char* buffer;
    size_t length;
    value work_value;
    value *node_value;

    if (ast_hase(node)) return; /* Don't overwrite error codes */
    switch (node->value_type) {

        case TP_BOOLEAN:
            buffer = malloc(32); /* Large enough for any int */
            length = snprintf(buffer, 32, "%" RXINTEGER_PRI, node->int_value);
            /* Update the node's string - this also takes ownership of the memory */
            ast_sstr(node, buffer, length);
            return;

        case TP_INTEGER:
            /* init the work value */
            value_init(&work_value);
            /* Create the node value */
            node_value = node_to_value(node);
            /* Convert the float to a string using the numeric context */
            int_to_string(node_to_num_context(node), &work_value, node_value);
            /* Update the node's string - this also takes ownership of the memory */
            ast_copy_str(node, node_value->string_value);
            /* Clear the node value */
            clear_value(node_value);
            /* Clear the work value */
            clear_value(&work_value);
            return;

        case TP_FLOAT:
            /* init the work value */
            value_init(&work_value);
            /* Create the node value */
            node_value = node_to_value(node);
            /* Convert the float to a string using the numeric context */
            float_to_string(node_to_num_context(node), &work_value, node_value);
            /* Update the node's string - this also takes ownership of the memory */
            ast_copy_str(node, node_value->string_value);
            /* Clear the node value */
            clear_value(node_value);
            /* Clear the work value */
            clear_value(&work_value);
            return;

        case TP_DECIMAL:
            {
                /* We need to convert the decimal to a string via the plugin to get the correct format / digits */
                if (node->decimal_value == 0) {
                    /* No decimal value - so just return an empty string */
                    buffer = malloc(1);
                    buffer[0] = '\0';
                    ast_sstr(node, buffer, 0);
                    return;
                }
                Context* context = node->context;
                decplugin* decplugin = context->decimal_plugin;
                decplugin->num_context = &(node->scope->num_context);
                decplugin->syncNumericContext(decplugin);
                value* value = value_f();
                decplugin->decimalFromString(decplugin, value, node->decimal_value);
                char* result_string = malloc(decplugin->getRequiredStringSize(decplugin, NULL) );
                decplugin->decimalToString(decplugin, value, result_string);
                /* Update the node's string - this also takes ownership of the memory */
                ast_sstr(node, result_string, strlen(result_string));
                clear_value(value);
                free(value);
            }
            return;

        default:
            /* Do nothing */
            return;
    }
}

static int opt_hex_value(char ch) {
    if (ch >= '0' && ch <= '9') return ch - '0';
    if (ch >= 'a' && ch <= 'f') return ch - 'a' + 10;
    if (ch >= 'A' && ch <= 'F') return ch - 'A' + 10;
    return -1;
}

static void opt_append_hex_byte(char *buffer, size_t *pos, unsigned char byte) {
    static const char hex[] = "0123456789abcdef";
    buffer[(*pos)++] = hex[(byte >> 4) & 0x0f];
    buffer[(*pos)++] = hex[byte & 0x0f];
}

unsigned char *rxcp_constant_string_decode(const char *string,
                                           size_t length,
                                           size_t *byte_length) {
    unsigned char *buffer;
    size_t i;
    size_t out = 0;

    buffer = malloc(length ? length : 1);
    if (!buffer) return 0;

    for (i = 0; i < length; i++) {
        unsigned char byte = (unsigned char)string[i];
        if (byte == '\\' && i + 1 < length) {
            char esc = string[++i];
            switch (esc) {
                case '\\': byte = '\\'; break;
                case 'n': byte = '\n'; break;
                case 't': byte = '\t'; break;
                case 'a': byte = '\a'; break;
                case 'b': byte = '\b'; break;
                case 'f': byte = '\f'; break;
                case 'r': byte = '\r'; break;
                case 'v': byte = '\v'; break;
                case '\'': byte = '\''; break;
                case '\"': byte = '\"'; break;
                case '0': byte = '\0'; break;
                case '?': byte = '\?'; break;
                case 'x':
                    if (i + 2 < length) {
                        int hi = opt_hex_value(string[i + 1]);
                        int lo = opt_hex_value(string[i + 2]);
                        if (hi != -1 && lo != -1) {
                            byte = (unsigned char)((hi << 4) | lo);
                            i += 2;
                            break;
                        }
                    }
                    buffer[out++] = '\\';
                    byte = (unsigned char)esc;
                    break;
                default:
                    buffer[out++] = '\\';
                    byte = (unsigned char)esc;
                    break;
            }
        }
        buffer[out++] = byte;
    }

    *byte_length = out;
    return buffer;
}

static char *bytes_to_binary_literal(const unsigned char *bytes,
                                     size_t byte_length,
                                     size_t *literal_length) {
    char *buffer;
    size_t i;
    size_t out = 2;

    *literal_length = 2 + (byte_length * 2);
    buffer = malloc(*literal_length + 1);
    if (!buffer) return 0;

    buffer[0] = '0';
    buffer[1] = 'x';
    for (i = 0; i < byte_length; i++) {
        opt_append_hex_byte(buffer, &out, bytes[i]);
    }
    buffer[out] = 0;
    return buffer;
}

static char *rxas_escaped_string_to_binary_literal(ASTNode *node,
                                                   size_t *literal_length) {
    unsigned char *bytes;
    size_t byte_length = 0;
    char *literal;

    bytes = rxcp_constant_string_decode(node->node_string,
                                        node->node_string_length,
                                        &byte_length);
    if (!bytes) return 0;

    literal = bytes_to_binary_literal(bytes, byte_length, literal_length);
    free(bytes);
    return literal;
}

static unsigned char *binary_literal_to_bytes(ASTNode *node, size_t *byte_length) {
    unsigned char *bytes;
    size_t i;

    if (!node || !node->node_string || node->node_string_length < 2) return 0;
    if (node->node_string[0] != '0' ||
        (node->node_string[1] != 'x' && node->node_string[1] != 'X')) return 0;
    if ((node->node_string_length - 2) % 2) return 0;

    *byte_length = (node->node_string_length - 2) / 2;
    bytes = malloc(*byte_length ? *byte_length : 1);
    if (!bytes) return 0;

    for (i = 0; i < *byte_length; i++) {
        int hi = opt_hex_value(node->node_string[2 + (i * 2)]);
        int lo = opt_hex_value(node->node_string[3 + (i * 2)]);
        if (hi < 0 || lo < 0) {
            free(bytes);
            return 0;
        }
        bytes[i] = (unsigned char)((hi << 4) | lo);
    }

    return bytes;
}

char *rxcp_constant_string_encode(const unsigned char *bytes,
                                  size_t byte_length,
                                  size_t *string_length) {
    char *buffer;
    char *out;
    size_t i;

    *string_length = 0;
    buffer = malloc((byte_length * 4) + 1);
    if (!buffer) return 0;
    out = buffer;

    for (i = 0; i < byte_length; i++) {
        char *escaped = escape_character(bytes[i]);
        while (*escaped) {
            *out++ = *escaped++;
            (*string_length)++;
        }
    }

    *out = 0;
    return buffer;
}

static int is_rxinteger_min_magnitude_literal(ASTNode *node) {
    static const char magnitude[] = "9223372036854775808";
    Token *token;

    if (!node) return 0;
    token = node->token;
    return token &&
           token->length == sizeof(magnitude) - 1 &&
           memcmp(token->token_string, magnitude, sizeof(magnitude) - 1) == 0;
}

/* Convert a CONSTANT node from a STRING to new_type */
static void string_to_type(ASTNode* node, ValueType new_type) {
        rxinteger integer;
        char *buffer;
        size_t length;
        switch (new_type) {
            case TP_FLOAT:
                node->value_type = TP_FLOAT;
                node->target_type = TP_FLOAT;
                if (string2float(&node->float_value,node->node_string,node->node_string_length)) {
                    mknd_err(node, "BAD_CONVERSION");
                }
                return;
            case TP_DECIMAL:
                node->value_type = TP_DECIMAL;
                node->target_type = TP_DECIMAL;
                if (node->decimal_value) {
                    free(node->decimal_value);
                    node->decimal_value = 0;
                }
                if (stringtodecimal(&node->decimal_value,node->node_string,node->node_string_length)) {
                    mknd_err(node, "BAD_CONVERSION");
                }
                return;
            case TP_BOOLEAN:
                node->value_type = TP_BOOLEAN;
                node->target_type = TP_BOOLEAN;
                /* Match STOI followed by the Boolean view of its payload. */
                if (string2integer(&integer,node->node_string,node->node_string_length)) {
                    mknd_err(node, "BAD_CONVERSION");
                    return;
                }
                node->int_value = integer != 0;
                update_string(node);
                break;

            case TP_INTEGER:
                node->value_type = new_type;
                node->target_type = new_type;
                if (string2integer(&node->int_value,node->node_string,node->node_string_length)) {
                    if (node->parent &&
                        node->parent->node_type == OP_NEG &&
                        node->parent->child == node &&
                        is_rxinteger_min_magnitude_literal(node)) {
                        node->int_value = RXINTEGER_MIN;
                        return;
                    }
                    /* Text casts use STOI, not a rounded binary64 detour.
                     * A lexer-validated integer literal still reports range
                     * overflow distinctly from an invalid text conversion. */
                    mknd_err(node, node->token && node->token->token_type == TK_INTEGER &&
                                   errno == ERANGE ? "OVERFLOW_UNDERFLOW" : "BAD_CONVERSION");
                }
                return;

            case TP_STRING:
                if (node->value_type != TP_STRING) {
                    update_string(node);
                }
                node->value_type = TP_STRING;
                node->target_type = TP_STRING;
                return;

            case TP_BINARY:
                buffer = rxas_escaped_string_to_binary_literal(node, &length);
                if (!buffer) {
                    mknd_err(node, "BAD_CONVERSION");
                    return;
                }
                node->value_type = TP_BINARY;
                node->target_type = TP_BINARY;
                ast_sstr(node, buffer, length);
                return;

            default: ;
        }
    }

/* Folded/propagated scalars already own typed payloads. Convert them with the
 * same services as the VM; contextual node_string is for display only. */
static void typed_constant_to_type(ASTNode *node, ValueType new_type) {
    ValueType old_type = node->value_type;
    decplugin *plugin;
    value *number;
    char *decimal;
    int signal;

    if (old_type == new_type) return;
    if (old_type == TP_BINARY) {
        binary_to_type(node, new_type);
        return;
    }
    if (new_type == TP_STRING || old_type == TP_STRING || new_type == TP_BINARY) {
        string_to_type(node, new_type);
        return;
    }

    if (old_type == TP_DECIMAL || new_type == TP_DECIMAL) {
        plugin = node->context->decimal_plugin;
        plugin->num_context = node_to_num_context(node);
        plugin->syncNumericContext(plugin);
        plugin->base.signal_number = 0;
        plugin->base.signal_string = NULL;
        number = value_f();
        if (old_type == TP_DECIMAL)
            plugin->decimalFromString(plugin, number, node->decimal_value);
        else if (old_type == TP_FLOAT)
            plugin->decimalFromDouble(plugin, number, node->float_value);
        else
            plugin->decimalFromInt(plugin, number,
                                  old_type == TP_BOOLEAN ? node->int_value != 0 : node->int_value);
        signal = plugin->base.signal_number;
        if (!signal) {
            if (new_type == TP_FLOAT)
                plugin->decimalToDouble(plugin, number, &node->float_value);
            else if (new_type == TP_INTEGER)
                plugin->decimalToInt(plugin, number, &node->int_value);
            else if (new_type == TP_BOOLEAN)
                node->int_value = !plugin->decimalIsZero(plugin, number);
            signal = plugin->base.signal_number;
        }
        if (!signal && new_type == TP_DECIMAL) {
            decimal = malloc(plugin->getRequiredStringSize(plugin, number));
            plugin->decimalToString(plugin, number, decimal);
            if (node->decimal_value) free(node->decimal_value);
            node->decimal_value = decimal;
        }
        clear_value(number);
        free(number);
        if (signal) {
            mknd_err(node, "BAD_CONVERSION");
            return;
        }
    }
    else if (new_type == TP_FLOAT) {
        node->float_value = old_type == TP_BOOLEAN ?
                           (node->int_value != 0 ? 1.0 : 0.0) : (double)node->int_value;
    }
    else if (new_type == TP_INTEGER && old_type == TP_FLOAT) {
        double f = node->float_value;
        if (!isfinite(f) || f < -9223372036854775808.0 || f >= 9223372036854775808.0) {
            mknd_err(node, "OVERFLOW_UNDERFLOW");
            return;
        }
        if (trunc(f) != f) {
            mknd_err(node, "BAD_CONVERSION");
            return;
        }
        node->int_value = (rxinteger)f;
    }
    else if (new_type == TP_BOOLEAN) {
        node->int_value = old_type == TP_FLOAT ? node->float_value != 0.0 : node->int_value != 0;
    }
    else if (new_type == TP_INTEGER && old_type == TP_BOOLEAN) {
        node->int_value = node->int_value != 0;
    }
    else {
        string_to_type(node, new_type);
        return;
    }
    node->value_type = new_type;
    node->target_type = new_type;
    update_string(node);
}

/* RXAS accepts binary64 literal overflow/underflow, unlike strict text casts.
 * Keep that existing literal policy local to source literal evaluation. */
static void parse_numeric_literal(ASTNode *node, ValueType type) {
    if (type == TP_FLOAT) {
        char *text = malloc(node->node_string_length + 1);
        char *end;
        memcpy(text, node->node_string, node->node_string_length);
        text[node->node_string_length] = 0;
        node->float_value = strtod(text, &end);
        if (end == text || *end) mknd_err(node, "BAD_CONVERSION");
        free(text);
        node->value_type = TP_FLOAT;
        node->target_type = TP_FLOAT;
    }
    else string_to_type(node, type);
}

    static void binary_to_type(ASTNode* node, ValueType new_type) {
        unsigned char *bytes;
        size_t byte_length = 0;
        char *buffer;
        size_t length;

        switch (new_type) {
            case TP_BINARY:
                node->value_type = TP_BINARY;
                node->target_type = TP_BINARY;
                return;

            case TP_STRING:
                bytes = binary_literal_to_bytes(node, &byte_length);
                if (!bytes) {
                    mknd_err(node, "BAD_CONVERSION");
                    return;
                }
#ifndef NUTF8
                {
                    size_t chars = 0;
                    if (utf8nvalid_count(bytes, byte_length, &chars)) {
                        free(bytes);
                        mknd_err(node, "CANNOT_CAST_BINARY");
                        return;
                    }
                }
#endif
                buffer = rxcp_constant_string_encode(bytes, byte_length, &length);
                free(bytes);
                if (!buffer) {
                    mknd_err(node, "BAD_CONVERSION");
                    return;
                }
                node->value_type = TP_STRING;
                node->target_type = TP_STRING;
                ast_sstr(node, buffer, length);
                return;

            default:
                mknd_err(node, "CANNOT_CAST_BINARY");
                return;
        }
    }

    /* Note the string has to be malloced and memory management is then owned by the
     * node (ie. malloc string but DONT free it after the call */
    static void rewrite_to_string_constant(ASTNode* node, Payload* payload, char* string, size_t length) {
        preserve_folded_semantic_context(node, payload);
        ast_prnc(node);
        node->value_type = TP_STRING;
        node->node_type = CONSTANT;
        ast_sstr(node, string, length);
        string_to_type(node, node->target_type);
        payload->changed = 1;
    }

    static void rewrite_to_binary_constant(ASTNode* node, Payload* payload, char* string, size_t length) {
        ast_prnc(node);
        node->value_type = TP_BINARY;
        node->node_type = CONSTANT;
        ast_sstr(node, string, length);
        binary_to_type(node, node->target_type);
        payload->changed = 1;
    }

    static int literal_node_value_type(NodeType node_type, ValueType *value_type) {
        if (!value_type) return 0;

        switch (node_type) {
            case FLOAT:
                *value_type = TP_FLOAT;
                return 1;

            case DECIMAL:
                *value_type = TP_DECIMAL;
                return 1;

            case INTEGER:
                *value_type = TP_INTEGER;
                return 1;

            default:
                return 0;
        }
    }

    static char *copy_literal_string(ASTNode *literal, size_t *length) {
        char *buffer;
        size_t literal_length;

        literal_length = (literal && literal->node_string) ? literal->node_string_length : 0;
        buffer = malloc(literal_length ? literal_length : 1);
        if (!buffer) return NULL;
        if (literal_length) memcpy(buffer, literal->node_string, literal_length);
        else buffer[0] = 0;
        if (length) *length = literal_length;
        return buffer;
    }

    static void rewrite_to_parsed_literal_constant(ASTNode* node,
                                                   Payload* payload,
                                                   ASTNode* literal,
                                                   ValueType literal_type) {
        char *buffer;
        size_t length;
        ValueType target_type;

        buffer = copy_literal_string(literal, &length);
        if (!buffer) {
            mknd_err(node, "BAD_CONVERSION");
            return;
        }

        target_type = node->target_type;
        ast_prnc(node);
        node->value_type = TP_STRING;
        node->node_type = CONSTANT;
        ast_sstr(node, buffer, length);
        parse_numeric_literal(node, literal_type);
        typed_constant_to_type(node, target_type);
        payload->changed = 1;
    }

    static void rewrite_to_float_constant(ASTNode* node, Payload* payload, double value) {
        ast_prnc(node);
        node->value_type = TP_FLOAT;
        node->node_type = CONSTANT;
        node->float_value = value;
        update_string(node);
        typed_constant_to_type(node, node->target_type);
        payload->changed = 1;
    }

    static void rewrite_to_decimal_constant(ASTNode* node, Payload* payload, char* value) {
        /* The source may belong to a child pruned by this rewrite. */
        char *copy = strdup(value);
        ast_prnc(node);
        node->value_type = TP_DECIMAL;
        node->node_type = CONSTANT;
        if (node->decimal_value) free(node->decimal_value);
        node->decimal_value = copy;
        update_string(node);
        typed_constant_to_type(node, node->target_type);
        payload->changed = 1;
    }

    static void rewrite_to_integer_constant(ASTNode* node, Payload* payload, rxinteger value) {
        ast_prnc(node);
        node->value_type = TP_INTEGER;
        node->node_type = CONSTANT;
        node->int_value = value;
        update_string(node);
        typed_constant_to_type(node, node->target_type);
        payload->changed = 1;
    }

    static void rewrite_to_boolean_constant(ASTNode* node, Payload* payload, int value) {
        if (value) value = 1;
        ast_prnc(node);
        node->value_type = TP_BOOLEAN;
        node->node_type = CONSTANT;
        node->int_value = value;
        update_string(node);
        typed_constant_to_type(node, node->target_type);
        payload->changed = 1;
    }

#define MIN(a,b) (((a)<(b))?(a):(b))
#define CONSTANT_COMPARE_UNORDERED 2

/* Compares two typed numeric/string nodes returns -1, 0, 1 as appropriate. */
static int compare_nodes(ASTNode* node1, ASTNode* node2, Scope* scope) {
    int cmp;

    if (node1->value_type == TP_INTEGER) {
        return (node1->int_value > node2->int_value) -
               (node1->int_value < node2->int_value);
    }

    if (node1->value_type == TP_BOOLEAN) {
        return (node1->int_value != 0) - (node2->int_value != 0);
    }

    if (node1->value_type == TP_FLOAT) {
        if (isnan(node1->float_value) || isnan(node2->float_value))
            return CONSTANT_COMPARE_UNORDERED;
        return (node1->float_value > node2->float_value) -
               (node1->float_value < node2->float_value);
    }

    if (node1->value_type == TP_DECIMAL) {
        Context* context = node1->context;
        decplugin* decplugin = context->decimal_plugin;
        decplugin->num_context = &(scope->num_context);
        decplugin->syncNumericContext(decplugin);
        value* val1 = value_f();
        value* val2 = value_f();
        decplugin->decimalFromString(decplugin, val1, node1->decimal_value);
        decplugin->decimalFromString(decplugin, val2, node2->decimal_value);
        cmp = decplugin->decimalCompare(decplugin, val1, val2);
        clear_value(val1);
        free(val1);
        clear_value(val2);
        free(val2);
        return cmp;
    }

    /* Use STRING */
    cmp = memcmp(node1->node_string, node2->node_string,
                 MIN(node1->node_string_length,
                     node2->node_string_length));
    if (cmp != 0)
        return cmp > 0 ? 1 : -1;
    return (node1->node_string_length > node2->node_string_length) -
           (node1->node_string_length < node2->node_string_length);
}

static char *constant_node_to_effective_string(ASTNode *node, size_t *length) {
    char *buffer;
    value work_value;
    value *node_value;

    if (!node) return 0;

    switch (node->value_type) {
        case TP_STRING:
            if (!node->node_string) {
                buffer = malloc(1);
                if (!buffer) return 0;
                buffer[0] = 0;
                if (length) *length = 0;
                return buffer;
            }
            buffer = malloc(node->node_string_length + 1);
            if (!buffer) return 0;
            memcpy(buffer, node->node_string, node->node_string_length);
            buffer[node->node_string_length] = 0;
            if (length) *length = node->node_string_length;
            return buffer;

        case TP_BOOLEAN:
            buffer = malloc(32);
            if (!buffer) return 0;
            if (length) *length = (size_t) snprintf(buffer, 32, "%d", node->int_value ? 1 : 0);
            else snprintf(buffer, 32, "%d", node->int_value ? 1 : 0);
            return buffer;

        case TP_INTEGER:
            value_init(&work_value);
            node_value = node_to_value(node);
            int_to_string(node_to_num_context(node), &work_value, node_value);
            buffer = malloc(node_value->string_length + 1);
            if (buffer) {
                memcpy(buffer, node_value->string_value, node_value->string_length);
                buffer[node_value->string_length] = 0;
                if (length) *length = node_value->string_length;
            }
            clear_value(node_value);
            clear_value(&work_value);
            return buffer;

        case TP_FLOAT:
            value_init(&work_value);
            node_value = node_to_value(node);
            float_to_string(node_to_num_context(node), &work_value, node_value);
            buffer = malloc(node_value->string_length + 1);
            if (buffer) {
                memcpy(buffer, node_value->string_value, node_value->string_length);
                buffer[node_value->string_length] = 0;
                if (length) *length = node_value->string_length;
            }
            clear_value(node_value);
            clear_value(&work_value);
            return buffer;

        case TP_DECIMAL:
            if (node->decimal_value == 0) {
                buffer = malloc(1);
                if (!buffer) return 0;
                buffer[0] = 0;
                if (length) *length = 0;
                return buffer;
            } else {
                Context *context = node->context;
                decplugin *plugin = context->decimal_plugin;
                value *value = value_f();
                char *result_string;

                plugin->num_context = &(node->scope->num_context);
                plugin->syncNumericContext(plugin);
                plugin->decimalFromString(plugin, value, node->decimal_value);
                result_string = malloc(plugin->getRequiredStringSize(plugin, NULL));
                if (result_string) {
                    plugin->decimalToString(plugin, value, result_string);
                    if (length) *length = strlen(result_string);
                }
                clear_value(value);
                free(value);
                return result_string;
            }

        default:
            if (node->node_string) {
                buffer = malloc(node->node_string_length + 1);
                if (!buffer) return 0;
                memcpy(buffer, node->node_string, node->node_string_length);
                buffer[node->node_string_length] = 0;
                if (length) *length = node->node_string_length;
                return buffer;
            }
            buffer = malloc(1);
            if (!buffer) return 0;
            buffer[0] = 0;
            if (length) *length = 0;
            return buffer;
    }
}

static int compare_effective_strings(ASTNode *node1, ASTNode *node2) {
    char *left;
    char *right;
    size_t left_length;
    size_t right_length;
    int cmp;

    left = constant_node_to_effective_string(node1, &left_length);
    right = constant_node_to_effective_string(node2, &right_length);
    if (!left || !right) {
        if (left) free(left);
        if (right) free(right);
        return 0;
    }

    cmp = memcmp(left, right, MIN(left_length, right_length));
    free(left);
    free(right);

    if (cmp != 0) return cmp > 0 ? 1 : -1;
    if (left_length > right_length) return 1;
    if (left_length < right_length) return -1;
    return 0;
}

static int compare_padded_strings(const char *left, size_t left_length, const char *right, size_t right_length) {
    size_t max_length = left_length > right_length ? left_length : right_length;
    size_t i;

    for (i = 0; i < max_length; i++) {
        unsigned char left_ch = i < left_length ? (unsigned char) left[i] : (unsigned char) ' ';
        unsigned char right_ch = i < right_length ? (unsigned char) right[i] : (unsigned char) ' ';
        if (left_ch != right_ch) return left_ch > right_ch ? 1 : -1;
    }

    return 0;
}

static int compare_loose_effective_strings(ASTNode *node1, ASTNode *node2) {
    char *left;
    char *right;
    size_t left_length;
    size_t right_length;
    double left_number;
    double right_number;
    int left_numeric;
    int right_numeric;
    int cmp;

    left = constant_node_to_effective_string(node1, &left_length);
    right = constant_node_to_effective_string(node2, &right_length);
    if (!left || !right) {
        if (left) free(left);
        if (right) free(right);
        return 0;
    }

    left_numeric = string2float(&left_number, left, left_length) == 0;
    right_numeric = string2float(&right_number, right, right_length) == 0;

    if (left_numeric && right_numeric) {
        if (left_number > right_number) cmp = 1;
        else if (left_number < right_number) cmp = -1;
        else cmp = 0;
    } else {
        cmp = compare_padded_strings(left, left_length, right, right_length);
    }

    free(left);
    free(right);
    return cmp;
}

static int compare_standard_constants(ASTNode *node, ASTNode *child1, ASTNode *child2) {
    if (child1->target_type == TP_STRING || child2->target_type == TP_STRING) {
        return compare_loose_effective_strings(child1, child2);
    }
    return compare_nodes(child1, child2, node->scope);
}

static int strict_string_compare_operand(ASTNode *node) {
    if (!node || !node->parent) return 0;

    switch (node->parent->node_type) {
        case OP_COMPARE_S_EQ:
        case OP_COMPARE_S_NEQ:
        case OP_COMPARE_S_GT:
        case OP_COMPARE_S_LT:
        case OP_COMPARE_S_GTE:
        case OP_COMPARE_S_LTE:
            return 1;

        default:
            return 0;
    }
}

/* Return true if the operator is comparison */
static int is_comparison_operator(NodeType type) {
    switch (type) {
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
            return 1;
        default:
            return 0;
    }
}

static int can_code_fold(ASTNode* node, int children) {
    ASTNode *child1 = 0, *child2 = 0, *child3 = 0;

    if (ast_hase(node)) return 0;
    if (node->node_type == CONSTANT) return 1; /* A constant IS folded */

    child1 = node->child;
    if (child1) child2 = child1->sibling;
    if (child2) child3 = child2->sibling;
    if ((child1 && ast_hase(child1)) ||
        (child2 && ast_hase(child2)) ||
        (child3 && ast_hase(child3))) return 0;

    /* Arity Check: Are any of the required children missing or NOT CONSTANT? */
    if (children >= 1) {
        if (!child1 || child1->node_type != CONSTANT) return 0;
    }
    if (children >= 2) {
        if (!child2 || child2->node_type != CONSTANT) return 0;
    }
    if (children >= 3) {
        if (!child3 || child3->node_type != CONSTANT) return 0;
    }

    /* Strict Numeric Safety Check */
    /* If the operation is arithmetic (returns number) or comparison,
       we must respect the numeric context (digits, form, fuzz, etc).
       If any context setting is INHERITED, we cannot fold because
       runtime values might differ from build-time defaults. */
    int check_context = 0;
    if (node->value_type == TP_DECIMAL ||
        node->value_type == TP_FLOAT ||
        node->value_type == TP_INTEGER) {
        check_context = 1;
    }
    if (is_comparison_operator(node->node_type)) {
        check_context = 1;
    }

    if (check_context) {
        if (!node->scope) return 0; /* No scope means context unknown -> unsafe */
        numeric_context *ctx = &(node->scope->num_context);

        /* DIGITS: If digits == -1 (Inherited) -> NO FOLD */
        if (ctx->digits == -1) return 0;

        /* STANDARD: If standard is Inherited/Unknown -> NO FOLD */
        if (ctx->standard == NUMERIC_STANDARD_INHERIT) return 0;

        /* FORM: If form is Inherited -> NO FOLD */
        if (ctx->form == NUMERIC_FORM_INHERIT) return 0;

        /* CASE: If casetype is Inherited -> NO FOLD */
        if (ctx->casetype == CASE_INHERIT) return 0;

        /* FUZZ: If fuzz == -1 and it is a comparison -> NO FOLD */
        if (is_comparison_operator(node->node_type)) {
            if (ctx->fuzz == -1) return 0;
        }
    }

    return 1;
}

/* Step 1
 * - Constant Folding
 */
static walker_result opt1_walker(walker_direction direction,
                                  ASTNode* node,
                                  void *pload) {

    Payload* payload = (Payload*)pload;
    ASTNode *child1, *child2, *child3, *keep_node;
    char* buffer;
    size_t buffer_length;
    int can_do_code_folding = 1;
    int compare;
    int index;

    if (direction == in) {
        /* IN - TOP DOWN */
        payload->current_scope = node->scope;
    }
    else {
        /* OUT - BOTTOM UP */
        child1 = node->child;
        if (child1) child2 = child1->sibling;
        else child2 = NULL;
        if (child2) child3 = child2->sibling;
        else child3 = NULL;

        if (node->node_type == IF) {
            if (child1 && child1->node_type == CONSTANT) {
                /* Evaluate IF statement */
                if (child1->int_value) keep_node = child2; /* true -> THEN */
                else keep_node = child3; /* false -> ELSE */
                if (keep_node && keep_node->node_type != NOP) {
                    ast_rpl(node, keep_node);
                }
                else {
                    /* Just a NOP - prune the whole if node from the tree */
                    ast_prun(node);
                }
                payload->changed = 1;
            }
        }

        else if (node->node_type == OP_AND) {
            /* Are both operands constants? - If so fold */
            if (child1->node_type == CONSTANT && child2->node_type == CONSTANT)
                rewrite_to_boolean_constant(node, payload,
                                            child1->int_value &&
                                            child2->int_value);

            /* If child1 is constant - either fold or prune */
            else if (child1->node_type == CONSTANT) {
                if (child1->int_value) {
                    /* The result == child2 */
                    ast_rpl(node, child2);
                    payload->changed = 1;
                }
                else {
                    /* The result must be false */
                    rewrite_to_boolean_constant(node, payload,0);
                }
            }

            /* If child2 is constant - either fold or prune */
            else if (child2->node_type == CONSTANT) {
                if (child2->int_value) {
                    /* The result == child1 */
                    ast_rpl(node, child1);
                    payload->changed = 1;
                }
                else {
                    /* The result must be false */
                    rewrite_to_boolean_constant(node, payload,0);
                }
            }
        }

        else if (node->node_type == OP_OR) {
            /* Are both operands constants? - If so fold */
            if (child1->node_type == CONSTANT && child2->node_type == CONSTANT)
                rewrite_to_boolean_constant(node, payload,
                                            child1->int_value ||
                                            child2->int_value);

            /* If child1 is constant - either fold or prune */
            else if (child1->node_type == CONSTANT) {
                if (child1->int_value) {
                    /* The result must be true */
                    rewrite_to_boolean_constant(node, payload,1);
                }
                else {
                    /* The result == child2 */
                    ast_rpl(node, child2);
                    payload->changed = 1;
                }
            }

            /* If child2 is constant - either fold or prune */
            else if (child2->node_type == CONSTANT) {
                if (child2->int_value) {
                    /* The result must be true */
                    rewrite_to_boolean_constant(node, payload,1);
                }
                else {

                    /* The result == child1 */
                    ast_rpl(node, child1);
                    payload->changed = 1;
                }
            }
        }

        else if (node->node_type == OP_XOR) {
            /* Are both operands constants? - If so fold */
            if (child1->node_type == CONSTANT && child2->node_type == CONSTANT)
                rewrite_to_boolean_constant(node, payload,
                                            (child1->int_value != 0) !=
                                            (child2->int_value != 0));

            /* x XOR 0 == x, once operands have been boolean-targeted. */
            else if (child1->node_type == CONSTANT && !child1->int_value) {
                ast_rpl(node, child2);
                payload->changed = 1;
            }

            else if (child2->node_type == CONSTANT && !child2->int_value) {
                ast_rpl(node, child1);
                payload->changed = 1;
            }
        }

        else {
            /* 'Normal' Cases */

            /* Determine arity */
            int arity = 0;
            if (child1) arity++;
            if (child2) arity++;
            if (child3) arity++;
            if (node->node_type == OP_TYPE_CAST) arity = 1;

            can_do_code_folding = can_code_fold(node, arity);

            if (can_do_code_folding)
                switch (node->node_type) {
                    case OP_TYPE_CAST: {
                        if (child1 && child2 &&
                            (child1->node_type == CONSTANT ||
                             child1->node_type == STRING ||
                             child1->node_type == BINARY ||
                             child1->node_type == FLOAT ||
                             child1->node_type == DECIMAL ||
                             child1->node_type == INTEGER)) {
                            ValueType consumer_type = node->target_type;
                            node->target_type = child2->target_type;
                            switch (child1->value_type) {
                                case TP_STRING:
                                    buffer = malloc(child1->node_string_length ? child1->node_string_length : 1);
                                    if (buffer && child1->node_string_length) {
                                        memcpy(buffer, child1->node_string, child1->node_string_length);
                                    }
                                    if (!buffer) {
                                        mknd_err(node, "BAD_CONVERSION");
                                        break;
                                    }
                                    rewrite_to_string_constant(node, payload, buffer, child1->node_string_length);
                                    break;

                                case TP_BINARY:
                                    buffer = malloc(child1->node_string_length ? child1->node_string_length : 1);
                                    if (buffer && child1->node_string_length) {
                                        memcpy(buffer, child1->node_string, child1->node_string_length);
                                    }
                                    if (!buffer) {
                                        mknd_err(node, "BAD_CONVERSION");
                                        break;
                                    }
                                    rewrite_to_binary_constant(node, payload, buffer, child1->node_string_length);
                                    break;

                                case TP_FLOAT:
                                    if (child1->node_type == FLOAT)
                                        rewrite_to_parsed_literal_constant(node, payload, child1, TP_FLOAT);
                                    else
                                        rewrite_to_float_constant(node, payload, child1->float_value);
                                    break;

                                case TP_DECIMAL:
                                    if (child1->node_type == DECIMAL) {
                                        rewrite_to_parsed_literal_constant(node, payload, child1, TP_DECIMAL);
                                    }
                                    else if (child1->decimal_value) {
                                        rewrite_to_decimal_constant(node, payload, child1->decimal_value);
                                    }
                                    break;

                                case TP_BOOLEAN:
                                case TP_INTEGER:
                                    if (child1->node_type == INTEGER)
                                        rewrite_to_parsed_literal_constant(node, payload, child1, TP_INTEGER);
                                    else
                                        rewrite_to_integer_constant(node, payload, child1->int_value);
                                    break;

                                default:
                                    break;
                            }
                            node->target_type = consumer_type;
                            if (node->node_type == CONSTANT && !ast_hase(node) &&
                                !(consumer_type == TP_STRING &&
                                  node->value_type != TP_STRING &&
                                  strict_string_compare_operand(node))) {
                                typed_constant_to_type(node, consumer_type);
                            }
                        }
                        break;
                    }

                    case OP_COMPARE_EQUAL:
                        compare = compare_standard_constants(node, child1, child2);
                        rewrite_to_boolean_constant(node, payload,
                                                    compare == 0);
                        break;

                    case OP_COMPARE_NEQ:
                        compare = compare_standard_constants(node, child1, child2);
                        rewrite_to_boolean_constant(node, payload,
                                                    compare != 0);
                        break;

                    case OP_COMPARE_GT:
                        compare = compare_standard_constants(node, child1, child2);
                        rewrite_to_boolean_constant(node, payload,
                                                    compare != CONSTANT_COMPARE_UNORDERED && compare > 0);
                        break;

                    case OP_COMPARE_LT:
                        compare = compare_standard_constants(node, child1, child2);
                        rewrite_to_boolean_constant(node, payload, compare < 0);
                        break;

                    case OP_COMPARE_GTE:
                        compare = compare_standard_constants(node, child1, child2);
                        rewrite_to_boolean_constant(node, payload,
                                                    compare != CONSTANT_COMPARE_UNORDERED && compare >= 0);
                        break;

                    case OP_COMPARE_LTE:
                        compare = compare_standard_constants(node, child1, child2);
                        rewrite_to_boolean_constant(node, payload,
                                                    compare <= 0);
                        break;

                    case OP_COMPARE_S_EQ:
                        compare = compare_effective_strings(child1, child2);
                        rewrite_to_boolean_constant(node, payload,
                                                    compare == 0);
                        break;

                    case OP_COMPARE_S_NEQ:
                        compare = compare_effective_strings(child1, child2);
                        rewrite_to_boolean_constant(node, payload,
                                                    compare != 0);
                        break;

                    case OP_COMPARE_S_GT:
                        compare = compare_effective_strings(child1, child2);
                        rewrite_to_boolean_constant(node, payload, compare > 0);
                        break;

                    case OP_COMPARE_S_LT:
                        compare = compare_effective_strings(child1, child2);
                        rewrite_to_boolean_constant(node, payload, compare < 0);
                        break;

                    case OP_COMPARE_S_GTE:
                        compare = compare_effective_strings(child1, child2);
                        rewrite_to_boolean_constant(node, payload,
                                                    compare >= 0);
                        break;

                    case OP_COMPARE_S_LTE:
                        compare = compare_effective_strings(child1, child2);
                        rewrite_to_boolean_constant(node, payload,
                                                    compare <= 0);
                        break;

                    case OP_SCONCAT:
                        if (node->value_type == TP_BINARY) break;
                        buffer_length =
                                child1->node_string_length +
                                child2->node_string_length + 1;
                        buffer = malloc(buffer_length);
                        if (!buffer) {
                            mknd_err(node, "OUT_OF_MEMORY");
                            break;
                        }
                        if (child1->node_string_length) {
                            memcpy(buffer, child1->node_string,
                                   child1->node_string_length);
                        }
                        buffer[child1->node_string_length] = ' ';
                        if (child2->node_string_length) {
                            memcpy(buffer + child1->node_string_length + 1,
                                   child2->node_string, child2->node_string_length);
                        }
                        rewrite_to_string_constant(node, payload, buffer,
                                                   buffer_length);
                        break;

                    case OP_CONCAT:
                        if (node->value_type == TP_BINARY) break;
                        buffer_length =
                                child1->node_string_length +
                                child2->node_string_length;
                        buffer = malloc(buffer_length ? buffer_length : 1);
                        if (!buffer) {
                            mknd_err(node, "OUT_OF_MEMORY");
                            break;
                        }
                        if (child1->node_string_length) {
                            memcpy(buffer, child1->node_string,
                                   child1->node_string_length);
                        }
                        if (child2->node_string_length) {
                            memcpy(buffer + child1->node_string_length,
                                   child2->node_string, child2->node_string_length);
                        }
                        rewrite_to_string_constant(node, payload, buffer,
                                                   buffer_length);
                        break;

                    case OP_ADD:
                        if (node->value_type == TP_FLOAT) {
                            rewrite_to_float_constant(node, payload,
                                                      child1->float_value +
                                                      child2->float_value);
                        }
                        else if (node->value_type == TP_DECIMAL) {
                            /* Decimal addition */
                            value* val1 = value_f();
                            value* val2 = value_f();
                            value* result = value_f();
                            Context* context = node->context;
                            decplugin* decplugin = context->decimal_plugin;
                            decplugin->num_context = &(node->scope->num_context);
                            decplugin->syncNumericContext(decplugin);
                            decplugin->decimalFromString(decplugin, val1, child1->decimal_value);
                            decplugin->decimalFromString(decplugin, val2, child2->decimal_value);
                            decplugin->decimalAdd(decplugin, result, val1, val2);
                            char* result_string = malloc(decplugin->getRequiredStringSize(decplugin, NULL) );
                            decplugin->decimalToString(decplugin, result, result_string);
                            rewrite_to_decimal_constant(node, payload, result_string);
                            free(result_string);
                            clear_value(val1);
                            free(val1);
                            clear_value(val2);
                            free(val2);
                            clear_value(result);
                            free(result);
                        }
                        else {
                            /* Must be integer */
                            rxinteger folded;
                            if (rxinteger_checked_add(child1->int_value, child2->int_value, &folded)) {
                                rewrite_to_integer_constant(node, payload, folded);
                            }
                            else mknd_err(node, "OVERFLOW_UNDERFLOW");
                        }
                        break;

                    case OP_MINUS:
                        if (node->value_type == TP_FLOAT) {
                            rewrite_to_float_constant(node, payload,
                                                      child1->float_value -
                                                      child2->float_value);
                        }
                        else if (node->value_type == TP_DECIMAL) {
                            /* Decimal subtraction */
                            value* val1 = value_f();
                            value* val2 = value_f();
                            value* result = value_f();
                            Context* context = node->context;
                            decplugin* decplugin = context->decimal_plugin;
                            decplugin->num_context = &(node->scope->num_context);
                            decplugin->syncNumericContext(decplugin);
                            decplugin->decimalFromString(decplugin, val1, child1->decimal_value);
                            decplugin->decimalFromString(decplugin, val2, child2->decimal_value);
                            decplugin->decimalSub(decplugin, result, val1, val2);
                            char* result_string = malloc(decplugin->getRequiredStringSize(decplugin, NULL) );
                            decplugin->decimalToString(decplugin, result, result_string);
                            rewrite_to_decimal_constant(node, payload, result_string);
                            free(result_string);
                            clear_value(val1);
                            free(val1);
                            clear_value(val2);
                            free(val2);
                            clear_value(result);
                            free(result);
                        }
                        else {
                            rxinteger folded;
                            if (rxinteger_checked_sub(child1->int_value, child2->int_value, &folded)) {
                                rewrite_to_integer_constant(node, payload, folded);
                            }
                            else mknd_err(node, "OVERFLOW_UNDERFLOW");
                        }
                        break;

                    case OP_MULT:
                        if (node->value_type == TP_FLOAT) {
                            rewrite_to_float_constant(node, payload,
                                                      child1->float_value *
                                                      child2->float_value);
                        }
                        else if (node->value_type == TP_DECIMAL) {
                            /* Decimal multiplication */
                            value* val1 = value_f();
                            value* val2 = value_f();
                            value* result = value_f();
                            Context* context = node->context;
                            decplugin* decplugin = context->decimal_plugin;
                            decplugin->num_context = &(node->scope->num_context);
                            decplugin->syncNumericContext(decplugin);
                            decplugin->decimalFromString(decplugin, val1, child1->decimal_value);
                            decplugin->decimalFromString(decplugin, val2, child2->decimal_value);
                            decplugin->decimalMul(decplugin, result, val1, val2);
                            char* result_string = malloc(decplugin->getRequiredStringSize(decplugin, NULL) );
                            decplugin->decimalToString(decplugin, result, result_string);
                            rewrite_to_decimal_constant(node, payload, result_string);
                            free(result_string);
                            clear_value(val1);
                            free(val1);
                            clear_value(val2);
                            free(val2);
                            clear_value(result);
                            free(result);
                        }
                        else {
                            rxinteger folded;
                            if (rxinteger_checked_mul(child1->int_value, child2->int_value, &folded)) {
                                rewrite_to_integer_constant(node, payload, folded);
                            }
                            else mknd_err(node, "OVERFLOW_UNDERFLOW");
                        }
                        break;

                    case OP_POWER:
                        if (node->value_type == TP_FLOAT) {
                            rewrite_to_float_constant(node, payload,
                                                      pow(child1->float_value,
                                                          child2->float_value));
                        }
                        else if (node->value_type == TP_DECIMAL) {
                            /* Decimal power */
                            value* val1 = value_f();
                            value* val2 = value_f();
                            value* result = value_f();
                            Context* context = node->context;
                            decplugin* decplugin = context->decimal_plugin;
                            decplugin->num_context = &(node->scope->num_context);
                            decplugin->syncNumericContext(decplugin);
                            decplugin->decimalFromString(decplugin, val1, child1->decimal_value);
                            decplugin->decimalFromString(decplugin, val2, child2->decimal_value);
                            decplugin->decimalPow(decplugin, result, val1, val2);
                            char* result_string = malloc(decplugin->getRequiredStringSize(decplugin, NULL) );
                            decplugin->decimalToString(decplugin, result, result_string);
                            rewrite_to_decimal_constant(node, payload, result_string);
                            free(result_string);
                            clear_value(val1);
                            free(val1);
                            clear_value(val2);
                            free(val2);
                            clear_value(result);
                            free(result);
                        }
                        else {
                            rxinteger folded;
                            if (rxinteger_checked_pow(child1->int_value, child2->int_value, &folded)) {
                                rewrite_to_integer_constant(node, payload, folded);
                            }
                            else mknd_err(node, "OVERFLOW_UNDERFLOW");
                        }
                        break;

                    case OP_DIV:
                        if (node->value_type == TP_FLOAT) {
                            rewrite_to_float_constant(node, payload,
                                                      child1->float_value /
                                                      child2->float_value);
                        }
                        else if (node->value_type == TP_DECIMAL) {
                            /* Decimal division */
                            value* val1 = value_f();
                            value* val2 = value_f();
                            value* result = value_f();
                            Context* context = node->context;
                            decplugin* decplugin = context->decimal_plugin;
                            decplugin->num_context = &(node->scope->num_context);
                            decplugin->syncNumericContext(decplugin);
                            decplugin->decimalFromString(decplugin, val1, child1->decimal_value);
                            decplugin->decimalFromString(decplugin, val2, child2->decimal_value);
                            decplugin->decimalDiv(decplugin, result, val1, val2);
                            char* result_string = malloc(decplugin->getRequiredStringSize(decplugin, NULL) );
                            decplugin->decimalToString(decplugin, result, result_string);
                            rewrite_to_decimal_constant(node, payload, result_string);
                            free(result_string);
                            clear_value(val1);
                            free(val1);
                            clear_value(val2);
                            free(val2);
                            clear_value(result);
                            free(result);
                        }
                        else {
                            /* Never Happens */
                            if (child2->int_value == 0) mknd_err(node, "DIVISION_BY_ZERO");
                            else if (child1->int_value == RXINTEGER_MIN && child2->int_value == -1) {
                                mknd_err(node, "OVERFLOW_UNDERFLOW");
                            }
                            else rewrite_to_integer_constant(node, payload,
                                                             child1->int_value / child2->int_value);
                        }
                        break;

                    case OP_IDIV:
                        if (node->value_type == TP_FLOAT) {
                            // The result in truncated to an integer
                            rewrite_to_float_constant(node, payload, trunc(child1->float_value / child2->float_value));
                        }
                        else if (node->value_type == TP_DECIMAL) {
                            /* Decimal integer division */
                            value* val1 = value_f();
                            value* val2 = value_f();
                            value* result = value_f();
                            double dresult;
                            Context* context = node->context;
                            decplugin* decplugin = context->decimal_plugin;
                            decplugin->num_context = &(node->scope->num_context);
                            decplugin->syncNumericContext(decplugin);
                            decplugin->decimalFromString(decplugin, val1, child1->decimal_value);
                            decplugin->decimalFromString(decplugin, val2, child2->decimal_value);
                            decplugin->decimalDiv(decplugin, result, val1, val2);
                            // Truncate the result to an integer
                            decplugin->decimalTruncate(decplugin, result, result);
                            // Convert to String
                            char* result_string = malloc(decplugin->getRequiredStringSize(decplugin, NULL) );
                            decplugin->decimalToString(decplugin, result, result_string);
                            rewrite_to_decimal_constant(node, payload, result_string);
                            clear_value(val1);
                            free(val1);
                            clear_value(val2);
                            free(val2);
                            clear_value(result);
                            free(result);
                            free(result_string);
                        }
                        else { /* Must be integer */
                            if (child2->int_value == 0) mknd_err(node, "DIVISION_BY_ZERO");
                            else if (child1->int_value == RXINTEGER_MIN && child2->int_value == -1) {
                                mknd_err(node, "OVERFLOW_UNDERFLOW");
                            }
                            else rewrite_to_integer_constant(node, payload,
                                                             child1->int_value / child2->int_value);
                        }
                        break;

                    case OP_MOD:
                        if (node->value_type == TP_FLOAT) {
                            rewrite_to_float_constant(node, payload,
                                                      fmod(child1->float_value,
                                                           child2->float_value));
                        }
                        else if (node->value_type == TP_DECIMAL) {
                            /* Decimal modulo */
                            value* val1 = value_f();
                            value* val2 = value_f();
                            value* result = value_f();
                            Context* context = node->context;
                            decplugin* decplugin = context->decimal_plugin;
                            decplugin->num_context = &(node->scope->num_context);
                            decplugin->syncNumericContext(decplugin);
                            decplugin->decimalFromString(decplugin, val1, child1->decimal_value);
                            decplugin->decimalFromString(decplugin, val2, child2->decimal_value);
                            // Calculate the integer division first
                            decplugin->decimalDiv(decplugin, result, val1, val2);
                            // Truncate the result to an integer
                            decplugin->decimalTruncate(decplugin, result, result);
                            // Now calculate the modulo
                            decplugin->decimalMul(decplugin, result, val2, result);
                            decplugin->decimalSub(decplugin, result, val1, result);
                            char* result_string = malloc(decplugin->getRequiredStringSize(decplugin, NULL) );
                            decplugin->decimalToString(decplugin, result, result_string);
                            rewrite_to_decimal_constant(node, payload, result_string);
                            free(result_string);
                            clear_value(val1);
                            free(val1);
                            clear_value(val2);
                            free(val2);
                            clear_value(result);
                            free(result);
                        }
                        else {
                            /* Must be integer */
                            if (child2->int_value == 0) mknd_err(node, "DIVISION_BY_ZERO");
                            else if (child1->int_value == RXINTEGER_MIN && child2->int_value == -1) {
                                mknd_err(node, "OVERFLOW_UNDERFLOW");
                            }
                            else rewrite_to_integer_constant(node, payload,
                                                             child1->int_value % child2->int_value);
                        }
                        break;

                    case OP_BIT_AND:
                        rewrite_to_integer_constant(node, payload,
                                                    child1->int_value &
                                                    child2->int_value);
                        break;

                    case OP_BIT_OR:
                        rewrite_to_integer_constant(node, payload,
                                                    child1->int_value |
                                                    child2->int_value);
                        break;

                    case OP_BIT_XOR:
                        rewrite_to_integer_constant(node, payload,
                                                    child1->int_value ^
                                                    child2->int_value);
                        break;

                    case OP_BIT_NOT:
                        rewrite_to_integer_constant(node, payload,
                                                    ~child1->int_value);
                        break;

                    case OP_FLAG_HAS:
                        rewrite_to_boolean_constant(node, payload,
                                                    (child1->int_value &
                                                     child2->int_value) != 0);
                        break;

                    case OP_NOT:
                        if (node->value_type == TP_FLOAT) {
                            rewrite_to_boolean_constant(node, payload,
                                                            child1->float_value ==
                                                            0.0);
                        }
                        else if (node->value_type == TP_DECIMAL) {
                            /* Decimal NOT */
                            value* val1 = value_f();
                            value* zero = value_f();
                            int result;
                            Context* context = node->context;
                            decplugin* decplugin = context->decimal_plugin;
                            decplugin->num_context = &(node->scope->num_context);
                            decplugin->syncNumericContext(decplugin);
                            decplugin->decimalFromString(decplugin, zero, "0");
                            decplugin->decimalFromString(decplugin, val1, child1->decimal_value);
                            result = decplugin->decimalCompare(decplugin, val1, zero);
                            rewrite_to_boolean_constant(node, payload, result == 0);
                            clear_value(val1);
                            free(val1);
                            clear_value(zero);
                            free(zero);
                        }
                        else {
                            rewrite_to_boolean_constant(node, payload,
                                                            child1->int_value ==
                                                            0);
                        }
                        break;

                    case OP_NEG:
                        if (node->value_type == TP_FLOAT) {
                            /* Match emitted FMULT, including NaN sign/payload
                             * propagation and signaling-NaN quieting. Prevent
                             * the host C optimizer substituting unary minus. */
                            volatile double multiplier = -1.0;
                            rewrite_to_float_constant(node, payload,
                                                          child1->float_value * multiplier);
                        }
                        else if (node->value_type == TP_DECIMAL) {
                            /* Decimal negation */
                            value* val1 = value_f();
                            Context* context = node->context;
                            decplugin* decplugin = context->decimal_plugin;
                            decplugin->num_context = &(node->scope->num_context);
                            decplugin->syncNumericContext(decplugin);
                            decplugin->decimalFromString(decplugin, val1, child1->decimal_value);
                            decplugin->decimalNeg(decplugin, val1, val1);
                            char* result_string = malloc(decplugin->getRequiredStringSize(decplugin, NULL) );
                            decplugin->decimalToString(decplugin, val1, result_string);
                            rewrite_to_decimal_constant(node, payload, result_string);
                            free(result_string);
                            clear_value(val1);
                            free(val1);
                        }
                        else {
                            rxinteger folded;
                            if (is_rxinteger_min_magnitude_literal(child1)) {
                                rewrite_to_integer_constant(node, payload, RXINTEGER_MIN);
                            }
                            else if (rxinteger_checked_neg(child1->int_value, &folded)) {
                                rewrite_to_integer_constant(node, payload, folded);
                            }
                            else mknd_err(node, "OVERFLOW_UNDERFLOW");
                        }
                        break;

                    case OP_PLUS:
                        if (node->value_type == TP_FLOAT) {
                            rewrite_to_float_constant(node, payload,
                                                          child1->float_value);
                        }
                        else if (node->value_type == TP_DECIMAL) {
                            /* To ensure correct significant digits, we need to
                             * convert to a decimal number and back */
                            value* val1 = value_f();
                            Context* context = node->context;
                            decplugin* decplugin = context->decimal_plugin;
                            decplugin->num_context = &(node->scope->num_context);
                            decplugin->syncNumericContext(decplugin);
                            decplugin->decimalFromString(decplugin, val1, child1->decimal_value);
                            char* result_string = malloc(decplugin->getRequiredStringSize(decplugin, NULL) );
                            decplugin->decimalToString(decplugin, val1, result_string);
                            rewrite_to_decimal_constant(node, payload, result_string);
                            free(result_string);
                            clear_value(val1);
                            free(val1);
                        }
                        else {
                            /* Must be integer */
                            rewrite_to_integer_constant(node, payload,
                                                            child1->int_value);
                        }
                        break;

                    case CONST_SYMBOL: /* Should not be being used in the AST at this stage - but for safety */
                    case FLOAT:
                    case DECIMAL:
                    case INTEGER:
                    case BINARY:
                    case STRING: {
                        ValueType literal_type;
                        NodeType literal_node_type;

                        literal_node_type = node->node_type;
                        node->node_type = CONSTANT;
                        {
                            ValueType target_type = node->target_type;
                            literal_type = node->value_type == TP_BINARY ? TP_BINARY : TP_STRING;
                            if (node->value_type == TP_DECIMAL) literal_type = TP_DECIMAL;
                            else literal_node_value_type(literal_node_type, &literal_type);
                            if (literal_type != TP_BINARY) {
                                node->value_type = TP_STRING;
                                parse_numeric_literal(node, literal_type);
                            }
                            node->target_type = target_type;
                            if (!(target_type == TP_STRING && literal_type != TP_STRING &&
                                  strict_string_compare_operand(node)))
                                typed_constant_to_type(node, target_type);
                        }
                        update_string(node);
                        payload->changed = 1;
                        break;
                    }

                    case CONSTANT:
                        // TODO - This logic validates that a constant is in range if it is a array subscript - is this this right place for it?
                        /* Check for array out of range errors */
                        if ( node->parent &&
                             ( node->parent->node_type == VAR_REFERENCE ||
                               node->parent->node_type == VAR_TARGET ||
                               node->parent->node_type == VAR_SYMBOL ) ) {
                            if (node->target_type == TP_INTEGER) {
                                Symbol *array_symbol = node->parent->symbolNode
                                        ? node->parent->symbolNode->symbol : 0;
                                index = ast_chdi(node);
                                /* This fold also runs before validation has finished.
                                 * Missing import/type information must reach its
                                 * diagnostic rather than indexing absent bounds. */
                                if (array_symbol && index >= 0 &&
                                    (size_t)index < array_symbol->value_dims &&
                                    array_symbol->dim_base && array_symbol->dim_elements) {
                                    if (node->int_value < array_symbol->dim_base[index]) {
                                        mknd_err(node, "OUT_OF_RANGE");
                                    } else if (array_symbol->dim_elements[index] &&
                                               node->int_value > (rxinteger)array_symbol->dim_base[index] +
                                                       array_symbol->dim_elements[index] - 1) {
                                        mknd_err(node, "OUT_OF_RANGE");
                                    }
                                }
                            }
                        }
                        else if (node->parent && (node->parent->node_type == OP_ARG_VALUE || node->parent->node_type == OP_ARG_IX_EXISTS)) {
                            if (node->target_type == TP_INTEGER) { /* This 'must' be true */
                                if (node->int_value < 1)
                                    mknd_err(node, "OUT_OF_RANGE");
                            }
                        }
                        break;

                    default:;
                }
        }

        payload->current_scope = node->scope;
    }

    return result_normal;
}

/* Evaluate proved Level B bodies before inlining destroys their callable
 * identity. Actual expressions are reduced with the ordinary typed constant
 * folder first; the bounded evaluator then accepts only an all-constant,
 * non-signalling path through admitted language and RXAS semantics. Any
 * rejection leaves the complete Level B call for normal inlining/fallback. */
static walker_result partial_call_walker(walker_direction direction,
                                         ASTNode *node,
                                         void *pload) {
    Payload *payload;
    ASTNode *actual;
    RxcpPartialCallResult result;

    if (direction == in || !node || node->node_type != FUNCTION) return result_normal;

    payload = (Payload *)pload;
    for (actual = node->child; actual; actual = actual->sibling) {
        if (actual->node_type != NOVAL) ast_wlkr(actual, opt1_walker, payload);
    }

    if (!rxcp_partial_call_evaluate(payload->context, node, &result)) {
        return result_normal;
    }

    /* Validate the complete replacement before detaching the proved call. A
     * future evaluator extension must never turn an unsupported representation
     * into an empty or partially rewritten AST node. */
    if ((result.type == TP_STRING && !result.string_value) ||
        (result.type == TP_DECIMAL && !result.decimal_value) ||
        (result.type != TP_STRING && result.type != TP_INTEGER &&
         result.type != TP_BOOLEAN && result.type != TP_FLOAT &&
         result.type != TP_DECIMAL)) {
        rxcp_partial_call_result_clear(&result);
        return result_normal;
    }

    rxcp_remap_disconnect_subtree_symbols(node);
    node->association = 0;
    switch (result.type) {
        case TP_STRING:
            rewrite_to_string_constant(node, payload,
                                       result.string_value,
                                       result.string_length);
            result.string_value = 0;
            break;
        case TP_INTEGER:
            rewrite_to_integer_constant(node, payload, result.int_value);
            break;
        case TP_BOOLEAN:
            rewrite_to_boolean_constant(node, payload,
                                        result.int_value != 0);
            break;
        case TP_FLOAT:
            rewrite_to_float_constant(node, payload, result.float_value);
            break;
        case TP_DECIMAL:
            rewrite_to_decimal_constant(node, payload, result.decimal_value);
            break;
        default:
            /* Guarded above; retained for compiler exhaustiveness. */
            break;
    }
    rxcp_partial_call_result_clear(&result);
    return result_normal;
}


static int constant_definition_for_symbol(Symbol *symbol, ASTNode **target_out, ASTNode **value_out) {
    size_t i;

    if (target_out) *target_out = 0;
    if (value_out) *value_out = 0;
    if (!symbol) return 0;

    for (i = 0; i < sym_nond(symbol); i++) {
        ASTNode *node = sym_trnd(symbol, i)->node;
        if (node && node->node_type == VAR_TARGET &&
            node->parent && node->parent->node_type == CONSTANT_DEF) {
            if (target_out) *target_out = node;
            if (value_out) *value_out = node->sibling;
            return 1;
        }
    }

    return 0;
}

static int can_capture_constant_value(ASTNode *node) {
    if (!node) return 0;
    if (node->value_type == TP_UNKNOWN || node->value_type == TP_VOID) return 0;

    switch (node->node_type) {
        case CONSTANT:
        case STRING:
        case BINARY:
        case FLOAT:
        case DECIMAL:
        case INTEGER:
            return 1;

        default:
            return 0;
    }
}

static int constant_symbol_use_keeps_identifier(ASTNode *node) {
    return node &&
           (node->node_type == INSTRUCTIONS ||
            (node->parent && node->parent->node_type == EXPOSED));
}

static OperandType constant_substitution_assembler_operand_type(ASTNode *node,
                                                                Symbol *symbol,
                                                                ValueType replacement_type) {
    ValueType type;

    if (node && node->symbolNode && node->symbolNode->symbol == symbol) {
        type = replacement_type;
    } else if (node && node->node_type == CONSTANT) {
        type = node->target_type != TP_UNKNOWN ? node->target_type : node->value_type;
    } else if (node) {
        switch (node->node_type) {
            case INTEGER: return OP_INT;
            case FLOAT: return OP_FLOAT;
            case DECIMAL: return OP_DECIMAL;
            case STRING: return OP_STRING;
            case BINARY: return OP_BINARY;
            case FUNC_SYMBOL: return OP_FUNC;
            default: return OP_REG;
        }
    } else {
        return OP_NONE;
    }

    switch (type) {
        case TP_BOOLEAN:
        case TP_INTEGER: return OP_INT;
        case TP_FLOAT: return OP_FLOAT;
        case TP_DECIMAL: return OP_DECIMAL;
        case TP_STRING: return OP_STRING;
        case TP_BINARY: return OP_BINARY;
        default: return OP_REG;
    }
}

/* Resolve one validated source instruction through the canonical catalogue.
 * The optional replacement is also used by immediate-form legality checks. */
static const OpInfo *constant_assembler_form(ASTNode *assembler,
                                            Symbol *symbol,
                                            ValueType replacement_type) {
    ASTNode *child;
    OperandType *types;
    size_t operand_count = 0, operand_index = 0;
    char *name, *cursor;
    const OpInfo *instruction;

    if (!assembler || assembler->node_type != ASSEMBLER ||
        !assembler->node_string) return NULL;
    for (child = assembler->child; child; child = child->sibling) operand_count++;
    types = operand_count ? malloc(operand_count * sizeof(*types)) : NULL;
    if (operand_count && !types) return NULL;
    for (child = assembler->child; child; child = child->sibling) {
        types[operand_index++] = constant_substitution_assembler_operand_type(
                child, symbol, replacement_type);
    }
    name = malloc(assembler->node_string_length + 1);
    if (!name) {
        free(types);
        return NULL;
    }
    memcpy(name, assembler->node_string, assembler->node_string_length);
    name[assembler->node_string_length] = 0;
    for (cursor = name; *cursor; cursor++) *cursor = (char)tolower((unsigned char)*cursor);
    instruction = src_instv(name, types, operand_count);
    free(name);
    free(types);
    return instruction;
}

/* Inlining introduces ordinary assignments after the final assembler
 * validation pass. Constant propagation may remove one of those assignments,
 * but only when every affected assembler statement has a legal immediate
 * form. A read-only RXAS operand is not necessarily an immediate operand. */
static int constant_substitution_preserves_assembler_forms(Symbol *symbol,
                                                           ValueType replacement_type) {
    size_t i;

    if (!symbol) return 1;
    for (i = 0; i < sym_nond(symbol); i++) {
        ASTNode *use = sym_trnd(symbol, i)->node;
        if (!use || !use->parent || use->parent->node_type != ASSEMBLER) continue;
        if (!constant_assembler_form(use->parent, symbol, replacement_type)) return 0;
    }
    return 1;
}

/* After inlining, a call-site constant actual (such as sentinel 0 in isRed(0))
 * may bind a formal whose array/vararg indexing site is dynamically guarded by
 * an earlier branch (if node = 0 then return 0). Withhold post-inline literal
 * substitution when it would manufacture an out-of-range compile-time subscript
 * before dead-branch elimination; user-written constant subscripts were already
 * folded and diagnosed before inlining. */
static int constant_substitution_preserves_inlined_subscripts(Symbol *symbol,
                                                              ValueType replacement_type,
                                                              rxinteger int_value,
                                                              int post_inline) {
    size_t i;

    if (!post_inline || !symbol || replacement_type != TP_INTEGER) return 1;
    for (i = 0; i < sym_nond(symbol); i++) {
        ASTNode *use = sym_trnd(symbol, i)->node;
        ASTNode *parent;
        if (!use || !(parent = use->parent)) continue;
        if (parent->node_type == VAR_REFERENCE ||
            parent->node_type == VAR_TARGET ||
            parent->node_type == VAR_SYMBOL) {
            Symbol *array_symbol = parent->symbolNode ? parent->symbolNode->symbol : NULL;
            int ix = ast_chdi(use);
            if (array_symbol && ix >= 0 &&
                (size_t)ix < array_symbol->value_dims &&
                array_symbol->dim_base && array_symbol->dim_elements) {
                if (int_value < array_symbol->dim_base[ix]) return 0;
                if (array_symbol->dim_elements[ix] &&
                    int_value > (rxinteger)array_symbol->dim_base[ix] +
                                array_symbol->dim_elements[ix] - 1) {
                    return 0;
                }
            }
        } else if (parent->node_type == OP_ARG_VALUE ||
                   parent->node_type == OP_ARG_IX_EXISTS) {
            if (int_value < 1) return 0;
        }
    }
    return 1;
}

static void copy_string_payload_to_node(ASTNode *node, const char *string, size_t length) {
    char *buffer;

    buffer = malloc(length ? length : 1);
    if (!buffer) return;
    if (length) memcpy(buffer, string, length);
    else buffer[0] = 0;
    ast_sstr(node, buffer, length);
}

static void prepare_explicit_binary_constant_alias(Symbol *symbol, ASTNode *value_node) {
    char *alias_name;

    if (!symbol || !value_node || symbol->constant_alias ||
        value_node->value_type != TP_BINARY || !value_node->node_string ||
        symbol->creation_ordinal < 0) {
        return;
    }

    alias_name = mprintf("\xc2\xa7rxc.const.%d.%s",
                         symbol->creation_ordinal, symbol->name);
    if (!sym_set_constant_alias(symbol, alias_name, TP_BINARY,
                                value_node->node_string,
                                value_node->node_string_length)) {
        free(alias_name);
        RX_PANIC_OOM("capture explicit binary constant alias",
                     value_node->node_string_length + 1, 0);
    }
    free(alias_name);
}

static void borrow_constant_alias_payload(ASTNode *node, ConstantAlias *alias) {
    if (!node || !alias) return;
    if (node->free_node_string) free(node->node_string);
    node->node_string = alias->value;
    node->node_string_length = alias->value_length;
    node->free_node_string = 0;
}

static void copy_constant_value_to_symbol_nodes(Symbol *symbol, Payload *payload, ASTNode *value_node) {
    ValueType value_type;
    rxinteger int_value;
    int bool_value;
    double float_value;
    char *decimal_value;
    char *node_string;
    size_t node_string_length;
    size_t i;

    value_type = value_node->value_type;
    int_value = value_node->int_value;
    bool_value = value_node->bool_value;
    float_value = value_node->float_value;
    decimal_value = value_node->decimal_value;
    node_string = value_node->node_string;
    node_string_length = value_node->node_string_length;

    symbol->symbol_type = CONSTANT_SYMBOL;
    payload->changed = 1;

    for (i = 0; i < sym_nond(symbol); i++) {
        ASTNode *n = sym_trnd(symbol, i)->node;

        if (constant_symbol_use_keeps_identifier(n)) continue;

        n->node_type = CONSTANT;
        n->value_type = value_type;
        if (n->target_type == TP_UNKNOWN) n->target_type = value_type;
        n->int_value = int_value;
        n->float_value = float_value;
        n->bool_value = bool_value;

        if (decimal_value) {
            if (n->decimal_value) free(n->decimal_value);
            n->decimal_value = malloc(strlen(decimal_value) + 1);
            strcpy(n->decimal_value, decimal_value);
        }
        else {
            if (n->decimal_value) {
                free(n->decimal_value);
                n->decimal_value = 0;
            }
        }

        if (symbol->constant_alias &&
            symbol->constant_alias->type == value_type &&
            n->target_type == value_type) {
            borrow_constant_alias_payload(n, symbol->constant_alias);
        }
        else if (node_string) copy_string_payload_to_node(n, node_string, node_string_length);
        else if (n->free_node_string) {
            free(n->node_string);
            n->node_string = 0;
            n->node_string_length = 0;
            n->free_node_string = 0;
        }

        if (!(n->target_type == TP_STRING &&
              n->value_type != TP_STRING &&
              strict_string_compare_operand(n))) {
            if (n->value_type == TP_BINARY) binary_to_type(n, n->target_type);
            else typed_constant_to_type(n, n->target_type);
        }
        update_string(n);
        payload->changed = 1;
    }
}

static int symbol_has_non_declaration_write(Symbol *symbol, ASTNode *declaration_target, Context *context) {
    size_t i;
    int found = 0;

    for (i = 0; i < sym_nond(symbol); i++) {
        SymbolNode *symbol_node = sym_trnd(symbol, i);
        if (!symbol_node || !symbol_node->writeUsage) continue;
        if (symbol_node->node == declaration_target) continue;
        found = 1;
        if (context && context->is_final_pass) {
            mknd_err(symbol_node->node, "UPDATING_TAKEN_CONSTANT");
        }
    }

    return found;
}

static void explicit_constant_in_scope(Symbol *symbol, Payload *payload) {
    ASTNode *target_node;
    ASTNode *value_node;

    if (symbol->symbol_type == CONSTANT_SYMBOL) return;
    if (!constant_definition_for_symbol(symbol, &target_node, &value_node)) return;
    if (!value_node) return;

    if (symbol_has_non_declaration_write(symbol, target_node, payload->context)) {
        return;
    }

    if (symbol->value_dims ||
        symbol->type == TP_OBJECT ||
        symbol->type == TP_REFERENCE) {
        if (payload->context && payload->context->is_final_pass && !ast_hase(target_node)) {
            mknd_err(target_node, "CONSTANT_REQUIRES_CONSTANT_EXPRESSION");
        }
        return;
    }

    ast_wlkr(value_node, opt1_walker, payload);
    value_node = target_node->sibling;

    if (!can_capture_constant_value(value_node)) {
        if (payload->context && payload->context->is_final_pass) {
            mknd_err(target_node->parent, "CONSTANT_REQUIRES_CONSTANT_EXPRESSION");
        }
        return;
    }

    prepare_explicit_binary_constant_alias(symbol, value_node);
    copy_constant_value_to_symbol_nodes(symbol, payload, value_node);
    ast_prun(target_node->parent);
}

/* These entries can bypass an otherwise source-linear initializer. The native
 * flow overlay is built after this pass, so implicit promotion must withhold
 * the proof here rather than infer dominance from symbol-use order. */
static int implicit_constant_has_alternate_entry(ASTNode *node,
                                                  ASTNode *callable,
                                                  Symbol *symbol,
                                                  int private_local) {
    ASTNode *child;
    if (!node) return 0;
    if (node != callable &&
        (node->node_type == PROCEDURE || node->node_type == METHOD ||
         node->node_type == FACTORY || node->node_type == MATCH)) return 0;
    switch (node->node_type) {
        case LABEL: case FRAME_LABEL: case FRAME_BRANCH:
        case SIGNAL_BLOCK: case SIGNAL_HANDLER:
        case FRAME_HANDLER_ON: case FRAME_HANDLER_OFF:
        case LEVELC_SIGNAL:
            return 1;
        case ASSEMBLER: {
            const OpInfo *instruction = constant_assembler_form(node, NULL, TP_UNKNOWN);
            RxOpEffects effects;
            RxOpSignalContract signal;
            unsigned int bindings = RXOP_SEM_ALIAS_CREATE | RXOP_SEM_ALIAS_RELEASE |
                    RXOP_SEM_REFERENCE_CREATE | RXOP_SEM_REFERENCE_READ |
                    RXOP_SEM_REFERENCE_WRITE | RXOP_SEM_REFERENCE_RELEASE;
            if (!instruction || instruction->flow != FLOW_NEXT ||
                (instruction->flags & FLG_IMPLICIT_REG_USE)) return 1;
            effects = rxop_effects(instruction->opcode);
            signal = rxop_signal_contract(instruction->opcode);
            if (effects.semantics & (RXOP_SEM_LIFETIME_END | RXOP_SEM_INDIRECT_WRITE)) {
                Symbol *receiver = node->child && node->child->symbolNode
                        ? node->child->symbolNode->symbol : NULL;
                /* The factory owner already guarantees NULL before this
                 * synthetic resize. It is distinct owned object storage,
                 * not an alias/escape of the fresh private scalar formal. */
                if (!private_local || node->source_provenance != AST_SOURCE_SYNTHETIC ||
                    effects.semantics != (RXOP_SEM_LIFETIME_END | RXOP_SEM_INDIRECT_WRITE) ||
                    rxop_component_writes(instruction->opcode, 0) != RXOP_COMPONENT_ATTRIBUTE_COUNT ||
                    rxop_format_operand_type(instruction->format, 1) != OP_INT ||
                    !receiver || receiver == symbol || !receiver->is_factory ||
                    receiver->type != TP_OBJECT || receiver->scope != symbol->scope ||
                    receiver->inline_value_alias || receiver->has_reference_target ||
                    receiver->is_ref_arg) return 1;
            }
            if (effects.state != RXOP_EFFECT_CLASSIFIED ||
                effects.implicit != RXOP_IMPLICIT_NONE ||
                (effects.semantics & (RXOP_SEM_CALL | RXOP_SEM_DYNAMIC_CALL |
                    RXOP_SEM_RETURN | RXOP_SEM_INDIRECT_BRANCH | RXOP_SEM_OPAQUE)) ||
                rxop_callback_obligations(instruction->opcode) ||
                signal.state == RXOP_SIGNAL_STATE_UNKNOWN ||
                (signal.properties & (RXOP_SIGNAL_PROP_POLICY_WRITE |
                    RXOP_SIGNAL_PROP_PENDING_WRITE))) return 1;
            /* A failing guard is an outgoing edge, not an entry after init.
             * Exact pointer operations on other storage do not expose this
             * private scalar. A binding which names it still pins identity. */
            if (effects.semantics & bindings) {
                for (child = node->child; child; child = child->sibling) {
                    if (child->symbolNode && child->symbolNode->symbol == symbol) return 1;
                }
            }
            break;
        }
        default:
            break;
    }
    for (child = node->child; child; child = child->sibling) {
        if (implicit_constant_has_alternate_entry(child, callable, symbol, private_local)) return 1;
    }
    return 0;
}

/* A bounded structural dominance proof for implicit constants only. Check
 * each local in its actual owning instruction region, including fresh inline
 * bindings. Private locals may be initialized after unrelated earlier work,
 * but every substituted value use must still follow that direct initializer.
 * A conditional first write is not the declaration's default value. */
static int implicit_constant_entry_initializer(Symbol *symbol,
                                                ASTNode *initializer) {
    ASTNode *callable, *body, *region, *statement, *use, *top;
    size_t i;
    int found, private_local;

    if (!symbol || !initializer) return 0;
    callable = ast_proc(initializer);
    if (!callable) return 0;
    body = ast_chld(callable, INSTRUCTIONS, 0);
    if (!body) return 0;
    private_local = symbol->scope &&
                    (symbol->scope->type == SCOPE_PROCEDURE ||
                     symbol->scope->type == SCOPE_LOCAL) &&
                    !symbol->is_arg && !symbol->is_ref_arg &&
                    !symbol->exposed && !symbol->is_global_var &&
                    !symbol->has_reference_target && !symbol->inline_value_alias;
    if (initializer->parent != body) {
        /* A nested region can prove entry only for its own private symbol.
         * A conditional/loop first write to parent storage still fails here. */
        region = symbol->scope ? symbol->scope->defining_node : NULL;
        if (!region || !private_local) return 0;
        if (region->node_type == BLOCK_EXPR || region->node_type == DO) {
            body = ast_chld(region, INSTRUCTIONS, 0);
        } else if (region->node_type == INSTRUCTIONS) {
            body = region;
        } else if (region == callable && initializer->parent &&
                   initializer->parent->node_type == INSTRUCTIONS) {
            /* Constant IF folding can retain an unconditional instruction
             * carrier without moving its parent-owned symbols. Only plain
             * instruction ancestors connect this region to callable entry. */
            ASTNode *ancestor = initializer->parent;
            while (ancestor && ancestor != body && ancestor->node_type == INSTRUCTIONS)
                ancestor = ancestor->parent;
            if (ancestor != body) return 0;
            body = initializer->parent;
        } else return 0;
        if (!body || body->scope != symbol->scope ||
            initializer->parent != body) return 0;
    }
    if (implicit_constant_has_alternate_entry(body, callable, symbol, private_local)) return 0;
    for (statement = body->child; statement && statement != initializer;
         statement = statement->sibling) {
        switch (statement->node_type) {
            case DEFINE: case CONSTANT_DEF: case ARGS: case NOP:
                break;
            case ASSIGN:
                if ((!statement->child ||
                     statement->child->node_type != VAR_TARGET ||
                     !statement->child->sibling ||
                     statement->child->sibling->node_type != CONSTANT ||
                     statement->child->sibling->sibling) && !private_local) return 0;
                break;
            default:
                if (!private_local) return 0;
                break;
        }
    }
    if (!statement) return 0;
    for (i = 0; i < sym_nond(symbol); i++) {
        use = sym_trnd(symbol, i)->node;
        if (!use || !use->parent || ast_proc(use) != callable) return 0;
        if (use->parent == initializer && use->node_type == VAR_TARGET) continue;
        if (use->parent->node_type == DEFINE) {
            if (use->parent->parent != body) return 0;
            continue;
        }
        if (constant_symbol_use_keeps_identifier(use)) continue;
        top = use;
        while (top->parent && top->parent != body) top = top->parent;
        if (top->parent != body) return 0;
        found = 0;
        for (statement = initializer->sibling; statement;
             statement = statement->sibling) {
            if (statement == top) { found = 1; break; }
        }
        if (!found) return 0;
    }
    return 1;
}

/* Propagate constant symbols handler */
static void constant_symbols_in_scope(Symbol *symbol, void *pload) {
    /* TODO the logic here must be revisited once we have control flow analysis */
    Payload* payload = pload;
    ASTNode* n;
    ASTNode* m;
    ASTNode* value_node;
    size_t i;
    ValueType value_type;
    rxinteger int_value;
    int bool_value;
    double float_value;
    char *decimal_value;
    char *node_string;
    size_t node_string_length;

    if (payload->explicit_constants_only) {
        explicit_constant_in_scope(symbol, payload);
        return;
    }

    if (symbol->symbol_type == CONSTANT_SYMBOL) return; /* already done */
    if (symbol->scope && symbol->scope->type == SCOPE_CLASS) return; /* Attributes must not be optimized away */
    if (symbol->has_reference_target) return; /* Referenced storage is alias-observable */
    if (symbol->value_dims) return; /* Arrays are never constants */
    if (symbol->type == TP_BINARY || symbol->type == TP_OBJECT || symbol->type == TP_REFERENCE) return; /* Binary, objects and references are never constants */
    /* Decimal immediate operands are not pre-decoded constants in the VM.
     * Each execution allocates a temporary value, parses the literal through
     * the selected provider, and then clears and frees the value.  Replacing a
     * single-assignment decimal register therefore turns one conversion into
     * repeated work when the use is inside a loop.  Preserve the register and
     * its one-time initialization.  Explicit language constants have already
     * taken the separate explicit_constants_only path above. */
    if (symbol->type == TP_DECIMAL) return;
    if (!sym_nond(symbol)) return; /* No nodes - weird - return */


    n = sym_trnd(symbol, 0)->node;
    if (n->parent->node_type == ASSIGN  && n->node_type == VAR_TARGET && n->sibling->node_type == CONSTANT) {
        if (!implicit_constant_entry_initializer(symbol, n->parent)) return;
        /* OK this could be a constant symbol */
        value_node = n->sibling;
        /* Check to see if it is updated */
        for (i=1; i<sym_nond(symbol); i++) {
            if (sym_trnd(symbol, i)->writeUsage) return; /* Not a constant as it is updated */
        }
        value_type = value_node->value_type;
        int_value = value_node->int_value;
        bool_value = value_node->bool_value;
        float_value = value_node->float_value;
        decimal_value = value_node->decimal_value; /* Memory management is owned by the node */
        node_string = value_node->node_string;
        node_string_length = value_node->node_string_length;

        if (!constant_substitution_preserves_assembler_forms(symbol, value_type) ||
            !constant_substitution_preserves_inlined_subscripts(symbol, value_type, int_value, payload->post_inline)) return;

        /* Prune the original assignment from the tree */
        ast_prun(n->parent);
    }

    else if (n->parent->node_type == DEFINE) {
        /* OK - an explicit declaration, this could be a constant symbol */
        if (!implicit_constant_entry_initializer(symbol, n->parent)) return;

        /* After the "define" usage could be an "assign" - this is the value of the constant */
        if (sym_nond(symbol) < 2) m = 0;
        else m = sym_trnd(symbol,1)->node;
        if (m && m->parent->node_type == ASSIGN) {

            /* Check to see if it is updated - we check after the next node (i=2) because the first write is just
             * setting the initial value, but any writes after than mean it is not a constant */
            for (i=2; i<sym_nond(symbol); i++) {
                if (sym_trnd(symbol, i)->writeUsage) return; /* Not a constant as it is updated */
            }

            if (m->node_type == VAR_TARGET && m->sibling->node_type == CONSTANT) {
                if (!implicit_constant_entry_initializer(symbol, m->parent)) return;
                value_node = m->sibling;
                value_type = value_node->value_type;
                int_value = value_node->int_value;
                bool_value = value_node->bool_value;
                float_value = value_node->float_value;
                decimal_value = value_node->decimal_value; /* Memory management is owned by the node */
                node_string = value_node->node_string;
                node_string_length = value_node->node_string_length;

                if (!constant_substitution_preserves_assembler_forms(symbol, value_type) ||
                    !constant_substitution_preserves_inlined_subscripts(symbol, value_type, int_value, payload->post_inline)) return;

                /* Remove the assign */
                ast_prun(m->parent);

                /* Remove the define */
                m = sym_trnd(symbol,0)->node->parent;
                sym_dnd(symbol, 0);
                ast_prun(m);
            }
            else return; /* The assign is not a constant - so neither if the symbol */
        }

        else {

            /* Check to see if the symbol is updated */
            for (i=1; i<sym_nond(symbol); i++) {
                if (sym_trnd(symbol, i)->writeUsage) return; /* Not a constant as it is updated */
            }

            /* Otherwise the value is zero */
            value_node = n->sibling;
            value_type = value_node->value_type;
            int_value = 0;
            bool_value = 0;
            float_value = 0.0;
            decimal_value = "0.0"; /* Memory management is owned by the node - in this case this is on the stack */
            /* if type is string it is blank, else 0 */
            if (value_type == TP_STRING) {
                node_string = "";
                node_string_length = 0;
            }
            else {
                node_string = "0";
                node_string_length = 1;
            }

            if (!constant_substitution_preserves_assembler_forms(symbol, value_type) ||
                !constant_substitution_preserves_inlined_subscripts(symbol, value_type, int_value, payload->post_inline)) return;

            /* Remove the define */
            m = sym_trnd(symbol,0)->node->parent;
            ast_prun(m);
        }
    }

    else return;

    /* Set all the AST nodes to constants - copied from the value_node */
    symbol->symbol_type = CONSTANT_SYMBOL;
    payload->changed = 1;
    for (i=0; i<sym_nond(symbol); i++) {
        n = sym_trnd(symbol, i)->node;
        if (constant_symbol_use_keeps_identifier(n)) continue;
        n->node_type = CONSTANT;
        n->value_type = value_type;
        n->int_value = int_value;
        n->float_value = float_value;
        /* If the value is a decimal then we need to copy the string into a new malloc'd string */
        if (decimal_value) {
            if (n->decimal_value) free(n->decimal_value); /* Free the old one */
            n->decimal_value = malloc(strlen(decimal_value) + 1);
            strcpy(n->decimal_value, decimal_value);
        }
        else {
            if (n->decimal_value) {
                free(n->decimal_value);
                n->decimal_value = 0;
            }
        }
        n->bool_value = bool_value;
        if (n->free_node_string) {
            free(n->node_string);
            n->free_node_string = 0;
        }
        n->node_string = node_string;
        n->node_string_length = node_string_length;

        /* Patch up to the right target type */
        if (!(n->target_type == TP_STRING &&
              n->value_type != TP_STRING &&
              strict_string_compare_operand(n))) {
            typed_constant_to_type(n, n->target_type);
        }
        update_string(n);
        payload->changed = 1;
    }
}

/* Propagate constant symbols  */
static void propagete_constant_symbols(Scope* scope, Payload* payload) {
    int i;
    if (!scope) return;

    scp_4all(scope, constant_symbols_in_scope, payload);
    for (i=0; i < scp_noch(scope); i++) {
        propagete_constant_symbols(scp_chd(scope, i), payload);
    }
}

static void fold_and_propagate_constants(Context *context, Payload *payload) {
    if (!context || !context->ast || !payload) return;
    do {
        payload->changed = 0;
        ast_wlkr(context->ast, opt1_walker, (void *)payload);
        propagete_constant_symbols(context->ast->scope, payload);
    } while (payload->changed);
}

void propagate_explicit_constants(Context *context) {
    Payload payload;
    char changed = 0;

    if (!context || !context->ast || !context->ast->scope) return;

    payload.current_scope = 0;
    payload.context = context;
    payload.explicit_constants_only = 1;
    payload.post_inline = 0;

    do {
        payload.changed = 0;
        propagete_constant_symbols(context->ast->scope, &payload);
        if (payload.changed) changed = 1;
    } while (payload.changed);

    if (changed) {
        context->changed_flags |= FLAG_VAL_TRANS;
    }
}

/* Step 2
 * - Mark pass-by-value formals that are provably read-only so the emitter can
 *   reuse the incoming argument register instead of materialising a defensive
 *   local copy.
 *
 * This is semantic copy elision, not a type-based shortcut and not a change to
 * pass-by-reference semantics: writable by-value formals must still get an
 * isolated local register.
 */
static walker_result opt2_walker(walker_direction direction,
                                 ASTNode* node,
                                 void *pload) {

    Payload *payload = (Payload *) pload;
    Symbol *symbol;
    size_t i;
    int is_constant;

    if (direction == in) {
        /* IN - TOP DOWN */
        payload->current_scope = node->scope;

        if (node->node_type == ARG) {
            if (!node->is_ref_arg) { /* Only if it is pass by value */

                /* Check if we are in a definition (external procedure) */

                /*  ARG > ARGS > PROC --- And then see in there is an INSTRUCTIONS Node, null means there isn't */
                if (ast_chld(node->parent->parent, INSTRUCTIONS, 0) == 0) return result_normal;

                /* Internal Procedure - do constant check */
                is_constant = 1;
                if (node->child->symbolNode) { /* If there is no symbol it is a varg (and this optimisation is irrelevant) */
                    symbol = node->child->symbolNode->symbol; /* The symbol is linked to the child node */
                    /* Check to see if the symbol is written to in the procedure */
                    for (i = 1; i < sym_nond(symbol); i++) {
                        if (sym_trnd(symbol, i)->writeUsage) {
                            is_constant = 0; /* Not a constant as it is updated */
                            break;
                        }
                    }
                    /* A read-only by-value formal can safely share the incoming
                     * argument register in both no-opt and opt builds. */
                    if (is_constant) node->is_const_arg = 1;
                }
            }
        }
    }

    return result_normal;
}

void mark_const_args(Context *context) {
    Payload payload;

    payload.current_scope = 0;
    payload.context = context;
    payload.changed = 0;
    payload.explicit_constants_only = 0;
    payload.post_inline = 0;
    /* This pass is intentionally callable outside optimise() so no-opt builds
     * use the same semantic copy-elision rule as optimised builds. */
    ast_wlkr(context->ast, opt2_walker, (void *) &payload);
}

/* Optimise AST Tree */
void optimise(Context *context) {
    Payload payload;

    payload.current_scope = 0;
    payload.context = context;
    payload.changed = 0;
    payload.explicit_constants_only = 0;
    payload.post_inline = 0;

    /* Expose the same ordinary constant facts used by the mature optimizer
     * before body evaluation. A single-assignment value such as a loop-local
     * string can feed any proved body without a callable-specific recognizer. */
    fold_and_propagate_constants(context, &payload);

    /* Body evaluation retains resolved callable identity and therefore
     * precedes general inlining. Exact local/source bodies use their validated
     * callable scope directly; transported binary bodies still require the
     * normal reconstructed I6/template proof. */
    ast_wlkr(context->ast, partial_call_walker, (void *) &payload);

    /* An evaluated value may make its ordinary consumer constant too (for
     * example WORD("Key Bee", 1) = "?").  Fold that consumer before
     * inlining so the proved call reaches the zero-runtime-work ceiling. */
    fold_and_propagate_constants(context, &payload);

    /* Inlining Pass */
    if (context->optimise) {
        int inline_pass;
        int scalar_accessor_changed;
        int scalar_accessor_pass_changed;

        /* Exact register-scalar accessors are independent of the general
         * nesting-depth budget.  A successful rewrite removes one exact
         * accessor call and its recognized body contains no call, so this
         * fixed point is strictly decreasing and terminates without raising
         * INLINE_MAX_PASSES for unrelated bodies. */
        rxcp_inline_prepare(context);
        scalar_accessor_changed = 0;
        while ((scalar_accessor_pass_changed =
                    rxcp_inline_scalar_accessor_pass(context)) != 0) {
            scalar_accessor_changed = 1;
        }
        if (scalar_accessor_changed) {
            /* Scalar rewrites can occur inside another callable's template.
             * Refresh its summary before general inlining, but do not emit a
             * duplicate debug eligibility census for this internal refresh. */
            rxcp_inline_prepare_quiet(context);
        }

        for (inline_pass = 0; inline_pass < INLINE_MAX_PASSES; inline_pass++) {
            int changed;

            changed = inline_pass == 0 ?
                      rxcp_inline_prepared_pass(context) :
                      rxcp_inline_pass(context);
            if (!changed) break;
        }

        rxcp_inline_prune(context, context->ast);
    }

    payload.changed = 0;
    payload.post_inline = 1;

    fold_and_propagate_constants(context, &payload);

    /* Mark read-only by-value formals for semantic copy elision. */
    mark_const_args(context);

}

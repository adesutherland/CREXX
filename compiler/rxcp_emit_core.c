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
 * Emitter Core: Fragment management, File I/O, Promotion Matrix
 */

#include <stdlib.h>
#include <stdio.h>
#include <string.h>
#include <ctype.h>
#include <limits.h>
#include <math.h>
#include "rxcpmain.h"
#include "rxcp_tokens.h"
#include "rxcp_source_tree.h"
#include "rxcp_util.h"
#include "rxbin.h"
#include "rxfloatformat.h"

/* Type promotion matrix for numeric operators */
const char* emit_promotion[10][10] = {
/*                  TP_UNKNOWN,TP_VOID,TP_BOOLEAN,TP_INTEGER,TP_FLOAT, TP_DECIMAL, TP_STRING,TP_BINARY,TP_OBJECT,TP_REFERENCE */

/* TP_UNKNOWN  */  {0,         0,      0,         0,         0,      0,         0,        0,        0,        0},
/* TP_VOID     */  {0,         0,      0,         0,         0,      0,         0,        0,        0,        0},
/* TP_BOOLEAN  */  {0,         0,      0,         "btoi",    "btof", "btod",    "btos",   0,        0,        0},
/* TP_INTEGER  */  {0,         0,      0,         0,         "itof", "itod",    "itos",   0,        0,        0},
/* TP_FLOAT    */  {0,         0,      "ftob",    "ftoi",    0,      "ftod",    "ftos",   0,        0,        0},
/* TP_DECIMAL  */  {0,         0,      "dtob",    "dtoi",    "dtof", 0,         "dtos",   0,        0,        0},
/* TP_STRING   */  {0,         0,      "stoi",    "stoi",    "stof", "stod",    0,        "stobin", 0,        0},
/* TP_BINARY   */  {0,         0,      0,         0,         0,      0,         "bintos", 0,        0,        0},
/* TP_OBJECT   */  {0,         0,      0,         0,         0,      0,         0,        0,        0,        0},
/* TP_REFERENCE*/  {0,         0,      0,         0,         0,      0,         0,        0,        0,        0},
};

static unsigned int next_source_step_id = 1;

static int printf_string_precision(size_t length) {
    return length > (size_t)INT_MAX ? INT_MAX : (int)length;
}

void reset_metaline_source_file(const char *file_name) {
    (void)file_name;
    next_source_step_id = 1;
}

static int source_anchor_range(Context *, SourceNode *, const char *, const char **, const char **);

static int source_span_is_emit_safe(Context *context, SourceNode *source_node,
                                    const char *start, const char *end) {
    size_t length;
    const char *range_start, *range_end;

    if (!start || !end) return 0;
    if (end < start) return end + 1 == start;
    length = (size_t)(end - start) + 1;
    if (length > 2048) return 0;
    /* Synthetic/inlined spans may lack a backing range. Never read past a
     * source buffer merely because there was no embedded C-string terminator. */
    return source_anchor_range(context, source_node, start, &range_start, &range_end) &&
           end < range_end;
}

static char *empty_metaline(void) {
    char *result;

    result = malloc(1);
    if (result) result[0] = 0;
    return result;
}

static char trace_value_type_code(ValueType type) {
    switch (type) {
        case TP_BOOLEAN: return 'B';
        case TP_INTEGER: return 'I';
        case TP_FLOAT: return 'F';
        case TP_DECIMAL: return 'D';
        case TP_STRING: return 'S';
        case TP_BINARY: return 'X';
        case TP_OBJECT: return 'O';
        case TP_REFERENCE: return 'R';
        case TP_VOID: return 'V';
        case TP_UNKNOWN:
        default:
            return 0;
    }
}

static void parse_source_step_ids(const char *metaline, unsigned int *step_id, unsigned int *clause_id) {
    const char *srcstep;
    unsigned int step = 0;
    unsigned int clause = 0;

    if (step_id) *step_id = 0;
    if (clause_id) *clause_id = 0;
    if (!metaline) return;

    srcstep = strstr(metaline, ".srcstep ");
    if (!srcstep) return;
    if (sscanf(srcstep, ".srcstep %u %u", &step, &clause) < 1) return;

    if (step_id) *step_id = step;
    if (clause_id) *clause_id = clause;
}

unsigned int trace_source_step_id_from_metaline(const char *metaline) {
    unsigned int step_id = 0;
    parse_source_step_ids(metaline, &step_id, 0);
    return step_id;
}

unsigned int trace_clause_id_from_metaline(const char *metaline) {
    unsigned int clause_id = 0;
    parse_source_step_ids(metaline, 0, &clause_id);
    return clause_id;
}

char *trace_symbol_name_malloc(ASTNode *node) {
    Symbol *symbol;
    char *result;

    if (!node) return 0;
    symbol = node->symbolNode ? node->symbolNode->symbol : 0;
    if (symbol && symbol->name) return strdup(symbol->name);
    if (!node->node_string || node->node_string_length == 0) return 0;

    result = malloc(node->node_string_length + 1);
    if (!result) return 0;
    memcpy(result, node->node_string, node->node_string_length);
    result[node->node_string_length] = 0;
    return result;
}

char *trace_event_metaline(char kind,
                           unsigned int mode_mask,
                           char value_source,
                           ValueType value_type,
                           char register_type,
                           int value_ref,
                           unsigned int source_step_id,
                           unsigned int clause_id,
                           unsigned int flags,
                           const char *symbol,
                           const char *resolved_name) {
    char type_code;
    char value_type_text[2];
    char register_type_text[2];
    char *encoded_symbol;
    char *encoded_resolved_name;
    char *result;

    if (!kind) return empty_metaline();

    type_code = trace_value_type_code(value_type);
    value_type_text[0] = type_code;
    value_type_text[1] = 0;
    register_type_text[0] = register_type;
    register_type_text[1] = 0;

    if (!value_source) value_source = RXBIN_TRACE_VALUE_NONE;
    if (!register_type) value_ref = -1;
    if (value_ref < 0) value_source = RXBIN_TRACE_VALUE_NONE;

    encoded_symbol = encode_line_source_buffer(symbol ? symbol : "", symbol ? strlen(symbol) : 0);
    encoded_resolved_name = encode_line_source_buffer(resolved_name ? resolved_name : "",
                                                      resolved_name ? strlen(resolved_name) : 0);
    if (!encoded_symbol || !encoded_resolved_name) {
        if (encoded_symbol) free(encoded_symbol);
        if (encoded_resolved_name) free(encoded_resolved_name);
        return empty_metaline();
    }

    result = mprintf("   .traceevent \"%c\" %u \"%c\" \"%s\" \"%s\" %d %u %u %u \"%s\" \"%s\"\n",
                     kind,
                     mode_mask,
                     value_source,
                     value_type_text,
                     register_type ? register_type_text : "",
                     value_ref,
                     source_step_id,
                     clause_id,
                     flags,
                     encoded_symbol,
                     encoded_resolved_name);
    free(encoded_symbol);
    free(encoded_resolved_name);
    return result;
}

char *trace_event_register_metaline(char kind,
                                    unsigned int mode_mask,
                                    ASTNode *value_node,
                                    unsigned int source_step_id,
                                    unsigned int clause_id,
                                    const char *symbol,
                                    const char *resolved_name) {
    ValueType value_type;

    if (!value_node || value_node->register_num < 0 || !value_node->register_type) return empty_metaline();
    value_type = value_node->target_type != TP_UNKNOWN ? value_node->target_type : value_node->value_type;
    return trace_event_metaline(kind,
                                mode_mask,
                                RXBIN_TRACE_VALUE_REGISTER,
                                value_type,
                                value_node->register_type,
                                value_node->register_num,
                                source_step_id,
                                clause_id,
                                0,
                                symbol,
                                resolved_name);
}

static unsigned int source_step_flags(char provenance, int compiler_added, SourceNode *source_node) {
    unsigned int flags;

    flags = RXBIN_SOURCE_AUTHORED;
    switch ((ASTSourceProvenance)provenance) {
        case AST_SOURCE_EXACT:
            flags |= RXBIN_SOURCE_EXACT;
            break;
        case AST_SOURCE_INHERITED:
            flags |= RXBIN_SOURCE_INHERITED;
            break;
        case AST_SOURCE_SYNTHETIC:
            flags &= ~RXBIN_SOURCE_AUTHORED;
            flags |= RXBIN_SOURCE_SYNTHETIC | RXBIN_SOURCE_GENERATED;
            break;
        case AST_SOURCE_COMPOSITE:
            flags |= RXBIN_SOURCE_COMPOSITE;
            break;
        case AST_SOURCE_NONE:
        default:
            break;
    }
    if (compiler_added) flags |= RXBIN_SOURCE_GENERATED;
    if (source_node && source_node->owned_source_text) flags |= RXBIN_SOURCE_INLINED;
    return flags;
}

static int pointer_in_range(const char *ptr, const char *range_start, const char *range_end) {
    return ptr && range_start && range_end && (uintptr_t)ptr >= (uintptr_t)range_start &&
           (uintptr_t)ptr <= (uintptr_t)range_end;
}

static int context_source_range(Context *context, const char *ptr,
                                 const char **range_start, const char **range_end) {
    return rxcp_context_source_range(context, ptr, range_start, range_end);
}

static int owned_source_range(SourceNode *source_node, const char *ptr, const char **range_start, const char **range_end) {
    size_t length;

    if (!source_node || !source_node->owned_source_text || !ptr) return 0;
    length = source_node->owned_source_text_length;
    if (!pointer_in_range(ptr, source_node->owned_source_text, source_node->owned_source_text + length)) return 0;
    if (range_start) *range_start = source_node->owned_source_text;
    if (range_end) *range_end = source_node->owned_source_text + length;
    return 1;
}

/* Token neighbours in a grafted contract need not belong to the node's
 * authored file. Only derive lexical ranges from its own retained source. */
static int source_token_span_is_emit_safe(Context *context, SourceNode *source_node,
                                          const char *start, const char *end) {
    const char *range_start, *range_end;
    if (!start || !end) return 0;
    if (!(owned_source_range(source_node, start, &range_start, &range_end) ||
          rxcp_local_source_range(context, start, &range_start, &range_end) ||
          (source_node && rxcp_local_source_range(source_node->context, start, &range_start, &range_end)))) return 0;
    return (uintptr_t)end < (uintptr_t)range_end &&
           source_span_is_emit_safe(context, source_node, start, end);
}

static int source_line_bounds(const char *ptr,
                              const char *range_start,
                              const char *range_end,
                              const char **line_start_out,
                              const char **line_end_out) {
    const char *line_start;
    const char *line_end;

    if (!ptr || !range_start || !range_end || ptr < range_start || ptr > range_end) return 0;
    if (ptr == range_end && ptr > range_start) ptr--;

    line_start = ptr;
    while (line_start > range_start &&
           line_start[-1] != '\n' &&
           line_start[-1] != '\r') {
        line_start--;
    }

    line_end = ptr;
    while (line_end < range_end &&
           *line_end != '\n' &&
           *line_end != '\r') {
        line_end++;
    }

    if (line_start_out) *line_start_out = line_start;
    if (line_end_out) *line_end_out = line_end;
    return 1;
}

static int source_anchor_range(Context *context,
                               SourceNode *source_node,
                               const char *source_start,
                               const char **range_start,
                               const char **range_end) {
    if (owned_source_range(source_node, source_start, range_start, range_end)) return 1;
    if (context_source_range(context, source_start, range_start, range_end)) return 1;
    if (source_node && context_source_range(source_node->context, source_start, range_start, range_end)) return 1;
    return 0;
}

static char *source_step_metaline(Context *context,
                                  SourceNode *source_node,
                                  const char *file_name,
                                  int line,
                                  int column,
                                  const char *source_start,
                                  const char *source_end,
                                  unsigned int flags) {
    const char *range_start;
    const char *range_end;
    const char *line_start;
    const char *line_end;
    const char *active_start;
    const char *active_end;
    size_t line_length;
    unsigned int step_id;
    int active_start_column;
    int active_end_column;
    char *encoded_file;
    char *encoded_line;
    char *result;

    if (!source_start || !source_end || line < 0) return empty_metaline();
    if (!source_span_is_emit_safe(context, source_node, source_start, source_end)) return empty_metaline();
    if (source_node && source_node->owned_source_text && source_node->file_name &&
        file_name && strcmp(source_node->file_name, file_name) != 0) return empty_metaline();
    if (!(owned_source_range(source_node, source_start, &range_start, &range_end) ||
          rxcp_local_source_range(context, source_start, &range_start, &range_end) ||
          (source_node && rxcp_local_source_range(source_node->context, source_start, &range_start, &range_end)))) {
        const char *owner_file = NULL;
        if (!rxcp_import_source_range(context, source_start, &range_start, &range_end, &owner_file) ||
            !owner_file || !file_name || strcmp(owner_file, file_name) != 0) return empty_metaline();
    }

    range_start = 0;
    range_end = 0;
    line_start = source_start;
    line_end = source_end >= source_start ? source_end + 1 : source_start;
    active_start = source_start;
    active_end = source_end >= source_start ? source_end : source_start;

    if (source_anchor_range(context, source_node, source_start, &range_start, &range_end) &&
        source_line_bounds(source_start, range_start, range_end, &line_start, &line_end)) {
        if (active_start < line_start) active_start = line_start;
        if (active_start > line_end) active_start = line_end;
        if (active_end < active_start) active_end = active_start;
        if (active_end > line_end) active_end = line_end;
        active_start_column = (int)(active_start - line_start) + 1;
        active_end_column = source_end >= source_start ? (int)(active_end - line_start) + 2 : active_start_column;
    } else {
        if (column < 0) column = 0;
        active_start_column = 1;
        active_end_column = source_end >= source_start ? (int)(line_end - line_start) + 1 : active_start_column;
    }

    line_length = (size_t)(line_end - line_start);
    if (line_length == 0) return empty_metaline();
    if (line_length > 4096) return empty_metaline();

    if (active_end_column < active_start_column) active_end_column = active_start_column;
    if (active_end_column > (int)line_length + 1) active_end_column = (int)line_length + 1;
    if (active_start_column < 1) active_start_column = 1;
    if (active_start_column > (int)line_length + 1) active_start_column = (int)line_length + 1;

    encoded_file = encode_line_source_buffer(file_name ? file_name : "", file_name ? strlen(file_name) : 0);
    encoded_line = encode_line_source_buffer(line_start, line_length);
    if (!encoded_file || !encoded_line) {
        if (encoded_file) free(encoded_file);
        if (encoded_line) free(encoded_line);
        return empty_metaline();
    }

    if (!flags) flags = RXBIN_SOURCE_AUTHORED;
    step_id = next_source_step_id++;
    result = mprintf("   .srcstep %u %u %u \"%s\" %d %d %d \"%s\"\n",
                     step_id,
                     step_id,
                     flags,
                     encoded_file,
                     line + 1,
                     active_start_column,
                     active_end_column,
                     encoded_line);
    free(encoded_file);
    free(encoded_line);
    return result;
}

/* Output Marshalling Functions */
OutputFragment *output_f(){
    OutputFragment *output = malloc(sizeof(OutputFragment));
    output->output = 0;
    output->after = NULL;
    output->before = NULL;
    return output;
}

OutputFragment *output_fs(char* text) {
    OutputFragment *output = malloc(sizeof(OutputFragment));
    output->after = NULL;
    output->before = NULL;
    output->output = malloc(strlen(text) + 1);
    strcpy(output->output, text);
    return output;
}

void f_output(OutputFragment *output) {
    if (!output) return;
    /* Note: We do not iterate through the 'after' chain here because fragments are shared
     * between multiple ASTNodes. Iterating and freeing the entire chain would lead to
     * double-frees when other nodes pointing to fragments in the same chain are later freed.
     * The AST free walker calls f_output for every node, so every fragment that is
     * associated with a node will eventually be freed exactly once. */
    if (output->output) free(output->output);
    free(output);
}

void output_insert_before(OutputFragment* existing, OutputFragment* before) {
    before->before = existing->before;
    before->after = existing;
    existing->before = before;
}

void output_insert_after(OutputFragment* existing, OutputFragment* after) {
    after->after = existing->after;
    after->before = existing;
    existing->after = after;
}

void output_concat(OutputFragment* before, OutputFragment* after) {
    if (before) {
        while (before->after) before = before->after;
    }
    if (after) {
        while (after->before) after = after->before;
    }
    if (before) before->after = after;
    if (after) after->before = before;
}

void output_append_text(OutputFragment* before, char* after) {
    while (before->after) before = before->after;
    if (before->output) {
        before->output = realloc(before->output, strlen(before->output) + strlen(after) + 1);
        strcat(before->output, after);
    }
    else {
        before->output = malloc(strlen(after) + 1);
        strcpy(before->output, after);
    }
}

void output_append_trace_event_register(OutputFragment *output,
                                        char kind,
                                        unsigned int mode_mask,
                                        ASTNode *value_node,
                                        unsigned int source_step_id,
                                        unsigned int clause_id,
                                        const char *symbol,
                                        const char *resolved_name) {
    char *event;

    if (!output) return;
    /* Classic lowering uses generated object operations. Their generic Level B
     * events name implementation registers, not Classic scalar values. Classic
     * semantic events are emitted explicitly at their value boundaries. */
    if (value_node && value_node->context && value_node->context->levelc_lowered)
        return;
    event = trace_event_register_metaline(kind,
                                          mode_mask,
                                          value_node,
                                          source_step_id,
                                          clause_id,
                                          symbol,
                                          resolved_name);
    if (event && event[0]) output_append_text(output, event);
    if (event) free(event);
}

static const char *trace_skip_space(const char *p, const char *end) {
    while (p < end && isspace((unsigned char)*p)) p++;
    return p;
}

static int trace_skip_quoted(const char **cursor, const char *end) {
    const char *p = trace_skip_space(*cursor, end);

    if (p >= end || *p != '"') return 0;
    p++;
    while (p < end) {
        if (*p == '\\' && p + 1 < end) {
            p += 2;
        } else if (*p == '"') {
            *cursor = p + 1;
            return 1;
        } else {
            p++;
        }
    }
    return 0;
}

static int trace_skip_integer(const char **cursor, const char *end) {
    const char *p = trace_skip_space(*cursor, end);

    if (p < end && (*p == '-' || *p == '+')) p++;
    if (p >= end || !isdigit((unsigned char)*p)) return 0;
    while (p < end && isdigit((unsigned char)*p)) p++;
    *cursor = p;
    return 1;
}

static int trace_read_unsigned(const char **cursor,
                               const char *end,
                               const char **start_out,
                               const char **end_out,
                               unsigned int *value_out) {
    const char *p = trace_skip_space(*cursor, end);
    char *number_end;
    unsigned long value;

    if (p >= end || !isdigit((unsigned char)*p)) return 0;
    value = strtoul(p, &number_end, 10);
    if (number_end == p || number_end > end) return 0;

    if (start_out) *start_out = p;
    if (end_out) *end_out = number_end;
    if (value_out) *value_out = (unsigned int)value;
    *cursor = number_end;
    return 1;
}

static char *trace_event_line_with_source_ids(const char *line,
                                              size_t line_len,
                                              unsigned int source_step_id,
                                              unsigned int clause_id) {
    const char *end = line + line_len;
    const char *p = trace_skip_space(line, end);
    const char *step_start;
    const char *step_end;
    const char *clause_start;
    const char *clause_end;
    unsigned int current_step;
    unsigned int current_clause;
    size_t prefix_len;
    size_t suffix_len;
    char *replacement;
    char *result;

    if (source_step_id == 0 && clause_id == 0) return 0;
    if ((size_t)(end - p) < 11 || strncmp(p, ".traceevent", 11) != 0) return 0;
    p += 11;

    if (!trace_skip_quoted(&p, end)) return 0;   /* kind */
    if (!trace_read_unsigned(&p, end, 0, 0, 0)) return 0; /* mode mask */
    if (!trace_skip_quoted(&p, end)) return 0;   /* value source */
    if (!trace_skip_quoted(&p, end)) return 0;   /* value type */
    if (!trace_skip_quoted(&p, end)) return 0;   /* register type */
    if (!trace_skip_integer(&p, end)) return 0;  /* value ref */
    if (!trace_read_unsigned(&p, end, &step_start, &step_end, &current_step)) return 0;
    if (!trace_read_unsigned(&p, end, &clause_start, &clause_end, &current_clause)) return 0;

    (void)step_end;
    (void)clause_start;
    if (current_step != 0 || current_clause != 0) return 0;

    replacement = mprintf("%u %u", source_step_id, clause_id);
    prefix_len = (size_t)(step_start - line);
    suffix_len = (size_t)(end - clause_end);
    result = malloc(prefix_len + strlen(replacement) + suffix_len + 1);
    if (!result) {
        free(replacement);
        return 0;
    }

    memcpy(result, line, prefix_len);
    memcpy(result + prefix_len, replacement, strlen(replacement));
    memcpy(result + prefix_len + strlen(replacement), clause_end, suffix_len);
    result[prefix_len + strlen(replacement) + suffix_len] = 0;
    free(replacement);
    return result;
}

static char *trace_output_with_source_ids(const char *text,
                                          unsigned int source_step_id,
                                          unsigned int clause_id) {
    const char *line_start;
    const char *line_end;
    char *result;
    size_t result_len;

    if (!text || (source_step_id == 0 && clause_id == 0)) return 0;
    result = malloc(1);
    if (!result) return 0;
    result[0] = 0;
    result_len = 0;

    line_start = text;
    while (*line_start) {
        char *replacement;
        size_t line_len;

        line_end = strchr(line_start, '\n');
        if (line_end) line_len = (size_t)(line_end - line_start + 1);
        else line_len = strlen(line_start);

        replacement = trace_event_line_with_source_ids(line_start,
                                                       line_len,
                                                       source_step_id,
                                                       clause_id);
        if (replacement) {
            size_t replacement_len = strlen(replacement);
            result = realloc(result, result_len + replacement_len + 1);
            memcpy(result + result_len, replacement, replacement_len + 1);
            result_len += replacement_len;
            free(replacement);
        } else {
            result = realloc(result, result_len + line_len + 1);
            memcpy(result + result_len, line_start, line_len);
            result_len += line_len;
            result[result_len] = 0;
        }

        line_start += line_len;
    }

    return result;
}

void output_apply_trace_source_ids(OutputFragment *output,
                                   unsigned int source_step_id,
                                   unsigned int clause_id) {
    OutputFragment *fragment;

    if (!output || (source_step_id == 0 && clause_id == 0)) return;
    fragment = output;
    while (fragment->before) fragment = fragment->before;
    while (fragment) {
        if (fragment->output && strstr(fragment->output, ".traceevent")) {
            char *updated = trace_output_with_source_ids(fragment->output,
                                                        source_step_id,
                                                        clause_id);
            if (updated) {
                free(fragment->output);
                fragment->output = updated;
            }
        }
        fragment = fragment->after;
    }
}

void output_prepend_text(char* before, OutputFragment* after) {
    char* buffer;
    while (after->before) after = after->before;
    if (after->output) {
        buffer = malloc(strlen(after->output) + strlen(before) + 1);
        strcpy(buffer, before);
        strcat(buffer, after->output);
        free(after->output);
        after->output = buffer;
    }
    else {
        after->output = malloc(strlen(before) + 1);
        strcpy(after->output, before);
    }
}

int output_replace_text_once(OutputFragment* output,
                             const char* old_text,
                             const char* new_text) {
    OutputFragment *fragment;
    size_t old_length;
    size_t new_length;

    if (!output || !old_text || !old_text[0] || !new_text) return 0;
    old_length = strlen(old_text);
    new_length = strlen(new_text);

    fragment = output;
    while (fragment->before) fragment = fragment->before;
    while (fragment) {
        char *match;
        if (!fragment->output) {
            fragment = fragment->after;
            continue;
        }
        match = strstr(fragment->output, old_text);
        if (match) {
            size_t prefix_length = (size_t)(match - fragment->output);
            size_t suffix_length = strlen(match + old_length);
            char *replacement = malloc(prefix_length + new_length + suffix_length + 1);
            if (!replacement) {
                RX_PANIC_OOM("malloc compiler output replacement",
                             prefix_length + new_length + suffix_length + 1,
                             0);
            }
            memcpy(replacement, fragment->output, prefix_length);
            memcpy(replacement + prefix_length, new_text, new_length);
            memcpy(replacement + prefix_length + new_length,
                   match + old_length,
                   suffix_length + 1);
            free(fragment->output);
            fragment->output = replacement;
            return 1;
        }
        fragment = fragment->after;
    }
    return 0;
}

void print_output(FILE* file, OutputFragment* existing) {
    OutputFragment *fragment;
    char *flat;
    char *combined;
    size_t length;

    if (!existing) return;
    while (existing->before) existing = existing->before;
    length = 0;
    fragment = existing;
    while (fragment) {
        if (fragment->output) length += strlen(fragment->output);
        fragment = fragment->after;
    }
    flat = malloc(length + 1);
    if (!flat) RX_PANIC_OOM("malloc compiler flattened output", length + 1, 0);
    flat[0] = 0;
    fragment = existing;
    while (fragment) {
        if (fragment->output) strcat(flat, fragment->output);
        fragment = fragment->after;
    }
    combined = rxcp_combine_superinstructions(flat);
    free(flat);
    if (!combined) return;
    fputs(combined, file);
    free(combined);
}

static char *get_source_node_metaline(SourceNode *node) {
    int line;
    int column;
    char *source_start;
    char *source_end;
    int allow_token_fallback;

    line = -1;
    column = -1;
    source_start = 0;
    source_end = 0;

    if (!node) {
        return empty_metaline();
    }

    line = node->line;
    column = node->column;
    source_start = node->source_start;
    source_end = node->source_end;
    allow_token_fallback = source_start || !node->context || !node->context->srcmap || line < 0;

    if (node->token && allow_token_fallback) {
        if (line == -1) line = node->token->line;
        if (column == -1) column = node->token->column;
        if (!source_start) source_start = node->token->token_string;
        if (!source_end) source_end = node->token->token_string + node->token->length - 1;
    }

    return source_step_metaline(node->context,
                                node,
                                node->file_name,
                                line,
                                column,
                                source_start,
                                source_end,
                                source_step_flags(AST_SOURCE_EXACT, 0, node));
}

static void append_metaline_buffer(char **buffer, size_t *buffer_len, char *line) {
    size_t line_len;

    if (!buffer || !buffer_len || !line) return;
    line_len = strlen(line);
    if (line_len == 0) {
        free(line);
        return;
    }

    *buffer = realloc(*buffer, *buffer_len + line_len);
    memcpy(*buffer + (*buffer_len - 1), line, line_len + 1);
    *buffer_len += line_len;
    free(line);
}

char* get_reporting_metalines(ASTNode *node) {
    char *result;
    char *line;
    size_t buffer_len;
    size_t i;

    result = malloc(1);
    result[0] = 0;
    buffer_len = 1;

    if (!node) return result;

    if (node->emit_primary_reporting_anchor && node->source_node) {
        line = get_source_node_metaline(node->source_node);
        append_metaline_buffer(&result, &buffer_len, line);
    }

    for (i = 0; i < node->reporting_source_count; i++) {
        line = get_source_node_metaline(node->reporting_source_nodes[i]);
        append_metaline_buffer(&result, &buffer_len, line);
    }

    return result;
}

/* Returns the source-step metadata line in a malloced buffer */
char* get_metaline(ASTNode *node) {
    int line, column;
    char *source_start, *source_end;
    char *file_name;
    int allow_token_fallback;
    int use_source_node_location;

    if (node->is_compiler_added &&
        node->source_provenance == AST_SOURCE_SYNTHETIC &&
        node->node_type == INSTRUCTIONS) {
        return empty_metaline();
    }

    line = node->line;
    column = node->column;
    source_start = node->source_start;
    source_end = node->source_end;
    file_name = node->file_name;

    use_source_node_location = node->context && node->context->srcmap && node->source_node;
    if (use_source_node_location) {
        line = node->source_node->line;
        column = node->source_node->column;
        source_start = node->source_node->source_start;
        source_end = node->source_node->source_end;
        file_name = node->source_node->file_name;
    }
    allow_token_fallback = source_start || !node->context || !node->context->srcmap || line < 0;

    /* Try and set error position if not already set */
    if (node->token && allow_token_fallback) {
        if (line == -1) line = node->token->line;
        if (column == -1) column = node->token->column;
        if (!source_start) source_start = node->token->token_string;
        if (!source_end) source_end = node->token->token_string + node->token->length - 1;
    }

    return source_step_metaline(node->context,
                                node->source_node,
                                file_name,
                                line,
                                column,
                                source_start,
                                source_end,
                                source_step_flags(node->source_provenance, node->is_compiler_added, node->source_node));
}

/* Returns the source-step metadata line in a malloced buffer */
char* get_metaline_range(ASTNode *from, ASTNode *to) {
    int from_line, from_column;
    char *from_source_start, *from_source_end;
    int to_line, to_column;
    char *to_source_start, *to_source_end;

    from_line = from->line;
    from_column = from->column;
    from_source_start = from->source_start;
    from_source_end = from->source_end;
    to_line = to->line;
    to_column = to->column;
    to_source_start = to->source_start;
    to_source_end = to->source_end;

    /* Try and set error position if not already set */
    if (from->token_start) {
        if (from_line == -1) from_line = from->token_start->line;
        if (from_column == -1) from_column = from->token_start->column;
        if (!from_source_start) from_source_start = from->token_start->token_string;
        if (!from_source_end) from_source_end = from->token_start->token_string + from->token_start->length - 1;
    }
    if (to->token_end) {
        if (to_line == -1) to_line = to->token_end->line;
        if (to_column == -1) to_column = to->token_end->column;
        if (!to_source_start) to_source_start = to->token_end->token_string;
        if (!to_source_end) to_source_end = to->token_end->token_string + to->token_end->length - 1;
    }

    (void)from_source_end;
    (void)to_line;
    (void)to_column;
    (void)to_source_start;
    return source_step_metaline(from->context,
                                from->source_node,
                                from->file_name,
                                from_line,
                                from_column,
                                from_source_start,
                                to_source_end,
                                source_step_flags(from->source_provenance, from->is_compiler_added, from->source_node));
}

/* Returns the source-step metadata line in a malloced buffer */
char* get_metaline_between(ASTNode *from, ASTNode *to) {
    Token *start = 0;
    Token *end = 0;

    if (from->token_end) start = from->token_end->token_next;
    if (to->token_start) end = to->token_start->token_prev;

    /* Get rid of leading and training newlines */
    if (start == end) {
        if (start->token_type == TK_EOC) start = 0; /* Weird empty string condition */
    }
    else {
        if (start->token_type == TK_EOC) {
            /* Skip the newline */
            start = start->token_next;
        }
        if (start != end) {
            if (end->token_type == TK_EOC) {
                /* Skip the newline */
                end = end->token_prev;
            }
        }
    }

    if (!start || !end ||
        !source_token_span_is_emit_safe(from->context, from->source_node, start->token_string, end->token_string + end->length - 1)) {
        return empty_metaline();
    }
    return source_step_metaline(from->context,
                                from->source_node,
                                from->file_name,
                                start->line,
                                start->column,
                                start->token_string,
                                end->token_string + end->length - 1,
                                source_step_flags(from->source_provenance, from->is_compiler_added, from->source_node));
}

/* Returns the source-step metadata line in a malloced buffer */
char* get_metaline_token_after(ASTNode *node) {
    Token *start = 0;

    if (node->token_end) start = node->token_end->token_next;

    /* Get rid of leading newline */
    if (start && start->token_type == TK_EOC) {
        /* Skip the newline */
        start = start->token_next;
    }

    if (!start || !source_token_span_is_emit_safe(node->context, node->source_node, start->token_string, start->token_string + start->length - 1)) {
        return empty_metaline();
    }
    return source_step_metaline(node->context,
                                node->source_node,
                                node->file_name,
                                start->line,
                                start->column,
                                start->token_string,
                                start->token_string + start->length - 1,
                                source_step_flags(node->source_provenance, node->is_compiler_added, node->source_node));
}

/* Returns the source-step metadata line in a malloced buffer */
char* get_metaline_clause(ASTNode *node) {
    Token *start = 0;
    Token *end = 0;

    if (node->token_start) start = node->token_start;

    if (!start || !source_token_span_is_emit_safe(node->context, node->source_node, start->token_string, start->token_string + start->length - 1)) {
        return empty_metaline();
    }
    else {
        end = start;
        while (end->token_next && end->token_next->token_type != TK_EOC && end->token_next->token_type != TK_EOS)
            end = end->token_next;

        if (!source_token_span_is_emit_safe(node->context, node->source_node, start->token_string, end->token_string + end->length - 1)) {
            return empty_metaline();
        } else {
            return source_step_metaline(node->context,
                                        node->source_node,
                                        node->file_name,
                                        start->line,
                                        start->column,
                                        start->token_string,
                                        end->token_string + end->length - 1,
                                        source_step_flags(node->source_provenance, node->is_compiler_added, node->source_node));
        }
    }
}

/* Returns the source-step metadata line in a malloced buffer */
char* get_metaline_token_at(ASTNode *node) {
    Token *start = 0;

    if (node->token_start) start = node->token_start;

    /* Get rid of leading newline - unlikely that there will be one! */
    if (start && start->token_type == TK_EOC) {
        /* Skip the newline */
        start = start->token_next;
    }

    if (!start) {
        return empty_metaline();
    }
    return source_step_metaline(node->context,
                                node->source_node,
                                node->file_name,
                                start->line,
                                start->column,
                                start->token_string,
                                start->token_string + start->length - 1,
                                source_step_flags(node->source_provenance, node->is_compiler_added, node->source_node));
}

/* Get Comment from a node (in a malloced buffer) */
char* get_comment(ASTNode *node, char* prefix) {
    char *result, *src;
    if (!node->source_start) {
        result = malloc(1);
        result[0] = 0;
    }
    else {
        src = encode_comment_malloc(node->source_start,
                                    (int) (node->source_end - node->source_start) + 1);
        if (prefix)
            result = mprintf("   * Line %d: %s %s\n", node->line + 1,
                             prefix, src);
        else
            result = mprintf("   * Line %d: %s\n", node->line + 1, src);
        free(src);
    }
    return result;
}

/* Comment without quoting node text (in a malloced buffer) */
char* get_comment_line_number_only(ASTNode *node, char* comment_text) {
    if (comment_text)
        return mprintf("   * Line %d: %s\n", node->line + 1, comment_text);
    else
        return mprintf("   * Line %d:\n", node->line + 1);
}

void type_promotion(ASTNode *node) {
    char *temp;

    if (emit_promotion[node->value_type][node->target_type]) { /* Check that there is a promotion */
        temp = mprintf("   %s %c%d,%c%d\n",
                       emit_promotion[node->value_type][node->target_type],
                       node->register_type,
                       node->register_num,
                       node->register_type,
                       node->register_num);
        output_append_text(node->output, temp);
        free(temp);
    }
}

static int rxas_hex_value(char ch) {
    if (ch >= '0' && ch <= '9') return ch - '0';
    if (ch >= 'a' && ch <= 'f') return ch - 'a' + 10;
    if (ch >= 'A' && ch <= 'F') return ch - 'A' + 10;
    return -1;
}

static void append_hex_byte(char *buffer, size_t *pos, unsigned char byte) {
    static const char hex[] = "0123456789abcdef";
    buffer[(*pos)++] = hex[(byte >> 4) & 0x0f];
    buffer[(*pos)++] = hex[byte & 0x0f];
}

static char *format_rxas_escaped_string_as_binary(ASTNode *node) {
    char *buffer;
    size_t i;
    size_t out;
    unsigned char byte;
    char esc;
    int hi;
    int lo;

    buffer = malloc(3 + (node->node_string_length * 2));
    buffer[0] = '0';
    buffer[1] = 'x';
    out = 2;

    for (i = 0; i < node->node_string_length; i++) {
        byte = (unsigned char)node->node_string[i];
        if (byte == '\\' && i + 1 < node->node_string_length) {
            esc = node->node_string[++i];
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
                    if (i + 2 < node->node_string_length) {
                        hi = rxas_hex_value(node->node_string[i + 1]);
                        lo = rxas_hex_value(node->node_string[i + 2]);
                        if (hi != -1 && lo != -1) {
                            byte = (unsigned char)((hi << 4) | lo);
                            i += 2;
                            break;
                        }
                    }
                    append_hex_byte(buffer, &out, '\\');
                    byte = (unsigned char)esc;
                    break;
                default:
                    append_hex_byte(buffer, &out, '\\');
                    byte = (unsigned char)esc;
                    break;
            }
        }
        append_hex_byte(buffer, &out, byte);
    }

    buffer[out] = 0;
    return buffer;
}

/* Formats a constant value returned as a malloced buffer */
char* format_constant(ValueType type, ASTNode* node) {
    char *buffer;
    int flag;
    size_t i;

    if (node && node->symbolNode && node->symbolNode->symbol &&
        node->symbolNode->symbol->constant_alias) {
        ConstantAlias *alias = node->symbolNode->symbol->constant_alias;
        if (alias->type == type && node->value_type == type &&
            node->node_string_length == alias->value_length &&
            (node->node_string == alias->value ||
             memcmp(node->node_string, alias->value, alias->value_length) == 0)) {
            alias->used = 1;
            return strdup(alias->name);
        }
    }

    if (type == TP_STRING) {
        buffer = mprintf("\"%.*s\"",
                         printf_string_precision(node->node_string_length),
                         node->node_string);
    }
    else if (type == TP_FLOAT) {
        char special[22];
        /* Transport the typed binary64 value, not its contextual display
         * string. Match the round-trip precision used by inline metadata and
         * rxdas. Unoptimized raw literals have not initialized float_value;
         * their source spelling is already the transport representation. */
        if (node->node_type == CONSTANT && node->value_type == TP_FLOAT &&
            rx_double_special_literal(node->float_value, special))
            return mprintf("%s", special);
        if (node->node_type == CONSTANT && node->value_type == TP_FLOAT)
            buffer = mprintf("%.17g", node->float_value);
        else
            buffer = mprintf("%.*s",
                             printf_string_precision(node->node_string_length),
                             node->node_string);
        /* Keep integer-looking values lexically float for RXAS. */
        flag = 1; /* Assume we should add .0 */
        for (i=0; buffer[i]; i++) {
            if (buffer[i] == '.' || buffer[i] == 'e' || buffer[i] == 'E') {
                /* Already in a float format */
                flag = 0; /* don't add .0 */
                break;
            }
        }
        if (flag) {
            char *literal = buffer;
            buffer = mprintf("%s.0", literal);
            free(literal);
        }
    }
    else if (type == TP_DECIMAL) {
        buffer = mprintf("%.*sd",
                        printf_string_precision(node->node_string_length),
                        node->node_string);
    }
    else if (type == TP_BINARY) {
        if (node->node_type == BINARY || node->value_type == TP_BINARY) {
            buffer = mprintf("%.*s",
                             printf_string_precision(node->node_string_length),
                             node->node_string);
        }
        else {
            buffer = format_rxas_escaped_string_as_binary(node);
        }
    }
    else {
        /* Integer */
        if (node->node_type == CONSTANT &&
            (node->value_type == TP_INTEGER || node->value_type == TP_BOOLEAN))
            buffer = mprintf("%" RXINTEGER_PRI, node->int_value);
        else buffer = mprintf("%.*s",
                         printf_string_precision(node->node_string_length),
                         node->node_string);
    }
    return buffer;
}

char* type_to_prefix(ValueType value_type) {
    switch (value_type) {
        case TP_BOOLEAN:
        case TP_INTEGER:
            return "i";
        case TP_STRING:
            return "s";
        case TP_FLOAT:
            return "f";
        case TP_DECIMAL:
            return "d";
        case TP_BINARY:
            return "b";
        default:
            return "";
    }
}

/* Tests if a node is a constant */
int is_constant(ASTNode* node) {
    /* Decimal special values still use their existing string conversion. */
    if (node->node_type == CONSTANT &&
        node->value_type == TP_DECIMAL && rx_decimal_special_literal(node->decimal_value))
        return 0;
    switch (node->node_type) {
        case CONSTANT: /* This is what the optimiser changes all constants to */
        case CONST_SYMBOL: /* Should not be being used in the AST at this stage - but for safety */
        case STRING: /* This and the following will exist if the optimiser has not been run */
        case FLOAT:
        case DECIMAL:
        case BINARY:
        case INTEGER:
        case CLASS:
            if (node->value_type == node->target_type)
                return 1; /* No type promotion - so a constant */
            else
                return 0; /* Type promotion needed - so not a constant */
        default:
            return 0;
    }
}

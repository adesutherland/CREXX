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

#include "rxas_boot.h"

/* The physical scanner chain owns all tokens. A directive consumes exactly
 * one line. Labels are instructions in their own right and may prefix another
 * instruction on the same line. */
typedef Assembler_Token Token;

static int kind(const Token *token) {
    return token ? token->token_type : 0;
}

static Token *take(Token **next, int expected) {
    Token *token = *next;
    if (kind(token) != expected) return NULL;
    *next = token->token_next;
    return token;
}

static int last(const Token *token) {
    return token && kind(token->token_next) == NEWLINE;
}

static int is_register(int type) {
    return type == RREG || type == AREG || type == GREG;
}

static int is_operand(int type) {
    return is_register(type) || type == ID || type == FUNC || type == INT ||
           type == FLOAT || type == DECIMAL || type == HEX || type == CHAR ||
           type == STRING;
}

static void parse_opcode(Assembler_Context *context, Token *opcode) {
    Token *operand = opcode->token_next;
    if (kind(operand) == NEWLINE) {
        rxasgen0(context, opcode);
        return;
    }
    if (!is_operand(kind(operand))) {
        rxaserat(context, operand ? operand : opcode, "Expecting {operand} or {newline}");
        return;
    }
    for (;;) {
        Token *comma = operand->token_next;
        if (kind(comma) == NEWLINE) {
            rxas_emit_span(context, opcode, operand);
            return;
        }
        if (kind(comma) != COMMA) {
            rxaserat(context, comma ? comma : operand, "Expecting comma or newline");
            return;
        }
        operand = comma->token_next;
        if (!is_operand(kind(operand))) {
            rxaseaft(context, comma, "Expecting {operand}");
            return;
        }
    }
}

static void parse_function(Assembler_Context *context, enum rxas_boot_section *section,
                           Token *function) {
    Token *next = function->token_next;
    Token *locals = NULL;
    Token *attribute = take(&next, KW_LOCALS);
    /* Until the header is complete there is no valid frame. Do not
     * diagnose its instructions as headers or emit into the prior frame. */
    *section = RXAS_BAD_FUNCTION;
    if (attribute) {
        if (!take(&next, EQUAL) || !(locals = take(&next, INT))) {
            rxaseaft(context, attribute, "Expecting \"={int}\"");
            return;
        }
        if (kind(next) == NEWLINE) {
            rxasproc(context, function, locals);
            *section = RXAS_PROCEDURE_START;
            return;
        }
        if (kind(next) != KW_EXPOSE) {
            rxaserat(context, next ? next : locals, "Expecting {newline} or .expose");
            return;
        }
    }
    attribute = take(&next, KW_EXPOSE);
    if (!attribute) {
        rxaseaft(context, function, "Expecting .locals or .expose");
        return;
    }
    Token *id;
    if (!take(&next, EQUAL) || !(id = take(&next, ID)) ||
        (locals && kind(next) != NEWLINE)) {
        rxaseaft(context, attribute, "Expecting \"={id}\"");
    } else if (kind(next) != NEWLINE) {
        rxaserat(context, next ? next : id, "Expecting {newline}");
    } else if (locals) {
        rxasexpc(context, function, locals, id);
        *section = RXAS_PROCEDURE_START;
    } else {
        rxasdecl(context, function, id);
        *section = RXAS_DECLARATION;
    }
}

static void parse_global_register(Assembler_Context *context, Token *reg) {
    Token *next = reg->token_next;
    Token *expose = take(&next, KW_EXPOSE);
    if (kind(reg) != GREG) {
        if (expose) rxaserat(context, reg, "Can only expose global registers");
        else rxaserrf(context, 0, 0, 1, "Error unexpected parse failure (1)");
    } else if (!expose) {
        rxaseaft(context, reg, "Expecting \".expose={id}\"");
    } else if (!take(&next, EQUAL) || kind(next) != ID || !last(next)) {
        rxaseaft(context, expose, "Expecting \"={id}\"");
    } else {
        rxasexre(context, reg, next);
    }
}

static void parse_task(Assembler_Context *context, Token *directive) {
    Token *next = directive->token_next;
    Token *symbol = take(&next, STRING);
    if (symbol) {
        if (kind(next) == NEWLINE) {
            rxas_emit_task(context, symbol, NULL);
            return;
        }
        take(&next, COMMA);
        if ((kind(next) == ID || kind(next) == STRING || kind(next) == INT) && last(next)) {
            rxas_emit_task(context, symbol, next);
            return;
        }
    }
    rxaseaft(context, directive, "Expecting {string} [procedure|method|factory]");
}

static void parse_const(Assembler_Context *context, Token *directive) {
    Token *next = directive->token_next;
    Token *name = take(&next, ID);
    Token *type = take(&next, ID);
    if (name && type && (kind(next) == HEX || kind(next) == STRING) && last(next))
        rxasconst(context, name, type, next);
    else
        rxaseaft(context, directive, "Expecting {id} binary {hex}, {id} string {string} or {id} task {string}");
}

/* Return true once a complete metadata production (including a placement
 * diagnostic) has been handled. Prefixes alone must never emit records. */
static int parse_metadata(Assembler_Context *context, enum rxas_boot_section section, Token *next) {
    Token *symbol = take(&next, STRING);
    if (!symbol) return 0;
    if (kind(next) == NEWLINE) {
        if (section == RXAS_PROCEDURE) rxasmecl(context, symbol);
        else rxaserat(context, symbol, "Cannot clear metadata here");
        return 1;
    }
    if (!take(&next, EQUAL)) return 0;
    Token *option = take(&next, STRING);
    if (!option) return 0;
    if (kind(next) == NEWLINE) {
        rxasmeil(context, symbol, option, NULL);
        return 1;
    }
    if (kind(next) == KW_IMPLEMENTS && last(next) && section != RXAS_DECLARATION) {
        rxasmeimpl(context, symbol, option);
        return 1;
    }
    if (kind(next) == KW_EXTENDS && last(next) && section != RXAS_DECLARATION) {
        rxasmeextd(context, symbol, option);
        return 1;
    }
    if ((kind(next) == HEX || kind(next) == STRING) && last(next)) {
        rxasmeil(context, symbol, option, next);
        return 1;
    }
    Token *type = take(&next, STRING);
    if (!type) return 0;
    if (kind(next) == FUNC) {
        Token *function = take(&next, FUNC);
        if (kind(next) != STRING || !last(next)) return 0;
        rxasmefu(context, symbol, option, type, function, next);
        return 1;
    }
    if (is_register(kind(next)) && last(next)) {
        if (section == RXAS_PROCEDURE) rxasmere(context, symbol, option, type, next);
        else rxaserat(context, next, "Cannot set register metadata here");
        return 1;
    }
    if (kind(next) == STRING && last(next)) {
        if (section == RXAS_PROCEDURE) rxasmect(context, symbol, option, type, next);
        else rxaserat(context, symbol, "Cannot set constant metadata here");
        return 1;
    }
    if (section == RXAS_DECLARATION) return 0;
    switch (kind(next)) {
        case KW_CLASS:
            if (!last(next)) return 0;
            rxasmeclss(context, symbol, option, type);
            return 1;
        case KW_INTERFACE:
            if (!last(next)) return 0;
            rxasmeintf(context, symbol, option, type);
            return 1;
        case KW_ATTR:
            next = next->token_next;
            if (kind(next) != INT || !last(next)) return 0;
            rxasmeattr(context, symbol, option, type, next);
            return 1;
        case STRING: {
            /* In the member form the third string names the member. */
            Token *member_type = take(&next, STRING);
            Token *args = take(&next, STRING);
            if (!args || kind(next) != KW_MEMBER || !last(next)) return 0;
            rxasmememb(context, symbol, option, type, member_type, args);
            return 1;
        }
        default:
            return 0;
    }
}

static void parse_jtable(Assembler_Context *context, Token *directive) {
    Token *next = directive->token_next;
    Token *table = take(&next, ID);
    Token *algorithm = take(&next, ID);
    if (table && kind(next) == NEWLINE) rxasjtab(context, table, algorithm);
    else rxaseaft(context, directive, "Expecting {id} [auto|linear|openhash|acph]");
}

static void parse_jcase(Assembler_Context *context, Token *directive) {
    Token *next = directive->token_next;
    Token *table = take(&next, ID);
    if (table && (kind(next) == STRING || kind(next) == INT || kind(next) == HEX) && last(next))
        rxasjcase_after_label(context, directive, table, next);
    else rxaserat(context, directive, ".jcase must decorate a same-line label");
}

static void parse_line(Assembler_Context *context, Token *directive) {
    Token *next = directive->token_next;
    Token *line = take(&next, INT);
    if (line) {
        if (kind(next) == NEWLINE) {
            rxas_emit_line(context, line, NULL);
            return;
        }
        take(&next, COMMA);
        if (kind(next) == STRING && last(next)) {
            rxas_emit_line(context, line, next);
            return;
        }
    }
    rxaserat(context, directive, "Expecting .line {line} [\"{file}\"]");
}

static int read_fields(Token *next, const int *types, size_t count, Token **fields) {
    for (size_t i = 0; i < count; ++i) {
        fields[i] = take(&next, types[i]);
        if (!fields[i]) return 0;
    }
    return kind(next) == NEWLINE;
}

static void parse_srcstep(Assembler_Context *context, Token *directive) {
    static const int types[] = {INT, INT, INT, STRING, INT, INT, INT, STRING};
    Token *field[sizeof(types) / sizeof(*types)];
    if (read_fields(directive->token_next, types, sizeof(field) / sizeof(*field), field))
        rxasmestp(context, field[0], field[1], field[2], field[3],
                  field[4], field[5], field[6], field[7]);
    else
        rxaserat(context, directive, "Expecting .srcstep {step} {clause} {flags} \"{file}\" {line} {start-col} {end-col} \"{source line}\"");
}

static void parse_traceevent(Assembler_Context *context, Token *directive) {
    static const int types[] = {STRING, INT, STRING, STRING, STRING, INT, INT, INT, INT, STRING, STRING};
    Token *f[sizeof(types) / sizeof(*types)];
    if (read_fields(directive->token_next, types, sizeof(f) / sizeof(*f), f))
        rxasmete(context, f[0], f[1], f[2], f[3], f[4], f[5], f[6], f[7], f[8], f[9], f[10]);
    else
        rxaserat(context, directive, "Expecting .traceevent \"{kind}\" {mode-mask} \"{value-source}\" \"{value-type}\" \"{register-type}\" {value-ref} {source-step} {clause} {flags} \"{symbol}\" \"{resolved-name}\"");
}

static void parse_header(Assembler_Context *context, Token *first) {
    Token *next = first->token_next;
    switch (kind(first)) {
        case KW_GLOBALS:
            if (take(&next, EQUAL) && kind(next) == INT && last(next)) rxassetg(context, next);
            else rxaseaft(context, first, "Expecting \"={integer}\"");
            break;
        case GREG: case AREG: case RREG:
            parse_global_register(context, first);
            break;
        case KW_JTABLE:
            rxaserat(context, first, "Jump tables can only be declared inside a procedure");
            break;
        case KW_JCASE:
            rxaserat(context, first, "Jump table cases can only be declared inside a procedure");
            break;
        case KW_LINE:
            rxaserat(context, first, "Source line directives can only be declared inside a procedure");
            break;
        default:
            if (last(first) && next->token_subtype == EOS) {
                rxaserat(context, first, first->token_prev
                        ? "Error unexpected parse failure after headers"
                        : "Error unexpected parse failure (2)");
            } else {
                rxaserat(context, first, "Invalid header directive");
            }
    }
}

static void parse_declaration_body(Assembler_Context *context, Token *first) {
    char *message;
    switch (kind(first)) {
        case KW_JTABLE: message = "Cannot define jump table here"; break;
        case KW_JCASE: message = "Cannot define jump table case here"; break;
        case KW_SRCSTEP: message = "Cannot define source step here"; break;
        case KW_LINE: message = "Cannot define source line here"; break;
        case KW_TRACEEVENT: message = "Cannot define trace event here"; break;
        default: message = "Invalid label, opcode or directive"; break;
    }
    rxaserat(context, first, message);
}

void rxas_boot_line(Assembler_Context *context, enum rxas_boot_section *section, Token *first) {
    if (*section == RXAS_BAD_FUNCTION && kind(first) != FUNC) return;
    if (*section == RXAS_PROCEDURE_START) {
        /* A procedure definition requires one instruction before the next
         * function. A label or a blank line satisfies that production. */
        *section = RXAS_PROCEDURE;
        if (kind(first) == FUNC) {
            rxaserat(context, first, "Invalid label, opcode or directive");
            return;
        }
    }
    while (*section == RXAS_PROCEDURE && kind(first) == LABEL) {
        rxaslabl(context, first);
        context->last_label_token = first;
        first = first->token_next;
    }
    switch (kind(first)) {
        case NEWLINE: return;
        case FUNC: parse_function(context, section, first); return;
        case KW_TASK: parse_task(context, first); return;
        case KW_CONST: parse_const(context, first); return;
        case KW_META:
            if (!parse_metadata(context, *section, first->token_next))
                rxaseaft(context, first, "Expecting {string} = {meta definition}");
            return;
    }
    if (*section == RXAS_HEADER) {
        parse_header(context, first);
    } else if (*section == RXAS_DECLARATION) {
        parse_declaration_body(context, first);
    } else {
        switch (kind(first)) {
            case ID: parse_opcode(context, first); break;
            case KW_JTABLE: parse_jtable(context, first); break;
            case KW_JCASE: parse_jcase(context, first); break;
            case KW_SRCSTEP: parse_srcstep(context, first); break;
            case KW_LINE: parse_line(context, first); break;
            case KW_TRACEEVENT: parse_traceevent(context, first); break;
            default: rxaserat(context, first, "Invalid label, opcode or directive"); break;
        }
    }
}

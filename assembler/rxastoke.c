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

// REXX Assembler
// Assembler_Token Library

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>
#include "rxasgrmr.h"
#include "rxas.h"
#include "rxasassm.h"
#include "rxfloatformat.h"


/* Assembler_Token Factory */
Assembler_Token* rxast_f(Assembler_Context* context, int type) {
    int extra_for_value;

    /* This is a good place to process token values (e.g. lowercase, type
     * conversion). First step is to work out the size, so we can malloc
     * enough memory  */
    switch (type) {
        case LABEL:
        case ID:
        case FUNC:
        case STRING:
        case HEX:
        case DECIMAL:
        case FLOAT: // FLOAT could be a DECIMAL - therefore, we store the float value and the string
            extra_for_value = (int)(context->cursor - context->top - sizeof(((Assembler_Token*)0)->token_value) + 1);
            if (extra_for_value < 0) extra_for_value = 0;
            break;
        default:
            extra_for_value = 0;
    }

    Assembler_Token* token = malloc(sizeof(Assembler_Token) + extra_for_value);
    token->token_type = type;

    /* Link it up */
    if (context->token_tail) {
        token->token_next = 0;
        token->token_prev = context->token_tail;
        context->token_tail->token_next = token;
        context->token_tail = token;
    }
    else {
        context->token_head = token;
        context->token_tail = token;
        token->token_next = 0;
        token->token_prev = 0;
    }
    token->token_number = ++(context->token_counter);
    token->token_subtype = 0;
    token->length = context->cursor - context->top;
    token->line = context->line;
    token->column = context->top - context->linestart + 1;
    token->token_source = context->top;
    token->optimised = 0;

    /* Now we work out the useful token value */
    char *buffer;
    char *c;
    char *integer_end;
    switch (type) {
        case INT:
            /* Need to null terminate - sigh */
            buffer = malloc(token->length + 1);
            memcpy(buffer, token->token_source, token->length);
            buffer[token->length] = 0;
            integer_end = buffer;
            if (rxinteger_parse(buffer, &integer_end, &token->token_value.integer) ||
                *integer_end != 0) {
                token->token_value.integer = 0;
                rxaserat(context, token, "integer literal is outside the signed 64-bit range");
            }
            free(buffer);
            break;
        case FLOAT:
            memcpy(token->token_value.string, token->token_source, token->length);
            token->token_value.string[token->length] = 0;
            {
                int special = rx_double_from_special_literal(token->token_source, token->length,
                                                             &token->token_value.real);
                if (special < 0) {
                    rxaserat(context, token, "NaN literal bits must encode a binary64 NaN");
                    token->token_value.real = NAN;
                }
                else if (!special)
                    token->token_value.real = atof((char*)token->token_value.string); // NOLINT
            }
            break;
        case LABEL:
            memcpy(token->token_value.string, token->token_source, token->length);
            token->token_value.string[token->length-1] = 0; /* Remove the ":" */
            for (c = (char*)token->token_value.string; *c; ++c) *c = (char) tolower(*c);
            break;
        case ID:
            memcpy(token->token_value.string, token->token_source, token->length);
            token->token_value.string[token->length] = 0;
            for (c = (char*)token->token_value.string; *c; ++c) *c = (char) tolower(*c);
            break;
        case RREG:
        case GREG:
        case AREG:
            /* Need to null terminate */
            buffer = malloc(token->length);
            memcpy(buffer, token->token_source + 1, token->length - 1);
            buffer[token->length - 1] = 0;
            token->token_value.integer = atoi(buffer); // NOLINT
            free(buffer);
            /* Subtype = type of register */
            token->token_subtype = tolower(token->token_source[0]);
            break;
        case FUNC:
            memcpy(token->token_value.string, token->token_source, token->length);
            token->token_value.string[token->length-2] = 0; /* Remove the "()" */
            for (c = (char*)token->token_value.string; *c; ++c) *c = (char) tolower(*c);
            break;
        case CHAR:
            token->token_value.character = 0;
            (void)rxas_decode_char_literal(context, token,
                                           &token->token_value.character);
            break;
        case STRING:
            /* Remove the "s */
            memcpy(token->token_value.string, token->token_source + 1, token->length - 2);
            token->token_value.string[token->length-2] = 0;
            break;
        case DECIMAL: // 'd' is removed
            memcpy(token->token_value.string, token->token_source, token->length - 1);
            token->token_value.string[token->length - 1] = 0;
            break;
        case HEX:
            memcpy(token->token_value.string, token->token_source, token->length);
            token->token_value.string[token->length] = 0;
            break;
        default:
            token->token_value.integer = 0;
    }

    context->top = context->cursor;

    return token;
}

/* Create an optimised ID token which is not in the source input
 * If from_token if specified the source position (e.g. line number) is taken
 * from the from_token position, otherwise the position is set to zero.
 * Returns a new token with value as the new_id */
Assembler_Token* rxas_tid(Assembler_Context* context, Assembler_Token *from_token, char* new_id) {
    int extra_for_value;

    /* Create New Assembler_Token */
    extra_for_value =
            (int) strlen(new_id) - (int) sizeof(((Assembler_Token *) 0)->token_value) + 1;
    if (extra_for_value < 0) extra_for_value = 0;

    Assembler_Token *token = malloc(sizeof(Assembler_Token) + extra_for_value);
    token->token_type = ID;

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
    token->token_subtype = 0;
    if (from_token) {
        token->length = from_token->length;
        token->line = from_token->line;
        token->column = from_token->column;
        token->token_source = from_token->token_source;
    }
    else {
        token->length = 0;
        token->line = 0;
        token->column = 0;
        token->token_source = 0;
    }
    token->optimised = 1;

    /* New value */
    strcpy((char*)token->token_value.string, new_id);

    return token;
}

Assembler_Token* rxas_tint(Assembler_Context* context, Assembler_Token *from_token, rxinteger value) {
    Assembler_Token *token = malloc(sizeof(Assembler_Token));
    token->token_type = INT;
    /* Keep synthesized tokens off the physical scanner chain used by rxasque_span. */
    token->token_prev = 0;
    token->token_next = context->synth_token_head;
    context->synth_token_head = token;
    token->token_number = ++(context->token_counter);
    token->token_subtype = 0;
    if (from_token) {
        token->length = from_token->length;
        token->line = from_token->line;
        token->column = from_token->column;
        token->token_source = from_token->token_source;
    } else {
        token->length = 0;
        token->line = 0;
        token->column = 0;
        token->token_source = 0;
    }
    token->optimised = 1;
    token->token_value.integer = value;
    return token;
}

Assembler_Token* rxas_tstr(Assembler_Context* context, Assembler_Token *from_token, const char *str) {
    int extra_for_value;
    Assembler_Token *token;

    if (!str) str = "";
    extra_for_value =
            (int) strlen(str) - (int) sizeof(((Assembler_Token *) 0)->token_value) + 1;
    if (extra_for_value < 0) extra_for_value = 0;
    token = malloc(sizeof(Assembler_Token) + (size_t)extra_for_value);
    token->token_type = STRING;
    /* Keep synthesized tokens off the physical scanner chain used by rxasque_span. */
    token->token_prev = 0;
    token->token_next = context->synth_token_head;
    context->synth_token_head = token;
    token->token_number = ++(context->token_counter);
    token->token_subtype = 0;
    if (from_token) {
        token->length = from_token->length;
        token->line = from_token->line;
        token->column = from_token->column;
        token->token_source = from_token->token_source;
    } else {
        token->length = 0;
        token->line = 0;
        token->column = 0;
        token->token_source = 0;
    }
    token->optimised = 1;
    strcpy((char *)token->token_value.string, str);
    return token;
}

void rxasp_t(Assembler_Token* token) {
/*
    printf("%d:%d %s \"%.*s\"", (int)token->line, (int)token->column,
           token_type_name(token->token_type),
           (int)token->length,token->token_source);
*/
    printf("%s", rxas_tpn(token->token_type));
    switch (token->token_type) {
        case INT:
            printf("[%d] ", (int) token->token_value.integer);
            break;
        case FLOAT:
            printf("[%f] ", token->token_value.real);
            break;
        case CHAR:
            printf("[%c] ", token->token_value.character);
            break;
        case RREG:
        case AREG:
        case GREG:
            printf("[%c%d] ", token->token_subtype, (int) token->token_value.integer);
            break;
        case LABEL:
        case ID:
        case FUNC:
        case STRING:
        case HEX:
        case DECIMAL:
            printf("[%s] ", token->token_value.string);
            break;
        default:
            printf(" ");
    }
}

void rxasf_t(Assembler_Context* context) {
    Assembler_Token *t = context->token_head;
    Assembler_Token *n;
    while (t) {
        n = t->token_next;
        free(t);
        t = n;
    }
    context->token_head = 0;
    context->token_tail = 0;
    t = context->synth_token_head;
    while (t) {
        n = t->token_next;
        free(t);
        t = n;
    }
    context->synth_token_head = 0;
}

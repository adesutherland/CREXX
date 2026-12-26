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

static int is_digit(unsigned char c) {
    return c >= '0' && c <= '9';
}

static int is_hex_digit(unsigned char c) {
    c = rxas_ascii_lower(c);
    return is_digit(c) || (c >= 'a' && c <= 'f');
}

static int is_name_start(unsigned char c) {
    /* The bootstrap recognises ASCII syntax and passes UTF-8 name bytes through. */
    c = rxas_ascii_lower(c);
    return (c >= 'a' && c <= 'z') || c == '_' || c >= 0x80;
}

static int is_name_continuation(unsigned char c) {
    return is_name_start(c) || is_digit(c) || c == '-' || c == '.' || c == '#';
}

/* RXAS also separates tokens with Unicode space separators. Match their
 * UTF-8 encodings without consulting Unicode identifier categories. */
static size_t utf8_space_width(const char *p, const char *end) {
    unsigned char first, second, third;
    if (end - p < 2) return 0;
    first = (unsigned char)p[0];
    second = (unsigned char)p[1];
    if (first == 0xc2) return second == 0xa0 ? 2 : 0; /* U+00A0 */
    if (end - p < 3) return 0;
    third = (unsigned char)p[2];
    if (first == 0xe1 && second == 0x9a && third == 0x80) return 3; /* U+1680 */
    if (first == 0xe2 && second == 0x80) {
        /* U+2000 through U+200A, plus U+202F. */
        if ((third >= 0x80 && third <= 0x8a) || third == 0xaf) return 3;
    }
    if (first == 0xe2 && second == 0x81 && third == 0x9f) return 3; /* U+205F */
    if (first == 0xe3 && second == 0x80 && third == 0x80) return 3; /* U+3000 */
    return 0;
}

static int is_line_end(char c) {
    return c == '\r' || c == '\n';
}

static char *line_end(Assembler_Context *s, char *p, char *end) {
    char first = *p++;
    if (first == '\r' && p < end && *p == '\n') ++p;
    ++s->line;
    s->linestart = p;
    return p;
}

static char *block_comment(Assembler_Context *s, char *p, char *end) {
    size_t depth = 1;
    while (p < end) {
        if (is_line_end(*p)) {
            p = line_end(s, p, end);
        } else if (end - p >= 2 && p[0] == '/' && p[1] == '*') {
            ++depth;
            p += 2;
        } else if (end - p >= 2 && p[0] == '*' && p[1] == '/') {
            p += 2;
            if (--depth == 0) {
                s->top = p;
                return p;
            }
        } else {
            if (*p == '\0') rxaserrf(s, s->line, 0, 1, "Illegal Character");
            ++p;
        }
    }
    rxaserrf(s, s->line + 1, 0, 1, "Error EOS before comment end");
    return end;
}

static char *digits_end(char *p, char *end) {
    while (p < end && is_digit(*p)) ++p;
    return p;
}

static int matches_word3(const char *p, const char *word) {
    return rxas_ascii_lower(p[0]) == word[0] && rxas_ascii_lower(p[1]) == word[1] &&
           rxas_ascii_lower(p[2]) == word[2];
}

static int scan_name(char *p, char *end, char **cursor) {
    char *after = p + 1;
    while (after < end && is_name_continuation(*after)) {
        if ((unsigned char)*after >= 0x80 && utf8_space_width(after, end)) break;
        ++after;
    }
    *cursor = after;

    if (after < end && *after == ':') {
        *cursor = after + 1;
        return LABEL;
    }
    if (end - after >= 2 && after[0] == '(' && after[1] == ')') {
        *cursor = after + 2;
        return FUNC;
    }

    if (after - p == 3) {
        if (matches_word3(p, "inf")) return FLOAT;
        if (matches_word3(p, "nan")) {
            if (end - after >= 18 && *after == '(' && after[17] == ')') {
                char *hex = after + 1;
                while (hex < after + 17 && is_hex_digit(*hex)) ++hex;
                if (hex == after + 17) *cursor = after + 18;
            }
            return FLOAT;
        }
    }

    if (after > p + 1 && digits_end(p + 1, after) == after) {
        switch (rxas_ascii_lower(*p)) {
            case 'r': return RREG;
            case 'g': return GREG;
            case 'a': return AREG;
        }
    }
    return ID;
}

static int scan_number(char *p, char *end, char **cursor) {
    char *digits;
    int type = INT;

    if (end - p >= 2 && p[0] == '0' && rxas_ascii_lower(p[1]) == 'x') {
        p += 2;
        while (end - p >= 2 && is_hex_digit(p[0]) && is_hex_digit(p[1])) p += 2;
        *cursor = p;
        return HEX;
    }

    if (*p == '+' || *p == '-') {
        ++p;
        if (end - p >= 3 && matches_word3(p, "inf")) {
            *cursor = p + 3;
            return FLOAT;
        }
    }
    digits = p;
    p = digits_end(digits, end);
    if (p < end && *p == '.' &&
        (p > digits || (end - p >= 2 && is_digit(p[1])))) {
        p = digits_end(p + 1, end);
        type = FLOAT;
    } else if (p == digits) {
        return ERROR;
    }

    if (p < end && rxas_ascii_lower(*p) == 'e') {
        char *exponent = p + 1;
        char *after;
        if (exponent < end && (*exponent == '+' || *exponent == '-')) ++exponent;
        after = digits_end(exponent, end);
        if (after > exponent) {
            p = after;
            type = FLOAT;
        }
    }
    if (p < end && *p == 'd') {
        ++p;
        type = DECIMAL;
    }
    *cursor = p;
    return type;
}

static int scan_directive(char *p, char *end, char **cursor) {
    static const struct {
        const char *name;
        int type;
    } directives[] = {
        {"globals", KW_GLOBALS}, {"locals", KW_LOCALS}, {"expose", KW_EXPOSE},
        {"traceevent", KW_TRACEEVENT}, {"srcstep", KW_SRCSTEP}, {"line", KW_LINE},
        {"task", KW_TASK}, {"meta", KW_META}, {"const", KW_CONST},
        {"jtable", KW_JTABLE}, {"jcase", KW_JCASE}, {"class", KW_CLASS},
        {"attr", KW_ATTR}, {"interface", KW_INTERFACE},
        {"implements", KW_IMPLEMENTS}, {"extends", KW_EXTENDS}, {"member", KW_MEMBER}
    };
    size_t i;
    for (i = 0; i < sizeof(directives) / sizeof(directives[0]); ++i) {
        const char *name = directives[i].name;
        char *after = p + 1;
        while (after < end && *name && rxas_ascii_lower(*after) == *name) {
            ++name;
            ++after;
        }
        if (!*name) {
            *cursor = after;
            return directives[i].type;
        }
    }
    return ERROR;
}

static int scan_string(char *p, char *end, char **cursor) {
    char *closing = NULL;
    char *q;
    for (q = p + 1; q < end && *q && !is_line_end(*q); ++q) {
        if (*q != '"') continue;
        closing = q + 1;
        /* A backslash can stand alone or escape a quote. Keep the quote as
         * a possible terminator unless we find a longer complete literal. */
        if (q[-1] != '\\') break;
    }
    if (!closing) return ERROR;
    *cursor = closing;
    return STRING;
}

/* CHAR can contain one UTF-8 scalar, with or without an escape prefix.
 * The shared token decoder determines whether it decodes to one byte. */
static char *scalar_end(char *p, char *end) {
    unsigned char lead, next;
    size_t length, i;
    if (p == end || !*p || is_line_end(*p)) return NULL;
    lead = (unsigned char)*p;
    if (lead < 0x80) return p + 1;
    if (lead >= 0xc2 && lead <= 0xdf) length = 2;
    else if (lead >= 0xe0 && lead <= 0xef) length = 3;
    else if (lead >= 0xf0 && lead <= 0xf4) length = 4;
    else return NULL;
    if ((size_t)(end - p) < length) return NULL;
    next = (unsigned char)p[1];
    if ((lead == 0xe0 && next < 0xa0) || (lead == 0xed && next >= 0xa0) ||
        (lead == 0xf0 && next < 0x90) || (lead == 0xf4 && next >= 0x90)) return NULL;
    for (i = 1; i < length; ++i) {
        if (((unsigned char)p[i] & 0xc0) != 0x80) return NULL;
    }
    return p + length;
}

static int scan_char(char *p, char *end, char **cursor) {
    char *after;
    ++p;
    if (p == end || *p == '\'') return ERROR;
    if (*p == '\\') {
        after = scalar_end(p + 1, end);
        if (after && after < end && *after == '\'') {
            *cursor = after + 1;
            return CHAR;
        }
    }
    after = scalar_end(p, end);
    if (after && after < end && *after == '\'') {
        *cursor = after + 1;
        return CHAR;
    }
    return ERROR;
}

/* buff_end is exclusive. EOS does not require a sentinel byte. The token
 * factory advances top after each accepted token. Keep an illegal prefix
 * in the following span so diagnostics quote the whole unrecognised word. */
int rx_scan(Assembler_Context *s, char *buff_end) {
    char *p = s->cursor;

    while (p < buff_end) {
        unsigned char c = (unsigned char)*p;
        switch (c) {
            case ' ': case '\t': case '\v': case '\f':
                s->top = ++p;
                continue;
            case 0xc2: case 0xe1: case 0xe2: case 0xe3: {
                size_t width = utf8_space_width(p, buff_end);
                if (width) {
                    p += width;
                    s->top = p;
                    continue;
                }
                break;
            }
            case '*':
                /* Keep the pending NEWLINE token's original source span. */
                while (++p < buff_end && !is_line_end(*p)) {
                    if (*p == '\0') rxaserrf(s, s->line, 0, 1, "Illegal Character");
                }
                continue;
            case '/':
                if (buff_end - p >= 2 && p[1] == '*') {
                    p = block_comment(s, p + 2, buff_end);
                    continue;
                }
                break;
            case '\r': case '\n':
                s->cursor = line_end(s, p, buff_end);
                return NEWLINE;
        }

        s->cursor = p + 1;
        if (is_name_start(c)) return scan_name(p, buff_end, &s->cursor);
        if (is_digit(c) || c == '+' || c == '-') return scan_number(p, buff_end, &s->cursor);
        switch (c) {
            case '.':
                if (buff_end - p >= 2 && is_digit(p[1])) return scan_number(p, buff_end, &s->cursor);
                return scan_directive(p, buff_end, &s->cursor);
            case '"': return scan_string(p, buff_end, &s->cursor);
            case '\'': return scan_char(p, buff_end, &s->cursor);
            case '=': return EQUAL;
            case ',': return COMMA;
            default: return ERROR;
        }
    }
    s->cursor = p;
    return EOS;
}

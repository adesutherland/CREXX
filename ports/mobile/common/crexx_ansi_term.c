/* cREXX License (MIT)
 * Copyright (c) 2026 the cREXX contributors
 *
 * Portable UTF-8 / ANSI terminal cell model. See crexx_ansi_term.h.
 * Supported: C0 (BEL BS HT LF VT FF CR), ESC 7/8/c/D/E/M, CSI cursor motion,
 * erase, insert/delete line/char, scroll region, SGR (16/256/24-bit colour),
 * DEC private modes 7/25/47/1047/1049/1000/1002/1003/2004, OSC 0/2 title.
 */
#include "crexx_ansi_term.h"

#include <stdlib.h>
#include <string.h>

#define CT_MAX_DIM 1024
#define CT_MAX_SCROLLBACK 100000
#define CT_MAX_PARAMS 32
#define CT_OSC_MAX 512

enum { ST_GROUND, ST_ESC, ST_ESC_INTER, ST_CSI, ST_OSC, ST_OSC_ESC };

typedef struct ct_pen {
    uint32_t fg, bg;
    unsigned char fg_default, bg_default;
    uint16_t attrs;
} ct_pen;

typedef struct ct_line {
    CrexxAnsiCell *cells;
    int length;
} ct_line;

typedef struct ct_saved {
    int x, y;
    ct_pen pen;
    int valid;
} ct_saved;

struct CrexxAnsiTerm {
    int cols, rows;
    CrexxAnsiCell *primary;
    CrexxAnsiCell *alternate;
    CrexxAnsiCell *screen;      /* primary or alternate */
    int alt_active;
    int x, y;
    int wrap_pending;
    int top, bottom;            /* scroll region, inclusive, 0-based */
    int autowrap;
    int cursor_visible;
    ct_pen pen;
    ct_saved saved_primary, saved_alt;
    uint32_t default_fg, default_bg;
    /* scrollback ring */
    ct_line *history;
    int history_capacity;
    int history_count;
    int history_head;           /* index of oldest line */
    int view_offset;
    /* parser */
    int state;
    int params[CT_MAX_PARAMS];
    int param_count;
    int param_has_digit;
    char private_marker;
    char intermediate;
    char osc[CT_OSC_MAX + 1];
    size_t osc_length;
    /* utf-8 */
    uint32_t utf8_code;
    int utf8_need;
    uint32_t utf8_min;
    /* observable */
    uint64_t generation;
    uint32_t bell_count;
    uint32_t mouse_modes;
    char title[128];
};

/* ---- colour ------------------------------------------------------------- */

static const uint32_t ct_base16[16] = {
    0x1D1F21FFu, 0xCC342BFFu, 0x198844FFu, 0xD8A31AFFu,
    0x3971EDFFu, 0xA36AC7FFu, 0x3998C7FFu, 0xC5C8C6FFu,
    0x707880FFu, 0xFF5F56FFu, 0x5FD75FFFu, 0xFFD75FFFu,
    0x5F87FFFFu, 0xD787FFFFu, 0x5FD7FFFFu, 0xFFFFFFFFu
};

uint32_t crexx_ansi_palette(int index) {
    static const uint32_t level[6] = {0u, 95u, 135u, 175u, 215u, 255u};
    if (index < 0) index = 0;
    if (index > 255) index = 255;
    if (index < 16) return ct_base16[index];
    if (index < 232) {
        int i = index - 16;
        uint32_t r = level[(i / 36) % 6], g = level[(i / 6) % 6], b = level[i % 6];
        return (r << 24) | (g << 16) | (b << 8) | 0xFFu;
    } else {
        uint32_t v = 8u + 10u * (uint32_t)(index - 232);
        return (v << 24) | (v << 16) | (v << 8) | 0xFFu;
    }
}

static uint32_t ct_rgb(int r, int g, int b) {
    if (r < 0) r = 0;
    if (r > 255) r = 255;
    if (g < 0) g = 0;
    if (g > 255) g = 255;
    if (b < 0) b = 0;
    if (b > 255) b = 255;
    return ((uint32_t)r << 24) | ((uint32_t)g << 16) | ((uint32_t)b << 8) | 0xFFu;
}

/* ---- width -------------------------------------------------------------- */

typedef struct ct_range { uint32_t first, last; } ct_range;

static const ct_range ct_zero_width[] = {
    {0x0300, 0x036F}, {0x0483, 0x0489}, {0x0591, 0x05BD}, {0x0610, 0x061A},
    {0x064B, 0x065F}, {0x0E31, 0x0E31}, {0x0E34, 0x0E3A}, {0x1AB0, 0x1AFF},
    {0x1DC0, 0x1DFF}, {0x200B, 0x200F}, {0x2028, 0x202E}, {0x2060, 0x2064},
    {0x20D0, 0x20FF}, {0xFE00, 0xFE0F}, {0xFE20, 0xFE2F}, {0xFEFF, 0xFEFF},
    {0x1F3FB, 0x1F3FF}, {0xE0100, 0xE01EF}
};

static const ct_range ct_wide[] = {
    {0x1100, 0x115F}, {0x231A, 0x231B}, {0x2329, 0x232A}, {0x23E9, 0x23EC},
    {0x23F0, 0x23F0}, {0x23F3, 0x23F3}, {0x25FD, 0x25FE}, {0x2614, 0x2615},
    {0x2648, 0x2653}, {0x267F, 0x267F}, {0x2693, 0x2693}, {0x26A1, 0x26A1},
    {0x26AA, 0x26AB}, {0x26BD, 0x26BE}, {0x26C4, 0x26C5}, {0x26CE, 0x26CE},
    {0x26D4, 0x26D4}, {0x26EA, 0x26EA}, {0x26F2, 0x26F3}, {0x26F5, 0x26F5},
    {0x26FA, 0x26FA}, {0x26FD, 0x26FD}, {0x2705, 0x2705}, {0x270A, 0x270B},
    {0x2728, 0x2728}, {0x274C, 0x274C}, {0x274E, 0x274E}, {0x2753, 0x2755},
    {0x2757, 0x2757}, {0x2795, 0x2797}, {0x27B0, 0x27B0}, {0x27BF, 0x27BF},
    {0x2B1B, 0x2B1C}, {0x2B50, 0x2B50}, {0x2B55, 0x2B55}, {0x2E80, 0x303E},
    {0x3041, 0x33FF}, {0x3400, 0x4DBF}, {0x4E00, 0x9FFF}, {0xA000, 0xA4CF},
    {0xA960, 0xA97F}, {0xAC00, 0xD7A3}, {0xF900, 0xFAFF}, {0xFE10, 0xFE19},
    {0xFE30, 0xFE6F}, {0xFF00, 0xFF60}, {0xFFE0, 0xFFE6}, {0x16FE0, 0x16FE4},
    {0x17000, 0x18CFF}, {0x1B000, 0x1B2FF}, {0x1F004, 0x1F004}, {0x1F0CF, 0x1F0CF},
    {0x1F18E, 0x1F18E}, {0x1F191, 0x1F19A}, {0x1F200, 0x1F251}, {0x1F300, 0x1F320},
    {0x1F32D, 0x1F335}, {0x1F337, 0x1F37C}, {0x1F37E, 0x1F393}, {0x1F3A0, 0x1F3CA},
    {0x1F3CF, 0x1F3D3}, {0x1F3E0, 0x1F3F0}, {0x1F3F4, 0x1F3F4}, {0x1F3F8, 0x1F43E},
    {0x1F440, 0x1F440}, {0x1F442, 0x1F4FC}, {0x1F4FF, 0x1F53D}, {0x1F54B, 0x1F54E},
    {0x1F550, 0x1F567}, {0x1F57A, 0x1F57A}, {0x1F595, 0x1F596}, {0x1F5A4, 0x1F5A4},
    {0x1F5FB, 0x1F64F}, {0x1F680, 0x1F6C5}, {0x1F6CC, 0x1F6CC}, {0x1F6D0, 0x1F6D2},
    {0x1F6D5, 0x1F6D7}, {0x1F6DC, 0x1F6DF}, {0x1F6EB, 0x1F6EC}, {0x1F6F4, 0x1F6FC},
    {0x1F7E0, 0x1F7EB}, {0x1F7F0, 0x1F7F0}, {0x1F90C, 0x1F93A}, {0x1F93C, 0x1F945},
    {0x1F947, 0x1F9FF}, {0x1FA70, 0x1FAFF}, {0x20000, 0x2FFFD}, {0x30000, 0x3FFFD}
};

static int ct_in(const ct_range *ranges, size_t count, uint32_t c) {
    size_t lo = 0, hi = count;
    while (lo < hi) {
        size_t mid = lo + (hi - lo) / 2;
        if (c < ranges[mid].first) hi = mid;
        else if (c > ranges[mid].last) lo = mid + 1;
        else return 1;
    }
    return 0;
}

int crexx_ansi_wcwidth(uint32_t c) {
    if (c < 0x300) return 1;
    if (ct_in(ct_zero_width, sizeof(ct_zero_width) / sizeof(ct_zero_width[0]), c)) return 0;
    if (ct_in(ct_wide, sizeof(ct_wide) / sizeof(ct_wide[0]), c)) return 2;
    return 1;
}

/* ---- helpers ------------------------------------------------------------ */

static void ct_touch(CrexxAnsiTerm *t) { t->generation++; }

static CrexxAnsiCell ct_blank(const CrexxAnsiTerm *t) {
    CrexxAnsiCell c;
    c.codepoint = ' ';
    c.fg = t->pen.fg_default ? t->default_fg : t->pen.fg;
    c.bg = t->pen.bg_default ? t->default_bg : t->pen.bg;
    c.attrs = 0;
    c.reserved = 0;
    if (t->pen.attrs & CREXX_ANSI_INVERSE) {
        uint32_t s = c.fg; c.fg = c.bg; c.bg = s;
    }
    /* Erase uses the background colour only (xterm "bce"). */
    c.fg = t->default_fg;
    return c;
}

static CrexxAnsiCell ct_default_blank(const CrexxAnsiTerm *t) {
    CrexxAnsiCell c;
    c.codepoint = ' ';
    c.fg = t->default_fg;
    c.bg = t->default_bg;
    c.attrs = 0;
    c.reserved = 0;
    return c;
}

static CrexxAnsiCell *ct_row(CrexxAnsiTerm *t, int y) { return t->screen + (size_t)y * (size_t)t->cols; }

static void ct_fill(CrexxAnsiCell *cells, size_t count, CrexxAnsiCell value) {
    size_t i;
    for (i = 0; i < count; ++i) cells[i] = value;
}

static void ct_history_push(CrexxAnsiTerm *t, const CrexxAnsiCell *row, int cols) {
    ct_line *slot;
    int length = cols;
    if (!t->history_capacity || t->alt_active) return;
    while (length > 0 && row[length - 1].codepoint == ' ' &&
           row[length - 1].bg == t->default_bg && !(row[length - 1].attrs & CREXX_ANSI_UNDERLINE))
        --length;
    if (t->history_count < t->history_capacity) {
        slot = &t->history[(t->history_head + t->history_count) % t->history_capacity];
        t->history_count++;
    } else {
        slot = &t->history[t->history_head];
        t->history_head = (t->history_head + 1) % t->history_capacity;
    }
    free(slot->cells);
    slot->cells = NULL;
    slot->length = 0;
    if (length > 0) {
        slot->cells = (CrexxAnsiCell *)malloc(sizeof(CrexxAnsiCell) * (size_t)length);
        if (slot->cells) {
            memcpy(slot->cells, row, sizeof(CrexxAnsiCell) * (size_t)length);
            slot->length = length;
        }
    }
    if (t->view_offset > 0 && t->view_offset < t->history_count) t->view_offset++;
}

/* Scroll region [top,bottom] up by n lines. */
static void ct_scroll_up(CrexxAnsiTerm *t, int top, int bottom, int n) {
    int height = bottom - top + 1, i;
    CrexxAnsiCell blank = ct_blank(t);
    if (n <= 0 || height <= 0) return;
    if (n > height) n = height;
    if (top == 0 && !t->alt_active) {
        for (i = 0; i < n; ++i) ct_history_push(t, ct_row(t, i), t->cols);
    }
    if (n < height) {
        memmove(ct_row(t, top), ct_row(t, top + n),
                sizeof(CrexxAnsiCell) * (size_t)t->cols * (size_t)(height - n));
    }
    ct_fill(ct_row(t, bottom - n + 1), (size_t)t->cols * (size_t)n, blank);
}

static void ct_scroll_down(CrexxAnsiTerm *t, int top, int bottom, int n) {
    int height = bottom - top + 1;
    CrexxAnsiCell blank = ct_blank(t);
    if (n <= 0 || height <= 0) return;
    if (n > height) n = height;
    if (n < height) {
        memmove(ct_row(t, top + n), ct_row(t, top),
                sizeof(CrexxAnsiCell) * (size_t)t->cols * (size_t)(height - n));
    }
    ct_fill(ct_row(t, top), (size_t)t->cols * (size_t)n, blank);
}

static void ct_linefeed(CrexxAnsiTerm *t) {
    t->wrap_pending = 0;
    if (t->y == t->bottom) ct_scroll_up(t, t->top, t->bottom, 1);
    else if (t->y < t->rows - 1) t->y++;
}

static void ct_reverse_index(CrexxAnsiTerm *t) {
    t->wrap_pending = 0;
    if (t->y == t->top) ct_scroll_down(t, t->top, t->bottom, 1);
    else if (t->y > 0) t->y--;
}

static void ct_clamp(CrexxAnsiTerm *t) {
    if (t->x < 0) t->x = 0;
    if (t->x >= t->cols) t->x = t->cols - 1;
    if (t->y < 0) t->y = 0;
    if (t->y >= t->rows) t->y = t->rows - 1;
}

/* Clear the partner of a wide glyph that is about to be overwritten. */
static void ct_unwide(CrexxAnsiTerm *t, int x, int y) {
    CrexxAnsiCell *row = ct_row(t, y);
    CrexxAnsiCell blank = ct_default_blank(t);
    if (row[x].attrs & CREXX_ANSI_WIDE_TRAILER) {
        if (x > 0) { blank.bg = row[x - 1].bg; row[x - 1] = blank; row[x - 1].bg = blank.bg; }
    } else if (row[x].attrs & CREXX_ANSI_WIDE) {
        if (x + 1 < t->cols) { blank.bg = row[x + 1].bg; row[x + 1] = blank; }
    }
}

static void ct_put(CrexxAnsiTerm *t, uint32_t cp) {
    int width = crexx_ansi_wcwidth(cp);
    CrexxAnsiCell cell, *row;
    if (width == 0) return;  /* combining marks are not composed */
    if (t->wrap_pending) {
        t->wrap_pending = 0;
        if (t->autowrap) {
            t->x = 0;
            ct_linefeed(t);
        }
    }
    if (width == 2 && t->x == t->cols - 1) {
        if (t->autowrap) {
            row = ct_row(t, t->y);
            ct_unwide(t, t->x, t->y);
            row[t->x] = ct_blank(t);
            t->x = 0;
            ct_linefeed(t);
        } else {
            width = 1;
            cp = 0xFFFD;
        }
    }
    if (width == 2 && t->cols < 2) { width = 1; cp = 0xFFFD; }
    cell.codepoint = cp;
    cell.fg = t->pen.fg_default ? t->default_fg : t->pen.fg;
    cell.bg = t->pen.bg_default ? t->default_bg : t->pen.bg;
    cell.attrs = (uint16_t)(t->pen.attrs & 0x00FFu);
    cell.reserved = 0;
    if (cell.attrs & CREXX_ANSI_INVERSE) {
        uint32_t s = cell.fg; cell.fg = cell.bg; cell.bg = s;
    }
    if (cell.attrs & CREXX_ANSI_HIDDEN) cell.fg = cell.bg;
    row = ct_row(t, t->y);
    ct_unwide(t, t->x, t->y);
    if (width == 2) {
        ct_unwide(t, t->x + 1, t->y);
        cell.attrs |= CREXX_ANSI_WIDE;
        row[t->x] = cell;
        cell.attrs = (uint16_t)((cell.attrs & ~CREXX_ANSI_WIDE) | CREXX_ANSI_WIDE_TRAILER);
        cell.codepoint = 0;
        row[t->x + 1] = cell;
    } else {
        row[t->x] = cell;
    }
    if (t->x + width >= t->cols) {
        t->x = t->cols - 1;
        t->wrap_pending = 1;
    } else {
        t->x += width;
    }
}

/* ---- erase -------------------------------------------------------------- */

static void ct_erase_line_range(CrexxAnsiTerm *t, int y, int from, int to) {
    CrexxAnsiCell *row = ct_row(t, y);
    CrexxAnsiCell blank = ct_blank(t);
    int x;
    if (from < 0) from = 0;
    if (to > t->cols) to = t->cols;
    if (from >= to) return;
    if (from > 0) ct_unwide(t, from, y);
    if (to < t->cols) ct_unwide(t, to - 1, y);
    for (x = from; x < to; ++x) row[x] = blank;
}

static void ct_erase_display(CrexxAnsiTerm *t, int mode) {
    int y;
    switch (mode) {
    case 0:
        ct_erase_line_range(t, t->y, t->x, t->cols);
        for (y = t->y + 1; y < t->rows; ++y) ct_erase_line_range(t, y, 0, t->cols);
        break;
    case 1:
        for (y = 0; y < t->y; ++y) ct_erase_line_range(t, y, 0, t->cols);
        ct_erase_line_range(t, t->y, 0, t->x + 1);
        break;
    case 3:
        if (!t->alt_active) {
            int i;
            for (i = 0; i < t->history_capacity; ++i) {
                free(t->history[i].cells);
                t->history[i].cells = NULL;
                t->history[i].length = 0;
            }
            t->history_count = 0;
            t->history_head = 0;
            t->view_offset = 0;
        }
        /* fall through: xterm also clears the screen for ED 3 in practice */
    case 2:
        for (y = 0; y < t->rows; ++y) ct_erase_line_range(t, y, 0, t->cols);
        break;
    default:
        break;
    }
}

/* ---- SGR ---------------------------------------------------------------- */

static int ct_param(const CrexxAnsiTerm *t, int index, int fallback) {
    if (index >= t->param_count) return fallback;
    return t->params[index] < 0 ? fallback : t->params[index];
}

static void ct_pen_reset(CrexxAnsiTerm *t) {
    t->pen.fg = t->default_fg;
    t->pen.bg = t->default_bg;
    t->pen.fg_default = 1;
    t->pen.bg_default = 1;
    t->pen.attrs = 0;
}

static void ct_sgr(CrexxAnsiTerm *t) {
    int i;
    if (t->param_count == 0) { ct_pen_reset(t); return; }
    for (i = 0; i < t->param_count; ++i) {
        int p = t->params[i] < 0 ? 0 : t->params[i];
        if (p == 0) ct_pen_reset(t);
        else if (p == 1) t->pen.attrs |= CREXX_ANSI_BOLD;
        else if (p == 2) t->pen.attrs |= CREXX_ANSI_DIM;
        else if (p == 3) t->pen.attrs |= CREXX_ANSI_ITALIC;
        else if (p == 4 || p == 21) t->pen.attrs |= CREXX_ANSI_UNDERLINE;
        else if (p == 5 || p == 6) t->pen.attrs |= CREXX_ANSI_BLINK;
        else if (p == 7) t->pen.attrs |= CREXX_ANSI_INVERSE;
        else if (p == 8) t->pen.attrs |= CREXX_ANSI_HIDDEN;
        else if (p == 9) t->pen.attrs |= CREXX_ANSI_STRIKE;
        else if (p == 22) t->pen.attrs &= (uint16_t)~(CREXX_ANSI_BOLD | CREXX_ANSI_DIM);
        else if (p == 23) t->pen.attrs &= (uint16_t)~CREXX_ANSI_ITALIC;
        else if (p == 24) t->pen.attrs &= (uint16_t)~CREXX_ANSI_UNDERLINE;
        else if (p == 25) t->pen.attrs &= (uint16_t)~CREXX_ANSI_BLINK;
        else if (p == 27) t->pen.attrs &= (uint16_t)~CREXX_ANSI_INVERSE;
        else if (p == 28) t->pen.attrs &= (uint16_t)~CREXX_ANSI_HIDDEN;
        else if (p == 29) t->pen.attrs &= (uint16_t)~CREXX_ANSI_STRIKE;
        else if (p >= 30 && p <= 37) { t->pen.fg = crexx_ansi_palette(p - 30); t->pen.fg_default = 0; }
        else if (p == 39) { t->pen.fg = t->default_fg; t->pen.fg_default = 1; }
        else if (p >= 40 && p <= 47) { t->pen.bg = crexx_ansi_palette(p - 40); t->pen.bg_default = 0; }
        else if (p == 49) { t->pen.bg = t->default_bg; t->pen.bg_default = 1; }
        else if (p >= 90 && p <= 97) { t->pen.fg = crexx_ansi_palette(p - 90 + 8); t->pen.fg_default = 0; }
        else if (p >= 100 && p <= 107) { t->pen.bg = crexx_ansi_palette(p - 100 + 8); t->pen.bg_default = 0; }
        else if (p == 38 || p == 48) {
            uint32_t colour;
            int ok = 0;
            if (i + 2 < t->param_count && t->params[i + 1] == 5) {
                colour = crexx_ansi_palette(ct_param(t, i + 2, 0));
                i += 2; ok = 1;
            } else if (i + 4 < t->param_count && t->params[i + 1] == 2) {
                colour = ct_rgb(ct_param(t, i + 2, 0), ct_param(t, i + 3, 0), ct_param(t, i + 4, 0));
                i += 4; ok = 1;
            } else {
                break;  /* malformed extended colour: ignore the remainder */
            }
            if (ok) {
                if (p == 38) { t->pen.fg = colour; t->pen.fg_default = 0; }
                else { t->pen.bg = colour; t->pen.bg_default = 0; }
            }
        }
    }
}

/* ---- modes -------------------------------------------------------------- */

static void ct_save_cursor(CrexxAnsiTerm *t) {
    ct_saved *s = t->alt_active ? &t->saved_alt : &t->saved_primary;
    s->x = t->x; s->y = t->y; s->pen = t->pen; s->valid = 1;
}

static void ct_restore_cursor(CrexxAnsiTerm *t) {
    ct_saved *s = t->alt_active ? &t->saved_alt : &t->saved_primary;
    if (s->valid) { t->x = s->x; t->y = s->y; t->pen = s->pen; }
    else { t->x = 0; t->y = 0; ct_pen_reset(t); }
    t->wrap_pending = 0;
    ct_clamp(t);
}

static void ct_set_alt(CrexxAnsiTerm *t, int on, int save_cursor, int clear) {
    if (on == t->alt_active) return;
    if (on) {
        if (save_cursor) ct_save_cursor(t);
        t->alt_active = 1;
        t->screen = t->alternate;
        if (clear) ct_fill(t->alternate, (size_t)t->cols * (size_t)t->rows, ct_default_blank(t));
        t->view_offset = 0;
    } else {
        t->alt_active = 0;
        t->screen = t->primary;
        if (save_cursor) ct_restore_cursor(t);
    }
    t->top = 0;
    t->bottom = t->rows - 1;
    t->wrap_pending = 0;
}

static void ct_dec_mode(CrexxAnsiTerm *t, int mode, int set) {
    switch (mode) {
    case 7: t->autowrap = set; if (!set) t->wrap_pending = 0; break;
    case 25: t->cursor_visible = set; break;
    case 47: case 1047: ct_set_alt(t, set, 0, set); break;
    case 1048: if (set) ct_save_cursor(t); else ct_restore_cursor(t); break;
    case 1049: ct_set_alt(t, set, 1, 1); break;
    case 1000: if (set) t->mouse_modes |= CREXX_ANSI_MODE_MOUSE_BUTTON; else t->mouse_modes &= ~CREXX_ANSI_MODE_MOUSE_BUTTON; break;
    case 1002: if (set) t->mouse_modes |= CREXX_ANSI_MODE_MOUSE_DRAG; else t->mouse_modes &= ~CREXX_ANSI_MODE_MOUSE_DRAG; break;
    case 1003: if (set) t->mouse_modes |= CREXX_ANSI_MODE_MOUSE_ANY; else t->mouse_modes &= ~CREXX_ANSI_MODE_MOUSE_ANY; break;
    case 2004: if (set) t->mouse_modes |= CREXX_ANSI_MODE_PASTE; else t->mouse_modes &= ~CREXX_ANSI_MODE_PASTE; break;
    default: break;
    }
}

/* ---- CSI dispatch ------------------------------------------------------- */

static void ct_csi(CrexxAnsiTerm *t, char final) {
    int n = ct_param(t, 0, 1), i, y;
    if (n == 0 && final != 'J' && final != 'K' && final != 'm' && final != 'r' &&
        final != 'h' && final != 'l' && final != 'g' && final != 'n') n = 1;
    if (t->private_marker == '?') {
        if (final == 'h' || final == 'l') {
            for (i = 0; i < t->param_count; ++i) ct_dec_mode(t, t->params[i], final == 'h');
        }
        return;
    }
    if (t->private_marker || t->intermediate) return;  /* unsupported variants */
    switch (final) {
    case 'A': t->y -= n; if (t->y < t->top && t->y + n >= t->top) t->y = t->top; t->wrap_pending = 0; break;
    case 'B': case 'e': t->y += n; if (t->y > t->bottom && t->y - n <= t->bottom) t->y = t->bottom; t->wrap_pending = 0; break;
    case 'C': case 'a': t->x += n; t->wrap_pending = 0; break;
    case 'D': t->x -= n; t->wrap_pending = 0; break;
    case 'E': t->y += n; t->x = 0; t->wrap_pending = 0; break;
    case 'F': t->y -= n; t->x = 0; t->wrap_pending = 0; break;
    case 'G': case '`': t->x = n - 1; t->wrap_pending = 0; break;
    case 'd': t->y = n - 1; t->wrap_pending = 0; break;
    case 'H': case 'f':
        t->y = ct_param(t, 0, 1); if (t->y == 0) t->y = 1; t->y -= 1;
        t->x = ct_param(t, 1, 1); if (t->x == 0) t->x = 1; t->x -= 1;
        t->wrap_pending = 0;
        break;
    case 'J': ct_erase_display(t, ct_param(t, 0, 0)); break;
    case 'K': {
        int mode = ct_param(t, 0, 0);
        if (mode == 0) ct_erase_line_range(t, t->y, t->x, t->cols);
        else if (mode == 1) ct_erase_line_range(t, t->y, 0, t->x + 1);
        else if (mode == 2) ct_erase_line_range(t, t->y, 0, t->cols);
        break;
    }
    case 'X': ct_erase_line_range(t, t->y, t->x, t->x + n); break;
    case 'L':
        if (t->y >= t->top && t->y <= t->bottom) ct_scroll_down(t, t->y, t->bottom, n);
        t->x = 0;
        break;
    case 'M':
        if (t->y >= t->top && t->y <= t->bottom) {
            /* Deleting lines never feeds scrollback. */
            int saved_top_zero = t->alt_active;
            t->alt_active = 1;
            ct_scroll_up(t, t->y, t->bottom, n);
            t->alt_active = saved_top_zero;
        }
        t->x = 0;
        break;
    case 'S': ct_scroll_up(t, t->top, t->bottom, n); break;
    case 'T': ct_scroll_down(t, t->top, t->bottom, n); break;
    case 'P': {
        CrexxAnsiCell *row = ct_row(t, t->y);
        if (n > t->cols - t->x) n = t->cols - t->x;
        ct_unwide(t, t->x, t->y);
        memmove(row + t->x, row + t->x + n, sizeof(CrexxAnsiCell) * (size_t)(t->cols - t->x - n));
        ct_fill(row + t->cols - n, (size_t)n, ct_blank(t));
        break;
    }
    case '@': {
        CrexxAnsiCell *row = ct_row(t, t->y);
        if (n > t->cols - t->x) n = t->cols - t->x;
        ct_unwide(t, t->x, t->y);
        memmove(row + t->x + n, row + t->x, sizeof(CrexxAnsiCell) * (size_t)(t->cols - t->x - n));
        ct_fill(row + t->x, (size_t)n, ct_blank(t));
        break;
    }
    case 'm': ct_sgr(t); break;
    case 'r': {
        int top = ct_param(t, 0, 1), bottom = ct_param(t, 1, t->rows);
        if (top < 1) top = 1;
        if (bottom < 1 || bottom > t->rows) bottom = t->rows;
        if (top < bottom) {
            t->top = top - 1; t->bottom = bottom - 1;
            t->x = 0; t->y = 0; t->wrap_pending = 0;
        }
        break;
    }
    case 's': ct_save_cursor(t); break;
    case 'u': ct_restore_cursor(t); break;
    default: break;
    }
    ct_clamp(t);
    (void)y;
}

static void ct_osc(CrexxAnsiTerm *t) {
    size_t i = 0;
    int code = 0;
    t->osc[t->osc_length] = 0;
    while (i < t->osc_length && t->osc[i] >= '0' && t->osc[i] <= '9') {
        code = code * 10 + (t->osc[i] - '0');
        ++i;
    }
    if (i < t->osc_length && t->osc[i] == ';' && (code == 0 || code == 2)) {
        size_t length = t->osc_length - i - 1;
        if (length >= sizeof(t->title)) length = sizeof(t->title) - 1;
        memcpy(t->title, t->osc + i + 1, length);
        t->title[length] = 0;
    }
}

static void ct_esc(CrexxAnsiTerm *t, char c) {
    switch (c) {
    case '7': ct_save_cursor(t); break;
    case '8': ct_restore_cursor(t); break;
    case 'D': ct_linefeed(t); break;
    case 'E': t->x = 0; ct_linefeed(t); break;
    case 'M': ct_reverse_index(t); break;
    case 'c': crexx_ansi_term_reset(t, 0); break;
    default: break;
    }
}

/* ---- byte pump ---------------------------------------------------------- */

static void ct_control(CrexxAnsiTerm *t, unsigned char c) {
    switch (c) {
    case 0x07: t->bell_count++; break;
    case 0x08: if (t->x > 0) t->x--; t->wrap_pending = 0; break;
    case 0x09: {
        int next = (t->x / 8 + 1) * 8;
        t->x = next >= t->cols ? t->cols - 1 : next;
        t->wrap_pending = 0;
        break;
    }
    case 0x0A: case 0x0B: case 0x0C: t->x = 0; ct_linefeed(t); break;
    case 0x0D: t->x = 0; t->wrap_pending = 0; break;
    default: break;
    }
}

static void ct_codepoint(CrexxAnsiTerm *t, uint32_t cp) {
    if (cp < 0x20 || cp == 0x7F) { ct_control(t, (unsigned char)cp); return; }
    if (cp >= 0x80 && cp < 0xA0) return;  /* C1 controls are not interpreted */
    ct_put(t, cp);
}

static void ct_ground_byte(CrexxAnsiTerm *t, unsigned char b) {
    if (t->utf8_need) {
        if ((b & 0xC0u) == 0x80u) {
            t->utf8_code = (t->utf8_code << 6) | (b & 0x3Fu);
            if (--t->utf8_need == 0) {
                uint32_t cp = t->utf8_code;
                if (cp < t->utf8_min || cp > 0x10FFFF || (cp >= 0xD800 && cp <= 0xDFFF)) cp = 0xFFFD;
                ct_codepoint(t, cp);
            }
            return;
        }
        t->utf8_need = 0;
        ct_codepoint(t, 0xFFFD);
        /* reprocess this byte below */
    }
    if (b < 0x80u) { ct_codepoint(t, b); return; }
    if ((b & 0xE0u) == 0xC0u) { t->utf8_code = b & 0x1Fu; t->utf8_need = 1; t->utf8_min = 0x80; return; }
    if ((b & 0xF0u) == 0xE0u) { t->utf8_code = b & 0x0Fu; t->utf8_need = 2; t->utf8_min = 0x800; return; }
    if ((b & 0xF8u) == 0xF0u) { t->utf8_code = b & 0x07u; t->utf8_need = 3; t->utf8_min = 0x10000; return; }
    ct_codepoint(t, 0xFFFD);
}

static void ct_begin_csi(CrexxAnsiTerm *t) {
    t->state = ST_CSI;
    t->param_count = 0;
    t->param_has_digit = 0;
    t->private_marker = 0;
    t->intermediate = 0;
}

void crexx_ansi_term_write(CrexxAnsiTerm *t, const char *bytes, size_t length) {
    size_t i;
    if (!t || !bytes || !length) return;
    t->view_offset = 0;
    for (i = 0; i < length; ++i) {
        unsigned char b = (unsigned char)bytes[i];
        switch (t->state) {
        case ST_GROUND:
            if (b == 0x1B) {
                if (t->utf8_need) { t->utf8_need = 0; ct_codepoint(t, 0xFFFD); }
                t->state = ST_ESC;
            } else {
                ct_ground_byte(t, b);
            }
            break;
        case ST_ESC:
            if (b == '[') ct_begin_csi(t);
            else if (b == ']') { t->state = ST_OSC; t->osc_length = 0; }
            else if (b == '(' || b == ')' || b == '*' || b == '+' || b == '#' || b == '%') t->state = ST_ESC_INTER;
            else if (b == 0x1B) t->state = ST_ESC;
            else if (b < 0x20) { ct_control(t, b); }
            else { ct_esc(t, (char)b); t->state = ST_GROUND; }
            break;
        case ST_ESC_INTER:
            t->state = ST_GROUND;  /* charset designation etc.: consumed */
            break;
        case ST_CSI:
            if (b >= '0' && b <= '9') {
                if (t->param_count == 0) { t->params[0] = 0; t->param_count = 1; }
                if (t->params[t->param_count - 1] < 0) t->params[t->param_count - 1] = 0;
                if (t->params[t->param_count - 1] < 100000)
                    t->params[t->param_count - 1] = t->params[t->param_count - 1] * 10 + (b - '0');
                t->param_has_digit = 1;
            } else if (b == ';' || b == ':') {
                if (t->param_count == 0) { t->params[0] = -1; t->param_count = 1; }
                if (t->param_count < CT_MAX_PARAMS) t->params[t->param_count++] = -1;
            } else if (b == '?' || b == '>' || b == '<' || b == '=') {
                t->private_marker = (char)b;
            } else if (b >= 0x20 && b <= 0x2F) {
                t->intermediate = (char)b;
            } else if (b >= 0x40 && b <= 0x7E) {
                ct_csi(t, (char)b);
                t->state = ST_GROUND;
            } else if (b == 0x1B) {
                t->state = ST_ESC;
            } else if (b < 0x20) {
                ct_control(t, b);
            } else {
                t->state = ST_GROUND;
            }
            break;
        case ST_OSC:
            if (b == 0x07) { ct_osc(t); t->state = ST_GROUND; }
            else if (b == 0x1B) t->state = ST_OSC_ESC;
            else if (t->osc_length < CT_OSC_MAX) t->osc[t->osc_length++] = (char)b;
            break;
        case ST_OSC_ESC:
            if (b == '\\') { ct_osc(t); t->state = ST_GROUND; }
            else { t->state = ST_ESC; i--; }  /* reprocess as a new escape */
            break;
        default:
            t->state = ST_GROUND;
            break;
        }
    }
    ct_touch(t);
}

/* ---- lifecycle ---------------------------------------------------------- */

static int ct_clamp_dim(int v) {
    if (v < 1) return 1;
    if (v > CT_MAX_DIM) return CT_MAX_DIM;
    return v;
}

CrexxAnsiTerm *crexx_ansi_term_create(int cols, int rows, int scrollback) {
    CrexxAnsiTerm *t = (CrexxAnsiTerm *)calloc(1, sizeof(*t));
    size_t count;
    if (!t) return NULL;
    t->cols = ct_clamp_dim(cols);
    t->rows = ct_clamp_dim(rows);
    if (scrollback < 0) scrollback = 0;
    if (scrollback > CT_MAX_SCROLLBACK) scrollback = CT_MAX_SCROLLBACK;
    count = (size_t)t->cols * (size_t)t->rows;
    t->primary = (CrexxAnsiCell *)malloc(sizeof(CrexxAnsiCell) * count);
    t->alternate = (CrexxAnsiCell *)malloc(sizeof(CrexxAnsiCell) * count);
    t->history_capacity = scrollback;
    t->history = scrollback ? (ct_line *)calloc((size_t)scrollback, sizeof(ct_line)) : NULL;
    if (!t->primary || !t->alternate || (scrollback && !t->history)) {
        crexx_ansi_term_destroy(t);
        return NULL;
    }
    t->default_fg = 0xE6E6E6FFu;
    t->default_bg = 0x101418FFu;
    crexx_ansi_term_reset(t, 1);
    return t;
}

void crexx_ansi_term_destroy(CrexxAnsiTerm *t) {
    int i;
    if (!t) return;
    for (i = 0; i < t->history_capacity && t->history; ++i) free(t->history[i].cells);
    free(t->history);
    free(t->primary);
    free(t->alternate);
    free(t);
}

void crexx_ansi_term_reset(CrexxAnsiTerm *t, int clear_scrollback) {
    if (!t) return;
    ct_pen_reset(t);
    t->alt_active = 0;
    t->screen = t->primary;
    ct_fill(t->primary, (size_t)t->cols * (size_t)t->rows, ct_default_blank(t));
    ct_fill(t->alternate, (size_t)t->cols * (size_t)t->rows, ct_default_blank(t));
    t->x = t->y = 0;
    t->wrap_pending = 0;
    t->top = 0;
    t->bottom = t->rows - 1;
    t->autowrap = 1;
    t->cursor_visible = 1;
    memset(&t->saved_primary, 0, sizeof(t->saved_primary));
    memset(&t->saved_alt, 0, sizeof(t->saved_alt));
    t->state = ST_GROUND;
    t->utf8_need = 0;
    t->mouse_modes = 0;
    t->title[0] = 0;
    t->view_offset = 0;
    if (clear_scrollback && t->history) {
        int i;
        for (i = 0; i < t->history_capacity; ++i) {
            free(t->history[i].cells);
            t->history[i].cells = NULL;
            t->history[i].length = 0;
        }
        t->history_count = 0;
        t->history_head = 0;
    }
    ct_touch(t);
}

static int ct_resize_buffer(CrexxAnsiCell **buffer, int old_cols, int old_rows,
                            int cols, int rows, int keep_bottom, CrexxAnsiCell blank) {
    CrexxAnsiCell *next = (CrexxAnsiCell *)malloc(sizeof(CrexxAnsiCell) * (size_t)cols * (size_t)rows);
    int y, copy_rows = old_rows < rows ? old_rows : rows;
    int copy_cols = old_cols < cols ? old_cols : cols;
    int src_start = keep_bottom > 0 ? keep_bottom : 0;
    if (!next) return -1;
    ct_fill(next, (size_t)cols * (size_t)rows, blank);
    for (y = 0; y < copy_rows; ++y) {
        memcpy(next + (size_t)y * (size_t)cols,
               *buffer + (size_t)(y + src_start) * (size_t)old_cols,
               sizeof(CrexxAnsiCell) * (size_t)copy_cols);
        if (copy_cols < old_cols && copy_cols > 0 &&
            (next[(size_t)y * (size_t)cols + (size_t)copy_cols - 1].attrs & CREXX_ANSI_WIDE)) {
            next[(size_t)y * (size_t)cols + (size_t)copy_cols - 1] = blank;
        }
    }
    free(*buffer);
    *buffer = next;
    return 0;
}

int crexx_ansi_term_resize(CrexxAnsiTerm *t, int cols, int rows) {
    int shift = 0, y;
    CrexxAnsiCell blank;
    if (!t || cols < 1 || rows < 1) return -1;
    cols = ct_clamp_dim(cols);
    rows = ct_clamp_dim(rows);
    if (cols == t->cols && rows == t->rows) return 0;
    blank = ct_default_blank(t);
    /* When shrinking height, keep the rows around the cursor (push the top of
     * the primary screen into history like a real terminal). */
    if (rows < t->rows && t->y >= rows) shift = t->y - rows + 1;
    if (shift > 0 && !t->alt_active) {
        for (y = 0; y < shift; ++y) ct_history_push(t, t->primary + (size_t)y * (size_t)t->cols, t->cols);
    }
    if (ct_resize_buffer(&t->primary, t->cols, t->rows, cols, rows, t->alt_active ? 0 : shift, blank) ||
        ct_resize_buffer(&t->alternate, t->cols, t->rows, cols, rows, t->alt_active ? shift : 0, blank)) {
        return -1;
    }
    t->screen = t->alt_active ? t->alternate : t->primary;
    t->cols = cols;
    t->rows = rows;
    t->y -= shift;
    t->top = 0;
    t->bottom = rows - 1;
    t->wrap_pending = 0;
    ct_clamp(t);
    if (t->saved_primary.x >= cols) t->saved_primary.x = cols - 1;
    if (t->saved_primary.y >= rows) t->saved_primary.y = rows - 1;
    if (t->saved_alt.x >= cols) t->saved_alt.x = cols - 1;
    if (t->saved_alt.y >= rows) t->saved_alt.y = rows - 1;
    t->view_offset = 0;
    ct_touch(t);
    return 0;
}

void crexx_ansi_term_set_theme(CrexxAnsiTerm *t, uint32_t fg, uint32_t bg) {
    size_t i, count;
    if (!t) return;
    count = (size_t)t->cols * (size_t)t->rows;
    /* Recolour cells still using the old defaults so a theme switch is live. */
    for (i = 0; i < count; ++i) {
        if (t->primary[i].fg == t->default_fg) t->primary[i].fg = fg;
        if (t->primary[i].bg == t->default_bg) t->primary[i].bg = bg;
        if (t->alternate[i].fg == t->default_fg) t->alternate[i].fg = fg;
        if (t->alternate[i].bg == t->default_bg) t->alternate[i].bg = bg;
    }
    t->default_fg = fg;
    t->default_bg = bg;
    if (t->pen.fg_default) t->pen.fg = fg;
    if (t->pen.bg_default) t->pen.bg = bg;
    ct_touch(t);
}

int crexx_ansi_term_scroll_view(CrexxAnsiTerm *t, int delta) {
    if (!t) return 0;
    if (t->alt_active) { t->view_offset = 0; return 0; }
    t->view_offset += delta;
    if (t->view_offset < 0) t->view_offset = 0;
    if (t->view_offset > t->history_count) t->view_offset = t->history_count;
    ct_touch(t);
    return t->view_offset;
}

uint64_t crexx_ansi_term_generation(const CrexxAnsiTerm *t) { return t ? t->generation : 0; }

void crexx_ansi_term_info(const CrexxAnsiTerm *t, CrexxAnsiInfo *info) {
    if (!info) return;
    memset(info, 0, sizeof(*info));
    if (!t) return;
    info->cols = t->cols;
    info->rows = t->rows;
    info->cursor_col = t->x;
    info->cursor_row = t->y + t->view_offset;
    info->cursor_visible = t->cursor_visible && t->view_offset == 0;
    info->alt_screen = t->alt_active;
    info->scrollback_lines = t->history_count;
    info->view_offset = t->view_offset;
    info->default_fg = t->default_fg;
    info->default_bg = t->default_bg;
    info->bell_count = t->bell_count;
    info->mouse_modes = t->mouse_modes;
    info->generation = t->generation;
    memcpy(info->title, t->title, sizeof(info->title));
}

long crexx_ansi_term_snapshot(const CrexxAnsiTerm *t, CrexxAnsiCell *out, size_t capacity) {
    size_t count;
    int y, offset;
    if (!t || !out) return -1;
    count = (size_t)t->cols * (size_t)t->rows;
    if (capacity < count) return -1;
    offset = t->alt_active ? 0 : t->view_offset;
    for (y = 0; y < t->rows; ++y) {
        int source = y - offset;  /* <0 means history line */
        CrexxAnsiCell *dest = out + (size_t)y * (size_t)t->cols;
        if (source >= 0) {
            memcpy(dest, t->screen + (size_t)source * (size_t)t->cols,
                   sizeof(CrexxAnsiCell) * (size_t)t->cols);
        } else {
            int history_index = t->history_count + source;
            const ct_line *line;
            int length;
            ct_fill(dest, (size_t)t->cols, ct_default_blank(t));
            if (history_index < 0) continue;
            line = &t->history[(t->history_head + history_index) % t->history_capacity];
            length = line->length < t->cols ? line->length : t->cols;
            if (length > 0) memcpy(dest, line->cells, sizeof(CrexxAnsiCell) * (size_t)length);
        }
    }
    return (long)count;
}

static size_t ct_utf8(uint32_t cp, char *out) {
    if (cp < 0x80) { out[0] = (char)cp; return 1; }
    if (cp < 0x800) { out[0] = (char)(0xC0 | (cp >> 6)); out[1] = (char)(0x80 | (cp & 0x3F)); return 2; }
    if (cp < 0x10000) {
        out[0] = (char)(0xE0 | (cp >> 12)); out[1] = (char)(0x80 | ((cp >> 6) & 0x3F));
        out[2] = (char)(0x80 | (cp & 0x3F)); return 3;
    }
    out[0] = (char)(0xF0 | (cp >> 18)); out[1] = (char)(0x80 | ((cp >> 12) & 0x3F));
    out[2] = (char)(0x80 | ((cp >> 6) & 0x3F)); out[3] = (char)(0x80 | (cp & 0x3F));
    return 4;
}

size_t crexx_ansi_term_row_text(const CrexxAnsiTerm *t, int row, char *out, size_t capacity) {
    CrexxAnsiCell *cells;
    size_t used = 0, keep = 0;
    int x;
    if (!out || !capacity) return 0;
    out[0] = 0;
    if (!t || row < 0 || row >= t->rows) return 0;
    cells = (CrexxAnsiCell *)malloc(sizeof(CrexxAnsiCell) * (size_t)t->cols * (size_t)t->rows);
    if (!cells) return 0;
    crexx_ansi_term_snapshot(t, cells, (size_t)t->cols * (size_t)t->rows);
    for (x = 0; x < t->cols; ++x) {
        const CrexxAnsiCell *c = cells + (size_t)row * (size_t)t->cols + (size_t)x;
        char buf[4];
        size_t n;
        if (c->attrs & CREXX_ANSI_WIDE_TRAILER) continue;
        n = ct_utf8(c->codepoint ? c->codepoint : ' ', buf);
        if (used + n >= capacity) break;
        memcpy(out + used, buf, n);
        used += n;
        if (c->codepoint != ' ') keep = used;
    }
    free(cells);
    out[keep] = 0;
    return keep;
}

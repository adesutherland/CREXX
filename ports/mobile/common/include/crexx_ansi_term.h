/* cREXX License (MIT)
 * Copyright (c) 2026 the cREXX contributors
 *
 * Portable C99 UTF-8 / ANSI (VT100/xterm subset) terminal cell model shared by
 * the Android and iOS hosts. It owns parsing, colour resolution, cursor state,
 * alternate screen and scrollback; renderers only draw resolved RGBA cells.
 * The object is not thread-safe: the mobile host serialises access.
 */
#ifndef CREXX_ANSI_TERM_H
#define CREXX_ANSI_TERM_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Cell attribute bits. */
#define CREXX_ANSI_BOLD          0x0001u
#define CREXX_ANSI_DIM           0x0002u
#define CREXX_ANSI_ITALIC        0x0004u
#define CREXX_ANSI_UNDERLINE     0x0008u
#define CREXX_ANSI_INVERSE       0x0010u
#define CREXX_ANSI_STRIKE        0x0020u
#define CREXX_ANSI_BLINK         0x0040u
#define CREXX_ANSI_HIDDEN        0x0080u
/* Layout flags: the first cell of a double-width glyph and its trailer. */
#define CREXX_ANSI_WIDE          0x0100u
#define CREXX_ANSI_WIDE_TRAILER  0x0200u

/* One screen cell. Colours are resolved 0xRRGGBBAA; INVERSE is already
 * applied, so renderers draw fg/bg exactly as given. */
typedef struct CrexxAnsiCell {
    uint32_t codepoint;
    uint32_t fg;
    uint32_t bg;
    uint16_t attrs;
    uint16_t reserved;
} CrexxAnsiCell;

typedef struct CrexxAnsiTerm CrexxAnsiTerm;

typedef struct CrexxAnsiInfo {
    int cols;
    int rows;
    int cursor_col;
    int cursor_row;
    int cursor_visible;
    int alt_screen;
    int scrollback_lines;   /* lines currently stored (primary screen) */
    int view_offset;        /* lines scrolled back from the live bottom */
    uint32_t default_fg;
    uint32_t default_bg;
    uint32_t bell_count;
    uint32_t mouse_modes;   /* DEC 1000/1002/1003/2004 requests, bit set */
    uint64_t generation;
    char title[128];
} CrexxAnsiInfo;

/* Mouse/paste mode request bits reported in CrexxAnsiInfo.mouse_modes. */
#define CREXX_ANSI_MODE_MOUSE_BUTTON 0x1u
#define CREXX_ANSI_MODE_MOUSE_DRAG   0x2u
#define CREXX_ANSI_MODE_MOUSE_ANY    0x4u
#define CREXX_ANSI_MODE_PASTE        0x8u

/* cols/rows are clamped to 1..1024; scrollback 0..100000 lines. */
CrexxAnsiTerm *crexx_ansi_term_create(int cols, int rows, int scrollback);
void crexx_ansi_term_destroy(CrexxAnsiTerm *term);

/* Feed output bytes (UTF-8 text and escape sequences). Partial sequences and
 * partial UTF-8 are retained across calls. LF also returns the carriage. */
void crexx_ansi_term_write(CrexxAnsiTerm *term, const char *bytes, size_t length);

/* Resize preserving content (reflow is not performed; lines are clipped or
 * padded, and the cursor is clamped). Returns 0 or -1 on invalid input/OOM. */
int crexx_ansi_term_resize(CrexxAnsiTerm *term, int cols, int rows);

/* Full reset (RIS). Scrollback is kept unless clear_scrollback is nonzero. */
void crexx_ansi_term_reset(CrexxAnsiTerm *term, int clear_scrollback);

/* Theme defaults used for SGR 39/49 and resets (0xRRGGBBAA). */
void crexx_ansi_term_set_theme(CrexxAnsiTerm *term, uint32_t fg, uint32_t bg);

/* Scroll the visible view into history. delta > 0 moves back (older).
 * The view snaps to live output on the next write. Returns the new offset. */
int crexx_ansi_term_scroll_view(CrexxAnsiTerm *term, int delta);

uint64_t crexx_ansi_term_generation(const CrexxAnsiTerm *term);
void crexx_ansi_term_info(const CrexxAnsiTerm *term, CrexxAnsiInfo *info);

/* Copy the currently visible cols*rows cells (row-major) into out. Returns the
 * number of cells written, or -1 if capacity is too small. */
long crexx_ansi_term_snapshot(const CrexxAnsiTerm *term, CrexxAnsiCell *out,
                              size_t capacity);

/* Convenience for tests and accessibility: visible row text as UTF-8 with
 * trailing blanks trimmed. Returns bytes written (excluding NUL). */
size_t crexx_ansi_term_row_text(const CrexxAnsiTerm *term, int row,
                                char *out, size_t capacity);

/* Resolve an xterm 256-colour palette index to 0xRRGGBBAA. */
uint32_t crexx_ansi_palette(int index);

/* Display width of a Unicode scalar: 0 (combining), 1 or 2. */
int crexx_ansi_wcwidth(uint32_t codepoint);

#ifdef __cplusplus
}
#endif
#endif /* CREXX_ANSI_TERM_H */

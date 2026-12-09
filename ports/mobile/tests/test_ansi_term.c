/* cREXX License (MIT)
 * Unit qualification for the portable ANSI terminal model. */
#include "crexx_ansi_term.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int failures;

#define CHECK(cond, label) do { if (!(cond)) { failures++; \
    fprintf(stderr, "FAIL line %d: %s\n", __LINE__, label); } } while (0)

static CrexxAnsiCell cell_at(CrexxAnsiTerm *t, int col, int row) {
    CrexxAnsiInfo info;
    CrexxAnsiCell *cells, result;
    crexx_ansi_term_info(t, &info);
    cells = (CrexxAnsiCell *)malloc(sizeof(CrexxAnsiCell) * (size_t)info.cols * (size_t)info.rows);
    crexx_ansi_term_snapshot(t, cells, (size_t)info.cols * (size_t)info.rows);
    result = cells[(size_t)row * (size_t)info.cols + (size_t)col];
    free(cells);
    return result;
}

static void w(CrexxAnsiTerm *t, const char *s) { crexx_ansi_term_write(t, s, strlen(s)); }

static int row_is(CrexxAnsiTerm *t, int row, const char *expected) {
    char text[512];
    crexx_ansi_term_row_text(t, row, text, sizeof(text));
    if (strcmp(text, expected) != 0) {
        fprintf(stderr, "  row %d = [%s] expected [%s]\n", row, text, expected);
        return 0;
    }
    return 1;
}

int main(void) {
    CrexxAnsiTerm *t = crexx_ansi_term_create(20, 5, 100);
    CrexxAnsiInfo info;
    CrexxAnsiCell c;
    uint32_t def_fg, def_bg;
    CHECK(t != NULL, "create");
    if (!t) return 1;
    crexx_ansi_term_info(t, &info);
    def_fg = info.default_fg;
    def_bg = info.default_bg;

    /* Text, LF implies CR, generation advances. */
    w(t, "hello\nworld");
    CHECK(row_is(t, 0, "hello") && row_is(t, 1, "world"), "LF returns carriage");
    crexx_ansi_term_info(t, &info);
    CHECK(info.cursor_col == 5 && info.cursor_row == 1, "cursor after text");
    CHECK(info.generation > 0, "generation advances");

    /* 16-colour, bright, 256-colour and 24-bit SGR. */
    w(t, "\x1b[2J\x1b[H\x1b[31mR\x1b[92mG\x1b[38;5;196mX\x1b[38;2;10;20;30mT\x1b[48;2;1;2;3mB\x1b[0mN");
    CHECK(cell_at(t, 0, 0).fg == crexx_ansi_palette(1), "SGR 31");
    CHECK(cell_at(t, 1, 0).fg == crexx_ansi_palette(10), "SGR 92 bright");
    CHECK(cell_at(t, 2, 0).fg == 0xFF0000FFu, "SGR 38;5;196");
    CHECK(cell_at(t, 3, 0).fg == 0x0A141EFFu, "SGR 38;2 truecolor");
    CHECK(cell_at(t, 4, 0).bg == 0x010203FFu, "SGR 48;2 truecolor bg");
    c = cell_at(t, 5, 0);
    CHECK(c.fg == def_fg && c.bg == def_bg && c.attrs == 0, "SGR 0 reset");
    CHECK(crexx_ansi_palette(16) == 0x000000FFu && crexx_ansi_palette(231) == 0xFFFFFFFFu, "cube corners");
    CHECK(crexx_ansi_palette(232) == 0x080808FFu && crexx_ansi_palette(255) == 0xEEEEEEFFu, "grey ramp");

    /* Attributes and inverse (colours pre-swapped). */
    w(t, "\x1b[H\x1b[1;3;4;9mA\x1b[0;7;31mI\x1b[0m");
    c = cell_at(t, 0, 0);
    CHECK((c.attrs & (CREXX_ANSI_BOLD | CREXX_ANSI_ITALIC | CREXX_ANSI_UNDERLINE | CREXX_ANSI_STRIKE)) ==
          (CREXX_ANSI_BOLD | CREXX_ANSI_ITALIC | CREXX_ANSI_UNDERLINE | CREXX_ANSI_STRIKE), "attributes");
    c = cell_at(t, 1, 0);
    CHECK(c.bg == crexx_ansi_palette(1) && c.fg == def_bg, "inverse swaps");

    /* Cursor addressing and erase. */
    w(t, "\x1b[2J\x1b[3;5HX\x1b[1;1H");
    CHECK(cell_at(t, 4, 2).codepoint == 'X', "CUP row;col");
    w(t, "\x1b[3;1Habcdefgh\x1b[3;4H\x1b[K");
    CHECK(row_is(t, 2, "abc"), "EL 0");
    w(t, "\x1b[3;1Habcdefgh\x1b[3;4H\x1b[1K");
    CHECK(row_is(t, 2, "    efgh"), "EL 1");
    w(t, "\x1b[5;5H\x1b[2A\x1b[3C*");
    CHECK(cell_at(t, 7, 2).codepoint == '*', "CUU/CUF relative motion");

    /* UTF-8, wide glyphs and malformed input. */
    w(t, "\x1b[2J\x1b[H\xe2\x95\x94\xe6\x9d\xb1\xf0\x9f\x9a\x80|\xff!");
    CHECK(cell_at(t, 0, 0).codepoint == 0x2554, "box drawing");
    c = cell_at(t, 1, 0);
    CHECK(c.codepoint == 0x6771 && (c.attrs & CREXX_ANSI_WIDE), "CJK is wide");
    CHECK(cell_at(t, 2, 0).attrs & CREXX_ANSI_WIDE_TRAILER, "wide trailer");
    CHECK(cell_at(t, 3, 0).codepoint == 0x1F680 && (cell_at(t, 3, 0).attrs & CREXX_ANSI_WIDE), "emoji is wide");
    CHECK(cell_at(t, 5, 0).codepoint == '|', "after emoji");
    CHECK(cell_at(t, 6, 0).codepoint == 0xFFFD, "malformed UTF-8");
    CHECK(cell_at(t, 7, 0).codepoint == '!', "resync after malformed");
    /* Split UTF-8 across writes. */
    w(t, "\x1b[2;1H\xe6\x9d");
    w(t, "\xb1");
    CHECK(cell_at(t, 0, 1).codepoint == 0x6771, "split UTF-8");

    /* Autowrap and scrolling into history. */
    crexx_ansi_term_reset(t, 1);
    w(t, "12345678901234567890ab");
    CHECK(row_is(t, 0, "12345678901234567890") && row_is(t, 1, "ab"), "autowrap");
    w(t, "\n3\n4\n5\n6");
    crexx_ansi_term_info(t, &info);
    CHECK(info.scrollback_lines == 1 && row_is(t, 0, "ab"), "scroll into history");
    CHECK(crexx_ansi_term_scroll_view(t, 1) == 1 && row_is(t, 0, "12345678901234567890"), "scroll view");
    w(t, "");
    w(t, "7");
    crexx_ansi_term_info(t, &info);
    CHECK(info.view_offset == 0, "output snaps view to live");

    /* Alternate screen preserves the primary screen and cursor. */
    crexx_ansi_term_reset(t, 1);
    w(t, "primary\x1b[?1049h\x1b[2;2Halt");
    crexx_ansi_term_info(t, &info);
    CHECK(info.alt_screen && row_is(t, 1, " alt") && row_is(t, 0, ""), "enter alt screen");
    w(t, "\x1b[?1049l");
    crexx_ansi_term_info(t, &info);
    CHECK(!info.alt_screen && row_is(t, 0, "primary") && info.cursor_col == 7, "leave alt screen");

    /* Modes, title, bell. */
    w(t, "\x1b[?25l\x1b[?1002h\x1b]0;My Title\x07\x07");
    crexx_ansi_term_info(t, &info);
    CHECK(!info.cursor_visible, "DECTCEM hide");
    CHECK(info.mouse_modes & CREXX_ANSI_MODE_MOUSE_DRAG, "mouse mode");
    CHECK(strcmp(info.title, "My Title") == 0, "OSC title");
    CHECK(info.bell_count == 1, "BEL");
    w(t, "\x1b]2;Other\x1b\\");
    crexx_ansi_term_info(t, &info);
    CHECK(strcmp(info.title, "Other") == 0, "OSC title ST");

    /* Scroll region, insert/delete line, delete/insert char. */
    crexx_ansi_term_reset(t, 1);
    w(t, "a\nb\nc\nd\ne\x1b[2;4r\x1b[4;1H\n");
    CHECK(row_is(t, 0, "a") && row_is(t, 1, "c") && row_is(t, 2, "d") && row_is(t, 3, "") &&
          row_is(t, 4, "e"), "scroll region");
    w(t, "\x1b[r\x1b[1;1Habcdef\x1b[1;2H\x1b[2P");
    CHECK(row_is(t, 0, "adef"), "DCH");
    w(t, "\x1b[1;2H\x1b[2@");
    CHECK(row_is(t, 0, "a  def"), "ICH");

    /* Resize keeps content around the cursor. */
    crexx_ansi_term_reset(t, 1);
    w(t, "r0\nr1\nr2\nr3\nr4");
    CHECK(crexx_ansi_term_resize(t, 10, 3) == 0, "resize");
    crexx_ansi_term_info(t, &info);
    CHECK(info.cols == 10 && info.rows == 3 && row_is(t, 2, "r4") && info.cursor_row == 2, "resize keeps cursor row");
    CHECK(crexx_ansi_term_resize(t, 40, 12) == 0, "grow");
    crexx_ansi_term_info(t, &info);
    CHECK(info.cols == 40 && info.rows == 12, "grow dims");

    /* Theme switch recolours default cells live. */
    crexx_ansi_term_set_theme(t, 0x000000FFu, 0xFFFFFFFFu);
    c = cell_at(t, 0, 0);
    CHECK(c.fg == 0x000000FFu && c.bg == 0xFFFFFFFFu, "theme recolour");

    /* Width table. */
    CHECK(crexx_ansi_wcwidth('A') == 1 && crexx_ansi_wcwidth(0x0301) == 0 &&
          crexx_ansi_wcwidth(0x4E00) == 2 && crexx_ansi_wcwidth(0x1F600) == 2, "wcwidth");

    crexx_ansi_term_destroy(t);
    if (failures) {
        printf("ANSI_TERM_FAIL|failures=%d\n", failures);
        return 1;
    }
    printf("ANSI_TERM_PASS\n");
    return 0;
}

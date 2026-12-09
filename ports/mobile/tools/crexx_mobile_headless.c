/* cREXX License (MIT)
 * Headless mobile runner: executes an RXBIN (or the embedded showcase) through
 * the mobile host and prints the final rendered screen with ANSI colours.
 *
 *   crexx_mobile_headless [-c cols] [-r rows] [-t timeout_ms] [-p] [file.rxbin ...] [-- args]
 *     -p   plain text (no colour escapes)
 */
#include "crexx_mobile_host.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static unsigned char *read_file(const char *path, size_t *length) {
    FILE *f = fopen(path, "rb");
    unsigned char *data;
    long size;
    if (!f) return NULL;
    if (fseek(f, 0, SEEK_END) != 0 || (size = ftell(f)) <= 0 || fseek(f, 0, SEEK_SET) != 0) {
        fclose(f);
        return NULL;
    }
    data = (unsigned char *)malloc((size_t)size);
    if (data && fread(data, 1, (size_t)size, f) != (size_t)size) { free(data); data = NULL; }
    fclose(f);
    *length = (size_t)size;
    return data;
}

static void put_utf8(uint32_t cp) {
    char b[4];
    int n;
    if (cp < 0x80) { b[0] = (char)cp; n = 1; }
    else if (cp < 0x800) { b[0] = (char)(0xC0 | (cp >> 6)); b[1] = (char)(0x80 | (cp & 0x3F)); n = 2; }
    else if (cp < 0x10000) { b[0] = (char)(0xE0 | (cp >> 12)); b[1] = (char)(0x80 | ((cp >> 6) & 0x3F)); b[2] = (char)(0x80 | (cp & 0x3F)); n = 3; }
    else { b[0] = (char)(0xF0 | (cp >> 18)); b[1] = (char)(0x80 | ((cp >> 12) & 0x3F)); b[2] = (char)(0x80 | ((cp >> 6) & 0x3F)); b[3] = (char)(0x80 | (cp & 0x3F)); n = 4; }
    fwrite(b, 1, (size_t)n, stdout);
}

int main(int argc, char **argv) {
    int cols = 48, rows = 40, timeout = 30000, plain = 0, i, loaded = 0, state;
    int pargc = 0;
    const char *pargv[32];
    CrexxMobileHost *h;
    CrexxAnsiInfo info;
    CrexxAnsiCell *cells;
    char error[512];

    for (i = 1; i < argc; ++i) {
        if (!strcmp(argv[i], "--")) {
            for (++i; i < argc && pargc < 32; ++i) pargv[pargc++] = argv[i];
            break;
        }
        if (!strcmp(argv[i], "-c") && i + 1 < argc) cols = atoi(argv[++i]);
        else if (!strcmp(argv[i], "-r") && i + 1 < argc) rows = atoi(argv[++i]);
        else if (!strcmp(argv[i], "-t") && i + 1 < argc) timeout = atoi(argv[++i]);
        else if (!strcmp(argv[i], "-p")) plain = 1;
    }
    h = crexx_mobile_host_create(cols, rows);
    if (!h) return 2;
    for (i = 1; i < argc; ++i) {
        size_t length;
        unsigned char *data;
        if (!strcmp(argv[i], "--")) break;
        if (!strcmp(argv[i], "-c") || !strcmp(argv[i], "-r") || !strcmp(argv[i], "-t")) { ++i; continue; }
        if (!strcmp(argv[i], "-p")) continue;
        data = read_file(argv[i], &length);
        if (!data) { fprintf(stderr, "cannot read %s\n", argv[i]); return 2; }
        crexx_mobile_host_add_module(h, data, length);
        free(data);
        loaded++;
    }
    if (!loaded && crexx_mobile_host_add_demo(h) != 0) {
        fprintf(stderr, "no RXBIN given and no embedded demo\n");
        return 2;
    }
    if (crexx_mobile_host_start(h, pargc, pargv) != 0) return 2;
    state = crexx_mobile_host_wait(h, timeout);
    crexx_mobile_host_snapshot(h, NULL, 0, &info);
    cells = (CrexxAnsiCell *)malloc(sizeof(CrexxAnsiCell) * (size_t)info.cols * (size_t)info.rows);
    crexx_mobile_host_snapshot(h, cells, (size_t)info.cols * (size_t)info.rows, &info);
    for (i = 0; i < info.rows; ++i) {
        int x;
        uint32_t fg = 0, bg = 0;
        for (x = 0; x < info.cols; ++x) {
            const CrexxAnsiCell *c = cells + (size_t)i * (size_t)info.cols + (size_t)x;
            if (c->attrs & CREXX_ANSI_WIDE_TRAILER) continue;
            if (!plain && (c->fg != fg || c->bg != bg)) {
                fg = c->fg; bg = c->bg;
                printf("\x1b[38;2;%u;%u;%um\x1b[48;2;%u;%u;%um",
                       (fg >> 24) & 255u, (fg >> 16) & 255u, (fg >> 8) & 255u,
                       (bg >> 24) & 255u, (bg >> 16) & 255u, (bg >> 8) & 255u);
            }
            put_utf8(c->codepoint ? c->codepoint : ' ');
        }
        if (!plain) printf("\x1b[0m");
        printf("\n");
    }
    free(cells);
    crexx_mobile_host_error(h, error, sizeof(error));
    printf("[state=%d rc=%d title=\"%s\"%s%s]\n", state, crexx_mobile_host_exit_code(h), info.title,
           error[0] ? " error=" : "", error);
    if (crexx_mobile_host_destroy(h, 2000) != 0) return 3;
    return state == CREXX_MOBILE_FINISHED ? 0 : 1;
}

#ifndef CREXX_SIGNAL_PROTOCOL_H
#define CREXX_SIGNAL_PROTOCOL_H

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* intr_test.rxas emits four short lines. A signal is safe only after the
 * second line, once all handlers are installed. Reads can split any line. */
typedef struct {
    const char *expected[4];
    char termination[32];
    char line[128];
    size_t used;
    unsigned int lines;
    unsigned long expected_exit;
    int sent;
} signal_protocol;

static int init_protocol(signal_protocol *test, int argc, char **argv) {
    char *end;
    if (argc < 5) {
        fprintf(stderr, "Usage: signal_tester SIGNAL RESPONSE EXIT PROGRAM [ARGS...]\n");
        return 0;
    }
    test->expected_exit = strtoul(argv[3], &end, 10);
    if (end == argv[3] || *end || test->expected_exit > 255) {
        fprintf(stderr, "Invalid expected exit code: %s\n", argv[3]);
        return 0;
    }
    snprintf(test->termination, sizeof(test->termination), "Terminating with rc=%lu", test->expected_exit);
    test->expected[0] = "Set signals";
    test->expected[1] = "waiting for signal";
    test->expected[2] = argv[2];
    test->expected[3] = test->termination;
    return 1;
}

/* Return 1 once to request delivery, 0 to continue reading or -1 on a
 * protocol error. Output received before delivery cannot be its response. */
static int accept_output(signal_protocol *test, const char *data, size_t size) {
    fwrite(data, 1, size, stdout);
    fflush(stdout);
    for (size_t i = 0; i < size; ++i) {
        if ((!test->sent && test->lines == 2) || test->lines == 4) {
            fprintf(stderr, "Unexpected output after line %u\n", test->lines);
            return -1;
        }
        if (data[i] != '\n') {
            if (!data[i] || test->used == sizeof(test->line) - 1) {
                fprintf(stderr, "Invalid signal fixture output\n");
                return -1;
            }
            test->line[test->used++] = data[i];
            continue;
        }
        if (test->used && test->line[test->used - 1] == '\r') --test->used;
        test->line[test->used] = '\0';
        if (strcmp(test->line, test->expected[test->lines]) != 0) {
            fprintf(stderr, "Expected line: %s\n", test->expected[test->lines]);
            return -1;
        }
        test->used = 0;
        ++test->lines;
    }
    return !test->sent && test->lines == 2;
}

static int check_result(const signal_protocol *test, unsigned long status) {
    if (!test->sent || test->lines != 4 || status != test->expected_exit) {
        fprintf(stderr, "Signal fixture sent=%d lines=%u/4 exit=%lu expected=%lu\n",
                test->sent, test->lines, status, test->expected_exit);
        return 1;
    }
    return 0;
}

#endif

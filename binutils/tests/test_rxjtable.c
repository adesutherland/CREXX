/* cREXX License (MIT) */

#include "rxjtable.h"

#include <stdio.h>
#include <string.h>

/* Column 0 selects key "b" or the child for keys "ab" and "aa".
 * The child selects on column 1. All nonzero offsets fit in one byte. */
static const unsigned char table[] = {
    3, 0, 16, 0, 0, 0, 0, 0, 3, 0, 0, 0, 16, 0, 0, 0, /* Header */
    0, 0, 0, 0, 2, 0, 1, 0,                           /* Root at 16 */
    'b', 0, 1, 0, 64, 0, 0, 0,
    'a', 0, 2, 0, 40, 0, 0, 0,
    1, 0, 0, 0, 2, 0, 1, 0,                           /* Child at 40 */
    'b', 0, 1, 0, 76, 0, 0, 0,
    'a', 0, 1, 0, 88, 0, 0, 0,
    100, 0, 0, 0, 1, 0, 0, 0, 12, 0, 0, 0,             /* Leaves at 64, 76 and 88 */
    101, 0, 0, 0, 2, 0, 0, 0, 15, 0, 0, 0,
    103, 0, 0, 0, 2, 0, 0, 0, 17, 0, 0, 0,
    'b', 'a', 'b', 'a', 'a'                            /* Keys at 100 */
};

static int check_case(void *context, const unsigned char *key,
                      uint32_t key_length, uint32_t target) {
    static const char *const keys[] = {"b", "ab", "aa"};
    static const uint32_t targets[] = {12, 15, 17};
    size_t *found = context;
    if (*found >= sizeof(targets) / sizeof(*targets) ||
        target != targets[*found] || key_length != strlen(keys[*found]) ||
        memcmp(key, keys[*found], key_length) != 0) return 0;
    ++*found;
    return 1;
}

static int count_case(void *context, const unsigned char *key,
                      uint32_t key_length, uint32_t target) {
    size_t *found = context;
    (void)key;
    (void)key_length;
    (void)target;
    ++*found;
    return 1;
}

int main(void) {
    static const struct {
        size_t offset;
        unsigned char value;
        const char *description;
    } corruptions[] = {
        {2, 12, "incorrect ACPH header size"},
        {8, 255, "case count exceeds payload"},
        {8, 2, "too many leaves for declared count"},
        {8, 4, "too few leaves for declared count"},
        {12, 103, "truncated root node"},
        {36, 101, "truncated child node"},
        {44, 12, "truncated node slots"},
        {46, 0, "zero hash prime"},
        {48, 'a', "symbol in wrong hash slot"},
        {50, 3, "unknown slot kind"},
        {52, 104, "truncated leaf"},
        {88, 104, "key crosses payload boundary"},
        {96, 18, "target outside instruction range"},
    };
    unsigned char corrupt[sizeof(table)];
    size_t found = 0;
    if (!rx_jtable_visit_acph(table, sizeof(table), 18, check_case, &found) || found != 3) {
        fprintf(stderr, "Failed to visit the three expected ACPH cases\n");
        return 1;
    }
    for (size_t i = 0; i < sizeof(corruptions) / sizeof(*corruptions); i++) {
        memcpy(corrupt, table, sizeof(table));
        corrupt[corruptions[i].offset] = corruptions[i].value;
        found = 0;
        if (rx_jtable_visit_acph(corrupt, sizeof(corrupt), 18, count_case, &found)) {
            fprintf(stderr, "Accepted %s\n", corruptions[i].description);
            return 1;
        }
    }

    /* A cycle with no leaf visits must still exhaust the structural bound. */
    memcpy(corrupt, table, sizeof(table));
    corrupt[26] = RX_JTABLE_ACPH_SLOT_EMPTY;
    corrupt[36] = 16;
    found = 0;
    if (rx_jtable_visit_acph(corrupt, sizeof(corrupt), 18, count_case, &found)) {
        fprintf(stderr, "Accepted a cycle to the root\n");
        return 1;
    }

    /* Both root slots reach the same child, with a matching leaf count. */
    memcpy(corrupt, table, sizeof(table));
    corrupt[8] = 4;
    corrupt[26] = RX_JTABLE_ACPH_SLOT_CHILD;
    corrupt[28] = 40;
    found = 0;
    if (rx_jtable_visit_acph(corrupt, sizeof(corrupt), 18, count_case, &found)) {
        fprintf(stderr, "Accepted two edges to the same child\n");
        return 1;
    }
    return 0;
}

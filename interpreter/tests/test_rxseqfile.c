/* Portable RXSEQ encoding and offline module matching controls. */

#include <stdint.h>
#include <stdio.h>

#include "rxseqfile.h"

/* Exercise the owning reader directly without a public testing API. */
#define main rxseq_tool_main
#include "../rxseqmain.c"
#undef main

#define REQUIRE(condition) do { if (!(condition)) { \
    fprintf(stderr, "RXSEQ matching failed at line %d: %s\n", \
            __LINE__, #condition); return 0; } } while (0)

static void expected_module(rxseq_profile_module *expected,
                            module_file *actual) {
    memset(expected, 0, sizeof(*expected));
    expected->name = actual->name;
    expected->hash = rxseq_hash_module_file(actual);
    expected->instruction_size = actual->header.instruction_size;
}

static int module_matching(void) {
    module_file code, empty;
    bin_code instructions[2];
    rxseq_profile_module expected[3];
    module_file *inputs[3];
    rxseq_loaded_modules loaded = {inputs, 1, 3};
    rxseq_profile profile = {0};
    rxseq_site site = {2, 0, 1};
    char *pattern = 0, *mapping = 0;
    size_t symbols = 0;
    memset(instructions, 0, sizeof(instructions));
    init_module(&code);
    code.name = "bytecode";
    code.instructions = instructions;
    code.header.instruction_size = 2;
    init_module(&empty);
    empty.name = "empty-bytecode";
    profile.modules = expected;
    profile.module_count = 3;
    profile.length = 2;

    expected_module(&expected[0], &code);
    memset(&expected[1], 0, sizeof(expected[1]));
    expected[1].name = "statically_linked_plugins";
    expected[1].hash = 123;
    memset(&expected[2], 0, sizeof(expected[2]));
    expected[2].name = "provider.rxplugin";
    expected[2].hash = 456;
    inputs[0] = &code;
    REQUIRE(rxseq_match_modules(&profile, &loaded) == 0);
    REQUIRE(expected[0].loaded == &code);
    REQUIRE(!expected[1].loaded && !expected[2].loaded);
    REQUIRE(!rxseq_describe_site(&profile, &site, &pattern, &mapping, &symbols));
    REQUIRE(!pattern && !mapping);

    /* Nonzero code cannot use the metadata-only exemption. */
    expected_module(&expected[0], &code);
    expected[1].instruction_size = 1;
    inputs[0] = &code;
    REQUIRE(rxseq_match_modules(&profile, &loaded) != 0);
    expected[1].instruction_size = 0;

    /* Code identity includes content and size, not only its module name. */
    expected_module(&expected[0], &code);
    expected[0].hash ^= 1;
    inputs[0] = &code;
    REQUIRE(rxseq_match_modules(&profile, &loaded) != 0);
    expected_module(&expected[0], &code);
    expected[0].instruction_size++;
    REQUIRE(rxseq_match_modules(&profile, &loaded) != 0);

    /* An empty RXBIN, when supplied, also needs its exact fingerprint. Put
     * inputs out of order to exercise pointer swaps without losing ownership. */
    expected_module(&expected[0], &code);
    expected_module(&expected[2], &empty);
    loaded.count = 2; inputs[0] = &empty; inputs[1] = &code;
    REQUIRE(rxseq_match_modules(&profile, &loaded) == 0);
    REQUIRE(inputs[0] == &code && inputs[1] == &empty);
    expected_module(&expected[0], &code);
    expected_module(&expected[2], &empty);
    expected[2].hash ^= 1;
    REQUIRE(rxseq_match_modules(&profile, &loaded) != 0);

    /* Repeated instances require matching multiplicities, with no input
     * reused for another profile entry. */
    profile.module_count = 1;
    expected_module(&expected[0], &code);
    inputs[0] = &code; inputs[1] = &empty;
    REQUIRE(rxseq_match_modules(&profile, &loaded) != 0);
    expected_module(&expected[0], &code);
    inputs[0] = &code; inputs[1] = &code;
    REQUIRE(rxseq_match_modules(&profile, &loaded) != 0);
    profile.module_count = 2;
    expected_module(&expected[0], &code);
    expected_module(&expected[1], &code);
    loaded.count = 1; inputs[0] = &code;
    REQUIRE(rxseq_match_modules(&profile, &loaded) != 0);
    expected_module(&expected[0], &code);
    expected_module(&expected[1], &code);
    loaded.count = 2; inputs[0] = &code; inputs[1] = &code;
    REQUIRE(rxseq_match_modules(&profile, &loaded) == 0);
    /* Unverified zero-code metadata must not claim a same-name input that
     * belongs to a later exact code-bearing profile entry. */
    expected_module(&expected[0], &code);
    expected[0].instruction_size = 0; expected[0].hash ^= 1;
    expected_module(&expected[1], &code);
    loaded.count = 1; inputs[0] = &code;
    REQUIRE(rxseq_match_modules(&profile, &loaded) == 0);
    REQUIRE(!expected[0].loaded && expected[1].loaded == &code);
    return 1;
}

static int round_trip(uint64_t value) {
    FILE *file = tmpfile();
    uint64_t actual = 0;
    int ok;
    if (!file) return 0;
    ok = rxseq_write_varuint(file, value) &&
            fflush(file) == 0 &&
            fseek(file, 0, SEEK_SET) == 0 &&
            rxseq_read_varuint(file, &actual) &&
            actual == value &&
            fgetc(file) == EOF;
    fclose(file);
    return ok;
}

static int rejects(const unsigned char *bytes, size_t size) {
    FILE *file = tmpfile();
    uint64_t value;
    int rejected;
    if (!file) return 0;
    if (fwrite(bytes, 1, size, file) != size ||
            fflush(file) != 0 || fseek(file, 0, SEEK_SET) != 0) {
        fclose(file);
        return 0;
    }
    rejected = !rxseq_read_varuint(file, &value);
    fclose(file);
    return rejected;
}

int main(void) {
    static const uint64_t values[] = {
            UINT64_C(0), UINT64_C(1), UINT64_C(127), UINT64_C(128),
            UINT64_C(16383), UINT64_C(16384), UINT32_MAX, UINT64_MAX
    };
    static const unsigned char noncanonical[] = {0x80, 0x00};
    static const unsigned char truncated[] = {0x80};
    static const unsigned char overflow[] = {
            0xff, 0xff, 0xff, 0xff, 0xff,
            0xff, 0xff, 0xff, 0xff, 0x02
    };
    size_t i;
    for (i = 0; i < sizeof(values) / sizeof(values[0]); i++) {
        if (!round_trip(values[i])) {
            fprintf(stderr, "RXSEQ varuint round trip failed at index %zu\n", i);
            return 1;
        }
    }
    if (!rejects(noncanonical, sizeof(noncanonical)) ||
            !rejects(truncated, sizeof(truncated)) ||
            !rejects(overflow, sizeof(overflow))) {
        fprintf(stderr, "RXSEQ invalid varuint was accepted\n");
        return 1;
    }
    if (!module_matching()) return 1;
    return 0;
}

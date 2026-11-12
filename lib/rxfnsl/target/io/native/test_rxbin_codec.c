/* cREXX License (MIT). Private resolved-record ingress ownership controls. */
#include "rxbin_records_private.h"
#include "rxdefs.h"
#include <stdio.h>
#include <string.h>

static int failures;
static void check(int ok, const char *message) {
    if (!ok) { fprintf(stderr, "%s: %s\n", message, rxbin_last_error()); ++failures; }
}
static void u32(unsigned char *p, uint32_t n) {
    unsigned int i;
    for (i = 0; i < 4u; ++i) p[i] = (unsigned char)(n >> (i * 8u));
}
static void u64(unsigned char *p, uint64_t n) {
    unsigned int i;
    for (i = 0; i < 8u; ++i) p[i] = (unsigned char)(n >> (i * 8u));
}
static void section(unsigned char *p, const char *magic, uint32_t count) {
    memcpy(p, magic, 4u); u32(p + 4u, 1u); u32(p + 8u, 1u); u32(p + 12u, count);
}
int main(void) {
    unsigned char constants[72] = {0}, metadata[16] = {0}, cells[16] = {0};
    unsigned char task_constants[240] = {0}, task_metadata[72] = {0};
    rxbin_resolved_module seed;
    rxbin_byte_buffer original, output;
    rxbin_reader reader;
    module_file *module = NULL;
    char *cursor;
    size_t reserved = 0u;
    size_t exact = 0u;
    int status;

    section(constants, "RXC7", 1u);
    /* Independently authored PROC id0: main(), no locals, starts at cell0. */
    u32(constants + 20u, 0u); u32(constants + 24u, PROC_CONST);
    u64(constants + 32u, 28u);
    u32(constants + 40u, RXBIN007_NONE); u32(constants + 44u, 0u);
    u64(constants + 48u, 0u); u32(constants + 56u, RXBIN007_NONE);
    u32(constants + 60u, 4u); memcpy(constants + 64u, "main", 4u);
    section(metadata, "RXD7", 0u);
    u32(cells, OP_RET_INT); u32(cells + 4u, 1u); u64(cells + 8u, 42u);
    memset(&seed, 0, sizeof(seed));
    seed.name = "codec-owner"; seed.name_size = strlen(seed.name);
    seed.procedure_head = 0u; seed.exposure_head = seed.metadata_head = RXBIN007_NONE;
    seed.cells = cells; seed.cells_size = sizeof(cells);
    seed.constants = constants; seed.constants_size = sizeof(constants);
    seed.metadata = metadata; seed.metadata_size = sizeof(metadata);
    seed.output_limit = 1024u * 1024u;
    rxbin_byte_buffer_init(&original); rxbin_byte_buffer_init(&output);
    check(rxbin_validate_resolved_module(&seed,&reserved) == 0 && reserved > 0u,
          "original resolved metadata admits without constructing an output image");
    status = rxbin_encode_resolved_module(&seed, &original, &reserved);
    exact = reserved;
    check(status == 0 && original.size > 0u && reserved >= original.size, "complete seed owns RXBIN output");
    if (!status) {
        cursor = (char *)original.data;
        rxbin_reader_init_mem(&reader, &cursor, cursor + original.size);
        check(rxbin_reader_next_module(&reader, &module) == 0 && module != NULL,
              "encoded output remains readable after input materialization is freed");
        if (module) {
            const bin_code *code = (const bin_code *)module->instructions;
            check(module->header.instruction_size == 2u && code[0].instruction.opcode == OP_RET_INT &&
                  code[1].iconst == 42, "independent RET42 cells survive codec");
            free_module(module); module = NULL;
        }
        rxbin_reader_close(&reader);
    }
    if (!status && exact > 0u) {
        seed.output_limit = exact;
        status = rxbin_encode_resolved_module(&seed, &output, &reserved);
        check(status == 0 && reserved == exact && output.size == original.size &&
              memcmp(output.data, original.data, original.size) == 0,
              "exact materialized pool plus output allowance succeeds");
        rxbin_byte_buffer_free(&output);
        seed.output_limit = exact - 1u;
        check(rxbin_encode_resolved_module(&seed, &output, &reserved) == 2 && output.size == 0u,
              "one-short materialized pool plus output allowance refuses atomically");
        seed.output_limit = 1024u * 1024u;
    }
    seed.procedure_head = 99u;
    check(rxbin_validate_resolved_module(&seed,&reserved) == 1,
          "validation shares checked head-ID materialization");
    check(rxbin_encode_resolved_module(&seed, &output, &reserved) == 1 && output.size == 0u,
          "bad head ID has no partial output");
    seed.procedure_head = 0u; u32(cells + 4u, 2u);
    check(rxbin_encode_resolved_module(&seed, &output, &reserved) == 1 && output.size == 0u,
          "wrong canonical operand count has no partial output");
    u32(cells + 4u, 1u); u32(metadata + 12u, 1u);
    check(rxbin_encode_resolved_module(&seed, &output, &reserved) == 1 && output.size == 0u,
          "truncated metadata envelope has no partial output");
    u32(metadata + 12u, 0u); seed.output_limit = 1u;
    check(rxbin_validate_resolved_module(&seed,&reserved) == 2 && reserved == 1u,
          "validation refuses its explicit byte limit without a fallback image");
    check(rxbin_encode_resolved_module(&seed, &output, &reserved) == 2 && output.size == 0u,
          "explicit byte limit has no partial output");
    seed.output_limit = 1024u * 1024u; seed.name = "bad\0name"; seed.name_size = 8u;
    check(rxbin_encode_resolved_module(&seed, &output, &reserved) == 1 && output.size == 0u,
          "logical module identity rejects embedded NUL");
    seed.name = "codec-owner"; seed.name_size = strlen(seed.name);
    check(rxbin_validate_resolved_module(&seed,&reserved) == 0 && reserved > 0u,
          "fresh validation succeeds after malformed and limited requests");
    /* Valid graph construction followed by an unresolved task relocation.
     * This reaches the writer's owned-graph failure cleanup, not a parser. */
    memcpy(task_constants, constants, sizeof(constants));
    section(task_constants, "RXC7", 3u);
    u32(task_constants + 76u, 1u); u32(task_constants + 80u, STRING_CONST);
    u64(task_constants + 88u, 23u); u64(task_constants + 96u, 7u);
    u64(task_constants + 104u, 7u); memcpy(task_constants + 112u, "missing", 7u);
    u32(task_constants + 124u, 2u); u32(task_constants + 128u, BINARY_CONST);
    u64(task_constants + 136u, 96u); u64(task_constants + 144u, 80u);
    u64(task_constants + 152u, 80u);
    section(task_metadata, "RXD7", 1u);
    u32(task_metadata + 20u, 3u); u32(task_metadata + 24u, META_TASK_TARGET);
    u64(task_metadata + 32u, 28u);
    u32(task_metadata + 40u, RXBIN007_NONE); u32(task_metadata + 44u, RXBIN007_NONE);
    u64(task_metadata + 48u, 0u); u32(task_metadata + 56u, 1u);
    u32(task_metadata + 60u, 2u); u32(task_metadata + 64u, 1u);
    seed.constants = task_constants; seed.constants_size = sizeof(task_constants);
    seed.metadata = task_metadata; seed.metadata_size = sizeof(task_metadata);
    seed.metadata_head = 3u;
    check(rxbin_encode_resolved_module(&seed, &output, &reserved) == 1 && output.size == 0u &&
          strstr(rxbin_last_error(), "cannot resolve task target") != NULL,
          "unresolved task releases the already-built graph and publishes nothing");
    seed.constants = constants; seed.constants_size = sizeof(constants);
    seed.metadata = metadata; seed.metadata_size = sizeof(metadata);
    seed.metadata_head = RXBIN007_NONE;
    status = rxbin_encode_resolved_module(&seed, &output, &reserved);
    check(status == 0 && original.size == output.size &&
          memcmp(original.data, output.data, original.size) == 0,
          "fresh reuse after refusals preserves the prior complete output");
    rxbin_byte_buffer_free(&output); rxbin_byte_buffer_free(&original);
    return failures ? 1 : 0;
}

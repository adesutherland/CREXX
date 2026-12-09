/* cREXX License (MIT). Private resolved-record ingress for the shared codec.
 * This call-only representation is not another file format or public SDK. */
#ifndef CREXX_RXBIN_RECORDS_PRIVATE_H
#define CREXX_RXBIN_RECORDS_PRIVATE_H

#include "rxbin.h"

typedef struct rxbin_resolved_module {
    const char *name;
    size_t name_size; /* excludes the required trailing NUL */
    int32_t globals;
    uint32_t procedure_head;
    uint32_t exposure_head;
    uint32_t metadata_head;
    /* Expanded eight-byte cells in little-endian order. Header cells hold
     * opcode:u32, argc:u32. Pool operands contain already resolved pool IDs;
     * all other operands hold their complete canonical physical value. */
    const unsigned char *cells;
    size_t cells_size;
    /* Existing, complete RXC8/RXD8 sections, schema 1 and one shared pool. */
    const unsigned char *constants;
    size_t constants_size;
    const unsigned char *metadata;
    size_t metadata_size;
    size_t output_limit;
} rxbin_resolved_module;

/* 0 complete owned output, 1 invalid/encoding failure, 2 explicit size limit.
 * Inputs are synchronous borrows. Output must be fresh/empty; a successful
 * caller frees its owned bytes before reusing that buffer. No source text,
 * assembly binding or optional analysis is performed. On failure output is
 * empty; rxbin_last_error is set. */
int rxbin_encode_resolved_module(const rxbin_resolved_module *input,
                                rxbin_byte_buffer *output,
                                size_t *reserved_bytes);

/* Admit the original resolved module's metadata before optional edits can
 * remove it. Reuses the exact materializer and ordinary metadata validator;
 * emits no image and constructs no semantic graph. Status/borrow/limit rules
 * are the same as above; reserved_bytes reports the admitted native pool/cells. */
int rxbin_validate_resolved_module(const rxbin_resolved_module *input,
                                  size_t *reserved_bytes);

#endif

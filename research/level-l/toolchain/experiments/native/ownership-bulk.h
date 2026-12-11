/* cREXX License (MIT). Private one-shot research protocol; not installed. */
#ifndef CREXX_RESEARCH_OWNERSHIP_BULK_H
#define CREXX_RESEARCH_OWNERSHIP_BULK_H
#include <stddef.h>
#include <stdint.h>
#include "ownership-core.h"
#define OWNERSHIP_REQUEST_MAGIC UINT64_C(0x3130304e574f5052)
#define OWNERSHIP_REPLY_MAGIC UINT64_C(0x31303054554f5052)
#define OWNERSHIP_CAPS_MAGIC UINT64_C(0x3130305041435052)
#define OWNERSHIP_HEADER_WORDS 16u
#define OWNERSHIP_COUNTER_WORDS 17u
uint64_t ownership_read_word(const unsigned char *data, size_t word);
void ownership_write_word(unsigned char *data, size_t word, uint64_t value);
/* On failure output is NULL/0. Success output is malloc-owned by the caller. */
int ownership_bulk_process(const void *request, size_t bytes, void **reply, size_t *reply_bytes);
int ownership_bulk_capabilities(void **reply, size_t *reply_bytes);
#endif

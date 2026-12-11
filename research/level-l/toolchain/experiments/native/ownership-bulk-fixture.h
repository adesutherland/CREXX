/* cREXX License (MIT). Maintained packet inputs and independent cell oracle. */
#ifndef CREXX_RESEARCH_OWNERSHIP_BULK_FIXTURE_H
#define CREXX_RESEARCH_OWNERSHIP_BULK_FIXTURE_H
#include "ownership-bulk.h"
int ownership_fixture_packet(int size, int fixture, int worklist, int dense, int counts, void **data, size_t *bytes);
int ownership_fixture_verify(const void *request, const void *reply, size_t bytes, int fixture, uint64_t *digest);
int ownership_bulk_checks(void);
#endif

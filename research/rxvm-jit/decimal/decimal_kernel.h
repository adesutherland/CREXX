#ifndef DECIMAL_KERNEL_H
#define DECIMAL_KERNEL_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#include "decNumber.h"

typedef struct {
    char text[9 + 14];
    uint64_t checksum;
} DecimalState;

typedef struct {
    decNumber *(*parse)(decNumber *, const char *, decContext *);
    decNumber *(*add)(decNumber *, const decNumber *, const decNumber *, decContext *);
    char *(*format)(const decNumber *, char *);
} DecimalServices;

typedef int (*DecimalKernel)(uint64_t, DecimalState *, decContext *,
                             const decNumber *, const DecimalServices *);

int decimal_kernel(uint64_t count, DecimalState *state, decContext *context,
                   const decNumber *one, const DecimalServices *services);

#ifdef __cplusplus
}
#endif

#endif

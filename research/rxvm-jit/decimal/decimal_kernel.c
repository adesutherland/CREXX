#include "decimal_kernel.h"

#include <string.h>

/*
 * Bounded exponent-zero parse/add/format recurrence from RexxCPS.
 * The functions are provided by the same native decNumber library in both modes.
 */
int decimal_kernel(uint64_t count, DecimalState *state, decContext *context,
                   const decNumber *one, const DecimalServices *services)
{
    decNumber input;
    decNumber sum;

    for (uint64_t i = 0; i < count; ++i) {
        services->parse(&input, state->text, context);
        services->add(&sum, &input, one, context);
        services->format(&sum, state->text);
        state->checksum += strlen(state->text);
    }

    return context->status != 0;
}

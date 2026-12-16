/* cREXX License (MIT). Private interface of the C99 bootstrap front end. */
#ifndef CREXX_RXAS_BOOT_H
#define CREXX_RXAS_BOOT_H

#include "rxasassm.h"

enum rxas_boot_section {
    RXAS_HEADER, RXAS_PROCEDURE_START, RXAS_PROCEDURE, RXAS_DECLARATION,
    RXAS_BAD_FUNCTION
};

/* Parse one physical token chain ending at NEWLINE. State belongs to the
 * current invocation. The shared context owns every token until cleanup. */
void rxas_boot_line(Assembler_Context *context, enum rxas_boot_section *section,
                    Assembler_Token *first);

#endif

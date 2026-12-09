/*
 * cREXX License (MIT)
 *
 * Copyright (c) 2020-2026 Adrian Sutherland, Peter Jacob, René Jansen
 *
 * IBM System/370 / z/Architecture 16-Byte Packed Decimal (BCD) RXVM Plugin (`ibm_bcd370`).
 */

#ifndef CREXX_BCD370_DECIMAL_H
#define CREXX_BCD370_DECIMAL_H

#include "rxvmplugin.h"

rxvm_plugin *rxvm_bcd370_new_decplugin(void);

/* Exposed for unit testing of the S/370 Packed BCD hardware/reference ALU */
int rxvm_bcd370_selftest(void);

#endif /* CREXX_BCD370_DECIMAL_H */

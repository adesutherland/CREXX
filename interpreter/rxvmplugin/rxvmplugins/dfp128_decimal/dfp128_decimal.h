/*
 * cREXX License (MIT)
 *
 * Copyright (c) 2020-2026 Adrian Sutherland, Peter Jacob, René Jansen
 *
 * IEEE 754-2008 64-Bit / 128-Bit Hardware & DPD Decimal Floating-Point RXVM Plugin (`hw_dfp128`).
 */

#ifndef CREXX_DFP128_DECIMAL_H
#define CREXX_DFP128_DECIMAL_H

#include "rxvmplugin.h"

rxvm_plugin *rxvm_dfp128_new_decplugin(void);

/* Exposed for unit testing of IEEE 754-2008 Decimal64/Decimal128 & native _Decimal128 paths */
int rxvm_dfp128_selftest(void);

#endif /* CREXX_DFP128_DECIMAL_H */

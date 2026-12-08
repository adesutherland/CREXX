/*
 * cREXX License (MIT)
 *
 * Direct built-in mc_decimal C interface for RXVM (VM-DECIMAL-02a).
 * Eliminates decplugin vtable indirection, eager per-call syncNumericContext()
 * overhead, and per-literal value_f()/value_free() heap churn when RXVM runs
 * with its built-in primary mc_decimal engine.
 */
#ifndef CREXX_MC_DECIMAL_DIRECT_H
#define CREXX_MC_DECIMAL_DIRECT_H

#include <stddef.h>
#include "rxvmplugin.h"

int rxvm_mc_is_builtin_plugin(const decplugin *plugin);
rxvm_plugin *rxvm_mc_new_builtin_decplugin(void);
rxvm_plugin *rxvm_mc_new_plugin_decplugin(void);

size_t rxvm_mc_required_string_size(decplugin *plugin, const value *number);
size_t rxvm_mc_to_string_len(decplugin *plugin, const value *number, char *string);

void rxvm_mc_from_string(decplugin *plugin, value *result, const char *string);
void rxvm_mc_from_int(decplugin *plugin, value *result, rxinteger input);
void rxvm_mc_to_int(decplugin *plugin, const value *number, rxinteger *integer);
void rxvm_mc_from_double(decplugin *plugin, value *result, double input);
void rxvm_mc_to_double(decplugin *plugin, const value *input, double *result);
void rxvm_mc_extract(decplugin *plugin, char *coefficient, rxinteger *exponent, value *decimal);
int rxvm_mc_is_zero(decplugin *plugin, const value *number);

void rxvm_mc_add(decplugin *plugin, value *result, const value *op1, const value *op2);
void rxvm_mc_add_lit(decplugin *plugin, value *result, const value *op1, const char *lit);
void rxvm_mc_sub(decplugin *plugin, value *result, const value *op1, const value *op2);
void rxvm_mc_sub_lit(decplugin *plugin, value *result, const value *op1, const char *lit);
void rxvm_mc_rsub_lit(decplugin *plugin, value *result, const char *lit, const value *op2);
void rxvm_mc_mul(decplugin *plugin, value *result, const value *op1, const value *op2);
void rxvm_mc_mul_lit(decplugin *plugin, value *result, const value *op1, const char *lit);
void rxvm_mc_div(decplugin *plugin, value *result, const value *op1, const value *op2);
void rxvm_mc_div_lit(decplugin *plugin, value *result, const value *op1, const char *lit);
void rxvm_mc_rdiv_lit(decplugin *plugin, value *result, const char *lit, const value *op2);
void rxvm_mc_pow(decplugin *plugin, value *result, const value *op1, const value *op2);
void rxvm_mc_pow_lit(decplugin *plugin, value *result, const value *op1, const char *lit);
void rxvm_mc_rpow_lit(decplugin *plugin, value *result, const char *lit, const value *op2);
void rxvm_mc_neg(decplugin *plugin, value *result, const value *op1);

int rxvm_mc_compare(decplugin *plugin, const value *op1, const value *op2);
int rxvm_mc_compare_string(decplugin *plugin, const value *op1, const char *op2);

#endif /* CREXX_MC_DECIMAL_DIRECT_H */

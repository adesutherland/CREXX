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

#ifdef CREXX_NO_BUILTIN_MC_FASTPATH
/* Compact/mainframe builds linking a non-mc static decimal backend (`ibm_bcd370`
 * or `hw_dfp128`) compile out the direct `rxvm_mc_*` fast-path symbols cleanly. */
static inline int rxvm_mc_is_builtin_plugin(const decplugin *plugin) { (void)plugin; return 0; }
static inline size_t rxvm_mc_required_string_size(decplugin *p, const value *n) { (void)p; (void)n; return 0u; }
static inline size_t rxvm_mc_to_string_len(decplugin *p, const value *n, char *s) { (void)p; (void)n; (void)s; return 0u; }
static inline void rxvm_mc_from_string(decplugin *p, value *r, const char *s) { (void)p; (void)r; (void)s; }
static inline void rxvm_mc_from_int(decplugin *p, value *r, rxinteger i) { (void)p; (void)r; (void)i; }
static inline void rxvm_mc_to_int(decplugin *p, const value *n, rxinteger *i) { (void)p; (void)n; (void)i; }
static inline void rxvm_mc_from_double(decplugin *p, value *r, double d) { (void)p; (void)r; (void)d; }
static inline void rxvm_mc_to_double(decplugin *p, const value *n, double *d) { (void)p; (void)n; (void)d; }
static inline void rxvm_mc_extract(decplugin *p, char *c, rxinteger *e, value *d) { (void)p; (void)c; (void)e; (void)d; }
static inline int rxvm_mc_is_zero(decplugin *p, const value *n) { (void)p; (void)n; return 0; }
static inline void rxvm_mc_add(decplugin *p, value *r, const value *a, const value *b) { (void)p; (void)r; (void)a; (void)b; }
static inline void rxvm_mc_add_lit(decplugin *p, value *r, const value *a, const char *l) { (void)p; (void)r; (void)a; (void)l; }
static inline void rxvm_mc_sub(decplugin *p, value *r, const value *a, const value *b) { (void)p; (void)r; (void)a; (void)b; }
static inline void rxvm_mc_sub_lit(decplugin *p, value *r, const value *a, const char *l) { (void)p; (void)r; (void)a; (void)l; }
static inline void rxvm_mc_rsub_lit(decplugin *p, value *r, const char *l, const value *b) { (void)p; (void)r; (void)l; (void)b; }
static inline void rxvm_mc_mul(decplugin *p, value *r, const value *a, const value *b) { (void)p; (void)r; (void)a; (void)b; }
static inline void rxvm_mc_mul_lit(decplugin *p, value *r, const value *a, const char *l) { (void)p; (void)r; (void)a; (void)l; }
static inline void rxvm_mc_div(decplugin *p, value *r, const value *a, const value *b) { (void)p; (void)r; (void)a; (void)b; }
static inline void rxvm_mc_div_lit(decplugin *p, value *r, const value *a, const char *l) { (void)p; (void)r; (void)a; (void)l; }
static inline void rxvm_mc_rdiv_lit(decplugin *p, value *r, const char *l, const value *b) { (void)p; (void)r; (void)l; (void)b; }
static inline void rxvm_mc_pow(decplugin *p, value *r, const value *a, const value *b) { (void)p; (void)r; (void)a; (void)b; }
static inline void rxvm_mc_pow_lit(decplugin *p, value *r, const value *a, const char *l) { (void)p; (void)r; (void)a; (void)l; }
static inline void rxvm_mc_rpow_lit(decplugin *p, value *r, const char *l, const value *b) { (void)p; (void)r; (void)l; (void)b; }
static inline void rxvm_mc_neg(decplugin *p, value *r, const value *a) { (void)p; (void)r; (void)a; }
static inline int rxvm_mc_compare(decplugin *p, const value *a, const value *b) { (void)p; (void)a; (void)b; return 0; }
static inline int rxvm_mc_compare_string(decplugin *p, const value *a, const char *b) { (void)p; (void)a; (void)b; return 0; }
#else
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
#endif /* CREXX_NO_BUILTIN_MC_FASTPATH */

#endif /* CREXX_MC_DECIMAL_DIRECT_H */

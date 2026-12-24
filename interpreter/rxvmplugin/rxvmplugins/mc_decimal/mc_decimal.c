/*
 * cREXX License (MIT)
 *
 * Registration entry point for mc_decimal (built-in manual link vs standalone/dynamic plugin).
 * Implementation lives in mc_decimal_engine.c (libdecnumber) so archive embedders
 * can link librxvml.a + libdecnumber.a with either rxvm_mc_decimal_manual.a or
 * rxvm_db_decimal_manual.a without symbol conflicts.
 */

#define RXVM_PLUGIN decnumber

#include "rxvmplugin.h"
#include "mc_decimal.h"

#ifdef MANUAL_PLUGIN_LINK
REGISTER_DECIMAL_PLUGIN(rxvm_mc_new_builtin_decplugin)
#else
REGISTER_DECIMAL_PLUGIN(rxvm_mc_new_plugin_decplugin)
#endif

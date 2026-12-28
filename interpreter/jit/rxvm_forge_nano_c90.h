/*
 * cREXX License (MIT)
 *
 * Shared Nano-Forge compilation unit descriptor & backend entry points
 * (NFG-AC-03 C90, NFG-AC-04 LLVM, NFG-AC-05 Direct-to-VM/370-CMS-MODULE).
 */

#ifndef CREXX_RXVM_FORGE_NANO_H
#define CREXX_RXVM_FORGE_NANO_H

#include "rxvm_jit_auto.h"
#include "../rxnano/rxnano_forge_rt.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef enum rxnano_forge_backend_kind {
    RXNANO_FORGE_BACKEND_C90    = 0,
    RXNANO_FORGE_BACKEND_LLVM   = 1,
    RXNANO_FORGE_BACKEND_CMS370 = 2
} rxnano_forge_backend_kind;

typedef struct rxnano_forge_unit {
    const rxvm_auto_batch             *batch;
    uint32_t                           module_count;
    const rxnano_forge_mod_meta       *modules;
    uint32_t                           exp_global_count;
    const rxnano_forge_exp_global     *exp_globals;
    uint32_t                           total_proc_count;
    const rxnano_forge_proc_meta      *all_procs;
    /* Indexed by proc_id (0..total_proc_count-1): index into batch->procs[], or -1 if cold */
    const int32_t                     *compiled_desc_idx;
    uint32_t                           main_proc_id;
    uint32_t                           native_import_count;
    const rxnano_forge_native_import  *native_imports;
    uint32_t                           helper_site_count;
    const rxnano_forge_helper_site    *helper_sites;
    uint32_t                           pc_map_count;
    const rxnano_forge_pc_map         *pc_maps;
    const unsigned char               *rxg8_data;
    size_t                             rxg8_size;
    const unsigned char               *rxnbin_data;
    size_t                             rxnbin_size;
    uint32_t                           llvm_target_kind; /* RXVM_FORGE_TARGET_NATIVE | WASM32 */
    int                                strip_mode;
    int                                deopt_free;
    int                                has_static_rxpa;
    int                                emit_main_entry;
    int                                cms_vrec_framing;
    const char                        *package_symbol;
    const char                        *sym_prefix;
    const char                        *output_path;
} rxnano_forge_unit;

/* ISO C90 source emitter (NFG-AC-03, zero LLVM dependency) */
int rxnano_forge_emit_c90(const rxnano_forge_unit *unit);

/* Direct-to-VM/370-CMS-MODULE S/370 register-allocating emitter (NFG-AC-05, zero LLVM dependency) */
int rxnano_forge_emit_cms370(const rxnano_forge_unit *unit);

/* Direct LLVM Nano-layout object emitter (NFG-AC-04, via rxvm_jit_orc v5/nano plugin) */
int rxvm_jit_auto_emit_nano_forge_object(const rxnano_forge_unit *unit);

/* Internal IR builder in rxvm_jit_auto.c (free of rxnano_lib symbol dependencies) */
typedef struct rxnano_forge_ir_arena rxnano_forge_ir_arena;
int rxvm_jit_auto_build_nano_ir(struct rxvm_context *ctx,
                                const rxvm_auto_vm_hooks *hooks,
                                size_t compile_mod_begin,
                                size_t compile_mod_end,
                                uint32_t llvm_target_kind,
                                int opt_level,
                                int strip_mode,
                                rxnano_forge_unit *out_unit,
                                rxnano_forge_ir_arena **out_arena);
void rxvm_jit_auto_free_nano_ir(rxnano_forge_ir_arena *arena);

/* Build rxnano_forge_unit from loaded rxvm_context and invoke selected Nano-Forge backend */
int rxvm_jit_auto_nano_compile_unit(struct rxvm_context *ctx,
                                    const rxvm_auto_vm_hooks *hooks,
                                    size_t compile_mod_begin,
                                    size_t compile_mod_end,
                                    rxnano_forge_backend_kind backend,
                                    uint32_t llvm_target_kind,
                                    const unsigned char *rxbin_data,
                                    size_t rxbin_size,
                                    const char *package_symbol,
                                    const char *sym_prefix,
                                    const char *output_path,
                                    int opt_level,
                                    int emit_main_entry,
                                    int strip_mode,
                                    int has_static_rxpa,
                                    int cms_vrec_framing);

#ifdef __cplusplus
}
#endif

#endif /* CREXX_RXVM_FORGE_NANO_H */

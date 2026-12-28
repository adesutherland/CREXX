/*
 * cREXX License (MIT)
 *
 * Copyright (c) 2020-2026 Adrian Sutherland, Peter Jacob, Rene Jansen
 *
 * rxnano: Ultra-compact freestanding & Execute-In-Place (XIP) cREXX VM.
 * Targets tiny wearables/MCUs (ARM Cortex-M0+/M4, RISC-V), freestanding wasm32,
 * retro 16/32-bit hosts, and 24-bit VM/370 CMS alongside desktop hosts.
 */

#ifndef CREXX_RXNANO_H
#define CREXX_RXNANO_H

#include <stddef.h>
#include <stdint.h>

#ifndef RXNANO_NO_LEGACY_RXPA
#if defined(__has_include)
#if __has_include("rxpa/crexxpa.h")
#include "rxpa/crexxpa.h"
#elif __has_include("crexxpa.h")
#include "crexxpa.h"
#else
#include "../../rxpa/crexxpa.h"
#endif
#else
#include "../../rxpa/crexxpa.h"
#endif
#else /* RXNANO_NO_LEGACY_RXPA */
#ifndef RXVM_NATIVE_PAYLOAD_OPS_DEFINED
#define RXVM_NATIVE_PAYLOAD_OPS_DEFINED
#define RXVM_NATIVE_PAYLOAD_FLAG_BITCOPY_SAFE 0x00000001u
typedef struct rxvm_native_payload_ops {
    const char *type_name;
    void (*copy)(void *dest_value, void *source_value);
    void (*finalize)(void *value);
} rxvm_native_payload_ops;
#endif
typedef rxvm_native_payload_ops rxpa_native_payload_ops;
typedef void (*say_exit_bytes_func)(const char *bytes, size_t length);
#endif /* !RXNANO_NO_LEGACY_RXPA */

#ifdef __cplusplus
extern "C" {
#endif

#define RXNANO_PROFILE_NAME "rxnano"

/* Pre-packed XIP container magics (endian-tagged for zero-swap Flash/DCSS). */
#define RXNANO_RXNBIN_MAGIC_LE "RXNL"
#define RXNANO_RXNBIN_MAGIC_BE "RXNB"
#define RXNANO_RXNBIN_VERSION  1u

/* Host VFS control opcodes for rxnano_host_ops.vfs_ctl */
#define RXNANO_VFS_FLUSH 0
#define RXNANO_VFS_EOF   1
#define RXNANO_VFS_ERROR 2

/* Status return codes */
#define RXNANO_OK            0
#define RXNANO_ERR_ARGS     -1
#define RXNANO_ERR_NOMEM    -2
#define RXNANO_ERR_FORMAT   -3
#define RXNANO_ERR_LINK     -4
#define RXNANO_ERR_UNHANDLED -5

/* Primary payload discriminator in nano_value.kind */
enum rxnano_val_kind {
    NANO_KIND_NONE       = 0,
    NANO_KIND_INT64      = 1,
    NANO_KIND_FLOAT64    = 2,
    NANO_KIND_DEC_INLINE = 3,
    NANO_KIND_CSTR       = 4,
    NANO_KIND_STR        = 5,
    NANO_KIND_BIN        = 6,
    NANO_KIND_OBJ        = 7,
    NANO_KIND_DEC_HEAP   = 8,
    NANO_KIND_REF        = 9,
    NANO_KIND_COMPOSITE  = 10,
    NANO_KIND_STEM       = 11
};

struct nano_str;
struct nano_bin;
struct nano_obj;
struct nano_dec;
struct nano_ref_cell;
struct nano_composite;
struct nano_stem;
struct rxnano_vm;

/*
 * Compact register value:
 *   - 16 bytes exact on 32-bit (ILP32: Cortex-M, RISC-V rv32, wasm32, 68k, S/370)
 *   - 24 bytes exact on 64-bit (LP64 / LLP64)
 */
typedef struct nano_value {
    uint32_t status;      /* RXFLAG_* public bands + VM-private bits in 0xFF */
    uint8_t  kind;        /* enum rxnano_val_kind */
    uint8_t  dec_meta;    /* bit 7 = sign (1=neg), bits 0..6 = digits (1..18) */
    int16_t  meta_i16;    /* signed base-10 exponent for NANO_KIND_DEC_INLINE */
    union {
        int64_t                i64;
        double                 f64;
        uint64_t               dec_u64;
        struct {
            const char        *ptr;
            uint32_t           len;
        } cstr;
        struct nano_str       *str;
        struct nano_bin       *bin;
        struct nano_obj       *obj;
        struct nano_dec       *dec;
        struct nano_ref_cell  *ref;
        struct nano_composite *comp;
        struct nano_stem      *stem;
    } u;
} nano_value;

typedef char rxnano_value_size_guard[
    (sizeof(void *) == 4u)
        ? (sizeof(nano_value) == 16u ? 1 : -1)
        : (sizeof(nano_value) <= 24u ? 1 : -1)];

/*
 * Freestanding host services table. Every callback is optional:
 *   - If ext_alloc == NULL, rxnano runs strictly inside the caller-supplied
 *     fixed arena buffer without ever calling system malloc/free.
 *   - If vfs_open == NULL, CAP_FS_IO opcodes raise catchable NOT_IMPLEMENTED (12).
 *   - If clock_us == NULL, TIME/MTIME/XTIME raise catchable NOT_IMPLEMENTED (12).
 */
typedef struct rxnano_host_ops {
    void *user_data;
    int (*write_out)(void *ud, const char *utf8, size_t len, int is_err);
    int (*read_line)(void *ud, char *utf8_buf, size_t cap, size_t *out_len);
    int64_t (*clock_us)(void *ud, int wall_clock);
    void *(*ext_alloc)(void *ud, size_t bytes);
    void (*ext_free)(void *ud, void *ptr, size_t bytes);
    void *(*vfs_open)(void *ud, const char *path, const char *mode);
    int (*vfs_close)(void *ud, void *fh);
    long (*vfs_read)(void *ud, void *fh, void *buf, size_t n, int line_mode);
    long (*vfs_write)(void *ud, void *fh, const void *buf, size_t n);
    int (*vfs_ctl)(void *ud, void *fh, int op);
    const char *(*getenv_str)(void *ud, const char *name);
    int (*resolve_provider)(void *ud, struct rxnano_vm *vm, const char *provider_id);
} rxnano_host_ops;

typedef struct rxnano_vm rxnano_vm;

/* Allocate/compute size of opaque rxnano_vm control block for static placement. */
size_t rxnano_vm_struct_size(void);

/* Initialize an rxnano instance over a caller-supplied byte arena (>= 4 KiB). */
int rxnano_init(rxnano_vm *vm, void *arena_buf, size_t arena_bytes,
                const rxnano_host_ops *host);

/* Finalize native payloads, plugin sessions, and any ext_alloc overflow blocks. */
void rxnano_destroy(rxnano_vm *vm);

/* Retain compact (uint16_t hw_pc, uint16_t line) tables when loading RXBIN 008. */
void rxnano_set_keep_lines(rxnano_vm *vm, int keep_lines);

/* Inspect arena memory telemetry (peak frame stack, live heap, arena size). */
void rxnano_memory_stats(const rxnano_vm *vm, size_t *out_stack_peak,
                         size_t *out_heap_live, size_t *out_arena_capacity);

/* Last load/link/runtime diagnostic string (always non-NULL). */
const char *rxnano_last_error(const rxnano_vm *vm);

/* Capability inquiry strings matching rxvmcaps.h (__CREXX_VM_*). */
const char *rxnano_active_caps(const rxnano_vm *vm);
const char *rxnano_excluded_caps(const rxnano_vm *vm);

/* Option 2A: Load & transcode a standard RXBIN 008 (cReXx008) buffer in RAM. */
int rxnano_load_rxbin(rxnano_vm *vm, const unsigned char *data, size_t size);

/* Option 2B: Mount a pre-packed .rxnbin image in-place from XIP Flash / ROM / DCSS. */
int rxnano_mount_xip(rxnano_vm *vm, const unsigned char *xip_image, size_t size);

/* Context-explicit, zero-global native procedure callback & registration. */
typedef void (*rxnano_native_fn)(rxnano_vm *vm, int argc, nano_value **argv,
                                 nano_value *ret, nano_value *sig);
int rxnano_register_function(rxnano_vm *vm, const char *name, rxnano_native_fn fn);

#ifndef RXNANO_NO_LEGACY_RXPA
/* Layer 1 crexxpa.h static registration (single function or full _initfuncs table). */
int rxnano_register_native(rxnano_vm *vm, const char *name, rxpa_libfunc fn);
int rxnano_register_native_caps(rxnano_vm *vm, const char *plugin_id,
                                const char *name, rxpa_libfunc fn,
                                uint32_t proc_caps);
int rxnano_register_rxpa_plugin(rxnano_vm *vm,
                                void (*init_fn)(rxpa_initctxptr),
                                const rxpa_plugin_manifest_v2 *manifest_v2);
#endif

/* Resolve cross-module procedure/global imports and provider dependencies. */
int rxnano_link(rxnano_vm *vm);

/* Execute the last loaded module's main() entry point. */
int rxnano_run(rxnano_vm *vm, int argc, const char *const *argv, int *exit_rc);

#ifdef RXNANO_ENABLE_DLOPEN
#define RXNANO_MAX_DLOPEN_HANDLES 32
typedef struct rxnano_dlopen_state {
    const char *search_dirs[8];
    size_t      num_dirs;
    void       *handles[RXNANO_MAX_DLOPEN_HANDLES];
    char        loaded_ids[RXNANO_MAX_DLOPEN_HANDLES][48];
    size_t      num_handles;
} rxnano_dlopen_state;

void rxnano_dlopen_init(rxnano_dlopen_state *st);
void rxnano_dlopen_add_dir(rxnano_dlopen_state *st, const char *dir);
void rxnano_dlopen_close_all(rxnano_dlopen_state *st);
int rxnano_dlopen_load_file(rxnano_dlopen_state *st, rxnano_vm *vm, const char *path);
int rxnano_dlopen_resolve_provider(void *ud, rxnano_vm *vm, const char *provider_id);
#endif

#ifdef __cplusplus
}
#endif

#endif /* CREXX_RXNANO_H */

/*
 * cREXX License (MIT)
 *
 * Unified bare-metal QEMU qualification harness for rxnano (RXNANO-AC-05):
 *   - Supports ARMv6-M Cortex-M0/M0+ (-M microbit), ARMv7-M Cortex-M3/M4/M7
 *     (-M lm3s6965evb), and 32-bit RISC-V (-M virt -bios none).
 *   - Compiled with -DRXNANO_XIP_ONLY=1 -DRXNANO_NO_LEGACY_RXPA=1: zero OS,
 *     zero libc, zero malloc, and zero mutable globals inside librxnano!
 *   - Mounts an aligned const .rxnbin image directly in-place from Flash/ROM
 *     (is_xip == 1), executes decimal math + context-explicit native sensor
 *     callback + tight BCT loop inside a fixed <= 32 KiB SRAM arena, verifies
 *     exact stdout ("1000\nSENSOR_OK=36.5C\n5050\n"), and exits QEMU via
 *     ARM / RISC-V semihosting with RC 0 on success.
 */

#include <stdint.h>
#include <stddef.h>
#include "string.h"
#include "stdio.h"
#include "../rxnano_internal.h"

#ifndef RXNANO_QEMU_ARENA_BYTES
#define RXNANO_QEMU_ARENA_BYTES 24576u
#endif

/* Semihosting console & exit for ARM Thumb-1/Thumb-2 and 32-bit RISC-V */
static void semihost_puts(const char *s) {
#if defined(__arm__)
    register uint32_t r0 __asm__("r0") = 0x04u; /* SYS_WRITE0 */
    register const char *r1 __asm__("r1") = s;
    __asm__ volatile ("bkpt 0xab" : "+r"(r0) : "r"(r1) : "memory");
#elif defined(__riscv)
    volatile unsigned char *uart = (volatile unsigned char *)0x10000000u;
    while (*s) *uart = (unsigned char)*s++;
#endif
}

static void semihost_exit(int code) {
    uint32_t block[2];
    block[0] = 0x20026u; /* ADP_Stopped_ApplicationExit */
    block[1] = (uint32_t)code;
#if defined(__arm__)
    {
        register uint32_t r0 __asm__("r0") = 0x20u; /* SYS_EXIT_EXTENDED */
        register uint32_t *r1 __asm__("r1") = block;
        __asm__ volatile ("bkpt 0xab" : "+r"(r0) : "r"(r1) : "memory");
    }
#elif defined(__riscv)
    {
        /* QEMU virt SiFive test finisher MMIO @ 0x100000: 0x5555 = PASS, 0x3333 = FAIL */
        volatile uint32_t *finisher = (volatile uint32_t *)0x00100000u;
        *finisher = (code == 0) ? 0x5555u : (((uint32_t)code << 16u) | 0x3333u);
    }
#endif
    for (;;) {}
}

typedef struct out_capture {
    char   buf[128];
    size_t len;
} out_capture;

static int mcu_write_out(void *ud, const char *utf8, size_t len, int is_err) {
    out_capture *cap = (out_capture *)ud;
    char chunk[64];
    size_t pos = 0u;
    (void)is_err;
    if (cap && cap->len + len < sizeof(cap->buf)) {
        memcpy(cap->buf + cap->len, utf8, len);
        cap->len += len;
        cap->buf[cap->len] = '\0';
    }
    while (pos < len) {
        size_t n = len - pos;
        if (n >= sizeof(chunk)) n = sizeof(chunk) - 1u;
        memcpy(chunk, utf8 + pos, n);
        chunk[n] = '\0';
        semihost_puts(chunk);
        pos += n;
    }
    return 0;
}

/* Context-explicit zero-global native callback (RXNANO_NO_LEGACY_RXPA) */
static void mcu_read_sensor_direct(rxnano_vm *vm, int argc, nano_value **argv,
                                   nano_value *ret, nano_value *sig) {
    int64_t scale = (argc >= 1 && argv && argv[0]) ? nano_get_int(argv[0]) : 1;
    (void)nano_set_str(vm, ret, "SENSOR_OK=36.5C", 15u);
    nano_set_int(vm, sig, RXSIGNAL_NONE);
}

#define U64_BYTES(v) \
    U32_BYTES((uint32_t)((uint64_t)(v) & UINT32_C(0xFFFFFFFF))), \
    U32_BYTES((uint32_t)(((uint64_t)(v) >> 32u) & UINT32_C(0xFFFFFFFF)))
#define U32_BYTES(v) \
    (unsigned char)((v) & 0xFFu), (unsigned char)(((v) >> 8u) & 0xFFu), \
    (unsigned char)(((v) >> 16u) & 0xFFu), (unsigned char)(((v) >> 24u) & 0xFFu)
#define U16_BYTES(v) \
    (unsigned char)((v) & 0xFFu), (unsigned char)(((v) >> 8u) & 0xFFu)

/* Canonical 960-byte 8B-aligned Little-Endian RXBIN 009 ("cReXx009") XIP image in Flash */
__attribute__((aligned(8)))
static const unsigned char g_flash_rxnbin[960] = {
    /* 0..63: Outer 64-byte cReXx009 header */
    'c','R','e','X','x','0','0','9',
    U32_BYTES(64u), U32_BYTES(2u), U64_BYTES(960u),
    U32_BYTES(6u),  U32_BYTES(1u), U64_BYTES(64u),
    0,0,0,0,0,0,0,0, 0,0,0,0,0,0,0,0, 0,0,0,0,0,0,0,0,

    /* 64..303: 6 x 40-byte section directory (flags=0 raw 8B-aligned XIP) */
    U32_BYTES(1u), U32_BYTES(0u), U32_BYTES(8u), U32_BYTES(0u), U64_BYTES(304u), U64_BYTES(120u), U64_BYTES(120u),
    U32_BYTES(2u), U32_BYTES(0u), U32_BYTES(8u), U32_BYTES(0u), U64_BYTES(424u), U64_BYTES(98u),  U64_BYTES(98u),
    U32_BYTES(3u), U32_BYTES(0u), U32_BYTES(8u), U32_BYTES(0u), U64_BYTES(528u), U64_BYTES(320u), U64_BYTES(320u),
    U32_BYTES(4u), U32_BYTES(0u), U32_BYTES(8u), U32_BYTES(0u), U64_BYTES(848u), U64_BYTES(16u),  U64_BYTES(16u),
    U32_BYTES(5u), U32_BYTES(0u), U32_BYTES(8u), U32_BYTES(0u), U64_BYTES(864u), U64_BYTES(56u),  U64_BYTES(56u),
    U32_BYTES(6u), U32_BYTES(0u), U32_BYTES(8u), U32_BYTES(0u), U64_BYTES(920u), U64_BYTES(40u),  U64_BYTES(40u),

    /* 304..423: Section 1 RXM9 (120 B) */
    'R','X','M','9', U32_BYTES(1u), U32_BYTES(1u), U32_BYTES(1u),
    U64_BYTES(104u), U64_BYTES(8u),  U64_BYTES(112u), U64_BYTES(8u),
    U64_BYTES(8u),   U64_BYTES(90u), U64_BYTES(45u),
    U32_BYTES(0u),   U32_BYTES(0u),  U32_BYTES(0u),
    U32_BYTES(3u),   U32_BYTES(2u),  U32_BYTES(0xFFFFFFFFu), U64_BYTES(0u),
    'm','c','u','_','m','o','d',0,
    'm','c','u','_','m','o','d',0,

    /* 424..527: Section 2 RXQ9 (98 B + 6 B pad) */
    'R','X','Q','9', U32_BYTES(1u),
    U16_BYTES(OP_NUMSCI_INT_INT_INT), U16_BYTES(9u), U16_BYTES(1u), U16_BYTES(1u),
    U16_BYTES(OP_LOAD_REG_DECIMAL), U16_BYTES(0u), U16_BYTES(0u),
    U16_BYTES(OP_DADD_REG_REG_DECIMAL), U16_BYTES(1u), U16_BYTES(0u), U16_BYTES(1u),
    U16_BYTES(OP_DTOS_REG_REG), U16_BYTES(1u), U16_BYTES(1u),
    U16_BYTES(OP_SAY_REG), U16_BYTES(1u),
    U16_BYTES(OP_LOAD_REG_INT), U16_BYTES(2u), U16_BYTES(10u),
    U16_BYTES(OP_CALL1_REG_FUNC_REG), U16_BYTES(3u), U16_BYTES(3u), U16_BYTES(2u),
    U16_BYTES(OP_SAY_REG), U16_BYTES(3u),
    U16_BYTES(OP_LOAD_REG_INT), U16_BYTES(0u), U16_BYTES(100u),
    U16_BYTES(OP_LOAD_REG_INT), U16_BYTES(1u), U16_BYTES(0u),
    U16_BYTES(OP_IADD_REG_REG_REG), U16_BYTES(1u), U16_BYTES(1u), U16_BYTES(0u),
    U16_BYTES(OP_BCT_ID_REG), U16_BYTES(31u), U16_BYTES(0u),
    U16_BYTES(OP_ITOS_REG_REG), U16_BYTES(1u), U16_BYTES(1u),
    U16_BYTES(OP_SAY_REG), U16_BYTES(1u),
    U16_BYTES(OP_RET_INT), U16_BYTES(0u),
    0u, 0u, 0u, 0u, 0u, 0u,

    /* 528..847: Section 3 RXC9 (320 B) */
    'R','X','C','9', U32_BYTES(1u), U32_BYTES(1u), U32_BYTES(5u),
    U32_BYTES(0u),   U32_BYTES(5u),
    U32_BYTES(48u),  U32_BYTES(96u), U32_BYTES(144u), U32_BYTES(200u), U32_BYTES(264u),
    U32_BYTES(0u),
    /* id 0 @ +48 (48 B): DECIMAL_CONST "123.45" */
    U32_BYTES(0u), U32_BYTES(0u), U32_BYTES(2u), U32_BYTES(0u), U64_BYTES(23u),
    U64_BYTES(6u), U64_BYTES(6u), '1','2','3','.','4','5',0, 0,
    /* id 1 @ +96 (48 B): DECIMAL_CONST "876.55" */
    U32_BYTES(0u), U32_BYTES(1u), U32_BYTES(2u), U32_BYTES(0u), U64_BYTES(23u),
    U64_BYTES(6u), U64_BYTES(6u), '8','7','6','.','5','5',0, 0,
    /* id 2 @ +144 (56 B): EXPOSE_PROC_CONST "mcu.read_sensor" -> proc 3 */
    U32_BYTES(0u), U32_BYTES(2u), U32_BYTES(6u), U32_BYTES(0u), U64_BYTES(32u),
    U32_BYTES(0xFFFFFFFFu), U32_BYTES(3u), U32_BYTES(1u), U32_BYTES(15u),
    'm','c','u','.','r','e','a','d','_','s','e','n','s','o','r',0,
    /* id 3 @ +200 (64 B): PROC_CONST "read_sensor" (imported, next=4, expose=2) */
    U32_BYTES(0u), U32_BYTES(3u), U32_BYTES(4u), U32_BYTES(0u), U64_BYTES(36u),
    U32_BYTES(4u), U32_BYTES(0xFFFFFFFFu), U64_BYTES(UINT64_C(0xFFFFFFFFFFFFFFFF)),
    U32_BYTES(2u), U32_BYTES(11u),
    'r','e','a','d','_','s','e','n','s','o','r',0, 0,0,0,0,
    /* id 4 @ +264 (56 B): PROC_CONST "main" (locals=4, start=0) */
    U32_BYTES(0u), U32_BYTES(4u), U32_BYTES(4u), U32_BYTES(0u), U64_BYTES(29u),
    U32_BYTES(0xFFFFFFFFu), U32_BYTES(4u), U64_BYTES(0u),
    U32_BYTES(0xFFFFFFFFu), U32_BYTES(4u),
    'm','a','i','n',0, 0,0,0,

    /* 848..863: Section 4 RXD9 (16 B) */
    'R','X','D','9', U32_BYTES(1u), U32_BYTES(1u), U32_BYTES(0u),

    /* 864..919: Section 5 RXG9 (56 B) */
    'R','X','G','9', U32_BYTES(1u), U32_BYTES(1u),
    U32_BYTES(0u), U32_BYTES(0u), U32_BYTES(0u), U32_BYTES(0u), U32_BYTES(0u),
    U32_BYTES(0u), U32_BYTES(0u), U32_BYTES(0u), U32_BYTES(0u),
    0,0,0,0,0,0,0,0,

    /* 920..959: Section 6 RXI9 (40 B) */
    'R','X','I','9', U32_BYTES(1u),
    U32_BYTES(0u), U32_BYTES(0u), U32_BYTES(0u), U32_BYTES(0u), U32_BYTES(0u),
    U32_BYTES(0u), U32_BYTES(0u), U32_BYTES(0u), U32_BYTES(0u)
};

/* Portable 32-bit compiler-rt integer & soft-float helpers for bare-metal Cortex-M0+ & RISC-V */
uint64_t __udivmoddi4(uint64_t num, uint64_t den, uint64_t *rem_p) {
    uint64_t quot = 0u, qbit = 1u;
    if (den == 0u) return 0u;
    while ((int64_t)den >= 0) { den <<= 1u; qbit <<= 1u; }
    while (qbit != 0u) {
        if (den <= num) { num -= den; quot += qbit; }
        den >>= 1u;
        qbit >>= 1u;
    }
    if (rem_p) *rem_p = num;
    return quot;
}

int64_t __divmoddi4(int64_t num, int64_t den, int64_t *rem_p) {
    int qneg = ((num < 0) ^ (den < 0));
    int rneg = (num < 0);
    uint64_t un = (num < 0) ? (UINT64_C(0) - (uint64_t)num) : (uint64_t)num;
    uint64_t ud = (den < 0) ? (UINT64_C(0) - (uint64_t)den) : (uint64_t)den;
    uint64_t ur = 0u;
    uint64_t uq = __udivmoddi4(un, ud, &ur);
    if (rem_p) *rem_p = rneg ? -(int64_t)ur : (int64_t)ur;
    return qneg ? -(int64_t)uq : (int64_t)uq;
}

uint64_t __udivdi3(uint64_t a, uint64_t b) { return __udivmoddi4(a, b, NULL); }
uint64_t __umoddi3(uint64_t a, uint64_t b) { uint64_t r = 0u; (void)__udivmoddi4(a, b, &r); return r; }
int64_t  __divdi3(int64_t a, int64_t b)    { return __divmoddi4(a, b, NULL); }
int64_t  __moddi3(int64_t a, int64_t b)    { int64_t r = 0; (void)__divmoddi4(a, b, &r); return r; }

uint32_t __udivsi3(uint32_t a, uint32_t b) { return (uint32_t)__udivmoddi4(a, b, NULL); }
uint32_t __umodsi3(uint32_t a, uint32_t b) { uint64_t r = 0u; (void)__udivmoddi4(a, b, &r); return (uint32_t)r; }
int32_t  __divsi3(int32_t a, int32_t b)    { return (int32_t)__divmoddi4(a, b, NULL); }
int32_t  __modsi3(int32_t a, int32_t b)    { int64_t r = 0; (void)__divmoddi4(a, b, &r); return (int32_t)r; }

uint64_t __ashldi3(uint64_t v, int sh) {
    if (sh <= 0) return v;
    if (sh >= 64) return 0u;
    if (sh >= 32) return ((uint64_t)(uint32_t)v << (unsigned)(sh - 32)) << 32u;
    return (((v >> 32u) << (unsigned)sh) | (((uint32_t)v) >> (unsigned)(32 - sh))) << 32u
           | ((uint64_t)((uint32_t)v << (unsigned)sh));
}

uint64_t __lshrdi3(uint64_t v, int sh) {
    uint32_t lo = (uint32_t)v, hi = (uint32_t)(v >> 32u);
    if (sh <= 0) return v;
    if (sh >= 64) return 0u;
    if (sh >= 32) return (uint64_t)(hi >> (unsigned)(sh - 32));
    return ((uint64_t)(hi >> (unsigned)sh) << 32u) |
           (uint64_t)((lo >> (unsigned)sh) | (hi << (unsigned)(32 - sh)));
}

int64_t __ashrdi3(int64_t v, int sh) {
    uint32_t lo = (uint32_t)(uint64_t)v;
    int32_t hi = (int32_t)((uint64_t)v >> 32u);
    if (sh <= 0) return v;
    if (sh >= 64) return (hi < 0) ? -1 : 0;
    if (sh >= 32) {
        int32_t nlo = hi >> (sh - 32);
        int32_t nhi = (hi < 0) ? -1 : 0;
        return (int64_t)(((uint64_t)(uint32_t)nhi << 32u) | (uint32_t)nlo);
    }
    return (int64_t)(((uint64_t)(uint32_t)(hi >> sh) << 32u) |
                     (uint32_t)((lo >> (unsigned)sh) | ((uint32_t)hi << (unsigned)(32 - sh))));
}

double __floatundidf(uint64_t x) {
    uint32_t hi = (uint32_t)(x >> 32u), lo = (uint32_t)x;
    return (double)hi * 4294967296.0 + (double)lo;
}

double __floatdidf(int64_t x) {
    if (x < 0) return -__floatundidf(UINT64_C(0) - (uint64_t)x);
    return __floatundidf((uint64_t)x);
}

uint64_t __fixunsdfdi(double d) {
    uint32_t hi, lo;
    if (d <= 0.0) return 0u;
    hi = (uint32_t)(d * (1.0 / 4294967296.0));
    lo = (uint32_t)(d - (double)hi * 4294967296.0);
    return ((uint64_t)hi << 32u) | (uint64_t)lo;
}

int64_t __fixdfdi(double d) {
    int neg = (d < 0.0);
    uint64_t u = __fixunsdfdi(neg ? -d : d);
    return neg ? -(int64_t)u : (int64_t)u;
}

#if defined(__arm__)
__attribute__((naked)) void __aeabi_uidivmod(void) {
    __asm__ volatile (
        "push {r0, r1, lr}\n"
        "bl __udivsi3\n"
        "mov r2, r0\n"
        "pop {r0, r1}\n"
        "push {r2}\n"
        "bl __umodsi3\n"
        "mov r1, r0\n"
        "pop {r0, pc}\n"
    );
}
uint32_t __aeabi_uidiv(uint32_t a, uint32_t b) { return __udivsi3(a, b); }
int32_t  __aeabi_idiv(int32_t a, int32_t b)    { return __divsi3(a, b); }

__attribute__((naked)) void __aeabi_idivmod(void) {
    __asm__ volatile (
        "push {r0, r1, lr}\n"
        "bl __divsi3\n"
        "mov r2, r0\n"
        "pop {r0, r1}\n"
        "push {r2}\n"
        "bl __modsi3\n"
        "mov r1, r0\n"
        "pop {r0, pc}\n"
    );
}

__attribute__((naked)) void __aeabi_uldivmod(void) {
    __asm__ volatile (
        "push {r4, lr}\n"
        "sub sp, #16\n"
        "add r4, sp, #8\n"
        "str r4, [sp, #0]\n"
        "bl __udivmoddi4\n"
        "ldr r2, [sp, #8]\n"
        "ldr r3, [sp, #12]\n"
        "add sp, #16\n"
        "pop {r4, pc}\n"
    );
}

__attribute__((naked)) void __aeabi_ldivmod(void) {
    __asm__ volatile (
        "push {r4, lr}\n"
        "sub sp, #16\n"
        "add r4, sp, #8\n"
        "str r4, [sp, #0]\n"
        "bl __divmoddi4\n"
        "ldr r2, [sp, #8]\n"
        "ldr r3, [sp, #12]\n"
        "add sp, #16\n"
        "pop {r4, pc}\n"
    );
}

uint64_t __aeabi_llsl(uint64_t v, int sh) { return __ashldi3(v, sh); }
uint64_t __aeabi_llsr(uint64_t v, int sh) { return __lshrdi3(v, sh); }
int64_t  __aeabi_lasr(int64_t v, int sh)  { return __ashrdi3(v, sh); }

void __aeabi_memcpy(void *d, const void *s, size_t n)  { memcpy(d, s, n); }
void __aeabi_memcpy4(void *d, const void *s, size_t n) { memcpy(d, s, n); }
void __aeabi_memcpy8(void *d, const void *s, size_t n) { memcpy(d, s, n); }
void __aeabi_memmove(void *d, const void *s, size_t n)  { memmove(d, s, n); }
void __aeabi_memmove4(void *d, const void *s, size_t n) { memmove(d, s, n); }
void __aeabi_memmove8(void *d, const void *s, size_t n) { memmove(d, s, n); }
void __aeabi_memset(void *d, size_t n, int c)  { memset(d, c, n); }
void __aeabi_memset4(void *d, size_t n, int c) { memset(d, c, n); }
void __aeabi_memset8(void *d, size_t n, int c) { memset(d, c, n); }
void __aeabi_memclr(void *d, size_t n)  { memset(d, 0, n); }
void __aeabi_memclr4(void *d, size_t n) { memset(d, 0, n); }
void __aeabi_memclr8(void *d, size_t n) { memset(d, 0, n); }

__attribute__((pcs("aapcs"))) double   __aeabi_ul2d(uint64_t x) { return __floatundidf(x); }
__attribute__((pcs("aapcs"))) double   __aeabi_l2d(int64_t x)   { return __floatdidf(x); }
__attribute__((pcs("aapcs"))) uint64_t __aeabi_d2ulz(double d)  { return __fixunsdfdi(d); }
__attribute__((pcs("aapcs"))) int64_t  __aeabi_d2lz(double d)   { return __fixdfdi(d); }
#endif

static unsigned char g_mcu_sram[RXNANO_QEMU_ARENA_BYTES];
static rxnano_vm     g_mcu_vm;

extern uint32_t _etext, _sdata, _edata, _sbss, _ebss, _stack_top;

void baremetal_main(void) {
    uint32_t *src = &_etext, *dst = &_sdata;
    rxnano_host_ops ops;
    out_capture cap;
    int rc, exit_rc = -1;
    size_t sp_peak = 0u, hp_live = 0u, ar_cap = 0u;
    char msg[160];

#if defined(__arm__) && defined(__ARM_ARCH) && (__ARM_ARCH >= 7)
    *(volatile uint32_t *)0xE000ED88u |= (0xFu << 20u);
    __asm__ volatile ("dsb\nisb\n" ::: "memory");
#endif

    while (dst < &_edata) *dst++ = *src++;
    dst = &_sbss;
    while (dst < &_ebss) *dst++ = 0u;

    memset(&cap, 0, sizeof(cap));
    memset(&ops, 0, sizeof(ops));
    ops.user_data = &cap;
    ops.write_out = mcu_write_out;

    rc = rxnano_init(&g_mcu_vm, g_mcu_sram, sizeof(g_mcu_sram), &ops);
    if (rc != RXNANO_OK) semihost_exit(1);

    rc = rxnano_register_function(&g_mcu_vm, "mcu.read_sensor", mcu_read_sensor_direct);
    if (rc != RXNANO_OK) semihost_exit(2);

    rc = rxnano_mount_xip(&g_mcu_vm, g_flash_rxnbin, sizeof(g_flash_rxnbin));
    if (rc != RXNANO_OK) semihost_exit(3);

    rc = rxnano_link(&g_mcu_vm);
    if (rc != RXNANO_OK) semihost_exit(4);

    rc = rxnano_run(&g_mcu_vm, 0, NULL, &exit_rc);
    rxnano_memory_stats(&g_mcu_vm, &sp_peak, &hp_live, &ar_cap);
    snprintf(msg, sizeof(msg),
             "[QEMU-XIP-OK] rc=%d exit=%d val_sz=%u is_xip=%u arena=%u stack_peak=%u heap_live=%u\n",
             rc, exit_rc, (unsigned)sizeof(nano_value), (unsigned)g_mcu_vm.modules[0]->is_xip,
             (unsigned)sizeof(g_mcu_sram), (unsigned)sp_peak, (unsigned)hp_live);
    semihost_puts(msg);
    rxnano_destroy(&g_mcu_vm);

    if (rc != RXNANO_OK || exit_rc != 0 ||
        strcmp(cap.buf, "1000\nSENSOR_OK=36.5C\n5050\n") != 0) {
        semihost_exit(6);
    }
    semihost_exit(0);
}

#if defined(__arm__)
static void Default_Handler(void) {
    semihost_puts("HARDFAULT!\n");
    semihost_exit(99);
}

__attribute__((section(".isr_vector"), used))
const uintptr_t g_isr_vector[16] = {
    (uintptr_t)&_stack_top,
    (uintptr_t)baremetal_main,
    (uintptr_t)Default_Handler,
    (uintptr_t)Default_Handler
};
#elif defined(__riscv)
__attribute__((section(".init"), naked))
void _start(void) {
    __asm__ volatile (
        "la sp, _stack_top\n"
        /* Enable RISC-V FPU (mstatus.FS = Initial/Dirty = 0x6000) */
        "li t0, 0x6000\n"
        "csrs mstatus, t0\n"
        "call baremetal_main\n"
        "1: j 1b\n"
    );
}
#endif

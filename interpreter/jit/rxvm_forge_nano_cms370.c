/*
 * cREXX License (MIT)
 *
 * Copyright (c) 2020-2026 Adrian Sutherland, Peter Jacob, Rene Jansen
 *
 * Direct-to-VM/370-CMS-MODULE System/370 Register-Allocating Backend (NFG-AC-05):
 *   rxforge --runtime=rxnano --target=cms370 [--cms-vrec]
 *
 * Architecture:
 *   1. Strict Base System/370 (GA22-7000) Big-Endian Machine Code:
 *      Emits ONLY authentic 24-bit System/370 RR, RX, RS, SI, SS-1, and SS-2
 *      Packed Decimal instructions (zero XA/ESA/390/zArch opcodes such as
 *      0xA7xx LHI/AHI/CHI/BRC, 0xB222 IPM, or 0x0B BSM), verified directly on
 *      Hercules VM/370 CE 1.1.2 (vm370-4381-v1).
 *   2. Poletto-Sarkar Linear-Scan S/370 GPR Allocator across R2..R10:
 *      - Proves 32-bit narrow scalars, booleans, lengths, and bounded loop
 *        induction variables (NARROW_I32 -> single GPR in R2..R10, emitting
 *        native S/370 BCT 0x46 on countdown loops and direct LR/AR/SR/CR).
 *      - Allocates general 64-bit rxinteger live intervals to up to 4 even-odd
 *        GPR pairs (R2,R3), (R4,R5), (R6,R7), (R8,R9) (WIDE_I64 -> inline
 *        ALR/AR, SLR/SR, CR/CLR, NR/OR/XR, SRDA/SLDA/SRDL), spilling excess
 *        intervals cleanly to R13-relative frame slots.
 *      - R11 = permanent 4 KB runtime context base (0..4095 displacement);
 *        R12 = rolling 4 KB procedure code & local-literal chunk base;
 *        R13 = standard 72-byte OS/CMS save area + local frame base.
 *   3. Self-Contained CMS24 Micro-Runtime at ORIGIN X'020000':
 *      - Standard CMS STM R14,R12,12(R13) save-area linkage & clean R15 RC exit;
 *      - 4-byte-aligned SVC 202 TYPLIN console output + IBM-1047 ASCII->EBCDIC TR;
 *      - Hardware S/370 16-byte (31-digit) Packed Decimal (ZAP, AP, SP, MP, DP,
 *        CP, SRP, CVD, CVB, UNPK);
 *      - In-image 16 KiB call-frame stack + 32 KiB bump heap (zero DMSFREE
 *        release dependency), strings (MVC/CLC), 1-based object attributes, and
 *        direct/recursive procedure calls with expose pass-by-reference.
 */

#include <inttypes.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "rxvm_forge_nano_c90.h"
#include "../rxsignal.h"
#include "../../binutils/include/rxdefs.h"

/* =========================================================================
 * CMS24 Memory Map & Fixed Runtime Context Offsets (R11 Base, 4096 Bytes)
 * ========================================================================= */
#define CMS370_ORIGIN          0x00020000u
#define CMS370_STACK_BYTES     (16u * 1024u)
#define CMS370_HEAP_BYTES      (32u * 1024u)

/* Boxed 16-byte ILP32 cms_val layout:
 *   +0..3 : uint32_t status (RXFLAG_*)
 *   +4    : uint8_t  kind   (0=NONE, 1=INT64, 2=BCD16, 3=STR, 5=OBJ)
 *   +5    : uint8_t  scale  (0..30 fractional digits for BCD16)
 *   +6..7 : uint16_t len    (byte_len for STR, num_attrs for OBJ)
 *   +8..11: uint32_t w0     (i64_hi / bcd_ptr / str_ptr / attrs_ptr)
 *   +12.15: uint32_t w1     (i64_lo / 0       / str_cap / type_id)
 */
#define CVAL_BYTES             16u
#define CVAL_OFF_STATUS        0u
#define CVAL_OFF_KIND          4u
#define CVAL_OFF_SCALE         5u
#define CVAL_OFF_LEN           6u
#define CVAL_OFF_W0            8u
#define CVAL_OFF_W1            12u

#define CKIND_NONE             0u
#define CKIND_INT64            1u
#define CKIND_BCD16            2u
#define CKIND_STR              3u
#define CKIND_OBJ              5u

/* Runtime helper vector slots inside R11 context (offsets 0x000..0x07F) */
#define CTX_FN_ALLOC           0x000u /* R1=bytes -> R1=aligned ptr */
#define CTX_FN_SAY_VAL         0x004u /* R1=cms_val*, R0=newline(0/1) */
#define CTX_FN_SAY_CSTR        0x008u /* R1=ptr, R0=(len<<1)|nl */
#define CTX_FN_FLUSH_LINE      0x00Cu /* flush partial line buffer */
#define CTX_FN_GET_I64         0x010u /* R1=cms_val* -> (R0,R1)=i64 */
#define CTX_FN_SET_I64         0x014u /* R1=cms_val*, (R0,R15_tmp)->i64 via CTX_TMP_I64 */
#define CTX_FN_LOAD_STR        0x018u /* R1=cms_val*, CTX_ARG_PTR, CTX_ARG_LEN */
#define CTX_FN_COPY_VAL        0x01Cu /* R1=dst*, R0=src* */
#define CTX_FN_CONCAT          0x020u /* R1=dst*, CTX_ARG0=v1*, CTX_ARG1=v2*, R0=sep_space(0/1) */
#define CTX_FN_STRCMP          0x024u /* CTX_ARG0=v1*, CTX_ARG1=v2*, R0=loose(0/1) -> R1=(-1,0,1) */
#define CTX_FN_VAL_TO_STR      0x028u /* R1=cms_val* -> converts in place to CKIND_STR */
#define CTX_FN_SUBSTR          0x02Cu /* R1=dst*, CTX_ARG0=src*, CTX_ARG1=pos1, CTX_ARG2=len */
#define CTX_FN_STRPOS          0x030u /* CTX_ARG0=needle*, CTX_ARG1=hay*, CTX_ARG2=start1 -> R1=pos */
#define CTX_FN_STRCASE         0x034u /* R1=dst*, CTX_ARG0=src*, R0=upper(1)/lower(0) */
#define CTX_FN_BCD_FROM_STR    0x038u /* R1=dst*, CTX_ARG_PTR, CTX_ARG_LEN */
#define CTX_FN_BCD_FROM_VAL    0x03Cu /* R1=dst*, R0=src* (ensure CKIND_BCD16) */
#define CTX_FN_BCD_OP          0x040u /* R1=dst*, CTX_ARG0=v1*, CTX_ARG1=v2*, R0=op(0=+,1=-,2=*,3=/,4=%,5=//,6=cmp) -> R1=cmp */
#define CTX_FN_BCD_TO_I64      0x044u /* R1=src* -> (R0,R1)=i64 */
#define CTX_FN_I64_MUL         0x048u /* (CTX_I64_A) * (CTX_I64_B) -> (R0,R1) */
#define CTX_FN_I64_DIVMOD      0x04Cu /* (CTX_I64_A) /% (CTX_I64_B), R0=want_rem(0/1) -> (R0,R1) */
#define CTX_FN_OBJ_ATTRS       0x050u /* R1=obj*, R0=min_count -> ensures 1-based attrs */
#define CTX_FN_OBJ_SEL         0x054u /* R1=obj*, R0=idx1 -> R1=cms_val* (or panics) */
#define CTX_FN_PANIC           0x058u /* R0=sig_code -> prints PANIC & exits RC */

/* Scalar state & scratch areas inside R11 context (offsets 0x080..0xFFF) */
#define CTX_SAVED_CMS_R13      0x080u
#define CTX_STACK_CUR          0x084u
#define CTX_STACK_LIM          0x088u
#define CTX_HEAP_CUR           0x08Cu
#define CTX_HEAP_LIM           0x090u
#define CTX_RT_DIGITS          0x094u
#define CTX_MOD_GLOBALS_PTR    0x098u
#define CTX_PROC_TAB_PTR       0x09Cu
#define CTX_OMITTED_VAL        0x0A0u /* 16-byte read-only zero cms_val */
#define CTX_RET_I64_HI         0x0B0u
#define CTX_RET_I64_LO         0x0B4u
#define CTX_TMP_I64_HI         0x0B8u
#define CTX_TMP_I64_LO         0x0BCu
#define CTX_I64_A_HI           0x0C0u
#define CTX_I64_A_LO           0x0C4u
#define CTX_I64_B_HI           0x0C8u
#define CTX_I64_B_LO           0x0CCu
#define CTX_ARG0               0x0D0u
#define CTX_ARG1               0x0D4u
#define CTX_ARG2               0x0D8u
#define CTX_ARG_PTR            0x0DCu
#define CTX_ARG_LEN            0x0E0u
#define CTX_LINE_LEN           0x0E4u

/* Useful S/370 aligned constants in R11 context (0x100..0x15F) */
#define CTX_K_ZERO             0x100u /* .long 0 */
#define CTX_K_ONE              0x104u /* .long 1 */
#define CTX_K_M1               0x108u /* .long -1 */
#define CTX_K_SIGN32           0x10Cu /* .long 0x80000000 */
#define CTX_K_130              0x110u /* .long 130 */
#define CTX_K_TYPLIN_HI        0x114u /* .long 0x01000000 */
#define CTX_K_TYPLIN_FLG       0x118u /* .long 0xC2800000 */
#define CTX_K_MAX_I32_P        0x120u /* 16-byte BCD +2147483647 */
#define CTX_K_PZERO            0x130u /* 16-byte BCD +0 (00..0C) */
#define CTX_K_TYPLIN_CMD       0x140u /* 8-byte EBCDIC "TYPLIN  " */
#define CTX_K_PANIC_MSG        0x148u /* 16-byte ASCII "PANIC: SIGNAL " */

/* Helper register save areas & Packed Decimal / SVC 202 work buffers */
#define CTX_SAVE_FLUSH         0x160u /* 64B GPR save area (Level 0: rt_flush_line) */
#define CTX_SAVE_LEAF          0x1A0u /* 64B GPR save area (Level 1: alloc/say_cstr/bcd_to_i64/mul/divmod/obj_sel) */
#define CTX_SAVE_L1            0x1E0u /* 64B GPR save area (Level 2: copy_val/get_i64/val_to_str/bcd_from_str/obj_attrs) */
#define CTX_SAVE_L2            0x220u /* 64B GPR save area (Level 3: say_val/concat/strcmp/substr/strpos/strcase/bcd_from_val) */
#define CTX_SAVE_L3            0x260u /* 64B GPR save area (Level 4: bcd_op) */
#define CTX_SVC_SAVE           0x2A0u /* 72-byte zeroed save area for SVC 202 */
#define CTX_SVC_PLIST          0x2E8u /* 16-byte aligned SVC 202 TYPLIN PLIST */
#define CTX_CVD_DW             0x2F8u /* 8-byte aligned CVD/CVB doubleword */
#define CTX_BCD_W1             0x300u /* 16-byte BCD work 1 (rt_bcd_from_str / rt_bcd_to_i64) */
#define CTX_BCD_OP1            0x310u /* 16-byte BCD operand 1 (rt_bcd_op) */
#define CTX_BCD_OP2            0x320u /* 16-byte BCD operand 2 (rt_bcd_op) */
#define CTX_UNPK_BUF           0x330u /* 32-byte UNPK / digit buffer */
#define CTX_FMT_BUF            0x350u /* 48-byte formatted number buffer */
#define CTX_LINE_BUF           0x380u /* 136-byte ASCII line accumulation buffer */
#define CTX_EBCDIC_BUF         0x408u /* 136-byte EBCDIC translated TYPLIN buffer */
#define CTX_TR_TABLE           0x500u /* 256-byte ASCII -> IBM-1047 TR table (0x500..0x5FF) */
#define CTX_TOTAL_BYTES        0x680u /* 1,664 bytes (< 4096, 100% addressable via R11!) */

/* Callee frame layout above standard 72-byte OS/CMS save area (0..71(R13)) */
#define FRAME_OFF_RET_CELL     72u    /* Incoming caller ret_cell* (outside 12..68 STM slot!) */
#define FRAME_OFF_CARGS        80u    /* Outgoing 32 * 4B call argument pointer array */

/* Condition code masks for S/370 BC / BCR */
#define CC_ALWAYS              15u
#define CC_EQ                  8u
#define CC_NE                  7u
#define CC_LT                  4u
#define CC_LE                  12u
#define CC_GT                  2u
#define CC_GE                  10u
#define CC_OVF                 1u
#define CC_NO_OVF              14u
/* Unsigned logical compare (CLR / CL) carry/borrow masks:
 * CC=0 (eq -> mask 8), CC=1 (op1 < op2 -> mask 4), CC=2 (op1 > op2 -> mask 2)
 * After ALR: CC=0,1 (no carry -> mask 12), CC=2,3 (carry -> mask 3)
 * After SLR: CC=2,3 (no borrow -> mask 3), CC=0,1 (borrow -> mask 12) */
#define CC_ALR_NO_CARRY        12u
#define CC_SLR_NO_BORROW       3u

/* Printable ASCII (32..126) -> IBM-1047 EBCDIC table */
static const unsigned char k_ascii_1047[95] = {
    0x40, 0x5a, 0x7f, 0x7b, 0x5b, 0x6c, 0x50, 0x7d, 0x4d, 0x5d, 0x5c, 0x4e, 0x6b, 0x60, 0x4b, 0x61,
    0xf0, 0xf1, 0xf2, 0xf3, 0xf4, 0xf5, 0xf6, 0xf7, 0xf8, 0xf9, 0x7a, 0x5e, 0x4c, 0x7e, 0x6e, 0x6f,
    0x7c, 0xc1, 0xc2, 0xc3, 0xc4, 0xc5, 0xc6, 0xc7, 0xc8, 0xc9, 0xd1, 0xd2, 0xd3, 0xd4, 0xd5, 0xd6,
    0xd7, 0xd8, 0xd9, 0xe2, 0xe3, 0xe4, 0xe5, 0xe6, 0xe7, 0xe8, 0xe9, 0xad, 0xe0, 0xbd, 0x5f, 0x6d,
    0x79, 0x81, 0x82, 0x83, 0x84, 0x85, 0x86, 0x87, 0x88, 0x89, 0x91, 0x92, 0x93, 0x94, 0x95, 0x96,
    0x97, 0x98, 0x99, 0xa2, 0xa3, 0xa4, 0xa5, 0xa6, 0xa7, 0xa8, 0xa9, 0xc0, 0x4f, 0xd0, 0xa1
};

/* =========================================================================
 * Big-Endian Code / Image Buffer & Base-S/370 Instruction Encoders
 * ========================================================================= */
typedef struct s370_buf {
    unsigned char *data;
    uint32_t       len;
    uint32_t       cap;
    int            oom;
} s370_buf;

static int s370_reserve(s370_buf *b, uint32_t extra) {
    if (b->oom) return 0;
    if (b->len + extra > b->cap) {
        uint32_t ncap = b->cap ? b->cap * 2u : 16384u;
        unsigned char *nd;
        while (ncap < b->len + extra) ncap *= 2u;
        nd = (unsigned char *)realloc(b->data, ncap);
        if (!nd) { b->oom = 1; return 0; }
        b->data = nd;
        b->cap  = ncap;
    }
    return 1;
}

static void put_be16_at(unsigned char *p, uint16_t v) {
    p[0] = (unsigned char)(v >> 8u);
    p[1] = (unsigned char)(v & 0xFFu);
}

static void put_be32_at(unsigned char *p, uint32_t v) {
    p[0] = (unsigned char)(v >> 24u);
    p[1] = (unsigned char)((v >> 16u) & 0xFFu);
    p[2] = (unsigned char)((v >> 8u) & 0xFFu);
    p[3] = (unsigned char)(v & 0xFFu);
}

static void s370_emit_bytes(s370_buf *b, const void *src, uint32_t n) {
    if (!s370_reserve(b, n)) return;
    if (n > 0u) memcpy(b->data + b->len, src, n);
    b->len += n;
}

static void s370_emit_zeros(s370_buf *b, uint32_t n) {
    if (!s370_reserve(b, n)) return;
    if (n > 0u) memset(b->data + b->len, 0, n);
    b->len += n;
}

static void s370_emit_u16(s370_buf *b, uint16_t v) {
    unsigned char tmp[2];
    put_be16_at(tmp, v);
    s370_emit_bytes(b, tmp, 2u);
}

static void s370_emit_u32(s370_buf *b, uint32_t v) {
    unsigned char tmp[4];
    put_be32_at(tmp, v);
    s370_emit_bytes(b, tmp, 4u);
}

/* Pad code with 2-byte S/370 NOPR (BCR 0,0 = 0x0700) to 4-byte boundary */
static void s370_align_code4(s370_buf *b) {
    if (b->len & 1u) {
        unsigned char z = 0u;
        s370_emit_bytes(b, &z, 1u);
    }
    while ((b->len & 3u) != 0u) {
        s370_emit_u16(b, 0x0700u);
    }
}

static void s370_align_data(s370_buf *b, uint32_t align) {
    while ((b->len & (align - 1u)) != 0u) {
        s370_emit_zeros(b, 1u);
    }
}

/* RR format (2 bytes): op, r1(4) | r2(4) */
static void emit_rr(s370_buf *b, uint8_t op, unsigned r1, unsigned r2) {
    unsigned char ins[2];
    ins[0] = op;
    ins[1] = (unsigned char)(((r1 & 0xFu) << 4u) | (r2 & 0xFu));
    s370_emit_bytes(b, ins, 2u);
}

/* RX format (4 bytes): op, r1(4)|x2(4), b2(4)|d2_hi(4), d2_lo(8) */
static void emit_rx(s370_buf *b, uint8_t op, unsigned r1, unsigned x2,
                    unsigned b2, unsigned d2) {
    unsigned char ins[4];
    ins[0] = op;
    ins[1] = (unsigned char)(((r1 & 0xFu) << 4u) | (x2 & 0xFu));
    ins[2] = (unsigned char)(((b2 & 0xFu) << 4u) | ((d2 >> 8u) & 0xFu));
    ins[3] = (unsigned char)(d2 & 0xFFu);
    s370_emit_bytes(b, ins, 4u);
}

/* RS format (4 bytes): op, r1(4)|r3(4), b2(4)|d2_hi(4), d2_lo(8) */
static void emit_rs(s370_buf *b, uint8_t op, unsigned r1, unsigned r3,
                    unsigned b2, unsigned d2) {
    emit_rx(b, op, r1, r3, b2, d2);
}

/* SI format (4 bytes): op, i2(8), b1(4)|d1_hi(4), d1_lo(8) */
static void emit_si(s370_buf *b, uint8_t op, uint8_t imm8, unsigned b1, unsigned d1) {
    unsigned char ins[4];
    ins[0] = op;
    ins[1] = imm8;
    ins[2] = (unsigned char)(((b1 & 0xFu) << 4u) | ((d1 >> 8u) & 0xFu));
    ins[3] = (unsigned char)(d1 & 0xFFu);
    s370_emit_bytes(b, ins, 4u);
}

/* SS-1 format (6 bytes): op, len_m1(8), b1|d1, b2|d2 */
static void emit_ss1(s370_buf *b, uint8_t op, unsigned len_m1,
                     unsigned b1, unsigned d1, unsigned b2, unsigned d2) {
    unsigned char ins[6];
    ins[0] = op;
    ins[1] = (unsigned char)(len_m1 & 0xFFu);
    ins[2] = (unsigned char)(((b1 & 0xFu) << 4u) | ((d1 >> 8u) & 0xFu));
    ins[3] = (unsigned char)(d1 & 0xFFu);
    ins[4] = (unsigned char)(((b2 & 0xFu) << 4u) | ((d2 >> 8u) & 0xFu));
    ins[5] = (unsigned char)(d2 & 0xFFu);
    s370_emit_bytes(b, ins, 6u);
}

/* SS-2 format (6 bytes): op, l1_m1(4)|l2_or_i3(4), b1|d1, b2|d2 */
static void emit_ss2(s370_buf *b, uint8_t op, unsigned l1_m1, unsigned l2_or_i3,
                     unsigned b1, unsigned d1, unsigned b2, unsigned d2) {
    emit_ss1(b, op, ((l1_m1 & 0xFu) << 4u) | (l2_or_i3 & 0xFu), b1, d1, b2, d2);
}

static void patch_rx_disp(s370_buf *b, uint32_t ins_off, unsigned base_reg, unsigned disp) {
    if (ins_off + 4u > b->len) return;
    b->data[ins_off + 2u] = (unsigned char)(((base_reg & 0xFu) << 4u) | ((disp >> 8u) & 0xFu));
    b->data[ins_off + 3u] = (unsigned char)(disp & 0xFFu);
}

/* Base-S/370 mnemonics */
#define S370_BALR(b,r1,r2)        emit_rr((b), 0x05u, (r1), (r2))
#define S370_BCTR(b,r1,r2)        emit_rr((b), 0x06u, (r1), (r2))
#define S370_BCR(b,m1,r2)         emit_rr((b), 0x07u, (m1), (r2))
#define S370_BR(b,r2)             emit_rr((b), 0x07u, 15u,  (r2))
#define S370_NOPR(b)              emit_rr((b), 0x07u, 0u,   0u)
#define S370_SVC(b,n)             emit_rr((b), 0x0Au, ((n)>>4u)&0xFu, (n)&0xFu)
#define S370_LPR(b,r1,r2)         emit_rr((b), 0x10u, (r1), (r2))
#define S370_LTR(b,r1,r2)         emit_rr((b), 0x12u, (r1), (r2))
#define S370_LCR(b,r1,r2)         emit_rr((b), 0x13u, (r1), (r2))
#define S370_NR(b,r1,r2)          emit_rr((b), 0x14u, (r1), (r2))
#define S370_CLR(b,r1,r2)         emit_rr((b), 0x15u, (r1), (r2))
#define S370_OR(b,r1,r2)          emit_rr((b), 0x16u, (r1), (r2))
#define S370_XR(b,r1,r2)          emit_rr((b), 0x17u, (r1), (r2))
#define S370_LR(b,r1,r2)          emit_rr((b), 0x18u, (r1), (r2))
#define S370_CR(b,r1,r2)          emit_rr((b), 0x19u, (r1), (r2))
#define S370_AR(b,r1,r2)          emit_rr((b), 0x1Au, (r1), (r2))
#define S370_SR(b,r1,r2)          emit_rr((b), 0x1Bu, (r1), (r2))
#define S370_MR(b,r1,r2)          emit_rr((b), 0x1Cu, (r1), (r2))
#define S370_DR(b,r1,r2)          emit_rr((b), 0x1Du, (r1), (r2))
#define S370_ALR(b,r1,r2)         emit_rr((b), 0x1Eu, (r1), (r2))
#define S370_SLR(b,r1,r2)         emit_rr((b), 0x1Fu, (r1), (r2))

#define S370_STH(b,r1,x2,b2,d2)   emit_rx((b), 0x40u, (r1), (x2), (b2), (d2))
#define S370_LA(b,r1,x2,b2,d2)    emit_rx((b), 0x41u, (r1), (x2), (b2), (d2))
#define S370_STC(b,r1,x2,b2,d2)   emit_rx((b), 0x42u, (r1), (x2), (b2), (d2))
#define S370_IC(b,r1,x2,b2,d2)    emit_rx((b), 0x43u, (r1), (x2), (b2), (d2))
#define S370_EX(b,r1,x2,b2,d2)    emit_rx((b), 0x44u, (r1), (x2), (b2), (d2))
#define S370_BAL(b,r1,x2,b2,d2)   emit_rx((b), 0x45u, (r1), (x2), (b2), (d2))
#define S370_BCT(b,r1,x2,b2,d2)   emit_rx((b), 0x46u, (r1), (x2), (b2), (d2))
#define S370_BC(b,m1,x2,b2,d2)    emit_rx((b), 0x47u, (m1), (x2), (b2), (d2))
#define S370_LH(b,r1,x2,b2,d2)    emit_rx((b), 0x48u, (r1), (x2), (b2), (d2))
#define S370_CH(b,r1,x2,b2,d2)    emit_rx((b), 0x49u, (r1), (x2), (b2), (d2))
#define S370_AH(b,r1,x2,b2,d2)    emit_rx((b), 0x4Au, (r1), (x2), (b2), (d2))
#define S370_SH(b,r1,x2,b2,d2)    emit_rx((b), 0x4Bu, (r1), (x2), (b2), (d2))
#define S370_CVD(b,r1,x2,b2,d2)   emit_rx((b), 0x4Eu, (r1), (x2), (b2), (d2))
#define S370_CVB(b,r1,x2,b2,d2)   emit_rx((b), 0x4Fu, (r1), (x2), (b2), (d2))
#define S370_ST(b,r1,x2,b2,d2)    emit_rx((b), 0x50u, (r1), (x2), (b2), (d2))
#define S370_N(b,r1,x2,b2,d2)     emit_rx((b), 0x54u, (r1), (x2), (b2), (d2))
#define S370_CL(b,r1,x2,b2,d2)    emit_rx((b), 0x55u, (r1), (x2), (b2), (d2))
#define S370_O(b,r1,x2,b2,d2)     emit_rx((b), 0x56u, (r1), (x2), (b2), (d2))
#define S370_X(b,r1,x2,b2,d2)     emit_rx((b), 0x57u, (r1), (x2), (b2), (d2))
#define S370_L(b,r1,x2,b2,d2)     emit_rx((b), 0x58u, (r1), (x2), (b2), (d2))
#define S370_C(b,r1,x2,b2,d2)     emit_rx((b), 0x59u, (r1), (x2), (b2), (d2))
#define S370_A(b,r1,x2,b2,d2)     emit_rx((b), 0x5Au, (r1), (x2), (b2), (d2))
#define S370_S(b,r1,x2,b2,d2)     emit_rx((b), 0x5Bu, (r1), (x2), (b2), (d2))
#define S370_AL(b,r1,x2,b2,d2)    emit_rx((b), 0x5Eu, (r1), (x2), (b2), (d2))
#define S370_SL(b,r1,x2,b2,d2)    emit_rx((b), 0x5Fu, (r1), (x2), (b2), (d2))

#define S370_SRL(b,r1,b2,d2)      emit_rs((b), 0x88u, (r1), 0u, (b2), (d2))
#define S370_SLL(b,r1,b2,d2)      emit_rs((b), 0x89u, (r1), 0u, (b2), (d2))
#define S370_SRA(b,r1,b2,d2)      emit_rs((b), 0x8Au, (r1), 0u, (b2), (d2))
#define S370_SRDL(b,r1,b2,d2)     emit_rs((b), 0x8Cu, (r1), 0u, (b2), (d2))
#define S370_SLDL(b,r1,b2,d2)     emit_rs((b), 0x8Du, (r1), 0u, (b2), (d2))
#define S370_SRDA(b,r1,b2,d2)     emit_rs((b), 0x8Eu, (r1), 0u, (b2), (d2))
#define S370_SLDA(b,r1,b2,d2)     emit_rs((b), 0x8Fu, (r1), 0u, (b2), (d2))
#define S370_STM(b,r1,r3,b2,d2)   emit_rs((b), 0x90u, (r1), (r3), (b2), (d2))
#define S370_LM(b,r1,r3,b2,d2)    emit_rs((b), 0x98u, (r1), (r3), (b2), (d2))

#define S370_TM(b,imm,b1,d1)      emit_si((b), 0x91u, (imm), (b1), (d1))
#define S370_MVI(b,imm,b1,d1)     emit_si((b), 0x92u, (imm), (b1), (d1))
#define S370_NI(b,imm,b1,d1)      emit_si((b), 0x94u, (imm), (b1), (d1))
#define S370_CLI(b,imm,b1,d1)     emit_si((b), 0x95u, (imm), (b1), (d1))
#define S370_OI(b,imm,b1,d1)      emit_si((b), 0x96u, (imm), (b1), (d1))

#define S370_MVC(b,lm1,b1,d1,b2,d2) emit_ss1((b), 0xD2u, (lm1), (b1), (d1), (b2), (d2))
#define S370_CLC(b,lm1,b1,d1,b2,d2) emit_ss1((b), 0xD5u, (lm1), (b1), (d1), (b2), (d2))
#define S370_XC(b,lm1,b1,d1,b2,d2)  emit_ss1((b), 0xD7u, (lm1), (b1), (d1), (b2), (d2))
#define S370_TR(b,lm1,b1,d1,b2,d2)  emit_ss1((b), 0xDCu, (lm1), (b1), (d1), (b2), (d2))

#define S370_SRP(b,l1,i3,b1,d1,b2,d2) emit_ss2((b), 0xF0u, (l1), (i3), (b1), (d1), (b2), (d2))
#define S370_PACK(b,l1,l2,b1,d1,b2,d2) emit_ss2((b), 0xF2u, (l1), (l2), (b1), (d1), (b2), (d2))
#define S370_UNPK(b,l1,l2,b1,d1,b2,d2) emit_ss2((b), 0xF3u, (l1), (l2), (b1), (d1), (b2), (d2))
#define S370_ZAP(b,l1,l2,b1,d1,b2,d2) emit_ss2((b), 0xF8u, (l1), (l2), (b1), (d1), (b2), (d2))
#define S370_CP(b,l1,l2,b1,d1,b2,d2)  emit_ss2((b), 0xF9u, (l1), (l2), (b1), (d1), (b2), (d2))
#define S370_AP(b,l1,l2,b1,d1,b2,d2)  emit_ss2((b), 0xFAu, (l1), (l2), (b1), (d1), (b2), (d2))
#define S370_SP(b,l1,l2,b1,d1,b2,d2)  emit_ss2((b), 0xFBu, (l1), (l2), (b1), (d1), (b2), (d2))
#define S370_MP(b,l1,l2,b1,d1,b2,d2)  emit_ss2((b), 0xFCu, (l1), (l2), (b1), (d1), (b2), (d2))
#define S370_DP(b,l1,l2,b1,d1,b2,d2)  emit_ss2((b), 0xFDu, (l1), (l2), (b1), (d1), (b2), (d2))

/* =========================================================================
 * Rolling 4 KB R12 Chunk + Local Literal Pool Manager
 * ========================================================================= */
#define CHUNK_MAX_LITS         256u
#define CHUNK_MAX_PATCHES      512u

typedef struct s370_chunk_lit {
    uint32_t hi;
    uint32_t lo;
    uint8_t  is_dw;    /* 1 = 8-byte doubleword, 0 = 4-byte fullword */
    uint8_t  is_reloc; /* 1 = add CMS370_ORIGIN + final_section_base */
    uint8_t  rel_kind; /* 0 = abs, 1 = rodata_off, 2 = proc_idx */
    uint32_t pool_rel_off;
} s370_chunk_lit;

typedef struct s370_lit_patch {
    uint32_t ins_off;
    uint16_t lit_idx;
} s370_lit_patch;

typedef struct s370_abs_fixup {
    uint32_t img_off;
    uint8_t  rel_kind; /* 1 = rodata_off, 2 = proc_idx, 3 = code_off */
    uint32_t payload;
} s370_abs_fixup;

typedef struct s370_chunk_mgr {
    uint32_t       anchor_off; /* Offset in code buf where R12 currently points */
    uint32_t       lit_count;
    uint32_t       lit_bytes;
    s370_chunk_lit lits[CHUNK_MAX_LITS];
    uint32_t       patch_count;
    s370_lit_patch patches[CHUNK_MAX_PATCHES];
    s370_abs_fixup *abs_fixes;
    uint32_t        abs_fix_cnt;
    uint32_t        abs_fix_cap;
} s370_chunk_mgr;

static void chunk_record_abs_fix(s370_chunk_mgr *cm, uint32_t img_off,
                                 uint8_t rel_kind, uint32_t payload) {
    if (cm->abs_fix_cnt == cm->abs_fix_cap) {
        uint32_t nc = cm->abs_fix_cap ? cm->abs_fix_cap * 2u : 128u;
        s370_abs_fixup *nf = (s370_abs_fixup *)realloc(cm->abs_fixes, nc * sizeof(*nf));
        if (!nf) return;
        cm->abs_fixes = nf;
        cm->abs_fix_cap = nc;
    }
    cm->abs_fixes[cm->abs_fix_cnt].img_off  = img_off;
    cm->abs_fixes[cm->abs_fix_cnt].rel_kind = rel_kind;
    cm->abs_fixes[cm->abs_fix_cnt].payload  = payload;
    cm->abs_fix_cnt++;
}

static void chunk_begin(s370_buf *b, s370_chunk_mgr *cm) {
    S370_BALR(b, 12u, 0u);
    cm->anchor_off  = b->len;
    cm->lit_count   = 0u;
    cm->lit_bytes   = 0u;
    cm->patch_count = 0u;
}

static void chunk_flush_pool(s370_buf *b, s370_chunk_mgr *cm, int emit_skip_and_rebase) {
    uint32_t br_off = 0u;
    uint32_t pool_start, i;
    if (cm->lit_count == 0u) {
        if (emit_skip_and_rebase) {
            S370_BALR(b, 12u, 0u);
            cm->anchor_off = b->len;
        }
        return;
    }
    if (emit_skip_and_rebase) {
        br_off = b->len;
        S370_BC(b, CC_ALWAYS, 0u, 12u, 0u);
    }
    s370_align_code4(b);
    /* Align to 8 bytes relative to image start so doubleword LM slots stay aligned */
    if ((b->len & 7u) != 0u) s370_emit_u32(b, 0u);
    pool_start = b->len;
    /* Emit 8-byte doubleword literals first, then 4-byte fullwords */
    for (i = 0u; i < cm->lit_count; i++) {
        if (cm->lits[i].is_dw) {
            cm->lits[i].pool_rel_off = b->len - cm->anchor_off;
            s370_emit_u32(b, cm->lits[i].hi);
            s370_emit_u32(b, cm->lits[i].lo);
        }
    }
    for (i = 0u; i < cm->lit_count; i++) {
        if (!cm->lits[i].is_dw) {
            cm->lits[i].pool_rel_off = b->len - cm->anchor_off;
            if (cm->lits[i].is_reloc) {
                chunk_record_abs_fix(cm, b->len, cm->lits[i].rel_kind, cm->lits[i].lo);
            }
            s370_emit_u32(b, cm->lits[i].lo);
        }
    }
    (void)pool_start;
    for (i = 0u; i < cm->patch_count; i++) {
        uint32_t disp = cm->lits[cm->patches[i].lit_idx].pool_rel_off;
        patch_rx_disp(b, cm->patches[i].ins_off, 12u, disp);
    }
    cm->lit_count   = 0u;
    cm->lit_bytes   = 0u;
    cm->patch_count = 0u;

    if (emit_skip_and_rebase) {
        uint32_t resume_disp = b->len - cm->anchor_off;
        patch_rx_disp(b, br_off, 12u, resume_disp);
        S370_BALR(b, 12u, 0u);
        cm->anchor_off = b->len;
    }
}

static void chunk_ensure_room(s370_buf *b, s370_chunk_mgr *cm, uint32_t needed_bytes) {
    uint32_t span = (b->len - cm->anchor_off) + cm->lit_bytes + needed_bytes + 32u;
    if (span > 3700u || cm->lit_count >= CHUNK_MAX_LITS - 4u ||
        cm->patch_count >= CHUNK_MAX_PATCHES - 4u) {
        chunk_flush_pool(b, cm, 1);
    }
}

static uint16_t chunk_intern_u32(s370_chunk_mgr *cm, uint32_t val,
                                 uint8_t is_reloc, uint8_t rel_kind) {
    uint32_t i;
    for (i = 0u; i < cm->lit_count; i++) {
        if (!cm->lits[i].is_dw && cm->lits[i].is_reloc == is_reloc &&
            cm->lits[i].rel_kind == rel_kind && cm->lits[i].lo == val) {
            return (uint16_t)i;
        }
    }
    i = cm->lit_count++;
    memset(&cm->lits[i], 0, sizeof(cm->lits[i]));
    cm->lits[i].lo       = val;
    cm->lits[i].is_dw    = 0u;
    cm->lits[i].is_reloc = is_reloc;
    cm->lits[i].rel_kind = rel_kind;
    cm->lit_bytes += 4u;
    return (uint16_t)i;
}

static uint16_t chunk_intern_i64(s370_chunk_mgr *cm, int64_t val) {
    uint64_t u = (uint64_t)val;
    uint32_t hi = (uint32_t)(u >> 32u);
    uint32_t lo = (uint32_t)(u & 0xFFFFFFFFu);
    uint32_t i;
    for (i = 0u; i < cm->lit_count; i++) {
        if (cm->lits[i].is_dw && cm->lits[i].hi == hi && cm->lits[i].lo == lo) {
            return (uint16_t)i;
        }
    }
    i = cm->lit_count++;
    memset(&cm->lits[i], 0, sizeof(cm->lits[i]));
    cm->lits[i].hi    = hi;
    cm->lits[i].lo    = lo;
    cm->lits[i].is_dw = 1u;
    cm->lit_bytes += 8u;
    return (uint16_t)i;
}

/* Load a 32-bit signed immediate into GPR r using strictly base-S/370 ops */
static void emit_load_i32(s370_buf *b, s370_chunk_mgr *cm, unsigned r, int32_t v) {
    if (v == 0) {
        S370_SR(b, r, r);
    } else if (v > 0 && v <= 4095) {
        S370_LA(b, r, 0u, 0u, (unsigned)v);
    } else if (v < 0 && v >= -4095) {
        S370_LA(b, r, 0u, 0u, (unsigned)(-v));
        S370_LCR(b, r, r);
    } else {
        uint16_t li;
        uint32_t off;
        chunk_ensure_room(b, cm, 16u);
        li = chunk_intern_u32(cm, (uint32_t)v, 0u, 0u);
        off = b->len;
        S370_L(b, r, 0u, 12u, 0u);
        cm->patches[cm->patch_count].ins_off = off;
        cm->patches[cm->patch_count].lit_idx = li;
        cm->patch_count++;
    }
}

/* Load a relocated 32-bit address (rodata offset, proc target, or code offset) into r */
static void emit_load_reloc_addr(s370_buf *b, s370_chunk_mgr *cm, unsigned r,
                                 uint8_t rel_kind, uint32_t payload) {
    uint16_t li;
    uint32_t off;
    chunk_ensure_room(b, cm, 16u);
    li = chunk_intern_u32(cm, payload, 1u, rel_kind);
    off = b->len;
    S370_L(b, r, 0u, 12u, 0u);
    cm->patches[cm->patch_count].ins_off = off;
    cm->patches[cm->patch_count].lit_idx = li;
    cm->patch_count++;
}

/* Load a 64-bit signed immediate into GPR pair (r_hi, r_lo) */
static void emit_load_i64_pair(s370_buf *b, s370_chunk_mgr *cm,
                               unsigned r_hi, unsigned r_lo, int64_t v) {
    if (v >= -4095 && v <= 4095) {
        emit_load_i32(b, cm, r_lo, (int32_t)v);
        if (v >= 0) {
            S370_SR(b, r_hi, r_hi);
        } else {
            S370_L(b, r_hi, 0u, 11u, CTX_K_M1);
        }
    } else if (r_lo == r_hi + 1u) {
        uint16_t li;
        uint32_t off;
        chunk_ensure_room(b, cm, 20u);
        li = chunk_intern_i64(cm, v);
        off = b->len;
        S370_LM(b, r_hi, r_lo, 12u, 0u);
        cm->patches[cm->patch_count].ins_off = off;
        cm->patches[cm->patch_count].lit_idx = li;
        cm->patch_count++;
    } else {
        uint64_t u = (uint64_t)v;
        emit_load_i32(b, cm, r_hi, (int32_t)(uint32_t)(u >> 32u));
        emit_load_i32(b, cm, r_lo, (int32_t)(uint32_t)(u & 0xFFFFFFFFu));
    }
}

/* Emit R13-relative LA/L/ST handling frame offsets >= 4096 gracefully via scratch reg */
static void emit_frame_addr(s370_buf *b, s370_chunk_mgr *cm, unsigned r_dst, uint32_t off) {
    if (off <= 4095u) {
        S370_LA(b, r_dst, 0u, 13u, off);
    } else {
        emit_load_i32(b, cm, r_dst, (int32_t)off);
        S370_AR(b, r_dst, 13u);
    }
}

static void emit_frame_load32(s370_buf *b, s370_chunk_mgr *cm, unsigned r_dst,
                              uint32_t off, unsigned r_tmp) {
    if (off <= 4095u) {
        S370_L(b, r_dst, 0u, 13u, off);
    } else {
        emit_load_i32(b, cm, r_tmp, (int32_t)off);
        S370_L(b, r_dst, r_tmp, 13u, 0u);
    }
}

static void emit_frame_store32(s370_buf *b, s370_chunk_mgr *cm, unsigned r_src,
                               uint32_t off, unsigned r_tmp) {
    if (off <= 4095u) {
        S370_ST(b, r_src, 0u, 13u, off);
    } else {
        emit_load_i32(b, cm, r_tmp, (int32_t)off);
        S370_ST(b, r_src, r_tmp, 13u, 0u);
    }
}

/* Invoke micro-runtime helper slot at ctx_fn_off(R11): L R15, off(R11); BALR R14, R15 */
static void emit_call_rt(s370_buf *b, unsigned ctx_fn_off) {
    S370_L(b, 15u, 0u, 11u, ctx_fn_off);
    S370_BALR(b, 14u, 15u);
}

/* =========================================================================
 * Self-Contained CMS24 System/370 Micro-Runtime Emitter
 * ========================================================================= */
typedef struct cms370_rt_offs {
    uint32_t entry_off;
    uint32_t startup_ins_end;
    uint32_t rt_funcs_start;
    uint32_t fn_alloc;
    uint32_t fn_say_val;
    uint32_t fn_say_cstr;
    uint32_t fn_flush_line;
    uint32_t fn_get_i64;
    uint32_t fn_set_i64;
    uint32_t fn_load_str;
    uint32_t fn_copy_val;
    uint32_t fn_concat;
    uint32_t fn_strcmp;
    uint32_t fn_val_to_str;
    uint32_t fn_substr;
    uint32_t fn_strpos;
    uint32_t fn_strcase;
    uint32_t fn_bcd_from_str;
    uint32_t fn_bcd_from_val;
    uint32_t fn_bcd_op;
    uint32_t fn_bcd_to_i64;
    uint32_t fn_i64_mul;
    uint32_t fn_i64_divmod;
    uint32_t fn_obj_attrs;
    uint32_t fn_obj_sel;
    uint32_t fn_panic;
    uint32_t patch_ctx_addr;
    uint32_t patch_stack_base;
    uint32_t patch_stack_lim;
    uint32_t patch_heap_base;
    uint32_t patch_heap_lim;
    uint32_t patch_globals_base;
    uint32_t patch_main_proc;
} cms370_rt_offs;

/* Emit local branch patch helpers for compact micro-runtime subroutines
 * (every subroutine is < 600 bytes with its own BALR R12,0 base) */
static uint32_t rt_br_placeholder(s370_buf *b, unsigned mask) {
    uint32_t off = b->len;
    S370_BC(b, mask, 0u, 12u, 0u);
    return off;
}

static void rt_patch_here(s370_buf *b, uint32_t br_off, uint32_t r12_anchor) {
    patch_rx_disp(b, br_off, 12u, b->len - r12_anchor);
}

static void emit_cms370_micro_runtime(s370_buf *b, s370_chunk_mgr *cm,
                                      const rxnano_forge_unit *unit,
                                      uint32_t total_globals,
                                      cms370_rt_offs *ro) {
    uint32_t base12, p1, p2, p3, p4, p5, p6, loop_top;
    uint32_t ex_mvc_off, ex_clc_off, ex_tr_off;
    uint32_t m;

    memset(ro, 0, sizeof(*ro));
    ro->entry_off = b->len; /* 0x00000000 -> 0x00020000 */

    /* ---------------------------------------------------------------------
     * 0. CMS24 Entry Point (0x00020000):
     *    STM R14,R12,12(R13), establish R11 = &ctx, initialize stack/heap,
     *    run module initializers, invoke main_proc, flush TYPLIN, return R15.
     * --------------------------------------------------------------------- */
    S370_STM(b, 14u, 12u, 13u, 12u);
    S370_BALR(b, 12u, 0u);
    base12 = b->len;

    p1 = b->len; S370_L(b, 11u, 0u, 12u, 0u); /* R11 = ctx_abs_addr */
    S370_ST(b, 13u, 0u, 11u, CTX_SAVED_CMS_R13);

    p2 = b->len; S370_L(b, 2u, 0u, 12u, 0u);  /* stack_base */
    S370_ST(b, 2u, 0u, 11u, CTX_STACK_CUR);
    p3 = b->len; S370_L(b, 3u, 0u, 12u, 0u);  /* stack_lim */
    S370_ST(b, 3u, 0u, 11u, CTX_STACK_LIM);
    p4 = b->len; S370_L(b, 4u, 0u, 12u, 0u);  /* heap_base */
    S370_ST(b, 4u, 0u, 11u, CTX_HEAP_CUR);
    p5 = b->len; S370_L(b, 5u, 0u, 12u, 0u);  /* heap_lim */
    S370_ST(b, 5u, 0u, 11u, CTX_HEAP_LIM);
    p6 = b->len; S370_L(b, 6u, 0u, 12u, 0u);  /* globals_base */
    S370_ST(b, 6u, 0u, 11u, CTX_MOD_GLOBALS_PTR);

    /* Default NUMERIC DIGITS 18, line_len = 0 */
    S370_LA(b, 0u, 0u, 0u, 18u);
    S370_ST(b, 0u, 0u, 11u, CTX_RT_DIGITS);
    S370_SR(b, 0u, 0u);
    S370_ST(b, 0u, 0u, 11u, CTX_LINE_LEN);

    /* Zero module globals (total_globals * 16 bytes) */
    if (total_globals > 0u) {
        uint32_t gbytes = total_globals * CVAL_BYTES;
        uint32_t lp_g, br_g;
        S370_LR(b, 7u, 6u);
        S370_LA(b, 8u, 0u, 0u, (gbytes <= 4095u) ? gbytes : 4095u);
        if (gbytes > 4095u) {
            /* Multiply total_globals by 16 via SLL 4 */
            S370_LA(b, 8u, 0u, 0u, total_globals <= 4095u ? total_globals : 256u);
            S370_SLL(b, 8u, 0u, 4u);
        }
        lp_g = b->len;
        S370_LTR(b, 8u, 8u);
        br_g = rt_br_placeholder(b, CC_LE);
        S370_XC(b, 15u, 7u, 0u, 7u, 0u);
        S370_LA(b, 7u, 0u, 7u, 16u);
        S370_LA(b, 0u, 0u, 0u, 16u);
        S370_SR(b, 8u, 0u);
        S370_BC(b, CC_ALWAYS, 0u, 12u, lp_g - base12);
        rt_patch_here(b, br_g, base12);
    }

    /* Setup bootstrap caller 72-byte save frame at stack_base so R13 is always valid */
    S370_LR(b, 13u, 2u);
    S370_LA(b, 2u, 0u, 2u, 96u);
    S370_ST(b, 2u, 0u, 11u, CTX_STACK_CUR);

    /* Run compiled module initializers if present */
    for (m = 0u; m < unit->module_count; m++) {
        uint16_t ipid = unit->modules[m].init_proc_id;
        if (ipid != 0xFFFFu && ipid < unit->total_proc_count &&
            unit->compiled_desc_idx && unit->compiled_desc_idx[ipid] >= 0) {
            uint32_t br_skip, lit_p, l_ins;
            S370_SR(b, 0u, 0u); /* argc = 0, ret_cell = NULL */
            S370_L(b, 1u, 0u, 11u, CTX_STACK_CUR);
            S370_ST(b, 0u, 0u, 1u, FRAME_OFF_RET_CELL);
            S370_SR(b, 1u, 1u); /* argv = NULL */
            l_ins = b->len;
            S370_L(b, 15u, 0u, 12u, 0u);
            S370_BALR(b, 14u, 15u);
            br_skip = rt_br_placeholder(b, CC_ALWAYS);
            s370_align_code4(b);
            lit_p = b->len;
            chunk_record_abs_fix(cm, lit_p, 2u, ipid);
            s370_emit_u32(b, 0u);
            patch_rx_disp(b, l_ins, 12u, lit_p - base12);
            rt_patch_here(b, br_skip, base12);
        }
    }

    /* Call main_proc(argc=0, argv=NULL, ret_cell=NULL) */
    S370_SR(b, 0u, 0u);
    S370_L(b, 1u, 0u, 11u, CTX_STACK_CUR);
    S370_ST(b, 0u, 0u, 1u, FRAME_OFF_RET_CELL);
    S370_SR(b, 1u, 1u);
    {
        uint32_t l_main = b->len;
        S370_L(b, 15u, 0u, 12u, 0u);
        S370_BALR(b, 14u, 15u);
        /* Save main return code (low 32 bits in R1) into R9 */
        S370_LR(b, 9u, 1u);
        /* Flush any partial SAYX output */
        emit_call_rt(b, CTX_FN_FLUSH_LINE);
        /* Restore CMS caller R13 and return RC in R15 */
        S370_L(b, 13u, 0u, 11u, CTX_SAVED_CMS_R13);
        S370_LR(b, 15u, 9u);
        S370_L(b, 14u, 0u, 13u, 12u);
        S370_LM(b, 0u, 12u, 13u, 20u);
        S370_BR(b, 14u);
        ro->startup_ins_end = b->len;

        s370_align_code4(b);
        ro->patch_ctx_addr     = b->len; patch_rx_disp(b, p1, 12u, b->len - base12); s370_emit_u32(b, 0u);
        ro->patch_stack_base   = b->len; patch_rx_disp(b, p2, 12u, b->len - base12); s370_emit_u32(b, 0u);
        ro->patch_stack_lim    = b->len; patch_rx_disp(b, p3, 12u, b->len - base12); s370_emit_u32(b, 0u);
        ro->patch_heap_base    = b->len; patch_rx_disp(b, p4, 12u, b->len - base12); s370_emit_u32(b, 0u);
        ro->patch_heap_lim     = b->len; patch_rx_disp(b, p5, 12u, b->len - base12); s370_emit_u32(b, 0u);
        ro->patch_globals_base = b->len; patch_rx_disp(b, p6, 12u, b->len - base12); s370_emit_u32(b, 0u);
        ro->patch_main_proc    = b->len; patch_rx_disp(b, l_main, 12u, b->len - base12);
        chunk_record_abs_fix(cm, b->len, 2u, unit->main_proc_id);
        s370_emit_u32(b, 0u);
    }

    /* ---------------------------------------------------------------------
     * 1. rt_flush_line: Flush CTX_LINE_BUF[0..CTX_LINE_LEN-1] via SVC 202 TYPLIN
     *    Preserves R2..R14 via CTX_SAVE_FLUSH (Level 0).
     * --------------------------------------------------------------------- */
    s370_align_code4(b);
    ro->rt_funcs_start = b->len;
    ro->fn_flush_line = b->len;
    S370_STM(b, 2u, 14u, 11u, CTX_SAVE_FLUSH);
    S370_BALR(b, 12u, 0u);
    base12 = b->len;

    S370_L(b, 2u, 0u, 11u, CTX_LINE_LEN);
    S370_LTR(b, 2u, 2u);
    p1 = rt_br_placeholder(b, CC_LE); /* empty -> done */

    /* Clamp to 130 bytes max per TYPLIN line */
    S370_C(b, 2u, 0u, 11u, CTX_K_130);
    p2 = rt_br_placeholder(b, CC_LE);
    S370_L(b, 2u, 0u, 11u, CTX_K_130);
    rt_patch_here(b, p2, base12);

    /* Copy ASCII line to CTX_EBCDIC_BUF and translate in-place via EX + TR */
    S370_LA(b, 3u, 0u, 11u, CTX_EBCDIC_BUF);
    S370_LA(b, 4u, 0u, 11u, CTX_LINE_BUF);
    S370_LR(b, 1u, 2u);
    S370_BCTR(b, 1u, 0u);
    p3 = b->len; S370_EX(b, 1u, 0u, 12u, 0u); /* EX MVC */
    p4 = b->len; S370_EX(b, 1u, 0u, 12u, 0u); /* EX TR */

    /* Build 16-byte SVC 202 TYPLIN PLIST:
     *   +0..7  : "TYPLIN  " (EBCDIC)
     *   +8..11 : 0x01000000 | &CTX_EBCDIC_BUF
     *   +12..15: 0xC2800000 | len */
    S370_MVC(b, 7u, 11u, CTX_SVC_PLIST, 11u, CTX_K_TYPLIN_CMD);
    S370_LR(b, 5u, 3u);
    S370_O(b, 5u, 0u, 11u, CTX_K_TYPLIN_HI);
    S370_ST(b, 5u, 0u, 11u, CTX_SVC_PLIST + 8u);
    S370_LR(b, 6u, 2u);
    S370_O(b, 6u, 0u, 11u, CTX_K_TYPLIN_FLG);
    S370_ST(b, 6u, 0u, 11u, CTX_SVC_PLIST + 12u);

    /* Zero 72-byte SVC save area, R13 = &CTX_SVC_SAVE, R1 = &CTX_SVC_PLIST */
    S370_XC(b, 71u, 11u, CTX_SVC_SAVE, 11u, CTX_SVC_SAVE);
    S370_LA(b, 13u, 0u, 11u, CTX_SVC_SAVE);
    S370_LA(b, 1u, 0u, 11u, CTX_SVC_PLIST);

    /* Align inline 4-byte error-return fullword right after 2-byte SVC 202! */
    s370_align_code4(b);
    S370_NOPR(b);           /* +0..1 (mod 4 == 0) */
    S370_SVC(b, 202u);      /* +2..3 (mod 4 == 2) -> following fullword is mod 4 == 0! */
    chunk_record_abs_fix(cm, b->len, 3u, b->len + 4u);
    s370_emit_u32(b, 0u);   /* +4..7 inline error-return address = next instruction! */

    /* Clear CTX_LINE_LEN = 0 */
    S370_SR(b, 0u, 0u);
    S370_ST(b, 0u, 0u, 11u, CTX_LINE_LEN);

    rt_patch_here(b, p1, base12);
    S370_LM(b, 2u, 14u, 11u, CTX_SAVE_FLUSH);
    S370_BR(b, 14u);

    /* Templates for EX MVC and EX TR */
    s370_align_code4(b);
    ex_mvc_off = b->len;
    S370_MVC(b, 0u, 3u, 0u, 4u, 0u);
    patch_rx_disp(b, p3, 12u, ex_mvc_off - base12);
    ex_tr_off = b->len;
    S370_TR(b, 0u, 3u, 0u, 11u, CTX_TR_TABLE);
    patch_rx_disp(b, p4, 12u, ex_tr_off - base12);

    /* ---------------------------------------------------------------------
     * 2. rt_say_cstr: R1 = ASCII ptr, R0 = (byte_len << 1) | append_newline
     *    Streams bytes into CTX_LINE_BUF, flushing on '\n' (0x0A) or 130 cols.
     * --------------------------------------------------------------------- */
    s370_align_code4(b);
    ro->fn_say_cstr = b->len;
    S370_STM(b, 2u, 14u, 11u, CTX_SAVE_LEAF);
    S370_BALR(b, 12u, 0u);
    base12 = b->len;

    S370_LR(b, 2u, 1u); /* R2 = ptr */
    S370_LR(b, 3u, 0u);
    S370_LA(b, 6u, 0u, 0u, 1u);
    S370_NR(b, 6u, 3u); /* R6 = want_newline (0 or 1) */
    S370_SRL(b, 3u, 0u, 1u); /* R3 = byte_len */

    loop_top = b->len;
    S370_LTR(b, 3u, 3u);
    p1 = rt_br_placeholder(b, CC_LE);

    S370_SR(b, 4u, 4u);
    S370_IC(b, 4u, 0u, 2u, 0u); /* R4 = *ptr */
    S370_LA(b, 2u, 0u, 2u, 1u);
    S370_BCTR(b, 3u, 0u);

    /* Ignore CR (0x0D); flush on LF (0x0A) */
    S370_LA(b, 0u, 0u, 0u, 0x0Du);
    S370_CR(b, 4u, 0u);
    S370_BC(b, CC_EQ, 0u, 12u, loop_top - base12);

    S370_LA(b, 0u, 0u, 0u, 0x0Au);
    S370_CR(b, 4u, 0u);
    p2 = rt_br_placeholder(b, CC_NE);
    /* Force flush even on empty blank line by emitting 1 space if line_len == 0 */
    S370_L(b, 5u, 0u, 11u, CTX_LINE_LEN);
    S370_LTR(b, 5u, 5u);
    p3 = rt_br_placeholder(b, CC_GT);
    S370_MVI(b, 0x20u, 11u, CTX_LINE_BUF);
    S370_LA(b, 5u, 0u, 0u, 1u);
    S370_ST(b, 5u, 0u, 11u, CTX_LINE_LEN);
    rt_patch_here(b, p3, base12);
    emit_call_rt(b, CTX_FN_FLUSH_LINE);
    S370_BC(b, CC_ALWAYS, 0u, 12u, loop_top - base12);

    rt_patch_here(b, p2, base12);
    S370_L(b, 5u, 0u, 11u, CTX_LINE_LEN);
    S370_LA(b, 7u, 5u, 11u, CTX_LINE_BUF);
    S370_STC(b, 4u, 0u, 7u, 0u);
    S370_LA(b, 5u, 0u, 5u, 1u);
    S370_ST(b, 5u, 0u, 11u, CTX_LINE_LEN);
    S370_C(b, 5u, 0u, 11u, CTX_K_130);
    p4 = rt_br_placeholder(b, CC_LT);
    emit_call_rt(b, CTX_FN_FLUSH_LINE);
    rt_patch_here(b, p4, base12);
    S370_BC(b, CC_ALWAYS, 0u, 12u, loop_top - base12);

    rt_patch_here(b, p1, base12);
    S370_LTR(b, 6u, 6u);
    p5 = rt_br_placeholder(b, CC_EQ);
    S370_L(b, 5u, 0u, 11u, CTX_LINE_LEN);
    S370_LTR(b, 5u, 5u);
    p6 = rt_br_placeholder(b, CC_GT);
    S370_MVI(b, 0x20u, 11u, CTX_LINE_BUF);
    S370_LA(b, 5u, 0u, 0u, 1u);
    S370_ST(b, 5u, 0u, 11u, CTX_LINE_LEN);
    rt_patch_here(b, p6, base12);
    emit_call_rt(b, CTX_FN_FLUSH_LINE);
    rt_patch_here(b, p5, base12);

    S370_LM(b, 2u, 14u, 11u, CTX_SAVE_LEAF);
    S370_BR(b, 14u);

    /* ---------------------------------------------------------------------
     * 3. rt_panic: R0 = signal code -> prints "PANIC: SIGNAL nn" & exits CMS
     * --------------------------------------------------------------------- */
    s370_align_code4(b);
    ro->fn_panic = b->len;
    S370_BALR(b, 12u, 0u);
    base12 = b->len;
    S370_LR(b, 8u, 0u);
    S370_LTR(b, 8u, 8u);
    p1 = rt_br_placeholder(b, CC_GT);
    S370_LA(b, 8u, 0u, 0u, RXSIGNAL_FAILURE);
    rt_patch_here(b, p1, base12);
    S370_MVC(b, 13u, 11u, CTX_LINE_BUF, 11u, CTX_K_PANIC_MSG);
    S370_CVD(b, 8u, 0u, 11u, CTX_CVD_DW);
    S370_UNPK(b, 2u, 1u, 11u, CTX_LINE_BUF + 14u, 11u, CTX_CVD_DW + 6u);
    S370_OI(b, 0xF0u, 11u, CTX_LINE_BUF + 16u);
    /* Convert EBCDIC zoned digits F0..F9 to ASCII 30..39 for rt_flush_line */
    S370_NI(b, 0x0Fu, 11u, CTX_LINE_BUF + 14u);
    S370_OI(b, 0x30u, 11u, CTX_LINE_BUF + 14u);
    S370_NI(b, 0x0Fu, 11u, CTX_LINE_BUF + 15u);
    S370_OI(b, 0x30u, 11u, CTX_LINE_BUF + 15u);
    S370_NI(b, 0x0Fu, 11u, CTX_LINE_BUF + 16u);
    S370_OI(b, 0x30u, 11u, CTX_LINE_BUF + 16u);
    S370_LA(b, 0u, 0u, 0u, 17u);
    S370_ST(b, 0u, 0u, 11u, CTX_LINE_LEN);
    emit_call_rt(b, CTX_FN_FLUSH_LINE);
    S370_L(b, 13u, 0u, 11u, CTX_SAVED_CMS_R13);
    S370_LR(b, 15u, 8u);
    S370_L(b, 14u, 0u, 13u, 12u);
    S370_LM(b, 0u, 12u, 13u, 20u);
    S370_BR(b, 14u);

    /* ---------------------------------------------------------------------
     * 4. rt_alloc: R1 = requested bytes -> R1 = 8-byte aligned zeroed pointer
     * --------------------------------------------------------------------- */
    s370_align_code4(b);
    ro->fn_alloc = b->len;
    S370_STM(b, 2u, 14u, 11u, CTX_SAVE_LEAF);
    S370_BALR(b, 12u, 0u);
    base12 = b->len;
    S370_LTR(b, 2u, 1u);
    p1 = rt_br_placeholder(b, CC_GT);
    S370_LA(b, 2u, 0u, 0u, 8u);
    rt_patch_here(b, p1, base12);
    /* Align size up to 8 bytes: (R2 + 7) & ~7 */
    S370_LA(b, 2u, 0u, 2u, 7u);
    S370_LA(b, 3u, 0u, 0u, 7u);
    S370_LCR(b, 3u, 3u);
    S370_BCTR(b, 3u, 0u); /* R3 = -8 = 0xFFFFFFF8 */
    S370_NR(b, 2u, 3u);

    S370_L(b, 4u, 0u, 11u, CTX_HEAP_CUR);
    S370_LR(b, 5u, 4u);
    S370_AR(b, 5u, 2u);
    S370_CL(b, 5u, 0u, 11u, CTX_HEAP_LIM);
    p2 = rt_br_placeholder(b, CC_LE);
    S370_LA(b, 0u, 0u, 0u, RXSIGNAL_FAILURE);
    emit_call_rt(b, CTX_FN_PANIC);
    rt_patch_here(b, p2, base12);
    S370_ST(b, 5u, 0u, 11u, CTX_HEAP_CUR);
    S370_LR(b, 1u, 4u);
    S370_LM(b, 2u, 14u, 11u, CTX_SAVE_LEAF);
    S370_BR(b, 14u);

    /* ---------------------------------------------------------------------
     * 5. rt_set_i64: R1 = cms_val*, value in CTX_TMP_I64_{HI,LO}
     * --------------------------------------------------------------------- */
    s370_align_code4(b);
    ro->fn_set_i64 = b->len;
    S370_LTR(b, 1u, 1u);
    S370_BCR(b, CC_EQ, 14u);
    S370_MVI(b, CKIND_INT64, 1u, CVAL_OFF_KIND);
    S370_MVI(b, 0u, 1u, CVAL_OFF_SCALE);
    S370_MVC(b, 7u, 1u, CVAL_OFF_W0, 11u, CTX_TMP_I64_HI);
    S370_BR(b, 14u);

    /* ---------------------------------------------------------------------
     * 6. rt_load_str: R1 = cms_val*, CTX_ARG_PTR, CTX_ARG_LEN
     * --------------------------------------------------------------------- */
    s370_align_code4(b);
    ro->fn_load_str = b->len;
    S370_LTR(b, 1u, 1u);
    S370_BCR(b, CC_EQ, 14u);
    S370_MVI(b, CKIND_STR, 1u, CVAL_OFF_KIND);
    S370_MVI(b, 0u, 1u, CVAL_OFF_SCALE);
    S370_L(b, 0u, 0u, 11u, CTX_ARG_LEN);
    S370_STH(b, 0u, 0u, 1u, CVAL_OFF_LEN);
    S370_ST(b, 0u, 0u, 1u, CVAL_OFF_W1);
    S370_L(b, 0u, 0u, 11u, CTX_ARG_PTR);
    S370_ST(b, 0u, 0u, 1u, CVAL_OFF_W0);
    S370_BR(b, 14u);

    /* ---------------------------------------------------------------------
     * 7. rt_copy_val: R1 = dst cms_val*, R0 = src cms_val*
     *    Deep-copies BCD16 (16 B) so mutating dst never aliases src BCD!
     * --------------------------------------------------------------------- */
    s370_align_code4(b);
    ro->fn_copy_val = b->len;
    S370_STM(b, 2u, 14u, 11u, CTX_SAVE_L1);
    S370_BALR(b, 12u, 0u);
    base12 = b->len;
    S370_LTR(b, 2u, 1u);
    p1 = rt_br_placeholder(b, CC_EQ);
    S370_LTR(b, 3u, 0u);
    p2 = rt_br_placeholder(b, CC_EQ);
    S370_CR(b, 2u, 3u);
    p3 = rt_br_placeholder(b, CC_EQ);
    S370_MVC(b, 15u, 2u, 0u, 3u, 0u);
    S370_CLI(b, CKIND_BCD16, 3u, CVAL_OFF_KIND);
    p4 = rt_br_placeholder(b, CC_NE);
    S370_LA(b, 1u, 0u, 0u, 16u);
    emit_call_rt(b, CTX_FN_ALLOC);
    S370_L(b, 4u, 0u, 3u, CVAL_OFF_W0);
    S370_MVC(b, 15u, 1u, 0u, 4u, 0u);
    S370_ST(b, 1u, 0u, 2u, CVAL_OFF_W0);
    rt_patch_here(b, p4, base12);
    rt_patch_here(b, p3, base12);
    rt_patch_here(b, p2, base12);
    rt_patch_here(b, p1, base12);
    S370_LM(b, 2u, 14u, 11u, CTX_SAVE_L1);
    S370_BR(b, 14u);

    /* ---------------------------------------------------------------------
     * 8. rt_get_i64: R1 = cms_val* -> (R0, R1) = signed 64-bit integer
     *    Handles CKIND_INT64 fast, CKIND_BCD16 via CVB, CKIND_STR via ASCII parse.
     * --------------------------------------------------------------------- */
    s370_align_code4(b);
    ro->fn_get_i64 = b->len;
    S370_STM(b, 2u, 14u, 11u, CTX_SAVE_L1);
    S370_BALR(b, 12u, 0u);
    base12 = b->len;
    S370_LTR(b, 2u, 1u);
    p1 = rt_br_placeholder(b, CC_NE);
    S370_SR(b, 0u, 0u);
    S370_SR(b, 1u, 1u);
    p2 = rt_br_placeholder(b, CC_ALWAYS);

    rt_patch_here(b, p1, base12);
    S370_CLI(b, CKIND_INT64, 2u, CVAL_OFF_KIND);
    p3 = rt_br_placeholder(b, CC_NE);
    S370_LM(b, 0u, 1u, 2u, CVAL_OFF_W0);
    p4 = rt_br_placeholder(b, CC_ALWAYS);

    rt_patch_here(b, p3, base12);
    S370_CLI(b, CKIND_BCD16, 2u, CVAL_OFF_KIND);
    p5 = rt_br_placeholder(b, CC_NE);
    S370_LR(b, 9u, 14u);
    S370_LR(b, 1u, 2u);
    emit_call_rt(b, CTX_FN_BCD_TO_I64);
    S370_LR(b, 14u, 9u);
    p6 = rt_br_placeholder(b, CC_ALWAYS);

    /* CKIND_STR -> parse optional whitespace, +/-, decimal digits (32-bit fast) */
    rt_patch_here(b, p5, base12);
    S370_CLI(b, CKIND_STR, 2u, CVAL_OFF_KIND);
    {
        uint32_t br_zero = rt_br_placeholder(b, CC_NE);
        uint32_t ws_lp, ws_done, sign_done, dig_lp, dig_done, neg_done, end_ok;
        S370_LH(b, 3u, 0u, 2u, CVAL_OFF_LEN);
        S370_L(b, 4u, 0u, 2u, CVAL_OFF_W0);
        S370_SR(b, 5u, 5u); /* acc = 0 */
        S370_SR(b, 6u, 6u); /* neg = 0 */
        ws_lp = b->len;
        S370_LTR(b, 3u, 3u);
        ws_done = rt_br_placeholder(b, CC_LE);
        S370_CLI(b, 0x20u, 4u, 0u);
        {
            uint32_t nws = rt_br_placeholder(b, CC_NE);
            S370_LA(b, 4u, 0u, 4u, 1u);
            S370_BCTR(b, 3u, 0u);
            S370_BC(b, CC_ALWAYS, 0u, 12u, ws_lp - base12);
            rt_patch_here(b, nws, base12);
        }
        S370_CLI(b, '-', 4u, 0u);
        {
            uint32_t not_m = rt_br_placeholder(b, CC_NE);
            S370_LA(b, 6u, 0u, 0u, 1u);
            S370_LA(b, 4u, 0u, 4u, 1u);
            S370_BCTR(b, 3u, 0u);
            sign_done = rt_br_placeholder(b, CC_ALWAYS);
            rt_patch_here(b, not_m, base12);
        }
        S370_CLI(b, '+', 4u, 0u);
        {
            uint32_t not_p = rt_br_placeholder(b, CC_NE);
            S370_LA(b, 4u, 0u, 4u, 1u);
            S370_BCTR(b, 3u, 0u);
            rt_patch_here(b, not_p, base12);
        }
        rt_patch_here(b, sign_done, base12);
        dig_lp = b->len;
        S370_LTR(b, 3u, 3u);
        dig_done = rt_br_placeholder(b, CC_LE);
        S370_SR(b, 7u, 7u);
        S370_IC(b, 7u, 0u, 4u, 0u);
        S370_LA(b, 8u, 0u, 0u, '0');
        S370_SR(b, 7u, 8u);
        {
            uint32_t b1 = rt_br_placeholder(b, CC_LT);
            uint32_t b2;
            S370_LA(b, 8u, 0u, 0u, 9u);
            S370_CR(b, 7u, 8u);
            b2 = rt_br_placeholder(b, CC_GT);
            /* acc = acc * 10 + d  -> (acc << 3) + (acc << 1) + d */
            S370_LR(b, 8u, 5u);
            S370_SLL(b, 5u, 0u, 3u);
            S370_SLL(b, 8u, 0u, 1u);
            S370_AR(b, 5u, 8u);
            S370_AR(b, 5u, 7u);
            S370_LA(b, 4u, 0u, 4u, 1u);
            S370_BCTR(b, 3u, 0u);
            S370_BC(b, CC_ALWAYS, 0u, 12u, dig_lp - base12);
            rt_patch_here(b, b1, base12);
            rt_patch_here(b, b2, base12);
        }
        rt_patch_here(b, dig_done, base12);
        rt_patch_here(b, ws_done, base12);
        S370_LTR(b, 6u, 6u);
        neg_done = rt_br_placeholder(b, CC_EQ);
        S370_LCR(b, 5u, 5u);
        rt_patch_here(b, neg_done, base12);
        S370_LR(b, 0u, 5u);
        S370_SRA(b, 0u, 0u, 31u);
        S370_LR(b, 1u, 5u);
        end_ok = rt_br_placeholder(b, CC_ALWAYS);

        rt_patch_here(b, br_zero, base12);
        S370_SR(b, 0u, 0u);
        S370_SR(b, 1u, 1u);
        rt_patch_here(b, end_ok, base12);
    }

    rt_patch_here(b, p2, base12);
    rt_patch_here(b, p4, base12);
    rt_patch_here(b, p6, base12);
    S370_LM(b, 2u, 14u, 11u, CTX_SAVE_L1);
    S370_BR(b, 14u);

    /* ---------------------------------------------------------------------
     * 9. rt_val_to_str: R1 = cms_val* -> converts INT64 or BCD16 to CKIND_STR
     *    Uses S/370 hardware CVD + UNPK + OI for 32-bit ints, exact 64-bit
     *    divmod-10 for >32-bit ints, & BCD nibble unpack for 31-digit BCD16!
     * --------------------------------------------------------------------- */
    s370_align_code4(b);
    ro->fn_val_to_str = b->len;
    S370_STM(b, 2u, 14u, 11u, CTX_SAVE_L1);
    S370_BALR(b, 12u, 0u);
    base12 = b->len;
    S370_LTR(b, 2u, 1u);
    p1 = rt_br_placeholder(b, CC_EQ);
    S370_CLI(b, CKIND_STR, 2u, CVAL_OFF_KIND);
    p2 = rt_br_placeholder(b, CC_EQ);

    S370_CLI(b, CKIND_INT64, 2u, CVAL_OFF_KIND);
    p3 = rt_br_placeholder(b, CC_NE);
    {
        uint32_t is_pos, use_64_hi, use_64_lo, strip_lp, strip_done, copy_out;
        uint32_t i32_done, dig_outer, bit_lp, msb0, lt10, cp64_lp;
        S370_LM(b, 4u, 5u, 2u, CVAL_OFF_W0); /* (R4,R5) = signed 64-bit int */
        S370_LA(b, 8u, 0u, 11u, CTX_FMT_BUF);
        S370_SR(b, 9u, 9u); /* out_len = 0 */
        S370_LTR(b, 4u, 4u);
        is_pos = rt_br_placeholder(b, CC_GE);
        S370_MVI(b, '-', 8u, 0u);
        S370_LA(b, 8u, 0u, 8u, 1u);
        S370_LA(b, 9u, 0u, 0u, 1u);
        /* Unsigned 64-bit negate: ~(R4,R5) + 1 (exact even for INT64_MIN!) */
        S370_X(b, 4u, 0u, 11u, CTX_K_M1);
        S370_X(b, 5u, 0u, 11u, CTX_K_M1);
        S370_AL(b, 5u, 0u, 11u, CTX_K_ONE);
        {
            uint32_t nc = rt_br_placeholder(b, CC_ALR_NO_CARRY);
            S370_A(b, 4u, 0u, 11u, CTX_K_ONE);
            rt_patch_here(b, nc, base12);
        }
        rt_patch_here(b, is_pos, base12);

        /* Fast hardware CVD + UNPK when magnitude fits in 0..2147483647 */
        S370_LTR(b, 4u, 4u);
        use_64_hi = rt_br_placeholder(b, CC_NE);
        S370_LTR(b, 3u, 5u);
        use_64_lo = rt_br_placeholder(b, CC_LT);

        S370_CVD(b, 3u, 0u, 11u, CTX_CVD_DW);
        S370_UNPK(b, 14u, 7u, 11u, CTX_UNPK_BUF, 11u, CTX_CVD_DW);
        S370_OI(b, 0xF0u, 11u, CTX_UNPK_BUF + 14u);
        /* Strip leading '0' (0xF0) across first 14 digits */
        S370_LA(b, 4u, 0u, 11u, CTX_UNPK_BUF);
        S370_LA(b, 5u, 0u, 0u, 14u);
        strip_lp = b->len;
        S370_CLI(b, 0xF0u, 4u, 0u);
        strip_done = rt_br_placeholder(b, CC_NE);
        S370_LA(b, 4u, 0u, 4u, 1u);
        S370_BCT(b, 5u, 0u, 12u, strip_lp - base12);
        rt_patch_here(b, strip_done, base12);
        S370_LA(b, 5u, 0u, 5u, 1u); /* remaining digit count (1..15) */
        copy_out = b->len;
        S370_SR(b, 6u, 6u);
        S370_IC(b, 6u, 0u, 4u, 0u);
        S370_LA(b, 7u, 0u, 0u, 0x0Fu);
        S370_NR(b, 6u, 7u);
        S370_LA(b, 6u, 0u, 6u, 0x30u); /* ASCII '0'..'9' */
        S370_STC(b, 6u, 0u, 8u, 0u);
        S370_LA(b, 4u, 0u, 4u, 1u);
        S370_LA(b, 8u, 0u, 8u, 1u);
        S370_LA(b, 9u, 0u, 9u, 1u);
        S370_BCT(b, 5u, 0u, 12u, copy_out - base12);
        i32_done = rt_br_placeholder(b, CC_ALWAYS);

        /* Full 64-bit unsigned magnitude (R4,R5) >= 2^31 -> exact divmod 10 */
        rt_patch_here(b, use_64_hi, base12);
        rt_patch_here(b, use_64_lo, base12);
        S370_LA(b, 3u, 0u, 11u, CTX_UNPK_BUF + 31u);
        S370_SR(b, 10u, 10u);
        dig_outer = b->len;
        S370_SR(b, 6u, 6u);
        S370_LA(b, 7u, 0u, 0u, 64u);
        bit_lp = b->len;
        S370_SLL(b, 6u, 0u, 1u);
        S370_LTR(b, 4u, 4u);
        msb0 = rt_br_placeholder(b, CC_GE);
        S370_LA(b, 6u, 0u, 6u, 1u);
        rt_patch_here(b, msb0, base12);
        S370_SLDL(b, 4u, 0u, 1u);
        S370_LA(b, 0u, 0u, 0u, 10u);
        S370_CR(b, 6u, 0u);
        lt10 = rt_br_placeholder(b, CC_LT);
        S370_SR(b, 6u, 0u);
        S370_O(b, 5u, 0u, 11u, CTX_K_ONE);
        rt_patch_here(b, lt10, base12);
        S370_BCT(b, 7u, 0u, 12u, bit_lp - base12);

        S370_BCTR(b, 3u, 0u);
        S370_LA(b, 6u, 0u, 6u, 0x30u);
        S370_STC(b, 6u, 0u, 3u, 0u);
        S370_LA(b, 10u, 0u, 10u, 1u);
        S370_LR(b, 0u, 4u);
        S370_OR(b, 0u, 5u);
        S370_BC(b, CC_NE, 0u, 12u, dig_outer - base12);

        cp64_lp = b->len;
        S370_MVC(b, 0u, 8u, 0u, 3u, 0u);
        S370_LA(b, 3u, 0u, 3u, 1u);
        S370_LA(b, 8u, 0u, 8u, 1u);
        S370_LA(b, 9u, 0u, 9u, 1u);
        S370_BCT(b, 10u, 0u, 12u, cp64_lp - base12);

        rt_patch_here(b, i32_done, base12);
        /* Allocate heap string copy of CTX_FMT_BUF[0..R9-1] */
        S370_LA(b, 1u, 0u, 9u, 1u);
        emit_call_rt(b, CTX_FN_ALLOC);
        S370_MVC(b, 31u, 1u, 0u, 11u, CTX_FMT_BUF);
        S370_MVI(b, CKIND_STR, 2u, CVAL_OFF_KIND);
        S370_STH(b, 9u, 0u, 2u, CVAL_OFF_LEN);
        S370_ST(b, 1u, 0u, 2u, CVAL_OFF_W0);
        S370_ST(b, 9u, 0u, 2u, CVAL_OFF_W1);
        p4 = rt_br_placeholder(b, CC_ALWAYS);
    }

    rt_patch_here(b, p3, base12);
    S370_CLI(b, CKIND_BCD16, 2u, CVAL_OFF_KIND);
    p5 = rt_br_placeholder(b, CC_NE);
    /* BCD16 (16-byte S/370 Packed Decimal = 31 digits + sign) -> ASCII string!
     * UNPK handles up to 16 output bytes per instruction, so two UNPKs unpack all 31 digits:
     *   bytes 0..7 (16 nibbles) -> UNPK 15(8) gives first 15 digits
     *   bytes 8..15 (15 digits + sign) -> UNPK 16(8) gives last 16 digits! */
    {
        uint32_t b_pos, lp_u, b_nz, lp_d, b_nodot, b_trim_lp, b_trim_done, b_dot_trim;
        S370_L(b, 3u, 0u, 2u, CVAL_OFF_W0); /* bcd16 ptr */
        /* Exact 31-digit BCD nibble extraction into CTX_UNPK_BUF[0..30] */
        S370_LA(b, 4u, 0u, 11u, CTX_UNPK_BUF);
        S370_SR(b, 5u, 5u);
        lp_u = b->len;
        S370_SR(b, 6u, 6u);
        S370_IC(b, 6u, 5u, 3u, 0u);
        S370_LR(b, 7u, 6u);
        S370_SRL(b, 6u, 0u, 4u);
        S370_LA(b, 6u, 0u, 6u, 0x30u);
        S370_STC(b, 6u, 0u, 4u, 0u);
        S370_LA(b, 0u, 0u, 0u, 15u);
        S370_CR(b, 5u, 0u);
        b_nz = rt_br_placeholder(b, CC_EQ);
        S370_LA(b, 0u, 0u, 0u, 0x0Fu);
        S370_NR(b, 7u, 0u);
        S370_LA(b, 7u, 0u, 7u, 0x30u);
        S370_STC(b, 7u, 0u, 4u, 1u);
        S370_LA(b, 4u, 0u, 4u, 2u);
        S370_LA(b, 5u, 0u, 5u, 1u);
        S370_BC(b, CC_ALWAYS, 0u, 12u, lp_u - base12);
        rt_patch_here(b, b_nz, base12);
        /* R7 low nibble is sign (0xD / 0xB = negative), CTX_UNPK_BUF[0..30] = 31 ASCII digits! */
        S370_LA(b, 0u, 0u, 0u, 0x0Fu);
        S370_NR(b, 7u, 0u);

        S370_LA(b, 8u, 0u, 11u, CTX_FMT_BUF);
        S370_SR(b, 9u, 9u);
        /* Check if value is non-zero via CP against P'0' before emitting '-' */
        S370_CP(b, 15u, 15u, 3u, 0u, 11u, CTX_K_PZERO);
        b_pos = rt_br_placeholder(b, CC_GE);
        S370_MVI(b, '-', 8u, 0u);
        S370_LA(b, 8u, 0u, 8u, 1u);
        S370_LA(b, 9u, 0u, 0u, 1u);
        rt_patch_here(b, b_pos, base12);

        /* Scale s = CVAL_OFF_SCALE (0..30); int_digits = 31 - s */
        S370_SR(b, 6u, 6u);
        S370_IC(b, 6u, 0u, 2u, CVAL_OFF_SCALE);
        S370_LA(b, 5u, 0u, 0u, 31u);
        S370_SR(b, 5u, 6u); /* R5 = int_digits (1..31) */
        /* Skip leading '0' up to int_digits - 1 */
        S370_LA(b, 4u, 0u, 11u, CTX_UNPK_BUF);
        S370_LR(b, 7u, 5u);
        S370_BCTR(b, 7u, 0u);
        b_trim_lp = b->len;
        S370_LTR(b, 7u, 7u);
        b_trim_done = rt_br_placeholder(b, CC_LE);
        S370_CLI(b, '0', 4u, 0u);
        {
            uint32_t bn = rt_br_placeholder(b, CC_NE);
            S370_LA(b, 4u, 0u, 4u, 1u);
            S370_BCTR(b, 5u, 0u);
            S370_BCTR(b, 7u, 0u);
            S370_BC(b, CC_ALWAYS, 0u, 12u, b_trim_lp - base12);
            rt_patch_here(b, bn, base12);
        }
        rt_patch_here(b, b_trim_done, base12);
        /* Copy R5 integer digits */
        lp_d = b->len;
        S370_MVC(b, 0u, 8u, 0u, 4u, 0u);
        S370_LA(b, 4u, 0u, 4u, 1u);
        S370_LA(b, 8u, 0u, 8u, 1u);
        S370_LA(b, 9u, 0u, 9u, 1u);
        S370_BCT(b, 5u, 0u, 12u, lp_d - base12);

        /* If scale (R6) > 0, emit '.' and R6 fractional digits, trimming trailing '0's if desired?
         * Note: Rexx preserves exact fractional scale from operations unless zero-scaled! */
        S370_LTR(b, 6u, 6u);
        b_nodot = rt_br_placeholder(b, CC_LE);
        S370_MVI(b, '.', 8u, 0u);
        S370_LA(b, 8u, 0u, 8u, 1u);
        S370_LA(b, 9u, 0u, 9u, 1u);
        b_dot_trim = b->len;
        S370_MVC(b, 0u, 8u, 0u, 4u, 0u);
        S370_LA(b, 4u, 0u, 4u, 1u);
        S370_LA(b, 8u, 0u, 8u, 1u);
        S370_LA(b, 9u, 0u, 9u, 1u);
        S370_BCT(b, 6u, 0u, 12u, b_dot_trim - base12);
        rt_patch_here(b, b_nodot, base12);

        S370_LR(b, 10u, 14u);
        S370_LA(b, 1u, 0u, 9u, 1u);
        emit_call_rt(b, CTX_FN_ALLOC);
        S370_LR(b, 14u, 10u);
        S370_MVC(b, 39u, 1u, 0u, 11u, CTX_FMT_BUF);
        S370_MVI(b, CKIND_STR, 2u, CVAL_OFF_KIND);
        S370_STH(b, 9u, 0u, 2u, CVAL_OFF_LEN);
        S370_ST(b, 1u, 0u, 2u, CVAL_OFF_W0);
        S370_ST(b, 9u, 0u, 2u, CVAL_OFF_W1);
        p6 = rt_br_placeholder(b, CC_ALWAYS);
    }

    /* CKIND_NONE -> empty string "" */
    rt_patch_here(b, p5, base12);
    S370_MVI(b, CKIND_STR, 2u, CVAL_OFF_KIND);
    S370_SR(b, 0u, 0u);
    S370_STH(b, 0u, 0u, 2u, CVAL_OFF_LEN);
    S370_LA(b, 0u, 0u, 11u, CTX_K_ZERO);
    S370_ST(b, 0u, 0u, 2u, CVAL_OFF_W0);

    rt_patch_here(b, p6, base12);
    rt_patch_here(b, p4, base12);
    rt_patch_here(b, p2, base12);
    rt_patch_here(b, p1, base12);
    S370_LM(b, 2u, 14u, 11u, CTX_SAVE_L1);
    S370_BR(b, 14u);

    /* ---------------------------------------------------------------------
     * 10. rt_say_val: R1 = cms_val*, R0 = append_newline(0/1)
     * --------------------------------------------------------------------- */
    s370_align_code4(b);
    ro->fn_say_val = b->len;
    S370_STM(b, 2u, 14u, 11u, CTX_SAVE_L2);
    S370_LR(b, 7u, 1u);
    S370_LR(b, 8u, 0u);
    emit_call_rt(b, CTX_FN_VAL_TO_STR);
    S370_LH(b, 0u, 0u, 7u, CVAL_OFF_LEN);
    S370_SLL(b, 0u, 0u, 1u);
    S370_OR(b, 0u, 8u);
    S370_L(b, 1u, 0u, 7u, CVAL_OFF_W0);
    emit_call_rt(b, CTX_FN_SAY_CSTR);
    S370_LM(b, 2u, 14u, 11u, CTX_SAVE_L2);
    S370_BR(b, 14u);

    /* ---------------------------------------------------------------------
     * 11. rt_concat: R1 = dst*, CTX_ARG0 = v1*, CTX_ARG1 = v2*, R0 = sep_space(0/1)
     * --------------------------------------------------------------------- */
    s370_align_code4(b);
    ro->fn_concat = b->len;
    S370_STM(b, 2u, 14u, 11u, CTX_SAVE_L2);
    S370_BALR(b, 12u, 0u);
    base12 = b->len;
    S370_LR(b, 2u, 1u);  /* dst */
    S370_LR(b, 3u, 0u);  /* sep_space */
    S370_LR(b, 10u, 14u);
    S370_L(b, 4u, 0u, 11u, CTX_ARG0);
    S370_L(b, 5u, 0u, 11u, CTX_ARG1);
    S370_LR(b, 1u, 4u); emit_call_rt(b, CTX_FN_VAL_TO_STR);
    S370_LR(b, 1u, 5u); emit_call_rt(b, CTX_FN_VAL_TO_STR);

    S370_LH(b, 6u, 0u, 4u, CVAL_OFF_LEN);
    S370_LH(b, 7u, 0u, 5u, CVAL_OFF_LEN);
    S370_LR(b, 8u, 6u);
    S370_AR(b, 8u, 3u);
    S370_AR(b, 8u, 7u);
    S370_LA(b, 1u, 0u, 8u, 1u);
    emit_call_rt(b, CTX_FN_ALLOC);
    S370_LR(b, 9u, 1u); /* out buf */

    /* Copy s1 (looping in <=256B chunks via EX MVC) */
    {
        uint32_t lp1, d1, lp2, d2, no_sp;
        S370_L(b, 4u, 0u, 4u, CVAL_OFF_W0);
        lp1 = b->len;
        S370_LTR(b, 6u, 6u);
        d1 = rt_br_placeholder(b, CC_LE);
        S370_LR(b, 1u, 6u);
        S370_LA(b, 0u, 0u, 0u, 256u);
        S370_CR(b, 1u, 0u);
        p1 = rt_br_placeholder(b, CC_LE);
        S370_LR(b, 1u, 0u);
        rt_patch_here(b, p1, base12);
        S370_SR(b, 6u, 1u);
        S370_BCTR(b, 1u, 0u);
        p2 = b->len; S370_EX(b, 1u, 0u, 12u, 0u);
        S370_LA(b, 1u, 0u, 1u, 1u);
        S370_AR(b, 9u, 1u);
        S370_AR(b, 4u, 1u);
        S370_BC(b, CC_ALWAYS, 0u, 12u, lp1 - base12);
        rt_patch_here(b, d1, base12);

        S370_LTR(b, 3u, 3u);
        no_sp = rt_br_placeholder(b, CC_EQ);
        S370_MVI(b, 0x20u, 9u, 0u);
        S370_LA(b, 9u, 0u, 9u, 1u);
        rt_patch_here(b, no_sp, base12);

        S370_L(b, 4u, 0u, 5u, CVAL_OFF_W0);
        lp2 = b->len;
        S370_LTR(b, 7u, 7u);
        d2 = rt_br_placeholder(b, CC_LE);
        S370_LR(b, 1u, 7u);
        S370_LA(b, 0u, 0u, 0u, 256u);
        S370_CR(b, 1u, 0u);
        p3 = rt_br_placeholder(b, CC_LE);
        S370_LR(b, 1u, 0u);
        rt_patch_here(b, p3, base12);
        S370_SR(b, 7u, 1u);
        S370_BCTR(b, 1u, 0u);
        p4 = b->len; S370_EX(b, 1u, 0u, 12u, 0u);
        S370_LA(b, 1u, 0u, 1u, 1u);
        S370_AR(b, 9u, 1u);
        S370_AR(b, 4u, 1u);
        S370_BC(b, CC_ALWAYS, 0u, 12u, lp2 - base12);
        rt_patch_here(b, d2, base12);
    }
    S370_SR(b, 9u, 8u); /* restore base of out buf */
    S370_MVI(b, CKIND_STR, 2u, CVAL_OFF_KIND);
    S370_STH(b, 8u, 0u, 2u, CVAL_OFF_LEN);
    S370_ST(b, 9u, 0u, 2u, CVAL_OFF_W0);
    S370_ST(b, 8u, 0u, 2u, CVAL_OFF_W1);
    S370_LM(b, 2u, 14u, 11u, CTX_SAVE_L2);
    S370_BR(b, 14u);

    s370_align_code4(b);
    ex_mvc_off = b->len;
    S370_MVC(b, 0u, 9u, 0u, 4u, 0u);
    patch_rx_disp(b, p2, 12u, ex_mvc_off - base12);
    patch_rx_disp(b, p4, 12u, ex_mvc_off - base12);

    /* ---------------------------------------------------------------------
     * 12. rt_strcmp: CTX_ARG0 = v1*, CTX_ARG1 = v2*, R0 = loose(0/1) -> R1 = -1/0/+1
     * --------------------------------------------------------------------- */
    s370_align_code4(b);
    ro->fn_strcmp = b->len;
    S370_STM(b, 2u, 14u, 11u, CTX_SAVE_L2);
    S370_BALR(b, 12u, 0u);
    base12 = b->len;
    S370_LR(b, 10u, 14u);
    S370_L(b, 2u, 0u, 11u, CTX_ARG0);
    S370_L(b, 3u, 0u, 11u, CTX_ARG1);
    S370_LR(b, 1u, 2u); emit_call_rt(b, CTX_FN_VAL_TO_STR);
    S370_LR(b, 1u, 3u); emit_call_rt(b, CTX_FN_VAL_TO_STR);
    S370_LH(b, 4u, 0u, 2u, CVAL_OFF_LEN);
    S370_LH(b, 5u, 0u, 3u, CVAL_OFF_LEN);
    S370_L(b, 6u, 0u, 2u, CVAL_OFF_W0);
    S370_L(b, 7u, 0u, 3u, CVAL_OFF_W0);
    /* min_len in R8 */
    S370_LR(b, 8u, 4u);
    S370_CR(b, 8u, 5u);
    p1 = rt_br_placeholder(b, CC_LE);
    S370_LR(b, 8u, 5u);
    rt_patch_here(b, p1, base12);

    S370_LTR(b, 8u, 8u);
    p2 = rt_br_placeholder(b, CC_LE);
    S370_LR(b, 1u, 8u);
    S370_LA(b, 0u, 0u, 0u, 256u);
    S370_CR(b, 1u, 0u);
    p3 = rt_br_placeholder(b, CC_LE);
    S370_LR(b, 1u, 0u);
    rt_patch_here(b, p3, base12);
    S370_BCTR(b, 1u, 0u);
    p4 = b->len; S370_EX(b, 1u, 0u, 12u, 0u); /* EX CLC */
    p5 = rt_br_placeholder(b, CC_LT);
    p6 = rt_br_placeholder(b, CC_GT);

    rt_patch_here(b, p2, base12);
    S370_CR(b, 4u, 5u);
    {
        uint32_t bl = rt_br_placeholder(b, CC_LT);
        uint32_t bg = rt_br_placeholder(b, CC_GT);
        uint32_t bd;
        S370_SR(b, 1u, 1u);
        bd = rt_br_placeholder(b, CC_ALWAYS);
        rt_patch_here(b, p5, base12);
        rt_patch_here(b, bl, base12);
        S370_L(b, 1u, 0u, 11u, CTX_K_M1);
        {
            uint32_t bd2 = rt_br_placeholder(b, CC_ALWAYS);
            rt_patch_here(b, p6, base12);
            rt_patch_here(b, bg, base12);
            S370_LA(b, 1u, 0u, 0u, 1u);
            rt_patch_here(b, bd, base12);
            rt_patch_here(b, bd2, base12);
        }
    }
    S370_LM(b, 2u, 14u, 11u, CTX_SAVE_L2);
    S370_BR(b, 14u);

    s370_align_code4(b);
    ex_clc_off = b->len;
    S370_CLC(b, 0u, 6u, 0u, 7u, 0u);
    patch_rx_disp(b, p4, 12u, ex_clc_off - base12);

    /* ---------------------------------------------------------------------
     * 13. rt_substr: R1=dst*, CTX_ARG0=src*, CTX_ARG1=pos1(1-based), CTX_ARG2=len
     * --------------------------------------------------------------------- */
    s370_align_code4(b);
    ro->fn_substr = b->len;
    S370_STM(b, 2u, 14u, 11u, CTX_SAVE_L2);
    S370_BALR(b, 12u, 0u);
    base12 = b->len;
    S370_LR(b, 2u, 1u);
    S370_LR(b, 10u, 14u);
    S370_L(b, 3u, 0u, 11u, CTX_ARG0);
    S370_LR(b, 1u, 3u); emit_call_rt(b, CTX_FN_VAL_TO_STR);
    S370_LH(b, 4u, 0u, 3u, CVAL_OFF_LEN);
    S370_L(b, 5u, 0u, 3u, CVAL_OFF_W0);
    S370_L(b, 6u, 0u, 11u, CTX_ARG1); /* 1-based pos */
    S370_BCTR(b, 6u, 0u);             /* 0-based start */
    S370_LTR(b, 6u, 6u);
    p1 = rt_br_placeholder(b, CC_GE);
    S370_SR(b, 6u, 6u);
    rt_patch_here(b, p1, base12);
    S370_L(b, 7u, 0u, 11u, CTX_ARG2); /* requested len (<0 means rest of string) */
    S370_LTR(b, 7u, 7u);
    p2 = rt_br_placeholder(b, CC_GE);
    S370_LR(b, 7u, 4u);
    S370_SR(b, 7u, 6u);
    rt_patch_here(b, p2, base12);
    /* Clamp copy count to max(0, src_len - start) */
    S370_LR(b, 8u, 4u);
    S370_SR(b, 8u, 6u);
    p3 = rt_br_placeholder(b, CC_GT);
    S370_SR(b, 8u, 8u);
    rt_patch_here(b, p3, base12);
    S370_CR(b, 8u, 7u);
    p4 = rt_br_placeholder(b, CC_LE);
    S370_LR(b, 8u, 7u);
    rt_patch_here(b, p4, base12);
    S370_LTR(b, 7u, 7u);
    p5 = rt_br_placeholder(b, CC_GT);
    S370_SR(b, 7u, 7u);
    S370_SR(b, 8u, 8u);
    rt_patch_here(b, p5, base12);

    S370_LA(b, 1u, 0u, 7u, 1u);
    emit_call_rt(b, CTX_FN_ALLOC);
    S370_LR(b, 9u, 1u);
    /* Pad with spaces first if R7 > R8, then copy R8 bytes from R5+R6 */
    {
        uint32_t pad_lp, pad_dn, cp_lp, cp_dn;
        S370_LR(b, 0u, 7u);
        S370_LR(b, 3u, 9u);
        pad_lp = b->len;
        S370_LTR(b, 0u, 0u);
        pad_dn = rt_br_placeholder(b, CC_LE);
        S370_MVI(b, 0x20u, 3u, 0u);
        S370_LA(b, 3u, 0u, 3u, 1u);
        S370_BCT(b, 0u, 0u, 12u, pad_lp - base12);
        rt_patch_here(b, pad_dn, base12);

        S370_AR(b, 5u, 6u);
        S370_LR(b, 3u, 9u);
        cp_lp = b->len;
        S370_LTR(b, 8u, 8u);
        cp_dn = rt_br_placeholder(b, CC_LE);
        S370_MVC(b, 0u, 3u, 0u, 5u, 0u);
        S370_LA(b, 3u, 0u, 3u, 1u);
        S370_LA(b, 5u, 0u, 5u, 1u);
        S370_BCT(b, 8u, 0u, 12u, cp_lp - base12);
        rt_patch_here(b, cp_dn, base12);
    }
    S370_MVI(b, CKIND_STR, 2u, CVAL_OFF_KIND);
    S370_STH(b, 7u, 0u, 2u, CVAL_OFF_LEN);
    S370_ST(b, 9u, 0u, 2u, CVAL_OFF_W0);
    S370_ST(b, 7u, 0u, 2u, CVAL_OFF_W1);
    S370_LM(b, 2u, 14u, 11u, CTX_SAVE_L2);
    S370_BR(b, 14u);

    /* ---------------------------------------------------------------------
     * 14. rt_strpos: CTX_ARG0=needle*, CTX_ARG1=hay*, CTX_ARG2=start1 -> R1=1-based pos (0 if miss)
     * --------------------------------------------------------------------- */
    s370_align_code4(b);
    ro->fn_strpos = b->len;
    S370_STM(b, 2u, 14u, 11u, CTX_SAVE_L2);
    S370_BALR(b, 12u, 0u);
    base12 = b->len;
    S370_LR(b, 10u, 14u);
    S370_L(b, 2u, 0u, 11u, CTX_ARG0);
    S370_L(b, 3u, 0u, 11u, CTX_ARG1);
    S370_LR(b, 1u, 2u); emit_call_rt(b, CTX_FN_VAL_TO_STR);
    S370_LR(b, 1u, 3u); emit_call_rt(b, CTX_FN_VAL_TO_STR);
    S370_LH(b, 4u, 0u, 2u, CVAL_OFF_LEN); /* needle len */
    S370_LH(b, 5u, 0u, 3u, CVAL_OFF_LEN); /* hay len */
    S370_LTR(b, 4u, 4u);
    p1 = rt_br_placeholder(b, CC_LE);
    S370_L(b, 6u, 0u, 2u, CVAL_OFF_W0);
    S370_L(b, 7u, 0u, 3u, CVAL_OFF_W0);
    S370_L(b, 8u, 0u, 11u, CTX_ARG2);
    S370_BCTR(b, 8u, 0u);
    S370_LTR(b, 8u, 8u);
    p2 = rt_br_placeholder(b, CC_GE);
    S370_SR(b, 8u, 8u);
    rt_patch_here(b, p2, base12);
    loop_top = b->len;
    S370_LR(b, 9u, 8u);
    S370_AR(b, 9u, 4u);
    S370_CR(b, 9u, 5u);
    p3 = rt_br_placeholder(b, CC_GT);
    S370_LA(b, 9u, 8u, 7u, 0u);
    S370_LR(b, 1u, 4u);
    S370_BCTR(b, 1u, 0u);
    p4 = b->len; S370_EX(b, 1u, 0u, 12u, 0u); /* EX CLC 0(0,R9), 0(R6) */
    p5 = rt_br_placeholder(b, CC_EQ);
    S370_LA(b, 8u, 0u, 8u, 1u);
    S370_BC(b, CC_ALWAYS, 0u, 12u, loop_top - base12);

    rt_patch_here(b, p1, base12);
    rt_patch_here(b, p3, base12);
    S370_SR(b, 1u, 1u);
    p6 = rt_br_placeholder(b, CC_ALWAYS);
    rt_patch_here(b, p5, base12);
    S370_LA(b, 1u, 0u, 8u, 1u);
    rt_patch_here(b, p6, base12);
    S370_LM(b, 2u, 14u, 11u, CTX_SAVE_L2);
    S370_BR(b, 14u);

    s370_align_code4(b);
    ex_clc_off = b->len;
    S370_CLC(b, 0u, 9u, 0u, 6u, 0u);
    patch_rx_disp(b, p4, 12u, ex_clc_off - base12);

    /* ---------------------------------------------------------------------
     * 15. rt_strcase: R1=dst*, CTX_ARG0=src*, R0=upper(1)/lower(0)
     * --------------------------------------------------------------------- */
    s370_align_code4(b);
    ro->fn_strcase = b->len;
    S370_STM(b, 2u, 14u, 11u, CTX_SAVE_L2);
    S370_BALR(b, 12u, 0u);
    base12 = b->len;
    S370_LR(b, 2u, 1u);
    S370_LR(b, 3u, 0u);
    S370_LR(b, 10u, 14u);
    S370_L(b, 4u, 0u, 11u, CTX_ARG0);
    S370_LR(b, 1u, 4u); emit_call_rt(b, CTX_FN_VAL_TO_STR);
    S370_LH(b, 5u, 0u, 4u, CVAL_OFF_LEN);
    S370_L(b, 4u, 0u, 4u, CVAL_OFF_W0);
    S370_LA(b, 1u, 0u, 5u, 1u);
    emit_call_rt(b, CTX_FN_ALLOC);
    S370_LR(b, 6u, 1u);
    S370_LR(b, 7u, 5u);
    S370_LR(b, 8u, 6u);
    loop_top = b->len;
    S370_LTR(b, 7u, 7u);
    p1 = rt_br_placeholder(b, CC_LE);
    S370_SR(b, 9u, 9u);
    S370_IC(b, 9u, 0u, 4u, 0u);
    S370_LTR(b, 3u, 3u);
    p2 = rt_br_placeholder(b, CC_EQ);
    /* upper: 'a'(97)..'z'(122) -> -32 */
    S370_LA(b, 0u, 0u, 0u, 'a'); S370_CR(b, 9u, 0u); p3 = rt_br_placeholder(b, CC_LT);
    S370_LA(b, 0u, 0u, 0u, 'z'); S370_CR(b, 9u, 0u); p4 = rt_br_placeholder(b, CC_GT);
    S370_LA(b, 0u, 0u, 0u, 32u); S370_SR(b, 9u, 0u);
    p5 = rt_br_placeholder(b, CC_ALWAYS);
    rt_patch_here(b, p2, base12);
    /* lower: 'A'(65)..'Z'(90) -> +32 */
    S370_LA(b, 0u, 0u, 0u, 'A'); S370_CR(b, 9u, 0u); p6 = rt_br_placeholder(b, CC_LT);
    {
        uint32_t p7;
        S370_LA(b, 0u, 0u, 0u, 'Z'); S370_CR(b, 9u, 0u); p7 = rt_br_placeholder(b, CC_GT);
        S370_LA(b, 9u, 0u, 9u, 32u);
        rt_patch_here(b, p7, base12);
    }
    rt_patch_here(b, p3, base12);
    rt_patch_here(b, p4, base12);
    rt_patch_here(b, p5, base12);
    rt_patch_here(b, p6, base12);
    S370_STC(b, 9u, 0u, 8u, 0u);
    S370_LA(b, 4u, 0u, 4u, 1u);
    S370_LA(b, 8u, 0u, 8u, 1u);
    S370_BCT(b, 7u, 0u, 12u, loop_top - base12);
    rt_patch_here(b, p1, base12);
    S370_MVI(b, CKIND_STR, 2u, CVAL_OFF_KIND);
    S370_STH(b, 5u, 0u, 2u, CVAL_OFF_LEN);
    S370_ST(b, 6u, 0u, 2u, CVAL_OFF_W0);
    S370_ST(b, 5u, 0u, 2u, CVAL_OFF_W1);
    S370_LM(b, 2u, 14u, 11u, CTX_SAVE_L2);
    S370_BR(b, 14u);

    /* ---------------------------------------------------------------------
     * 16. S/370 Hardware Packed Decimal Engine (16-Byte = 31 Digits + Sign):
     *     rt_bcd_from_str: R1=dst*, CTX_ARG_PTR, CTX_ARG_LEN
     * --------------------------------------------------------------------- */
    s370_align_code4(b);
    ro->fn_bcd_from_str = b->len;
    S370_STM(b, 2u, 14u, 11u, CTX_SAVE_L1);
    S370_BALR(b, 12u, 0u);
    base12 = b->len;
    S370_LR(b, 2u, 1u);  /* dst cms_val* */
    S370_L(b, 3u, 0u, 11u, CTX_ARG_PTR);
    S370_L(b, 4u, 0u, 11u, CTX_ARG_LEN);
    /* Fill CTX_UNPK_BUF[0..30] with 0x00 and parse sign, digits, decimal point */
    S370_XC(b, 31u, 11u, CTX_UNPK_BUF, 11u, CTX_UNPK_BUF);
    S370_SR(b, 5u, 5u); /* digit count 0..31 */
    S370_SR(b, 6u, 6u); /* scale 0..30 */
    S370_SR(b, 7u, 7u); /* seen_dot (0/1) */
    S370_LA(b, 8u, 0u, 0u, 0x0Cu); /* sign nibble (+ = 0xC, - = 0xD) */

    /* Skip leading spaces */
    loop_top = b->len;
    S370_LTR(b, 4u, 4u);
    p1 = rt_br_placeholder(b, CC_LE);
    S370_CLI(b, 0x20u, 3u, 0u);
    p2 = rt_br_placeholder(b, CC_NE);
    S370_LA(b, 3u, 0u, 3u, 1u);
    S370_BCTR(b, 4u, 0u);
    S370_BC(b, CC_ALWAYS, 0u, 12u, loop_top - base12);
    rt_patch_here(b, p2, base12);

    /* Optional +/- sign */
    S370_CLI(b, '-', 3u, 0u);
    p3 = rt_br_placeholder(b, CC_NE);
    S370_LA(b, 8u, 0u, 0u, 0x0Du);
    S370_LA(b, 3u, 0u, 3u, 1u);
    S370_BCTR(b, 4u, 0u);
    p4 = rt_br_placeholder(b, CC_ALWAYS);
    rt_patch_here(b, p3, base12);
    S370_CLI(b, '+', 3u, 0u);
    p5 = rt_br_placeholder(b, CC_NE);
    S370_LA(b, 3u, 0u, 3u, 1u);
    S370_BCTR(b, 4u, 0u);
    rt_patch_here(b, p5, base12);
    rt_patch_here(b, p4, base12);

    /* Scan digits and '.' into CTX_UNPK_BUF[0..R5-1] */
    {
        uint32_t scan_lp, scan_end, not_dot, skip_lz;
        scan_lp = b->len;
        S370_LTR(b, 4u, 4u);
        scan_end = rt_br_placeholder(b, CC_LE);
        S370_CLI(b, '.', 3u, 0u);
        not_dot = rt_br_placeholder(b, CC_NE);
        S370_LA(b, 7u, 0u, 0u, 1u);
        S370_LA(b, 3u, 0u, 3u, 1u);
        S370_BCTR(b, 4u, 0u);
        S370_BC(b, CC_ALWAYS, 0u, 12u, scan_lp - base12);

        rt_patch_here(b, not_dot, base12);
        S370_SR(b, 9u, 9u);
        S370_IC(b, 9u, 0u, 3u, 0u);
        S370_LA(b, 0u, 0u, 0u, '0');
        S370_SR(b, 9u, 0u);
        {
            uint32_t e1 = rt_br_placeholder(b, CC_LT);
            uint32_t e2;
            S370_LA(b, 0u, 0u, 0u, 9u);
            S370_CR(b, 9u, 0u);
            e2 = rt_br_placeholder(b, CC_GT);
            /* Skip leading integer zeros so 31 significant digits fit */
            S370_LTR(b, 5u, 5u);
            skip_lz = rt_br_placeholder(b, CC_GT);
            S370_LTR(b, 7u, 7u);
            {
                uint32_t in_frac = rt_br_placeholder(b, CC_NE);
                uint32_t nz = b->len;
                (void)nz;
                S370_LTR(b, 9u, 9u);
                {
                    uint32_t is_z = rt_br_placeholder(b, CC_NE);
                    S370_LA(b, 3u, 0u, 3u, 1u);
                    S370_BCTR(b, 4u, 0u);
                    S370_BC(b, CC_ALWAYS, 0u, 12u, scan_lp - base12);
                    rt_patch_here(b, is_z, base12);
                }
                rt_patch_here(b, in_frac, base12);
            }
            rt_patch_here(b, skip_lz, base12);
            S370_LA(b, 0u, 0u, 0u, 31u);
            S370_CR(b, 5u, 0u);
            {
                uint32_t full31 = rt_br_placeholder(b, CC_GE);
                S370_LA(b, 10u, 5u, 11u, CTX_UNPK_BUF);
                S370_STC(b, 9u, 0u, 10u, 0u);
                S370_LA(b, 5u, 0u, 5u, 1u);
                S370_AR(b, 6u, 7u); /* if seen_dot, scale++ */
                rt_patch_here(b, full31, base12);
            }
            S370_LA(b, 3u, 0u, 3u, 1u);
            S370_BCTR(b, 4u, 0u);
            S370_BC(b, CC_ALWAYS, 0u, 12u, scan_lp - base12);
            rt_patch_here(b, e1, base12);
            rt_patch_here(b, e2, base12);
        }
        rt_patch_here(b, scan_end, base12);
    }
    rt_patch_here(b, p1, base12);

    /* Right-align R5 nibbles into 31-digit CTX_BCD_W1[0..15] + sign R8! */
    S370_XC(b, 15u, 11u, CTX_BCD_W1, 11u, CTX_BCD_W1);
    {
        uint32_t pk_lp, pk_dn, odd_n;
        /* dest nibble pos = 31 - R5; walk k = 0..R5-1 */
        S370_LA(b, 3u, 0u, 0u, 31u);
        S370_SR(b, 3u, 5u); /* R3 = start nibble (0..31) */
        S370_SR(b, 4u, 4u); /* R4 = src index 0..R5-1 */
        pk_lp = b->len;
        S370_CR(b, 4u, 5u);
        pk_dn = rt_br_placeholder(b, CC_GE);
        S370_SR(b, 9u, 9u);
        S370_IC(b, 9u, 4u, 11u, CTX_UNPK_BUF);
        S370_LR(b, 7u, 3u);
        S370_SRL(b, 7u, 0u, 1u); /* byte index 0..15 */
        S370_LA(b, 0u, 0u, 0u, 1u);
        S370_NR(b, 0u, 3u);
        odd_n = rt_br_placeholder(b, CC_NE);
        S370_SLL(b, 9u, 0u, 4u);
        rt_patch_here(b, odd_n, base12);
        S370_SR(b, 10u, 10u);
        S370_IC(b, 10u, 7u, 11u, CTX_BCD_W1);
        S370_OR(b, 10u, 9u);
        S370_STC(b, 10u, 7u, 11u, CTX_BCD_W1);
        S370_LA(b, 3u, 0u, 3u, 1u);
        S370_LA(b, 4u, 0u, 4u, 1u);
        S370_BC(b, CC_ALWAYS, 0u, 12u, pk_lp - base12);
        rt_patch_here(b, pk_dn, base12);
    }
    /* Or sign nibble R8 into low nibble of CTX_BCD_W1[15] */
    S370_SR(b, 10u, 10u);
    S370_IC(b, 10u, 0u, 11u, CTX_BCD_W1 + 15u);
    S370_OR(b, 10u, 8u);
    S370_STC(b, 10u, 0u, 11u, CTX_BCD_W1 + 15u);
    /* Normalize -0 to +0 via hardware ZAP! */
    S370_ZAP(b, 15u, 15u, 11u, CTX_BCD_W1, 11u, CTX_BCD_W1);

    /* Allocate 16-byte BCD buffer if dst is not already CKIND_BCD16 */
    S370_CLI(b, CKIND_BCD16, 2u, CVAL_OFF_KIND);
    p6 = rt_br_placeholder(b, CC_EQ);
    S370_LR(b, 10u, 14u);
    S370_LA(b, 1u, 0u, 0u, 16u);
    emit_call_rt(b, CTX_FN_ALLOC);
    S370_LR(b, 14u, 10u);
    S370_ST(b, 1u, 0u, 2u, CVAL_OFF_W0);
    S370_MVI(b, CKIND_BCD16, 2u, CVAL_OFF_KIND);
    rt_patch_here(b, p6, base12);
    S370_L(b, 1u, 0u, 2u, CVAL_OFF_W0);
    S370_MVC(b, 15u, 1u, 0u, 11u, CTX_BCD_W1);
    S370_STC(b, 6u, 0u, 2u, CVAL_OFF_SCALE);
    S370_LM(b, 2u, 14u, 11u, CTX_SAVE_L1);
    S370_BR(b, 14u);

    /* ---------------------------------------------------------------------
     * 17. rt_bcd_from_val: R1 = dst*, R0 = src* (converts INT64 via CVD+ZAP,
     *     STR via rt_bcd_from_str, or copies BCD16)
     * --------------------------------------------------------------------- */
    s370_align_code4(b);
    ro->fn_bcd_from_val = b->len;
    S370_STM(b, 2u, 14u, 11u, CTX_SAVE_L2);
    S370_BALR(b, 12u, 0u);
    base12 = b->len;
    S370_LR(b, 2u, 1u); /* dst */
    S370_LR(b, 3u, 0u); /* src */
    S370_LR(b, 6u, 14u);

    S370_CLI(b, CKIND_BCD16, 3u, CVAL_OFF_KIND);
    p1 = rt_br_placeholder(b, CC_NE);
    S370_LR(b, 1u, 2u);
    S370_LR(b, 0u, 3u);
    emit_call_rt(b, CTX_FN_COPY_VAL);
    p2 = rt_br_placeholder(b, CC_ALWAYS);

    rt_patch_here(b, p1, base12);
    S370_CLI(b, CKIND_INT64, 3u, CVAL_OFF_KIND);
    p3 = rt_br_placeholder(b, CC_NE);
    /* Hardware CVD + ZAP! */
    S370_L(b, 4u, 0u, 3u, CVAL_OFF_W1);
    S370_CVD(b, 4u, 0u, 11u, CTX_CVD_DW);
    S370_CLI(b, CKIND_BCD16, 2u, CVAL_OFF_KIND);
    p4 = rt_br_placeholder(b, CC_EQ);
    S370_LA(b, 1u, 0u, 0u, 16u);
    emit_call_rt(b, CTX_FN_ALLOC);
    S370_ST(b, 1u, 0u, 2u, CVAL_OFF_W0);
    S370_MVI(b, CKIND_BCD16, 2u, CVAL_OFF_KIND);
    rt_patch_here(b, p4, base12);
    S370_L(b, 5u, 0u, 2u, CVAL_OFF_W0);
    S370_ZAP(b, 15u, 7u, 5u, 0u, 11u, CTX_CVD_DW);
    S370_MVI(b, 0u, 2u, CVAL_OFF_SCALE);
    p5 = rt_br_placeholder(b, CC_ALWAYS);

    rt_patch_here(b, p3, base12);
    S370_LR(b, 1u, 3u);
    emit_call_rt(b, CTX_FN_VAL_TO_STR);
    S370_L(b, 0u, 0u, 3u, CVAL_OFF_W0);
    S370_ST(b, 0u, 0u, 11u, CTX_ARG_PTR);
    S370_LH(b, 0u, 0u, 3u, CVAL_OFF_LEN);
    S370_ST(b, 0u, 0u, 11u, CTX_ARG_LEN);
    S370_LR(b, 1u, 2u);
    emit_call_rt(b, CTX_FN_BCD_FROM_STR);

    rt_patch_here(b, p2, base12);
    rt_patch_here(b, p5, base12);
    S370_LM(b, 2u, 14u, 11u, CTX_SAVE_L2);
    S370_BR(b, 14u);

    /* ---------------------------------------------------------------------
     * 18. rt_bcd_to_i64: R1 = src cms_val* -> (R0, R1) = signed 64-bit int
     *     Uses S/370 hardware SRP (truncate scale) + CVB!
     * --------------------------------------------------------------------- */
    s370_align_code4(b);
    ro->fn_bcd_to_i64 = b->len;
    S370_STM(b, 2u, 14u, 11u, CTX_SAVE_LEAF);
    S370_BALR(b, 12u, 0u);
    base12 = b->len;
    S370_L(b, 2u, 0u, 1u, CVAL_OFF_W0);
    S370_MVC(b, 15u, 11u, CTX_BCD_W1, 2u, 0u);
    S370_SR(b, 3u, 3u);
    S370_IC(b, 3u, 0u, 1u, CVAL_OFF_SCALE);
    S370_LTR(b, 3u, 3u);
    p1 = rt_br_placeholder(b, CC_LE);
    /* Right shift by R3 digits via hardware SRP (64 - R3) with rounding 0 */
    S370_LA(b, 4u, 0u, 0u, 64u);
    S370_SR(b, 4u, 3u);
    S370_SRP(b, 15u, 0u, 11u, CTX_BCD_W1, 4u, 0u);
    rt_patch_here(b, p1, base12);
    /* CVB reads 8-byte Packed Decimal (low 8 bytes of CTX_BCD_W1) */
    S370_MVC(b, 7u, 11u, CTX_CVD_DW, 11u, CTX_BCD_W1 + 8u);
    S370_CVB(b, 1u, 0u, 11u, CTX_CVD_DW);
    S370_LR(b, 0u, 1u);
    S370_SRA(b, 0u, 0u, 31u);
    S370_LM(b, 2u, 14u, 11u, CTX_SAVE_LEAF);
    S370_BR(b, 14u);

    /* ---------------------------------------------------------------------
     * 19. rt_bcd_op: Authentic S/370 Hardware Packed Decimal ALU & Compare!
     *     R1 = dst* (NULL for cmp), CTX_ARG0 = v1*, CTX_ARG1 = v2*,
     *     R0 = op (0=AP, 1=SP, 2=MP, 3=DP_DIV, 4=DP_REM, 5=DP_IDIV, 6=CP)
     *     Returns R1 = (-1, 0, +1) on op==6 (CP), 0 otherwise.
     * --------------------------------------------------------------------- */
    s370_align_code4(b);
    ro->fn_bcd_op = b->len;
    S370_STM(b, 2u, 14u, 11u, CTX_SAVE_L3);
    S370_BALR(b, 12u, 0u);
    base12 = b->len;
    S370_LR(b, 2u, 1u);  /* dst */
    S370_LR(b, 3u, 0u);  /* op */

    /* Materialize v1 & v2 into dedicated 16-byte BCD work buffers OP1 & OP2
     * (disjoint from CTX_BCD_W1 used by rt_bcd_from_str!) */
    S370_L(b, 4u, 0u, 11u, CTX_ARG0);
    S370_CLI(b, CKIND_BCD16, 4u, CVAL_OFF_KIND);
    p1 = rt_br_placeholder(b, CC_EQ);
    S370_LR(b, 1u, 4u); S370_LR(b, 0u, 4u); emit_call_rt(b, CTX_FN_BCD_FROM_VAL);
    rt_patch_here(b, p1, base12);
    S370_L(b, 6u, 0u, 4u, CVAL_OFF_W0);
    S370_MVC(b, 15u, 11u, CTX_BCD_OP1, 6u, 0u);
    S370_SR(b, 6u, 6u);
    S370_IC(b, 6u, 0u, 4u, CVAL_OFF_SCALE); /* R6 = scale1 */

    S370_L(b, 5u, 0u, 11u, CTX_ARG1);
    S370_CLI(b, CKIND_BCD16, 5u, CVAL_OFF_KIND);
    p2 = rt_br_placeholder(b, CC_EQ);
    S370_LR(b, 1u, 5u); S370_LR(b, 0u, 5u); emit_call_rt(b, CTX_FN_BCD_FROM_VAL);
    rt_patch_here(b, p2, base12);
    S370_L(b, 7u, 0u, 5u, CVAL_OFF_W0);
    S370_MVC(b, 15u, 11u, CTX_BCD_OP2, 7u, 0u);
    S370_SR(b, 7u, 7u);
    S370_IC(b, 7u, 0u, 5u, CVAL_OFF_SCALE); /* R7 = scale2 */

    /* Dispatch op: 2=MP, 3..5=DP, else(0=AP, 1=SP, 6=CP) align scales first! */
    S370_LA(b, 0u, 0u, 0u, 2u);
    S370_CR(b, 3u, 0u);
    p3 = rt_br_placeholder(b, CC_EQ); /* goto MP */
    p4 = rt_br_placeholder(b, CC_GT); /* >2: check 6 (CP) vs 3..5 (DP) */

    /* Scale alignment for AP (0), SP (1), CP (6): */
    {
        uint32_t lbl_align, s1_ge, eq_sc, do_sp, do_cp, store_res, cmp_lt, cmp_gt, cmp_dn;
        lbl_align = b->len;
        S370_CR(b, 6u, 7u);
        eq_sc = rt_br_placeholder(b, CC_EQ);
        s1_ge = rt_br_placeholder(b, CC_GT);
        /* scale1 < scale2: shift OP1 left by (R7 - R6) via hardware SRP */
        S370_LR(b, 8u, 7u);
        S370_SR(b, 8u, 6u);
        S370_SRP(b, 15u, 0u, 11u, CTX_BCD_OP1, 8u, 0u);
        S370_LR(b, 6u, 7u);
        p5 = rt_br_placeholder(b, CC_ALWAYS);
        rt_patch_here(b, s1_ge, base12);
        /* scale1 > scale2: shift OP2 left by (R6 - R7) via hardware SRP */
        S370_LR(b, 8u, 6u);
        S370_SR(b, 8u, 7u);
        S370_SRP(b, 15u, 0u, 11u, CTX_BCD_OP2, 8u, 0u);
        rt_patch_here(b, p5, base12);
        rt_patch_here(b, eq_sc, base12);

        /* Check op == 6 (CP) */
        S370_LA(b, 0u, 0u, 0u, 6u);
        S370_CR(b, 3u, 0u);
        do_cp = rt_br_placeholder(b, CC_EQ);

        /* Check op == 1 (SP) vs 0 (AP) */
        S370_LTR(b, 3u, 3u);
        do_sp = rt_br_placeholder(b, CC_NE);
        S370_AP(b, 15u, 15u, 11u, CTX_BCD_OP1, 11u, CTX_BCD_OP2);
        store_res = rt_br_placeholder(b, CC_ALWAYS);

        rt_patch_here(b, do_sp, base12);
        S370_SP(b, 15u, 15u, 11u, CTX_BCD_OP1, 11u, CTX_BCD_OP2);
        p6 = rt_br_placeholder(b, CC_ALWAYS);

        /* op == 6: Hardware CP (Compare Packed) -> R1 = -1, 0, +1 */
        rt_patch_here(b, do_cp, base12);
        S370_CP(b, 15u, 15u, 11u, CTX_BCD_OP1, 11u, CTX_BCD_OP2);
        cmp_lt = rt_br_placeholder(b, CC_LT);
        cmp_gt = rt_br_placeholder(b, CC_GT);
        S370_SR(b, 1u, 1u);
        cmp_dn = rt_br_placeholder(b, CC_ALWAYS);
        rt_patch_here(b, cmp_lt, base12);
        S370_L(b, 1u, 0u, 11u, CTX_K_M1);
        {
            uint32_t c2 = rt_br_placeholder(b, CC_ALWAYS);
            rt_patch_here(b, cmp_gt, base12);
            S370_LA(b, 1u, 0u, 0u, 1u);
            rt_patch_here(b, cmp_dn, base12);
            rt_patch_here(b, c2, base12);
        }
        S370_LM(b, 2u, 14u, 11u, CTX_SAVE_L3);
        S370_BR(b, 14u);

        /* Branch from >2 when op == 6 jumps back to lbl_align! */
        rt_patch_here(b, p4, base12);
        S370_LA(b, 0u, 0u, 0u, 6u);
        S370_CR(b, 3u, 0u);
        S370_BC(b, CC_EQ, 0u, 12u, lbl_align - base12);

        /* -----------------------------------------------------------------
         * op == 3 (DDIV), 4 (DMOD), 5 (DIDIV): Hardware DP (Divide Packed)!
         * Uses 4-byte divisor DP 15,3 (23-digit quotient!) when divisor <= 7
         * digits, and 8-byte divisor DP 15,7 (15-digit quotient) for 8..15
         * digit divisors, pre-scaling DDIV up to 8 fractional digits cleanly.
         * ----------------------------------------------------------------- */
        S370_CP(b, 15u, 15u, 11u, CTX_BCD_OP2, 11u, CTX_K_PZERO);
        {
            uint32_t nz_div = rt_br_placeholder(b, CC_NE);
            S370_LA(b, 0u, 0u, 0u, RXSIGNAL_DIVISION_BY_ZERO);
            emit_call_rt(b, CTX_FN_PANIC);
            rt_patch_here(b, nz_div, base12);
        }
        {
            uint32_t no_ps, ps_lp, ps_dn, do_dp, use_dp8, is_rem4, join_q, is_rem8, dp_done;
            /* Pre-scale DDIV (op==3) left up to 8 digits while OP1[0..5] == 0 (<=19 digits) */
            S370_LA(b, 0u, 0u, 0u, 3u);
            S370_CR(b, 3u, 0u);
            no_ps = rt_br_placeholder(b, CC_NE);
            S370_LA(b, 9u, 0u, 0u, 8u);
            S370_LA(b, 8u, 0u, 0u, 1u);
            ps_lp = b->len;
            S370_CLC(b, 5u, 11u, CTX_BCD_OP1, 11u, CTX_K_PZERO);
            ps_dn = rt_br_placeholder(b, CC_NE);
            S370_SRP(b, 15u, 0u, 11u, CTX_BCD_OP1, 8u, 0u);
            S370_AR(b, 6u, 8u);
            S370_BCT(b, 9u, 0u, 12u, ps_lp - base12);
            rt_patch_here(b, ps_dn, base12);
            rt_patch_here(b, no_ps, base12);

            /* Align scale1 >= scale2 */
            S370_CR(b, 6u, 7u);
            do_dp = rt_br_placeholder(b, CC_GE);
            S370_LR(b, 8u, 7u);
            S370_SR(b, 8u, 6u);
            S370_SRP(b, 15u, 0u, 11u, CTX_BCD_OP1, 8u, 0u);
            S370_LR(b, 6u, 7u);
            rt_patch_here(b, do_dp, base12);

            /* Clamp OP1 <= 21 digits (OP1[0..4] == 0) so DP never 0CBs */
            {
                uint32_t ov_lp = b->len, ov_ok;
                S370_CLC(b, 4u, 11u, CTX_BCD_OP1, 11u, CTX_K_PZERO);
                ov_ok = rt_br_placeholder(b, CC_EQ);
                S370_LA(b, 8u, 0u, 0u, 63u); /* -1 right shift */
                S370_SRP(b, 15u, 5u, 11u, CTX_BCD_OP1, 8u, 0u);
                S370_BCTR(b, 6u, 0u);
                S370_BC(b, CC_ALWAYS, 0u, 12u, ov_lp - base12);
                rt_patch_here(b, ov_ok, base12);
            }

            /* Check if divisor OP2 fits in 4 bytes (<=7 digits: OP2[0..11] == 0) */
            S370_CLC(b, 11u, 11u, CTX_BCD_OP2, 11u, CTX_K_PZERO);
            use_dp8 = rt_br_placeholder(b, CC_NE);

            /* 4-byte divisor -> 12-byte (23-digit!) quotient in OP1[0..11], 4B rem in OP1[12..15] */
            S370_DP(b, 15u, 3u, 11u, CTX_BCD_OP1, 11u, CTX_BCD_OP2 + 12u);
            S370_LA(b, 0u, 0u, 0u, 4u);
            S370_CR(b, 3u, 0u);
            is_rem4 = rt_br_placeholder(b, CC_EQ);
            S370_ZAP(b, 15u, 11u, 11u, CTX_BCD_OP1, 11u, CTX_BCD_OP1);
            join_q = rt_br_placeholder(b, CC_ALWAYS);

            rt_patch_here(b, is_rem4, base12);
            S370_ZAP(b, 15u, 3u, 11u, CTX_BCD_OP1, 11u, CTX_BCD_OP1 + 12u);
            {
                uint32_t rem4_dn = rt_br_placeholder(b, CC_ALWAYS);

                /* 8-byte divisor (8..15 digits) -> 8-byte (15-digit) quotient in OP1[0..7] */
                rt_patch_here(b, use_dp8, base12);
                S370_DP(b, 15u, 7u, 11u, CTX_BCD_OP1, 11u, CTX_BCD_OP2 + 8u);
                S370_LA(b, 0u, 0u, 0u, 4u);
                S370_CR(b, 3u, 0u);
                is_rem8 = rt_br_placeholder(b, CC_EQ);
                S370_ZAP(b, 15u, 7u, 11u, CTX_BCD_OP1, 11u, CTX_BCD_OP1);

                rt_patch_here(b, join_q, base12);
                S370_SR(b, 6u, 7u);
                /* For DIDIV (op==5), truncate fractional digits to scale 0 */
                S370_LA(b, 0u, 0u, 0u, 5u);
                S370_CR(b, 3u, 0u);
                {
                    uint32_t not_idiv = rt_br_placeholder(b, CC_NE);
                    S370_LTR(b, 6u, 6u);
                    {
                        uint32_t sc0 = rt_br_placeholder(b, CC_LE);
                        S370_LA(b, 8u, 0u, 0u, 64u);
                        S370_SR(b, 8u, 6u);
                        S370_SRP(b, 15u, 0u, 11u, CTX_BCD_OP1, 8u, 0u);
                        S370_SR(b, 6u, 6u);
                        rt_patch_here(b, sc0, base12);
                    }
                    rt_patch_here(b, not_idiv, base12);
                }
                /* Trim trailing fractional 0s on DDIV quotient */
                {
                    uint32_t tr_lp, tr_dn;
                    tr_lp = b->len;
                    S370_LTR(b, 6u, 6u);
                    tr_dn = rt_br_placeholder(b, CC_LE);
                    S370_TM(b, 0xF0u, 11u, CTX_BCD_OP1 + 15u);
                    {
                        uint32_t nz_d = rt_br_placeholder(b, CC_NE);
                        S370_LA(b, 8u, 0u, 0u, 63u); /* -1 in 6-bit 2's complement */
                        S370_SRP(b, 15u, 0u, 11u, CTX_BCD_OP1, 8u, 0u);
                        S370_BCTR(b, 6u, 0u);
                        S370_BC(b, CC_ALWAYS, 0u, 12u, tr_lp - base12);
                        rt_patch_here(b, nz_d, base12);
                    }
                    rt_patch_here(b, tr_dn, base12);
                }
                dp_done = rt_br_placeholder(b, CC_ALWAYS);

                rt_patch_here(b, is_rem8, base12);
                /* Remainder in OP1[8..15], scale = R6 */
                S370_ZAP(b, 15u, 7u, 11u, CTX_BCD_OP1, 11u, CTX_BCD_OP1 + 8u);
                rt_patch_here(b, rem4_dn, base12);
                rt_patch_here(b, dp_done, base12);
            }
        }
        {
            uint32_t to_store = rt_br_placeholder(b, CC_ALWAYS);

            /* -------------------------------------------------------------
             * op == 2 (DMUL): Hardware MP (Multiply Packed)!
             * If OP1 or OP2 exceeds 15 digits (upper 8 bytes != 0), round down
             * via SRP so both fit cleanly in 15 digits -> 30-digit exact MP!
             * ------------------------------------------------------------- */
            rt_patch_here(b, p3, base12);
            {
                uint32_t m1_lp, m1_ok, m2_lp, m2_ok;
                m1_lp = b->len;
                S370_CLC(b, 7u, 11u, CTX_BCD_OP1, 11u, CTX_K_PZERO);
                m1_ok = rt_br_placeholder(b, CC_EQ);
                S370_LA(b, 8u, 0u, 0u, 63u); /* -1 right shift */
                S370_SRP(b, 15u, 5u, 11u, CTX_BCD_OP1, 8u, 0u);
                S370_LTR(b, 6u, 6u);
                {
                    uint32_t s_pos = rt_br_placeholder(b, CC_LE);
                    S370_BCTR(b, 6u, 0u);
                    rt_patch_here(b, s_pos, base12);
                }
                S370_BC(b, CC_ALWAYS, 0u, 12u, m1_lp - base12);
                rt_patch_here(b, m1_ok, base12);

                m2_lp = b->len;
                S370_CLC(b, 7u, 11u, CTX_BCD_OP2, 11u, CTX_K_PZERO);
                m2_ok = rt_br_placeholder(b, CC_EQ);
                S370_LA(b, 8u, 0u, 0u, 63u);
                S370_SRP(b, 15u, 5u, 11u, CTX_BCD_OP2, 8u, 0u);
                S370_LTR(b, 7u, 7u);
                {
                    uint32_t s_pos = rt_br_placeholder(b, CC_LE);
                    S370_BCTR(b, 7u, 0u);
                    rt_patch_here(b, s_pos, base12);
                }
                S370_BC(b, CC_ALWAYS, 0u, 12u, m2_lp - base12);
                rt_patch_here(b, m2_ok, base12);
            }
            S370_MP(b, 15u, 7u, 11u, CTX_BCD_OP1, 11u, CTX_BCD_OP2 + 8u);
            S370_AR(b, 6u, 7u);

            rt_patch_here(b, store_res, base12);
            rt_patch_here(b, p6, base12);
            rt_patch_here(b, to_store, base12);
        }
    }

    /* Normalize -0 -> +0 and store CTX_BCD_OP1 + scale R6 into dst (R2) */
    S370_ZAP(b, 15u, 15u, 11u, CTX_BCD_OP1, 11u, CTX_BCD_OP1);
    S370_CLI(b, CKIND_BCD16, 2u, CVAL_OFF_KIND);
    {
        uint32_t has_b = rt_br_placeholder(b, CC_EQ);
        S370_LA(b, 1u, 0u, 0u, 16u);
        emit_call_rt(b, CTX_FN_ALLOC);
        S370_ST(b, 1u, 0u, 2u, CVAL_OFF_W0);
        S370_MVI(b, CKIND_BCD16, 2u, CVAL_OFF_KIND);
        rt_patch_here(b, has_b, base12);
    }
    S370_L(b, 1u, 0u, 2u, CVAL_OFF_W0);
    S370_MVC(b, 15u, 1u, 0u, 11u, CTX_BCD_OP1);
    S370_STC(b, 6u, 0u, 2u, CVAL_OFF_SCALE);
    S370_SR(b, 1u, 1u);
    S370_LM(b, 2u, 14u, 11u, CTX_SAVE_L3);
    S370_BR(b, 14u);

    /* ---------------------------------------------------------------------
     * 20. 64-Bit Signed Integer Multiply & Div/Mod (Pure Base-S/370 Shift-Add/Sub)
     *     rt_i64_mul: CTX_I64_A * CTX_I64_B -> (R0, R1)
     * --------------------------------------------------------------------- */
    s370_align_code4(b);
    ro->fn_i64_mul = b->len;
    S370_STM(b, 2u, 14u, 11u, CTX_SAVE_LEAF);
    S370_BALR(b, 12u, 0u);
    base12 = b->len;
    S370_LM(b, 2u, 3u, 11u, CTX_I64_A_HI); /* (R2,R3) = A */
    S370_LM(b, 4u, 5u, 11u, CTX_I64_B_HI); /* (R4,R5) = B */
    S370_SR(b, 6u, 6u);
    S370_SR(b, 7u, 7u); /* (R6,R7) = product = 0 */
    S370_LA(b, 8u, 0u, 0u, 64u);
    loop_top = b->len;
    S370_LA(b, 9u, 0u, 0u, 1u);
    S370_NR(b, 9u, 5u);
    p1 = rt_br_placeholder(b, CC_EQ);
    S370_ALR(b, 7u, 3u);
    p2 = rt_br_placeholder(b, CC_ALR_NO_CARRY);
    S370_LA(b, 9u, 0u, 0u, 1u);
    S370_AR(b, 6u, 9u);
    rt_patch_here(b, p2, base12);
    S370_AR(b, 6u, 2u);
    rt_patch_here(b, p1, base12);
    S370_SLDL(b, 2u, 0u, 1u);
    S370_SRDL(b, 4u, 0u, 1u);
    S370_BCT(b, 8u, 0u, 12u, loop_top - base12);
    S370_LR(b, 0u, 6u);
    S370_LR(b, 1u, 7u);
    S370_LM(b, 2u, 14u, 11u, CTX_SAVE_LEAF);
    S370_BR(b, 14u);

    /* ---------------------------------------------------------------------
     * 21. rt_i64_divmod: CTX_I64_A /% CTX_I64_B, R0 = want_rem(0/1) -> (R0, R1)
     * --------------------------------------------------------------------- */
    s370_align_code4(b);
    ro->fn_i64_divmod = b->len;
    S370_STM(b, 2u, 14u, 11u, CTX_SAVE_LEAF);
    S370_BALR(b, 12u, 0u);
    base12 = b->len;
    S370_LR(b, 10u, 0u); /* want_rem */
    S370_LM(b, 2u, 3u, 11u, CTX_I64_A_HI);
    S370_LM(b, 4u, 5u, 11u, CTX_I64_B_HI);
    /* Check B == 0 */
    S370_LR(b, 0u, 4u);
    S370_OR(b, 0u, 5u);
    p1 = rt_br_placeholder(b, CC_NE);
    S370_LA(b, 0u, 0u, 0u, RXSIGNAL_DIVISION_BY_ZERO);
    emit_call_rt(b, CTX_FN_PANIC);
    rt_patch_here(b, p1, base12);

    /* Fast 32-bit hardware S/370 DR when both A and B fit in signed 32-bit! */
    S370_LR(b, 0u, 3u); S370_SRA(b, 0u, 0u, 31u); S370_CR(b, 0u, 2u);
    p2 = rt_br_placeholder(b, CC_NE);
    S370_LR(b, 0u, 5u); S370_SRA(b, 0u, 0u, 31u); S370_CR(b, 0u, 4u);
    p3 = rt_br_placeholder(b, CC_NE);
    /* Guard INT32_MIN / -1 */
    S370_C(b, 3u, 0u, 11u, CTX_K_SIGN32);
    p4 = rt_br_placeholder(b, CC_NE);
    S370_C(b, 5u, 0u, 11u, CTX_K_M1);
    p5 = rt_br_placeholder(b, CC_EQ);
    rt_patch_here(b, p4, base12);
    /* Hardware DR (R6,R7) / R5 -> R6 = rem, R7 = quot! */
    S370_LR(b, 6u, 2u);
    S370_LR(b, 7u, 3u);
    S370_DR(b, 6u, 5u);
    S370_LTR(b, 10u, 10u);
    p6 = rt_br_placeholder(b, CC_NE);
    S370_LR(b, 1u, 7u);
    {
        uint32_t d_sxt = rt_br_placeholder(b, CC_ALWAYS);
        rt_patch_here(b, p6, base12);
        S370_LR(b, 1u, 6u);
        rt_patch_here(b, d_sxt, base12);
    }
    S370_LR(b, 0u, 1u);
    S370_SRA(b, 0u, 0u, 31u);
    {
        uint32_t d_ret = rt_br_placeholder(b, CC_ALWAYS);

        /* General 64-bit unsigned restoring division with sign restoration */
        rt_patch_here(b, p2, base12);
        rt_patch_here(b, p3, base12);
        rt_patch_here(b, p5, base12);
        {
            uint32_t a_pos, b_pos, div_lp, no_sub, q_pos, r_pos, sel_r;
            S370_SR(b, 9u, 9u); /* bit0 = neg_a, bit1 = neg_b */
            S370_LTR(b, 2u, 2u);
            a_pos = rt_br_placeholder(b, CC_GE);
            S370_LA(b, 9u, 0u, 0u, 1u);
            /* negate (R2,R3): ~(R2,R3) + 1 */
            S370_X(b, 2u, 0u, 11u, CTX_K_M1);
            S370_X(b, 3u, 0u, 11u, CTX_K_M1);
            S370_AL(b, 3u, 0u, 11u, CTX_K_ONE);
            {
                uint32_t nc = rt_br_placeholder(b, CC_ALR_NO_CARRY);
                S370_A(b, 2u, 0u, 11u, CTX_K_ONE);
                rt_patch_here(b, nc, base12);
            }
            rt_patch_here(b, a_pos, base12);

            S370_LTR(b, 4u, 4u);
            b_pos = rt_br_placeholder(b, CC_GE);
            S370_LA(b, 0u, 0u, 0u, 2u);
            S370_OR(b, 9u, 0u);
            S370_X(b, 4u, 0u, 11u, CTX_K_M1);
            S370_X(b, 5u, 0u, 11u, CTX_K_M1);
            S370_AL(b, 5u, 0u, 11u, CTX_K_ONE);
            {
                uint32_t nc = rt_br_placeholder(b, CC_ALR_NO_CARRY);
                S370_A(b, 4u, 0u, 11u, CTX_K_ONE);
                rt_patch_here(b, nc, base12);
            }
            rt_patch_here(b, b_pos, base12);

            /* (R6,R7) = rem = 0, (R2,R3) = dividend/quotient, (R4,R5) = divisor */
            S370_SR(b, 6u, 6u);
            S370_SR(b, 7u, 7u);
            S370_LA(b, 8u, 0u, 0u, 64u);
            div_lp = b->len;
            S370_SLDL(b, 6u, 0u, 1u);
            S370_LTR(b, 2u, 2u);
            {
                uint32_t msb0 = rt_br_placeholder(b, CC_GE);
                S370_O(b, 7u, 0u, 11u, CTX_K_ONE);
                rt_patch_here(b, msb0, base12);
            }
            S370_SLDL(b, 2u, 0u, 1u);
            /* if (R6,R7) >=u (R4,R5): (R6,R7) -= (R4,R5); R3 |= 1 */
            S370_CLR(b, 6u, 4u);
            no_sub = rt_br_placeholder(b, CC_LT);
            {
                uint32_t gt_ok = rt_br_placeholder(b, CC_GT);
                uint32_t lt2;
                S370_CLR(b, 7u, 5u);
                lt2 = rt_br_placeholder(b, CC_LT);
                rt_patch_here(b, gt_ok, base12);
                S370_SLR(b, 7u, 5u);
                {
                    uint32_t nb = rt_br_placeholder(b, CC_SLR_NO_BORROW);
                    S370_S(b, 6u, 0u, 11u, CTX_K_ONE);
                    rt_patch_here(b, nb, base12);
                }
                S370_SR(b, 6u, 4u);
                S370_O(b, 3u, 0u, 11u, CTX_K_ONE);
                rt_patch_here(b, lt2, base12);
            }
            rt_patch_here(b, no_sub, base12);
            S370_BCT(b, 8u, 0u, 12u, div_lp - base12);

            S370_LTR(b, 10u, 10u);
            sel_r = rt_br_placeholder(b, CC_NE);
            /* Return quotient (R2,R3), sign = (neg_a ^ neg_b) -> R9 == 1 or 2 */
            S370_LR(b, 0u, 2u);
            S370_LR(b, 1u, 3u);
            S370_LTR(b, 9u, 9u);
            q_pos = rt_br_placeholder(b, CC_EQ);
            S370_LA(b, 8u, 0u, 0u, 3u);
            S370_CR(b, 9u, 8u);
            {
                uint32_t both_neg = rt_br_placeholder(b, CC_EQ);
                S370_X(b, 0u, 0u, 11u, CTX_K_M1);
                S370_X(b, 1u, 0u, 11u, CTX_K_M1);
                S370_AL(b, 1u, 0u, 11u, CTX_K_ONE);
                {
                    uint32_t nc = rt_br_placeholder(b, CC_ALR_NO_CARRY);
                    S370_A(b, 0u, 0u, 11u, CTX_K_ONE);
                    rt_patch_here(b, nc, base12);
                }
                rt_patch_here(b, both_neg, base12);
            }
            rt_patch_here(b, q_pos, base12);
            {
                uint32_t q_dn = rt_br_placeholder(b, CC_ALWAYS);
                rt_patch_here(b, sel_r, base12);
                /* Return remainder (R6,R7), sign = neg_a (R9 & 1) */
                S370_LR(b, 0u, 6u);
                S370_LR(b, 1u, 7u);
                S370_LA(b, 8u, 0u, 0u, 1u);
                S370_NR(b, 9u, 8u);
                r_pos = rt_br_placeholder(b, CC_EQ);
                S370_X(b, 0u, 0u, 11u, CTX_K_M1);
                S370_X(b, 1u, 0u, 11u, CTX_K_M1);
                S370_AL(b, 1u, 0u, 11u, CTX_K_ONE);
                {
                    uint32_t nc = rt_br_placeholder(b, CC_ALR_NO_CARRY);
                    S370_A(b, 0u, 0u, 11u, CTX_K_ONE);
                    rt_patch_here(b, nc, base12);
                }
                rt_patch_here(b, r_pos, base12);
                rt_patch_here(b, q_dn, base12);
            }
        }
        rt_patch_here(b, d_ret, base12);
    }
    S370_LM(b, 2u, 14u, 11u, CTX_SAVE_LEAF);
    S370_BR(b, 14u);

    /* ---------------------------------------------------------------------
     * 22. 1-Based Object / Array Attribute Helpers:
     *     rt_obj_attrs: R1 = obj cms_val*, R0 = target/min count
     *     rt_obj_sel  : R1 = obj cms_val*, R0 = 1-based idx -> R1 = cms_val*
     * --------------------------------------------------------------------- */
    s370_align_code4(b);
    ro->fn_obj_attrs = b->len;
    S370_STM(b, 2u, 14u, 11u, CTX_SAVE_L1);
    S370_BALR(b, 12u, 0u);
    base12 = b->len;
    S370_LR(b, 2u, 1u); /* obj */
    S370_LR(b, 3u, 0u); /* count */
    S370_LR(b, 10u, 14u);
    S370_LTR(b, 3u, 3u);
    p1 = rt_br_placeholder(b, CC_GE);
    S370_LA(b, 0u, 0u, 0u, RXSIGNAL_OUT_OF_RANGE);
    emit_call_rt(b, CTX_FN_PANIC);
    rt_patch_here(b, p1, base12);

    S370_CLI(b, CKIND_OBJ, 2u, CVAL_OFF_KIND);
    p2 = rt_br_placeholder(b, CC_EQ);
    S370_MVI(b, CKIND_OBJ, 2u, CVAL_OFF_KIND);
    S370_SR(b, 0u, 0u);
    S370_STH(b, 0u, 0u, 2u, CVAL_OFF_LEN);
    S370_ST(b, 0u, 0u, 2u, CVAL_OFF_W0);
    rt_patch_here(b, p2, base12);

    S370_LH(b, 4u, 0u, 2u, CVAL_OFF_LEN); /* old count */
    S370_CR(b, 3u, 4u);
    p3 = rt_br_placeholder(b, CC_LE);
    /* Allocate pointer array (R3 * 4) + (R3 - R4) * 16 cms_val cells */
    S370_LR(b, 1u, 3u);
    S370_SLL(b, 1u, 0u, 2u);
    emit_call_rt(b, CTX_FN_ALLOC);
    S370_LR(b, 5u, 1u); /* new ptr array */
    S370_L(b, 6u, 0u, 2u, CVAL_OFF_W0); /* old ptr array */
    /* Copy existing pointers 0..R4-1 */
    S370_SR(b, 7u, 7u);
    loop_top = b->len;
    S370_CR(b, 7u, 4u);
    p4 = rt_br_placeholder(b, CC_GE);
    S370_LR(b, 8u, 7u);
    S370_SLL(b, 8u, 0u, 2u);
    S370_L(b, 9u, 8u, 6u, 0u);
    S370_ST(b, 9u, 8u, 5u, 0u);
    S370_LA(b, 7u, 0u, 7u, 1u);
    S370_BC(b, CC_ALWAYS, 0u, 12u, loop_top - base12);
    rt_patch_here(b, p4, base12);
    /* Allocate new 16-byte cms_val cells for R4..R3-1 */
    {
        uint32_t nl = b->len, nd;
        S370_CR(b, 7u, 3u);
        nd = rt_br_placeholder(b, CC_GE);
        S370_LA(b, 1u, 0u, 0u, CVAL_BYTES);
        emit_call_rt(b, CTX_FN_ALLOC);
        S370_XC(b, 15u, 1u, 0u, 1u, 0u);
        S370_LR(b, 8u, 7u);
        S370_SLL(b, 8u, 0u, 2u);
        S370_ST(b, 1u, 8u, 5u, 0u);
        S370_LA(b, 7u, 0u, 7u, 1u);
        S370_BC(b, CC_ALWAYS, 0u, 12u, nl - base12);
        rt_patch_here(b, nd, base12);
    }
    S370_ST(b, 5u, 0u, 2u, CVAL_OFF_W0);
    S370_STH(b, 3u, 0u, 2u, CVAL_OFF_LEN);
    rt_patch_here(b, p3, base12);
    S370_LM(b, 2u, 14u, 11u, CTX_SAVE_L1);
    S370_BR(b, 14u);

    s370_align_code4(b);
    ro->fn_obj_sel = b->len;
    S370_STM(b, 2u, 14u, 11u, CTX_SAVE_LEAF);
    S370_BALR(b, 12u, 0u);
    base12 = b->len;
    S370_LTR(b, 1u, 1u);
    p1 = rt_br_placeholder(b, CC_EQ);
    S370_CLI(b, CKIND_OBJ, 1u, CVAL_OFF_KIND);
    p2 = rt_br_placeholder(b, CC_NE);
    S370_LTR(b, 0u, 0u);
    p3 = rt_br_placeholder(b, CC_LE);
    S370_CH(b, 0u, 0u, 1u, CVAL_OFF_LEN);
    p4 = rt_br_placeholder(b, CC_GT);
    S370_BCTR(b, 0u, 0u);
    S370_SLL(b, 0u, 0u, 2u);
    S370_L(b, 1u, 0u, 1u, CVAL_OFF_W0);
    S370_L(b, 1u, 0u, 1u, 0u);
    S370_LM(b, 2u, 14u, 11u, CTX_SAVE_LEAF);
    S370_BR(b, 14u);
    rt_patch_here(b, p1, base12);
    rt_patch_here(b, p2, base12);
    rt_patch_here(b, p3, base12);
    rt_patch_here(b, p4, base12);
    S370_LA(b, 0u, 0u, 0u, RXSIGNAL_OUT_OF_RANGE);
    emit_call_rt(b, CTX_FN_PANIC);
}

/* =========================================================================
 * Poletto-Sarkar Linear-Scan S/370 GPR Allocator (R2..R10)
 * ========================================================================= */
typedef struct s370_vreg_info {
    uint8_t  is_unboxed;
    uint8_t  is_narrow32; /* 1 = single 32-bit GPR, 0 = 64-bit even-odd pair */
    uint8_t  in_reg;      /* 1 = allocated in R2..R10, 0 = frame spill slot */
    uint8_t  phys_reg;    /* single GPR 2..10, or even GPR 2,4,6,8 for pair */
    uint32_t first_pos;
    uint32_t last_pos;
    uint32_t def_count;
    uint32_t loop_weight;
    uint32_t spill_off;   /* R13-relative 8-byte spill slot offset */
} s370_vreg_info;

typedef struct s370_alloc_stats {
    uint32_t single_allocs;
    uint32_t pair_allocs;
    uint32_t bct_emitted;
    uint16_t proc_reg_mask;
} s370_alloc_stats;

static void touch_vreg(s370_vreg_info *vr, uint32_t n_slots, uint32_t r,
                       uint32_t pos, int is_def, int in_loop) {
    if (r >= n_slots || !vr[r].is_unboxed) return;
    if (pos < vr[r].first_pos) vr[r].first_pos = pos;
    if (pos > vr[r].last_pos)  vr[r].last_pos  = pos;
    if (is_def) vr[r].def_count++;
    vr[r].loop_weight += in_loop ? 10u : 1u;
}

static int fits_safe_i32(int64_t v) {
    return v >= -2147400000LL && v <= 2147400000LL;
}

static void s370_allocate_proc_registers(const rxvm_auto_proc_desc *d,
                                         s370_vreg_info *vr,
                                         uint32_t n_slots,
                                         uint32_t spill_base_off,
                                         uint32_t *out_spill_bytes,
                                         s370_alloc_stats *stats) {
    uint32_t r, i, k;
    uint8_t *in_loop = NULL;
    uint32_t *order = NULL;
    uint32_t iv_cnt = 0u;
    uint16_t free_mask = 0x07FCu; /* bits 2..10 = R2..R10 */
    uint32_t active[16];
    uint32_t active_cnt = 0u;
    uint32_t cur_spill = spill_base_off;

    for (r = 0u; r < n_slots; r++) {
        memset(&vr[r], 0, sizeof(vr[r]));
        vr[r].is_unboxed = (r < d->nominal_slots && d->reg_flags &&
                            (d->reg_flags[r] & RXVM_AUTO_REG_UNBOXED) != 0u) ? 1u : 0u;
        vr[r].is_narrow32 = vr[r].is_unboxed; /* optimistic, refined below */
        vr[r].first_pos   = UINT32_MAX;
        vr[r].last_pos    = 0u;
        if (vr[r].is_unboxed) {
            vr[r].spill_off = cur_spill;
            cur_spill += 8u;
            /* Formal args are live from entry instruction 0 */
            if (r >= d->arg_reg && (r - d->arg_reg) < d->min_args) {
                vr[r].first_pos = 0u;
                vr[r].last_pos  = 0u;
                vr[r].is_narrow32 = 0u; /* formal rxinteger param may carry full 64-bit */
            }
        }
    }
    *out_spill_bytes = cur_spill - spill_base_off;
    if (d->inst_count == 0u) return;

    in_loop = (uint8_t *)calloc(d->inst_count, 1u);
    if (in_loop) {
        for (i = 0u; i < d->inst_count; i++) {
            const rxvm_auto_inst *ins = &d->insts[i];
            rxvm_auto_op op = (rxvm_auto_op)ins->op;
            if ((op == AUTO_OP_JUMP || op == AUTO_OP_UNLINKBR || op == AUTO_OP_BCTP ||
                 op == AUTO_OP_BCF || op == AUTO_OP_BRF || op == AUTO_OP_BRT ||
                 op == AUTO_OP_BR_CMP_RR || op == AUTO_OP_BR_CMP_RI) &&
                ins->target0 <= i && ins->target0 < d->inst_count) {
                for (k = ins->target0; k <= i; k++) in_loop[k] = 1u;
            }
        }
    }

    /* Pass 1A: Liveness & narrow 32-bit scalar / loop-induction proof */
    for (i = 0u; i < d->inst_count; i++) {
        const rxvm_auto_inst *ins = &d->insts[i];
        int lp = in_loop ? (int)in_loop[i] : 0;
        switch ((rxvm_auto_op)ins->op) {
            case AUTO_OP_LOAD_INT:
                touch_vreg(vr, n_slots, ins->r0, i, 1, lp);
                if (ins->r0 < n_slots && !fits_safe_i32(ins->imm))
                    vr[ins->r0].is_narrow32 = 0u;
                break;
            case AUTO_OP_NULL_INT:
                touch_vreg(vr, n_slots, ins->r0, i, 1, lp);
                break;
            case AUTO_OP_ICOPY:
                touch_vreg(vr, n_slots, ins->r1, i, 0, lp);
                touch_vreg(vr, n_slots, ins->r0, i, 1, lp);
                if (ins->r0 < n_slots && (ins->r1 >= n_slots || !vr[ins->r1].is_unboxed || !vr[ins->r1].is_narrow32))
                    vr[ins->r0].is_narrow32 = 0u;
                break;
            case AUTO_OP_BTOI:
                touch_vreg(vr, n_slots, (ins->flags & 1u) ? ins->r1 : ins->r0, i, 0, lp);
                touch_vreg(vr, n_slots, ins->r0, i, 1, lp);
                break;
            case AUTO_OP_NOT:
                touch_vreg(vr, n_slots, ins->r1, i, 0, lp);
                touch_vreg(vr, n_slots, ins->r0, i, 1, lp);
                break;
            case AUTO_OP_INC_IMM:
                touch_vreg(vr, n_slots, ins->r0, i, 0, lp);
                touch_vreg(vr, n_slots, ins->r0, i, 1, lp);
                if (ins->r0 < n_slots && (ins->imm < -4095 || ins->imm > 4095))
                    vr[ins->r0].is_narrow32 = 0u;
                break;
            case AUTO_OP_BCTP:
                touch_vreg(vr, n_slots, ins->r0, i, 0, lp);
                touch_vreg(vr, n_slots, ins->r0, i, 1, lp);
                break;
            case AUTO_OP_BCF:
                touch_vreg(vr, n_slots, ins->r0, i, 0, lp);
                touch_vreg(vr, n_slots, ins->r0, i, 1, lp);
                if (ins->r1 != UINT32_MAX) {
                    touch_vreg(vr, n_slots, ins->r1, i, 0, lp);
                    touch_vreg(vr, n_slots, ins->r1, i, 1, lp);
                }
                break;
            case AUTO_OP_ALU_RRR:
            case AUTO_OP_ALU_RRI:
            case AUTO_OP_ALU_RIR:
                if (ins->op != AUTO_OP_ALU_RIR) touch_vreg(vr, n_slots, ins->r1, i, 0, lp);
                if (ins->op != AUTO_OP_ALU_RRI) touch_vreg(vr, n_slots, ins->r2, i, 0, lp);
                touch_vreg(vr, n_slots, ins->r0, i, 1, lp);
                if (ins->r0 < n_slots) {
                    /* Only boolean & bounded +/- small-imm loop steps stay narrow 32-bit;
                     * general ADD/SUB/MUL/DIV/SHL use full 64-bit pair to preserve overflow/range! */
                    if (ins->subop == AUTO_ALU_LAND || ins->subop == AUTO_ALU_LOR) {
                        /* boolean 0/1 fits in 32-bit */
                    } else if (ins->op == AUTO_OP_ALU_RRI &&
                               (ins->subop == AUTO_ALU_ADD || ins->subop == AUTO_ALU_SUB) &&
                               ins->r0 == ins->r1 && ins->imm >= -1024 && ins->imm <= 1024) {
                        /* candidate bounded loop counter; verified in Pass 1B below */
                    } else {
                        vr[ins->r0].is_narrow32 = 0u;
                    }
                }
                break;
            case AUTO_OP_CMP_RRR:
            case AUTO_OP_CMP_RRI:
            case AUTO_OP_CMP_RIR:
                if (ins->op != AUTO_OP_CMP_RIR) touch_vreg(vr, n_slots, ins->r1, i, 0, lp);
                if (ins->op != AUTO_OP_CMP_RRI) touch_vreg(vr, n_slots, ins->r2, i, 0, lp);
                touch_vreg(vr, n_slots, ins->r0, i, 1, lp);
                break;
            case AUTO_OP_BRF:
            case AUTO_OP_BRT:
            case AUTO_OP_BRTF:
                touch_vreg(vr, n_slots, ins->r0, i, 0, lp);
                break;
            case AUTO_OP_BR_CMP_RR:
                touch_vreg(vr, n_slots, ins->r0, i, 0, lp);
                touch_vreg(vr, n_slots, ins->r1, i, 0, lp);
                break;
            case AUTO_OP_BR_CMP_RI:
                touch_vreg(vr, n_slots, ins->r0, i, 0, lp);
                if (ins->r0 < n_slots && !fits_safe_i32(ins->imm))
                    vr[ins->r0].is_narrow32 = 0u;
                break;
            case AUTO_OP_RET_REG:
                touch_vreg(vr, n_slots, ins->r0, i, 0, lp);
                break;
            case AUTO_OP_STRLEN:
            case AUTO_OP_BLEN_REG:
            case AUTO_OP_GETATTRS:
            case AUTO_OP_GETNUM:
            case AUTO_OP_IS_INIT:
            case AUTO_OP_SEQ_CONST:
            case AUTO_OP_REQ_FAST_CONST:
            case AUTO_OP_REFVALID:
            case AUTO_OP_REFSAME:
                touch_vreg(vr, n_slots, ins->r0, i, 1, lp);
                break;
            case AUTO_OP_CALL_DIRECT:
                if (ins->subop != AUTO_CALL_FIXED) touch_vreg(vr, n_slots, ins->r1, i, 0, lp);
                if (ins->r0 != UINT32_MAX) {
                    touch_vreg(vr, n_slots, ins->r0, i, 1, lp);
                    if (ins->r0 < n_slots) vr[ins->r0].is_narrow32 = 0u;
                }
                break;
            case AUTO_OP_DEC_RRR:
            case AUTO_OP_DEC_LIT:
                if ((ins->flags & 4u) && ins->r0 != UINT32_MAX)
                    touch_vreg(vr, n_slots, ins->r0, i, 1, lp);
                break;
            default:
                touch_vreg(vr, n_slots, ins->r0, i, 1, lp);
                touch_vreg(vr, n_slots, ins->r1, i, 0, lp);
                touch_vreg(vr, n_slots, ins->r2, i, 0, lp);
                touch_vreg(vr, n_slots, ins->r3, i, 0, lp);
                if (ins->r0 < n_slots) vr[ins->r0].is_narrow32 = 0u;
                break;
        }
    }

    /* Pass 1B: Extend intervals across enclosing backward loop back-edges, and
     * verify any narrow32 register mutated inside a loop is guarded by a 32-bit bound */
    for (i = 0u; i < d->inst_count; i++) {
        const rxvm_auto_inst *ins = &d->insts[i];
        rxvm_auto_op op = (rxvm_auto_op)ins->op;
        if ((op == AUTO_OP_JUMP || op == AUTO_OP_UNLINKBR || op == AUTO_OP_BCTP ||
             op == AUTO_OP_BCF || op == AUTO_OP_BRF || op == AUTO_OP_BRT ||
             op == AUTO_OP_BR_CMP_RR || op == AUTO_OP_BR_CMP_RI) &&
            ins->target0 <= i && ins->target0 < d->inst_count) {
            uint32_t hdr = ins->target0;
            for (r = 0u; r < n_slots; r++) {
                if (vr[r].is_unboxed && vr[r].first_pos <= hdr && vr[r].last_pos >= hdr) {
                    if (vr[r].last_pos < i) vr[r].last_pos = i;
                }
            }
        }
    }
    /* Propagate narrow32 dependencies: if r is incremented in a loop, require an explicit
     * 32-bit comparison or BCF on r so an unbounded loop cannot silently wrap at 32 bits */
    for (r = 0u; r < n_slots; r++) {
        if (vr[r].is_unboxed && vr[r].is_narrow32 && vr[r].def_count > 1u) {
            int has_bound = 0;
            for (i = 0u; i < d->inst_count; i++) {
                const rxvm_auto_inst *ins = &d->insts[i];
                if (ins->op == AUTO_OP_BCF && ins->r0 == r) { has_bound = 1; break; }
                if (ins->op == AUTO_OP_BR_CMP_RI &&
                    ins->imm >= -1000000000LL && ins->imm <= 1000000000LL) {
                    if (ins->r0 == r) { has_bound = 1; break; }
                    if (i > 0u && d->insts[i - 1u].op == AUTO_OP_ICOPY &&
                        d->insts[i - 1u].r0 == ins->r0 && d->insts[i - 1u].r1 == r) {
                        has_bound = 1;
                        break;
                    }
                }
                if (ins->op == AUTO_OP_BR_CMP_RR &&
                    ((ins->r0 == r && ins->r1 < n_slots && vr[ins->r1].is_narrow32) ||
                     (ins->r1 == r && ins->r0 < n_slots && vr[ins->r0].is_narrow32))) {
                    has_bound = 1; break;
                }
            }
            if (!has_bound) vr[r].is_narrow32 = 0u;
        }
    }

    free(in_loop);

    /* Pass 2: Poletto-Sarkar Linear-Scan Allocation over R2..R10 */
    order = (uint32_t *)malloc((size_t)(n_slots ? n_slots : 1u) * sizeof(uint32_t));
    if (!order) return;
    for (r = 0u; r < n_slots; r++) {
        if (vr[r].is_unboxed && vr[r].first_pos != UINT32_MAX) {
            order[iv_cnt++] = r;
        }
    }
    /* Insertion sort by first_pos ascending */
    for (i = 1u; i < iv_cnt; i++) {
        uint32_t key = order[i];
        uint32_t j = i;
        while (j > 0u && vr[order[j - 1u]].first_pos > vr[key].first_pos) {
            order[j] = order[j - 1u];
            j--;
        }
        order[j] = key;
    }

    for (i = 0u; i < iv_cnt; i++) {
        uint32_t cur = order[i];
        uint32_t w = 0u;
        /* Expire finished intervals */
        for (k = 0u; k < active_cnt; k++) {
            uint32_t ar = active[k];
            if (vr[ar].last_pos < vr[cur].first_pos) {
                if (vr[ar].is_narrow32) {
                    free_mask |= (uint16_t)(1u << vr[ar].phys_reg);
                } else {
                    free_mask |= (uint16_t)(3u << vr[ar].phys_reg);
                }
            } else {
                active[w++] = ar;
            }
        }
        active_cnt = w;

        if (vr[cur].is_narrow32) {
            /* Allocate highest available single GPR from R10 down to R2 so low
             * even-odd pairs (R2,R3)..(R8,R9) stay contiguous for 64-bit values! */
            int pr;
            for (pr = 10; pr >= 2; pr--) {
                if (free_mask & (1u << (unsigned)pr)) {
                    free_mask &= (uint16_t)~(1u << (unsigned)pr);
                    vr[cur].in_reg   = 1u;
                    vr[cur].phys_reg = (uint8_t)pr;
                    active[active_cnt++] = cur;
                    stats->single_allocs++;
                    stats->proc_reg_mask |= (uint16_t)(1u << (unsigned)pr);
                    break;
                }
            }
        } else {
            /* Allocate lowest available even-odd GPR pair (2,3), (4,5), (6,7), (8,9) */
            unsigned pr;
            for (pr = 2u; pr <= 8u; pr += 2u) {
                if ((free_mask & (3u << pr)) == (3u << pr)) {
                    free_mask &= (uint16_t)~(3u << pr);
                    vr[cur].in_reg   = 1u;
                    vr[cur].phys_reg = (uint8_t)pr;
                    active[active_cnt++] = cur;
                    stats->pair_allocs++;
                    stats->proc_reg_mask |= (uint16_t)(3u << pr);
                    break;
                }
            }
        }
    }
    free(order);
}

/* =========================================================================
 * Per-Procedure S/370 Native Machine-Code Emitter
 * ========================================================================= */
typedef struct s370_br_fixup {
    uint32_t ins_off;
    uint32_t chunk_anchor;
    uint32_t target_ir_idx;
    uint8_t  is_long_reloc; /* 1 = 32-bit literal target, 0 = 12-bit RX BC/BCT */
} s370_br_fixup;

typedef struct s370_proc_ctx {
    const rxnano_forge_unit     *unit;
    const rxvm_auto_proc_desc   *d;
    uint32_t                     mod_idx;
    uint32_t                     mod_global_base;
    uint32_t                     n_slots;
    uint32_t                     max_formal;
    uint32_t                     off_cargs;    /* +72: 32 * 4 = 128 B outgoing arg ptrs */
    uint32_t                     off_spills;   /* 8 B per unboxed vreg */
    uint32_t                     off_pslots;   /* 4 B * n_slots pointer table */
    uint32_t                     off_owned;    /* 16 B * owned_locals cms_val storage */
    uint32_t                     off_ret_tmp;  /* 16 B scratch cms_val for calls */
    uint32_t                     frame_bytes;
    int                          multi_chunk;
    s370_vreg_info              *vr;
    uint32_t                    *ir_code_off;
    s370_br_fixup               *br_fixes;
    uint32_t                     br_cnt;
    uint32_t                     br_cap;
} s370_proc_ctx;

static uint32_t intern_rodata(s370_buf *rodata, const void *bytes, uint32_t len) {
    uint32_t off;
    s370_align_data(rodata, 4u);
    off = rodata->len;
    if (len > 0u && bytes) s370_emit_bytes(rodata, bytes, len);
    s370_emit_zeros(rodata, 1u);
    return off;
}

static void record_br_fix(s370_proc_ctx *pc, uint32_t ins_off, uint32_t anchor,
                          uint32_t tgt_idx, uint8_t is_long) {
    if (pc->br_cnt == pc->br_cap) {
        uint32_t nc = pc->br_cap ? pc->br_cap * 2u : 64u;
        s370_br_fixup *nf = (s370_br_fixup *)realloc(pc->br_fixes, nc * sizeof(*nf));
        if (!nf) return;
        pc->br_fixes = nf;
        pc->br_cap = nc;
    }
    pc->br_fixes[pc->br_cnt].ins_off       = ins_off;
    pc->br_fixes[pc->br_cnt].chunk_anchor  = anchor;
    pc->br_fixes[pc->br_cnt].target_ir_idx = tgt_idx;
    pc->br_fixes[pc->br_cnt].is_long_reloc = is_long;
    pc->br_cnt++;
}

static void emit_proc_branch(s370_buf *b, s370_chunk_mgr *cm, s370_proc_ctx *pc,
                             unsigned mask, uint32_t tgt_ir_idx) {
    if (!pc->multi_chunk) {
        uint32_t off = b->len;
        S370_BC(b, mask, 0u, 12u, 0u);
        record_br_fix(pc, off, cm->anchor_off, tgt_ir_idx, 0u);
    } else {
        /* Multi-chunk procedure: load 32-bit target address into R15 and BCR mask, R15 */
        uint16_t li;
        uint32_t l_off, lit_mark;
        chunk_ensure_room(b, cm, 16u);
        /* Reserve unique unshared fullword slot for this target IR index */
        li = (uint16_t)cm->lit_count++;
        memset(&cm->lits[li], 0, sizeof(cm->lits[li]));
        cm->lits[li].lo       = tgt_ir_idx;
        cm->lits[li].is_dw    = 0u;
        cm->lits[li].is_reloc = 1u;
        cm->lits[li].rel_kind = 4u; /* IR label fixup */
        cm->lit_bytes += 4u;
        l_off = b->len;
        S370_L(b, 15u, 0u, 12u, 0u);
        lit_mark = cm->patch_count;
        cm->patches[lit_mark].ins_off = l_off;
        cm->patches[lit_mark].lit_idx = li;
        cm->patch_count++;
        S370_BCR(b, mask, 15u);
    }
}

/* Load pointer to boxed cms_val slot r into r_ptr (must not clobber R2..R10) */
static void emit_load_slot_ptr(s370_buf *b, s370_chunk_mgr *cm,
                               const s370_proc_ctx *pc, uint32_t r, unsigned r_ptr) {
    if (r < pc->n_slots) {
        emit_frame_load32(b, cm, r_ptr, pc->off_pslots + r * 4u, 15u);
    } else {
        S370_LA(b, r_ptr, 0u, 11u, CTX_OMITTED_VAL);
    }
}

/* Ensure slot r has a backing cms_val* in p_slots[r] (for unboxed registers passed to helpers) */
static void emit_materialize_slot_ptr(s370_buf *b, s370_chunk_mgr *cm,
                                      const s370_proc_ctx *pc, uint32_t r, unsigned r_ptr) {
    if (r < pc->n_slots && pc->vr[r].is_unboxed) {
        /* Box current register/spill integer value into its dedicated per-slot cell.
         * Never use R0 as a base register (B=0 means 0 in S/370) or clobber breg with R0! */
        unsigned breg = (r_ptr == 0u) ? 1u : r_ptr;
        uint32_t box_off = pc->off_owned + r * CVAL_BYTES;
        emit_frame_addr(b, cm, breg, box_off);
        if (pc->vr[r].in_reg) {
            if (pc->vr[r].is_narrow32) {
                unsigned pr = pc->vr[r].phys_reg;
                S370_LR(b, 0u, pr);
                S370_SRA(b, 0u, 0u, 31u);
                S370_ST(b, 0u, 0u, breg, CVAL_OFF_W0);
                S370_ST(b, pr, 0u, breg, CVAL_OFF_W1);
            } else {
                unsigned pe = pc->vr[r].phys_reg;
                S370_STM(b, pe, pe + 1u, breg, CVAL_OFF_W0);
            }
        } else {
            emit_frame_load32(b, cm, 0u, pc->vr[r].spill_off, 15u);
            S370_ST(b, 0u, 0u, breg, CVAL_OFF_W0);
            emit_frame_load32(b, cm, 0u, pc->vr[r].spill_off + 4u, 15u);
            S370_ST(b, 0u, 0u, breg, CVAL_OFF_W1);
        }
        S370_MVI(b, CKIND_INT64, breg, CVAL_OFF_KIND);
        S370_MVI(b, 0u, breg, CVAL_OFF_SCALE);
        emit_frame_store32(b, cm, breg, pc->off_pslots + r * 4u, 15u);
        if (r_ptr == 0u) S370_LR(b, 0u, breg);
        return;
    }
    emit_load_slot_ptr(b, cm, pc, r, r_ptr);
}

/* Read virtual register r as 64-bit integer into (r_hi, r_lo) */
static void emit_read_i64(s370_buf *b, s370_chunk_mgr *cm,
                          const s370_proc_ctx *pc, uint32_t r,
                          unsigned r_hi, unsigned r_lo) {
    if (r < pc->n_slots && pc->vr[r].is_unboxed) {
        if (pc->vr[r].in_reg) {
            if (pc->vr[r].is_narrow32) {
                unsigned pr = pc->vr[r].phys_reg;
                if (r_lo != pr) S370_LR(b, r_lo, pr);
                S370_LR(b, r_hi, pr);
                S370_SRA(b, r_hi, 0u, 31u);
            } else {
                unsigned pe = pc->vr[r].phys_reg;
                if (r_hi != pe)      S370_LR(b, r_hi, pe);
                if (r_lo != pe + 1u) S370_LR(b, r_lo, pe + 1u);
            }
        } else {
            emit_frame_load32(b, cm, r_hi, pc->vr[r].spill_off, 15u);
            emit_frame_load32(b, cm, r_lo, pc->vr[r].spill_off + 4u, 15u);
        }
        return;
    }
    emit_load_slot_ptr(b, cm, pc, r, 1u);
    emit_call_rt(b, CTX_FN_GET_I64);
    if (r_hi != 0u) S370_LR(b, r_hi, 0u);
    if (r_lo != 1u) S370_LR(b, r_lo, 1u);
}

/* Write 64-bit integer from (r_hi, r_lo) into virtual register r */
static void emit_write_i64(s370_buf *b, s370_chunk_mgr *cm,
                           const s370_proc_ctx *pc, uint32_t r,
                           unsigned r_hi, unsigned r_lo) {
    if (r >= pc->n_slots) return;
    if (pc->vr[r].is_unboxed) {
        if (pc->vr[r].in_reg) {
            if (pc->vr[r].is_narrow32) {
                unsigned pr = pc->vr[r].phys_reg;
                if (pr != r_lo) S370_LR(b, pr, r_lo);
            } else {
                unsigned pe = pc->vr[r].phys_reg;
                if (pe != r_hi)      S370_LR(b, pe, r_hi);
                if (pe + 1u != r_lo) S370_LR(b, pe + 1u, r_lo);
            }
        } else {
            emit_frame_store32(b, cm, r_hi, pc->vr[r].spill_off, 15u);
            emit_frame_store32(b, cm, r_lo, pc->vr[r].spill_off + 4u, 15u);
        }
        return;
    }
    S370_ST(b, r_hi, 0u, 11u, CTX_TMP_I64_HI);
    S370_ST(b, r_lo, 0u, 11u, CTX_TMP_I64_LO);
    emit_load_slot_ptr(b, cm, pc, r, 1u);
    emit_call_rt(b, CTX_FN_SET_I64);
}

static void emit_reset_pslot(s370_buf *b, s370_chunk_mgr *cm,
                             const s370_proc_ctx *pc, uint32_t r) {
    if (r >= pc->n_slots) return;
    if (r < pc->d->owned_locals) {
        emit_frame_addr(b, cm, 1u, pc->off_owned + r * CVAL_BYTES);
        emit_frame_store32(b, cm, 1u, pc->off_pslots + r * 4u, 15u);
    } else if (r < pc->d->owned_locals + pc->d->globals_count) {
        uint32_t g = pc->mod_global_base + (r - pc->d->owned_locals);
        S370_L(b, 1u, 0u, 11u, CTX_MOD_GLOBALS_PTR);
        if (g * CVAL_BYTES <= 4095u) {
            S370_LA(b, 1u, 0u, 1u, g * CVAL_BYTES);
        } else {
            emit_load_i32(b, cm, 15u, (int32_t)(g * CVAL_BYTES));
            S370_AR(b, 1u, 15u);
        }
        emit_frame_store32(b, cm, 1u, pc->off_pslots + r * 4u, 15u);
    }
}

static unsigned cmp_s370_mask(uint8_t subop) {
    switch ((rxvm_auto_cmp)subop) {
        case AUTO_CMP_EQ: return CC_EQ;
        case AUTO_CMP_NE: return CC_NE;
        case AUTO_CMP_LT: return CC_LT;
        case AUTO_CMP_LE: return CC_LE;
        case AUTO_CMP_GT: return CC_GT;
        case AUTO_CMP_GE: return CC_GE;
        default:          return CC_EQ;
    }
}

static void emit_proc_epilogue(s370_buf *b) {
    /* Pop frame: stack_cur = R13; R13 = 4(R13); restore R14, R2..R12; BR R14
     * (Preserves (R0, R1) 64-bit scalar return value!) */
    S370_ST(b, 13u, 0u, 11u, CTX_STACK_CUR);
    S370_L(b, 13u, 0u, 13u, 4u);
    S370_L(b, 14u, 0u, 13u, 12u);
    S370_LM(b, 2u, 12u, 13u, 28u);
    S370_BR(b, 14u);
}

/* Helper to look up constant-pool string site for VM_HELPER */
static const rxnano_forge_helper_site *find_cms_hsite(const rxnano_forge_unit *unit,
                                                      uint16_t mod_idx, uint32_t pc,
                                                      uint32_t opcode) {
    uint32_t i;
    for (i = 0u; i < unit->helper_site_count; i++) {
        const rxnano_forge_helper_site *hs = &unit->helper_sites[i];
        if (hs->mod_idx == mod_idx && hs->pc == pc && hs->opcode == opcode) return hs;
    }
    return NULL;
}

/* Try to fuse a 1-step countdown decrement [i] + loop back-edge [i+1] into a
 * native System/370 BCT (0x46) instruction on R2..R10:
 *   Pattern A (bottom-tested): [i] r = r - 1; [i+1] BR_CMP_RI r > 0 / != 0 -> tgt
 *   Pattern B (rxc DO WHILE n > 0 top-tested rotation):
 *     [hdr]   (optional ICOPY r_tmp, r;) BR_CMP_RI r(_tmp) <= 0 (or == 0) -> exit_idx
 *     ...     (no other defs of r in [body_idx .. i-1])
 *     [i]     r = r - 1
 *     [i+1]   JUMP hdr
 *     Emits:  BCT pr, body_idx; BC 15, exit_idx (skipping header test on every iteration!). */
static int try_emit_s370_bct(s370_buf *b, s370_chunk_mgr *cm, s370_proc_ctx *pc,
                             const uint8_t *is_tgt, uint32_t i, uint32_t reg_r,
                             s370_alloc_stats *io_stats) {
    const rxvm_auto_proc_desc *d = pc->d;
    const rxvm_auto_inst *nxt;
    unsigned pr;

    if (pc->multi_chunk || reg_r >= pc->n_slots ||
        !pc->vr[reg_r].in_reg || !pc->vr[reg_r].is_narrow32 ||
        i + 1u >= d->inst_count || is_tgt[i + 1u]) {
        return 0;
    }
    pr = pc->vr[reg_r].phys_reg;
    nxt = &d->insts[i + 1u];

    /* Pattern A: bottom-tested conditional branch */
    if (nxt->op == AUTO_OP_BR_CMP_RI && nxt->r0 == reg_r && nxt->imm == 0 &&
        (nxt->subop == AUTO_CMP_NE || nxt->subop == AUTO_CMP_GT)) {
        uint32_t bct_off = b->len;
        S370_BCT(b, pr, 0u, 12u, 0u);
        record_br_fix(pc, bct_off, cm->anchor_off, nxt->target0, 0u);
        io_stats->bct_emitted++;
        pc->ir_code_off[i + 1u] = b->len;
        return 1;
    }

    /* Pattern B: rxc top-tested DO WHILE r > 0 loop rotation */
    if (nxt->op == AUTO_OP_JUMP && nxt->target0 < i) {
        uint32_t hdr = nxt->target0;
        uint32_t cmp_idx = hdr;
        uint32_t cmp_reg = reg_r;
        uint32_t body_idx, exit_idx, k;

        if (d->insts[hdr].op == AUTO_OP_ICOPY && d->insts[hdr].r1 == reg_r &&
            hdr + 1u < i) {
            uint32_t tmp_r = d->insts[hdr].r0;
            if (tmp_r < pc->n_slots && pc->vr[tmp_r].last_pos <= hdr + 1u) {
                cmp_idx = hdr + 1u;
                cmp_reg = tmp_r;
            }
        }
        if (d->insts[cmp_idx].op == AUTO_OP_BR_CMP_RI &&
            d->insts[cmp_idx].r0 == cmp_reg &&
            d->insts[cmp_idx].imm == 0 &&
            (d->insts[cmp_idx].subop == AUTO_CMP_LE ||
             d->insts[cmp_idx].subop == AUTO_CMP_EQ)) {
            body_idx = cmp_idx + 1u;
            exit_idx = d->insts[cmp_idx].target0;
            /* Ensure reg_r is not modified anywhere else inside [body_idx .. i-1] */
            for (k = body_idx; k < i; k++) {
                const rxvm_auto_inst *bi = &d->insts[k];
                if (bi->r0 == reg_r &&
                    bi->op != AUTO_OP_BR_CMP_RI && bi->op != AUTO_OP_BR_CMP_RR &&
                    bi->op != AUTO_OP_BRF && bi->op != AUTO_OP_BRT &&
                    bi->op != AUTO_OP_BRTF && bi->op != AUTO_OP_RET_REG) {
                    return 0;
                }
            }
            {
                uint32_t bct_off = b->len;
                S370_BCT(b, pr, 0u, 12u, 0u);
                record_br_fix(pc, bct_off, cm->anchor_off, body_idx, 0u);
                emit_proc_branch(b, cm, pc, CC_ALWAYS, exit_idx);
                io_stats->bct_emitted++;
                pc->ir_code_off[i + 1u] = b->len;
                return 1;
            }
        }
    }
    return 0;
}

static int emit_cms370_procedure(s370_buf *b, s370_chunk_mgr *cm, s370_buf *rodata,
                                 const rxnano_forge_unit *unit,
                                 const rxvm_auto_proc_desc *d,
                                 const uint32_t *mod_glob_bases,
                                 uint32_t *out_code_off,
                                 uint32_t *out_code_len,
                                 s370_alloc_stats *io_stats) {
    s370_proc_ctx pc;
    uint8_t *is_tgt = NULL;
    uint32_t spill_bytes = 0u;
    uint32_t r, i;
    uint32_t pre_fix_idx;

    memset(&pc, 0, sizeof(pc));
    pc.unit    = unit;
    pc.d       = d;
    pc.mod_idx = (d->proc_id < unit->total_proc_count) ? unit->all_procs[d->proc_id].mod_idx : 0u;
    pc.mod_global_base = (pc.mod_idx < unit->module_count) ? mod_glob_bases[pc.mod_idx] : 0u;

    pc.max_formal = d->min_args > d->min_written_args ? d->min_args : d->min_written_args;
    if (pc.max_formal > 16u) pc.max_formal = 16u;
    pc.n_slots = d->nominal_slots;
    if (pc.n_slots < d->arg_reg + pc.max_formal) pc.n_slots = d->arg_reg + pc.max_formal;
    if (pc.n_slots < d->owned_locals + d->globals_count + 1u)
        pc.n_slots = d->owned_locals + d->globals_count + 1u;

    pc.vr = (s370_vreg_info *)calloc(pc.n_slots ? pc.n_slots : 1u, sizeof(*pc.vr));
    pc.ir_code_off = (uint32_t *)calloc(d->inst_count + 2u, sizeof(uint32_t));
    is_tgt = (uint8_t *)calloc(d->inst_count + 2u, 1u);
    if (!pc.vr || !pc.ir_code_off || !is_tgt) {
        free(pc.vr); free(pc.ir_code_off); free(is_tgt);
        return 0;
    }

    pc.off_cargs = FRAME_OFF_CARGS;
    pc.off_spills = pc.off_cargs + 128u; /* 32 * 4B outgoing call args */
    io_stats->proc_reg_mask = 0u;
    s370_allocate_proc_registers(d, pc.vr, pc.n_slots, pc.off_spills, &spill_bytes, io_stats);

    pc.off_pslots  = pc.off_spills + ((spill_bytes + 7u) & ~7u);
    pc.off_owned   = ((pc.off_pslots + pc.n_slots * 4u) + 7u) & ~7u;
    pc.off_ret_tmp = pc.off_owned + (pc.n_slots + 1u) * CVAL_BYTES;
    pc.frame_bytes = ((pc.off_ret_tmp + CVAL_BYTES * 2u) + 7u) & ~7u;

    /* Procedures with > 75 IR ops use multi-chunk rolling R12 mode automatically */
    pc.multi_chunk = (d->inst_count > 75u) ? 1 : 0;

    for (i = 0u; i < d->inst_count; i++) {
        const rxvm_auto_inst *ins = &d->insts[i];
        rxvm_auto_op op = (rxvm_auto_op)ins->op;
        if (op == AUTO_OP_JUMP || op == AUTO_OP_UNLINKBR || op == AUTO_OP_BCTP ||
            op == AUTO_OP_BCF || op == AUTO_OP_BRF || op == AUTO_OP_BRT ||
            op == AUTO_OP_BR_CMP_RR || op == AUTO_OP_BR_CMP_RI ||
            op == AUTO_OP_BR_FCMP_RR || op == AUTO_OP_BR_DEC_RR ||
            op == AUTO_OP_BRTPANDT || op == AUTO_OP_BRTPT) {
            if (ins->target0 <= d->inst_count) is_tgt[ins->target0] = 1u;
        } else if (op == AUTO_OP_BRTF) {
            if (ins->target0 <= d->inst_count) is_tgt[ins->target0] = 1u;
            if (ins->target1 <= d->inst_count) is_tgt[ins->target1] = 1u;
        } else if (op == AUTO_OP_JUMP_TABLE) {
            const rxvm_auto_jump_table *jt = &d->jump_tables[ins->aux];
            uint32_t k;
            if (jt->is_int_switch) {
                for (k = 0u; k < jt->case_count; k++)
                    if (jt->case_target_insts[k] <= d->inst_count) is_tgt[jt->case_target_insts[k]] = 1u;
                if (jt->default_inst <= d->inst_count) is_tgt[jt->default_inst] = 1u;
            }
        }
    }

    s370_align_code4(b);
    *out_code_off = b->len;
    pre_fix_idx = cm->abs_fix_cnt;

    /* ---------------------------------------------------------------------
     * Procedure Prologue (Entry convention: R0 = argc, R1 = cargs** or NULL):
     *   1. Save caller R14..R12 in 12(R13)
     *   2. Establish rolling R12 base via BALR R12, 0
     *   3. Allocate frame_bytes from CTX_STACK_CUR, zero owned cms_val area,
     *      chain 4(new_R13) = old_R13, R13 = new_R13
     *   4. Populate p_slots[] (locals, globals, argc, incoming cargs[])
     *   5. Pre-load any register-allocated unboxed formal arguments into R2..R10!
     * --------------------------------------------------------------------- */
    S370_STM(b, 14u, 12u, 13u, 12u);
    chunk_begin(b, cm);

    /* Preserve incoming argc (R0) in R2 and argv (R1) in R3 across frame setup */
    S370_LR(b, 2u, 0u);
    S370_LR(b, 3u, 1u);

    S370_L(b, 4u, 0u, 11u, CTX_STACK_CUR);
    emit_load_i32(b, cm, 5u, (int32_t)pc.frame_bytes);
    S370_AR(b, 5u, 4u);
    S370_CL(b, 5u, 0u, 11u, CTX_STACK_LIM);
    {
        uint32_t ok_stk = rt_br_placeholder(b, CC_LE);
        S370_LA(b, 0u, 0u, 0u, RXSIGNAL_FAILURE);
        emit_call_rt(b, CTX_FN_PANIC);
        rt_patch_here(b, ok_stk, cm->anchor_off);
    }
    S370_ST(b, 5u, 0u, 11u, CTX_STACK_CUR);
    S370_ST(b, 13u, 0u, 4u, 4u); /* back-chain */
    S370_LR(b, 13u, 4u);

    /* Zero owned local & per-slot materialize cms_val slots (pc.n_slots + 1) * 16 bytes */
    {
        uint32_t zcnt = pc.n_slots + 1u;
        uint32_t zlp;
        emit_frame_addr(b, cm, 6u, pc.off_owned);
        emit_load_i32(b, cm, 7u, (int32_t)zcnt);
        zlp = b->len;
        S370_XC(b, 15u, 6u, 0u, 6u, 0u);
        S370_LA(b, 6u, 0u, 6u, 16u);
        S370_BCT(b, 7u, 0u, 12u, zlp - cm->anchor_off);
    }

    /* Populate p_slots[] for owned locals */
    for (r = 0u; r < d->owned_locals; r++) {
        chunk_ensure_room(b, cm, 24u);
        emit_frame_addr(b, cm, 1u, pc.off_owned + r * CVAL_BYTES);
        emit_frame_store32(b, cm, 1u, pc.off_pslots + r * 4u, 15u);
    }
    /* Populate p_slots[] for module globals */
    if (d->globals_count > 0u) {
        S370_L(b, 6u, 0u, 11u, CTX_MOD_GLOBALS_PTR);
        for (r = 0u; r < d->globals_count; r++) {
            uint32_t g = pc.mod_global_base + r;
            chunk_ensure_room(b, cm, 24u);
            if (g * CVAL_BYTES <= 4095u) {
                S370_LA(b, 1u, 0u, 6u, g * CVAL_BYTES);
            } else {
                emit_load_i32(b, cm, 1u, (int32_t)(g * CVAL_BYTES));
                S370_AR(b, 1u, 6u);
            }
            emit_frame_store32(b, cm, 1u, pc.off_pslots + (d->owned_locals + r) * 4u, 15u);
        }
    }
    /* Populate argc slot (d->arg_reg - 1) if present */
    if (d->arg_reg > 0u && (d->arg_reg - 1u) < pc.n_slots &&
        (d->arg_reg - 1u) >= d->owned_locals + d->globals_count) {
        uint32_t ar_slot = d->arg_reg - 1u;
        emit_frame_addr(b, cm, 1u, pc.off_owned + pc.n_slots * CVAL_BYTES);
        S370_MVI(b, CKIND_INT64, 1u, CVAL_OFF_KIND);
        S370_SR(b, 0u, 0u);
        S370_ST(b, 0u, 0u, 1u, CVAL_OFF_W0);
        S370_ST(b, 2u, 0u, 1u, CVAL_OFF_W1);
        emit_frame_store32(b, cm, 1u, pc.off_pslots + ar_slot * 4u, 15u);
        if (pc.vr[ar_slot].is_unboxed) {
            emit_write_i64(b, cm, &pc, ar_slot, 0u, 2u);
        }
    }
    /* Bind formal arguments 0..max_formal-1 from R3 (cargs**) & R2 (argc) */
    for (r = 0u; r < pc.max_formal; r++) {
        uint32_t slot = d->arg_reg + r;
        uint32_t has_a, done_a;
        chunk_ensure_room(b, cm, 48u);
        emit_load_i32(b, cm, 0u, (int32_t)r);
        S370_CR(b, 0u, 2u);
        has_a = rt_br_placeholder(b, CC_LT);
        S370_LA(b, 1u, 0u, 11u, CTX_OMITTED_VAL);
        done_a = rt_br_placeholder(b, CC_ALWAYS);
        rt_patch_here(b, has_a, cm->anchor_off);
        S370_L(b, 1u, 0u, 3u, r * 4u);
        S370_LTR(b, 1u, 1u);
        {
            uint32_t nz_a = rt_br_placeholder(b, CC_NE);
            S370_LA(b, 1u, 0u, 11u, CTX_OMITTED_VAL);
            rt_patch_here(b, nz_a, cm->anchor_off);
        }
        rt_patch_here(b, done_a, cm->anchor_off);
        emit_frame_store32(b, cm, 1u, pc.off_pslots + slot * 4u, 15u);
    }

    /* Zero / initialize allocated R2..R10 registers & load unboxed formal args! */
    for (r = 0u; r < pc.n_slots; r++) {
        if (!pc.vr[r].is_unboxed) continue;
        chunk_ensure_room(b, cm, 32u);
        if (r >= d->arg_reg && (r - d->arg_reg) < pc.max_formal) {
            emit_load_slot_ptr(b, cm, &pc, r, 1u);
            emit_call_rt(b, CTX_FN_GET_I64);
            emit_write_i64(b, cm, &pc, r, 0u, 1u);
        } else if (pc.vr[r].in_reg) {
            if (pc.vr[r].is_narrow32) {
                S370_SR(b, pc.vr[r].phys_reg, pc.vr[r].phys_reg);
            } else {
                S370_SR(b, pc.vr[r].phys_reg, pc.vr[r].phys_reg);
                S370_SR(b, pc.vr[r].phys_reg + 1u, pc.vr[r].phys_reg + 1u);
            }
        } else {
            S370_SR(b, 0u, 0u);
            emit_frame_store32(b, cm, 0u, pc.vr[r].spill_off, 15u);
            emit_frame_store32(b, cm, 0u, pc.vr[r].spill_off + 4u, 15u);
        }
    }

    /* ---------------------------------------------------------------------
     * Lower IR Instructions (d->insts[0 .. inst_count-1])
     * --------------------------------------------------------------------- */
    for (i = 0u; i < d->inst_count; i++) {
        const rxvm_auto_inst *ins = &d->insts[i];
        rxvm_auto_op op = (rxvm_auto_op)ins->op;

        if (pc.multi_chunk) chunk_ensure_room(b, cm, 96u);
        pc.ir_code_off[i] = b->len;
        if (pc.multi_chunk && is_tgt[i]) {
            /* Ensure rolling R12 is valid on entry from any cross-chunk jump! */
            chunk_flush_pool(b, cm, 1);
            pc.ir_code_off[i] = b->len - 2u; /* point right AT BALR R12, 0! */
        }

        switch (op) {
            case AUTO_OP_NOP:
                break;

            case AUTO_OP_NUMSCI:
            case AUTO_OP_NUMENG:
                emit_load_i32(b, cm, 0u, (int32_t)(ins->r0 > 31u ? 31u : ins->r0));
                S370_ST(b, 0u, 0u, 11u, CTX_RT_DIGITS);
                break;

            case AUTO_OP_SETNUM:
                if (ins->subop == 0u) {
                    if (ins->flags & 1u) emit_load_i32(b, cm, 1u, (int32_t)ins->imm);
                    else emit_read_i64(b, cm, &pc, ins->r0, 0u, 1u);
                    S370_ST(b, 1u, 0u, 11u, CTX_RT_DIGITS);
                }
                break;

            case AUTO_OP_GETNUM:
                if (ins->subop == 0u) {
                    S370_SR(b, 0u, 0u);
                    S370_L(b, 1u, 0u, 11u, CTX_RT_DIGITS);
                } else {
                    S370_SR(b, 0u, 0u);
                    S370_LA(b, 1u, 0u, 0u, 1u);
                }
                emit_write_i64(b, cm, &pc, ins->r0, 0u, 1u);
                break;

            case AUTO_OP_LOAD_INT:
                if (ins->r0 < pc.n_slots && pc.vr[ins->r0].is_unboxed &&
                    pc.vr[ins->r0].in_reg && pc.vr[ins->r0].is_narrow32) {
                    emit_load_i32(b, cm, pc.vr[ins->r0].phys_reg, (int32_t)ins->imm);
                } else if (ins->r0 < pc.n_slots && pc.vr[ins->r0].is_unboxed &&
                           pc.vr[ins->r0].in_reg) {
                    unsigned pe = pc.vr[ins->r0].phys_reg;
                    emit_load_i64_pair(b, cm, pe, pe + 1u, ins->imm);
                } else {
                    emit_load_i64_pair(b, cm, 0u, 1u, ins->imm);
                    emit_write_i64(b, cm, &pc, ins->r0, 0u, 1u);
                }
                break;

            case AUTO_OP_NULL_INT:
                if (ins->r0 < pc.n_slots && pc.vr[ins->r0].is_unboxed) {
                    S370_SR(b, 0u, 0u);
                    emit_write_i64(b, cm, &pc, ins->r0, 0u, 0u);
                }
                break;

            case AUTO_OP_NULL_BOXED:
                emit_load_slot_ptr(b, cm, &pc, ins->r0, 1u);
                S370_XC(b, 15u, 1u, 0u, 1u, 0u);
                break;

            case AUTO_OP_LOAD_STR: {
                uint32_t ro_off = intern_rodata(rodata, ins->str_ptr, ins->str_len);
                emit_load_reloc_addr(b, cm, 0u, 1u, ro_off);
                S370_ST(b, 0u, 0u, 11u, CTX_ARG_PTR);
                emit_load_i32(b, cm, 0u, (int32_t)ins->str_len);
                S370_ST(b, 0u, 0u, 11u, CTX_ARG_LEN);
                emit_load_slot_ptr(b, cm, &pc, ins->r0, 1u);
                emit_call_rt(b, CTX_FN_LOAD_STR);
                break;
            }

            case AUTO_OP_ICOPY:
                /* Register-to-register direct LR when both are in R2..R10! */
                if (ins->r0 < pc.n_slots && ins->r1 < pc.n_slots &&
                    pc.vr[ins->r0].in_reg && pc.vr[ins->r1].in_reg &&
                    pc.vr[ins->r0].is_narrow32 && pc.vr[ins->r1].is_narrow32) {
                    if (pc.vr[ins->r0].phys_reg != pc.vr[ins->r1].phys_reg)
                        S370_LR(b, pc.vr[ins->r0].phys_reg, pc.vr[ins->r1].phys_reg);
                } else {
                    emit_read_i64(b, cm, &pc, ins->r1, 0u, 1u);
                    emit_write_i64(b, cm, &pc, ins->r0, 0u, 1u);
                }
                break;

            case AUTO_OP_SCOPY:
            case AUTO_OP_COPY:
            case AUTO_OP_DCOPY:
                emit_materialize_slot_ptr(b, cm, &pc, ins->r1, 0u);
                emit_load_slot_ptr(b, cm, &pc, ins->r0, 1u);
                emit_call_rt(b, CTX_FN_COPY_VAL);
                break;

            case AUTO_OP_BTOI:
                emit_read_i64(b, cm, &pc, (ins->flags & 1u) ? ins->r1 : ins->r0, 0u, 1u);
                S370_OR(b, 0u, 1u);
                {
                    uint32_t z = rt_br_placeholder(b, CC_EQ);
                    S370_LA(b, 1u, 0u, 0u, 1u);
                    rt_patch_here(b, z, cm->anchor_off);
                }
                S370_SR(b, 0u, 0u);
                emit_write_i64(b, cm, &pc, ins->r0, 0u, 1u);
                break;

            case AUTO_OP_NOT:
                emit_read_i64(b, cm, &pc, ins->r1, 0u, 1u);
                S370_OR(b, 0u, 1u);
                {
                    uint32_t nz = rt_br_placeholder(b, CC_NE);
                    uint32_t dn;
                    S370_LA(b, 1u, 0u, 0u, 1u);
                    dn = rt_br_placeholder(b, CC_ALWAYS);
                    rt_patch_here(b, nz, cm->anchor_off);
                    S370_SR(b, 1u, 1u);
                    rt_patch_here(b, dn, cm->anchor_off);
                }
                S370_SR(b, 0u, 0u);
                emit_write_i64(b, cm, &pc, ins->r0, 0u, 1u);
                break;

            case AUTO_OP_INC_IMM:
                if (ins->imm == -1 &&
                    try_emit_s370_bct(b, cm, &pc, is_tgt, i, ins->r0, io_stats)) {
                    i++;
                    break;
                }
                if (ins->r0 < pc.n_slots && pc.vr[ins->r0].in_reg && pc.vr[ins->r0].is_narrow32) {
                    unsigned pr = pc.vr[ins->r0].phys_reg;
                    if (ins->imm == -1) {
                        S370_BCTR(b, pr, 0u);
                    } else {
                        emit_load_i32(b, cm, 1u, (int32_t)ins->imm);
                        S370_AR(b, pr, 1u);
                    }
                } else {
                    emit_read_i64(b, cm, &pc, ins->r0, 0u, 1u);
                    emit_load_i64_pair(b, cm, 14u, 15u, ins->imm);
                    S370_ALR(b, 1u, 15u);
                    {
                        uint32_t nc = rt_br_placeholder(b, CC_ALR_NO_CARRY);
                        S370_A(b, 0u, 0u, 11u, CTX_K_ONE);
                        rt_patch_here(b, nc, cm->anchor_off);
                    }
                    S370_AR(b, 0u, 14u);
                    emit_write_i64(b, cm, &pc, ins->r0, 0u, 1u);
                }
                break;

            case AUTO_OP_ALU_RRR:
            case AUTO_OP_ALU_RRI:
            case AUTO_OP_ALU_RIR: {
                if (op == AUTO_OP_ALU_RRI && ins->subop == AUTO_ALU_SUB &&
                    ins->r0 == ins->r1 && ins->imm == 1 &&
                    try_emit_s370_bct(b, cm, &pc, is_tgt, i, ins->r0, io_stats)) {
                    i++;
                    break;
                }
                /* Fast single-GPR S/370 AR / SR when narrow32 in R2..R10! */
                if (op == AUTO_OP_ALU_RRI &&
                    (ins->subop == AUTO_ALU_ADD || ins->subop == AUTO_ALU_SUB) &&
                    ins->r0 == ins->r1 && ins->r0 < pc.n_slots &&
                    pc.vr[ins->r0].in_reg && pc.vr[ins->r0].is_narrow32) {
                    unsigned pr = pc.vr[ins->r0].phys_reg;
                    if (ins->subop == AUTO_ALU_SUB && ins->imm == 1) {
                        S370_BCTR(b, pr, 0u);
                    } else {
                        emit_load_i32(b, cm, 1u, (int32_t)ins->imm);
                        if (ins->subop == AUTO_ALU_ADD) S370_AR(b, pr, 1u);
                        else                            S370_SR(b, pr, 1u);
                    }
                    break;
                }

                /* Load LHS into (R0, R1) and RHS into (R14, R15), preserving LHS
                 * across boxed RHS rt_get_i64 calls! */
                if (op == AUTO_OP_ALU_RIR) emit_load_i64_pair(b, cm, 0u, 1u, ins->imm);
                else                       emit_read_i64(b, cm, &pc, ins->r1, 0u, 1u);
                if (op == AUTO_OP_ALU_RRI) {
                    emit_load_i64_pair(b, cm, 14u, 15u, ins->imm);
                } else if (ins->r2 < pc.n_slots && pc.vr[ins->r2].is_unboxed) {
                    emit_read_i64(b, cm, &pc, ins->r2, 14u, 15u);
                } else {
                    S370_STM(b, 0u, 1u, 11u, CTX_TMP_I64_HI);
                    emit_read_i64(b, cm, &pc, ins->r2, 14u, 15u);
                    S370_LM(b, 0u, 1u, 11u, CTX_TMP_I64_HI);
                }

                switch ((rxvm_auto_alu)ins->subop) {
                    case AUTO_ALU_ADD:
                    case AUTO_ALU_ADDW: {
                        uint32_t nc;
                        S370_ALR(b, 1u, 15u);
                        nc = rt_br_placeholder(b, CC_ALR_NO_CARRY);
                        S370_A(b, 0u, 0u, 11u, CTX_K_ONE);
                        rt_patch_here(b, nc, cm->anchor_off);
                        S370_AR(b, 0u, 14u);
                        break;
                    }
                    case AUTO_ALU_SUB:
                    case AUTO_ALU_SUBW: {
                        uint32_t nb;
                        S370_SLR(b, 1u, 15u);
                        nb = rt_br_placeholder(b, CC_SLR_NO_BORROW);
                        S370_S(b, 0u, 0u, 11u, CTX_K_ONE);
                        rt_patch_here(b, nb, cm->anchor_off);
                        S370_SR(b, 0u, 14u);
                        break;
                    }
                    case AUTO_ALU_MUL:
                    case AUTO_ALU_MULW:
                        S370_STM(b, 0u, 1u, 11u, CTX_I64_A_HI);
                        S370_STM(b, 14u, 15u, 11u, CTX_I64_B_HI);
                        emit_call_rt(b, CTX_FN_I64_MUL);
                        break;
                    case AUTO_ALU_DIV:
                    case AUTO_ALU_MOD:
                        S370_STM(b, 0u, 1u, 11u, CTX_I64_A_HI);
                        S370_STM(b, 14u, 15u, 11u, CTX_I64_B_HI);
                        emit_load_i32(b, cm, 0u, ins->subop == AUTO_ALU_MOD ? 1 : 0);
                        emit_call_rt(b, CTX_FN_I64_DIVMOD);
                        break;
                    case AUTO_ALU_AND:
                        S370_NR(b, 0u, 14u);
                        S370_NR(b, 1u, 15u);
                        break;
                    case AUTO_ALU_OR:
                        S370_OR(b, 0u, 14u);
                        S370_OR(b, 1u, 15u);
                        break;
                    case AUTO_ALU_XOR:
                        S370_XR(b, 0u, 14u);
                        S370_XR(b, 1u, 15u);
                        break;
                    case AUTO_ALU_SHL:
                        S370_SLDL(b, 0u, 15u, 0u);
                        break;
                    case AUTO_ALU_SHR:
                        S370_SRDA(b, 0u, 15u, 0u);
                        break;
                    case AUTO_ALU_USHR:
                        S370_SRDL(b, 0u, 15u, 0u);
                        break;
                    case AUTO_ALU_SEXT: {
                        /* Sign-extend low R15 (1..64) bits of (R0,R1): SLDL (64-w); SRDA (64-w) */
                        S370_LA(b, 14u, 0u, 0u, 64u);
                        S370_SR(b, 14u, 15u);
                        S370_SLDL(b, 0u, 14u, 0u);
                        S370_SRDA(b, 0u, 14u, 0u);
                        break;
                    }
                    case AUTO_ALU_LAND: {
                        uint32_t f1, f2, dn;
                        S370_OR(b, 0u, 1u);
                        f1 = rt_br_placeholder(b, CC_EQ);
                        S370_OR(b, 14u, 15u);
                        f2 = rt_br_placeholder(b, CC_EQ);
                        S370_LA(b, 1u, 0u, 0u, 1u);
                        dn = rt_br_placeholder(b, CC_ALWAYS);
                        rt_patch_here(b, f1, cm->anchor_off);
                        rt_patch_here(b, f2, cm->anchor_off);
                        S370_SR(b, 1u, 1u);
                        rt_patch_here(b, dn, cm->anchor_off);
                        S370_SR(b, 0u, 0u);
                        break;
                    }
                    case AUTO_ALU_LOR: {
                        uint32_t t1, dn;
                        S370_OR(b, 0u, 1u);
                        S370_OR(b, 0u, 14u);
                        S370_OR(b, 0u, 15u);
                        t1 = rt_br_placeholder(b, CC_EQ);
                        S370_LA(b, 1u, 0u, 0u, 1u);
                        dn = rt_br_placeholder(b, CC_ALWAYS);
                        rt_patch_here(b, t1, cm->anchor_off);
                        S370_SR(b, 1u, 1u);
                        rt_patch_here(b, dn, cm->anchor_off);
                        S370_SR(b, 0u, 0u);
                        break;
                    }
                    default:
                        break;
                }
                emit_write_i64(b, cm, &pc, ins->r0, 0u, 1u);
                break;
            }

            case AUTO_OP_CMP_RRR:
            case AUTO_OP_CMP_RRI:
            case AUTO_OP_CMP_RIR: {
                unsigned msk = cmp_s370_mask(ins->subop);
                uint32_t hi_ne, t_true, t_done;
                if (op == AUTO_OP_CMP_RIR) emit_load_i64_pair(b, cm, 0u, 1u, ins->imm);
                else                       emit_read_i64(b, cm, &pc, ins->r1, 0u, 1u);
                if (op == AUTO_OP_CMP_RRI) {
                    emit_load_i64_pair(b, cm, 14u, 15u, ins->imm);
                } else if (ins->r2 < pc.n_slots && pc.vr[ins->r2].is_unboxed) {
                    emit_read_i64(b, cm, &pc, ins->r2, 14u, 15u);
                } else {
                    S370_STM(b, 0u, 1u, 11u, CTX_TMP_I64_HI);
                    emit_read_i64(b, cm, &pc, ins->r2, 14u, 15u);
                    S370_LM(b, 0u, 1u, 11u, CTX_TMP_I64_HI);
                }
                S370_CR(b, 0u, 14u);
                hi_ne = rt_br_placeholder(b, CC_NE);
                S370_CLR(b, 1u, 15u);
                rt_patch_here(b, hi_ne, cm->anchor_off);
                t_true = rt_br_placeholder(b, msk);
                S370_SR(b, 1u, 1u);
                t_done = rt_br_placeholder(b, CC_ALWAYS);
                rt_patch_here(b, t_true, cm->anchor_off);
                S370_LA(b, 1u, 0u, 0u, 1u);
                rt_patch_here(b, t_done, cm->anchor_off);
                S370_SR(b, 0u, 0u);
                emit_write_i64(b, cm, &pc, ins->r0, 0u, 1u);
                break;
            }

            case AUTO_OP_JUMP:
                emit_proc_branch(b, cm, &pc, CC_ALWAYS, ins->target0);
                break;

            case AUTO_OP_UNLINKBR:
                emit_reset_pslot(b, cm, &pc, ins->r0);
                emit_proc_branch(b, cm, &pc, CC_ALWAYS, ins->target0);
                break;

            case AUTO_OP_BCTP:
                if (ins->r0 < pc.n_slots && pc.vr[ins->r0].in_reg && pc.vr[ins->r0].is_narrow32) {
                    unsigned pr = pc.vr[ins->r0].phys_reg;
                    S370_LA(b, pr, 0u, pr, 1u);
                } else {
                    emit_read_i64(b, cm, &pc, ins->r0, 0u, 1u);
                    S370_AL(b, 1u, 0u, 11u, CTX_K_ONE);
                    {
                        uint32_t nc = rt_br_placeholder(b, CC_ALR_NO_CARRY);
                        S370_A(b, 0u, 0u, 11u, CTX_K_ONE);
                        rt_patch_here(b, nc, cm->anchor_off);
                    }
                    emit_write_i64(b, cm, &pc, ins->r0, 0u, 1u);
                }
                emit_proc_branch(b, cm, &pc, CC_ALWAYS, ins->target0);
                break;

            case AUTO_OP_BCF:
                if (ins->r0 < pc.n_slots && pc.vr[ins->r0].in_reg && pc.vr[ins->r0].is_narrow32) {
                    unsigned pr = pc.vr[ins->r0].phys_reg;
                    S370_LTR(b, pr, pr);
                    emit_proc_branch(b, cm, &pc, CC_EQ, ins->target0);
                    /* Check if loop ends with JUMP back to i -> native BCT opportunity,
                     * otherwise BCTR pr, 0 */
                    S370_BCTR(b, pr, 0u);
                } else {
                    emit_read_i64(b, cm, &pc, ins->r0, 0u, 1u);
                    S370_LR(b, 15u, 0u);
                    S370_OR(b, 15u, 1u);
                    emit_proc_branch(b, cm, &pc, CC_EQ, ins->target0);
                    S370_SL(b, 1u, 0u, 11u, CTX_K_ONE);
                    {
                        uint32_t nb = rt_br_placeholder(b, CC_SLR_NO_BORROW);
                        S370_S(b, 0u, 0u, 11u, CTX_K_ONE);
                        rt_patch_here(b, nb, cm->anchor_off);
                    }
                    emit_write_i64(b, cm, &pc, ins->r0, 0u, 1u);
                }
                if (ins->r1 != UINT32_MAX) {
                    if (ins->r1 < pc.n_slots && pc.vr[ins->r1].in_reg && pc.vr[ins->r1].is_narrow32) {
                        unsigned pr1 = pc.vr[ins->r1].phys_reg;
                        S370_LA(b, pr1, 0u, pr1, 1u);
                    } else {
                        emit_read_i64(b, cm, &pc, ins->r1, 0u, 1u);
                        S370_AL(b, 1u, 0u, 11u, CTX_K_ONE);
                        {
                            uint32_t nc = rt_br_placeholder(b, CC_ALR_NO_CARRY);
                            S370_A(b, 0u, 0u, 11u, CTX_K_ONE);
                            rt_patch_here(b, nc, cm->anchor_off);
                        }
                        emit_write_i64(b, cm, &pc, ins->r1, 0u, 1u);
                    }
                }
                break;

            case AUTO_OP_BRF:
            case AUTO_OP_BRT:
                if (ins->r0 < pc.n_slots && pc.vr[ins->r0].in_reg && pc.vr[ins->r0].is_narrow32) {
                    S370_LTR(b, pc.vr[ins->r0].phys_reg, pc.vr[ins->r0].phys_reg);
                } else {
                    emit_read_i64(b, cm, &pc, ins->r0, 0u, 1u);
                    S370_OR(b, 0u, 1u);
                }
                emit_proc_branch(b, cm, &pc, (op == AUTO_OP_BRF) ? CC_EQ : CC_NE, ins->target0);
                break;

            case AUTO_OP_BRTF:
                if (ins->r0 < pc.n_slots && pc.vr[ins->r0].in_reg && pc.vr[ins->r0].is_narrow32) {
                    S370_LTR(b, pc.vr[ins->r0].phys_reg, pc.vr[ins->r0].phys_reg);
                } else {
                    emit_read_i64(b, cm, &pc, ins->r0, 0u, 1u);
                    S370_OR(b, 0u, 1u);
                }
                emit_proc_branch(b, cm, &pc, CC_NE, ins->target0);
                emit_proc_branch(b, cm, &pc, CC_ALWAYS, ins->target1);
                break;

            case AUTO_OP_BR_CMP_RR:
                /* Fast single-instruction S/370 CR when both are narrow32 in R2..R10! */
                if (ins->r0 < pc.n_slots && ins->r1 < pc.n_slots &&
                    pc.vr[ins->r0].in_reg && pc.vr[ins->r1].in_reg &&
                    pc.vr[ins->r0].is_narrow32 && pc.vr[ins->r1].is_narrow32) {
                    S370_CR(b, pc.vr[ins->r0].phys_reg, pc.vr[ins->r1].phys_reg);
                } else {
                    uint32_t hi_ne;
                    emit_read_i64(b, cm, &pc, ins->r0, 0u, 1u);
                    if (ins->r1 < pc.n_slots && pc.vr[ins->r1].is_unboxed) {
                        emit_read_i64(b, cm, &pc, ins->r1, 14u, 15u);
                    } else {
                        S370_STM(b, 0u, 1u, 11u, CTX_TMP_I64_HI);
                        emit_read_i64(b, cm, &pc, ins->r1, 14u, 15u);
                        S370_LM(b, 0u, 1u, 11u, CTX_TMP_I64_HI);
                    }
                    S370_CR(b, 0u, 14u);
                    hi_ne = rt_br_placeholder(b, CC_NE);
                    S370_CLR(b, 1u, 15u);
                    rt_patch_here(b, hi_ne, cm->anchor_off);
                }
                emit_proc_branch(b, cm, &pc, cmp_s370_mask(ins->subop), ins->target0);
                break;

            case AUTO_OP_BR_CMP_RI:
                /* Fast S/370 LTR / CR when narrow32 in R2..R10! */
                if (ins->r0 < pc.n_slots && pc.vr[ins->r0].in_reg &&
                    pc.vr[ins->r0].is_narrow32 && fits_safe_i32(ins->imm)) {
                    unsigned pr = pc.vr[ins->r0].phys_reg;
                    if (ins->imm == 0) {
                        S370_LTR(b, pr, pr);
                    } else {
                        emit_load_i32(b, cm, 1u, (int32_t)ins->imm);
                        S370_CR(b, pr, 1u);
                    }
                } else {
                    uint32_t hi_ne;
                    emit_read_i64(b, cm, &pc, ins->r0, 0u, 1u);
                    emit_load_i64_pair(b, cm, 14u, 15u, ins->imm);
                    S370_CR(b, 0u, 14u);
                    hi_ne = rt_br_placeholder(b, CC_NE);
                    S370_CLR(b, 1u, 15u);
                    rt_patch_here(b, hi_ne, cm->anchor_off);
                }
                emit_proc_branch(b, cm, &pc, cmp_s370_mask(ins->subop), ins->target0);
                break;

            case AUTO_OP_BR_DEC_RR: {
                unsigned msk = CC_EQ;
                emit_materialize_slot_ptr(b, cm, &pc, ins->r0, 1u);
                S370_ST(b, 1u, 0u, 11u, CTX_ARG0);
                emit_materialize_slot_ptr(b, cm, &pc, ins->r1, 1u);
                S370_ST(b, 1u, 0u, 11u, CTX_ARG1);
                S370_LA(b, 0u, 0u, 0u, 6u); /* CP */
                S370_SR(b, 1u, 1u);
                emit_call_rt(b, CTX_FN_BCD_OP);
                S370_LTR(b, 1u, 1u);
                switch (ins->aux) {
                    case OP_DEQBR_ID_REG_REG:  msk = CC_EQ; break;
                    case OP_DLTBR_ID_REG_REG:  msk = CC_LT; break;
                    case OP_DGTBR_ID_REG_REG:  msk = CC_GT; break;
                    default:                   msk = CC_NE; break;
                }
                emit_proc_branch(b, cm, &pc, msk, ins->target0);
                break;
            }

            case AUTO_OP_JUMP_TABLE: {
                const rxvm_auto_jump_table *jt = &d->jump_tables[ins->aux];
                uint32_t k;
                if (jt->is_int_switch) {
                    emit_read_i64(b, cm, &pc, ins->r0, 0u, 1u);
                    for (k = 0u; k < jt->case_count; k++) {
                        uint32_t hi_ne, miss;
                        emit_load_i64_pair(b, cm, 14u, 15u, jt->case_keys[k]);
                        S370_CR(b, 0u, 14u);
                        hi_ne = rt_br_placeholder(b, CC_NE);
                        S370_CLR(b, 1u, 15u);
                        emit_proc_branch(b, cm, &pc, CC_EQ, jt->case_target_insts[k]);
                        miss = rt_br_placeholder(b, CC_ALWAYS);
                        rt_patch_here(b, hi_ne, cm->anchor_off);
                        rt_patch_here(b, miss, cm->anchor_off);
                    }
                    emit_proc_branch(b, cm, &pc, CC_ALWAYS, jt->default_inst);
                }
                break;
            }

            case AUTO_OP_RET_VOID:
                S370_SR(b, 0u, 0u);
                S370_SR(b, 1u, 1u);
                S370_STM(b, 0u, 1u, 11u, CTX_RET_I64_HI);
                emit_proc_epilogue(b);
                break;

            case AUTO_OP_RET_INT:
                emit_load_i64_pair(b, cm, 0u, 1u, ins->imm);
                S370_STM(b, 0u, 1u, 11u, CTX_RET_I64_HI);
                S370_STM(b, 0u, 1u, 11u, CTX_TMP_I64_HI);
                S370_L(b, 1u, 0u, 13u, FRAME_OFF_RET_CELL);
                emit_call_rt(b, CTX_FN_SET_I64);
                S370_LM(b, 0u, 1u, 11u, CTX_RET_I64_HI);
                emit_proc_epilogue(b);
                break;

            case AUTO_OP_RET_STR: {
                uint32_t ro_off = intern_rodata(rodata, ins->str_ptr, ins->str_len);
                emit_load_reloc_addr(b, cm, 0u, 1u, ro_off);
                S370_ST(b, 0u, 0u, 11u, CTX_ARG_PTR);
                emit_load_i32(b, cm, 0u, (int32_t)ins->str_len);
                S370_ST(b, 0u, 0u, 11u, CTX_ARG_LEN);
                S370_L(b, 1u, 0u, 13u, FRAME_OFF_RET_CELL); /* saved caller ret_cell slot */
                emit_call_rt(b, CTX_FN_LOAD_STR);
                S370_SR(b, 0u, 0u);
                S370_SR(b, 1u, 1u);
                emit_proc_epilogue(b);
                break;
            }

            case AUTO_OP_RET_REG:
                if (ins->r0 < pc.n_slots && pc.vr[ins->r0].is_unboxed) {
                    emit_read_i64(b, cm, &pc, ins->r0, 0u, 1u);
                    S370_STM(b, 0u, 1u, 11u, CTX_RET_I64_HI);
                    S370_STM(b, 0u, 1u, 11u, CTX_TMP_I64_HI);
                    S370_L(b, 1u, 0u, 13u, FRAME_OFF_RET_CELL);
                    emit_call_rt(b, CTX_FN_SET_I64);
                    S370_LM(b, 0u, 1u, 11u, CTX_RET_I64_HI);
                } else {
                    emit_load_slot_ptr(b, cm, &pc, ins->r0, 0u);
                    S370_L(b, 1u, 0u, 13u, FRAME_OFF_RET_CELL);
                    emit_call_rt(b, CTX_FN_COPY_VAL);
                    emit_load_slot_ptr(b, cm, &pc, ins->r0, 1u);
                    emit_call_rt(b, CTX_FN_GET_I64);
                    S370_STM(b, 0u, 1u, 11u, CTX_RET_I64_HI);
                }
                emit_proc_epilogue(b);
                break;

            case AUTO_OP_SEQ_CONST:
            case AUTO_OP_REQ_FAST_CONST: {
                uint32_t ro_off = intern_rodata(rodata, ins->str_ptr, ins->str_len);
                emit_materialize_slot_ptr(b, cm, &pc, ins->r1, 1u);
                S370_ST(b, 1u, 0u, 11u, CTX_ARG0);
                emit_load_reloc_addr(b, cm, 0u, 1u, ro_off);
                S370_ST(b, 0u, 0u, 11u, CTX_ARG_PTR);
                emit_load_i32(b, cm, 0u, (int32_t)ins->str_len);
                S370_ST(b, 0u, 0u, 11u, CTX_ARG_LEN);
                emit_frame_addr(b, cm, 1u, pc.off_ret_tmp);
                emit_call_rt(b, CTX_FN_LOAD_STR);
                emit_frame_addr(b, cm, 1u, pc.off_ret_tmp);
                S370_ST(b, 1u, 0u, 11u, CTX_ARG1);
                S370_SR(b, 0u, 0u);
                emit_call_rt(b, CTX_FN_STRCMP);
                /* ins->subop == 0 -> EQ (R1 == 0), subop != 0 -> NE (R1 != 0) */
                S370_LTR(b, 1u, 1u);
                {
                    uint32_t bt = rt_br_placeholder(b, ins->subop ? CC_NE : CC_EQ);
                    uint32_t bd;
                    S370_SR(b, 1u, 1u);
                    bd = rt_br_placeholder(b, CC_ALWAYS);
                    rt_patch_here(b, bt, cm->anchor_off);
                    S370_LA(b, 1u, 0u, 0u, 1u);
                    rt_patch_here(b, bd, cm->anchor_off);
                }
                S370_SR(b, 0u, 0u);
                emit_write_i64(b, cm, &pc, ins->r0, 0u, 1u);
                break;
            }

            case AUTO_OP_STRLEN:
            case AUTO_OP_BLEN_REG:
                emit_materialize_slot_ptr(b, cm, &pc, ins->r1, 1u);
                emit_call_rt(b, CTX_FN_VAL_TO_STR);
                emit_load_slot_ptr(b, cm, &pc, ins->r1, 1u);
                S370_LH(b, 1u, 0u, 1u, CVAL_OFF_LEN);
                S370_SR(b, 0u, 0u);
                emit_write_i64(b, cm, &pc, ins->r0, 0u, 1u);
                break;

            /* --- 1-Based Object / Array Attributes & Register Linking --- */
            case AUTO_OP_LINK:
                emit_materialize_slot_ptr(b, cm, &pc, ins->r1, 1u);
                emit_frame_store32(b, cm, 1u, pc.off_pslots + ins->r0 * 4u, 15u);
                break;

            case AUTO_OP_UNLINK:
                emit_reset_pslot(b, cm, &pc, ins->r0);
                break;

            case AUTO_OP_UNLINK2:
                emit_reset_pslot(b, cm, &pc, ins->r0);
                emit_reset_pslot(b, cm, &pc, ins->r1);
                break;

            case AUTO_OP_SETATTRS:
            case AUTO_OP_MINATTRS:
                if (ins->flags == 0u) emit_load_i32(b, cm, 0u, (int32_t)ins->imm);
                else {
                    emit_read_i64(b, cm, &pc, ins->r1, 0u, 1u);
                    emit_load_i32(b, cm, 0u, (int32_t)ins->imm);
                    S370_AR(b, 0u, 1u);
                }
                emit_load_slot_ptr(b, cm, &pc, ins->r0, 1u);
                emit_call_rt(b, CTX_FN_OBJ_ATTRS);
                break;

            case AUTO_OP_GETATTRS:
                emit_load_slot_ptr(b, cm, &pc, ins->r1, 1u);
                S370_CLI(b, CKIND_OBJ, 1u, CVAL_OFF_KIND);
                {
                    uint32_t is_o = rt_br_placeholder(b, CC_EQ);
                    uint32_t dn;
                    S370_SR(b, 1u, 1u);
                    dn = rt_br_placeholder(b, CC_ALWAYS);
                    rt_patch_here(b, is_o, cm->anchor_off);
                    S370_LH(b, 1u, 0u, 1u, CVAL_OFF_LEN);
                    rt_patch_here(b, dn, cm->anchor_off);
                }
                if (ins->imm != 0) {
                    emit_load_i32(b, cm, 0u, (int32_t)ins->imm);
                    S370_AR(b, 1u, 0u);
                }
                S370_SR(b, 0u, 0u);
                emit_write_i64(b, cm, &pc, ins->r0, 0u, 1u);
                break;

            case AUTO_OP_LINKATTR1:
            case AUTO_OP_MINLINKATTR1:
            case AUTO_OP_MINLINKATTR1_IMM:
                if (op == AUTO_OP_MINLINKATTR1_IMM || (op == AUTO_OP_LINKATTR1 && !(ins->flags & 2u))) {
                    emit_load_i32(b, cm, 0u, (int32_t)ins->imm);
                } else {
                    emit_read_i64(b, cm, &pc, ins->r2, 14u, 15u);
                    emit_load_i32(b, cm, 0u, (int32_t)ins->imm);
                    S370_AR(b, 0u, 15u);
                }
                if (op != AUTO_OP_LINKATTR1) {
                    S370_ST(b, 0u, 0u, 11u, CTX_ARG0);
                    emit_load_slot_ptr(b, cm, &pc, ins->r1, 1u);
                    emit_call_rt(b, CTX_FN_OBJ_ATTRS);
                    S370_L(b, 0u, 0u, 11u, CTX_ARG0);
                }
                emit_load_slot_ptr(b, cm, &pc, ins->r1, 1u);
                emit_call_rt(b, CTX_FN_OBJ_SEL);
                emit_frame_store32(b, cm, 1u, pc.off_pslots + ins->r0 * 4u, 15u);
                break;

            case AUTO_OP_IGETATTR1:
                if (ins->flags == 1u) emit_read_i64(b, cm, &pc, ins->r1, 14u, 0u);
                else                  emit_load_i32(b, cm, 0u, (int32_t)ins->imm);
                emit_load_slot_ptr(b, cm, &pc, ins->r2, 1u);
                emit_call_rt(b, CTX_FN_OBJ_SEL);
                emit_call_rt(b, CTX_FN_GET_I64);
                emit_write_i64(b, cm, &pc, ins->r0, 0u, 1u);
                break;

            case AUTO_OP_ISETATTR1:
                if (ins->flags == 1u || ins->flags == 3u) emit_read_i64(b, cm, &pc, ins->r1, 14u, 0u);
                else if (ins->flags == 2u) emit_load_i32(b, cm, 0u, (int32_t)ins->r1);
                else emit_load_i32(b, cm, 0u, (int32_t)ins->imm);
                S370_ST(b, 0u, 0u, 11u, CTX_ARG0);
                if (ins->flags == 2u || ins->flags == 3u) emit_load_i64_pair(b, cm, 14u, 15u, ins->imm);
                else emit_read_i64(b, cm, &pc, ins->r2, 14u, 15u);
                S370_STM(b, 14u, 15u, 11u, CTX_TMP_I64_HI);
                S370_L(b, 0u, 0u, 11u, CTX_ARG0);
                emit_load_slot_ptr(b, cm, &pc, ins->r0, 1u);
                emit_call_rt(b, CTX_FN_OBJ_SEL);
                emit_call_rt(b, CTX_FN_SET_I64);
                break;

            case AUTO_OP_IGETUNLINK:
                emit_load_slot_ptr(b, cm, &pc, ins->r1, 1u);
                emit_call_rt(b, CTX_FN_GET_I64);
                emit_reset_pslot(b, cm, &pc, ins->r1);
                emit_write_i64(b, cm, &pc, ins->r0, 0u, 1u);
                break;

            case AUTO_OP_ISETUNLINK:
            case AUTO_OP_ISETUNLINK2:
                emit_read_i64(b, cm, &pc, ins->r1, 0u, 1u);
                S370_STM(b, 0u, 1u, 11u, CTX_TMP_I64_HI);
                emit_load_slot_ptr(b, cm, &pc, ins->r0, 1u);
                emit_call_rt(b, CTX_FN_SET_I64);
                emit_reset_pslot(b, cm, &pc, ins->r0);
                if (op == AUTO_OP_ISETUNLINK2) emit_reset_pslot(b, cm, &pc, ins->r2);
                break;

            /* --- CAP_DECIMAL Hardware S/370 Packed Decimal Lowering --- */
            case AUTO_OP_DEC_UNARY:
                switch (ins->aux) {
                    case OP_LOAD_REG_DECIMAL: {
                        uint32_t ro_off = intern_rodata(rodata, ins->str_ptr, ins->str_len);
                        emit_load_reloc_addr(b, cm, 0u, 1u, ro_off);
                        S370_ST(b, 0u, 0u, 11u, CTX_ARG_PTR);
                        emit_load_i32(b, cm, 0u, (int32_t)ins->str_len);
                        S370_ST(b, 0u, 0u, 11u, CTX_ARG_LEN);
                        emit_load_slot_ptr(b, cm, &pc, ins->r0, 1u);
                        emit_call_rt(b, CTX_FN_BCD_FROM_STR);
                        break;
                    }
                    case OP_ITOD_REG:
                    case OP_BTOD_REG:
                    case OP_STOD_REG:
                        emit_materialize_slot_ptr(b, cm, &pc, ins->r0, 0u);
                        emit_load_slot_ptr(b, cm, &pc, ins->r0, 1u);
                        emit_call_rt(b, CTX_FN_BCD_FROM_VAL);
                        break;
                    case OP_DTOS_REG:
                        emit_load_slot_ptr(b, cm, &pc, ins->r0, 1u);
                        emit_call_rt(b, CTX_FN_VAL_TO_STR);
                        break;
                    case OP_DTOI_REG:
                    case OP_DTOB_REG:
                        emit_load_slot_ptr(b, cm, &pc, ins->r0, 1u);
                        emit_call_rt(b, CTX_FN_BCD_TO_I64);
                        if (ins->aux == OP_DTOB_REG) {
                            S370_OR(b, 0u, 1u);
                            {
                                uint32_t z = rt_br_placeholder(b, CC_EQ);
                                S370_LA(b, 1u, 0u, 0u, 1u);
                                rt_patch_here(b, z, cm->anchor_off);
                            }
                            S370_SR(b, 0u, 0u);
                        }
                        emit_write_i64(b, cm, &pc, ins->r0, 0u, 1u);
                        break;
                    default:
                        break;
                }
                break;

            case AUTO_OP_DEC_RRR:
            case AUTO_OP_DEC_LIT: {
                uint32_t dop = 0u;
                int is_cmp = 0;
                unsigned cmp_m = CC_EQ;
                if (op == AUTO_OP_DEC_LIT) {
                    uint32_t ro_off = intern_rodata(rodata, ins->str_ptr, ins->str_len);
                    emit_load_reloc_addr(b, cm, 0u, 1u, ro_off);
                    S370_ST(b, 0u, 0u, 11u, CTX_ARG_PTR);
                    emit_load_i32(b, cm, 0u, (int32_t)ins->str_len);
                    S370_ST(b, 0u, 0u, 11u, CTX_ARG_LEN);
                    emit_frame_addr(b, cm, 1u, pc.off_ret_tmp);
                    emit_call_rt(b, CTX_FN_BCD_FROM_STR);
                }
                switch (ins->aux) {
                    case OP_DADD_REG_REG_REG:
                    case OP_DADD_REG_REG_DECIMAL: dop = 0u; break;
                    case OP_DSUB_REG_REG_REG:
                    case OP_DSUB_REG_REG_DECIMAL:
                    case OP_DSUB_REG_DECIMAL_REG: dop = 1u; break;
                    case OP_DMULT_REG_REG_REG:
                    case OP_DMULT_REG_REG_DECIMAL: dop = 2u; break;
                    case OP_DDIV_REG_REG_REG:
                    case OP_DDIV_REG_REG_DECIMAL:
                    case OP_DDIV_REG_DECIMAL_REG: dop = 3u; break;
                    case OP_DMOD_REG_REG_REG:
                    case OP_DMOD_REG_REG_DECIMAL:
                    case OP_DMOD_REG_DECIMAL_REG: dop = 4u; break;
                    case OP_DIDIV_REG_REG_REG:
                    case OP_DIDIV_REG_REG_DECIMAL:
                    case OP_DIDIV_REG_DECIMAL_REG: dop = 5u; break;
                    case OP_DEQ_REG_REG_REG: case OP_DEQ_REG_REG_DECIMAL: is_cmp = 1; cmp_m = CC_EQ; break;
                    case OP_DNE_REG_REG_REG: case OP_DNE_REG_REG_DECIMAL: is_cmp = 1; cmp_m = CC_NE; break;
                    case OP_DLT_REG_REG_REG: case OP_DLT_REG_REG_DECIMAL: case OP_DLT_REG_DECIMAL_REG: is_cmp = 1; cmp_m = CC_LT; break;
                    case OP_DLTE_REG_REG_REG: case OP_DLTE_REG_REG_DECIMAL: case OP_DLTE_REG_DECIMAL_REG: is_cmp = 1; cmp_m = CC_LE; break;
                    case OP_DGT_REG_REG_REG: case OP_DGT_REG_REG_DECIMAL: case OP_DGT_REG_DECIMAL_REG: is_cmp = 1; cmp_m = CC_GT; break;
                    case OP_DGTE_REG_REG_REG: case OP_DGTE_REG_REG_DECIMAL: case OP_DGTE_REG_DECIMAL_REG: is_cmp = 1; cmp_m = CC_GE; break;
                    default: dop = 0u; break;
                }
                if (op == AUTO_OP_DEC_LIT &&
                    (ins->aux == OP_DSUB_REG_DECIMAL_REG ||
                     ins->aux == OP_DDIV_REG_DECIMAL_REG ||
                     ins->aux == OP_DIDIV_REG_DECIMAL_REG ||
                     ins->aux == OP_DMOD_REG_DECIMAL_REG ||
                     ins->aux == OP_DLT_REG_DECIMAL_REG ||
                     ins->aux == OP_DLTE_REG_DECIMAL_REG ||
                     ins->aux == OP_DGT_REG_DECIMAL_REG ||
                     ins->aux == OP_DGTE_REG_DECIMAL_REG)) {
                    emit_frame_addr(b, cm, 1u, pc.off_ret_tmp);
                    S370_ST(b, 1u, 0u, 11u, CTX_ARG0);
                    emit_materialize_slot_ptr(b, cm, &pc, ins->r1, 1u);
                    S370_ST(b, 1u, 0u, 11u, CTX_ARG1);
                } else if (op == AUTO_OP_DEC_LIT) {
                    emit_materialize_slot_ptr(b, cm, &pc, ins->r1, 1u);
                    S370_ST(b, 1u, 0u, 11u, CTX_ARG0);
                    emit_frame_addr(b, cm, 1u, pc.off_ret_tmp);
                    S370_ST(b, 1u, 0u, 11u, CTX_ARG1);
                } else {
                    emit_materialize_slot_ptr(b, cm, &pc, ins->r1, 1u);
                    S370_ST(b, 1u, 0u, 11u, CTX_ARG0);
                    emit_materialize_slot_ptr(b, cm, &pc, ins->r2, 1u);
                    S370_ST(b, 1u, 0u, 11u, CTX_ARG1);
                }
                if (is_cmp) {
                    uint32_t bt, bd;
                    S370_LA(b, 0u, 0u, 0u, 6u);
                    S370_SR(b, 1u, 1u);
                    emit_call_rt(b, CTX_FN_BCD_OP);
                    S370_LTR(b, 1u, 1u);
                    bt = rt_br_placeholder(b, cmp_m);
                    S370_SR(b, 1u, 1u);
                    bd = rt_br_placeholder(b, CC_ALWAYS);
                    rt_patch_here(b, bt, cm->anchor_off);
                    S370_LA(b, 1u, 0u, 0u, 1u);
                    rt_patch_here(b, bd, cm->anchor_off);
                    S370_SR(b, 0u, 0u);
                    emit_write_i64(b, cm, &pc, ins->r0, 0u, 1u);
                } else {
                    emit_load_slot_ptr(b, cm, &pc, ins->r0, 1u);
                    S370_LA(b, 0u, 0u, 0u, dop);
                    emit_call_rt(b, CTX_FN_BCD_OP);
                }
                break;
            }

            /* --- Direct / Recursive S/370 Procedure Call --- */
            case AUTO_OP_CALL_DIRECT: {
                uint32_t callee_id = ins->aux;
                uint32_t ar = 0u, k;
                if (ins->subop == AUTO_CALL_FIXED) {
                    uint32_t regs[4];
                    ar = ins->flags;
                    regs[0] = ins->r1; regs[1] = ins->r2; regs[2] = ins->r3; regs[3] = ins->target0;
                    for (k = 0u; k < ar && k < 4u; k++) {
                        emit_materialize_slot_ptr(b, cm, &pc, regs[k], 1u);
                        emit_frame_store32(b, cm, 1u, pc.off_cargs + k * 4u, 15u);
                    }
                    emit_load_i32(b, cm, 0u, (int32_t)ar);
                } else {
                    uint32_t win_base = ins->r1 + 1u;
                    uint32_t max_win = pc.n_slots > win_base ? (pc.n_slots - win_base) : 0u;
                    if (max_win > 16u) max_win = 16u;
                    for (k = 0u; k < max_win && k < ins->flags; k++) {
                        emit_materialize_slot_ptr(b, cm, &pc, win_base + k, 1u);
                        emit_frame_store32(b, cm, 1u, pc.off_cargs + k * 4u, 15u);
                    }
                    emit_read_i64(b, cm, &pc, ins->r1, 14u, 0u);
                }
                /* Store ret_cell pointer into callee's frame+72 slot before call! */
                if (ins->r0 != UINT32_MAX && ins->r0 < pc.n_slots && !pc.vr[ins->r0].is_unboxed) {
                    emit_load_slot_ptr(b, cm, &pc, ins->r0, 14u);
                } else {
                    emit_frame_addr(b, cm, 14u, pc.off_ret_tmp);
                    S370_XC(b, 15u, 14u, 0u, 14u, 0u);
                }
                S370_L(b, 15u, 0u, 11u, CTX_STACK_CUR);
                S370_ST(b, 14u, 0u, 15u, FRAME_OFF_RET_CELL);

                emit_frame_addr(b, cm, 1u, pc.off_cargs);
                emit_load_reloc_addr(b, cm, 15u, 2u, callee_id);
                S370_BALR(b, 14u, 15u);
                /* Callee restored R2..R12! If ins->r0 is unboxed, write (R0,R1) into r0 */
                if (ins->r0 != UINT32_MAX && ins->r0 < pc.n_slots && pc.vr[ins->r0].is_unboxed) {
                    emit_write_i64(b, cm, &pc, ins->r0, 0u, 1u);
                }
                /* Refresh R12 if multi-chunk shifted */
                if (pc.multi_chunk) chunk_flush_pool(b, cm, 1);
                break;
            }

            /* --- Synchronous VM Helper Lowering (SAY, Strings, Conversions) --- */
            case AUTO_OP_VM_HELPER: {
                uint32_t hop = ins->aux;
                const rxnano_forge_helper_site *hs = find_cms_hsite(unit, (uint16_t)pc.mod_idx, ins->pc, hop);
                switch (hop) {
                    case OP_SAY_REG:
                    case OP_SAYX_REG:
                        if (ins->r0 < pc.n_slots && pc.vr[ins->r0].is_unboxed) {
                            emit_materialize_slot_ptr(b, cm, &pc, ins->r0, 1u);
                        } else {
                            emit_load_slot_ptr(b, cm, &pc, ins->r0, 1u);
                        }
                        S370_LA(b, 0u, 0u, 0u, (hop == OP_SAY_REG) ? 1u : 0u);
                        emit_call_rt(b, CTX_FN_SAY_VAL);
                        break;

                    case OP_SAY_STRING:
                    case OP_SAYX_STRING:
                        if (hs) {
                            uint32_t ro_off = intern_rodata(rodata, hs->s1, (uint32_t)hs->c1);
                            uint32_t packed = ((uint32_t)hs->c1 << 1u) | (hop == OP_SAY_STRING ? 1u : 0u);
                            emit_load_reloc_addr(b, cm, 1u, 1u, ro_off);
                            emit_load_i32(b, cm, 0u, (int32_t)packed);
                            emit_call_rt(b, CTX_FN_SAY_CSTR);
                        }
                        break;

                    case OP_SAY_INT: {
                        int64_t iv = hs ? hs->c1 : ins->imm;
                        emit_load_i64_pair(b, cm, 0u, 1u, iv);
                        S370_STM(b, 0u, 1u, 11u, CTX_TMP_I64_HI);
                        emit_frame_addr(b, cm, 1u, pc.off_ret_tmp);
                        emit_call_rt(b, CTX_FN_SET_I64);
                        emit_frame_addr(b, cm, 1u, pc.off_ret_tmp);
                        S370_LA(b, 0u, 0u, 0u, 1u);
                        emit_call_rt(b, CTX_FN_SAY_VAL);
                        break;
                    }

                    case OP_LOAD_REG_STRING:
                        if (hs) {
                            uint32_t ro_off = intern_rodata(rodata, hs->s1, (uint32_t)hs->c1);
                            emit_load_reloc_addr(b, cm, 0u, 1u, ro_off);
                            S370_ST(b, 0u, 0u, 11u, CTX_ARG_PTR);
                            emit_load_i32(b, cm, 0u, (int32_t)hs->c1);
                            S370_ST(b, 0u, 0u, 11u, CTX_ARG_LEN);
                            emit_load_slot_ptr(b, cm, &pc, ins->r0, 1u);
                            emit_call_rt(b, CTX_FN_LOAD_STR);
                        }
                        break;

                    case OP_ITOS_REG:
                    case OP_BTOS_REG:
                        emit_materialize_slot_ptr(b, cm, &pc, ins->r0, 1u);
                        emit_call_rt(b, CTX_FN_VAL_TO_STR);
                        break;

                    case OP_ITOS_REG_REG:
                    case OP_BTOS_REG_REG:
                        emit_read_i64(b, cm, &pc, ins->r1, 0u, 1u);
                        if (hop == OP_BTOS_REG_REG) {
                            S370_OR(b, 0u, 1u);
                            {
                                uint32_t z = rt_br_placeholder(b, CC_EQ);
                                S370_LA(b, 1u, 0u, 0u, 1u);
                                rt_patch_here(b, z, cm->anchor_off);
                            }
                            S370_SR(b, 0u, 0u);
                        }
                        S370_STM(b, 0u, 1u, 11u, CTX_TMP_I64_HI);
                        emit_load_slot_ptr(b, cm, &pc, ins->r0, 1u);
                        emit_call_rt(b, CTX_FN_SET_I64);
                        emit_load_slot_ptr(b, cm, &pc, ins->r0, 1u);
                        emit_call_rt(b, CTX_FN_VAL_TO_STR);
                        break;

                    case OP_STOI_REG:
                    case OP_STOB_REG:
                        emit_load_slot_ptr(b, cm, &pc, ins->r0, 1u);
                        emit_call_rt(b, CTX_FN_GET_I64);
                        emit_write_i64(b, cm, &pc, ins->r0, 0u, 1u);
                        break;

                    case OP_STOI_REG_REG:
                    case OP_STOB_REG_REG:
                        emit_load_slot_ptr(b, cm, &pc, ins->r1, 1u);
                        emit_call_rt(b, CTX_FN_GET_I64);
                        if (hop == OP_STOB_REG_REG) {
                            S370_OR(b, 0u, 1u);
                            {
                                uint32_t z = rt_br_placeholder(b, CC_EQ);
                                S370_LA(b, 1u, 0u, 0u, 1u);
                                rt_patch_here(b, z, cm->anchor_off);
                            }
                            S370_SR(b, 0u, 0u);
                        }
                        emit_write_i64(b, cm, &pc, ins->r0, 0u, 1u);
                        break;

                    case OP_ITOD_REG_REG:
                    case OP_BTOD_REG_REG:
                    case OP_STOD_REG_REG:
                        if (hop == OP_BTOD_REG_REG) {
                            emit_read_i64(b, cm, &pc, ins->r1, 0u, 1u);
                            S370_OR(b, 0u, 1u);
                            {
                                uint32_t z = rt_br_placeholder(b, CC_EQ);
                                S370_LA(b, 1u, 0u, 0u, 1u);
                                rt_patch_here(b, z, cm->anchor_off);
                            }
                            S370_SR(b, 0u, 0u);
                            S370_STM(b, 0u, 1u, 11u, CTX_TMP_I64_HI);
                            emit_frame_addr(b, cm, 1u, pc.off_ret_tmp);
                            emit_call_rt(b, CTX_FN_SET_I64);
                            emit_frame_addr(b, cm, 0u, pc.off_ret_tmp);
                        } else {
                            emit_materialize_slot_ptr(b, cm, &pc, ins->r1, 0u);
                        }
                        emit_load_slot_ptr(b, cm, &pc, ins->r0, 1u);
                        emit_call_rt(b, CTX_FN_BCD_FROM_VAL);
                        break;

                    case OP_DTOS_REG_REG:
                        if (ins->r0 != ins->r1) {
                            emit_materialize_slot_ptr(b, cm, &pc, ins->r1, 0u);
                            emit_load_slot_ptr(b, cm, &pc, ins->r0, 1u);
                            emit_call_rt(b, CTX_FN_COPY_VAL);
                        }
                        emit_load_slot_ptr(b, cm, &pc, ins->r0, 1u);
                        emit_call_rt(b, CTX_FN_VAL_TO_STR);
                        break;

                    case OP_DTOI_REG_REG:
                    case OP_DTOB_REG_REG:
                        emit_load_slot_ptr(b, cm, &pc, ins->r1, 1u);
                        emit_call_rt(b, CTX_FN_BCD_TO_I64);
                        if (hop == OP_DTOB_REG_REG) {
                            S370_OR(b, 0u, 1u);
                            {
                                uint32_t z = rt_br_placeholder(b, CC_EQ);
                                S370_LA(b, 1u, 0u, 0u, 1u);
                                rt_patch_here(b, z, cm->anchor_off);
                            }
                            S370_SR(b, 0u, 0u);
                        }
                        emit_write_i64(b, cm, &pc, ins->r0, 0u, 1u);
                        break;

                    case OP_SCONCAT_REG_REG_REG:
                    case OP_CONCAT_REG_REG_REG:
                    case OP_SAPPEND_REG_REG:
                    case OP_APPEND_REG_REG:
                        if (hop == OP_SAPPEND_REG_REG || hop == OP_APPEND_REG_REG) {
                            emit_materialize_slot_ptr(b, cm, &pc, ins->r0, 1u);
                            S370_ST(b, 1u, 0u, 11u, CTX_ARG0);
                            emit_materialize_slot_ptr(b, cm, &pc, ins->r1, 1u);
                            S370_ST(b, 1u, 0u, 11u, CTX_ARG1);
                        } else {
                            emit_materialize_slot_ptr(b, cm, &pc, ins->r1, 1u);
                            S370_ST(b, 1u, 0u, 11u, CTX_ARG0);
                            emit_materialize_slot_ptr(b, cm, &pc, ins->r2, 1u);
                            S370_ST(b, 1u, 0u, 11u, CTX_ARG1);
                        }
                        emit_load_slot_ptr(b, cm, &pc, ins->r0, 1u);
                        S370_LA(b, 0u, 0u, 0u,
                                (hop == OP_SCONCAT_REG_REG_REG || hop == OP_SAPPEND_REG_REG) ? 1u : 0u);
                        emit_call_rt(b, CTX_FN_CONCAT);
                        break;

                    case OP_SCONCAT_REG_REG_STRING:
                    case OP_SCONCAT_REG_STRING_REG:
                    case OP_CONCAT_REG_REG_STRING:
                    case OP_CONCAT_REG_STRING_REG:
                        if (hs) {
                            uint32_t ro_off = intern_rodata(rodata, hs->s1, (uint32_t)hs->c1);
                            emit_load_reloc_addr(b, cm, 0u, 1u, ro_off);
                            S370_ST(b, 0u, 0u, 11u, CTX_ARG_PTR);
                            emit_load_i32(b, cm, 0u, (int32_t)hs->c1);
                            S370_ST(b, 0u, 0u, 11u, CTX_ARG_LEN);
                            emit_frame_addr(b, cm, 1u, pc.off_ret_tmp);
                            emit_call_rt(b, CTX_FN_LOAD_STR);
                            if (hop == OP_SCONCAT_REG_STRING_REG || hop == OP_CONCAT_REG_STRING_REG) {
                                emit_frame_addr(b, cm, 1u, pc.off_ret_tmp);
                                S370_ST(b, 1u, 0u, 11u, CTX_ARG0);
                                emit_materialize_slot_ptr(b, cm, &pc, ins->r1, 1u);
                                S370_ST(b, 1u, 0u, 11u, CTX_ARG1);
                            } else {
                                emit_materialize_slot_ptr(b, cm, &pc, ins->r1, 1u);
                                S370_ST(b, 1u, 0u, 11u, CTX_ARG0);
                                emit_frame_addr(b, cm, 1u, pc.off_ret_tmp);
                                S370_ST(b, 1u, 0u, 11u, CTX_ARG1);
                            }
                            emit_load_slot_ptr(b, cm, &pc, ins->r0, 1u);
                            S370_LA(b, 0u, 0u, 0u,
                                    (hop == OP_SCONCAT_REG_REG_STRING || hop == OP_SCONCAT_REG_STRING_REG) ? 1u : 0u);
                            emit_call_rt(b, CTX_FN_CONCAT);
                        }
                        break;

                    case OP_SEQ_REG_REG_REG:
                    case OP_SNE_REG_REG_REG:
                    case OP_SLT_REG_REG_REG:
                    case OP_SLTE_REG_REG_REG:
                    case OP_SGT_REG_REG_REG:
                    case OP_SGTE_REG_REG_REG:
                    case OP_REQ_REG_REG_REG:
                    case OP_RNE_REG_REG_REG:
                    case OP_RLT_REG_REG_REG:
                    case OP_RLTE_REG_REG_REG:
                    case OP_RGT_REG_REG_REG:
                    case OP_RGTE_REG_REG_REG: {
                        unsigned cm_msk = CC_EQ;
                        uint32_t bt, bd;
                        emit_materialize_slot_ptr(b, cm, &pc, ins->r1, 1u);
                        S370_ST(b, 1u, 0u, 11u, CTX_ARG0);
                        emit_materialize_slot_ptr(b, cm, &pc, ins->r2, 1u);
                        S370_ST(b, 1u, 0u, 11u, CTX_ARG1);
                        S370_SR(b, 0u, 0u);
                        emit_call_rt(b, CTX_FN_STRCMP);
                        S370_LTR(b, 1u, 1u);
                        if (hop == OP_SNE_REG_REG_REG || hop == OP_RNE_REG_REG_REG) cm_msk = CC_NE;
                        else if (hop == OP_SLT_REG_REG_REG || hop == OP_RLT_REG_REG_REG) cm_msk = CC_LT;
                        else if (hop == OP_SLTE_REG_REG_REG || hop == OP_RLTE_REG_REG_REG) cm_msk = CC_LE;
                        else if (hop == OP_SGT_REG_REG_REG || hop == OP_RGT_REG_REG_REG) cm_msk = CC_GT;
                        else if (hop == OP_SGTE_REG_REG_REG || hop == OP_RGTE_REG_REG_REG) cm_msk = CC_GE;
                        bt = rt_br_placeholder(b, cm_msk);
                        S370_SR(b, 1u, 1u);
                        bd = rt_br_placeholder(b, CC_ALWAYS);
                        rt_patch_here(b, bt, cm->anchor_off);
                        S370_LA(b, 1u, 0u, 0u, 1u);
                        rt_patch_here(b, bd, cm->anchor_off);
                        S370_SR(b, 0u, 0u);
                        emit_write_i64(b, cm, &pc, ins->r0, 0u, 1u);
                        break;
                    }

                    case OP_SUBSTRING_REG_REG_REG_REG:
                    case OP_TRIML_REG_REG_REG:
                    case OP_STRCHAR_REG_REG_REG:
                        emit_materialize_slot_ptr(b, cm, &pc, ins->r1, 1u);
                        S370_ST(b, 1u, 0u, 11u, CTX_ARG0);
                        emit_read_i64(b, cm, &pc, ins->r2, 14u, 1u);
                        if (hop == OP_STRCHAR_REG_REG_REG) {
                            /* STRCHAR is 0-based index, length 1 */
                            S370_LA(b, 1u, 0u, 1u, 1u);
                            S370_ST(b, 1u, 0u, 11u, CTX_ARG1);
                            S370_LA(b, 1u, 0u, 0u, 1u);
                            S370_ST(b, 1u, 0u, 11u, CTX_ARG2);
                        } else if (hop == OP_TRIML_REG_REG_REG) {
                            S370_LA(b, 1u, 0u, 1u, 1u);
                            S370_ST(b, 1u, 0u, 11u, CTX_ARG1);
                            S370_L(b, 1u, 0u, 11u, CTX_K_M1);
                            S370_ST(b, 1u, 0u, 11u, CTX_ARG2);
                        } else {
                            /* SUBSTRING r0, r1(src), r2(0-based start), r3(len) */
                            S370_LA(b, 1u, 0u, 1u, 1u);
                            S370_ST(b, 1u, 0u, 11u, CTX_ARG1);
                            emit_read_i64(b, cm, &pc, ins->r3, 14u, 1u);
                            S370_ST(b, 1u, 0u, 11u, CTX_ARG2);
                        }
                        emit_load_slot_ptr(b, cm, &pc, ins->r0, 1u);
                        emit_call_rt(b, CTX_FN_SUBSTR);
                        break;

                    case OP_STRPOS_REG_REG_REG:
                        emit_materialize_slot_ptr(b, cm, &pc, ins->r1, 1u);
                        S370_ST(b, 1u, 0u, 11u, CTX_ARG0);
                        emit_materialize_slot_ptr(b, cm, &pc, ins->r2, 1u);
                        S370_ST(b, 1u, 0u, 11u, CTX_ARG1);
                        S370_LA(b, 1u, 0u, 0u, 1u);
                        S370_ST(b, 1u, 0u, 11u, CTX_ARG2);
                        emit_call_rt(b, CTX_FN_STRPOS);
                        S370_SR(b, 0u, 0u);
                        emit_write_i64(b, cm, &pc, ins->r0, 0u, 1u);
                        break;

                    case OP_STRUPPER_REG_REG:
                    case OP_STRLOWER_REG_REG:
                        emit_materialize_slot_ptr(b, cm, &pc, ins->r1, 1u);
                        S370_ST(b, 1u, 0u, 11u, CTX_ARG0);
                        emit_load_slot_ptr(b, cm, &pc, ins->r0, 1u);
                        S370_LA(b, 0u, 0u, 0u, (hop == OP_STRUPPER_REG_REG) ? 1u : 0u);
                        emit_call_rt(b, CTX_FN_STRCASE);
                        break;

                    case OP_COPY_REG_REG:
                    case OP_MOVE_REG_REG:
                    case OP_SCOPY_REG_REG:
                        emit_materialize_slot_ptr(b, cm, &pc, ins->r1, 0u);
                        emit_load_slot_ptr(b, cm, &pc, ins->r0, 1u);
                        emit_call_rt(b, CTX_FN_COPY_VAL);
                        break;

                    case OP_NULL_REG:
                    case OP_BCLEAR_REG:
                        emit_load_slot_ptr(b, cm, &pc, ins->r0, 1u);
                        S370_XC(b, 15u, 1u, 0u, 1u, 0u);
                        break;

                    default:
                        break;
                }
                break;
            }

            case AUTO_OP_DEOPT:
                S370_LA(b, 0u, 0u, 0u, RXSIGNAL_NOT_IMPLEMENTED);
                emit_call_rt(b, CTX_FN_PANIC);
                break;

            default:
                break;
        }
    }

    pc.ir_code_off[d->inst_count] = b->len;
    if (pc.multi_chunk && is_tgt[d->inst_count]) {
        chunk_flush_pool(b, cm, 1);
        pc.ir_code_off[d->inst_count] = b->len - 2u;
    }

    /* Fallthrough default return 0 */
    S370_SR(b, 0u, 0u);
    S370_SR(b, 1u, 1u);
    S370_STM(b, 0u, 1u, 11u, CTX_RET_I64_HI);
    emit_proc_epilogue(b);
    *out_code_len = b->len - *out_code_off; /* Pure instruction span before trailing literal pool */

    /* Flush final chunk literal pool (no trailing BALR needed after BR R14!) */
    chunk_flush_pool(b, cm, 0);

    /* Resolve intra-procedure 12-bit RX branches (BC & BCT) and multi-chunk IR label fixups */
    for (i = 0u; i < pc.br_cnt; i++) {
        uint32_t tgt_idx = pc.br_fixes[i].target_ir_idx;
        uint32_t tgt_off = (tgt_idx <= d->inst_count) ? pc.ir_code_off[tgt_idx] : pc.ir_code_off[d->inst_count];
        uint32_t disp = tgt_off - pc.br_fixes[i].chunk_anchor;
        if (disp > 4095u) {
            free(pc.br_fixes); free(pc.vr); free(pc.ir_code_off); free(is_tgt);
            return 0;
        }
        patch_rx_disp(b, pc.br_fixes[i].ins_off, 12u, disp);
    }
    for (i = pre_fix_idx; i < cm->abs_fix_cnt; i++) {
        if (cm->abs_fixes[i].rel_kind == 4u) {
            uint32_t tgt_idx = cm->abs_fixes[i].payload;
            uint32_t tgt_off = (tgt_idx <= d->inst_count) ? pc.ir_code_off[tgt_idx] : pc.ir_code_off[d->inst_count];
            cm->abs_fixes[i].rel_kind = 3u; /* absolute code offset */
            cm->abs_fixes[i].payload  = tgt_off;
        }
    }

    free(pc.br_fixes);
    free(pc.vr);
    free(pc.ir_code_off);
    free(is_tgt);
    return 1;
}

/* =========================================================================
 * CMS24 MODULE Packaging & Entry Point (rxnano_forge_emit_cms370)
 * ========================================================================= */
static int write_cms_rec(FILE *fp, const void *buf, uint32_t sz, int vrec) {
    if (vrec) {
        unsigned char pfx[2];
        put_be16_at(pfx, (uint16_t)sz);
        if (fwrite(pfx, 1u, 2u, fp) != 2u) return 0;
    }
    if (sz > 0u && fwrite(buf, 1u, sz, fp) != sz) return 0;
    return 1;
}

int rxnano_forge_emit_cms370(const rxnano_forge_unit *unit) {
    s370_buf code_buf, rodata_buf;
    s370_chunk_mgr cm;
    cms370_rt_offs ro;
    s370_alloc_stats total_stats;
    uint32_t *mod_glob_bases = NULL;
    uint32_t *proc_code_offs = NULL;
    uint32_t *proc_code_lens = NULL;
    uint16_t *proc_reg_masks = NULL;
    uint32_t total_globals = 0u;
    uint32_t m, i;
    uint32_t code_end_off, rt_funcs_end, witness_off, rodata_base_off, ctx_base_off;
    uint32_t globals_base_off, stack_base_off, heap_base_off, image_size;
    unsigned char *image = NULL;
    unsigned char header[80];
    FILE *fp = NULL;
    int ok = 0;

    if (!unit || !unit->batch || !unit->output_path || !*unit->output_path) return 0;

    memset(&code_buf, 0, sizeof(code_buf));
    memset(&rodata_buf, 0, sizeof(rodata_buf));
    memset(&cm, 0, sizeof(cm));
    memset(&total_stats, 0, sizeof(total_stats));

    mod_glob_bases = (uint32_t *)calloc(unit->module_count ? unit->module_count : 1u, sizeof(uint32_t));
    proc_code_offs = (uint32_t *)calloc(unit->total_proc_count ? unit->total_proc_count : 1u, sizeof(uint32_t));
    proc_code_lens = (uint32_t *)calloc(unit->total_proc_count ? unit->total_proc_count : 1u, sizeof(uint32_t));
    proc_reg_masks = (uint16_t *)calloc(unit->total_proc_count ? unit->total_proc_count : 1u, sizeof(uint16_t));
    if (!mod_glob_bases || !proc_code_offs || !proc_code_lens || !proc_reg_masks) goto cleanup;

    for (m = 0u; m < unit->module_count; m++) {
        mod_glob_bases[m] = total_globals;
        total_globals += unit->modules[m].num_globals;
    }

    /* 1. Emit CMS24 startup & base-S/370 micro-runtime at offset 0 (0x00020000) */
    emit_cms370_micro_runtime(&code_buf, &cm, unit, total_globals, &ro);

    /* Default stub for any cold/unreachable proc_id: panic NOT_IMPLEMENTED */
    {
        uint32_t cold_stub_off;
        s370_align_code4(&code_buf);
        cold_stub_off = code_buf.len;
        S370_LA(&code_buf, 0u, 0u, 0u, RXSIGNAL_NOT_IMPLEMENTED);
        emit_call_rt(&code_buf, CTX_FN_PANIC);
        rt_funcs_end = code_buf.len;
        for (i = 0u; i < unit->total_proc_count; i++) {
            proc_code_offs[i] = cold_stub_off;
        }
    }

    /* 2. Compile every reachable procedure with linear-scan R2..R10 GPR allocation */
    for (i = 0u; i < unit->batch->proc_count; i++) {
        const rxvm_auto_proc_desc *d = &unit->batch->procs[i];
        uint32_t poff = 0u, plen = 0u;
        if (!emit_cms370_procedure(&code_buf, &cm, &rodata_buf, unit, d,
                                   mod_glob_bases, &poff, &plen, &total_stats)) {
            fprintf(stderr, "ERROR: CMS370 S/370 codegen failed on procedure %u\n",
                    (unsigned)d->proc_id);
            goto cleanup;
        }
        if (d->proc_id < unit->total_proc_count) {
            proc_code_offs[d->proc_id] = poff;
            proc_code_lens[d->proc_id] = plen;
            proc_reg_masks[d->proc_id] = total_stats.proc_reg_mask;
        }
    }
    s370_align_code4(&code_buf);
    code_end_off = code_buf.len;
    if (code_buf.oom || rodata_buf.oom) goto cleanup;

    /* 3. Assemble complete 24-bit CMS MODULE image:
     *    [0 .. code_end_off)          : Pure base-S/370 executable machine code
     *    [witness_off .. rodata_base) : "RXNFCMS1" structural witness descriptor
     *    [rodata_base .. ctx_base)    : String & decimal literal .rodata pool
     *    [ctx_base .. globals_base)   : 1,536-byte R11 runtime context & IBM-1047 TR table
     *    [globals_base .. stack_base) : Module global cms_val[] slots
     *    [stack_base .. heap_base)    : 16 KiB CMS call-frame & spill stack
     *    [heap_base .. image_size)    : 32 KiB bump heap arena
     */
    witness_off = (code_end_off + 7u) & ~7u;
    rodata_base_off = witness_off + 32u + (uint32_t)unit->batch->proc_count * 12u;
    rodata_base_off = (rodata_base_off + 7u) & ~7u;
    ctx_base_off    = ((rodata_base_off + rodata_buf.len) + 15u) & ~15u;
    globals_base_off = (ctx_base_off + CTX_TOTAL_BYTES + 15u) & ~15u;
    stack_base_off  = (globals_base_off + (total_globals ? total_globals : 1u) * CVAL_BYTES + 15u) & ~15u;
    heap_base_off   = stack_base_off + CMS370_STACK_BYTES;
    image_size      = (heap_base_off + CMS370_HEAP_BYTES + 7u) & ~7u;

    if (CMS370_ORIGIN + image_size >= 0x01000000u) {
        fprintf(stderr, "ERROR: CMS370 MODULE image (%u B) exceeds 24-bit S/370 address space\n",
                (unsigned)image_size);
        goto cleanup;
    }

    image = (unsigned char *)calloc(1u, image_size);
    if (!image) goto cleanup;

    memcpy(image, code_buf.data, code_buf.len);
    if (rodata_buf.len > 0u) {
        memcpy(image + rodata_base_off, rodata_buf.data, rodata_buf.len);
    }

    /* Populate "RXNFCMS1" witness block in .rodata (after code_end_off) */
    memcpy(image + witness_off, "RXNFCMS1", 8u);
    put_be32_at(image + witness_off + 8u,  0u);
    put_be32_at(image + witness_off + 12u, code_end_off);
    put_be16_at(image + witness_off + 16u, (uint16_t)unit->batch->proc_count);
    put_be16_at(image + witness_off + 18u, (uint16_t)(total_stats.single_allocs > 0xFFFFu ? 0xFFFFu : total_stats.single_allocs));
    put_be16_at(image + witness_off + 20u, (uint16_t)(total_stats.pair_allocs > 0xFFFFu ? 0xFFFFu : total_stats.pair_allocs));
    put_be16_at(image + witness_off + 22u, (uint16_t)(total_stats.bct_emitted > 0xFFFFu ? 0xFFFFu : total_stats.bct_emitted));
    put_be16_at(image + witness_off + 24u, (uint16_t)ro.startup_ins_end);
    put_be16_at(image + witness_off + 26u, (uint16_t)ro.rt_funcs_start);
    put_be32_at(image + witness_off + 28u, rt_funcs_end);
    for (i = 0u; i < unit->batch->proc_count; i++) {
        uint32_t pid = unit->batch->procs[i].proc_id;
        uint32_t ent = witness_off + 32u + i * 12u;
        put_be32_at(image + ent + 0u, (pid < unit->total_proc_count) ? proc_code_offs[pid] : 0u);
        put_be32_at(image + ent + 4u, (pid < unit->total_proc_count) ? proc_code_lens[pid] : 0u);
        put_be16_at(image + ent + 8u, (uint16_t)pid);
        put_be16_at(image + ent + 10u, (pid < unit->total_proc_count) ? proc_reg_masks[pid] : 0u);
    }

    /* Patch startup bootstrap address constants */
    put_be32_at(image + ro.patch_ctx_addr,     CMS370_ORIGIN + ctx_base_off);
    put_be32_at(image + ro.patch_stack_base,   CMS370_ORIGIN + stack_base_off);
    put_be32_at(image + ro.patch_stack_lim,    CMS370_ORIGIN + heap_base_off);
    put_be32_at(image + ro.patch_heap_base,    CMS370_ORIGIN + heap_base_off);
    put_be32_at(image + ro.patch_heap_lim,     CMS370_ORIGIN + image_size);
    put_be32_at(image + ro.patch_globals_base, CMS370_ORIGIN + globals_base_off);

    /* Apply all recorded 32-bit absolute relocations (rodata, proc targets, code labels) */
    for (i = 0u; i < cm.abs_fix_cnt; i++) {
        uint32_t ioff = cm.abs_fixes[i].img_off;
        uint32_t pay  = cm.abs_fixes[i].payload;
        uint32_t val  = 0u;
        if (cm.abs_fixes[i].rel_kind == 1u) {
            val = CMS370_ORIGIN + rodata_base_off + pay;
        } else if (cm.abs_fixes[i].rel_kind == 2u) {
            uint32_t poff = (pay < unit->total_proc_count) ? proc_code_offs[pay] : proc_code_offs[0];
            val = CMS370_ORIGIN + poff;
        } else if (cm.abs_fixes[i].rel_kind == 3u) {
            val = CMS370_ORIGIN + pay;
        }
        if (ioff + 4u <= image_size) put_be32_at(image + ioff, val);
    }

    /* Populate R11 runtime context function vector, constants, & IBM-1047 TR table */
    {
        unsigned char *ctx = image + ctx_base_off;
        static const unsigned char k_typlin_ebcdic[8] = {
            0xE3u, 0xE8u, 0xD7u, 0xD3u, 0xC9u, 0xD5u, 0x40u, 0x40u /* "TYPLIN  " */
        };
        uint32_t c;

        put_be32_at(ctx + CTX_FN_ALLOC,        CMS370_ORIGIN + ro.fn_alloc);
        put_be32_at(ctx + CTX_FN_SAY_VAL,      CMS370_ORIGIN + ro.fn_say_val);
        put_be32_at(ctx + CTX_FN_SAY_CSTR,     CMS370_ORIGIN + ro.fn_say_cstr);
        put_be32_at(ctx + CTX_FN_FLUSH_LINE,   CMS370_ORIGIN + ro.fn_flush_line);
        put_be32_at(ctx + CTX_FN_GET_I64,      CMS370_ORIGIN + ro.fn_get_i64);
        put_be32_at(ctx + CTX_FN_SET_I64,      CMS370_ORIGIN + ro.fn_set_i64);
        put_be32_at(ctx + CTX_FN_LOAD_STR,     CMS370_ORIGIN + ro.fn_load_str);
        put_be32_at(ctx + CTX_FN_COPY_VAL,     CMS370_ORIGIN + ro.fn_copy_val);
        put_be32_at(ctx + CTX_FN_CONCAT,       CMS370_ORIGIN + ro.fn_concat);
        put_be32_at(ctx + CTX_FN_STRCMP,       CMS370_ORIGIN + ro.fn_strcmp);
        put_be32_at(ctx + CTX_FN_VAL_TO_STR,   CMS370_ORIGIN + ro.fn_val_to_str);
        put_be32_at(ctx + CTX_FN_SUBSTR,       CMS370_ORIGIN + ro.fn_substr);
        put_be32_at(ctx + CTX_FN_STRPOS,       CMS370_ORIGIN + ro.fn_strpos);
        put_be32_at(ctx + CTX_FN_STRCASE,      CMS370_ORIGIN + ro.fn_strcase);
        put_be32_at(ctx + CTX_FN_BCD_FROM_STR, CMS370_ORIGIN + ro.fn_bcd_from_str);
        put_be32_at(ctx + CTX_FN_BCD_FROM_VAL, CMS370_ORIGIN + ro.fn_bcd_from_val);
        put_be32_at(ctx + CTX_FN_BCD_OP,       CMS370_ORIGIN + ro.fn_bcd_op);
        put_be32_at(ctx + CTX_FN_BCD_TO_I64,   CMS370_ORIGIN + ro.fn_bcd_to_i64);
        put_be32_at(ctx + CTX_FN_I64_MUL,      CMS370_ORIGIN + ro.fn_i64_mul);
        put_be32_at(ctx + CTX_FN_I64_DIVMOD,   CMS370_ORIGIN + ro.fn_i64_divmod);
        put_be32_at(ctx + CTX_FN_OBJ_ATTRS,    CMS370_ORIGIN + ro.fn_obj_attrs);
        put_be32_at(ctx + CTX_FN_OBJ_SEL,      CMS370_ORIGIN + ro.fn_obj_sel);
        put_be32_at(ctx + CTX_FN_PANIC,        CMS370_ORIGIN + ro.fn_panic);

        put_be32_at(ctx + CTX_K_ZERO,       0u);
        put_be32_at(ctx + CTX_K_ONE,        1u);
        put_be32_at(ctx + CTX_K_M1,         0xFFFFFFFFu);
        put_be32_at(ctx + CTX_K_SIGN32,     0x80000000u);
        put_be32_at(ctx + CTX_K_130,        130u);
        put_be32_at(ctx + CTX_K_TYPLIN_HI,  0x01000000u);
        put_be32_at(ctx + CTX_K_TYPLIN_FLG, 0xC2800000u);
        ctx[CTX_K_PZERO + 15u] = 0x0Cu; /* Valid 16-byte S/370 Packed Decimal +0 */
        memcpy(ctx + CTX_K_TYPLIN_CMD, k_typlin_ebcdic, 8u);
        memcpy(ctx + CTX_K_PANIC_MSG,  "PANIC: SIGNAL ", 14u);

        for (c = 0u; c < 256u; c++) {
            unsigned char eb = 0x6Fu; /* EBCDIC '?' fallback */
            if (c >= 32u && c <= 126u) eb = k_ascii_1047[c - 32u];
            else if (c == 0x09u)       eb = 0x40u;
            ctx[CTX_TR_TABLE + c] = eb;
        }
    }

    /* 4. Serialize 80-byte CMS24 NOMAP MODULE header + <=65535-byte image chunks */
    memset(header, 0, sizeof(header));
    put_be32_at(header + 0u,  CMS370_ORIGIN + ro.entry_off); /* STRTADDR */
    put_be32_at(header + 4u,  CMS370_ORIGIN);                /* FRSTLOC  */
    put_be32_at(header + 8u,  CMS370_ORIGIN + image_size);   /* LASTLOC (exclusive) */
    put_be32_at(header + 12u, CMS370_ORIGIN + image_size);   /* LOCCNT   */
    header[43] = 0x80u;                                      /* NOMAP    */

    fp = fopen(unit->output_path, "wb");
    if (!fp) {
        fprintf(stderr, "ERROR: cannot open CMS370 MODULE output '%s'\n", unit->output_path);
        goto cleanup;
    }
    if (!write_cms_rec(fp, header, 80u, unit->cms_vrec_framing)) goto cleanup;
    {
        uint32_t at = 0u;
        while (at < image_size) {
            uint32_t n = image_size - at;
            if (n > 65535u) n = 65535u;
            if (!write_cms_rec(fp, image + at, n, unit->cms_vrec_framing)) goto cleanup;
            at += n;
        }
    }
    if (fclose(fp) != 0) { fp = NULL; goto cleanup; }
    fp = NULL;
    ok = 1;

cleanup:
    if (fp) fclose(fp);
    free(image);
    free(cm.abs_fixes);
    free(code_buf.data);
    free(rodata_buf.data);
    free(mod_glob_bases);
    free(proc_code_offs);
    free(proc_code_lens);
    free(proc_reg_masks);
    return ok;
}

/*
 * cREXX License (MIT)
 *
 * Copyright (c) 2020-2026 Adrian Sutherland, Peter Jacob, Rene Jansen
 *
 * Maintained structural System/370 (GA22-7000) disassembler, Poletto-Sarkar
 * R2..R10 register-allocation witness, & CMS24 NOMAP MODULE validator for
 * Direct-to-VM/370-CMS-MODULE Nano-Forge (NFG-AC-05: --runtime=rxnano --target=cms370).
 */

#include <inttypes.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef _WIN32
#include <direct.h>
#include <process.h>
#else
#include <sys/stat.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <unistd.h>
#endif

#define CMS370_ORIGIN 0x00020000u

static uint16_t rd_be16(const unsigned char *p) {
    return (uint16_t)(((uint16_t)p[0] << 8u) | (uint16_t)p[1]);
}

static uint32_t rd_be32(const unsigned char *p) {
    return ((uint32_t)p[0] << 24u) | ((uint32_t)p[1] << 16u) |
           ((uint32_t)p[2] << 8u)  |  (uint32_t)p[3];
}

static int run_tool(const char *exe, const char *const *argv) {
#ifdef _WIN32
    intptr_t rc = _spawnv(_P_WAIT, exe, (const char *const *)argv);
    return (int)rc;
#else
    pid_t pid = fork();
    int st = 0;
    if (pid < 0) return -1;
    if (pid == 0) {
        execv(exe, (char *const *)(uintptr_t)argv);
        _exit(127);
    }
    if (waitpid(pid, &st, 0) < 0) return -1;
    if (WIFEXITED(st)) return WEXITSTATUS(st);
    return -1;
#endif
}

static unsigned char *slurp_file(const char *path, size_t *out_sz) {
    FILE *fp = fopen(path, "rb");
    long sz;
    unsigned char *buf;
    if (!fp) return NULL;
    if (fseek(fp, 0L, SEEK_END) != 0) { fclose(fp); return NULL; }
    sz = ftell(fp);
    if (sz <= 0 || fseek(fp, 0L, SEEK_SET) != 0) { fclose(fp); return NULL; }
    buf = (unsigned char *)malloc((size_t)sz);
    if (!buf) { fclose(fp); return NULL; }
    if (fread(buf, 1u, (size_t)sz, fp) != (size_t)sz) {
        free(buf);
        fclose(fp);
        return NULL;
    }
    fclose(fp);
    *out_sz = (size_t)sz;
    return buf;
}

typedef struct s370_dis_stats {
    uint32_t total_ins;
    uint32_t bct_count;
    uint32_t balr_r12_count;
    uint32_t reg_alu_r2_r10;
    uint32_t svc202_count;
    uint32_t tr_count;
    uint32_t bcd_zap_count;
    uint32_t bcd_cp_count;
    uint32_t bcd_ap_count;
    uint32_t bcd_sp_count;
    uint32_t bcd_mp_count;
    uint32_t bcd_dp_count;
    uint32_t bcd_srp_count;
    uint32_t bcd_cvd_cvb_count;
    uint32_t bcd_unpk_count;
} s370_dis_stats;

/* Strictly authentic GA22-7000 Base System/370 opcode & architectural field validator.
 * Rejects any XA/ESA/390/zArch extension (0xA7xx, 0xB2xx, 0x0B, 0x0C, 0xC0xx, 0xE3xx, 0xEBxx)
 * and enforces even-odd register pair, shift r3==0, Packed Decimal L1/L2, and SVC 202 rules. */
static int validate_s370_span(const unsigned char *img, uint32_t img_len,
                              uint32_t start_off, uint32_t end_off,
                              uint32_t code_end_off,
                              int is_proc_body,
                              s370_dis_stats *st) {
    uint32_t pc = start_off;
    uint32_t r12_anchor = start_off;

    if (end_off > img_len || start_off > end_off) {
        fprintf(stderr, "FAIL: invalid span [%u..%u) for image size %u\n",
                (unsigned)start_off, (unsigned)end_off, (unsigned)img_len);
        return 0;
    }

    while (pc < end_off) {
        uint8_t op = img[pc];
        uint32_t ilen = 0u;
        unsigned r1 = 0u, r2 = 0u;

        /* Instruction length by S/370 top 2 opcode bits:
         *   00 -> 2B (RR), 01 -> 4B (RX), 10 -> 4B (RS/SI), 11 -> 6B (SS) */
        switch (op >> 6u) {
            case 0u: ilen = 2u; break;
            case 1u: ilen = 4u; break;
            case 2u: ilen = 4u; break;
            default: ilen = 6u; break;
        }
        if (pc + ilen > end_off) {
            fprintf(stderr, "FAIL: truncated S/370 instruction 0x%02X at offset 0x%X (end 0x%X)\n",
                    (unsigned)op, (unsigned)pc, (unsigned)end_off);
            return 0;
        }

        /* Explicit rejection of post-S/370 (XA/ESA/390/zArch) opcodes */
        if (op == 0x0Bu || op == 0x0Cu || op == 0xA5u || op == 0xA7u ||
            op == 0xB2u || op == 0xB9u || op == 0xC0u || op == 0xC2u ||
            op == 0xC4u || op == 0xC6u || op == 0xE3u || op == 0xEBu ||
            op == 0xECu || op == 0xEDu) {
            fprintf(stderr, "FAIL: forbidden non-base-S/370 XA/ESA/zArch opcode 0x%02X at 0x%X\n",
                    (unsigned)op, (unsigned)pc);
            return 0;
        }

        r1 = (unsigned)(img[pc + 1u] >> 4u) & 0xFu;
        r2 = (unsigned)(img[pc + 1u] & 0xFu);

        switch (op) {
            /* --- Base S/370 RR (2-byte) --- */
            case 0x05u: /* BALR */
                if (r1 == 12u && r2 == 0u) {
                    /* Permanent invariant: inside micro-runtime [rt_funcs_start..rt_funcs_end),
                     * every BALR R12, 0 (except terminal rt_panic) must be immediately preceded
                     * by STM R2, R14, disp(R11) (0x90 0x2E 0xB* **) so caller R12 is preserved! */
                    if (!is_proc_body && start_off > 0u) {
                        int has_stm_2_14 = (pc >= start_off + 4u &&
                                            img[pc - 4u] == 0x90u &&
                                            img[pc - 3u] == 0x2Eu &&
                                            (img[pc - 2u] >> 4u) == 11u);
                        int is_panic_entry = (pc + 6u <= end_off &&
                                              img[pc + 2u] == 0x18u && img[pc + 3u] == 0x80u &&
                                              img[pc + 4u] == 0x12u && img[pc + 5u] == 0x88u);
                        if (!has_stm_2_14 && !is_panic_entry) {
                            fprintf(stderr,
                                    "FAIL: micro-runtime BALR R12,0 at 0x%X lacks preceding STM R2,R14 save!\n",
                                    (unsigned)pc);
                            return 0;
                        }
                    }
                    r12_anchor = pc + 2u;
                    st->balr_r12_count++;
                }
                break;
            case 0x06u: /* BCTR */
            case 0x07u: /* BCR */
                break;
            case 0x0Au: /* SVC */
                if (img[pc + 1u] == 202u) {
                    uint32_t err_fw;
                    if (((pc + 2u) & 3u) != 0u || pc + 6u > end_off) {
                        fprintf(stderr, "FAIL: SVC 202 inline error fullword not 4B-aligned at 0x%X\n",
                                (unsigned)pc);
                        return 0;
                    }
                    err_fw = rd_be32(img + pc + 2u);
                    if (err_fw != CMS370_ORIGIN + pc + 6u || pc + 6u > code_end_off) {
                        fprintf(stderr, "FAIL: SVC 202 inline error fullword 0x%08X != expected 0x%08X\n",
                                (unsigned)err_fw, (unsigned)(CMS370_ORIGIN + pc + 6u));
                        return 0;
                    }
                    st->svc202_count++;
                    st->total_ins++;
                    pc += 6u; /* 2B SVC 202 + 4B inline CMS error-return fullword */
                    continue;
                }
                break;
            case 0x10u: /* LPR */
            case 0x11u: /* LNR */
            case 0x12u: /* LTR */
            case 0x13u: /* LCR */
            case 0x14u: /* NR  */
            case 0x15u: /* CLR */
            case 0x16u: /* OR  */
            case 0x17u: /* XR  */
            case 0x18u: /* LR  */
            case 0x19u: /* CR  */
            case 0x1Au: /* AR  */
            case 0x1Bu: /* SR  */
            case 0x1Eu: /* ALR */
            case 0x1Fu: /* SLR */
                if (is_proc_body && (r1 >= 2u && r1 <= 10u) &&
                    (op == 0x18u || op == 0x19u || op == 0x1Au || op == 0x1Bu ||
                     op == 0x1Eu || op == 0x1Fu || op == 0x12u)) {
                    st->reg_alu_r2_r10++;
                }
                break;
            case 0x1Cu: /* MR */
            case 0x1Du: /* DR */
                if ((r1 & 1u) != 0u) {
                    fprintf(stderr, "FAIL: odd R1 (%u) on S/370 MR/DR at 0x%X\n", r1, (unsigned)pc);
                    return 0;
                }
                break;

            /* --- Base S/370 RX (4-byte) --- */
            case 0x40u: /* STH */
            case 0x41u: /* LA  */
            case 0x42u: /* STC */
            case 0x43u: /* IC  */
            case 0x44u: /* EX  */
            case 0x45u: /* BAL */
            case 0x48u: /* LH  */
            case 0x49u: /* CH  */
            case 0x4Au: /* AH  */
            case 0x4Bu: /* SH  */
            case 0x4Cu: /* MH  */
            case 0x50u: /* ST  */
            case 0x54u: /* N   */
            case 0x55u: /* CL  */
            case 0x56u: /* O   */
            case 0x57u: /* X   */
            case 0x58u: /* L   */
            case 0x59u: /* C   */
            case 0x5Au: /* A   */
            case 0x5Bu: /* S   */
            case 0x5Eu: /* AL  */
            case 0x5Fu: /* SL  */
                break;
            case 0x46u: /* BCT */
                if (is_proc_body && r1 >= 2u && r1 <= 10u) st->bct_count++;
                break;
            case 0x47u: { /* BC */
                unsigned b2 = (unsigned)(img[pc + 2u] >> 4u) & 0xFu;
                unsigned d2 = (((unsigned)img[pc + 2u] & 0xFu) << 8u) | (unsigned)img[pc + 3u];
                /* Detect rolling-R12 mid-procedure literal-pool skip:
                 * BC 15, skip_disp(0, R12) where target instruction is BALR R12, 0 (0x05C0) */
                if (is_proc_body && r1 == 15u && r2 == 0u && b2 == 12u) {
                    uint32_t tgt = r12_anchor + d2;
                    if (tgt > pc + 4u && tgt + 2u <= end_off &&
                        img[tgt] == 0x05u && img[tgt + 1u] == 0xC0u) {
                        st->total_ins++;
                        pc = tgt;
                        continue;
                    }
                }
                break;
            }
            case 0x4Eu: /* CVD */
            case 0x4Fu: /* CVB */
                st->bcd_cvd_cvb_count++;
                break;
            case 0x5Cu: /* M */
            case 0x5Du: /* D */
                if ((r1 & 1u) != 0u) {
                    fprintf(stderr, "FAIL: odd R1 (%u) on S/370 M/D at 0x%X\n", r1, (unsigned)pc);
                    return 0;
                }
                break;

            /* --- Base S/370 RS & SI (4-byte) --- */
            case 0x86u: /* BXH  */
            case 0x87u: /* BXLE */
            case 0x90u: /* STM  */
            case 0x98u: /* LM   */
            case 0x91u: /* TM   */
            case 0x92u: /* MVI  */
            case 0x94u: /* NI   */
            case 0x95u: /* CLI  */
            case 0x96u: /* OI   */
            case 0x97u: /* XI   */
                break;
            case 0x88u: /* SRL */
            case 0x89u: /* SLL */
            case 0x8Au: /* SRA */
            case 0x8Bu: /* SLA */
                if (r2 != 0u) {
                    fprintf(stderr, "FAIL: non-zero R3 field (%u) on S/370 shift 0x%02X at 0x%X\n",
                            r2, (unsigned)op, (unsigned)pc);
                    return 0;
                }
                break;
            case 0x8Cu: /* SRDL */
            case 0x8Du: /* SLDL */
            case 0x8Eu: /* SRDA */
            case 0x8Fu: /* SLDA */
                if ((r1 & 1u) != 0u || r2 != 0u) {
                    fprintf(stderr, "FAIL: invalid R1=%u/R3=%u on S/370 double shift 0x%02X at 0x%X\n",
                            r1, r2, (unsigned)op, (unsigned)pc);
                    return 0;
                }
                break;

            /* --- Base S/370 SS-1 & SS-2 Packed Decimal (6-byte) --- */
            case 0xD2u: /* MVC */
            case 0xD4u: /* NC  */
            case 0xD5u: /* CLC */
            case 0xD6u: /* OC  */
            case 0xD7u: /* XC  */
            case 0xDDu: /* TRT */
            case 0xF1u: /* MVO */
            case 0xF2u: /* PACK */
                break;
            case 0xDCu: /* TR */
                st->tr_count++;
                break;
            case 0xF0u: /* SRP */
                if (r2 > 9u) {
                    fprintf(stderr, "FAIL: invalid SRP rounding digit %u at 0x%X\n", r2, (unsigned)pc);
                    return 0;
                }
                st->bcd_srp_count++;
                break;
            case 0xF3u: /* UNPK */
                st->bcd_unpk_count++;
                break;
            case 0xF8u: /* ZAP */
                st->bcd_zap_count++;
                break;
            case 0xF9u: /* CP */
                st->bcd_cp_count++;
                break;
            case 0xFAu: /* AP */
                st->bcd_ap_count++;
                break;
            case 0xFBu: /* SP */
                st->bcd_sp_count++;
                break;
            case 0xFCu: /* MP */
                if (r2 > 7u || r2 >= r1) {
                    fprintf(stderr, "FAIL: invalid S/370 MP lengths L1=%u L2=%u at 0x%X\n",
                            r1, r2, (unsigned)pc);
                    return 0;
                }
                st->bcd_mp_count++;
                break;
            case 0xFDu: /* DP */
                if (r2 > 7u || r2 >= r1) {
                    fprintf(stderr, "FAIL: invalid S/370 DP lengths L1=%u L2=%u at 0x%X\n",
                            r1, r2, (unsigned)pc);
                    return 0;
                }
                st->bcd_dp_count++;
                break;

            default:
                fprintf(stderr, "FAIL: unknown/illegal S/370 opcode 0x%02X at offset 0x%X\n",
                        (unsigned)op, (unsigned)pc);
                return 0;
        }

        st->total_ins++;
        pc += ilen;
    }
    return 1;
}

static int verify_vrec_matches_raw(const unsigned char *raw_buf, size_t raw_sz,
                                   const unsigned char *vrec_buf, size_t vrec_sz) {
    size_t vpos = 0u, rpos = 0u;
    uint16_t hdr_len;
    if (vrec_sz < 84u || raw_sz < 88u) return 0;
    hdr_len = rd_be16(vrec_buf);
    if (hdr_len != 80u) return 0;
    if (memcmp(vrec_buf + 2u, raw_buf, 80u) != 0) return 0;
    vpos = 82u;
    rpos = 80u;
    while (vpos < vrec_sz) {
        uint16_t clen;
        if (vpos + 2u > vrec_sz) return 0;
        clen = rd_be16(vrec_buf + vpos);
        vpos += 2u;
        if (clen == 0u || vpos + clen > vrec_sz || rpos + clen > raw_sz) return 0;
        if (memcmp(vrec_buf + vpos, raw_buf + rpos, clen) != 0) return 0;
        vpos += clen;
        rpos += clen;
    }
    return rpos == raw_sz;
}

/* =========================================================================
 * Authentic Base-S/370 (GA22-7000) User-Mode Functional Emulator & SVC 202
 * Console Capture (verifies end-to-end execution of forged CMS24 MODULEs!)
 * ========================================================================= */
static const unsigned char k_ebcdic_1047_to_ascii_32_126[95] = {
    0x40, 0x5a, 0x7f, 0x7b, 0x5b, 0x6c, 0x50, 0x7d, 0x4d, 0x5d, 0x5c, 0x4e, 0x6b, 0x60, 0x4b, 0x61,
    0xf0, 0xf1, 0xf2, 0xf3, 0xf4, 0xf5, 0xf6, 0xf7, 0xf8, 0xf9, 0x7a, 0x5e, 0x4c, 0x7e, 0x6e, 0x6f,
    0x7c, 0xc1, 0xc2, 0xc3, 0xc4, 0xc5, 0xc6, 0xc7, 0xc8, 0xc9, 0xd1, 0xd2, 0xd3, 0xd4, 0xd5, 0xd6,
    0xd7, 0xd8, 0xd9, 0xe2, 0xe3, 0xe4, 0xe5, 0xe6, 0xe7, 0xe8, 0xe9, 0xad, 0xe0, 0xbd, 0x5f, 0x6d,
    0x79, 0x81, 0x82, 0x83, 0x84, 0x85, 0x86, 0x87, 0x88, 0x89, 0x91, 0x92, 0x93, 0x94, 0x95, 0x96,
    0x97, 0x98, 0x99, 0xa2, 0xa3, 0xa4, 0xa5, 0xa6, 0xa7, 0xa8, 0xa9, 0xc0, 0x4f, 0xd0, 0xa1
};

static char ebcdic_to_ascii_ch(unsigned char eb) {
    unsigned i;
    for (i = 0u; i < 95u; i++) {
        if (k_ebcdic_1047_to_ascii_32_126[i] == eb) return (char)(32u + i);
    }
    return '?';
}

static void wr_be16(unsigned char *p, uint16_t v) {
    p[0] = (unsigned char)(v >> 8u);
    p[1] = (unsigned char)(v & 0xFFu);
}

static void wr_be32(unsigned char *p, uint32_t v) {
    p[0] = (unsigned char)(v >> 24u);
    p[1] = (unsigned char)((v >> 16u) & 0xFFu);
    p[2] = (unsigned char)((v >> 8u) & 0xFFu);
    p[3] = (unsigned char)(v & 0xFFu);
}

/* Unpack S/370 Packed Decimal bytes[0..len-1] into 31 decimal digits d[0..30] (MSB..LSB) + sign (-1 or +1) */
static int bcd_unpack31(const unsigned char *p, unsigned len, uint8_t d[31], int *out_neg) {
    unsigned i, pos;
    uint8_t sign_nib;
    memset(d, 0, 31u);
    if (len == 0u || len > 16u) return 0;
    pos = 31u - (len * 2u - 1u);
    for (i = 0u; i < len; i++) {
        uint8_t hi = (uint8_t)(p[i] >> 4u);
        uint8_t lo = (uint8_t)(p[i] & 0xFu);
        if (hi > 9u) return 0;
        d[pos++] = hi;
        if (i + 1u < len) {
            if (lo > 9u) return 0;
            d[pos++] = lo;
        } else {
            sign_nib = lo;
            if (sign_nib < 0xAu) return 0;
            *out_neg = (sign_nib == 0xBu || sign_nib == 0xDu) ? 1 : 0;
        }
    }
    return 1;
}

static int bcd_is_zero31(const uint8_t d[31]) {
    unsigned i;
    for (i = 0u; i < 31u; i++) if (d[i] != 0u) return 0;
    return 1;
}

static void bcd_pack31(unsigned char *dst, unsigned len, const uint8_t d[31], int neg) {
    unsigned start = 31u - (len * 2u - 1u);
    unsigned i, pos = start;
    int z = bcd_is_zero31(d);
    uint8_t sn = (neg && !z) ? 0xDu : 0xCu;
    for (i = 0u; i < len; i++) {
        uint8_t hi = d[pos++];
        uint8_t lo = (i + 1u < len) ? d[pos++] : sn;
        dst[i] = (unsigned char)((hi << 4u) | lo);
    }
}

static int bcd_cmp_mag31(const uint8_t a[31], const uint8_t b[31]) {
    unsigned i;
    for (i = 0u; i < 31u; i++) {
        if (a[i] != b[i]) return (a[i] < b[i]) ? -1 : 1;
    }
    return 0;
}

static void bcd_add_mag31(const uint8_t a[31], const uint8_t b[31], uint8_t out[31]) {
    int i, c = 0;
    for (i = 30; i >= 0; i--) {
        int s = (int)a[i] + (int)b[i] + c;
        out[i] = (uint8_t)(s % 10);
        c = s / 10;
    }
}

static void bcd_sub_mag31(const uint8_t a[31], const uint8_t b[31], uint8_t out[31]) {
    int i, brw = 0;
    for (i = 30; i >= 0; i--) {
        int s = (int)a[i] - (int)b[i] - brw;
        if (s < 0) { s += 10; brw = 1; } else brw = 0;
        out[i] = (uint8_t)s;
    }
}

static int s370_cc_signed(int32_t v) { return (v == 0) ? 0 : (v < 0 ? 1 : 2); }

#define EMU_MEM_SIZE 0x080000u /* 512 KiB simulated 24-bit CMS storage */
#define EMU_CMS_SAVE 0x01F000u
#define EMU_CMS_RET  0x00FFFEu

static int emulate_s370_one(unsigned char *mem, uint32_t *gpr, uint32_t *io_pc, int *io_cc,
                            const unsigned char *ins_bytes, int is_ex,
                            char *out_buf, size_t out_cap, size_t *io_out_len) {
    uint8_t op = ins_bytes[0];
    uint32_t ilen = (op >> 6u) == 0u ? 2u : ((op >> 6u) < 3u ? 4u : 6u);
    unsigned r1 = (unsigned)(ins_bytes[1] >> 4u) & 0xFu;
    unsigned r2 = (unsigned)(ins_bytes[1] & 0xFu);
    uint32_t next_pc = *io_pc + (is_ex ? 4u : ilen);
    uint32_t b1, d1, b2, d2, ea, ea1, ea2;

    b1 = (ilen >= 4u) ? ((unsigned)(ins_bytes[2] >> 4u) & 0xFu) : 0u;
    d1 = (ilen >= 4u) ? ((((unsigned)ins_bytes[2] & 0xFu) << 8u) | (unsigned)ins_bytes[3]) : 0u;
    b2 = (ilen == 6u) ? ((unsigned)(ins_bytes[4] >> 4u) & 0xFu) : b1;
    d2 = (ilen == 6u) ? ((((unsigned)ins_bytes[4] & 0xFu) << 8u) | (unsigned)ins_bytes[5]) : d1;
    ea  = ((r2 ? gpr[r2] : 0u) + (b1 ? gpr[b1] : 0u) + d1) & 0x00FFFFFFu;
    ea1 = ((b1 ? gpr[b1] : 0u) + d1) & 0x00FFFFFFu;
    ea2 = ((b2 ? gpr[b2] : 0u) + d2) & 0x00FFFFFFu;

    switch (op) {
        case 0x05u: { /* BALR */
            uint32_t tgt = r2 ? (gpr[r2] & 0x00FFFFFFu) : 0u;
            gpr[r1] = ((uint32_t)(*io_cc & 3) << 28u) | (next_pc & 0x00FFFFFFu);
            *io_pc = r2 ? tgt : next_pc;
            return 1;
        }
        case 0x06u: { /* BCTR */
            uint32_t tgt = r2 ? (gpr[r2] & 0x00FFFFFFu) : 0u;
            gpr[r1] -= 1u;
            *io_pc = (r2 && gpr[r1] != 0u) ? tgt : next_pc;
            return 1;
        }
        case 0x07u: { /* BCR */
            uint32_t tgt = r2 ? (gpr[r2] & 0x00FFFFFFu) : 0u;
            if (r2 && (r1 & (8u >> (unsigned)*io_cc))) *io_pc = tgt;
            else *io_pc = next_pc;
            return 1;
        }
        case 0x0Au: { /* SVC */
            unsigned svc_no = (unsigned)ins_bytes[1];
            if (svc_no != 202u) {
                fprintf(stderr, "EMU FAIL: unexpected SVC %u at 0x%06X\n", svc_no, (unsigned)*io_pc);
                return 0;
            }
            {
                uint32_t plist = gpr[1] & 0x00FFFFFFu;
                uint32_t bptr  = rd_be32(mem + plist + 8u) & 0x00FFFFFFu;
                uint32_t blen  = rd_be32(mem + plist + 12u) & 0xFFFFu;
                uint32_t k;
                for (k = 0u; k < blen && *io_out_len + 2u < out_cap; k++) {
                    out_buf[(*io_out_len)++] = ebcdic_to_ascii_ch(mem[bptr + k]);
                }
                if (*io_out_len + 1u < out_cap) out_buf[(*io_out_len)++] = '\n';
                out_buf[*io_out_len] = '\0';
                gpr[15] = 0u;
                /* CMS SVC 202 normal return skips the 4-byte inline error-return address */
                *io_pc = next_pc + 4u;
                return 1;
            }
        }
        case 0x10u: { int32_t v = (int32_t)gpr[r2]; gpr[r1] = (uint32_t)(v < 0 ? -v : v); *io_cc = s370_cc_signed((int32_t)gpr[r1]); break; }
        case 0x12u: gpr[r1] = gpr[r2]; *io_cc = s370_cc_signed((int32_t)gpr[r1]); break;
        case 0x13u: gpr[r1] = (uint32_t)(-(int32_t)gpr[r2]); *io_cc = s370_cc_signed((int32_t)gpr[r1]); break;
        case 0x14u: gpr[r1] &= gpr[r2]; *io_cc = gpr[r1] ? 1 : 0; break;
        case 0x15u: *io_cc = (gpr[r1] == gpr[r2]) ? 0 : (gpr[r1] < gpr[r2] ? 1 : 2); break;
        case 0x16u: gpr[r1] |= gpr[r2]; *io_cc = gpr[r1] ? 1 : 0; break;
        case 0x17u: gpr[r1] ^= gpr[r2]; *io_cc = gpr[r1] ? 1 : 0; break;
        case 0x18u: gpr[r1] = gpr[r2]; break;
        case 0x19u: *io_cc = ((int32_t)gpr[r1] == (int32_t)gpr[r2]) ? 0 : ((int32_t)gpr[r1] < (int32_t)gpr[r2] ? 1 : 2); break;
        case 0x1Au: { int64_t s = (int64_t)(int32_t)gpr[r1] + (int64_t)(int32_t)gpr[r2]; gpr[r1] = (uint32_t)s; *io_cc = (s < INT32_MIN || s > INT32_MAX) ? 3 : s370_cc_signed((int32_t)gpr[r1]); break; }
        case 0x1Bu: { int64_t s = (int64_t)(int32_t)gpr[r1] - (int64_t)(int32_t)gpr[r2]; gpr[r1] = (uint32_t)s; *io_cc = (s < INT32_MIN || s > INT32_MAX) ? 3 : s370_cc_signed((int32_t)gpr[r1]); break; }
        case 0x1Cu: { int64_t p = (int64_t)(int32_t)gpr[r1 + 1u] * (int64_t)(int32_t)gpr[r2]; gpr[r1] = (uint32_t)((uint64_t)p >> 32u); gpr[r1 + 1u] = (uint32_t)p; break; }
        case 0x1Du: { int64_t n = ((int64_t)(int32_t)gpr[r1] << 32) | (uint64_t)gpr[r1 + 1u]; int32_t dv = (int32_t)gpr[r2]; if (dv == 0) return 0; gpr[r1] = (uint32_t)(int32_t)(n % dv); gpr[r1 + 1u] = (uint32_t)(int32_t)(n / dv); break; }
        case 0x1Eu: { uint64_t s = (uint64_t)gpr[r1] + (uint64_t)gpr[r2]; gpr[r1] = (uint32_t)s; *io_cc = ((s >> 32u) ? 2 : 0) | (gpr[r1] ? 1 : 0); break; }
        case 0x1Fu: { uint64_t s = (uint64_t)gpr[r1] + (uint64_t)(~gpr[r2]) + 1u; gpr[r1] = (uint32_t)s; *io_cc = ((s >> 32u) ? 2 : 0) | (gpr[r1] ? 1 : 0); break; }

        case 0x40u: wr_be16(mem + ea, (uint16_t)gpr[r1]); break;
        case 0x41u: gpr[r1] = ea; break;
        case 0x42u: mem[ea] = (unsigned char)(gpr[r1] & 0xFFu); break;
        case 0x43u: gpr[r1] = (gpr[r1] & 0xFFFFFF00u) | (uint32_t)mem[ea]; break;
        case 0x44u: { /* EX */
            unsigned char ex_ins[6];
            if (is_ex || ea + 6u > EMU_MEM_SIZE) return 0;
            memcpy(ex_ins, mem + ea, 6u);
            if (r1 != 0u) ex_ins[1] = (unsigned char)(ex_ins[1] | (gpr[r1] & 0xFFu));
            return emulate_s370_one(mem, gpr, io_pc, io_cc, ex_ins, 1, out_buf, out_cap, io_out_len);
        }
        case 0x45u: gpr[r1] = ((uint32_t)(*io_cc & 3) << 28u) | (next_pc & 0x00FFFFFFu); *io_pc = ea; return 1;
        case 0x46u: gpr[r1] -= 1u; *io_pc = (gpr[r1] != 0u) ? ea : next_pc; return 1;
        case 0x47u: *io_pc = (r1 & (8u >> (unsigned)*io_cc)) ? ea : next_pc; return 1;
        case 0x48u: gpr[r1] = (uint32_t)(int32_t)(int16_t)rd_be16(mem + ea); break;
        case 0x49u: { int32_t m = (int32_t)(int16_t)rd_be16(mem + ea); *io_cc = ((int32_t)gpr[r1] == m) ? 0 : ((int32_t)gpr[r1] < m ? 1 : 2); break; }
        case 0x4Au: { int64_t s = (int64_t)(int32_t)gpr[r1] + (int64_t)(int16_t)rd_be16(mem + ea); gpr[r1] = (uint32_t)s; *io_cc = s370_cc_signed((int32_t)gpr[r1]); break; }
        case 0x4Bu: { int64_t s = (int64_t)(int32_t)gpr[r1] - (int64_t)(int16_t)rd_be16(mem + ea); gpr[r1] = (uint32_t)s; *io_cc = s370_cc_signed((int32_t)gpr[r1]); break; }
        case 0x4Eu: { /* CVD */
            uint8_t d[31];
            int32_t v = (int32_t)gpr[r1];
            uint32_t mag = (v < 0) ? (0u - (uint32_t)v) : (uint32_t)v;
            int k;
            memset(d, 0, sizeof(d));
            for (k = 30; k >= 0 && mag > 0u; k--) { d[k] = (uint8_t)(mag % 10u); mag /= 10u; }
            bcd_pack31(mem + ea, 8u, d, v < 0);
            break;
        }
        case 0x4Fu: { /* CVB */
            uint8_t d[31];
            int neg = 0, k;
            int64_t acc = 0;
            if (!bcd_unpack31(mem + ea, 8u, d, &neg)) return 0;
            for (k = 0; k < 31; k++) acc = acc * 10 + (int64_t)d[k];
            if (neg) acc = -acc;
            gpr[r1] = (uint32_t)(int32_t)acc;
            break;
        }
        case 0x50u: wr_be32(mem + ea, gpr[r1]); break;
        case 0x54u: gpr[r1] &= rd_be32(mem + ea); *io_cc = gpr[r1] ? 1 : 0; break;
        case 0x55u: { uint32_t m = rd_be32(mem + ea); *io_cc = (gpr[r1] == m) ? 0 : (gpr[r1] < m ? 1 : 2); break; }
        case 0x56u: gpr[r1] |= rd_be32(mem + ea); *io_cc = gpr[r1] ? 1 : 0; break;
        case 0x57u: gpr[r1] ^= rd_be32(mem + ea); *io_cc = gpr[r1] ? 1 : 0; break;
        case 0x58u: gpr[r1] = rd_be32(mem + ea); break;
        case 0x59u: { int32_t m = (int32_t)rd_be32(mem + ea); *io_cc = ((int32_t)gpr[r1] == m) ? 0 : ((int32_t)gpr[r1] < m ? 1 : 2); break; }
        case 0x5Au: { int64_t s = (int64_t)(int32_t)gpr[r1] + (int64_t)(int32_t)rd_be32(mem + ea); gpr[r1] = (uint32_t)s; *io_cc = (s < INT32_MIN || s > INT32_MAX) ? 3 : s370_cc_signed((int32_t)gpr[r1]); break; }
        case 0x5Bu: { int64_t s = (int64_t)(int32_t)gpr[r1] - (int64_t)(int32_t)rd_be32(mem + ea); gpr[r1] = (uint32_t)s; *io_cc = (s < INT32_MIN || s > INT32_MAX) ? 3 : s370_cc_signed((int32_t)gpr[r1]); break; }
        case 0x5Eu: { uint64_t s = (uint64_t)gpr[r1] + (uint64_t)rd_be32(mem + ea); gpr[r1] = (uint32_t)s; *io_cc = ((s >> 32u) ? 2 : 0) | (gpr[r1] ? 1 : 0); break; }
        case 0x5Fu: { uint64_t s = (uint64_t)gpr[r1] + (uint64_t)(~rd_be32(mem + ea)) + 1u; gpr[r1] = (uint32_t)s; *io_cc = ((s >> 32u) ? 2 : 0) | (gpr[r1] ? 1 : 0); break; }

        case 0x88u: { unsigned sh = ea1 & 0x3Fu; gpr[r1] = (sh >= 32u) ? 0u : (gpr[r1] >> sh); break; }
        case 0x89u: { unsigned sh = ea1 & 0x3Fu; gpr[r1] = (sh >= 32u) ? 0u : (gpr[r1] << sh); break; }
        case 0x8Au: { unsigned sh = ea1 & 0x3Fu; gpr[r1] = (uint32_t)((sh >= 32u) ? ((int32_t)gpr[r1] >> 31) : ((int32_t)gpr[r1] >> sh)); *io_cc = s370_cc_signed((int32_t)gpr[r1]); break; }
        case 0x8Cu: { unsigned sh = ea1 & 0x3Fu; uint64_t v = ((uint64_t)gpr[r1] << 32u) | gpr[r1 + 1u]; v = (sh >= 64u) ? 0u : (v >> sh); gpr[r1] = (uint32_t)(v >> 32u); gpr[r1 + 1u] = (uint32_t)v; break; }
        case 0x8Du: { unsigned sh = ea1 & 0x3Fu; uint64_t v = ((uint64_t)gpr[r1] << 32u) | gpr[r1 + 1u]; v = (sh >= 64u) ? 0u : (v << sh); gpr[r1] = (uint32_t)(v >> 32u); gpr[r1 + 1u] = (uint32_t)v; break; }
        case 0x8Eu: { unsigned sh = ea1 & 0x3Fu; int64_t v = (int64_t)(((uint64_t)gpr[r1] << 32u) | gpr[r1 + 1u]); v = (sh >= 63u) ? (v < 0 ? -1 : 0) : (v >> sh); gpr[r1] = (uint32_t)((uint64_t)v >> 32u); gpr[r1 + 1u] = (uint32_t)v; *io_cc = (v == 0) ? 0 : (v < 0 ? 1 : 2); break; }
        case 0x8Fu: { unsigned sh = ea1 & 0x3Fu; int64_t v = (int64_t)(((uint64_t)gpr[r1] << 32u) | gpr[r1 + 1u]); uint64_t u = (sh >= 63u) ? 0u : (((uint64_t)v << sh) & 0x7FFFFFFFFFFFFFFFULL); if (v < 0) u |= 0x8000000000000000ULL; gpr[r1] = (uint32_t)(u >> 32u); gpr[r1 + 1u] = (uint32_t)u; *io_cc = (u == 0u) ? 0 : ((int64_t)u < 0 ? 1 : 2); break; }

        case 0x90u: { /* STM r1, r2(r3), ea1 */
            unsigned r = r1;
            uint32_t a = ea1;
            for (;;) {
                wr_be32(mem + a, gpr[r]);
                a = (a + 4u) & 0x00FFFFFFu;
                if (r == r2) break;
                r = (r + 1u) & 0xFu;
            }
            break;
        }
        case 0x98u: { /* LM r1, r2(r3), ea1 */
            unsigned r = r1;
            uint32_t a = ea1;
            for (;;) {
                gpr[r] = rd_be32(mem + a);
                a = (a + 4u) & 0x00FFFFFFu;
                if (r == r2) break;
                r = (r + 1u) & 0xFu;
            }
            break;
        }
        case 0x91u: { uint8_t m = ins_bytes[1], t = (uint8_t)(mem[ea1] & m); *io_cc = (m == 0u || t == 0u) ? 0 : (t == m ? 3 : 1); break; }
        case 0x92u: mem[ea1] = ins_bytes[1]; break;
        case 0x94u: mem[ea1] &= ins_bytes[1]; *io_cc = mem[ea1] ? 1 : 0; break;
        case 0x95u: *io_cc = (mem[ea1] == ins_bytes[1]) ? 0 : (mem[ea1] < ins_bytes[1] ? 1 : 2); break;
        case 0x96u: mem[ea1] |= ins_bytes[1]; *io_cc = mem[ea1] ? 1 : 0; break;

        case 0xD2u: { unsigned k, n = (unsigned)ins_bytes[1] + 1u; for (k = 0u; k < n; k++) mem[ea1 + k] = mem[ea2 + k]; break; }
        case 0xD5u: { unsigned k, n = (unsigned)ins_bytes[1] + 1u; *io_cc = 0; for (k = 0u; k < n; k++) if (mem[ea1 + k] != mem[ea2 + k]) { *io_cc = (mem[ea1 + k] < mem[ea2 + k]) ? 1 : 2; break; } break; }
        case 0xD7u: { unsigned k, n = (unsigned)ins_bytes[1] + 1u, nz = 0u; for (k = 0u; k < n; k++) { mem[ea1 + k] ^= mem[ea2 + k]; nz |= mem[ea1 + k]; } *io_cc = nz ? 1 : 0; break; }
        case 0xDCu: { unsigned k, n = (unsigned)ins_bytes[1] + 1u; for (k = 0u; k < n; k++) mem[ea1 + k] = mem[ea2 + mem[ea1 + k]]; break; }

        /* --- SS-2 Hardware S/370 Packed Decimal --- */
        case 0xF0u: { /* SRP */
            uint8_t d[31], out[31];
            int neg = 0, sh = (int)(ea2 & 0x3Fu), k;
            if (sh >= 32) sh -= 64;
            if (!bcd_unpack31(mem + ea1, r1 + 1u, d, &neg)) return 0;
            memset(out, 0, sizeof(out));
            if (sh > 0) {
                for (k = 0; k < 31 - sh; k++) out[k] = d[k + sh];
            } else if (sh < 0) {
                int rsh = -sh;
                int round_add = (rsh <= 31 && ((int)d[31 - rsh] + (int)r2) >= 10) ? 1 : 0;
                for (k = 30; k >= rsh; k--) out[k] = d[k - rsh];
                for (k = 30; k >= 0 && round_add; k--) {
                    int s = (int)out[k] + round_add;
                    out[k] = (uint8_t)(s % 10);
                    round_add = s / 10;
                }
            } else {
                memcpy(out, d, 31u);
            }
            bcd_pack31(mem + ea1, r1 + 1u, out, neg);
            *io_cc = bcd_is_zero31(out) ? 0 : (neg ? 1 : 2);
            break;
        }
        case 0xF3u: { /* UNPK */
            unsigned char src[16];
            unsigned l1 = r1 + 1u, l2 = r2 + 1u;
            int i1 = (int)l1 - 1, i2 = (int)l2 - 1;
            memcpy(src, mem + ea2, l2);
            memset(mem + ea1, 0xF0u, l1);
            if (i1 >= 0 && i2 >= 0) {
                mem[ea1 + (unsigned)i1] = (unsigned char)(((src[i2] & 0xFu) << 4u) | (src[i2] >> 4u));
                i1--; i2--;
            }
            while (i1 >= 0 && i2 >= 0) {
                mem[ea1 + (unsigned)i1] = (unsigned char)(0xF0u | (src[i2] & 0xFu));
                i1--;
                if (i1 >= 0) {
                    mem[ea1 + (unsigned)i1] = (unsigned char)(0xF0u | (src[i2] >> 4u));
                    i1--;
                }
                i2--;
            }
            break;
        }
        case 0xF8u: { /* ZAP */
            uint8_t d[31]; int neg = 0;
            if (!bcd_unpack31(mem + ea2, r2 + 1u, d, &neg)) return 0;
            bcd_pack31(mem + ea1, r1 + 1u, d, neg);
            *io_cc = bcd_is_zero31(d) ? 0 : (neg ? 1 : 2);
            break;
        }
        case 0xF9u: { /* CP */
            uint8_t a[31], b[31]; int na = 0, nb = 0, za, zb;
            if (!bcd_unpack31(mem + ea1, r1 + 1u, a, &na) || !bcd_unpack31(mem + ea2, r2 + 1u, b, &nb)) return 0;
            za = bcd_is_zero31(a); zb = bcd_is_zero31(b);
            if (za) na = 0;
            if (zb) nb = 0;
            if (na != nb) *io_cc = na ? 1 : 2;
            else { int c = bcd_cmp_mag31(a, b); *io_cc = (c == 0) ? 0 : ((na ? -c : c) < 0 ? 1 : 2); }
            break;
        }
        case 0xFAu: /* AP */
        case 0xFBu: { /* SP */
            uint8_t a[31], b[31], out[31]; int na = 0, nb = 0, nr = 0;
            if (!bcd_unpack31(mem + ea1, r1 + 1u, a, &na) || !bcd_unpack31(mem + ea2, r2 + 1u, b, &nb)) return 0;
            if (op == 0xFBu) nb = !nb;
            if (na == nb) { bcd_add_mag31(a, b, out); nr = na; }
            else if (bcd_cmp_mag31(a, b) >= 0) { bcd_sub_mag31(a, b, out); nr = na; }
            else { bcd_sub_mag31(b, a, out); nr = nb; }
            bcd_pack31(mem + ea1, r1 + 1u, out, nr);
            *io_cc = bcd_is_zero31(out) ? 0 : (nr ? 1 : 2);
            break;
        }
        case 0xFCu: { /* MP */
            uint8_t a[31], b[31], out[31]; int na = 0, nb = 0, i, j;
            int prod[62];
            if (!bcd_unpack31(mem + ea1, r1 + 1u, a, &na) || !bcd_unpack31(mem + ea2, r2 + 1u, b, &nb)) return 0;
            memset(prod, 0, sizeof(prod));
            for (i = 30; i >= 0; i--) {
                for (j = 30; j >= 0; j--) prod[i + j + 1] += (int)a[i] * (int)b[j];
            }
            for (i = 61; i > 0; i--) { prod[i - 1] += prod[i] / 10; prod[i] %= 10; }
            for (i = 0; i < 31; i++) out[i] = (uint8_t)prod[31 + i];
            bcd_pack31(mem + ea1, r1 + 1u, out, na ^ nb);
            break;
        }
        case 0xFDu: { /* DP: D1(L1) / D2(L2) -> D1(L1-L2) quot, D1+(L1-L2)(L2) rem */
            uint8_t a[31], b[31], q[31], rem[31];
            int na = 0, nb = 0, k;
            unsigned l1 = r1 + 1u, l2 = r2 + 1u, lq;
            if (l2 >= l1 || !bcd_unpack31(mem + ea1, l1, a, &na) || !bcd_unpack31(mem + ea2, l2, b, &nb)) return 0;
            if (bcd_is_zero31(b)) { fprintf(stderr, "EMU FAIL: 0CB decimal div by 0\n"); return 0; }
            lq = l1 - l2;
            memset(q, 0, sizeof(q));
            memset(rem, 0, sizeof(rem));
            for (k = 0; k < 31; k++) {
                int m;
                memmove(rem, rem + 1, 30u);
                rem[30] = a[k];
                for (m = 0; bcd_cmp_mag31(rem, b) >= 0; m++) bcd_sub_mag31(rem, b, rem);
                q[k] = (uint8_t)m;
            }
            /* Check 0CB quotient overflow: digits before 31-(2*lq-1) must be 0! */
            for (k = 0; k < (int)(31u - (lq * 2u - 1u)); k++) {
                if (q[k] != 0u) {
                    fprintf(stderr, "EMU FAIL: 0CB decimal divide quotient overflow at 0x%06X!\n", (unsigned)*io_pc);
                    return 0;
                }
            }
            bcd_pack31(mem + ea1, lq, q, na ^ nb);
            bcd_pack31(mem + ea1 + lq, l2, rem, na);
            break;
        }
        default:
            fprintf(stderr, "EMU FAIL: unimplemented S/370 opcode 0x%02X at 0x%06X\n",
                    (unsigned)op, (unsigned)*io_pc);
            return 0;
    }

    *io_pc = next_pc;
    return 1;
}

static int emulate_cms370_raw_module(const unsigned char *raw_mod, size_t raw_sz,
                                     char *out_buf, size_t out_cap, uint32_t *out_r15) {
    unsigned char *mem;
    uint32_t gpr[16], init_gpr[16];
    uint32_t strt, frst, img_len, pc, steps = 0u;
    int cc = 0;
    size_t out_len = 0u;
    unsigned r;

    if (raw_sz < 88u) return 0;
    strt = rd_be32(raw_mod + 0u) & 0x00FFFFFFu;
    frst = rd_be32(raw_mod + 4u) & 0x00FFFFFFu;
    img_len = (uint32_t)(raw_sz - 80u);
    if (frst + img_len > EMU_MEM_SIZE) return 0;

    mem = (unsigned char *)calloc(1u, EMU_MEM_SIZE);
    if (!mem) return 0;
    memcpy(mem + frst, raw_mod + 80u, img_len);

    for (r = 0u; r < 16u; r++) gpr[r] = 0x5A000000u | (r * 0x1111u);
    gpr[13] = EMU_CMS_SAVE;
    gpr[14] = EMU_CMS_RET;
    gpr[15] = strt;
    memcpy(init_gpr, gpr, sizeof(gpr));

    pc = strt;
    if (out_cap > 0u) out_buf[0] = '\0';

    while (pc != EMU_CMS_RET) {
        if (pc + 2u > EMU_MEM_SIZE || ++steps > 5000000u) {
            fprintf(stderr, "EMU FAIL: bad PC 0x%06X or step budget exceeded (%u)\n",
                    (unsigned)pc, (unsigned)steps);
            free(mem);
            return 0;
        }
        if (!emulate_s370_one(mem, gpr, &pc, &cc, mem + pc, 0, out_buf, out_cap, &out_len)) {
            free(mem);
            return 0;
        }
    }

    /* Verify standard CMS caller register preservation (R2..R13 must be intact!) */
    for (r = 2u; r <= 13u; r++) {
        if (gpr[r] != init_gpr[r]) {
            fprintf(stderr, "EMU FAIL: CMS caller R%u corrupted (got 0x%08X, expected 0x%08X)\n",
                    r, (unsigned)gpr[r], (unsigned)init_gpr[r]);
            free(mem);
            return 0;
        }
    }
    *out_r15 = gpr[15];
    free(mem);
    return 1;
}

int main(int argc, char **argv) {
    const char *rxc_exe, *rxas_exe, *rxforge_exe, *bin_dir, *work_dir;
    char rexx_path[1024], stem_path[1024], rxbin_path[1024];
    char raw_mod_path[1024], vrec_mod_path[1024];
    FILE *fp;
    unsigned char *raw_buf = NULL, *vrec_buf = NULL;
    size_t raw_sz = 0u, vrec_sz = 0u;
    const unsigned char *hdr, *img;
    uint32_t img_len, strtaddr, frstloc, lastloc, loccnt;
    uint32_t witness_off = 0u, code_end_off, proc_cnt;
    uint32_t single_allocs, pair_allocs, bct_emitted;
    uint32_t startup_ins_end, rt_funcs_start, rt_funcs_end;
    uint32_t i;
    uint16_t combined_reg_mask = 0u;
    s370_dis_stats st;
    char emu_stdout[4096];
    uint32_t emu_r15 = 999u;

    /* Standalone MODULE diagnostic runner: test_rxnano_forge_cms370 --run-module <path> */
    if (argc == 3 && strcmp(argv[1], "--run-module") == 0) {
        unsigned char *mbuf = slurp_file(argv[2], &raw_sz);
        unsigned char *unp = NULL;
        const unsigned char *use_raw = mbuf;
        size_t use_sz = raw_sz;
        if (!mbuf || raw_sz < 84u) { free(mbuf); return 1; }
        /* Auto-unpack BE16 --cms-vrec framing if header starts with 0x0050 */
        if (rd_be16(mbuf) == 80u) {
            size_t vp = 82u, wp = 80u;
            unp = (unsigned char *)malloc(raw_sz);
            if (!unp) { free(mbuf); return 1; }
            memcpy(unp, mbuf + 2u, 80u);
            while (vp + 2u <= raw_sz) {
                uint16_t cl = rd_be16(mbuf + vp);
                vp += 2u;
                if (vp + cl > raw_sz) { free(unp); free(mbuf); return 1; }
                memcpy(unp + wp, mbuf + vp, cl);
                vp += cl; wp += cl;
            }
            use_raw = unp;
            use_sz  = wp;
        }
        if (!emulate_cms370_raw_module(use_raw, use_sz, emu_stdout, sizeof(emu_stdout), &emu_r15)) {
            free(unp); free(mbuf);
            return 1;
        }
        fputs(emu_stdout, stdout);
        printf("EMU_CMS370_RC=%u\n", (unsigned)emu_r15);
        free(unp); free(mbuf);
        return emu_r15 == 0u ? 0 : 1;
    }

    if (argc < 6) {
        fprintf(stderr, "Usage: %s <rxc> <rxas> <rxforge> <bin_dir> <work_dir>\n", argv[0]);
        return 2;
    }
    rxc_exe     = argv[1];
    rxas_exe    = argv[2];
    rxforge_exe = argv[3];
    bin_dir     = argv[4];
    work_dir    = argv[5];

#ifdef _WIN32
    (void)_mkdir(work_dir);
#else
    (void)mkdir(work_dir, 0755);
#endif

    snprintf(rexx_path,     sizeof(rexx_path),     "%s/cms370_witness.crexx", work_dir);
    snprintf(stem_path,     sizeof(stem_path),     "%s/cms370_witness",       work_dir);
    snprintf(rxbin_path,    sizeof(rxbin_path),    "%s/cms370_witness.rxbin", work_dir);
    snprintf(raw_mod_path,  sizeof(raw_mod_path),  "%s/WITNESS.MODULE",       work_dir);
    snprintf(vrec_mod_path, sizeof(vrec_mod_path), "%s/WITNESSV.MODULE",      work_dir);

    /* Write a comprehensive Rexx witness program exercising:
     *   - Narrow 32-bit countdown & count-up loops (R2..R10 single GPRs + native S/370 BCT 0x46)
     *   - 64-bit >2^32 rxinteger variables ((R2,R3)..(R8,R9) even-odd GPR pairs)
     *   - Hardware S/370 Packed Decimal (NUMERIC DIGITS 25, +, -, *, /, compare)
     *   - String concatenation, comparison, procedure calls with expose, & SAY (SVC 202 TYPLIN)
     *   - Multi-chunk (>80 IR ops) procedure exercising rolling 4 KB R12 re-basing */
    fp = fopen(rexx_path, "wb");
    if (!fp) {
        fprintf(stderr, "FAIL: cannot create %s\n", rexx_path);
        return 1;
    }
    fputs(
        "options levelb\n"
        "bump_expose: procedure = .int\n"
        "  arg expose total = .int, step = .int\n"
        "  total = total + step\n"
        "  return total\n"
        "\n"
        "countdown_bct: procedure = .int\n"
        "  n = 500\n"
        "  acc = 0\n"
        "  do while n > 0\n"
        "    acc = acc + 3\n"
        "    n = n - 1\n"
        "  end\n"
        "  return acc\n"
        "\n"
        "wide64_pairs: procedure = .int\n"
        "  a = 5000000000\n"
        "  b = 7000000000\n"
        "  c = a + b\n"
        "  d = c - 2000000000\n"
        "  return d\n"
        "\n"
        "large_multichunk: procedure = .int\n"
        "  x = 1\n"
        "  x = x + 2; x = x + 3; x = x + 4; x = x + 5; x = x + 6; x = x + 7; x = x + 8; x = x + 9\n"
        "  x = x + 2; x = x + 3; x = x + 4; x = x + 5; x = x + 6; x = x + 7; x = x + 8; x = x + 9\n"
        "  x = x + 2; x = x + 3; x = x + 4; x = x + 5; x = x + 6; x = x + 7; x = x + 8; x = x + 9\n"
        "  x = x + 2; x = x + 3; x = x + 4; x = x + 5; x = x + 6; x = x + 7; x = x + 8; x = x + 9\n"
        "  x = x + 2; x = x + 3; x = x + 4; x = x + 5; x = x + 6; x = x + 7; x = x + 8; x = x + 9\n"
        "  x = x + 2; x = x + 3; x = x + 4; x = x + 5; x = x + 6; x = x + 7; x = x + 8; x = x + 9\n"
        "  x = x + 2; x = x + 3; x = x + 4; x = x + 5; x = x + 6; x = x + 7; x = x + 8; x = x + 9\n"
        "  x = x + 2; x = x + 3; x = x + 4; x = x + 5; x = x + 6; x = x + 7; x = x + 8; x = x + 9\n"
        "  x = x + 2; x = x + 3; x = x + 4; x = x + 5; x = x + 6; x = x + 7; x = x + 8; x = x + 9\n"
        "  x = x + 2; x = x + 3; x = x + 4; x = x + 5; x = x + 6; x = x + 7; x = x + 8; x = x + 9\n"
        "  if x > 100 then return x\n"
        "  return 0\n"
        "\n"
        "main: procedure = .int\n"
        "  numeric digits 25\n"
        "  s1 = countdown_bct()\n"
        "  w1 = wide64_pairs()\n"
        "  m1 = large_multichunk()\n"
        "  call bump_expose s1, 42\n"
        "  d1 = .decimal; d1 = \"123456789012.75\"\n"
        "  d2 = (d1 * 4 + \"0.50\") / 2\n"
        "  say \"CMS370_OK|\" || s1 || \"|\" || w1 || \"|\" || m1 || \"|\" || d2\n"
        "  return 0\n",
        fp);
    fclose(fp);

    /* 1. Compile .crexx -> .rxas -> .rxbin */
    {
        const char *c_argv[7];
        c_argv[0] = rxc_exe;
        c_argv[1] = "-i";
        c_argv[2] = bin_dir;
        c_argv[3] = "-o";
        c_argv[4] = stem_path;
        c_argv[5] = rexx_path;
        c_argv[6] = NULL;
        if (run_tool(rxc_exe, c_argv) != 0) {
            fprintf(stderr, "FAIL: rxc failed compiling %s\n", rexx_path);
            return 1;
        }
    }
    {
        const char *a_argv[5];
        a_argv[0] = rxas_exe;
        a_argv[1] = "-o";
        a_argv[2] = stem_path;
        a_argv[3] = stem_path;
        a_argv[4] = NULL;
        if (run_tool(rxas_exe, a_argv) != 0) {
            fprintf(stderr, "FAIL: rxas failed assembling %s\n", stem_path);
            return 1;
        }
    }

    /* 2. Forge direct-to-CMS24 MODULE (both raw and --cms-vrec host transport) */
    {
        const char *f_argv[8];
        f_argv[0] = rxforge_exe;
        f_argv[1] = "--runtime=rxnano";
        f_argv[2] = "--target=cms370";
        f_argv[3] = "--no-stdlib";
        f_argv[4] = "-o";
        f_argv[5] = raw_mod_path;
        f_argv[6] = rxbin_path;
        f_argv[7] = NULL;
        if (run_tool(rxforge_exe, f_argv) != 0) {
            fprintf(stderr, "FAIL: rxforge --target=cms370 (raw) failed\n");
            return 1;
        }
    }
    {
        const char *fv_argv[9];
        fv_argv[0] = rxforge_exe;
        fv_argv[1] = "--runtime=rxnano";
        fv_argv[2] = "--target=cms370";
        fv_argv[3] = "--cms-vrec";
        fv_argv[4] = "--no-stdlib";
        fv_argv[5] = "-o";
        fv_argv[6] = vrec_mod_path;
        fv_argv[7] = rxbin_path;
        fv_argv[8] = NULL;
        if (run_tool(rxforge_exe, fv_argv) != 0) {
            fprintf(stderr, "FAIL: rxforge --target=cms370 --cms-vrec failed\n");
            return 1;
        }
    }

    raw_buf  = slurp_file(raw_mod_path,  &raw_sz);
    vrec_buf = slurp_file(vrec_mod_path, &vrec_sz);
    if (!raw_buf || !vrec_buf) {
        fprintf(stderr, "FAIL: missing output MODULE files\n");
        free(raw_buf); free(vrec_buf);
        return 1;
    }

    /* 3. Verify --cms-vrec BE16 framing unpacks byte-for-byte to raw MODULE */
    if (!verify_vrec_matches_raw(raw_buf, raw_sz, vrec_buf, vrec_sz)) {
        fprintf(stderr, "FAIL: --cms-vrec record framing does not match raw MODULE\n");
        free(raw_buf); free(vrec_buf);
        return 1;
    }

    /* 4. Verify 80-byte CMS24 NOMAP MODHDCB header */
    hdr      = raw_buf;
    img      = raw_buf + 80u;
    img_len  = (uint32_t)(raw_sz - 80u);
    strtaddr = rd_be32(hdr + 0u);
    frstloc  = rd_be32(hdr + 4u);
    lastloc  = rd_be32(hdr + 8u);
    loccnt   = rd_be32(hdr + 12u);

    if (frstloc != CMS370_ORIGIN || strtaddr != CMS370_ORIGIN ||
        (img_len & 7u) != 0u || lastloc != CMS370_ORIGIN + img_len ||
        loccnt != lastloc || lastloc >= 0x01000000u ||
        hdr[43] != 0x80u || hdr[32] != 0u || hdr[34] != 0u ||
        hdr[44] != 0u || hdr[45] != 0u || hdr[46] != 0u) {
        fprintf(stderr, "FAIL: invalid CMS24 NOMAP MODULE header (STRT=%06X FRST=%06X LAST=%06X FLG=%02X)\n",
                (unsigned)strtaddr, (unsigned)frstloc, (unsigned)lastloc, (unsigned)hdr[43]);
        free(raw_buf); free(vrec_buf);
        return 1;
    }
    /* Entry point at 0x00020000 must start with STM R14,R12,12(R13) = 90 EC D0 0C */
    if (img[0] != 0x90u || img[1] != 0xECu || img[2] != 0xD0u || img[3] != 0x0Cu) {
        fprintf(stderr, "FAIL: CMS entry does not begin with STM R14,R12,12(R13)\n");
        free(raw_buf); free(vrec_buf);
        return 1;
    }

    /* 5. Locate "RXNFCMS1" witness descriptor in .rodata */
    for (i = 0u; i + 32u <= img_len; i += 8u) {
        if (memcmp(img + i, "RXNFCMS1", 8u) == 0) {
            witness_off = i;
            break;
        }
    }
    if (witness_off == 0u) {
        fprintf(stderr, "FAIL: RXNFCMS1 witness block not found in MODULE image\n");
        free(raw_buf); free(vrec_buf);
        return 1;
    }

    code_end_off    = rd_be32(img + witness_off + 12u);
    proc_cnt        = rd_be16(img + witness_off + 16u);
    single_allocs   = rd_be16(img + witness_off + 18u);
    pair_allocs     = rd_be16(img + witness_off + 20u);
    bct_emitted     = rd_be16(img + witness_off + 22u);
    startup_ins_end = rd_be16(img + witness_off + 24u);
    rt_funcs_start  = rd_be16(img + witness_off + 26u);
    rt_funcs_end    = rd_be32(img + witness_off + 28u);

    /* 6. Disassemble & validate 100% of startup, 22 micro-runtime routines, & all compiled procs */
    memset(&st, 0, sizeof(st));
    if (!validate_s370_span(img, img_len, 0u, startup_ins_end, code_end_off, 0, &st) ||
        !validate_s370_span(img, img_len, rt_funcs_start, rt_funcs_end, code_end_off, 0, &st)) {
        free(raw_buf); free(vrec_buf);
        return 1;
    }
    for (i = 0u; i < proc_cnt; i++) {
        uint32_t ent  = witness_off + 32u + i * 12u;
        uint32_t poff = rd_be32(img + ent + 0u);
        uint32_t plen = rd_be32(img + ent + 4u);
        uint16_t rmsk = rd_be16(img + ent + 10u);
        combined_reg_mask |= rmsk;
        if (plen == 0u || poff + plen > code_end_off) {
            fprintf(stderr, "FAIL: invalid proc %u span [%u..+%u)\n",
                    (unsigned)i, (unsigned)poff, (unsigned)plen);
            free(raw_buf); free(vrec_buf);
            return 1;
        }
        if (!validate_s370_span(img, img_len, poff, poff + plen, code_end_off, 1, &st)) {
            free(raw_buf); free(vrec_buf);
            return 1;
        }
    }

    /* 7. Assert Register Allocation, Native BCT, Rolling R12, Hardware BCD & SVC 202 Witnesses */
    if (proc_cnt < 5u || single_allocs == 0u || pair_allocs == 0u ||
        bct_emitted == 0u || st.bct_count == 0u || st.reg_alu_r2_r10 == 0u ||
        (combined_reg_mask & 0x07FCu) == 0u || st.balr_r12_count < proc_cnt + 2u) {
        fprintf(stderr,
                "FAIL: S/370 register-allocation witness incomplete: procs=%u single=%u pair=%u "
                "bct=%u/%u reg_alu=%u mask=0x%03X balr12=%u\n",
                (unsigned)proc_cnt, (unsigned)single_allocs, (unsigned)pair_allocs,
                (unsigned)bct_emitted, (unsigned)st.bct_count, (unsigned)st.reg_alu_r2_r10,
                (unsigned)combined_reg_mask, (unsigned)st.balr_r12_count);
        free(raw_buf); free(vrec_buf);
        return 1;
    }
    if (st.svc202_count == 0u || st.tr_count == 0u ||
        st.bcd_zap_count == 0u || st.bcd_cp_count == 0u ||
        st.bcd_ap_count == 0u || st.bcd_sp_count == 0u ||
        st.bcd_mp_count == 0u || st.bcd_dp_count == 0u ||
        st.bcd_srp_count == 0u || st.bcd_cvd_cvb_count == 0u ||
        st.bcd_unpk_count == 0u) {
        fprintf(stderr, "FAIL: missing S/370 hardware BCD or SVC 202 TYPLIN instructions\n");
        free(raw_buf); free(vrec_buf);
        return 1;
    }

    /* 8. Execute WITNESS.MODULE end-to-end on the Base-S/370 CPU + SVC 202 emulator! */
    if (!emulate_cms370_raw_module(raw_buf, raw_sz, emu_stdout, sizeof(emu_stdout), &emu_r15)) {
        fprintf(stderr, "FAIL: Base-S/370 execution of WITNESS.MODULE failed\n");
        free(raw_buf); free(vrec_buf);
        return 1;
    }
    if (emu_r15 != 0u ||
        strcmp(emu_stdout, "CMS370_OK|1542|10000000000|441|246913578025.75\n") != 0) {
        fprintf(stderr,
                "FAIL: WITNESS.MODULE S/370 execution output mismatch:\n"
                "  rc=%u\n  got     : %s\n  expected: CMS370_OK|1542|10000000000|441|246913578025.75\n",
                (unsigned)emu_r15, emu_stdout);
        free(raw_buf); free(vrec_buf);
        return 1;
    }

    printf("RXNANO_FORGE_CMS370_PASS (image=%u B, code=%u B, ins=%u, procs=%u, "
           "single_gprs=%u, even_odd_pairs=%u, bct=%u, reg_mask=0x%03X, emu_rc=%u)\n",
           (unsigned)img_len, (unsigned)code_end_off, (unsigned)st.total_ins,
           (unsigned)proc_cnt, (unsigned)single_allocs, (unsigned)pair_allocs,
           (unsigned)st.bct_count, (unsigned)combined_reg_mask, (unsigned)emu_r15);

    free(raw_buf);
    free(vrec_buf);
    return 0;
}

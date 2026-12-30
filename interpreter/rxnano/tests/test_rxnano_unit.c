/*
 * cREXX License (MIT)
 *
 * White-box unit & XIP hardware-protection test suite for rxnano (RXNANO-AC-01..04, SDR-AC-01..03, UOR-AC-03):
 *   1. sizeof(nano_value) & 544-entry rxnano_op_table exact agreement with rxbin/rxgraph.
 *   2. Strict zero-malloc fixed-buffer arena execution & deterministic OOM containment.
 *   3. Single-domain union transitions + pointer-stable ATTRLINK & REFMAKE across SETATTRS growth.
 *   4. Hardware-enforced PROT_READ (mprotect) zero-write .rxnbin XIP execution +
 *      cross-endian RXNB/RXNL byte-swapping mounter.
 *   5. Layer-1 static crexxpa.h PROCEDURE() binding over opaque nano_value * handles.
 */

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#if !defined(_WIN32)
#include <sys/mman.h>
#include <unistd.h>
#endif

/* Build test RXPA procedure as a static plugin using unmodified rxpa/crexxpa.h */
#define BUILD_DLL
#define STATIC
#include "../../../rxpa/crexxpa.h"

#include "../rxnano_internal.h"
#include "../rxnano_ops_private.h"
#include "../../../binutils/include/rxbin.h"
#include "../../../binutils/include/rxgraph.h"

static int g_failures = 0;

#define CHECK(cond, msg) \
    do { \
        if (!(cond)) { \
            fprintf(stderr, "FAIL [%s:%d]: %s\n", __FILE__, __LINE__, (msg)); \
            g_failures++; \
        } \
    } while (0)

typedef struct cap_out_buf {
    char   buf[2048];
    size_t len;
} cap_out_buf;

static void *unit_ext_alloc(void *ud, size_t bytes) {
    (void)ud;
    return malloc(bytes);
}

static void unit_ext_free(void *ud, void *ptr, size_t bytes) {
    (void)ud;
    (void)bytes;
    free(ptr);
}

static int cap_write_out(void *ud, const char *utf8, size_t len, int is_err) {
    cap_out_buf *c = (cap_out_buf *)ud;
    (void)is_err;
    if (c && len > 0u && c->len + len < sizeof(c->buf)) {
        memcpy(c->buf + c->len, utf8, len);
        c->len += len;
        c->buf[c->len] = '\0';
    }
    return 0;
}

/* Layer-1 static RXPA test procedure using standard crexxpa.h macros */
PROCEDURE(unit_rxpa_sum_tag) {
    rxinteger a = (NUM_ARGS >= 1) ? GETINT(ARG(0)) : 0;
    rxinteger b = (NUM_ARGS >= 2) ? GETINT(ARG(1)) : 0;
    const char *tag = (NUM_ARGS >= 3) ? GETSTRING(ARG(2)) : "";
    char msg[64];
    snprintf(msg, sizeof(msg), "%s=%lld", tag, (long long)(a + b));
    SETSTRING(RETURN, msg);
    RESETSIGNAL;
}

LOADFUNCS
    ADDPROC(unit_rxpa_sum_tag, "unitrxpa.sum_tag", "b", ".string", "a=.int,b=.int,tag=.string");
ENDLOADFUNCS

/* 1. Verify sizeof(nano_value) & exact 546-opcode table agreement with binutils */
static void test_opcode_table_and_value_size(void) {
    int op;
    if (sizeof(void *) == 4u) {
        CHECK(sizeof(nano_value) == 16u, "32-bit nano_value must be exactly 16 bytes");
    } else {
        CHECK(sizeof(nano_value) <= 24u, "64-bit nano_value must be <= 24 bytes");
    }

    for (op = 0; op < (int)RXNANO_MAX_OPCODES; op++) {
        OpFormat fmt = rxbin_opcode_format(op);
        const rxnano_op_desc *d = &rxnano_op_table[op];
        unsigned int expected_arity = (unsigned int)strlen(fmt), k;

        if (d->arity != expected_arity) {
            fprintf(stderr, "Opcode %d arity mismatch: rxnano=%u vs rxbin=%u (%s)\n",
                    op, (unsigned)d->arity, expected_arity, fmt);
            g_failures++;
            continue;
        }
        for (k = 0u; k < expected_arity; k++) {
            uint8_t nk = rxnano_desc_op_kind(d, k);
            RxGraphOperandKind gk = rx_graph_operand_kind(op, k);
            if (gk == RX_GRAPH_OPERAND_TYPE) {
                CHECK(nk == OPK_GTYPE, "RX_GRAPH_OPERAND_TYPE must map to OPK_GTYPE");
            } else if (gk == RX_GRAPH_OPERAND_MEMBER) {
                CHECK(nk == OPK_GMEMBER, "RX_GRAPH_OPERAND_MEMBER must map to OPK_GMEMBER");
            } else if (gk == RX_GRAPH_OPERAND_FACTORY) {
                CHECK(nk == OPK_GFACTORY, "RX_GRAPH_OPERAND_FACTORY must map to OPK_GFACTORY");
            } else {
                switch (fmt[k]) {
                    case 'R': CHECK(nk == OPK_R, "R -> OPK_R"); break;
                    case 'I': CHECK(nk == OPK_I, "I -> OPK_I"); break;
                    case 'C': CHECK(nk == OPK_C, "C -> OPK_C"); break;
                    case 'S': CHECK(nk == OPK_S, "S -> OPK_S"); break;
                    case 'D': CHECK(nk == OPK_D, "D -> OPK_D"); break;
                    case 'F': CHECK(nk == OPK_F, "F -> OPK_F"); break;
                    case 'B': CHECK(nk == OPK_B, "B -> OPK_B"); break;
                    case 'P': CHECK(nk == OPK_P, "P -> OPK_P"); break;
                    case 'L': CHECK(nk == OPK_L, "L -> OPK_L"); break;
                    default:  CHECK(0, "unexpected format char"); break;
                }
            }
        }
    }
}

/* 2. Verify single-domain union transitions, zero-alloc register.0 type tags, & pointer-stable ATTRLINK/REFMAKE */
static void test_value_facets_and_stable_attrs(void) {
    static unsigned char arena[32768];
    rxnano_vm vm;
    nano_value v, obj_v, ref_v;
    nano_obj *o;
    nano_value *linked_attr2;
    nano_ref_cell *rcell;
    const char *sp;
    size_t sl;
    uint16_t tid;
    uint16_t got_mod = 0u;
    uint32_t got_tid = 0u;
    const char *got_ct = NULL;
    nano_num_ctx nctx = { 9, 0, NANO_NUM_FORM_SCI, NANO_NUM_CASE_LOWER, NANO_NUM_STD_COMMON, {0,0,0} };

    CHECK(rxnano_init(&vm, arena, sizeof(arena), NULL) == RXNANO_OK, "rxnano_init fixed arena");

    nano_val_init(&v);
    nano_set_int(&vm, &v, 4242);
    CHECK(v.kind == NANO_KIND_INT64 && nano_get_int(&v) == 4242, "initial int64");

    /* Writing string performs whole-domain union overwrite (clobbers int64) */
    CHECK(nano_set_str(&vm, &v, "4242", 4u) == RXNANO_OK, "nano_set_str union transition");
    CHECK(v.kind == NANO_KIND_STR, "union kind transitioned to NANO_KIND_STR");
    CHECK(nano_get_int(&v) == 0, "prior int64 domain cleared on string write");

    /* Writing decimal performs whole-domain union overwrite (clobbers string) */
    CHECK(nano_dec_from_int64(&vm, &v, 4242, &nctx) == RXNANO_OK, "nano_dec_from_int64 union transition");
    CHECK(v.kind == NANO_KIND_DEC_INLINE, "union kind transitioned to NANO_KIND_DEC_INLINE");
    nano_get_str_view(&v, &sp, &sl, NULL);
    CHECK(sl == 0u, "prior string domain cleared on decimal write");

    /* Zero-alloc single-domain register.0 type tag survives single-domain value writes */
    tid = nano_intern_type_tag(&vm, UINT16_MAX, UINT32_MAX, "reg0prov.pbox");
    CHECK(tid > 0u && nano_apply_type_tag(&vm, &v, tid) == RXNANO_OK, "intern & apply type tag");
    CHECK(nano_set_bin(&vm, &v, "XYZ", 3u) == RXNANO_OK && v.kind == NANO_KIND_BIN, "register.0.binary write");
    CHECK(nano_get_val_type(&vm, &v, &got_mod, &got_tid, &got_ct) == 1 &&
          got_ct && strcmp(got_ct, "reg0prov.pbox") == 0,
          "single-domain register.0.binary preserves class type tag without nano_obj");

    /* Pointer-stable chunked object growth: inline 3 -> 64 attributes */
    nano_val_init(&obj_v);
    nano_val_init(&ref_v);
    CHECK(nano_obj_set_num_attrs(&vm, &obj_v, 3u) == RXNANO_OK, "set_num_attrs 3");
    o = nano_get_obj(&obj_v);
    CHECK(o != NULL && o->num_attrs == 3u, "nano_obj 3 attrs");
    linked_attr2 = o->attrs[1];
    nano_set_int(&vm, linked_attr2, 777);
    CHECK(nano_ref_make(&vm, NULL, &ref_v, linked_attr2, 0u) == RXNANO_OK, "ref_make on attr 2");

    /* Grow object across multiple chunks up to 64 attributes */
    CHECK(nano_obj_set_num_attrs(&vm, &obj_v, 64u) == RXNANO_OK, "set_num_attrs 64");
    CHECK(o->attrs[1] == linked_attr2, "ATTRLINK slot pointer remained 100% stable across growth");
    rcell = nano_get_ref(&ref_v);
    CHECK(rcell != NULL && rcell->valid && rcell->target == linked_attr2, "REFMAKE target remained valid");
    CHECK(nano_get_int(rcell->target) == 777, "stable attribute value intact");

    /* Shrink object below attr 2 -> expires reference */
    CHECK(nano_obj_set_num_attrs(&vm, &obj_v, 1u) == RXNANO_OK, "shrink attrs to 1");
    CHECK(rcell->valid == 0u, "shrinking object expired reference to deleted attribute");

    nano_val_clear(&vm, &ref_v);
    nano_val_clear(&vm, &obj_v);
    nano_val_clear(&vm, &v);
    rxnano_destroy(&vm);
}

static void test_decimal_specials_to_double(void) {
    static const char *const inputs[] = { "NaN", "Infinity", "-Inf" };
    static unsigned char arena[65536];
    rxnano_vm vm;
    nano_num_ctx ctx = { 18, 0, NANO_NUM_FORM_SCI, NANO_NUM_CASE_LOWER, NANO_NUM_STD_COMMON, {0,0,0} };
    size_t i;
    CHECK(rxnano_init(&vm, arena, sizeof(arena), NULL) == RXNANO_OK, "decimal arena");
    for (i = 0; i < sizeof(inputs) / sizeof(inputs[0]); ++i) {
        nano_value value;
        double result = 0.0;
        int sig = RXSIGNAL_NONE;
        nano_val_init(&value);
        CHECK(nano_dec_from_cstr(&vm, &value, inputs[i], strlen(inputs[i]), &ctx, 1, &sig)
              == RXNANO_OK && sig == RXSIGNAL_NONE, "parse decimal special");
        CHECK(nano_dec_to_double(&vm, &value, &result, &sig) == RXNANO_OK &&
              sig == RXSIGNAL_NONE, "convert decimal special");
        if (i == 0) CHECK(isnan(result), "DTOF NaN");
        else if (i == 1) CHECK(isinf(result) && result > 0, "DTOF positive infinity");
        else CHECK(isinf(result) && result < 0, "DTOF negative infinity");
        nano_val_clear(&vm, &value);
    }

    /* Verify Tier-1 (0-heap), Tier-2 (25-digit / 31-digit BCD370 or decNumber), and 50-digit precision
     * strictly inside fixed arena without system malloc! */
    {
        nano_value a, b, sum, quot, pw;
        nano_num_ctx ctx31 = { 31, 0, NANO_NUM_FORM_SCI, NANO_NUM_CASE_LOWER, NANO_NUM_STD_COMMON, {0,0,0} };
        nano_num_ctx ctx50 = { 50, 0, NANO_NUM_FORM_SCI, NANO_NUM_CASE_LOWER, NANO_NUM_STD_COMMON, {0,0,0} };
        char sbuf[128], *hbuf = NULL;
        size_t slen = 0u;
        int sig = 0;
        const char *s31a = "1234567890123456789012345678901";
        const char *s31b = "8765432109876543210987654321098";

        nano_val_init(&a); nano_val_init(&b); nano_val_init(&sum);
        nano_val_init(&quot); nano_val_init(&pw);
        CHECK(nano_dec_from_cstr(&vm, &a, "12345.67", 8u, &ctx, 1, &sig) == RXNANO_OK, "tier1 parse");
        CHECK(a.kind == NANO_KIND_DEC_INLINE, "<=18 digits stays 0-heap NANO_KIND_DEC_INLINE");

        CHECK(nano_dec_from_cstr(&vm, &a, s31a, strlen(s31a), &ctx31, 1, &sig) == RXNANO_OK, "31d a");
        CHECK(nano_dec_from_cstr(&vm, &b, s31b, strlen(s31b), &ctx31, 1, &sig) == RXNANO_OK, "31d b");
        CHECK(nano_dec_add_sub(&vm, &sum, &a, &b, 0, &ctx31, &sig) == RXNANO_OK && sig == 0, "31d add");
#if defined(RXNANO_DEC_BACKEND_BCD370)
        CHECK(sum.kind == NANO_KIND_DEC_HEAP && sum.u.dec->special == 3u,
              "bcd370 backend stores 19..31-digit result in 16-byte S/370 Packed BCD");
#endif
        CHECK(nano_dec_to_str(&vm, &sum, &ctx31, sbuf, sizeof(sbuf), &hbuf, &slen) == RXNANO_OK, "31d str");
        CHECK(strcmp(hbuf ? hbuf : sbuf, "9999999999999999999999999999999") == 0, "31d sum exact");
        if (hbuf) { nano_free(&vm, hbuf); hbuf = NULL; }

        /* 50-digit division + fractional power inside fixed arena */
        CHECK(nano_dec_from_int64(&vm, &a, 2, &ctx50) == RXNANO_OK, "50d 2");
        CHECK(nano_dec_from_cstr(&vm, &b, "0.5", 3u, &ctx50, 1, &sig) == RXNANO_OK, "50d 0.5");
        CHECK(nano_dec_pow(&vm, &pw, &a, &b, &ctx50, &sig) == RXNANO_OK && sig == 0, "50d sqrt(2)");
        CHECK(nano_dec_to_str(&vm, &pw, &ctx50, sbuf, sizeof(sbuf), &hbuf, &slen) == RXNANO_OK, "50d sqrt(2) str");
        CHECK(strncmp(hbuf ? hbuf : sbuf, "1.4142135623730950488016887242096980785696718753769", 51u) == 0,
              "50-digit sqrt(2) exact across active decimal backend");
        if (hbuf) { nano_free(&vm, hbuf); hbuf = NULL; }

        nano_val_clear(&vm, &a); nano_val_clear(&vm, &b); nano_val_clear(&vm, &sum);
        nano_val_clear(&vm, &quot); nano_val_clear(&vm, &pw);
    }
    rxnano_destroy(&vm);
}

/* NFG-AC-01: Zero-register-cost, zero-ASCII-bloat hybrid UTF-8 cursor cache
 * (heap nano_str tail cursor + 4-slot rxnano_vm MRU ring on PROT_READ XIP literals). */
static void test_hybrid_utf8_cursor_cache(void) {
    /* 5-rune pattern of 1B ('A'), 2B ('é'), 3B ('Ω'? 2B C3/CE -> '語' is 3B E8 AA 9E), 4B ('🚀' F0 9F 9A 80), 2B ('Ω' CE A9)
     * Byte lengths: 'A'(1) + 'é'(2) + '語'(3) + '🚀'(4) + 'Ω'(2) = 12 bytes per 5 runes! */
    static const char PAT5[] = "A\xC3\xA9\xE8\xAA\x9E\xF0\x9F\x9A\x80\xCE\xA9";
    static const size_t PAT5_OFFS[5] = { 0u, 1u, 3u, 6u, 10u };
    static unsigned char arena[131072];
    rxnano_vm vm;
    nano_value asc_v, heap_u, copy_u, xip_u[6];
    char *big_buf;
    size_t n_blocks = 800u; /* 800 * 5 = 4,000 runes = 9,600 bytes */
    size_t total_runes = n_blocks * 5u;
    size_t total_bytes = n_blocks * 12u;
    size_t chars = 0u, i;

    CHECK(rxnano_init(&vm, arena, sizeof(arena), NULL) == RXNANO_OK, "utf8 arena init");
    CHECK(sizeof(nano_utf8_cursor) == 12u, "non-ASCII cursor includes a cached character count");
    CHECK(sizeof(vm.utf8_mru) / sizeof(vm.utf8_mru[0]) == 4u, "four XIP cursor slots");
    if (sizeof(void *) == 8u) {
        CHECK(sizeof(vm.utf8_mru) == 96u, "64-bit XIP cursor slots occupy 96 bytes per VM");
    }
    nano_val_init(&asc_v);
    nano_val_init(&heap_u);
    nano_val_init(&copy_u);

    /* 1. Pure-ASCII heap nano_str must carry 0 B cursor tail (no NANO_STR_HAS_UTF8_TAIL) */
    CHECK(nano_set_str(&vm, &asc_v, "hello_ascii_world", 17u) == RXNANO_OK, "set ascii str");
    CHECK((asc_v.u.str->cap & NANO_STR_HAS_UTF8_TAIL) == 0u, "ASCII nano_str has 0 B cursor overhead");
    CHECK(nano_utf8_val_chars(&vm, &asc_v, &chars) == 1 && chars == 17u, "ASCII char count");
    CHECK(nano_utf8_val_char_to_byte(&vm, &asc_v, 11u) == 11u, "ASCII char_to_byte O(1)");

    /* 2. Build 4,000-rune mixed 1/2/3/4-byte UTF-8 heap string */
    big_buf = (char *)malloc(total_bytes + 1u);
    CHECK(big_buf != NULL, "malloc test pattern");
    for (i = 0u; i < n_blocks; i++) {
        memcpy(big_buf + i * 12u, PAT5, 12u);
    }
    big_buf[total_bytes] = '\0';

    CHECK(nano_set_str(&vm, &heap_u, big_buf, total_bytes) == RXNANO_OK, "set 4000-rune UTF-8 str");
    CHECK((heap_u.u.str->cap & NANO_STR_HAS_UTF8_TAIL) != 0u, "non-ASCII nano_str carries UTF-8 tail cursor");
    CHECK(nano_utf8_val_chars(&vm, &heap_u, &chars) == 1 && chars == total_runes, "4000-rune char_len cached");

    /* Sequential forward scan 0..3999 + end 4000 */
    for (i = 0u; i < total_runes; i++) {
        size_t expected_b = (i / 5u) * 12u + PAT5_OFFS[i % 5u];
        size_t got_b = nano_utf8_val_char_to_byte(&vm, &heap_u, i);
        if (got_b != expected_b) {
            CHECK(0, "forward UTF-8 cursor mismatch on heap nano_str");
            break;
        }
    }
    CHECK(nano_utf8_val_char_to_byte(&vm, &heap_u, total_runes) == total_bytes, "end rune maps to byte_len");

    /* Sequential backward scan 3999..0 */
    for (i = total_runes; i > 0u; i--) {
        size_t ridx = i - 1u;
        size_t expected_b = (ridx / 5u) * 12u + PAT5_OFFS[ridx % 5u];
        size_t got_b = nano_utf8_val_char_to_byte(&vm, &heap_u, ridx);
        if (got_b != expected_b) {
            CHECK(0, "backward UTF-8 cursor mismatch on heap nano_str");
            break;
        }
    }

    /* Random / strided jumps + byte_to_char reverse mapping + copy preservation */
    for (i = 0u; i < 200u; i++) {
        size_t ridx = (i * 173u + 29u) % total_runes;
        size_t expected_b = (ridx / 5u) * 12u + PAT5_OFFS[ridx % 5u];
        size_t got_b = nano_utf8_val_char_to_byte(&vm, &heap_u, ridx);
        size_t got_c = nano_utf8_val_byte_to_char(&vm, &heap_u, expected_b);
        if (got_b != expected_b || got_c != ridx) {
            CHECK(0, "random/byte_to_char UTF-8 cursor mismatch");
            break;
        }
    }
    CHECK(nano_val_copy(&vm, &copy_u, &heap_u) == RXNANO_OK, "copy non-ASCII nano_str");
    CHECK(nano_utf8_val_char_to_byte(&vm, &copy_u, 3997u) == (3997u / 5u) * 12u + PAT5_OFFS[3997u % 5u],
          "copied non-ASCII nano_str cursor accurate");

#if !defined(_WIN32)
    /* 3. Hardware-enforced PROT_READ XIP NANO_KIND_CSTR literals across >4 MRU ring slots */
    {
        long pg = sysconf(_SC_PAGESIZE);
        size_t map_sz = (pg > 16384) ? (size_t)pg : 16384u;
        char *rom_utf8 = (char *)mmap(NULL, map_sz, PROT_READ | PROT_WRITE,
                                      MAP_PRIVATE | MAP_ANON, -1, 0);
        CHECK(rom_utf8 != MAP_FAILED, "mmap PROT_READ UTF-8 XIP page");
        if (rom_utf8 != MAP_FAILED) {
            memcpy(rom_utf8, big_buf, total_bytes + 1u);
            CHECK(mprotect(rom_utf8, map_sz, PROT_READ) == 0, "mprotect PROT_READ UTF-8 XIP");

            for (i = 0u; i < 6u; i++) {
                nano_val_init(&xip_u[i]);
                /* 6 distinct XIP slices of 500 runes (1200 bytes) each to stress 4-slot MRU rotation */
                nano_set_cstr(&vm, &xip_u[i], rom_utf8 + i * 120u, 1200u, 0);
            }
            for (i = 0u; i < 500u; i++) {
                size_t s_idx = i % 6u;
                size_t expected_b = (i / 5u) * 12u + PAT5_OFFS[i % 5u];
                size_t got_b = nano_utf8_val_char_to_byte(&vm, &xip_u[s_idx], i);
                if (got_b != expected_b) {
                    CHECK(0, "PROT_READ XIP NANO_KIND_CSTR MRU cursor mismatch");
                    break;
                }
            }
            /* Sequential forward & backward scan on a 4,000-rune PROT_READ NANO_KIND_CSTR */
            nano_set_cstr(&vm, &xip_u[0], rom_utf8, (uint32_t)total_bytes, 0);
            for (i = 0u; i < total_runes; i++) {
                size_t expected_b = (i / 5u) * 12u + PAT5_OFFS[i % 5u];
                if (nano_utf8_val_char_to_byte(&vm, &xip_u[0], i) != expected_b) {
                    CHECK(0, "PROT_READ 4000-rune forward XIP cursor mismatch");
                    break;
                }
            }
            for (i = total_runes; i > 0u; i--) {
                size_t ridx = i - 1u;
                size_t expected_b = (ridx / 5u) * 12u + PAT5_OFFS[ridx % 5u];
                if (nano_utf8_val_char_to_byte(&vm, &xip_u[0], ridx) != expected_b) {
                    CHECK(0, "PROT_READ 4000-rune backward XIP cursor mismatch");
                    break;
                }
            }
            munmap(rom_utf8, map_sz);
        }
    }
#endif

    free(big_buf);
    nano_val_clear(&vm, &copy_u);
    nano_val_clear(&vm, &heap_u);
    nano_val_clear(&vm, &asc_v);
    rxnano_destroy(&vm);
}

/* Helper to build a minimal self-contained .rxnbin image in either LE ("RXNL") or BE ("RXNB") */
static void put_u16_end(unsigned char *p, uint16_t v, int be) {
    if (be) { p[0] = (unsigned char)(v >> 8u); p[1] = (unsigned char)(v & 0xFFu); }
    else    { p[0] = (unsigned char)(v & 0xFFu); p[1] = (unsigned char)(v >> 8u); }
}

static void put_u32_end(unsigned char *p, uint32_t v, int be) {
    if (be) {
        p[0] = (unsigned char)(v >> 24u); p[1] = (unsigned char)((v >> 16u) & 0xFFu);
        p[2] = (unsigned char)((v >> 8u) & 0xFFu); p[3] = (unsigned char)(v & 0xFFu);
    } else {
        nano_write_le32(p, v);
    }
}

/* Build a compact .rxnbin image that:
 *   1. Sets NUMERIC DIGITS 9, adds two decimals ("123.45" + "876.55" = "1000"), SAYs result
 *   2. Calls native Layer-1 RXPA procedure unitrxpa.sum_tag(19, 23, "RXPA") -> SAYs "RXPA=42"
 *   3. Loops 5 times accumulating 1..5 = 15, SAYs 15, and RETs 0! */
static size_t build_test_rxnbin(unsigned char *out, int be) {
    /* Layout (all 8-byte aligned):
     *   0..31:    rxnano_rxnbin_hdr (32 B)
     *   32..111:  rxnano_rxnbin_mod_dir[0] (80 B)
     *   112..135: strs[3] (24 B)
     *   136..175: procs[2] (40 B: proc 0 = imported unitrxpa.sum_tag, proc 1 = main)
     *   176..287: code[] (uint16_t stream, 53 halfwords = 106 B)
     *   288..359: ro_blob */
    unsigned char ro[96];
    uint32_t off_mname, off_d1, off_d2, off_tag, off_p0_name, off_p0_exp, off_p1_name, ro_len = 0u;
    uint16_t code_words[64];
    uint32_t cw = 0u, k;

    memset(out, 0, 512u);
    memset(ro, 0, sizeof(ro));

#define ADD_RO(str_) (ro_len); do { size_t l_ = strlen(str_) + 1u; memcpy(ro + ro_len, (str_), l_); ro_len += (uint32_t)l_; } while (0)
    off_mname   = ADD_RO("xip_mod");
    off_d1      = ADD_RO("123.45");
    off_d2      = ADD_RO("876.55");
    off_tag     = ADD_RO("RXPA");
    off_p0_name = ADD_RO("sum_tag");
    off_p0_exp  = ADD_RO("unitrxpa.sum_tag");
    off_p1_name = ADD_RO("main");
#undef ADD_RO

    code_words[cw++] = (uint16_t)OP_NUMSCI_INT_INT_INT; code_words[cw++] = 9u; code_words[cw++] = 1u; code_words[cw++] = 1u;
    code_words[cw++] = (uint16_t)OP_LOAD_REG_DECIMAL;   code_words[cw++] = 0u; code_words[cw++] = 0u;
    code_words[cw++] = (uint16_t)OP_DADD_REG_REG_DECIMAL; code_words[cw++] = 1u; code_words[cw++] = 0u; code_words[cw++] = 1u;
    code_words[cw++] = (uint16_t)OP_DTOS_REG_REG;       code_words[cw++] = 1u; code_words[cw++] = 1u;
    code_words[cw++] = (uint16_t)OP_SAY_REG;            code_words[cw++] = 1u;

    code_words[cw++] = (uint16_t)OP_LOAD_REG_INT;       code_words[cw++] = 2u; code_words[cw++] = 19u;
    code_words[cw++] = (uint16_t)OP_LOAD_REG_INT;       code_words[cw++] = 3u; code_words[cw++] = 23u;
    code_words[cw++] = (uint16_t)OP_LOAD_REG_STRING;    code_words[cw++] = 4u; code_words[cw++] = 2u;
    code_words[cw++] = (uint16_t)OP_CALL3_REG_FUNC_REG_REG_REG; code_words[cw++] = 5u; code_words[cw++] = 0u;
    code_words[cw++] = 2u; code_words[cw++] = 3u; code_words[cw++] = 4u;
    code_words[cw++] = (uint16_t)OP_SAY_REG;            code_words[cw++] = 5u;

    code_words[cw++] = (uint16_t)OP_LOAD_REG_INT;       code_words[cw++] = 0u; code_words[cw++] = 5u;
    code_words[cw++] = (uint16_t)OP_LOAD_REG_INT;       code_words[cw++] = 1u; code_words[cw++] = 0u;
    {
        uint16_t loop_hw = (uint16_t)cw;
        code_words[cw++] = (uint16_t)OP_IADD_REG_REG_REG; code_words[cw++] = 1u; code_words[cw++] = 1u; code_words[cw++] = 0u;
        code_words[cw++] = (uint16_t)OP_BCT_ID_REG;       code_words[cw++] = loop_hw; code_words[cw++] = 0u;
    }
    code_words[cw++] = (uint16_t)OP_ITOS_REG_REG;       code_words[cw++] = 1u; code_words[cw++] = 1u;
    code_words[cw++] = (uint16_t)OP_SAY_REG;            code_words[cw++] = 1u;
    code_words[cw++] = (uint16_t)OP_RET_INT;            code_words[cw++] = 0u;

    /* Populate strs[3] at offset 112 */
    put_u32_end(out + 112u, off_d1, be);  put_u32_end(out + 116u, 6u | NANO_STR_ASCII_FLAG, be);
    put_u32_end(out + 120u, off_d2, be);  put_u32_end(out + 124u, 6u | NANO_STR_ASCII_FLAG, be);
    put_u32_end(out + 128u, off_tag, be); put_u32_end(out + 132u, 4u | NANO_STR_ASCII_FLAG, be);

    /* Populate procs[2] at offset 136 (20 B each) */
    put_u32_end(out + 136u, UINT32_MAX, be);
    put_u32_end(out + 140u, off_p0_name, be);
    put_u32_end(out + 144u, off_p0_exp, be);
    put_u32_end(out + 148u, (uint32_t)-1, be);
    put_u16_end(out + 152u, NANO_PROC_FLG_IMPORTED, be);
    put_u16_end(out + 154u, 0u, be);

    put_u32_end(out + 156u, 0u, be);
    put_u32_end(out + 160u, off_p1_name, be);
    put_u32_end(out + 164u, UINT32_MAX, be);
    put_u32_end(out + 168u, 6u, be);
    put_u16_end(out + 172u, 0u, be);
    put_u16_end(out + 174u, 0u, be);

    /* Populate code[] at offset 176 */
    for (k = 0u; k < cw; k++) put_u16_end(out + 176u + k * 2u, code_words[k], be);

    /* Populate ro_blob at offset 288 */
    memcpy(out + 288u, ro, ro_len);

    /* Header at 0..31 & mod_dir at 32..111 */
    memcpy(out, be ? RXNANO_RXNBIN_MAGIC_BE : RXNANO_RXNBIN_MAGIC_LE, 4u);
    put_u32_end(out + 4u,  RXNANO_RXNBIN_VERSION, be);
    put_u32_end(out + 8u,  384u, be);
    put_u32_end(out + 12u, 1u, be);
    put_u32_end(out + 16u, 0u, be);
    put_u32_end(out + 20u, 0u, be);
    put_u32_end(out + 24u, 32u, be);
    put_u32_end(out + 28u, 0u, be);

    put_u32_end(out + 32u + 0u,  off_mname, be);
    put_u32_end(out + 32u + 4u,  288u, be);
    put_u32_end(out + 32u + 8u,  ro_len, be);
    put_u32_end(out + 32u + 12u, 176u, be);
    put_u32_end(out + 32u + 16u, cw, be);
    put_u32_end(out + 32u + 20u, 112u, be);
    put_u32_end(out + 32u + 24u, 3u, be);
    put_u32_end(out + 32u + 28u, 112u, be);
    put_u32_end(out + 32u + 32u, 0u, be);
    put_u32_end(out + 32u + 36u, 112u, be);
    put_u32_end(out + 32u + 40u, 0u, be);
    put_u32_end(out + 32u + 44u, 136u, be);
    put_u32_end(out + 32u + 48u, 2u, be);
    put_u32_end(out + 32u + 52u, 112u, be);
    put_u32_end(out + 32u + 56u, 0u, be);
    put_u32_end(out + 32u + 60u, 0u, be);
    put_u32_end(out + 32u + 64u, 0u, be);
    put_u32_end(out + 32u + 68u, 0u, be);
    put_u32_end(out + 32u + 72u, 0u, be);
    put_u32_end(out + 32u + 76u, UINT32_C(0xFFFF0000), be);
    return 384u;
}

/* 3. Verify PROT_READ zero-write XIP execution, cross-endian mount, Layer-1 RXPA, and strict OOM */
static void test_prot_read_xip_and_rxpa_and_oom(void) {
    static unsigned char sram_arena[16384];
    static unsigned char tiny_arena[4200];
    unsigned char be_img[512];
    size_t img_len;
    rxnano_vm vm;
    rxnano_host_ops ops;
    cap_out_buf cap;
    int exit_rc = -1;
    size_t sp_peak = 0u, hp_live = 0u, ar_cap = 0u;

    memset(&ops, 0, sizeof(ops));
    ops.user_data = &cap;
    ops.write_out = cap_write_out;

#if !defined(_WIN32)
    /* Hardware-enforced PROT_READ Flash/ROM simulation via mmap + mprotect */
    {
        long pg = sysconf(_SC_PAGESIZE);
        size_t map_sz = (pg > 4096) ? (size_t)pg : 4096u;
        unsigned char *rom = (unsigned char *)mmap(
            NULL, map_sz, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANON, -1, 0);
        CHECK(rom != MAP_FAILED, "mmap XIP test page");
        if (rom != MAP_FAILED) {
            img_len = build_test_rxnbin(rom, RXNANO_BIG_ENDIAN ? 1 : 0);
            CHECK(mprotect(rom, map_sz, PROT_READ) == 0, "mprotect(PROT_READ) XIP Flash simulation");

            memset(&cap, 0, sizeof(cap));
            CHECK(rxnano_init(&vm, sram_arena, sizeof(sram_arena), &ops) == RXNANO_OK, "init XIP VM");
            CHECK(rxnano_register_rxpa_plugin(&vm, _initfuncs, NULL) == RXNANO_OK, "Layer-1 static RXPA register");
            CHECK(rxnano_mount_xip(&vm, rom, img_len) == RXNANO_OK, "rxnano_mount_xip from PROT_READ memory");
            CHECK(vm.modules[0]->is_xip == 1u, "native-endian aligned .rxnbin mounted zero-copy (is_xip == 1)");
            CHECK(rxnano_link(&vm) == RXNANO_OK, "rxnano_link XIP");
            {
                int rrc = rxnano_run(&vm, 0, NULL, &exit_rc);
                if (rrc != RXNANO_OK || exit_rc != 0) {
                    fprintf(stderr, "XIP run failed: rrc=%d exit_rc=%d err=%s out=[%s]\n",
                            rrc, exit_rc, rxnano_last_error(&vm), cap.buf);
                }
                CHECK(rrc == RXNANO_OK && exit_rc == 0, "rxnano_run XIP RC=0");
            }
            CHECK(strcmp(cap.buf, "1000\nRXPA=42\n15\n") == 0, "XIP output matches '1000\\nRXPA=42\\n15\\n'");

            rxnano_memory_stats(&vm, &sp_peak, &hp_live, &ar_cap);
            CHECK(sp_peak > 0u && sp_peak < 2048u, "LIFO frame stack peak < 2 KiB");
            CHECK(hp_live < 4096u, "SRAM heap usage < 4 KiB during XIP execution");
            rxnano_destroy(&vm);
            munmap(rom, map_sz);
        }
    }
#endif

    /* Cross-endian .rxnbin mounting ("RXNB" big-endian on LE host, or vice versa) */
    img_len = build_test_rxnbin(be_img, RXNANO_BIG_ENDIAN ? 0 : 1);
    memset(&cap, 0, sizeof(cap));
    CHECK(rxnano_init(&vm, sram_arena, sizeof(sram_arena), &ops) == RXNANO_OK, "init cross-endian VM");
    CHECK(rxnano_register_rxpa_plugin(&vm, _initfuncs, NULL) == RXNANO_OK, "register RXPA cross-endian");
    CHECK(rxnano_load_rxbin(&vm, be_img, img_len) == RXNANO_OK, "rxnano_load_rxbin transparently mounts .rxnbin");
    CHECK(rxnano_run(&vm, 0, NULL, &exit_rc) == RXNANO_OK && exit_rc == 0, "run cross-endian .rxnbin");
    CHECK(strcmp(cap.buf, "1000\nRXPA=42\n15\n") == 0, "cross-endian .rxnbin output matches");
    rxnano_destroy(&vm);

    /* Strict fixed-arena zero-malloc OOM containment */
    CHECK(rxnano_init(&vm, tiny_arena, 1024u, NULL) == RXNANO_ERR_ARGS, "reject < 2 KiB arena");
    CHECK(rxnano_init(&vm, tiny_arena, sizeof(tiny_arena), NULL) == RXNANO_OK, "init 4.2 KiB fixed arena");
    {
        void *big = nano_alloc(&vm, 8192u);
        CHECK(big == NULL, "fixed arena without ext_alloc returns NULL cleanly on OOM");
    }
    rxnano_destroy(&vm);
    /* Regression: ext_alloc slab (< 8 KiB) followed immediately by >= 8 KiB request
     * that would fit inside the 16 KiB slab's remaining frontier must NOT omit
     * nano_blk_hdr or overwrite adjacent slab blocks! */
    {
        rxnano_host_ops eops;
        unsigned char *fill, *sub8k, *ge8k;
        size_t k;
        memset(&eops, 0, sizeof(eops));
        eops.ext_alloc = unit_ext_alloc;
        eops.ext_free  = unit_ext_free;
        CHECK(rxnano_init(&vm, tiny_arena, sizeof(tiny_arena), &eops) == RXNANO_OK, "init ext_alloc crossover VM");
        fill  = (unsigned char *)nano_alloc(&vm, 3800u);
        sub8k = (unsigned char *)nano_alloc(&vm, 4096u); /* creates 16 KiB ext_slab (~12.2 KiB frontier left) */
        CHECK(fill != NULL && sub8k != NULL, "ext_slab sub-8K allocation succeeds");
        if (sub8k) memset(sub8k, 0x5Au, 4096u);
        ge8k  = (unsigned char *)nano_alloc(&vm, 8200u); /* >= 8192u must use NANO_BLK_EXT_DIRECT */
        CHECK(ge8k != NULL, "ext_alloc >= 8K after sub-8K slab succeeds");
        if (ge8k) memset(ge8k, 0xA5u, 8200u);
        if (sub8k) {
            int intact = 1;
            for (k = 0u; k < 4096u; k++) if (sub8k[k] != 0x5Au) { intact = 0; break; }
            CHECK(intact, "sub-8K slab block and header remain uncorrupted by >= 8K allocation");
        }
        nano_free(&vm, ge8k);
        nano_free(&vm, sub8k);
        nano_free(&vm, fill);
        rxnano_destroy(&vm);
    }
}

/* 5. SDR-AC-02 & SDR-AC-03: LOAD_REG_DECIMAL whole-register kill + precision/preservation
 *    separation, all 22 FMT_R_R XTOY_REG_REG conversions (distinct + self-alias), and
 *    BEFORE_WRITES failure atomicity without nano_composite allocation */
static size_t build_sdr01_rxnbin(unsigned char *out) {
    unsigned char ro[256];
    uint32_t ro_len = 0u;
    uint32_t off_mname, off_pname;
    uint32_t off_s999, off_dlit, off_s19, off_sbad, off_sfl, off_sbin, off_ok;
    uint16_t code_words[256];
    uint32_t cw = 0u, k;
    uint16_t catch1_pc, catch2_pc, patch_sig1, patch_sig2;
    double fval = 12.5;

    memset(out, 0, 1024u);
    memset(ro, 0, sizeof(ro));

    off_mname = ro_len; memcpy(ro + ro_len, "sdr01mod", 9u); ro_len += 9u;
    off_pname = ro_len; memcpy(ro + ro_len, "main", 5u);     ro_len += 5u;
    off_s999  = ro_len; memcpy(ro + ro_len, "999", 4u);      ro_len += 4u;
    off_dlit  = ro_len; memcpy(ro + ro_len, "1.23456789012", 14u); ro_len += 14u;
    off_s19   = ro_len; memcpy(ro + ro_len, "1234567890123456789", 20u); ro_len += 20u;
    off_sbad  = ro_len; memcpy(ro + ro_len, "not_int", 8u);  ro_len += 8u;
    off_sfl   = ro_len; memcpy(ro + ro_len, "3.5", 4u);      ro_len += 4u;
    off_sbin  = ro_len; memcpy(ro + ro_len, "Hi!", 4u);      ro_len += 4u;
    off_ok    = ro_len; memcpy(ro + ro_len, "CONVERSION_ERROR", 17u); ro_len += 17u;

    /* strs[0]="999", [1]="1.23456789012", [2]="1234567890123456789",
     *      [3]="not_int", [4]="3.5", [5]="Hi!", [6]="CONVERSION_ERROR" */

    /* 1) NUMSCI 9,1,1; load r0, "999"; load r0, 1.23456789012d -> kills "999", rounds to 9 digits */
    code_words[cw++] = (uint16_t)OP_NUMSCI_INT_INT_INT; code_words[cw++] = 9u; code_words[cw++] = 1u; code_words[cw++] = 1u;
    code_words[cw++] = (uint16_t)OP_LOAD_REG_STRING;    code_words[cw++] = 0u; code_words[cw++] = 0u;
    code_words[cw++] = (uint16_t)OP_LOAD_REG_DECIMAL;   code_words[cw++] = 0u; code_words[cw++] = 1u;
    code_words[cw++] = (uint16_t)OP_DTOS_REG_REG;       code_words[cw++] = 1u; code_words[cw++] = 0u;
    code_words[cw++] = (uint16_t)OP_SAY_REG;            code_words[cw++] = 1u; /* "1.23456789" */

    /* Verify "999" string facet on r0 was killed: stoi r2, r0 must raise CONVERSION_ERROR
     * and leave r2 == 777 untouched (BEFORE_WRITES atomicity)! */
    code_words[cw++] = (uint16_t)OP_LOAD_REG_INT;       code_words[cw++] = 2u; code_words[cw++] = 777u;
    code_words[cw++] = (uint16_t)OP_SIGBR_ID_STRING;
    patch_sig1 = (uint16_t)cw; code_words[cw++] = 0u;   code_words[cw++] = 6u;
    code_words[cw++] = (uint16_t)OP_STOI_REG_REG;       code_words[cw++] = 2u; code_words[cw++] = 0u;
    code_words[cw++] = (uint16_t)OP_LOAD_REG_INT;       code_words[cw++] = 2u; code_words[cw++] = 0u;
    catch1_pc = (uint16_t)cw;
    code_words[patch_sig1] = catch1_pc;
    code_words[cw++] = (uint16_t)OP_ITOS_REG_REG;       code_words[cw++] = 1u; code_words[cw++] = 2u;
    code_words[cw++] = (uint16_t)OP_SAY_REG;            code_words[cw++] = 1u; /* "777" */

    /* 2) Under NUMSCI 9,1,1, STOI_REG_REG on 19-digit string parses exact 64-bit integer without rounding! */
    code_words[cw++] = (uint16_t)OP_LOAD_REG_STRING;    code_words[cw++] = 3u; code_words[cw++] = 2u;
    code_words[cw++] = (uint16_t)OP_STOI_REG_REG;       code_words[cw++] = 4u; code_words[cw++] = 3u;
    code_words[cw++] = (uint16_t)OP_NUMSCI_INT_INT_INT; code_words[cw++] = 20u; code_words[cw++] = 1u; code_words[cw++] = 1u;
    code_words[cw++] = (uint16_t)OP_ITOS_REG_REG;       code_words[cw++] = 5u; code_words[cw++] = 4u;
    code_words[cw++] = (uint16_t)OP_SAY_REG;            code_words[cw++] = 5u; /* "1234567890123456789" */

    /* 3) BEFORE_WRITES failure atomicity on STOF_REG_REG ("not_int") leaves destination float untouched */
    code_words[cw++] = (uint16_t)OP_LOAD_REG_FLOAT;     code_words[cw++] = 6u; code_words[cw++] = 0u; /* 12.5 */
    code_words[cw++] = (uint16_t)OP_LOAD_REG_STRING;    code_words[cw++] = 3u; code_words[cw++] = 3u;
    code_words[cw++] = (uint16_t)OP_SIGBR_ID_STRING;
    patch_sig2 = (uint16_t)cw; code_words[cw++] = 0u;   code_words[cw++] = 6u;
    code_words[cw++] = (uint16_t)OP_STOF_REG_REG;       code_words[cw++] = 6u; code_words[cw++] = 3u;
    code_words[cw++] = (uint16_t)OP_LOAD_REG_INT;       code_words[cw++] = 6u; code_words[cw++] = 0u;
    catch2_pc = (uint16_t)cw;
    code_words[patch_sig2] = catch2_pc;
    code_words[cw++] = (uint16_t)OP_FTOS_REG_REG;       code_words[cw++] = 1u; code_words[cw++] = 6u;
    code_words[cw++] = (uint16_t)OP_SAY_REG;            code_words[cw++] = 1u; /* "12.5" */

    /* 4) Sweep remaining 2-op XTOY_REG_REG conversions (distinct + self-alias r7, r7):
     *    BTOI, ITOB, ITOF, BTOF, FTOI, FTOB, BTOS, STOB, STOF, STOBIN, BINTOS,
     *    BTOD, ITOD, FTOD, STOD, DTOS, DTOI, DTOB, DTOF */
    code_words[cw++] = (uint16_t)OP_LOAD_REG_INT;       code_words[cw++] = 7u; code_words[cw++] = 42u;
    code_words[cw++] = (uint16_t)OP_ITOB_REG_REG;       code_words[cw++] = 8u; code_words[cw++] = 7u; /* 1 */
    code_words[cw++] = (uint16_t)OP_BTOI_REG_REG;       code_words[cw++] = 8u; code_words[cw++] = 8u; /* self: 1 */
    code_words[cw++] = (uint16_t)OP_BTOS_REG_REG;       code_words[cw++] = 8u; code_words[cw++] = 8u; /* self: "1" */
    code_words[cw++] = (uint16_t)OP_STOB_REG_REG;       code_words[cw++] = 8u; code_words[cw++] = 8u; /* self: 1 */
    code_words[cw++] = (uint16_t)OP_BTOF_REG_REG;       code_words[cw++] = 9u; code_words[cw++] = 8u; /* 1.0 */
    code_words[cw++] = (uint16_t)OP_FTOB_REG_REG;       code_words[cw++] = 9u; code_words[cw++] = 9u; /* self: 1 */
    code_words[cw++] = (uint16_t)OP_BTOD_REG_REG;       code_words[cw++] = 9u; code_words[cw++] = 9u; /* self: 1d */
    code_words[cw++] = (uint16_t)OP_DTOB_REG_REG;       code_words[cw++] = 9u; code_words[cw++] = 9u; /* self: 1 */

    code_words[cw++] = (uint16_t)OP_ITOF_REG_REG;       code_words[cw++] = 10u; code_words[cw++] = 7u; /* 42.0 */
    code_words[cw++] = (uint16_t)OP_FTOI_REG_REG;       code_words[cw++] = 10u; code_words[cw++] = 10u; /* self: 42 */
    code_words[cw++] = (uint16_t)OP_ITOD_REG_REG;       code_words[cw++] = 10u; code_words[cw++] = 10u; /* self: 42d */
    code_words[cw++] = (uint16_t)OP_DTOF_REG_REG;       code_words[cw++] = 10u; code_words[cw++] = 10u; /* self: 42.0 */
    code_words[cw++] = (uint16_t)OP_FTOD_REG_REG;       code_words[cw++] = 10u; code_words[cw++] = 10u; /* self: 42d */
    code_words[cw++] = (uint16_t)OP_DTOI_REG_REG;       code_words[cw++] = 10u; code_words[cw++] = 10u; /* self: 42 */

    code_words[cw++] = (uint16_t)OP_LOAD_REG_STRING;    code_words[cw++] = 11u; code_words[cw++] = 4u; /* "3.5" */
    code_words[cw++] = (uint16_t)OP_STOD_REG_REG;       code_words[cw++] = 11u; code_words[cw++] = 11u; /* self: 3.5d */
    code_words[cw++] = (uint16_t)OP_DTOS_REG_REG;       code_words[cw++] = 11u; code_words[cw++] = 11u; /* self: "3.5" */
    code_words[cw++] = (uint16_t)OP_STOF_REG_REG;       code_words[cw++] = 11u; code_words[cw++] = 11u; /* self: 3.5 */
    code_words[cw++] = (uint16_t)OP_FTOS_REG_REG;       code_words[cw++] = 11u; code_words[cw++] = 11u; /* self: "3.5" */
    code_words[cw++] = (uint16_t)OP_SAY_REG;            code_words[cw++] = 11u; /* "3.5" */

    code_words[cw++] = (uint16_t)OP_LOAD_REG_STRING;    code_words[cw++] = 12u; code_words[cw++] = 5u; /* "Hi!" */
    code_words[cw++] = (uint16_t)OP_STOBIN_REG_REG;     code_words[cw++] = 12u; code_words[cw++] = 12u; /* self: bin */
    code_words[cw++] = (uint16_t)OP_BINTOS_REG_REG;     code_words[cw++] = 12u; code_words[cw++] = 12u; /* self: "Hi!" */
    code_words[cw++] = (uint16_t)OP_SAY_REG;            code_words[cw++] = 12u; /* "Hi!" */

    code_words[cw++] = (uint16_t)OP_IADD_REG_REG_REG;   code_words[cw++] = 10u; code_words[cw++] = 10u; code_words[cw++] = 9u; /* 43 */
    code_words[cw++] = (uint16_t)OP_ITOS_REG_REG;       code_words[cw++] = 10u; code_words[cw++] = 10u; /* self: "43" */
    code_words[cw++] = (uint16_t)OP_SAY_REG;            code_words[cw++] = 10u; /* "43" */
    code_words[cw++] = (uint16_t)OP_RET_INT;            code_words[cw++] = 0u;

    /* Layout:
     *   0..31    : header
     *   32..111  : mod_dir[1]
     *   112..167 : strs[7] (56 B)
     *   168..175 : floats[1] (8 B, 8-aligned)
     *   176..195 : procs[1] (20 B)
     *   196..599 : code[]
     *   600..855 : ro_blob
     */
    put_u32_end(out + 112u, off_s999, 0); put_u32_end(out + 116u, 3u  | NANO_STR_ASCII_FLAG, 0);
    put_u32_end(out + 120u, off_dlit, 0); put_u32_end(out + 124u, 13u | NANO_STR_ASCII_FLAG, 0);
    put_u32_end(out + 128u, off_s19,  0); put_u32_end(out + 132u, 19u | NANO_STR_ASCII_FLAG, 0);
    put_u32_end(out + 136u, off_sbad, 0); put_u32_end(out + 140u, 7u  | NANO_STR_ASCII_FLAG, 0);
    put_u32_end(out + 144u, off_sfl,  0); put_u32_end(out + 148u, 3u  | NANO_STR_ASCII_FLAG, 0);
    put_u32_end(out + 152u, off_sbin, 0); put_u32_end(out + 156u, 3u  | NANO_STR_ASCII_FLAG, 0);
    put_u32_end(out + 160u, off_ok,   0); put_u32_end(out + 164u, 16u | NANO_STR_ASCII_FLAG, 0);

    memcpy(out + 168u, &fval, sizeof(double));

    put_u32_end(out + 176u, 0u, 0);
    put_u32_end(out + 180u, off_pname, 0);
    put_u32_end(out + 184u, UINT32_MAX, 0);
    put_u32_end(out + 188u, 16u, 0);
    put_u16_end(out + 192u, 0u, 0);
    put_u16_end(out + 194u, 0u, 0);

    for (k = 0u; k < cw; k++) put_u16_end(out + 196u + k * 2u, code_words[k], 0);
    memcpy(out + 600u, ro, ro_len);

    memcpy(out, RXNANO_BIG_ENDIAN ? RXNANO_RXNBIN_MAGIC_BE : RXNANO_RXNBIN_MAGIC_LE, 4u);
    put_u32_end(out + 4u,  RXNANO_RXNBIN_VERSION, 0);
    put_u32_end(out + 8u,  896u, 0);
    put_u32_end(out + 12u, 1u, 0);
    put_u32_end(out + 16u, 0u, 0);
    put_u32_end(out + 20u, 0u, 0);
    put_u32_end(out + 24u, 32u, 0);
    put_u32_end(out + 28u, 0u, 0);

    put_u32_end(out + 32u + 0u,  off_mname, 0);
    put_u32_end(out + 32u + 4u,  600u, 0);
    put_u32_end(out + 32u + 8u,  ro_len, 0);
    put_u32_end(out + 32u + 12u, 196u, 0);
    put_u32_end(out + 32u + 16u, cw, 0);
    put_u32_end(out + 32u + 20u, 112u, 0);
    put_u32_end(out + 32u + 24u, 7u, 0);
    put_u32_end(out + 32u + 28u, 112u, 0);
    put_u32_end(out + 32u + 32u, 0u, 0);
    put_u32_end(out + 32u + 36u, 168u, 0);
    put_u32_end(out + 32u + 40u, 1u, 0);
    put_u32_end(out + 32u + 44u, 176u, 0);
    put_u32_end(out + 32u + 48u, 1u, 0);
    put_u32_end(out + 32u + 52u, 112u, 0);
    put_u32_end(out + 32u + 56u, 0u, 0);
    put_u32_end(out + 32u + 60u, 0u, 0);
    put_u32_end(out + 32u + 64u, 0u, 0);
    put_u32_end(out + 32u + 68u, 0u, 0);
    put_u32_end(out + 32u + 72u, 0u, 0);
    put_u32_end(out + 32u + 76u, UINT32_C(0xFFFF0000), 0);
    return 896u;
}

static void test_sdr01_single_domain_and_2op_xtoy(void) {
    static unsigned char arena[32768];
    unsigned char img[1024];
    size_t img_len = build_sdr01_rxnbin(img);
    rxnano_vm vm;
    rxnano_host_ops ops;
    cap_out_buf cap;
    int exit_rc = -1;

    /* Direct C helper check: LOAD_REG_DECIMAL whole-register kill clears prior string domain */
    {
        nano_value v;
        nano_num_ctx nc = { 9, 0, NANO_NUM_FORM_SCI, NANO_NUM_CASE_LOWER, NANO_NUM_STD_COMMON, {0,0,0} };
        int sig = 0;
        CHECK(rxnano_init(&vm, arena, sizeof(arena), NULL) == RXNANO_OK, "init SDR-01 direct VM");
        nano_val_init(&v);
        CHECK(nano_set_str(&vm, &v, "old", 3u) == RXNANO_OK, "seed 'old' string");
        nano_val_reset_whole(&vm, &v);
        CHECK(nano_dec_from_cstr(&vm, &v, "12", 2u, &nc, 1, &sig) == RXNANO_OK && sig == 0,
              "nano_dec_from_cstr(round_to_ctx=1)");
        CHECK(v.kind == NANO_KIND_DEC_INLINE, "LOAD_REG_DECIMAL produces NANO_KIND_DEC_INLINE");
        {
            const char *sp;
            size_t sl;
            nano_get_str_view(&v, &sp, &sl, NULL);
            CHECK(sl == 0u, "LOAD_REG_DECIMAL whole-kill clears prior string facet");
        }
        nano_val_clear(&vm, &v);
        rxnano_destroy(&vm);
    }

    memset(&ops, 0, sizeof(ops));
    memset(&cap, 0, sizeof(cap));
    ops.user_data = &cap;
    ops.write_out = cap_write_out;

    CHECK(rxnano_init(&vm, arena, sizeof(arena), &ops) == RXNANO_OK, "init SDR-01 XIP VM");
    CHECK(rxnano_mount_xip(&vm, img, img_len) == RXNANO_OK, "mount SDR-01 .rxnbin");
    CHECK(rxnano_link(&vm) == RXNANO_OK, "link SDR-01 .rxnbin");
    {
        int rrc = rxnano_run(&vm, 0, NULL, &exit_rc);
        if (rrc != RXNANO_OK || exit_rc != 0) {
            fprintf(stderr, "SDR-01 run failed: rrc=%d exit_rc=%d err=%s out=[%s]\n",
                    rrc, exit_rc, rxnano_last_error(&vm), cap.buf);
        }
        CHECK(rrc == RXNANO_OK && exit_rc == 0, "SDR-01 .rxnbin run RC=0");
    }
    CHECK(strcmp(cap.buf, "1.23456789\n777\n1234567890123456789\n12.5\n3.5\nHi!\n43\n") == 0,
          "SDR-01 22-op XTOY_REG_REG + LOAD_REG_DECIMAL whole-kill + BEFORE_WRITES output matches");
    rxnano_destroy(&vm);
}

int main(void) {
    test_opcode_table_and_value_size();
    test_value_facets_and_stable_attrs();
    test_decimal_specials_to_double();
    test_hybrid_utf8_cursor_cache();
    test_prot_read_xip_and_rxpa_and_oom();
    test_sdr01_single_domain_and_2op_xtoy();
    if (g_failures != 0) {
        fprintf(stderr, "RXNANO_UNIT_FAILED (%d failures)\n", g_failures);
        return 1;
    }
    printf("RXNANO_UNIT_PASS (sizeof(nano_value)=%lu B, opcodes=%u, decimal=%s)\n",
           (unsigned long)sizeof(nano_value), (unsigned)RXNANO_MAX_OPCODES, RXNANO_DECIMAL_NAME);
    return 0;
}

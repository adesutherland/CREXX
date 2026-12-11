/* cREXX License (MIT). Private RXPA borrowing adapter for the common codec.
 * It sees resolved physical records only, never RXAS source or symbols. */
#include "crexxpa.h"
#include "rxbin_records_private.h"
#include <limits.h>

#ifndef DECL_ONLY
static int head_id(rxinteger value, uint32_t *out) {
    if (value < -1 || (uint64_t)value > UINT32_MAX) {
        if (value != -1) return 0;
    }
    *out = value == -1 ? RXBIN008_NONE : (uint32_t)value;
    return 1;
}

static void encode_records_mode(rxinteger _numargs, rxpa_attribute_value *_arg,
                                rxpa_attribute_value _return, rxpa_attribute_value _signal,
                                int advisory) {
    rxbin_resolved_module input;
    rxbin_byte_buffer output;
    const rxpa_native_payload_ops *ops = NULL;
    size_t reserved = 0u;
    rxinteger cap;
    int status = 1;
    const char *error = "RXBIN private codec expects twelve distinct typed arguments";

    memset(&input, 0, sizeof(input));
    rxbin_byte_buffer_init(&output);
    if (NUM_ARGS != 12 || !ARG9 || !ARG(10) || !ARG(11) ||
        ARG9 == ARG(10) || ARG9 == ARG(11) || ARG(10) == ARG(11)) goto done;
    input.name = GETNATIVEPAYLOAD(ARG0, &input.name_size, &ops, NULL);
    if (ops || !input.name || !input.name_size) goto done;
    --input.name_size; /* private binary span includes its checked final NUL */
    cap = GETINT(ARG8);
    if (!advisory && (cap < 1 || (uint64_t)cap > SIZE_MAX)) { status = 2; error = "RXBIN_LIMIT: byte cap is unavailable"; goto done; }
    /* The named advisory route uses the codec's existing addressable-size
     * boundary. ARG8 remains the B owner's signed policy threshold; its
     * original counter charges the actual reservation after this call. */
    input.output_limit = advisory ? SIZE_MAX : (size_t)cap;
    if (GETINT(ARG1) < 0 || GETINT(ARG1) > INT_MAX ||
        !head_id(GETINT(ARG2), &input.procedure_head) ||
        !head_id(GETINT(ARG3), &input.exposure_head) ||
        !head_id(GETINT(ARG4), &input.metadata_head)) goto done;
    input.globals = (int32_t)GETINT(ARG1);
    input.cells = GETNATIVEPAYLOAD(ARG5, &input.cells_size, &ops, NULL);
    if (ops) goto done;
    input.constants = GETNATIVEPAYLOAD(ARG6, &input.constants_size, &ops, NULL);
    if (ops) goto done;
    input.metadata = GETNATIVEPAYLOAD(ARG7, &input.metadata_size, &ops, NULL);
    if (ops) goto done;
    status = rxbin_encode_resolved_module(&input, &output, &reserved);
    error = status ? rxbin_last_error() : "";
done:
    /* A failed uncapped materialization may return SIZE_MAX as an unknown
     * reservation sentinel. Preserve its primary error, never cast that
     * sentinel into a signed ledger or publish partial output. */
    if (advisory && reserved > (size_t)INT64_MAX) {
        if (!status) { status = 2; error = "RXBIN_LIMIT: encoded reservation exceeds signed ledger range"; }
        reserved = 0u;
    }
    /* All synchronous input borrows have ended before either output changes.
     * The service supplies fresh, distinct output/error/usage receivers. */
    if (NUM_ARGS == 12 && ARG9 && ARG(10) && ARG(11) &&
        ARG9 != ARG(10) && ARG9 != ARG(11) && ARG(10) != ARG(11)) {
        if (SETNATIVEPAYLOAD(ARG9, status ? NULL : output.data,
                             status ? 0u : output.size, NULL, 0u)) {
            status = 2; error = "RXBIN_LIMIT: cannot own encoded binary output";
        }
        SETSTRING(ARG(10), error ? error : "RXBIN encoding failed");
        SETINT(ARG(11), (rxinteger)reserved);
    }
    rxbin_byte_buffer_free(&output);
    RETURNINT(status);
    RESETSIGNAL
}

/* Original-module admission shares the ordinary resolved codec owner. This
 * is not an assembler, optimizer, image writer or second metadata policy. */
static void validate_records_mode(rxinteger _numargs, rxpa_attribute_value *_arg,
                                  rxpa_attribute_value _return, rxpa_attribute_value _signal,
                                  int advisory) {
    rxbin_resolved_module input;
    const rxpa_native_payload_ops *ops = NULL;
    size_t reserved = 0u;
    rxinteger cap;
    int status = 1;
    const char *error = "RXBIN private validation expects eleven distinct typed arguments";
    memset(&input,0,sizeof(input));
    if (NUM_ARGS != 11 || !ARG9 || !ARG(10) || ARG9 == ARG(10)) goto done;
    input.name = GETNATIVEPAYLOAD(ARG0,&input.name_size,&ops,NULL);
    if (ops || !input.name || !input.name_size) goto done;
    --input.name_size;
    cap = GETINT(ARG8);
    if (!advisory && (cap < 1 || (uint64_t)cap > SIZE_MAX)) {
        status = 2; error = "RXBIN_LIMIT: byte cap is unavailable"; goto done;
    }
    /* The named advisory route uses the codec's existing addressable-size
     * boundary. ARG8 remains the B owner's signed policy threshold; its
     * original counter charges the actual reservation after this call. */
    input.output_limit = advisory ? SIZE_MAX : (size_t)cap;
    if (GETINT(ARG1) < 0 || GETINT(ARG1) > INT_MAX ||
        !head_id(GETINT(ARG2),&input.procedure_head) ||
        !head_id(GETINT(ARG3),&input.exposure_head) ||
        !head_id(GETINT(ARG4),&input.metadata_head)) goto done;
    input.globals = (int32_t)GETINT(ARG1);
    input.cells = GETNATIVEPAYLOAD(ARG5,&input.cells_size,&ops,NULL);
    if (ops) goto done;
    input.constants = GETNATIVEPAYLOAD(ARG6,&input.constants_size,&ops,NULL);
    if (ops) goto done;
    input.metadata = GETNATIVEPAYLOAD(ARG7,&input.metadata_size,&ops,NULL);
    if (ops) goto done;
    status = rxbin_validate_resolved_module(&input,&reserved);
    error = status ? rxbin_last_error() : "";
done:
    if (advisory && reserved > (size_t)INT64_MAX) {
        if (!status) { status = 2; error = "RXBIN_LIMIT: validation reservation exceeds signed ledger range"; }
        reserved = 0u;
    }
    /* Materialized owners have been released and all input borrows ended. */
    if (NUM_ARGS == 11 && ARG9 && ARG(10) && ARG9 != ARG(10)) {
        SETSTRING(ARG9,error ? error : "RXBIN validation failed");
        SETINT(ARG(10),(rxinteger)reserved);
    }
    RETURNINT(status);
    RESETSIGNAL
}

/* Existing strict exports retain their descriptors and behavior. All four
 * routes share the same synchronous resolved codec and ownership cleanup. */
PROCEDURE(encode_records) {
    encode_records_mode(_numargs, _arg, _return, _signal, 0);
}
PROCEDURE(encode_records_advisory) {
    encode_records_mode(_numargs, _arg, _return, _signal, 1);
}
PROCEDURE(validate_records) {
    validate_records_mode(_numargs, _arg, _return, _signal, 0);
}
PROCEDURE(validate_records_advisory) {
    validate_records_mode(_numargs, _arg, _return, _signal, 1);
}

/* Generic binary64 field encoding. The L grammar/binder owns admissible
 * literal syntax and promotions. This primitive accepts the established
 * strtod IEEE range behavior (including subnormal/underflow/overflow), unlike
 * the deliberately ERANGE-rejecting runtime numeric-key conversion. */
PROCEDURE(encode_f64) {
    const rxpa_native_payload_ops *ops = NULL;
    const unsigned char *text = NULL;
    unsigned char bytes[8];
    char *owned = NULL, *end = NULL;
    const char *error = "RXBIN scalar codec expects a complete numeric byte span";
    size_t length = 0u;
    double value;
    uint64_t bits;
    unsigned int i;
    int status = 1;
    if (NUM_ARGS != 3 || !ARG1 || !ARG2 || ARG1 == ARG2) goto done;
    text = GETNATIVEPAYLOAD(ARG0, &length, &ops, NULL);
    if (ops || !text || !length || length == SIZE_MAX || memchr(text, 0, length)) goto done;
    owned = malloc(length + 1u);
    if (!owned) { status = 2; error = "RXBIN_LIMIT: cannot own scalar conversion span"; goto done; }
    memcpy(owned, text, length); owned[length] = 0;
    value = strtod(owned, &end);
    if (end != owned + length) goto done;
    memcpy(&bits, &value, sizeof(bits));
    for (i = 0u; i < 8u; ++i) bytes[i] = (unsigned char)(bits >> (i * 8u));
    status = 0; error = "";
done:
    free(owned);
    if (NUM_ARGS == 3 && ARG1 && ARG2 && ARG1 != ARG2) {
        if (SETNATIVEPAYLOAD(ARG1, status ? NULL : bytes, status ? 0u : 8u, NULL, 0u)) {
            status = 2; error = "RXBIN_LIMIT: cannot own scalar binary output";
        }
        SETSTRING(ARG2, error);
    }
    RETURNINT(status);
    RESETSIGNAL
}
#endif

LOADFUNCS
    ADDPROC(encode_records, "llbincodec.encode", "b", ".int",
            "name=.binary,globals=.int,procedures=.int,exposures=.int,metadatahead=.int,cells=.binary,constants=.binary,metadata=.binary,bytes=.int,expose image=.binary,expose error=.string,expose reservedbytes=.int");
    ADDPROC(validate_records,"llbincodec.validate","b",".int",
            "name=.binary,globals=.int,procedures=.int,exposures=.int,metadatahead=.int,cells=.binary,constants=.binary,metadata=.binary,bytes=.int,expose error=.string,expose reservedbytes=.int");
    ADDPROC(encode_records_advisory, "llbincodec.encodeadvisory", "b", ".int",
            "name=.binary,globals=.int,procedures=.int,exposures=.int,metadatahead=.int,cells=.binary,constants=.binary,metadata=.binary,bytes=.int,expose image=.binary,expose error=.string,expose reservedbytes=.int");
    ADDPROC(validate_records_advisory,"llbincodec.validateadvisory","b",".int",
            "name=.binary,globals=.int,procedures=.int,exposures=.int,metadatahead=.int,cells=.binary,constants=.binary,metadata=.binary,bytes=.int,expose error=.string,expose reservedbytes=.int");
    ADDPROC(encode_f64, "llbincodec.f64", "b", ".int",
            "text=.binary,expose bits=.binary,expose error=.string");
ENDLOADFUNCS

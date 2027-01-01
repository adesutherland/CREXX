/*
 * cREXX License (MIT)
 *
 * Copyright (c) 2026 the cREXX contributors
 *
 * Permission is hereby granted, free of charge, to any person obtaining a copy
 * of this software and associated documentation files (the "Software"), to deal
 * in the Software without restriction, including without limitation the rights
 * to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
 * copies of the Software, and to permit persons to whom the Software is
 * furnished to do so, subject to the following conditions:
 *
 * The above copyright notice and this permission notice shall be included in all
 * copies or substantial portions of the Software.
 *
 * THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
 * IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
 * FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
 * AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
 * LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
 * OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE
 * SOFTWARE.
 */

/* String RXAS handler definitions; body text is compiled by RXVM_HANDLER. */
RXVM_HANDLER(INOT_REG_INT, VM_ADVANCE(2);
            DEBUG("TRACE - INOT R%d,R%d\n", (int)REG_IDX(1), (int)op2I);
            REG_RETURN_INT(~op2I)
            DISPATCH;

/* ------------------------------------------------------------------------------------
 *  SAY_INT  Say op1                                                    pej 10 Apr 2021
 *  -----------------------------------------------------------------------------------
 */

)

RXVM_HANDLER(SAY_INT, VM_ADVANCE(1);
            DEBUG("TRACE - SAY %d\n", (int)op1I);
            rxvm_mprintf("%" RXINTEGER_PRI "\n", op1I);
            DISPATCH;

/* ------------------------------------------------------------------------------------
 *  SAY_CHAR  Say op1                                                   pej 10 Apr 2021
 *  -----------------------------------------------------------------------------------
 */

)

RXVM_HANDLER(SAY_CHAR, VM_ADVANCE(1);
            DEBUG("TRACE - SAY \'%c\'\n", (pc + (1))->cconst);
            rxvm_mprintf("%c\n", (pc + (1))->cconst);
            DISPATCH;

/* ------------------------------------------------------------------------------------
 *  SAY_FLOAT  Say op1                                                  pej 10 Apr 2021
 *  -----------------------------------------------------------------------------------
 */

)

RXVM_HANDLER(SAY_FLOAT, VM_ADVANCE(1);
            DEBUG("TRACE - SAY %.15g\n", op1F);
            rxvm_mprintf("%.15g\n", op1F);
            DISPATCH;

/* ------------------------------------------------------------------------------------
 *  LOAD_REG_FLOAT  Load op1 with op2                                   pej 10 Apr 2021
 *  -----------------------------------------------------------------------------------
 */

)

RXVM_HANDLER(LOAD_REG_FLOAT, VM_ADVANCE(2);
            DEBUG("TRACE - LOAD R%d,%.15g\n",(int)REG_IDX(1),op2F);
            REG_RETURN_FLOAT(op2F)
            DISPATCH;

/* ------------------------------------------------------------------------------------
 *  FADD_REG_REG_REG  Float Add (op1=op2+op3)                           pej 12 Apr 2021
 *  -----------------------------------------------------------------------------------
 */

)

RXVM_HANDLER(FADD_REG_REG_REG, VM_ADVANCE(3);
            DEBUG("TRACE - FADD R%d,R%d,R%d\n", (int)REG_IDX(1), (int)REG_IDX(2), (int)REG_IDX(3));
            REG_RETURN_FLOAT(op2RF + op3RF)
            DISPATCH;

/* ------------------------------------------------------------------------------------
 *  FSUB_REG_REG_REG  Float Sub (op1=op2-op3)                           pej 12 Apr 2021
 *  -----------------------------------------------------------------------------------
 */


)

RXVM_HANDLER(FSUB_REG_REG_REG, VM_ADVANCE(3);
            DEBUG("TRACE - FSUB R%d,R%d,R%d\n", (int)REG_IDX(1), (int)REG_IDX(2), (int)REG_IDX(3));
            REG_RETURN_FLOAT(op2RF - op3RF)
            DISPATCH;

/* ------------------------------------------------------------------------------------
 *  FDIV_REG_REG_REG  Float Div (op1=op2/op3)                           pej 12 Apr 2021
 *  -----------------------------------------------------------------------------------
 */

)

RXVM_HANDLER(FDIV_REG_REG_REG, VM_ADVANCE(3);
            DEBUG("TRACE - FDIV R%d,R%d,R%d\n", (int)REG_IDX(1), (int)REG_IDX(2), (int)REG_IDX(3));
            REG_RETURN_FLOAT(op2RF / op3RF)
            DISPATCH;

/* ------------------------------------------------------------------------------------
 *  FIDIV_REG_REG_REG  Integer Div for Float (op1=op2/op3)
 *  -----------------------------------------------------------------------------------
 */

)

RXVM_HANDLER(FIDIV_REG_REG_REG, VM_ADVANCE(3);
            DEBUG("TRACE - FIDIV R%d,R%d,R%d\n", (int)REG_IDX(1), (int)REG_IDX(2), (int)REG_IDX(3));
            REG_RETURN_FLOAT(trunc(op2RF / op3RF))
            DISPATCH;

/* ------------------------------------------------------------------------------------
 *  FMULT_REG_REG_REG  Float Mult (op1=op2/op3)                         pej 12 Apr 2021
 *  -----------------------------------------------------------------------------------
 */

)

RXVM_HANDLER(FMULT_REG_REG_REG, VM_ADVANCE(3);
            DEBUG("TRACE - FMULT R%d,R%d,R%d\n", (int)REG_IDX(1), (int)REG_IDX(2), (int)REG_IDX(3));
            REG_RETURN_FLOAT(op2RF * op3RF)
            DISPATCH;

/* ------------------------------------------------------------------------------------
 *  FADD_REG_REG_FLOAT  Float Add (op1=op2+op3)                          pej 12 Apr 2021
 *  -----------------------------------------------------------------------------------
 */

)

RXVM_HANDLER(FADD_REG_REG_FLOAT, VM_ADVANCE(3);
            DEBUG("TRACE - FADD R%d,R%d,%.15g\n", (int)REG_IDX(1), (int)REG_IDX(2), op3F);
            REG_RETURN_FLOAT(op2RF + op3F)
            DISPATCH;

/* ------------------------------------------------------------------------------------
 *  FSUB_REG_REG_FLOAT  Float Sub (op1=op2-op3)                         pej 12 Apr 2021
 *  -----------------------------------------------------------------------------------
 */

)

RXVM_HANDLER(FSUB_REG_REG_FLOAT, VM_ADVANCE(3);
            DEBUG("TRACE - FSUB R%d,R%d,%.15g\n", (int)REG_IDX(1), (int)REG_IDX(2), op3F);
            REG_RETURN_FLOAT(op2RF - op3F)
            DISPATCH;

/* ------------------------------------------------------------------------------------
 *  FDIV_REG_REG_FLOAT  Float Div (op1=op2/op3)                         pej 12 Apr 2021
 *  -----------------------------------------------------------------------------------
 */

)

RXVM_HANDLER(FDIV_REG_REG_FLOAT, VM_ADVANCE(3);
            DEBUG("TRACE - FDIV R%d,R%d,%.15g\n", (int)REG_IDX(1), (int)REG_IDX(2), op3F);
            REG_RETURN_FLOAT(op2RF / op3F)
            DISPATCH;

/* ------------------------------------------------------------------------------------
 *  FIDIV_REG_REG_FLOAT  Integer Div for Float(op1=op2/op3)
 *  -----------------------------------------------------------------------------------
 */

)

RXVM_HANDLER(FIDIV_REG_REG_FLOAT, VM_ADVANCE(3);
            DEBUG("TRACE - FIDIV R%d,R%d,%.15g\n", (int)REG_IDX(1), (int)REG_IDX(2), op3F);
            REG_RETURN_FLOAT(trunc(op2RF / op3F))
            DISPATCH;

/* ------------------------------------------------------------------------------------
 *  FMULT_REG_REG_FLOAT  Float Mult (op1=op2/op3)                       pej 12 Apr 2021
 *  -----------------------------------------------------------------------------------
 */

)

RXVM_HANDLER(FMULT_REG_REG_FLOAT, VM_ADVANCE(3);
            DEBUG("TRACE - FMULT R%d,R%d,%.15g\n", (int)REG_IDX(1), (int)REG_IDX(2), op3F);
            REG_RETURN_FLOAT(op2RF * op3F)
            DISPATCH;

/* ------------------------------------------------------------------------------------
 *  FSUB_REG_FLOAT_REG  Float Sub (op1=op2-op3)                         pej 12 Apr 2021
 *  -----------------------------------------------------------------------------------
 */

)

RXVM_HANDLER(FSUB_REG_FLOAT_REG, VM_ADVANCE(3);
        DEBUG("TRACE - FSUB R%d,%.15g,R%d\n", (int)REG_IDX(1), op2F, (int)REG_IDX(3));
            REG_RETURN_FLOAT(op2F - op3RF)
            DISPATCH;

/* ------------------------------------------------------------------------------------
 *  FDIV_REG_FLOAT_REG  Float Div (op1=op2/op3)                           pej 12 Apr 2021
 *  -----------------------------------------------------------------------------------
 */

)

RXVM_HANDLER(FDIV_REG_FLOAT_REG, VM_ADVANCE(3);
        DEBUG("TRACE - FDIV R%d,%.15g,R%d\n", (int)REG_IDX(1), op2F, (int)REG_IDX(3));
            REG_RETURN_FLOAT(op2F / op3RF)
            DISPATCH;

/* ------------------------------------------------------------------------------------
 *  FIDIV_REG_FLOAT_REG  Integer Div for Float (op1=op2/op3)                           pej 12 Apr 2021
 *  -----------------------------------------------------------------------------------
 */

)

RXVM_HANDLER(FIDIV_REG_FLOAT_REG, VM_ADVANCE(3);
        DEBUG("TRACE - FIDIV R%d,%.15g,R%d\n", (int)REG_IDX(1), op2F, (int)REG_IDX(3));
        REG_RETURN_FLOAT(trunc(op2F / op3RF))
        DISPATCH;

/* ------------------------------------------------------------------------------------
 *  FPOW_REG_REG_FLOAT  op1=op2**op3 Float operationn                   pej 3 March 2022
 *  -----------------------------------------------------------------------------------
 */

)

RXVM_HANDLER(FPOW_REG_REG_FLOAT, VM_ADVANCE(3);
    DEBUG("TRACE - DIVF R%d,R%d,%.15g\n", (int)REG_IDX(1), (int)REG_IDX(2), op3F);
    {
        REG_RETURN_FLOAT(pow(op2RF,op3F))
    }
    DISPATCH;
/* ------------------------------------------------------------------------------------
 *  FPOW_REG_FLOAT_REG  op1=op2**op3 Float operation
 *  -----------------------------------------------------------------------------------
 */

)

RXVM_HANDLER(FPOW_REG_FLOAT_REG, VM_ADVANCE(3);
    DEBUG("TRACE - DIVF R%d,%.15g,R%d\n", (int)REG_IDX(1), op2F, (int)REG_IDX(3));
    {
        REG_RETURN_FLOAT(pow(op2F,op3RF))
    }
    DISPATCH;
/* ------------------------------------------------------------------------------------
 *  FPOW_REG_REG_REG  op1=op2**op3 Float operation                     pej 3 March 2021
 *  -----------------------------------------------------------------------------------
 */

)

RXVM_HANDLER(FPOW_REG_REG_REG, VM_ADVANCE(3);
    {
        DEBUG("TRACE - FPOW R%d,R%d,R%d\n", (int) REG_IDX(1), (int) REG_IDX(2),
              (int) REG_IDX(3));
        REG_RETURN_FLOAT(pow(op2RF,op3RF))
    }
    DISPATCH;

/* ------------------------------------------------------------------------------------
 *  IPOW_REG_REG_REG  op1=op2**op2w Integer operation
 *  -----------------------------------------------------------------------------------
 */

)

RXVM_HANDLER(IPOW_REG_REG_REG, VM_ADVANCE(3);
        DEBUG("TRACE - IPOW R%d,R%d,R%d\n", (int) REG_IDX(1), (int) REG_IDX(2), (int) REG_IDX(3));
        {
            rxinteger exp_v = rxvm_get_int(op3R);
            rxinteger result = 0;
            int ok = rxinteger_checked_pow(rxvm_get_int(op2R), exp_v, &result);
            if (ok || exp_v < 0) set_int(op1R, result);
            if (!ok) SET_SIGNAL(RXSIGNAL_OVERFLOW_UNDERFLOW);
        }
        DISPATCH;

/* ------------------------------------------------------------------------------------
 *  IPOW_REG_REG_INT  op1=op2**op2w Integer operationn
 *  -----------------------------------------------------------------------------------
 */

)

RXVM_HANDLER(IPOW_REG_REG_INT, VM_ADVANCE(3);
        DEBUG("TRACE - IPOW R%d,R%d,%d\n", (int)REG_IDX(1), (int)REG_IDX(2), (int)op3I);
        {
            rxinteger exp_v = op3I;
            rxinteger result = 0;
            int ok = rxinteger_checked_pow(rxvm_get_int(op2R), exp_v, &result);
            if (ok || exp_v < 0) set_int(op1R, result);
            if (!ok) SET_SIGNAL(RXSIGNAL_OVERFLOW_UNDERFLOW);
        }
        DISPATCH;

/* ------------------------------------------------------------------------------------
 *  IPOW_REG_INT_REG  op1=op2**op2w Integer operationn
 *  -----------------------------------------------------------------------------------
 */

)

RXVM_HANDLER(IPOW_REG_INT_REG, VM_ADVANCE(3);
        DEBUG("TRACE - IPOW R%d,%d,R%d\n", (int)REG_IDX(1), (int)op2I, (int)REG_IDX(3));
        {
            rxinteger exp_v = rxvm_get_int(op3R);
            rxinteger result = 0;
            int ok = rxinteger_checked_pow(op2I, exp_v, &result);
            if (ok || exp_v < 0) set_int(op1R, result);
            if (!ok) SET_SIGNAL(RXSIGNAL_OVERFLOW_UNDERFLOW);
        }
        DISPATCH;

/* ------------------------------------------------------------------------------------
 *  LINKARG_REG_REG_INT  Link args[op2+op3] to op1
 *  -----------------------------------------------------------------------------------
 */

)

RXVM_HANDLER(LINKARG_REG_REG_INT, VM_ADVANCE(3);
            DEBUG("TRACE - LINKARG R%d,R%d,%d\n", (int)REG_IDX(1), (int)REG_IDX(2), (int)op3I);
            {
                rxinteger idx;
                size_t base_offset;
                if (!rxinteger_checked_add(op2RI, op3I, &idx) ||
                    idx < 0 || idx > current_frame->number_args) {
                    RXVM_SIGNAL_INSTRUCTION_ERROR(RXSIGNAL_OUT_OF_RANGE,
                                                  "Argument index out of range");
                }
                base_offset = (size_t)current_frame->procedure->locals +
                        (current_frame->procedure->binarySpace
                                 ? (size_t)current_frame->procedure->binarySpace->globals
                                 : 0u);
                op1R = current_locals[base_offset + (size_t)idx];
            }
            DISPATCH;

/* ------------------------------------------------------------------------------------
 *  LINKARG_REG_INT  Link args[op2] to op1
 *  -----------------------------------------------------------------------------------
 */

)

RXVM_HANDLER(LINKARG_REG_INT, VM_ADVANCE(2);
            DEBUG("TRACE - LINKARG R%d,%d\n", (int)REG_IDX(1), (int)op2I);
            {
                size_t base_offset;
                if (op2I < 0 || op2I > current_frame->number_args) {
                    RXVM_SIGNAL_INSTRUCTION_ERROR(RXSIGNAL_OUT_OF_RANGE,
                                                  "Argument index out of range");
                }
                base_offset = (size_t)current_frame->procedure->locals +
                        (current_frame->procedure->binarySpace
                                 ? (size_t)current_frame->procedure->binarySpace->globals
                                 : 0u);
                op1R = current_locals[base_offset + (size_t)op2I];
            }
            DISPATCH;

/* ------------------------------------------------------------------------------------
 *  FFORMAT_REG_REG_REG  Set string from float use format string   pej 3. November 2021
 *  DEPRECATED - use FEXTR_REG_REG_REG
 *  -----------------------------------------------------------------------------------
 */

)

RXVM_HANDLER(FEXTR_REG_REG_REG, VM_ADVANCE(3);
            DEBUG("TRACE - FEXTR R%d,R%d,R%d\n", (int)REG_IDX(1), (int)REG_IDX(2), (int)REG_IDX(3));
            extract_double_decimal(&(current_frame->num_context), op1R, op2R, rxvm_get_float(op3R));
            DISPATCH;

/* ------------------------------------------------------------------------------------
 *  STRLOWER_REG_REG  translate string into lower case string              pej 23.10.21
 *  -----------------------------------------------------------------------------------
 */
// TODO: what to do if there is a length change of chars during translation

)

RXVM_HANDLER(STRLOWER_REG_REG, VM_ADVANCE(2);
            DEBUG("TRACE - STRLOWER R%zu,R%zu\n", REG_IDX(1), REG_IDX(2));
            {
                set_value_string(op1R, op2R);
                rxvm_string_ensure_writable(op1R);
                clear_string_normalization_certificates(op1R);
                RXVM_BYTE_ONLY(
                size_t i;
                size_t slen = rxvm_str_len(op1R);
                char *buf = rxvm_mutable_str_ptr(op1R);
                for (i = 0; i < slen; ++i) {
                    buf[i] = (char)tolower((unsigned char)buf[i]);
                }
                )
                RXVM_UTF8_ONLY(
                char *current;
                char *next;
                char *end;
                utf8_int32_t codepoint;
                utf8_int32_t mapped;
                REQUIRE_VALID_UTF8_REGISTER(op1R);
                current = rxvm_mutable_str_ptr(op1R);
                end = current + rxvm_str_len(op1R);
                while (current < end) {
                    next = utf8codepoint(current, &codepoint);
                    mapped = utf8lwrcodepoint(codepoint);
                    if (mapped != codepoint) {
                        /* The deliberately limited simple-case table preserves
                         * UTF-8 width, so the transform is allocation-free. */
                        utf8catcodepoint(current, mapped, (size_t)(next - current));
                    }
                    current = next;
                }
                if (rxvm_str_chars(op1R) == rxvm_str_len(op1R))
                    mark_ascii_string_valid_count(op1R);
                )
            }
            DISPATCH;

/* ------------------------------------------------------------------------------------
 *  STRUPPER_REG_REG  translate string into upper case string              pej 23.10.21
 *  -----------------------------------------------------------------------------------
 */
// TODO: what to do if there is a length change of chars during translation

)

RXVM_HANDLER(STRUPPER_REG_REG, VM_ADVANCE(2);
            DEBUG("TRACE - STRUPPER R%zu,R%zu\n", REG_IDX(1), REG_IDX(2));
            {
                set_value_string(op1R, op2R);
                rxvm_string_ensure_writable(op1R);
                clear_string_normalization_certificates(op1R);
                RXVM_BYTE_ONLY(
                size_t i;
                size_t slen = rxvm_str_len(op1R);
                char *buf = rxvm_mutable_str_ptr(op1R);
                for (i = 0; i < slen; ++i) {
                    buf[i] = (char)toupper((unsigned char)buf[i]);
                }
                )
                RXVM_UTF8_ONLY(
                char *current;
                char *next;
                char *end;
                utf8_int32_t codepoint;
                utf8_int32_t mapped;
                REQUIRE_VALID_UTF8_REGISTER(op1R);
                current = rxvm_mutable_str_ptr(op1R);
                end = current + rxvm_str_len(op1R);
                while (current < end) {
                    next = utf8codepoint(current, &codepoint);
                    mapped = utf8uprcodepoint(codepoint);
                    if (mapped != codepoint) {
                        /* See STRLOWER: simple mappings retain encoded width. */
                        utf8catcodepoint(current, mapped, (size_t)(next - current));
                    }
                    current = next;
                }
                if (rxvm_str_chars(op1R) == rxvm_str_len(op1R))
                    mark_ascii_string_valid_count(op1R);
                )
            }
            DISPATCH;

/* ------------------------------------------------------------------------------------
 *  STRCHAR_REG_REG_REG  String to Int op1 = op2[op3]                   pej 12 Apr 2021
 *  -----------------------------------------------------------------------------------
 */

)

RXVM_HANDLER(STRCHAR_REG_REG_REG, VM_ADVANCE(3);
            DEBUG("TRACE - STRCHAR R%d,R%d,R%d\n", (int)REG_IDX(1), (int)REG_IDX(2), (int)REG_IDX(3));
            {
                RXVM_UTF8_ONLY(
                rxinteger idx = op3RI;
                REQUIRE_VALID_UTF8_REGISTER(op2R);
                if (idx < 0 || (size_t)idx >= rxvm_str_chars(op2R)) {
                    SET_SIGNAL(RXSIGNAL_OUT_OF_RANGE);
                }
                else {
                    REG_RETURN_INT(string_get_codepoint_at(op2R, (size_t)idx))
                }
                )
                RXVM_BYTE_ONLY(
                rxinteger idx = op3RI;
                if (idx < 0 || (size_t)idx >= rxvm_str_len(op2R)) {
                    SET_SIGNAL(RXSIGNAL_OUT_OF_RANGE);
                }
                else {
                    REG_RETURN_INT((unsigned char)rxvm_str_ptr(op2R)[idx])
                }
                )
            }
            DISPATCH;
// Lazy Peter approach

)
#define setCodePointETC()       \
   {start = (char *)rxvm_str_ptr(op2R) + string_seek_char_byte_pos(op2R, (size_t)idx); \
    end = utf8codepoint(start, &ch); \
    bytelen = (int)(end - start);}
#define split2hex(chr,into)           \
    {char *outp__ = rxvm_mutable_str_ptr(op1R); \
     outp__[into] = hexconst[(chr>> 4) & 0xF];   \
     outp__[into+1] = hexconst[chr & 0xF]  ; \
     outp__[into+2] = '\0';  }

/* ------------------------------------------------------------------------------------
 *  HEXCHAR_REG_REG_REG  op1 = hex(op2[op3])                       pej 04 November 2021
 *  -----------------------------------------------------------------------------------
 */

RXVM_HANDLER(HEXCHAR_REG_REG_REG, VM_ADVANCE(3);
            DEBUG("TRACE - HEXCHAR R%d,R%d,R%d\n", (int) REG_IDX(1), (int) REG_IDX(2), (int) REG_IDX(3));
            {
                static const char hexconst[] = "0123456789ABCDEF";
                int ch = 0, i, bytelen = 1;
                unsigned char bytebuf[4] = {0, 0, 0, 0};
                rxinteger idx = rxvm_get_int(op3R);
                rxinteger len;
                int mode = 0;

                if (rxvm_str_len(op1R) >= 5) {
                    const char *mptr = rxvm_str_ptr(op1R);
                    size_t mlen = rxvm_str_len(op1R);
                    size_t mi;
                    for (mi = 0; mi + 5 <= mlen; ++mi) {
                        if (memcmp(mptr + mi, "UTFV1", 5) == 0) { mode = 1; break; }
                        if (memcmp(mptr + mi, "UTFV2", 5) == 0) { mode = 2; break; }
                    }
                }

                RXVM_UTF8_ONLY(
                REQUIRE_VALID_UTF8_REGISTER(op2R);
                )
                GETSTRLEN(len, op2R)
                if (idx < 0 || idx >= len) {
                    RXVM_SIGNAL_INSTRUCTION_ERROR(RXSIGNAL_OUT_OF_RANGE,
                                                  "HEXCHAR character index out of range");
                }

                char *start = NULL, *end = NULL;
                if (mode == 1) goto hexm2;
                if (mode == 2) goto hexm3;

                RXVM_UTF8_ONLY(
                setCodePointETC()   //calculate Codepoint/length, etc. in a macro, character is in ch
                )
                RXVM_BYTE_ONLY(
                ch = (unsigned char)rxvm_str_ptr(op2R)[(size_t)idx];
                )
                prep_string_buffer(op1R, 3);
                split2hex(ch, 0)                    // split the character into their 2 byte hex presentation
                finish_ascii_string_write(op1R, 2); // hex length is 2
                goto hexdispatch;
   /* ----- create full UTF8 code -------------- */
                hexm2:
                RXVM_UTF8_ONLY(
                setCodePointETC()   //calculate Codepoint/length, etc. in a macro, character is in ch
                for (i = 0; i < bytelen && i < 4; ++i) {
                    bytebuf[i] = (unsigned char) start[i];
                }
                )
                RXVM_BYTE_ONLY(
                bytebuf[0] = (unsigned char)rxvm_str_ptr(op2R)[(size_t)idx];
                )
                prep_string_buffer(op1R, 9);
                for (i = 0; i < 4; ++i) {
                    unsigned char b = bytebuf[i];
                    split2hex(b, i*2)                     // split the character into their 2 byte hex presentation
                }
                finish_ascii_string_write(op1R, 8);
                goto hexdispatch;
    /* ----- add UTF8 code depending on length -------------- */
            hexm3:
                RXVM_UTF8_ONLY(
                setCodePointETC()   //calculate Codepoint/length, etc. in a macro
                for (i = 0; i < bytelen && i < 4; ++i) {
                    bytebuf[i] = (unsigned char) start[i];
                }
                )
                RXVM_BYTE_ONLY(
                bytebuf[0] = (unsigned char)rxvm_str_ptr(op2R)[(size_t)idx];
                bytelen = 1;
                )
                prep_string_buffer(op1R, bytelen * 2 + 1);
                for (i = 0; i < bytelen && i < 4; ++i) {
                    unsigned char b = bytebuf[i];
                    split2hex(b, i * 2)                     // split the character into their 2 byte hex presentation
                }
                finish_ascii_string_write(op1R, (size_t)bytelen * 2);
            }
        hexdispatch:
        DISPATCH;

/* ------------------------------------------------------------------------------------
 *  POSCHAR_REG_REG_REG  op1 position of op3 in op2                pej 05 November 2021
 *  -----------------------------------------------------------------------------------
 */

)

RXVM_HANDLER(POSCHAR_REG_REG_REG, VM_ADVANCE(3);
            DEBUG("TRACE - POSCHAR R%d,R%d,R%d\n", (int)REG_IDX(1), (int)REG_IDX(2), (int)REG_IDX(3));
            {
                rxinteger result = -1, i;
                rxinteger target_ch = op3RI;
                int ch;

                REQUIRE_VALID_UTF8_REGISTER(op2R);
                RXVM_UTF8_ONLY(
                if (__builtin_expect(rxvm_str_chars(op2R) == rxvm_str_len(op2R), 1)) {
                    if (target_ch >= 0 && target_ch <= 127) {
                        const char *base_p = rxvm_str_ptr(op2R);
                        const char *hit_p = (const char *)memchr(base_p, (int)target_ch, rxvm_str_len(op2R));
                        if (hit_p) result = (rxinteger)(hit_p - base_p);
                    }
                } else {
                    for (i = 0; i < (rxinteger)rxvm_str_chars(op2R); i++) {
                        ch = string_get_codepoint_at(op2R, (size_t)i);
                        if (ch == target_ch) {
                            result = i;
                            break;
                        }
                    }
                }
                )
                RXVM_BYTE_ONLY(
                for (i = 0; i < (rxinteger)rxvm_str_len(op2R); i++) {
                    ch = rxvm_str_ptr(op2R)[i];
                    if (ch == target_ch) {
                        result = i;
                        break;
                    }
                }
                )
                REG_RETURN_INT(result)
            }
            DISPATCH;

/* ------------------------------------------------------------------------------------
 *  BGT_ID_REG_REG  if op2>op3 goto op1                           pej 13 September 2021
 *  -----------------------------------------------------------------------------------
 */

)

RXVM_HANDLER(BGT_ID_REG_REG, VM_ADVANCE(3);
            DEBUG("TRACE - BGT R%d,R%d,R%d\n", (int)REG_IDX(1), (int)REG_IDX(2), (int)REG_IDX(3));
            if (rxvm_get_int(current_locals[REG_IDX(2)]) > rxvm_get_int(current_locals[REG_IDX(3)])) {
                VM_SELECT_INDEX(REG_IDX(1), RXVM_TRANSITION_BRANCH);

            }
        DISPATCH;

/* ------------------------------------------------------------------------------------
 *  BGT_ID_REG_INT  if op2>op3 goto op1                           pej 13 September 2021
 *  -----------------------------------------------------------------------------------
 */

)

RXVM_HANDLER(BGT_ID_REG_INT, VM_ADVANCE(3);
            DEBUG("TRACE - BGT 0x%x,R%d,R%d\n", (int)REG_IDX(1), (int)REG_IDX(2), (int)REG_IDX(3));
            if (rxvm_get_int(current_locals[REG_IDX(2)]) > op3I) {
               VM_SELECT_INDEX(REG_IDX(1), RXVM_TRANSITION_BRANCH);

            }
        DISPATCH;
/* ------------------------------------------------------------------------------------
 *  BGE_ID_REG_REG  if op2>=op3 goto op1                          pej 13 September 2021
 *  -----------------------------------------------------------------------------------
 */

)

RXVM_HANDLER(BGE_ID_REG_REG, VM_ADVANCE(3);
       DEBUG("TRACE - BGE 0x%x,R%d,R%d\n", (int)REG_IDX(1), (int)REG_IDX(2), (int)REG_IDX(3));
       if (rxvm_get_int(current_locals[REG_IDX(2)]) >= rxvm_get_int(current_locals[REG_IDX(3)])) {
          VM_SELECT_INDEX(REG_IDX(1), RXVM_TRANSITION_BRANCH);

       }
    DISPATCH;

/* ------------------------------------------------------------------------------------
 *  BGE_ID_REG_INT  if op2>=op3 goto op1                         pej 13 September 2021
 *  -----------------------------------------------------------------------------------
 */

)

RXVM_HANDLER(BGE_ID_REG_INT, VM_ADVANCE(3);
        DEBUG("TRACE - BGE 0x%x,R%d,R%d\n", (int)REG_IDX(1), (int)REG_IDX(2), (int)REG_IDX(3));
        if (rxvm_get_int(current_locals[REG_IDX(2)]) >= op3I) {
            VM_SELECT_INDEX(REG_IDX(1), RXVM_TRANSITION_BRANCH);

        }
    DISPATCH;
/* ------------------------------------------------------------------------------------
 *  BLT_ID_REG_REG  if op2<op3 goto op1                           pej 13 September 2021
 *  -----------------------------------------------------------------------------------
 */

)

RXVM_HANDLER(BLT_ID_REG_REG, VM_ADVANCE(3);
        DEBUG("TRACE - BLT 0x%x,R%d,R%d\n", (int)REG_IDX(1), (int)REG_IDX(2), (int)REG_IDX(3));
        if (rxvm_get_int(current_locals[REG_IDX(2)]) < rxvm_get_int(current_locals[REG_IDX(3)])) {
            VM_SELECT_INDEX(REG_IDX(1), RXVM_TRANSITION_BRANCH);

        }
    DISPATCH;
/* ------------------------------------------------------------------------------------
 *  BLT_ID_REG_INT  if op2<op3 goto op1                           pej 13 September 2021
 *  -----------------------------------------------------------------------------------
 */

)

RXVM_HANDLER(BLT_ID_REG_INT, VM_ADVANCE(3);
        DEBUG("TRACE - BGT 0x%x,R%d,R%d\n", (int)REG_IDX(1), (int)REG_IDX(2), (int)REG_IDX(3));
        if (rxvm_get_int(current_locals[REG_IDX(2)]) < op3I) {
            VM_SELECT_INDEX(REG_IDX(1), RXVM_TRANSITION_BRANCH);

        }
    DISPATCH;
/* ------------------------------------------------------------------------------------
 *  BLE_ID_REG_REG  if op2<=op3 goto op1                          pej 13 September 2021
 *  -----------------------------------------------------------------------------------
 */

)

RXVM_HANDLER(BLE_ID_REG_REG, VM_ADVANCE(3);
        DEBUG("TRACE - BGE 0x%x,R%d,R%d\n", (int)REG_IDX(1), (int)REG_IDX(2), (int)REG_IDX(3));
        if (rxvm_get_int(current_locals[REG_IDX(2)]) <= rxvm_get_int(current_locals[REG_IDX(3)])) {
            VM_SELECT_INDEX(REG_IDX(1), RXVM_TRANSITION_BRANCH);

        }
    DISPATCH;
/* ------------------------------------------------------------------------------------
 *  BLE_ID_REG_INT  if op2<=op3 goto op1                          pej 13 September 2021
 *  -----------------------------------------------------------------------------------
 */

)

RXVM_HANDLER(BLE_ID_REG_INT, VM_ADVANCE(3);
        DEBUG("TRACE - BGE 0x%x,R%d,R%d\n", (int)REG_IDX(1), (int)REG_IDX(2), (int)REG_IDX(3));
        if (rxvm_get_int(current_locals[REG_IDX(2)]) <= op3I) {
            VM_SELECT_INDEX(REG_IDX(1), RXVM_TRANSITION_BRANCH);

        }
    DISPATCH;
/* ------------------------------------------------------------------------------------
 *  BNE_ID_REG_INT  if op2!=op3 goto op1                          pej 14 September 2021
 *  -----------------------------------------------------------------------------------
 */

)

RXVM_HANDLER(BNE_ID_REG_REG, VM_ADVANCE(3);
        DEBUG("TRACE - BGE 0x%x,R%d,R%d\n", (int)REG_IDX(1), (int)REG_IDX(2), (int)REG_IDX(3));
        if (rxvm_get_int(current_locals[REG_IDX(2)]) != rxvm_get_int(current_locals[REG_IDX(3)])) {
            VM_SELECT_INDEX(REG_IDX(1), RXVM_TRANSITION_BRANCH);

        }
    DISPATCH;

/* ------------------------------------------------------------------------------------
 *  BNE_ID_REG_INT  if op2!=op3 goto op1                          pej 14 September 2021
 *  -----------------------------------------------------------------------------------
 */

)

RXVM_HANDLER(BNE_ID_REG_INT, VM_ADVANCE(3);
        DEBUG("TRACE - BGE 0x%x,R%d,R%d\n", (int)REG_IDX(1), (int)REG_IDX(2), (int)REG_IDX(3));
        if (rxvm_get_int(current_locals[REG_IDX(2)]) != op3I) {
            VM_SELECT_INDEX(REG_IDX(1), RXVM_TRANSITION_BRANCH);

        }
    DISPATCH;
/* ------------------------------------------------------------------------------------
 *  BEQ_ID_REG_INT  if op2=op3 goto op1                           pej 14 September 2021
 *  -----------------------------------------------------------------------------------
 */

)

RXVM_HANDLER(BEQ_ID_REG_REG, VM_ADVANCE(3);
        DEBUG("TRACE - BGE 0x%x,R%d,R%d\n", (int)REG_IDX(1), (int)REG_IDX(2), (int)REG_IDX(3));
        if (rxvm_get_int(current_locals[REG_IDX(2)]) == rxvm_get_int(current_locals[REG_IDX(3)])) {
            VM_SELECT_INDEX(REG_IDX(1), RXVM_TRANSITION_BRANCH);

        }
    DISPATCH;
/* ------------------------------------------------------------------------------------
 *  BEQ_ID_REG_INT  if op2=op3 goto op1                           pej 14 September 2021
 *  -----------------------------------------------------------------------------------
 */

)

RXVM_HANDLER(BEQ_ID_REG_INT, VM_ADVANCE(3);
        DEBUG("TRACE - BGE 0x%x,R%d,%d\n", (unsigned int)REG_IDX(1), (int)REG_IDX(2), (int)op3I);
        if (rxvm_get_int(current_locals[REG_IDX(2)]) == op3I) {
            VM_SELECT_INDEX(REG_IDX(1), RXVM_TRANSITION_BRANCH);

        }
    DISPATCH;
 /* ------------------------------------------------------------------------------------
 *  BCT_REG_ID  dec op2; if op2>0 goto op1                           pej 26 August 2021
 *  -----------------------------------------------------------------------------------
 */

)

RXVM_HANDLER(BCT_ID_REG, VM_ADVANCE(2);
            DEBUG("TRACE - BCT R%d,R%d\n", (int)REG_IDX(1), (int)REG_IDX(2));
            {
                rxinteger counter;
                int ok = rxinteger_checked_sub(op2RI, 1, &counter);
                set_int(op2R, counter);
                if (!ok) {
                    SET_SIGNAL(RXSIGNAL_OVERFLOW_UNDERFLOW);
                }
                else if (counter > 0) {
                    VM_SELECT_INDEX(REG_IDX(1), RXVM_TRANSITION_BRANCH);
                }
            }
        DISPATCH;
/* ------------------------------------------------------------------------------------
 *  BCT_REG_REG_ID  dec op2, inc op3; if op2>0 goto op1              pej 26 August 2021
 *  -----------------------------------------------------------------------------------
 */

)

RXVM_HANDLER(BCT_ID_REG_REG, VM_ADVANCE(3);
            DEBUG("TRACE - BCT R%d,R%d,R%d\n", (int)REG_IDX(1), (int)REG_IDX(2), (int)REG_IDX(3));
            {
                rxinteger counter;
                rxinteger index;
                int ok_sub = rxinteger_checked_sub(op2RI, 1, &counter);
                int ok_add = rxinteger_checked_add(op3RI, 1, &index);
                set_int(op2R, counter);
                set_int(op3R, index);
                if (!ok_sub || !ok_add) {
                    SET_SIGNAL(RXSIGNAL_OVERFLOW_UNDERFLOW);
                }
                else if (counter > 0) {
                    VM_SELECT_INDEX(REG_IDX(1), RXVM_TRANSITION_BRANCH);
                }
            }
        DISPATCH;
/* ------------------------------------------------------------------------------------
 *  BCF_ID_REG if op2=0 goto op1(if false) else dec op2
 *  -----------------------------------------------------------------------------------
 */

)

RXVM_HANDLER(BCF_ID_REG, VM_ADVANCE(2);
            DEBUG("TRACE - BCF R%d,R%d\n", (int)REG_IDX(1), (int)REG_IDX(2));
            if (rxvm_get_int(current_locals[REG_IDX(2)]) == 0) {
                VM_SELECT_INDEX(REG_IDX(1), RXVM_TRANSITION_BRANCH);
            }
            else {
                rxinteger counter;
                int ok = rxinteger_checked_sub(op2RI, 1, &counter);
                set_int(op2R, counter);
                if (!ok) {
                    SET_SIGNAL(RXSIGNAL_OVERFLOW_UNDERFLOW);
                }
            }
            DISPATCH;
/* ------------------------------------------------------------------------------------
 *  BCF_ID_REG_REG  if op2=0 goto op1(if false) else dec op2 and inc op3
 *  -----------------------------------------------------------------------------------
 */

)

RXVM_HANDLER(BCF_ID_REG_REG, VM_ADVANCE(3);
            DEBUG("TRACE - BCF R%d,R%d,R%d\n", (int)REG_IDX(1), (int)REG_IDX(2), (int)REG_IDX(3));
            if (rxvm_get_int(current_locals[REG_IDX(2)]) == 0) {
                VM_SELECT_INDEX(REG_IDX(1), RXVM_TRANSITION_BRANCH);
            }
            else {
                rxinteger counter;
                rxinteger index;
                int ok_sub = rxinteger_checked_sub(op2RI, 1, &counter);
                int ok_add = rxinteger_checked_add(op3RI, 1, &index);
                set_int(op2R, counter);
                set_int(op3R, index);
                if (!ok_sub || !ok_add) {
                    SET_SIGNAL(RXSIGNAL_OVERFLOW_UNDERFLOW);
                }
            }
            DISPATCH;
/* ------------------------------------------------------------------------------------
 *  BCTNM_REG_ID  dec op2; if op2>=0 goto op1                           pej 26 August 2021
 *  -----------------------------------------------------------------------------------
 */

)

RXVM_HANDLER(BCTNM_ID_REG, VM_ADVANCE(2);
            DEBUG("TRACE - BCTNM R%d,R%d\n", (int)REG_IDX(1), (int)REG_IDX(2));
            {
                rxinteger counter;
                int ok = rxinteger_checked_sub(op2RI, 1, &counter);
                set_int(op2R, counter);
                if (!ok) {
                    SET_SIGNAL(RXSIGNAL_OVERFLOW_UNDERFLOW);
                }
                else if (counter >= 0) {
                    VM_SELECT_INDEX(REG_IDX(1), RXVM_TRANSITION_BRANCH);
                }
            }
        DISPATCH;
/* ------------------------------------------------------------------------------------
 *  BCTNM_REG_REG_ID  dec op2, inc op3; if op2>=0 goto op1           pej 26 August 2021
 *  -----------------------------------------------------------------------------------
 */

)

RXVM_HANDLER(BCTNM_ID_REG_REG, VM_ADVANCE(3);
            DEBUG("TRACE - BCTNM R%d,R%d,R%d\n", (int)REG_IDX(1), (int)REG_IDX(2), (int)REG_IDX(3));
            {
                rxinteger counter;
                rxinteger index;
                int ok_sub = rxinteger_checked_sub(op2RI, 1, &counter);
                int ok_add = rxinteger_checked_add(op3RI, 1, &index);
                set_int(op2R, counter);
                set_int(op3R, index);
                if (!ok_sub || !ok_add) {
                    SET_SIGNAL(RXSIGNAL_OVERFLOW_UNDERFLOW);
                }
                else if (counter >= 0) {
                    VM_SELECT_INDEX(REG_IDX(1), RXVM_TRANSITION_BRANCH);
                }
            }
        DISPATCH;
/* ------------------------------------------------------------------------------------
 *  BCTP_ID_REG  inc op2; goto op1                                     pej 11 June 2023
 *  -----------------------------------------------------------------------------------
 */

)

RXVM_HANDLER(BCTP_ID_REG, VM_ADVANCE(2);
            DEBUG("TRACE - BCTP R%d,R%d\n", (int)REG_IDX(1), (int)REG_IDX(2));
            {
                rxinteger result;
                int ok = rxinteger_checked_add(op2RI, 1, &result);
                set_int(op2R, result);
                if (!ok) {
                    SET_SIGNAL(RXSIGNAL_OVERFLOW_UNDERFLOW);
                }
            }
            /* INC commits wrapped result before signalling; fused BR still runs.
             * A selected signal handler may override this continuation. */
            VM_SELECT_INDEX(REG_IDX(1), RXVM_TRANSITION_BRANCH);
        DISPATCH;
 /* ------------------------------------------------------------------------------------
 *  FndBlnk REG_REG_REG  return first blank after op2[op3]          pej 27 August 2021
 *  Blanks are all unicode white spaces
 *  returned is the offset which is 0 based
 *  a negative return value means nothing found: to distinguish from offset 0
 *  -----------------------------------------------------------------------------------
 */

)

RXVM_HANDLER(FNDBLNK_REG_REG_REG, VM_ADVANCE(3);
            DEBUG("TRACE - FNDBLNK R%zu R%zu\n", REG_IDX(1), REG_IDX(2));
            {
                rxinteger len;
                rxinteger result;
                rxinteger start_idx = rxvm_get_int(op3R);
                int ch;
                REQUIRE_VALID_UTF8_REGISTER(op2R);
                RXVM_UTF8_ONLY(
                len = (rxinteger) rxvm_str_chars(op2R);
                RXVM_ASCII_FAST_ONLY(
                if (len == (rxinteger)rxvm_str_len(op2R)) {  /* it is plain ASCII */
                    if (start_idx >= 0) {
                        result = ascii_fwd_blank((const unsigned char *)rxvm_str_ptr(op2R), start_idx, len);
                        goto blankfound;
                    } else {
                        result = -start_idx;   /* Convert to positive index */
                        if (result >= len) result = len - 1;  /* Clamp to valid range */
                        result = ascii_back_blank((unsigned char *)rxvm_str_ptr(op2R), result, len);
                        goto blankfound;
                    }
                }
                )
                )
                RXVM_BYTE_ONLY(
                len = (rxinteger) rxvm_str_len(op2R);
                )
                for (result = start_idx; result < len; result++) {
                    RXVM_UTF8_ONLY(
                    ch = string_get_codepoint_at(op2R, (size_t)result);
                    )
                    RXVM_BYTE_ONLY(
                    ch = rxvm_str_ptr(op2R)[result];
                    )
                    if (IS_UNICODE_WHITESPACE(ch)) goto blankfound;
                }
                result = -len;
            blankfound:
             // printf("FBlank %d %d\n",fresult,result);
                REG_RETURN_INT(result)
            }
            DISPATCH;

/* ------------------------------------------------------------------------------------
 *  FndNBlnk REG_REG_REG  return first non blank after op2[op3]          pej 27 August 2021
 *  Blanks are all unicode white spaces
 *  returned is the offset which is 0 based
 *  a negative return value means nothing found: to distinguish from offset 0
 *  -----------------------------------------------------------------------------------
 */

)

RXVM_HANDLER(FNDNBLNK_REG_REG_REG,  VM_ADVANCE(3);
            DEBUG("TRACE - FNDNBLNK R%zu R%zu\n", REG_IDX(1), REG_IDX(2));
            {
                rxinteger result;
                rxinteger len;
                int ch;
                REQUIRE_VALID_UTF8_REGISTER(op2R);

                result = rxvm_get_int(op3R);
                RXVM_UTF8_ONLY(
                len = (rxinteger)rxvm_str_chars(op2R);
                RXVM_ASCII_FAST_ONLY(
                if (len == (rxinteger)rxvm_str_len(op2R)) {
                    if (result >= 0) {
                        result = ascii_fwd_nonblank((const unsigned char *)rxvm_str_ptr(op2R), result, len);
                    } else {
                        result = -result;
                        if (result >= len) result = len - 1;
                        result = ascii_back_nonblank((unsigned char *)rxvm_str_ptr(op2R), result, len);
                    }
                    REG_RETURN_INT(result)
                    DISPATCH;
                }
                )
                )
                RXVM_BYTE_ONLY(
                len = (rxinteger)rxvm_str_len(op2R);
                )

                if (result >= 0) {
                    for (; result < len; result++) {
                        RXVM_UTF8_ONLY(
                        ch = string_get_codepoint_at(op2R, (size_t)result);
                        )
                        RXVM_BYTE_ONLY(
                        ch = rxvm_str_ptr(op2R)[result];
                        )
                        if (!IS_UNICODE_WHITESPACE(ch)) break;
                    }
                    if (result >= len) result = -len;
                } else {
                    result = -result;
                    if (result >= len) result = len - 1;
                    for (; result >= 0; result--) {
                        RXVM_UTF8_ONLY(
                        ch = string_get_codepoint_at(op2R, (size_t)result);
                        )
                        RXVM_BYTE_ONLY(
                        ch = rxvm_str_ptr(op2R)[result];
                        )
                        if (!IS_UNICODE_WHITESPACE(ch)) break;
                    }
                }
                REG_RETURN_INT(result)
            }
            DISPATCH;

 /* ------------------------------------------------------------------------------------
  *  GETBYTE_REG_REG_REG  Int op1 = op2[op3]                             pej 19 Oct 2021
  *  -----------------------------------------------------------------------------------
  */

)

RXVM_HANDLER(GETBYTE_REG_REG_REG, VM_ADVANCE(3);
    DEBUG("TRACE - GETBYTE R%d,R%d,R%d\n", (int)REG_IDX(1), (int)REG_IDX(2), (int)REG_IDX(3));
    {
        rxinteger idx = rxvm_get_int(op3R);
        if (idx < 0 || (size_t)idx >= rxvm_bin_len(op2R)) {
            REG_RETURN_INT(-1)
        }
        else {
            REG_RETURN_INT((unsigned char)rxvm_bin_ptr(op2R)[idx])
        }
    }
    DISPATCH;

/* ------------------------------------------------------------------------------------
 *  BLEN_REG_REG  Int op1 = byte length of op2
 *  -----------------------------------------------------------------------------------
 */

)

RXVM_HANDLER(BLEN_REG_REG, VM_ADVANCE(2);
    DEBUG("TRACE - BLEN R%d,R%d\n", (int)REG_IDX(1), (int)REG_IDX(2));
    REG_RETURN_INT((rxinteger)rxvm_bin_len(op2R))
    DISPATCH;


)

RXVM_HANDLER(BLEN_REG_BINARY, VM_ADVANCE(2);
    DEBUG("TRACE - BLEN R%d,binary[%zu]\n", (int)REG_IDX(1), (size_t)(pc + 2)->index);
    REG_RETURN_INT((rxinteger)op2S->string_len)
    DISPATCH;

/* ------------------------------------------------------------------------------------
 *  BRESIZE_REG_REG  resize op1 to op2 bytes, zero-filling growth
 *  -----------------------------------------------------------------------------------
 */

)

RXVM_HANDLER(BRESIZE_REG_REG, VM_ADVANCE(2);
    DEBUG("TRACE - BRESIZE R%d,R%d\n", (int)REG_IDX(1), (int)REG_IDX(2));
    {
        rxinteger req_len = rxvm_get_int(op2R);
        if (req_len < 0 || (uintmax_t)req_len > (uintmax_t)SIZE_MAX) {
            SET_SIGNAL(RXSIGNAL_OUT_OF_RANGE);
        }
        else {
            size_t old_length = rxvm_value_native_ops(op1R) ? 0 : rxvm_bin_len(op1R);
            size_t new_length = (size_t)req_len;
            if (reserve_binary_buffer(op1R, new_length) != 0) {
                SET_SIGNAL_MSG(RXSIGNAL_FAILURE, "Out of memory");
            }
            else {
                if (new_length > old_length) {
                    memset(rxvm_mutable_bin_ptr(op1R) + old_length, 0, new_length - old_length);
                    RXVM_PANEL_COUNT(RXVM_PANEL_BINARY_ZERO_FILL, 1, new_length - old_length);
                }
                op1R->u.bin.box->length = new_length;
                clear_vm_private_flags(op1R);
            }
        }
    }
    DISPATCH;

/* ------------------------------------------------------------------------------------
 *  BCLEAR_REG  clear binary payload length, preserving ordinary capacity
 *  -----------------------------------------------------------------------------------
 */

)

RXVM_HANDLER(BCLEAR_REG, VM_ADVANCE(1);
    DEBUG("TRACE - BCLEAR R%d\n", (int)REG_IDX(1));
    if (rxvm_value_native_ops(op1R)) {
        clear_binary_payload(op1R);
    }
    else {
        if (op1R->kind == RXVM_VAL_BIN && op1R->u.bin.box) {
            if (RXVM_VALUE_BINARY_IS_COW(op1R)) {
                (void)prep_binary_buffer(op1R, 0u);
            } else {
                op1R->u.bin.box->length = 0u;
            }
        }
        clear_vm_private_flags(op1R);
    }
    DISPATCH;

/* ------------------------------------------------------------------------------------
 *  BFILL_REG_REG  fill all current binary bytes in op1 with byte op2
 *  -----------------------------------------------------------------------------------
 */

)

RXVM_HANDLER(BFILL_REG_REG, VM_ADVANCE(2);
    DEBUG("TRACE - BFILL R%d,R%d\n", (int)REG_IDX(1), (int)REG_IDX(2));
    {
        rxinteger fill_byte = rxvm_get_int(op2R);
        size_t blen = rxvm_bin_len(op1R);
        if (fill_byte < 0 || fill_byte > 255) {
            RXVM_SIGNAL_INSTRUCTION_ERROR(RXSIGNAL_OUT_OF_RANGE,
                                          "Binary fill byte out of range (must be 0..255)");
        }
        if (blen) {
            if (rxvm_binary_ensure_writable(op1R) != 0) {
                RX_PANIC_OOM("detach COW binary buffer", blen, "BFILL");
            }
            memset(rxvm_mutable_bin_ptr(op1R), (unsigned char)fill_byte, blen);
        }
        clear_vm_private_flags(op1R);
    }
    DISPATCH;

/* ------------------------------------------------------------------------------------
 *  BCOPY_REG_REG_REG / BCOPY_REG_BINARY_REG  copy op1 length bytes from source at op3
 *  -----------------------------------------------------------------------------------
 */

)

RXVM_HANDLER(BCOPY_REG_REG_REG, VM_ADVANCE(3);
    DEBUG("TRACE - BCOPY R%d,R%d,R%d\n", (int)REG_IDX(1), (int)REG_IDX(2), (int)REG_IDX(3));
    {
        size_t length = rxvm_value_native_ops(op1R) ? 0 : rxvm_bin_len(op1R);
        size_t offset;

        if (!rxvm_binary_range(op2R, rxvm_get_int(op3R), length, &offset)) {
            SET_SIGNAL(RXSIGNAL_OUT_OF_RANGE);
        }
        else if (reserve_binary_buffer(op1R, length) != 0) {
            SET_SIGNAL_MSG(RXSIGNAL_FAILURE, "Out of memory");
        }
        else {
            op1R->u.bin.box->length = length;
            if (length) {
                memmove(rxvm_mutable_bin_ptr(op1R), rxvm_bin_ptr(op2R) + offset, length);
                RXVM_PANEL_COPY_BYTES(length);
            }
            clear_vm_private_flags(op1R);
        }
    }
    DISPATCH;


)

RXVM_HANDLER(BCOPY_REG_BINARY_REG, VM_ADVANCE(3);
    DEBUG("TRACE - BCOPY R%d,binary[%zu],R%d\n",
          (int)REG_IDX(1), (size_t)(pc + 2)->index, (int)REG_IDX(3));
    {
        string_constant *source = op2S;
        size_t length = rxvm_value_native_ops(op1R) ? 0 : rxvm_bin_len(op1R);
        size_t offset;

        if (!rxvm_memory_range(source->string_len, rxvm_get_int(op3R), length, &offset)) {
            SET_SIGNAL(RXSIGNAL_OUT_OF_RANGE);
        }
        else if (reserve_binary_buffer(op1R, length) != 0) {
            SET_SIGNAL_MSG(RXSIGNAL_FAILURE, "Out of memory");
        }
        else {
            op1R->u.bin.box->length = length;
            if (length) {
                memcpy(rxvm_mutable_bin_ptr(op1R), source->string + offset, length);
                RXVM_PANEL_COPY_BYTES(length);
            }
            clear_vm_private_flags(op1R);
        }
    }
    DISPATCH;

/* ------------------------------------------------------------------------------------
 *  Typed little-endian binary reads
 *  -----------------------------------------------------------------------------------
 */

)

RXVM_HANDLER(BGETU8_REG_REG_REG, VM_ADVANCE(3);
    DEBUG("TRACE - BGETU8 R%d,R%d,R%d\n", (int)REG_IDX(1), (int)REG_IDX(2), (int)REG_IDX(3));
    {
        size_t offset;
        if (!rxvm_binary_range(op2R, rxvm_get_int(op3R), 1, &offset)) {
            RXVM_SIGNAL_INSTRUCTION_ERROR(RXSIGNAL_OUT_OF_RANGE,
                                          "Binary byte offset out of range");
        }
        set_int(op1R, (rxinteger)((const unsigned char *)rxvm_bin_ptr(op2R))[offset]);
    }
    DISPATCH;


)

RXVM_HANDLER(BGETU8_REG_BINARY_REG, VM_ADVANCE(3);
    DEBUG("TRACE - BGETU8 R%d,binary[%zu],R%d\n",
          (int)REG_IDX(1), (size_t)(pc + 2)->index, (int)REG_IDX(3));
    {
        string_constant *source = op2S;
        size_t offset;
        if (!rxvm_memory_range(source->string_len, rxvm_get_int(op3R), 1, &offset)) {
            RXVM_SIGNAL_INSTRUCTION_ERROR(RXSIGNAL_OUT_OF_RANGE,
                                          "Binary byte offset out of range");
        }
        set_int(op1R, (rxinteger)((const unsigned char *)source->string)[offset]);
    }
    DISPATCH;


)

RXVM_HANDLER(BGETI8_REG_REG_REG, VM_ADVANCE(3);
    DEBUG("TRACE - BGETI8 R%d,R%d,R%d\n", (int)REG_IDX(1), (int)REG_IDX(2), (int)REG_IDX(3));
    {
        size_t offset;
        if (!rxvm_binary_range(op2R, rxvm_get_int(op3R), 1, &offset)) {
            RXVM_SIGNAL_INSTRUCTION_ERROR(RXSIGNAL_OUT_OF_RANGE,
                                          "Binary byte offset out of range");
        }
        REG_RETURN_INT(rxvm_sign_extend_le_value(rxvm_binary_read_le(op2R, offset, 1), 8))
    }
    DISPATCH;


)

RXVM_HANDLER(BGETI8_REG_BINARY_REG, VM_ADVANCE(3);
    DEBUG("TRACE - BGETI8 R%d,binary[%zu],R%d\n",
          (int)REG_IDX(1), (size_t)(pc + 2)->index, (int)REG_IDX(3));
    {
        string_constant *source = op2S;
        size_t offset;
        if (!rxvm_memory_range(source->string_len, rxvm_get_int(op3R), 1, &offset)) {
            RXVM_SIGNAL_INSTRUCTION_ERROR(RXSIGNAL_OUT_OF_RANGE,
                                          "Binary byte offset out of range");
        }
        REG_RETURN_INT(rxvm_sign_extend_le_value(rxvm_binary_read_le_bytes((const unsigned char *)source->string, offset, 1), 8))
    }
    DISPATCH;


)

RXVM_HANDLER(BGETU16_REG_REG_REG, VM_ADVANCE(3);
    DEBUG("TRACE - BGETU16 R%d,R%d,R%d\n", (int)REG_IDX(1), (int)REG_IDX(2), (int)REG_IDX(3));
    {
        size_t offset;
        if (!rxvm_binary_range(op2R, rxvm_get_int(op3R), 2, &offset)) {
            RXVM_SIGNAL_INSTRUCTION_ERROR(RXSIGNAL_OUT_OF_RANGE,
                                          "Binary byte offset out of range");
        }
        REG_RETURN_INT((rxinteger)rxvm_binary_read_le(op2R, offset, 2))
    }
    DISPATCH;


)

RXVM_HANDLER(BGETU16_REG_BINARY_REG, VM_ADVANCE(3);
    DEBUG("TRACE - BGETU16 R%d,binary[%zu],R%d\n",
          (int)REG_IDX(1), (size_t)(pc + 2)->index, (int)REG_IDX(3));
    {
        string_constant *source = op2S;
        size_t offset;
        if (!rxvm_memory_range(source->string_len, rxvm_get_int(op3R), 2, &offset)) {
            RXVM_SIGNAL_INSTRUCTION_ERROR(RXSIGNAL_OUT_OF_RANGE,
                                          "Binary byte offset out of range");
        }
        REG_RETURN_INT((rxinteger)rxvm_binary_read_le_bytes((const unsigned char *)source->string, offset, 2))
    }
    DISPATCH;


)

RXVM_HANDLER(BGETI16_REG_REG_REG, VM_ADVANCE(3);
    DEBUG("TRACE - BGETI16 R%d,R%d,R%d\n", (int)REG_IDX(1), (int)REG_IDX(2), (int)REG_IDX(3));
    {
        size_t offset;
        if (!rxvm_binary_range(op2R, rxvm_get_int(op3R), 2, &offset)) {
            RXVM_SIGNAL_INSTRUCTION_ERROR(RXSIGNAL_OUT_OF_RANGE,
                                          "Binary byte offset out of range");
        }
        REG_RETURN_INT(rxvm_sign_extend_le_value(rxvm_binary_read_le(op2R, offset, 2), 16))
    }
    DISPATCH;


)

RXVM_HANDLER(BGETI16_REG_BINARY_REG, VM_ADVANCE(3);
    DEBUG("TRACE - BGETI16 R%d,binary[%zu],R%d\n",
          (int)REG_IDX(1), (size_t)(pc + 2)->index, (int)REG_IDX(3));
    {
        string_constant *source = op2S;
        size_t offset;
        if (!rxvm_memory_range(source->string_len, rxvm_get_int(op3R), 2, &offset)) {
            RXVM_SIGNAL_INSTRUCTION_ERROR(RXSIGNAL_OUT_OF_RANGE,
                                          "Binary byte offset out of range");
        }
        REG_RETURN_INT(rxvm_sign_extend_le_value(rxvm_binary_read_le_bytes((const unsigned char *)source->string, offset, 2), 16))
    }
    DISPATCH;


)

RXVM_HANDLER(BGETU32_REG_REG_REG, VM_ADVANCE(3);
    DEBUG("TRACE - BGETU32 R%d,R%d,R%d\n", (int)REG_IDX(1), (int)REG_IDX(2), (int)REG_IDX(3));
    {
        size_t offset;
        uint32_t result;
        if (!rxvm_binary_range(op2R, rxvm_get_int(op3R), 4, &offset)) {
            RXVM_SIGNAL_INSTRUCTION_ERROR(RXSIGNAL_OUT_OF_RANGE,
                                          "Binary byte offset out of range");
        }
        result = (uint32_t)rxvm_binary_read_le(op2R, offset, 4);
        if (!rxvm_uint32_fits_rxinteger(result)) {
            RXVM_SIGNAL_INSTRUCTION_ERROR(RXSIGNAL_OUT_OF_RANGE,
                                          "Binary u32 value out of range");
        }
        REG_RETURN_INT((rxinteger)result)
    }
    DISPATCH;


)

RXVM_HANDLER(BGETU32_REG_BINARY_REG, VM_ADVANCE(3);
    DEBUG("TRACE - BGETU32 R%d,binary[%zu],R%d\n",
          (int)REG_IDX(1), (size_t)(pc + 2)->index, (int)REG_IDX(3));
    {
        string_constant *source = op2S;
        size_t offset;
        uint32_t result;
        if (!rxvm_memory_range(source->string_len, rxvm_get_int(op3R), 4, &offset)) {
            RXVM_SIGNAL_INSTRUCTION_ERROR(RXSIGNAL_OUT_OF_RANGE,
                                          "Binary byte offset out of range");
        }
        result = (uint32_t)rxvm_binary_read_le_bytes((const unsigned char *)source->string, offset, 4);
        if (!rxvm_uint32_fits_rxinteger(result)) {
            RXVM_SIGNAL_INSTRUCTION_ERROR(RXSIGNAL_OUT_OF_RANGE,
                                          "Binary u32 value out of range");
        }
        REG_RETURN_INT((rxinteger)result)
    }
    DISPATCH;


)

RXVM_HANDLER(BGETI32_REG_REG_REG, VM_ADVANCE(3);
    DEBUG("TRACE - BGETI32 R%d,R%d,R%d\n", (int)REG_IDX(1), (int)REG_IDX(2), (int)REG_IDX(3));
    {
        size_t offset;
        if (!rxvm_binary_range(op2R, rxvm_get_int(op3R), 4, &offset)) {
            RXVM_SIGNAL_INSTRUCTION_ERROR(RXSIGNAL_OUT_OF_RANGE,
                                          "Binary byte offset out of range");
        }
        REG_RETURN_INT(rxvm_sign_extend_le_value(rxvm_binary_read_le(op2R, offset, 4), 32))
    }
    DISPATCH;


)

RXVM_HANDLER(BGETI32_REG_BINARY_REG, VM_ADVANCE(3);
    DEBUG("TRACE - BGETI32 R%d,binary[%zu],R%d\n",
          (int)REG_IDX(1), (size_t)(pc + 2)->index, (int)REG_IDX(3));
    {
        string_constant *source = op2S;
        size_t offset;
        if (!rxvm_memory_range(source->string_len, rxvm_get_int(op3R), 4, &offset)) {
            RXVM_SIGNAL_INSTRUCTION_ERROR(RXSIGNAL_OUT_OF_RANGE,
                                          "Binary byte offset out of range");
        }
        REG_RETURN_INT(rxvm_sign_extend_le_value(rxvm_binary_read_le_bytes((const unsigned char *)source->string, offset, 4), 32))
    }
    DISPATCH;


)

RXVM_HANDLER(BGETF64_REG_REG_REG, VM_ADVANCE(3);
    DEBUG("TRACE - BGETF64 R%d,R%d,R%d\n", (int)REG_IDX(1), (int)REG_IDX(2), (int)REG_IDX(3));
    {
        size_t offset;
        if (sizeof(double) != sizeof(uint64_t)) {
            RXVM_SIGNAL_INSTRUCTION_ERROR(RXSIGNAL_FAILURE, "f64 requires 64-bit double");
        }
        if (!rxvm_binary_range(op2R, rxvm_get_int(op3R), 8, &offset)) {
            RXVM_SIGNAL_INSTRUCTION_ERROR(RXSIGNAL_OUT_OF_RANGE,
                                          "Binary byte offset out of range");
        }
        REG_RETURN_FLOAT(rxvm_binary_read_f64_le(op2R, offset))
    }
    DISPATCH;


)

RXVM_HANDLER(BGETF64_REG_BINARY_REG, VM_ADVANCE(3);
    DEBUG("TRACE - BGETF64 R%d,binary[%zu],R%d\n",
          (int)REG_IDX(1), (size_t)(pc + 2)->index, (int)REG_IDX(3));
    {
        string_constant *source = op2S;
        size_t offset;
        if (sizeof(double) != sizeof(uint64_t)) {
            RXVM_SIGNAL_INSTRUCTION_ERROR(RXSIGNAL_FAILURE, "f64 requires 64-bit double");
        }
        if (!rxvm_memory_range(source->string_len, rxvm_get_int(op3R), 8, &offset)) {
            RXVM_SIGNAL_INSTRUCTION_ERROR(RXSIGNAL_OUT_OF_RANGE,
                                          "Binary byte offset out of range");
        }
        REG_RETURN_FLOAT(rxvm_binary_read_f64_le_bytes((const unsigned char *)source->string, offset))
    }
    DISPATCH;


)

RXVM_HANDLER(BGETI64_REG_REG_REG, VM_ADVANCE(3);
    DEBUG("TRACE - BGETI64 R%d,R%d,R%d\n", (int)REG_IDX(1), (int)REG_IDX(2), (int)REG_IDX(3));
    {
        size_t offset;
        rxinteger result;
        if (!rxvm_binary_range(op2R, rxvm_get_int(op3R), 8, &offset)) {
            RXVM_SIGNAL_INSTRUCTION_ERROR(RXSIGNAL_OUT_OF_RANGE,
                                          "Binary byte offset out of range");
        }
        if (!rxvm_i64_raw_to_rxinteger(rxvm_binary_read_le(op2R, offset, 8), &result)) {
            RXVM_SIGNAL_INSTRUCTION_ERROR(RXSIGNAL_OUT_OF_RANGE,
                                          "Binary i64 value out of range");
        }
        REG_RETURN_INT(result)
    }
    DISPATCH;


)

RXVM_HANDLER(BGETI64_REG_BINARY_REG, VM_ADVANCE(3);
    DEBUG("TRACE - BGETI64 R%d,binary[%zu],R%d\n",
          (int)REG_IDX(1), (size_t)(pc + 2)->index, (int)REG_IDX(3));
    {
        string_constant *source = op2S;
        size_t offset;
        rxinteger result;
        if (!rxvm_memory_range(source->string_len, rxvm_get_int(op3R), 8, &offset)) {
            RXVM_SIGNAL_INSTRUCTION_ERROR(RXSIGNAL_OUT_OF_RANGE,
                                          "Binary byte offset out of range");
        }
        if (!rxvm_i64_raw_to_rxinteger(rxvm_binary_read_le_bytes((const unsigned char *)source->string, offset, 8), &result)) {
            RXVM_SIGNAL_INSTRUCTION_ERROR(RXSIGNAL_OUT_OF_RANGE,
                                          "Binary i64 value out of range");
        }
        REG_RETURN_INT(result)
    }
    DISPATCH;


)

RXVM_HANDLER(BGETF32_REG_REG_REG, VM_ADVANCE(3);
    DEBUG("TRACE - BGETF32 R%d,R%d,R%d\n", (int)REG_IDX(1), (int)REG_IDX(2), (int)REG_IDX(3));
    {
        size_t offset;
        if (sizeof(float) != sizeof(uint32_t)) {
            RXVM_SIGNAL_INSTRUCTION_ERROR(RXSIGNAL_FAILURE, "f32 requires 32-bit float");
        }
        if (!rxvm_binary_range(op2R, rxvm_get_int(op3R), 4, &offset)) {
            RXVM_SIGNAL_INSTRUCTION_ERROR(RXSIGNAL_OUT_OF_RANGE,
                                          "Binary byte offset out of range");
        }
        REG_RETURN_FLOAT(rxvm_binary_read_f32_le_bytes((const unsigned char *)rxvm_bin_ptr(op2R), offset))
    }
    DISPATCH;


)

RXVM_HANDLER(BGETF32_REG_BINARY_REG, VM_ADVANCE(3);
    DEBUG("TRACE - BGETF32 R%d,binary[%zu],R%d\n",
          (int)REG_IDX(1), (size_t)(pc + 2)->index, (int)REG_IDX(3));
    {
        string_constant *source = op2S;
        size_t offset;
        if (sizeof(float) != sizeof(uint32_t)) {
            RXVM_SIGNAL_INSTRUCTION_ERROR(RXSIGNAL_FAILURE, "f32 requires 32-bit float");
        }
        if (!rxvm_memory_range(source->string_len, rxvm_get_int(op3R), 4, &offset)) {
            RXVM_SIGNAL_INSTRUCTION_ERROR(RXSIGNAL_OUT_OF_RANGE,
                                          "Binary byte offset out of range");
        }
        REG_RETURN_FLOAT(rxvm_binary_read_f32_le_bytes((const unsigned char *)source->string, offset))
    }
    DISPATCH;

/* ------------------------------------------------------------------------------------
 *  Strict typed little-endian binary writes
 *  -----------------------------------------------------------------------------------
 */

)

RXVM_HANDLER(BSETU8_REG_REG_REG, VM_ADVANCE(3);
    DEBUG("TRACE - BSETU8 R%d,R%d,R%d\n", (int)REG_IDX(1), (int)REG_IDX(2), (int)REG_IDX(3));
    {
        size_t offset;
        rxinteger val = rxvm_get_int(op3R);
        if (!rxvm_binary_range(op1R, rxvm_get_int(op2R), 1, &offset) ||
            val < 0 || val > UINT8_MAX) {
            RXVM_SIGNAL_INSTRUCTION_ERROR(RXSIGNAL_OUT_OF_RANGE,
                                          "Binary u8 write offset or value out of range");
        }
        rxvm_binary_write_le(op1R, offset, 1, (uint64_t)val);
    }
    DISPATCH;


)

RXVM_HANDLER(BSETI8_REG_REG_REG, VM_ADVANCE(3);
    DEBUG("TRACE - BSETI8 R%d,R%d,R%d\n", (int)REG_IDX(1), (int)REG_IDX(2), (int)REG_IDX(3));
    {
        size_t offset;
        rxinteger val = rxvm_get_int(op3R);
        if (!rxvm_binary_range(op1R, rxvm_get_int(op2R), 1, &offset) ||
            val < INT8_MIN || val > INT8_MAX) {
            RXVM_SIGNAL_INSTRUCTION_ERROR(RXSIGNAL_OUT_OF_RANGE,
                                          "Binary i8 write offset or value out of range");
        }
        rxvm_binary_write_le(op1R, offset, 1, (uint64_t)((uint8_t)val));
    }
    DISPATCH;


)

RXVM_HANDLER(BSETU16_REG_REG_REG, VM_ADVANCE(3);
    DEBUG("TRACE - BSETU16 R%d,R%d,R%d\n", (int)REG_IDX(1), (int)REG_IDX(2), (int)REG_IDX(3));
    {
        size_t offset;
        rxinteger val = rxvm_get_int(op3R);
        if (!rxvm_binary_range(op1R, rxvm_get_int(op2R), 2, &offset) ||
            val < 0 || val > UINT16_MAX) {
            RXVM_SIGNAL_INSTRUCTION_ERROR(RXSIGNAL_OUT_OF_RANGE,
                                          "Binary u16 write offset or value out of range");
        }
        rxvm_binary_write_le(op1R, offset, 2, (uint64_t)val);
    }
    DISPATCH;


)

RXVM_HANDLER(BSETI16_REG_REG_REG, VM_ADVANCE(3);
    DEBUG("TRACE - BSETI16 R%d,R%d,R%d\n", (int)REG_IDX(1), (int)REG_IDX(2), (int)REG_IDX(3));
    {
        size_t offset;
        rxinteger val = rxvm_get_int(op3R);
        if (!rxvm_binary_range(op1R, rxvm_get_int(op2R), 2, &offset) ||
            val < INT16_MIN || val > INT16_MAX) {
            RXVM_SIGNAL_INSTRUCTION_ERROR(RXSIGNAL_OUT_OF_RANGE,
                                          "Binary i16 write offset or value out of range");
        }
        rxvm_binary_write_le(op1R, offset, 2, (uint64_t)((uint16_t)val));
    }
    DISPATCH;


)

RXVM_HANDLER(BSETU32_REG_REG_REG, VM_ADVANCE(3);
    DEBUG("TRACE - BSETU32 R%d,R%d,R%d\n", (int)REG_IDX(1), (int)REG_IDX(2), (int)REG_IDX(3));
    {
        size_t offset;
        rxinteger val = rxvm_get_int(op3R);
        if (!rxvm_binary_range(op1R, rxvm_get_int(op2R), 4, &offset) ||
            val < 0 || (uintmax_t)val > UINT32_MAX) {
            RXVM_SIGNAL_INSTRUCTION_ERROR(RXSIGNAL_OUT_OF_RANGE,
                                          "Binary u32 write offset or value out of range");
        }
        rxvm_binary_write_le(op1R, offset, 4, (uint64_t)val);
    }
    DISPATCH;


)

RXVM_HANDLER(BSETI32_REG_REG_REG, VM_ADVANCE(3);
    DEBUG("TRACE - BSETI32 R%d,R%d,R%d\n", (int)REG_IDX(1), (int)REG_IDX(2), (int)REG_IDX(3));
    {
        size_t offset;
        rxinteger val = rxvm_get_int(op3R);
        if (!rxvm_binary_range(op1R, rxvm_get_int(op2R), 4, &offset) ||
            val < INT32_MIN || val > INT32_MAX) {
            RXVM_SIGNAL_INSTRUCTION_ERROR(RXSIGNAL_OUT_OF_RANGE,
                                          "Binary i32 write offset or value out of range");
        }
        rxvm_binary_write_le(op1R, offset, 4, (uint64_t)((uint32_t)val));
    }
    DISPATCH;


)

RXVM_HANDLER(BSETF64_REG_REG_REG, VM_ADVANCE(3);
    DEBUG("TRACE - BSETF64 R%d,R%d,R%d\n", (int)REG_IDX(1), (int)REG_IDX(2), (int)REG_IDX(3));
    {
        size_t offset;
        if (sizeof(double) != sizeof(uint64_t)) {
            RXVM_SIGNAL_INSTRUCTION_ERROR(RXSIGNAL_FAILURE, "f64 requires 64-bit double");
        }
        if (!rxvm_binary_range(op1R, rxvm_get_int(op2R), 8, &offset)) {
            RXVM_SIGNAL_INSTRUCTION_ERROR(RXSIGNAL_OUT_OF_RANGE,
                                          "Binary byte offset out of range");
        }
        if (rxvm_binary_write_f64_le(op1R, offset, rxvm_get_float(op3R)) != 0) {
            RXVM_SIGNAL_INSTRUCTION_ERROR(RXSIGNAL_FAILURE, "f64 requires 64-bit double");
        }
    }
    DISPATCH;


)

RXVM_HANDLER(BSETI64_REG_REG_REG, VM_ADVANCE(3);
    DEBUG("TRACE - BSETI64 R%d,R%d,R%d\n", (int)REG_IDX(1), (int)REG_IDX(2), (int)REG_IDX(3));
    {
        size_t offset;
        if (!rxvm_binary_range(op1R, rxvm_get_int(op2R), 8, &offset)) {
            RXVM_SIGNAL_INSTRUCTION_ERROR(RXSIGNAL_OUT_OF_RANGE,
                                          "Binary byte offset out of range");
        }
        rxvm_binary_write_le(op1R, offset, 8, (uint64_t)rxvm_get_int(op3R));
    }
    DISPATCH;


)

RXVM_HANDLER(BSETF32_REG_REG_REG, VM_ADVANCE(3);
    DEBUG("TRACE - BSETF32 R%d,R%d,R%d\n", (int)REG_IDX(1), (int)REG_IDX(2), (int)REG_IDX(3));
    {
        size_t offset;
        if (sizeof(float) != sizeof(uint32_t)) {
            RXVM_SIGNAL_INSTRUCTION_ERROR(RXSIGNAL_FAILURE, "f32 requires 32-bit float");
        }
        if (!rxvm_binary_range(op1R, rxvm_get_int(op2R), 4, &offset)) {
            RXVM_SIGNAL_INSTRUCTION_ERROR(RXSIGNAL_OUT_OF_RANGE,
                                          "Binary byte offset out of range");
        }
        if (rxvm_binary_write_f32_le(op1R, offset, rxvm_get_float(op3R)) != 0) {
            RXVM_SIGNAL_INSTRUCTION_ERROR(RXSIGNAL_FAILURE, "f32 requires 32-bit float");
        }
    }
    DISPATCH;


)

RXVM_HANDLER(BCHECKRANGE_REG_REG_REG, VM_ADVANCE(3);
    DEBUG("TRACE - BCHECKRANGE R%d,R%d,R%d\n", (int)REG_IDX(1), (int)REG_IDX(2), (int)REG_IDX(3));
    {
        rxinteger width = rxvm_get_int(op3R);
        if (width < 0 ||
            (uintmax_t)width > (uintmax_t)SIZE_MAX ||
            !rxvm_binary_range(op1R, rxvm_get_int(op2R), (size_t)width, 0)) {
            SET_SIGNAL(RXSIGNAL_OUT_OF_RANGE);
        }
    }
    DISPATCH;

/* ------------------------------------------------------------------------------------
 *  Host-native packed numeric item access. Bounds are checked in items;
 *  memcpy keeps the scalar load/store strict-aliasing safe.
 *  -----------------------------------------------------------------------------------
 */

)

RXVM_HANDLER(PGETI_REG_REG_REG, VM_ADVANCE(3);
    DEBUG("TRACE - PGETI R%d,R%d,R%d\n", (int)REG_IDX(1), (int)REG_IDX(2), (int)REG_IDX(3));
    {
        size_t offset;
        rxinteger result;
        if (!rxvm_packed_range(op2R, rxvm_get_int(op3R), sizeof(result), &offset)) {
            RXVM_SIGNAL_INSTRUCTION_ERROR(RXSIGNAL_OUT_OF_RANGE,
                                          "Packed integer item index out of range");
        }
        memcpy(&result, rxvm_bin_ptr(op2R) + offset, sizeof(result));
        REG_RETURN_INT(result)
    }
    DISPATCH;


)

RXVM_HANDLER(PSETI_REG_REG_REG, VM_ADVANCE(3);
    DEBUG("TRACE - PSETI R%d,R%d,R%d\n", (int)REG_IDX(1), (int)REG_IDX(2), (int)REG_IDX(3));
    {
        size_t offset;
        rxinteger source = rxvm_get_int(op3R);
        if (!rxvm_packed_range(op1R, rxvm_get_int(op2R), sizeof(source), &offset)) {
            RXVM_SIGNAL_INSTRUCTION_ERROR(RXSIGNAL_OUT_OF_RANGE,
                                          "Packed integer item index out of range");
        }
        if (rxvm_binary_ensure_writable(op1R) != 0) {
            RX_PANIC_OOM("detach COW binary buffer", rxvm_bin_len(op1R), "PSETI");
        }
        memcpy(rxvm_mutable_bin_ptr(op1R) + offset, &source, sizeof(source));
    }
    DISPATCH;


)

RXVM_HANDLER(PGETF_REG_REG_REG, VM_ADVANCE(3);
    DEBUG("TRACE - PGETF R%d,R%d,R%d\n", (int)REG_IDX(1), (int)REG_IDX(2), (int)REG_IDX(3));
    {
        size_t offset;
        double result;
        if (!rxvm_packed_range(op2R, rxvm_get_int(op3R), sizeof(result), &offset)) {
            RXVM_SIGNAL_INSTRUCTION_ERROR(RXSIGNAL_OUT_OF_RANGE,
                                          "Packed float item index out of range");
        }
        memcpy(&result, rxvm_bin_ptr(op2R) + offset, sizeof(result));
        REG_RETURN_FLOAT(result)
    }
    DISPATCH;


)

RXVM_HANDLER(PSETF_REG_REG_REG, VM_ADVANCE(3);
    DEBUG("TRACE - PSETF R%d,R%d,R%d\n", (int)REG_IDX(1), (int)REG_IDX(2), (int)REG_IDX(3));
    {
        size_t offset;
        double source = rxvm_get_float(op3R);
        if (!rxvm_packed_range(op1R, rxvm_get_int(op2R), sizeof(source), &offset)) {
            RXVM_SIGNAL_INSTRUCTION_ERROR(RXSIGNAL_OUT_OF_RANGE,
                                          "Packed float item index out of range");
        }
        if (rxvm_binary_ensure_writable(op1R) != 0) {
            RX_PANIC_OOM("detach COW binary buffer", rxvm_bin_len(op1R), "PSETF");
        }
        memcpy(rxvm_mutable_bin_ptr(op1R) + offset, &source, sizeof(source));
    }
    DISPATCH;

/* ------------------------------------------------------------------------------------
 *  Binary memory strings, moves, and zero-copy compares
 *  -----------------------------------------------------------------------------------
 */

)

RXVM_HANDLER(BGETS_REG_REG_REG, VM_ADVANCE(3);
    DEBUG("TRACE - BGETS R%d,R%d,R%d\n", (int)REG_IDX(1), (int)REG_IDX(2), (int)REG_IDX(3));
    {
        size_t offset;
        size_t length;
        if (!rxvm_find_nul_field((const unsigned char *)rxvm_bin_ptr(op2R),
                                 rxvm_bin_len(op2R), rxvm_get_int(op3R), &offset, &length)) {
            SET_SIGNAL(RXSIGNAL_OUT_OF_RANGE);
        }
        else if (set_string_validated(op1R, rxvm_bin_ptr(op2R) + offset, length) != 0) {
            SET_SIGNAL(RXSIGNAL_UNICODE_ERROR);
        }
    }
    DISPATCH;


)

RXVM_HANDLER(BGETS_REG_BINARY_REG, VM_ADVANCE(3);
    DEBUG("TRACE - BGETS R%d,binary[%zu],R%d\n",
          (int)REG_IDX(1), (size_t)(pc + 2)->index, (int)REG_IDX(3));
    {
        string_constant *source = op2S;
        size_t offset;
        size_t length;
        if (!rxvm_find_nul_field((const unsigned char *)source->string,
                                 source->string_len, rxvm_get_int(op3R), &offset, &length)) {
            SET_SIGNAL(RXSIGNAL_OUT_OF_RANGE);
        }
        else if (set_string_validated(op1R, source->string + offset, length) != 0) {
            SET_SIGNAL(RXSIGNAL_UNICODE_ERROR);
        }
    }
    DISPATCH;


)

RXVM_HANDLER(BSETS_REG_REG_REG, VM_ADVANCE(3);
    DEBUG("TRACE - BSETS R%d,R%d,R%d\n", (int)REG_IDX(1), (int)REG_IDX(2), (int)REG_IDX(3));
    {
        size_t offset;
        size_t width;
        size_t slen = rxvm_str_len(op3R);
        if (
            !rxvm_checked_size_add(slen, 1, &width) ||
            !rxvm_binary_range(op1R, rxvm_get_int(op2R), width, &offset)) {
            SET_SIGNAL(RXSIGNAL_OUT_OF_RANGE);
        }
        else if (rxvm_binary_ensure_writable(op1R) != 0) {
            SET_SIGNAL_MSG(RXSIGNAL_FAILURE, "Out of memory");
        }
        else {
            char *bptr = rxvm_mutable_bin_ptr(op1R);
            if (slen) memcpy(bptr + offset, rxvm_str_ptr(op3R), slen);
            bptr[offset + slen] = 0;
            clear_vm_private_flags(op1R);
        }
    }
    DISPATCH;


)

RXVM_HANDLER(BSETS_REG_REG_STRING, VM_ADVANCE(3);
    DEBUG("TRACE - BSETS R%d,R%d,string[%zu]\n",
          (int)REG_IDX(1), (int)REG_IDX(2), (size_t)(pc + 3)->index);
    {
        size_t offset;
        size_t width;
        if (op3S->string_len == SIZE_MAX || !rxvm_checked_size_add(op3S->string_len, 1, &width) ||
            !rxvm_binary_range(op1R, rxvm_get_int(op2R), width, &offset)) {
            SET_SIGNAL(RXSIGNAL_OUT_OF_RANGE);
        }
        else if (rxvm_binary_ensure_writable(op1R) != 0) {
            SET_SIGNAL_MSG(RXSIGNAL_FAILURE, "Out of memory");
        }
        else {
            char *bptr = rxvm_mutable_bin_ptr(op1R);
            if (op3S->string_len) memcpy(bptr + offset, op3S->string, op3S->string_len);
            bptr[offset + op3S->string_len] = 0;
            clear_vm_private_flags(op1R);
        }
    }
    DISPATCH;


)

RXVM_HANDLER(BMOVE_REG_REG_REG, VM_ADVANCE(3);
    DEBUG("TRACE - BMOVE R%d,R%d,R%d\n", (int)REG_IDX(1), (int)REG_IDX(2), (int)REG_IDX(3));
    {
        size_t source_offset;
        size_t target_offset;
        size_t length;
        if (op1R == op2R) {
            SET_SIGNAL(RXSIGNAL_INVALID_ARGUMENTS);
        }
        else if (!rxvm_rxinteger_to_size(rxvm_get_int(op3R), &length) ||
                 !rxvm_binary_range(op2R, rxvm_get_int(op2R), length, &source_offset) ||
                 !rxvm_binary_range(op1R, rxvm_get_int(op1R), length, &target_offset)) {
            SET_SIGNAL(RXSIGNAL_OUT_OF_RANGE);
        }
        else if (length && rxvm_binary_ensure_writable(op1R) != 0) {
            SET_SIGNAL_MSG(RXSIGNAL_FAILURE, "Out of memory");
        }
        else {
            if (length) {
                memmove(rxvm_mutable_bin_ptr(op1R) + target_offset, rxvm_bin_ptr(op2R) + source_offset, length);
                RXVM_PANEL_COUNT(RXVM_PANEL_BINARY_MOVE, 1, length);
            }
            clear_vm_private_flags(op1R);
        }
    }
    DISPATCH;


)

RXVM_HANDLER(BMEMMOVE_REG_REG_REG, VM_ADVANCE(3);
    DEBUG("TRACE - BMEMMOVE R%d,R%d,R%d\n", (int)REG_IDX(1), (int)REG_IDX(2), (int)REG_IDX(3));
    {
        size_t source_offset;
        size_t target_offset;
        size_t length;
        if (!rxvm_rxinteger_to_size(rxvm_get_int(op3R), &length) ||
            !rxvm_binary_range(op1R, rxvm_get_int(op1R), length, &source_offset) ||
            !rxvm_binary_range(op1R, rxvm_get_int(op2R), length, &target_offset)) {
            SET_SIGNAL(RXSIGNAL_OUT_OF_RANGE);
        }
        else if (length && rxvm_binary_ensure_writable(op1R) != 0) {
            SET_SIGNAL_MSG(RXSIGNAL_FAILURE, "Out of memory");
        }
        else {
            if (length) {
                memmove(rxvm_mutable_bin_ptr(op1R) + target_offset, rxvm_bin_ptr(op1R) + source_offset, length);
                RXVM_PANEL_COUNT(RXVM_PANEL_BINARY_MOVE, 1, length);
            }
            clear_vm_private_flags(op1R);
        }
    }
    DISPATCH;


)

RXVM_HANDLER(BCMPB_REG_REG_REG, VM_ADVANCE(3);
    DEBUG("TRACE - BCMPB R%d,R%d,R%d\n", (int)REG_IDX(1), (int)REG_IDX(2), (int)REG_IDX(3));
    {
        size_t offset;
        size_t nlen = rxvm_bin_len(op3R);
        if (!rxvm_binary_range(op2R, rxvm_get_int(op1R), nlen, &offset)) {
            SET_SIGNAL(RXSIGNAL_OUT_OF_RANGE);
        }
        else {
            int result = rxvm_compare_bytes((const unsigned char *)rxvm_bin_ptr(op2R) + offset, nlen,
                                            (const unsigned char *)rxvm_bin_ptr(op3R), nlen);
            REG_RETURN_INT(result)
        }
    }
    DISPATCH;


)

RXVM_HANDLER(BCMPB_REG_BINARY_REG, VM_ADVANCE(3);
    DEBUG("TRACE - BCMPB R%d,binary[%zu],R%d\n",
          (int)REG_IDX(1), (size_t)(pc + 2)->index, (int)REG_IDX(3));
    {
        string_constant *source = op2S;
        size_t offset;
        size_t nlen = rxvm_bin_len(op3R);
        if (!rxvm_memory_range(source->string_len, rxvm_get_int(op1R), nlen, &offset)) {
            SET_SIGNAL(RXSIGNAL_OUT_OF_RANGE);
        }
        else {
            int result = rxvm_compare_bytes((const unsigned char *)source->string + offset, nlen,
                                            (const unsigned char *)rxvm_bin_ptr(op3R), nlen);
            REG_RETURN_INT(result)
        }
    }
    DISPATCH;


)

RXVM_HANDLER(BCMPB_REG_REG_BINARY, VM_ADVANCE(3);
    DEBUG("TRACE - BCMPB R%d,R%d,binary[%zu]\n",
          (int)REG_IDX(1), (int)REG_IDX(2), (size_t)(pc + 3)->index);
    {
        string_constant *needle = op3S;
        size_t offset;
        if (!rxvm_binary_range(op2R, rxvm_get_int(op1R), needle->string_len, &offset)) {
            SET_SIGNAL(RXSIGNAL_OUT_OF_RANGE);
        }
        else {
            int result = rxvm_compare_bytes((const unsigned char *)rxvm_bin_ptr(op2R) + offset, needle->string_len,
                                            (const unsigned char *)needle->string, needle->string_len);
            REG_RETURN_INT(result)
        }
    }
    DISPATCH;


)

RXVM_HANDLER(BCMPB_REG_BINARY_BINARY, VM_ADVANCE(3);
    DEBUG("TRACE - BCMPB R%d,binary[%zu],binary[%zu]\n",
          (int)REG_IDX(1), (size_t)(pc + 2)->index, (size_t)(pc + 3)->index);
    {
        string_constant *source = op2S;
        string_constant *needle = op3S;
        size_t offset;
        if (!rxvm_memory_range(source->string_len, rxvm_get_int(op1R), needle->string_len, &offset)) {
            SET_SIGNAL(RXSIGNAL_OUT_OF_RANGE);
        }
        else {
            int result = rxvm_compare_bytes((const unsigned char *)source->string + offset, needle->string_len,
                                            (const unsigned char *)needle->string, needle->string_len);
            REG_RETURN_INT(result)
        }
    }
    DISPATCH;


)

RXVM_HANDLER(BCMPS_REG_REG_REG, VM_ADVANCE(3);
    DEBUG("TRACE - BCMPS R%d,R%d,R%d\n", (int)REG_IDX(1), (int)REG_IDX(2), (int)REG_IDX(3));
    {
        size_t offset;
        size_t length;
        if (!rxvm_find_nul_field((const unsigned char *)rxvm_bin_ptr(op2R),
                                 rxvm_bin_len(op2R), rxvm_get_int(op1R), &offset, &length)) {
            SET_SIGNAL(RXSIGNAL_OUT_OF_RANGE);
        }
        else if (!rxvm_binary_field_is_valid_utf8(rxvm_bin_ptr(op2R) + offset, length)) {
            SET_SIGNAL(RXSIGNAL_UNICODE_ERROR);
        }
        else {
            int result = rxvm_compare_bytes((const unsigned char *)rxvm_bin_ptr(op2R) + offset, length,
                                            (const unsigned char *)rxvm_str_ptr(op3R), rxvm_str_len(op3R));
            REG_RETURN_INT(result)
        }
    }
    DISPATCH;


)

RXVM_HANDLER(BCMPS_REG_REG_STRING, VM_ADVANCE(3);
    DEBUG("TRACE - BCMPS R%d,R%d,string[%zu]\n",
          (int)REG_IDX(1), (int)REG_IDX(2), (size_t)(pc + 3)->index);
    {
        size_t offset;
        size_t length;
        if (!rxvm_find_nul_field((const unsigned char *)rxvm_bin_ptr(op2R),
                                 rxvm_bin_len(op2R), rxvm_get_int(op1R), &offset, &length)) {
            SET_SIGNAL(RXSIGNAL_OUT_OF_RANGE);
        }
        else if (!rxvm_binary_field_is_valid_utf8(rxvm_bin_ptr(op2R) + offset, length)) {
            SET_SIGNAL(RXSIGNAL_UNICODE_ERROR);
        }
        else {
            int result = rxvm_compare_bytes((const unsigned char *)rxvm_bin_ptr(op2R) + offset, length,
                                            (const unsigned char *)op3S->string, op3S->string_len);
            REG_RETURN_INT(result)
        }
    }
    DISPATCH;


)

RXVM_HANDLER(BCMPS_REG_BINARY_REG, VM_ADVANCE(3);
    DEBUG("TRACE - BCMPS R%d,binary[%zu],R%d\n",
          (int)REG_IDX(1), (size_t)(pc + 2)->index, (int)REG_IDX(3));
    {
        string_constant *source = op2S;
        size_t offset;
        size_t length;
        if (!rxvm_find_nul_field((const unsigned char *)source->string,
                                 source->string_len, rxvm_get_int(op1R), &offset, &length)) {
            SET_SIGNAL(RXSIGNAL_OUT_OF_RANGE);
        }
        else if (!rxvm_binary_field_is_valid_utf8(source->string + offset, length)) {
            SET_SIGNAL(RXSIGNAL_UNICODE_ERROR);
        }
        else {
            int result = rxvm_compare_bytes((const unsigned char *)source->string + offset, length,
                                            (const unsigned char *)rxvm_str_ptr(op3R), rxvm_str_len(op3R));
            REG_RETURN_INT(result)
        }
    }
    DISPATCH;


)

RXVM_HANDLER(BCMPS_REG_BINARY_STRING, VM_ADVANCE(3);
    DEBUG("TRACE - BCMPS R%d,binary[%zu],string[%zu]\n",
          (int)REG_IDX(1), (size_t)(pc + 2)->index, (size_t)(pc + 3)->index);
    {
        string_constant *source = op2S;
        size_t offset;
        size_t length;
        if (!rxvm_find_nul_field((const unsigned char *)source->string,
                                 source->string_len, rxvm_get_int(op1R), &offset, &length)) {
            SET_SIGNAL(RXSIGNAL_OUT_OF_RANGE);
        }
        else if (!rxvm_binary_field_is_valid_utf8(source->string + offset, length)) {
            SET_SIGNAL(RXSIGNAL_UNICODE_ERROR);
        }
        else {
            int result = rxvm_compare_bytes((const unsigned char *)source->string + offset, length,
                                            (const unsigned char *)op3S->string, op3S->string_len);
            REG_RETURN_INT(result)
        }
    }
    DISPATCH;

    /* ------------------------------------------------------------------------------------
     *  SETBYTE_REG_REG_REG  op1[op2] = op3
     *  -----------------------------------------------------------------------------------
     */

)

RXVM_HANDLER(SETBYTE_REG_REG_REG, VM_ADVANCE(3);
    DEBUG("TRACE - SETBYTE R%d,R%d,R%d\n", (int)REG_IDX(1), (int)REG_IDX(2), (int)REG_IDX(3));
    {
        rxinteger idx = rxvm_get_int(op2R);
        rxinteger byte_val = rxvm_get_int(op3R);
        if (idx < 0 || (size_t)idx >= rxvm_bin_len(op1R) ||
            byte_val < 0 || byte_val > 255) {
            SET_SIGNAL(RXSIGNAL_OUT_OF_RANGE);
        }
        else if (rxvm_binary_ensure_writable(op1R) != 0) {
            SET_SIGNAL_MSG(RXSIGNAL_FAILURE, "Out of memory");
        }
        else {
            rxvm_mutable_bin_ptr(op1R)[(size_t)idx] = (char)(unsigned char)byte_val;
            clear_vm_private_flags(op1R);
        }
    }
    DISPATCH;

/* ------------------------------------------------------------------------------------
 *  BCONCAT_REG_REG_REG  op1 = op2 || op3
 *  -----------------------------------------------------------------------------------
 */

)

RXVM_HANDLER(BCONCAT_REG_REG_REG, VM_ADVANCE(3);
    DEBUG("TRACE - BCONCAT R%d,R%d,R%d\n", (int)REG_IDX(1), (int)REG_IDX(2), (int)REG_IDX(3));
    if (concat_binary(op1R, op2R, op3R) != 0) {
        SET_SIGNAL_MSG(RXSIGNAL_FAILURE, "Out of memory");
    }
    DISPATCH;

/* ------------------------------------------------------------------------------------
 *  BAPPEND_REG_REG  op1 = op1 || op2
 *  -----------------------------------------------------------------------------------
 */

)

RXVM_HANDLER(BAPPEND_REG_REG, VM_ADVANCE(2);
    DEBUG("TRACE - BAPPEND R%d,R%d\n", (int)REG_IDX(1), (int)REG_IDX(2));
    if (append_binary_value(op1R, op2R) != 0) {
        SET_SIGNAL_MSG(RXSIGNAL_FAILURE, "Out of memory");
    }
    DISPATCH;

/* ------------------------------------------------------------------------------------
 *  BSLICE_REG_REG_REG_REG  op1 = op2[op3..op3 + op4)
 *  -----------------------------------------------------------------------------------
 */

)

RXVM_HANDLER(BSLICE_REG_REG_REG_REG, VM_ADVANCE(4);
    DEBUG("TRACE - BSLICE R%d,R%d,R%d,R%d\n", (int)REG_IDX(1), (int)REG_IDX(2),
          (int)REG_IDX(3), (int)REG_IDX(4));
    {
        rxinteger start = rxvm_get_int(op3R);
        rxinteger len = rxvm_get_int(op4R);
        if (len < 0) {
            SET_SIGNAL(RXSIGNAL_OUT_OF_RANGE);
        }
        else if (slice_binary(op1R, op2R,
                              start < 0 ? 0u : (size_t)start,
                              (size_t)len) != 0) {
            SET_SIGNAL_MSG(RXSIGNAL_FAILURE, "Out of memory");
        }
    }
    DISPATCH;

/* ------------------------------------------------------------------------------------
 *  BUPDATE_REG_REG_REG  overlay op3 into op1 at byte offset op2
 *  -----------------------------------------------------------------------------------
 */

)

RXVM_HANDLER(BUPDATE_REG_REG_REG, VM_ADVANCE(3);
    DEBUG("TRACE - BUPDATE R%d,R%d,R%d\n", (int)REG_IDX(1), (int)REG_IDX(2), (int)REG_IDX(3));
    {
        rxinteger raw_offset = rxvm_get_int(op2R);
        size_t dst_len = rxvm_bin_len(op1R);
        if (raw_offset < 0 || (size_t)raw_offset > dst_len) {
            SET_SIGNAL(RXSIGNAL_OUT_OF_RANGE);
        }
        else {
            size_t offset = (size_t)raw_offset;
            size_t src_len = rxvm_bin_len(op3R);
            if (src_len > dst_len - offset) {
                SET_SIGNAL(RXSIGNAL_OUT_OF_RANGE);
            }
            else if (src_len && rxvm_binary_ensure_writable(op1R) != 0) {
                SET_SIGNAL_MSG(RXSIGNAL_FAILURE, "Out of memory");
            }
            else {
                if (src_len) {
                    memmove(rxvm_mutable_bin_ptr(op1R) + offset, rxvm_bin_ptr(op3R), src_len);
                }
                clear_vm_private_flags(op1R);
            }
        }
    }
    DISPATCH;

/* ------------------------------------------------------------------------------------
 *  CONCCHAR_REG_REG_REG  op1=op2[op3]                                pej 27 August 2021
 *  -----------------------------------------------------------------------------------
 */

)

RXVM_HANDLER(CONCCHAR_REG_REG_REG, VM_ADVANCE(3);
            DEBUG("TRACE - CONCCHAR R%zu R%zu R%zu\n", REG_IDX(1), REG_IDX(2),REG_IDX(3));
            {
                rxinteger idx = rxvm_get_int(op3R);
                rxinteger len;
                value char_holder = {0};
                RXVM_UTF8_ONLY(
                int ch = 0;
                REQUIRE_VALID_UTF8_REGISTER(op2R);
                )
                GETSTRLEN(len, op2R)
                if (idx < 0 || idx >= len) {
                    RXVM_SIGNAL_INSTRUCTION_ERROR(RXSIGNAL_OUT_OF_RANGE,
                                                  "CONCCHAR character index out of range");
                }
                RXVM_UTF8_ONLY(
                ch = string_get_codepoint_at(op2R, (size_t)idx);
                set_int(&char_holder, ch);
                )
                RXVM_BYTE_ONLY(
                set_int(&char_holder, (unsigned char)rxvm_str_ptr(op2R)[(size_t)idx]);
                )
                string_concat_char(op1R, &char_holder);
            }
            DISPATCH;

/* ------------------------------------------------------------------------------------
 *  TRANSCHAR_REG_REG_REG  replace op1 if it is in op3-list by char in op2-list pej 7 November 2021
 *  -----------------------------------------------------------------------------------
 */

)

RXVM_HANDLER(TRANSCHAR_REG_REG_REG, VM_ADVANCE(3);
            DEBUG("TRACE - TRANSCHAR R%zu R%zu R%zu\n", REG_IDX(1), REG_IDX(2),REG_IDX(3));
            {
                rxinteger val = rxvm_get_int(op1R);
                rxinteger len, out_len, i;
                int ch;

                REQUIRE_VALID_UTF8_REGISTERS_2(op2R, op3R);
                GETSTRLEN(out_len, op2R)
                GETSTRLEN(len, op3R)

                for (i = 0; i < len; i++) {
                    GETSTRCHAR(ch, op3R, i)
                    if (val == ch) {
                        if (i >= out_len) {
                            RXVM_SIGNAL_INSTRUCTION_ERROR(
                                    RXSIGNAL_OUT_OF_RANGE,
                                    "TRANSCHAR replacement table shorter than match table");
                        }
                        GETSTRCHAR(ch, op2R, i)
                        val = ch;
                        break;
                    }
                }
                REG_RETURN_INT(val)
            }
            DISPATCH;

/* ------------------------------------------------------------------------------------
 *  DROPCHAR_REG_REG_REG  removes characters contained in op3-list pej 19 November 2021
 *  -----------------------------------------------------------------------------------
 */

)

RXVM_HANDLER(DROPCHAR_REG_REG_REG, VM_ADVANCE(3);
            DEBUG("TRACE - DROPCHAR R%zu R%zu R%zu\n", REG_IDX(1), REG_IDX(2),REG_IDX(3));
            {
                rxinteger i, len1, len2;
                int found;
                int ch2, ch3;
                value char_holder = {0};
                REQUIRE_VALID_UTF8_REGISTERS_2(op2R, op3R);
                GETSTRLEN(len1, op2R)
                GETSTRLEN(len2, op3R)
                if (len2 == 0) len2 = (rxinteger) rxvm_str_len(op3R);
                for (i = 0; i < len1; i++) {
                    rxinteger j;
                    GETSTRCHAR(ch2, op2R, i)
                    found = 0;
                    for (j = 0; j < len2; j++) {
                        GETSTRCHAR(ch3, op3R, j)
                        if (ch2 == ch3) {
                            found = 1;  // found drop char
                            break;
                        }
                    }
                    if (found == 1) continue;
                    set_int(&char_holder, ch2);
                    string_concat_char(op1R, &char_holder);
                }
            }
            DISPATCH;

/* ------------------------------------------------------------------------------------
 *  SUBSTRING_REG_REG_REG_REG op1 = op2[op3..op3 + op4) by character
 * ----------------------------------------------------------------------------------- */


)

RXVM_HANDLER(SUBSTRING_REG_REG_REG_REG, VM_ADVANCE(4);
            DEBUG("TRACE - SUBSTRING R%zu R%zu R%zu R%zu\n", REG_IDX(1), REG_IDX(2),
                  REG_IDX(3), REG_IDX(4));
            {
                rxinteger start = rxvm_get_int(op3R);
                rxinteger length = rxvm_get_int(op4R);
                REQUIRE_VALID_UTF8_REGISTER(op2R);
                if (length <= 0) {
                    PUTSTRLEN(op1R, 0);
                } else {
                    if (string_slice_at(op1R, op2R,
                                        start < 0 ? 0u : (size_t)start,
                                        (size_t)length) != 0) {
                        SET_SIGNAL_MSG(RXSIGNAL_FAILURE, "Out of memory");
                    }
                }
            }
            DISPATCH;

/* ------------------------------------------------------------------------------------
*  SUBSTCUT_REG_REG_REG op1=substr(op1,,op2) cuts off after op2   pej 13 November 2021
*  -----------------------------------------------------------------------------------
*/

)

RXVM_HANDLER(SUBSTCUT_REG_REG, VM_ADVANCE(2);
            DEBUG("TRACE - SUBSTCUT R%zu R%zu\n", REG_IDX(1), REG_IDX(2));

        /* input parm op2 defines how many leading codepoints remain in the string */
           REQUIRE_VALID_UTF8_REGISTER(op1R);
           string_truncate_chars(op1R, rxvm_get_int(op2R) <= 0 ? 0u : (size_t)rxvm_get_int(op2R));
           DISPATCH;

/* ------------------------------------------------------------------------------------
 *  PADSTR_REG_REG_REG op1=op2(repeated op3 times)                 pej 13 November 2021
 *  requires in op2R the codepoint of the character
 *  -----------------------------------------------------------------------------------
 */

)

RXVM_HANDLER(PADSTR_REG_REG_REG, VM_ADVANCE(3);
            DEBUG("TRACE - PADSTR R%zu R%zu R%zu\n", REG_IDX(1), REG_IDX(2),REG_IDX(3));
            {
                rxinteger count = rxvm_get_int(op3R);
                rxinteger i;
                for (i = 0; i < count; i++) {
                    string_concat_char(op1R, op2R);
                }
             }
            DISPATCH;

/* ------------------------------------------------------------------------------------
 *  CNOP Dummy instruction for testing purposes                     pej 11 November 2021
 *  -----------------------------------------------------------------------------------
 */

)

RXVM_HANDLER(CNOP, VM_ADVANCE(0);
        DEBUG("TRACE - CNOP\n");
        DISPATCH;
/* ------------------------------------------------------------------------------------
 *  find substring in string                                           pej 27 June 2025
 *  the initial offset is in R1: it is 1-based
 *  returned is the offset 1-based both for better performance in calling REXX scripts
 *  In UTF builds, both the input and output positions are codepoint-based.
 *  0 means nothing found
 *  -----------------------------------------------------------------------------------
 */

)

RXVM_HANDLER(STRPOS_REG_REG_REG, VM_ADVANCE(3);
            DEBUG("TRACE - STRPOS R%zu R%zu R%zu\n", REG_IDX(1), REG_IDX(2),REG_IDX(3));
            {
                const char *charpos;
                rxinteger start_pos = op1RI;
                size_t start_offset;
                size_t needle_length;
                size_t hay_length;
                const char *hay_ptr;
                const char *needle_ptr;

                REQUIRE_VALID_UTF8_REGISTERS_2(op2R, op3R);
                if (start_pos <= 0) {
                    REG_RETURN_INT(0);
                } else {
                    hay_length = rxvm_str_len(op3R);
                    hay_ptr = rxvm_str_ptr(op3R);
                    RXVM_UTF8_ONLY(
                    start_offset = (size_t)(start_pos - 1);
                    if (start_offset >= rxvm_str_chars(op3R)) {
                        start_offset = hay_length;
                    } else {
                        start_offset = string_seek_char_byte_pos(op3R, start_offset);
                    }
                    )
                    RXVM_BYTE_ONLY(
                    start_offset = (size_t)(start_pos - 1);
                    )
                    if (start_offset >= hay_length) {
                        REG_RETURN_INT(0);
                    } else {
                        needle_length = rxvm_str_len(op2R);
                        needle_ptr = rxvm_str_ptr(op2R);
                        charpos = NULL;
                        if (needle_length == 0) {
                            charpos = hay_ptr + start_offset;
                        } else if (needle_length <= hay_length - start_offset) {
                            const char *candidate = hay_ptr + start_offset;
                            const char *last = hay_ptr + hay_length - needle_length;
                            while (candidate <= last) {
                                candidate = (const char *)memchr(
                                        candidate,
                                        (unsigned char)needle_ptr[0],
                                        (size_t)(last - candidate + 1));
                                if (!candidate) break;
                                if (memcmp(candidate, needle_ptr,
                                           needle_length) == 0) {
                                    charpos = candidate;
                                    break;
                                }
                                ++candidate;
                            }
                        }
                        if (!charpos) {
                            REG_RETURN_INT(0);
                        } else {
                            RXVM_UTF8_ONLY(
                            size_t character_offset = 0;
                            (void)utf8nvalid_count(
                                    hay_ptr,
                                    (size_t)(charpos - hay_ptr),
                                    &character_offset);
                            REG_RETURN_INT((rxinteger)(character_offset + 1));
                            )
                            RXVM_BYTE_ONLY(
                            REG_RETURN_INT((rxinteger)(charpos - hay_ptr) + 1);
                            )
                        }
                    }
                }
            }
            DISPATCH;

/*
 *   APPENDCHAR_REG_REG Append Concat Char op2 (as int) on op1
 */

)

RXVM_HANDLER(APPENDCHAR_REG_REG, VM_ADVANCE(2);
            DEBUG("TRACE - APPENDCHAR R%zu R%zu\n", REG_IDX(1),
                  REG_IDX(2));
            string_concat_char(op1R, op2R);
            DISPATCH;

/*
 *   APPEND_REG_REG Append string op2 on op1
 */

)

RXVM_HANDLER(APPEND_REG_REG, VM_ADVANCE(2);
            DEBUG("TRACE - APPEND R%zu R%zu\n", REG_IDX(1),
                  REG_IDX(2));
            string_append(op1R, op2R);
            DISPATCH;

/*
 *   SAPPEND_REG_REG Append with space string op2 on op1
 */

)

RXVM_HANDLER(SAPPEND_REG_REG, VM_ADVANCE(2);
            DEBUG("TRACE - SAPPEND R%zu R%zu\n", REG_IDX(1),
                  REG_IDX(2));
            string_sappend(op1R, op2R);
            DISPATCH;

/*
 *   STRLEN_REG_REG String Length op1 = length(op2)
 */

)

RXVM_HANDLER(STRLEN_REG_REG, VM_ADVANCE(2);
            DEBUG("TRACE - STRLEN R%zu R%zu\n", REG_IDX(1),
                  REG_IDX(2));
            REQUIRE_VALID_UTF8_REGISTER(op2R);
            RXVM_UTF8_ONLY(
            set_int(op1R, (rxinteger)rxvm_str_chars(op2R));
            )
            RXVM_BYTE_ONLY(
            set_int(op1R, (rxinteger)rxvm_str_len(op2R));
            )
            DISPATCH;

/*
 * SETTPMASK_REG_REG_INT masked replace of source-writable status flags
 */

)

RXVM_HANDLER(SETFLAGS_REG_REG_INT, VM_ADVANCE(3);
            DEBUG("TRACE - SETFLAGS R%d R%d %d\n", (int)REG_IDX(1), (int)REG_IDX(2), (int)op3I);
            op1R->status.all_type_flags =
                RXFLAGS_PUBLIC_MASKED_REPLACE(op1R->status.all_type_flags,
                                              (uint32_t)rxvm_get_int(op2R),
                                              (uint32_t)op3I);
            if (__builtin_expect((op1R->status.all_type_flags & RXFLAG_HEAP_HANDLE) != 0u, 0)) {
                stack_frame *hf__ = current_frame;
                context->heap_handles_ever_used = 1u;
                while (hf__) {
                    hf__->reference_lifetime_flags |= RXVM_FRAME_HEAP_HANDLE_DIRTY;
                    hf__ = hf__->parent;
                }
            }
            DISPATCH;

/*
 * SETTP_REG_INT sets externally writable register status flags
 */

)

RXVM_HANDLER(SETFLAGS_REG_INT, VM_ADVANCE(2);
            DEBUG("TRACE - SETTP R%d %d\n", (int)REG_IDX(1), (int)op2I);
            op1R->status.all_type_flags = RXFLAGS_PUBLIC_WRITE(op1R->status.all_type_flags, (uint32_t)op2I);
            if (__builtin_expect((op1R->status.all_type_flags & RXFLAG_HEAP_HANDLE) != 0u, 0)) {
                stack_frame *hf__ = current_frame;
                context->heap_handles_ever_used = 1u;
                while (hf__) {
                    hf__->reference_lifetime_flags |= RXVM_FRAME_HEAP_HANDLE_DIRTY;
                    hf__ = hf__->parent;
                }
            }
            DISPATCH;

/*
 * GETANDTP_REG_REG_INT get readable register status flags with mask
 */

)

RXVM_HANDLER(GETFLAGS_REG_REG_INT, VM_ADVANCE(3);
            DEBUG("TRACE - GETANDTP R%d R%d %d\n", (int)REG_IDX(1), (int)REG_IDX(2), (int)op3I);
            set_int(op1R, (rxinteger)((op2R->status.all_type_flags & RXFLAG_READABLE_MASK) & (uint32_t)op3I));
            DISPATCH;

/*
 * BRTPANDT_ID_REG_INT if op2 readable status flags & op3 true then goto op1
*/

)

RXVM_HANDLER(BRFLAGS_ID_REG_INT, VM_ADVANCE(3);
            DEBUG("TRACE - BRTPANDT_ID_REG_INT 0x%x R%d %d\n",
                  (unsigned int)REG_IDX(1),
                  (int)REG_IDX(2),(int)op3I);
            if ((op2R->status.all_type_flags & RXFLAG_READABLE_MASK) & (uint32_t)op3I) {
                VM_SELECT_INDEX(REG_IDX(1), RXVM_TRANSITION_BRANCH);

            }
            DISPATCH;
/* ------------------------------------------------------------------------------------
 *  IRAND_REG_REG Random Number with seed register                 pej 27 February 2022
 *   op1=irand(op2)
 *  -----------------------------------------------------------------------------------
 */

)

/* Preprocessor conditionals must stay outside RXVM_HANDLER arguments. */
#ifdef CREXX_VM_NO_CLOCK
#define RXVM_INITIAL_RANDOM_SEED()                                             \
    do {                                                                       \
        SET_SIGNAL_MSG(RXSIGNAL_NOT_IMPLEMENTED,                               \
                       "Automatic random seeding needs a clock service");      \
        DISPATCH;                                                              \
    } while (0)
#else
#define RXVM_INITIAL_RANDOM_SEED()                                             \
    do {                                                                       \
        initSeed = (time((time_t *) 0) % (3600 * 24));                           \
    } while (0)
#endif

#undef RXVM_INITIAL_RANDOM_SEED

RXVM_HANDLER(RXVERS_REG, VM_ADVANCE(1);
    DEBUG("TRACE - RXVERS R%d\n", (int) REG_IDX(1));
    {
        char compile_date[9];
        char vers[256];
        const char *platform;
        const char *bits;

        platform = RXVM_PLATFORM_NAME;

        bits = sizeof(void *) == 4 ? "32" : "64";
        rxvm_format_compile_date(compile_date);

        snprintf(vers, sizeof(vers), "%s %s %s %s", platform, bits, crexx_build_display, compile_date);

        set_null_string(op1R, vers);
    }
    DISPATCH;

/* ------------------------------------------------------------------------------------
 * rxhash returns the conventional 32-bit FNV-1a hash of the first op3 bytes of op2.
 * The requested byte count is clamped to the available UTF-8 payload.
 * -----------------------------------------------------------------------------------
 */

)

RXVM_HANDLER(RXHASH_REG_REG_REG, VM_ADVANCE(3);
            DEBUG("TRACE - RXHASH R%d R%d R%d \n", (int)REG_IDX(1),(int)REG_IDX(2),(int)REG_IDX(3));

    {
        uint32_t hash = UINT32_C(2166136261);
        size_t i;
        size_t len;
        size_t slen;
        const char *sptr;
        rxinteger requested_len = rxvm_get_int(op3R);

        REQUIRE_VALID_UTF8_REGISTER(op2R);
        slen = rxvm_str_len(op2R);
        sptr = rxvm_str_ptr(op2R);

        if (requested_len <= 0) {
            len = 0;
        }
        else if ((uint64_t)requested_len > (uint64_t)slen) {
            len = slen;
        }
        else {
            len = (size_t)requested_len;
        }

        for (i = 0; i < len; i++) {
            hash ^= (uint8_t)sptr[i];
            hash *= UINT32_C(16777619);
        }

        set_int(op1R, (rxinteger)hash);
     }
     DISPATCH;
    /* File IO functions - mapped to C90 functions */

    /* fopen - op1 file*(int) = fopen filename op2(string) mode op3(string) */

)

#ifdef CREXX_VM_NO_FS_IO
RXVM_HANDLER(FOPEN_REG_REG_REG, VM_ADVANCE(3);
    SET_SIGNAL_MSG(RXSIGNAL_NOT_IMPLEMENTED, "File stream instructions are not supported in this build");
    DISPATCH;
)
RXVM_HANDLER(FCLOSE_REG_REG, VM_ADVANCE(2);
    SET_SIGNAL_MSG(RXSIGNAL_NOT_IMPLEMENTED, "File stream instructions are not supported in this build");
    DISPATCH;
)
RXVM_HANDLER(FFLUSH_REG_REG, VM_ADVANCE(2);
    SET_SIGNAL_MSG(RXSIGNAL_NOT_IMPLEMENTED, "File stream instructions are not supported in this build");
    DISPATCH;
)
RXVM_HANDLER(FREADB_REG_REG_REG, VM_ADVANCE(3);
    SET_SIGNAL_MSG(RXSIGNAL_NOT_IMPLEMENTED, "File stream instructions are not supported in this build");
    DISPATCH;
)
RXVM_HANDLER(FREADLINE_REG_REG, VM_ADVANCE(2);
    SET_SIGNAL_MSG(RXSIGNAL_NOT_IMPLEMENTED, "File stream instructions are not supported in this build");
    DISPATCH;
)
#else
RXVM_HANDLER(FOPEN_REG_REG_REG, VM_ADVANCE(3);
        DEBUG("TRACE - FOPEN R%zu,R%zu,R%zu\n", REG_IDX(1), REG_IDX(2), REG_IDX(3));
        {
            char* filename = reg2nullstring(op2R);
            char* mode = reg2nullstring(op3R);

            // If the filename is "stdout", "stderr", or "stdin" we use the C runtime's handle
            if (strcmp(filename, "stdout") == 0) {
                set_int(op1R, (rxinteger)(uintptr_t)stdout);
            } else if (strcmp(filename, "stderr") == 0) {
                set_int(op1R, (rxinteger)(uintptr_t)stderr);
            } else if (strcmp(filename, "stdin") == 0) {
                set_int(op1R, (rxinteger)(uintptr_t)stdin);
            } else {
                set_int(op1R, (rxinteger)(uintptr_t)rxvm_private_fopen(filename, mode));
            }
            free(filename);
            free(mode);
        }
        DISPATCH;

    /* fclose - op1 rc(int) = fclose op2 file*(int) */

)

RXVM_HANDLER(FCLOSE_REG_REG, VM_ADVANCE(2);
        DEBUG("TRACE - FCLOSE R%zu,R%zu\n", REG_IDX(1), REG_IDX(2));
        set_int(op1R, fclose((FILE*)(uintptr_t)rxvm_get_int(op2R)));
        DISPATCH;

    /* fflush - op1 rc(int) = fflush op2 file*(int) */

)

RXVM_HANDLER(FFLUSH_REG_REG, VM_ADVANCE(2);
        DEBUG("TRACE - FFLUSH R%zu,R%zu\n", REG_IDX(1), REG_IDX(2));
        set_int(op1R, rxvm_console_flush(context, (FILE*)(uintptr_t)rxvm_get_int(op2R)));
        DISPATCH;

    /* freadb - op1(binary) = fread op2 file*(int) op3 bytes(int) */

)

RXVM_HANDLER(FREADB_REG_REG_REG, VM_ADVANCE(3);
        DEBUG("TRACE - FREADB R%zu,R%zu,R%zu\n", REG_IDX(1), REG_IDX(2), REG_IDX(3));
        {
            rxinteger req_bytes = rxvm_get_int(op3R);
            FILE *stream = (FILE *)(uintptr_t)rxvm_get_int(op2R);
            if (req_bytes < 0) {
                SET_SIGNAL_MSG(RXSIGNAL_FAILURE, "Invalid binary read size");
            }
            else if (req_bytes == 0) {
                if (prep_binary_buffer(op1R, 0) != 0) SET_SIGNAL_MSG(RXSIGNAL_FAILURE, "Out of memory");
            }
            else if (reserve_binary_buffer(op1R, (size_t)req_bytes) != 0) {
                SET_SIGNAL_MSG(RXSIGNAL_FAILURE, "Out of memory");
            }
            else {
                op1R->u.bin.box->length = fread(rxvm_mutable_bin_ptr(op1R), 1, (size_t)req_bytes, stream);
                clear_vm_private_flags(op1R);
            }
        }
        DISPATCH;

    /* freadline - op1 (string) = read until newline op2 file*(int) */

)

RXVM_HANDLER(FREADLINE_REG_REG, VM_ADVANCE(2);
        DEBUG("TRACE - FREADLINE R%zu,R%zu\n", REG_IDX(1), REG_IDX(2));
    {
        int ch;
        rxinteger stream_int = rxvm_get_int(op2R);
        FILE *stream = (FILE*)(uintptr_t)stream_int;

        prep_string_buffer(op1R, 0u);
        rxvm_value_set_string_length_known(op1R, 0u);
        string_cache_reset(op1R);

        if (stream_int == 0) {
            // no file - raise error
            SET_SIGNAL_MSG(RXSIGNAL_FAILURE, "File not open");
        }

        else {
            /* Read until EOF or newline */
            while ((ch = RXVM_UTF8_ONLY(platform_text_getc(stream))
                         RXVM_BYTE_ONLY(fgetc(stream))) != EOF) {

                /* End of line detection (LF) */
                if (ch == '\n') {
                    /*
                     * Do not probe beyond an interactive/still-open stdin
                     * line. The probe blocks until a second byte arrives,
                     * making linein(stdin) require an extra Return.
                     */
                    if (stream != stdin) {
                        ch = fgetc(stream);
                        if (ch != EOF) ungetc(ch, stream);
                        else if (rxvm_str_len(op1R) == 0) clearerr(stream);
                    }
                    break;
                }

                /* End of line detection (CR LF, or CR (old macs) */
                if (ch == '\r') {
                    if (stream != stdin) {
                        ch = fgetc(stream);
                        if (ch == '\n') {
                            ch = fgetc(stream);
                            if (ch != EOF) ungetc(ch, stream);
                            else if (rxvm_str_len(op1R) == 0) clearerr(stream);
                        }
                        else if (ch != EOF) ungetc(ch, stream);
                    }
                    break;
                }

                {
                    rxvm_string_metric next_length =
                            rxvm_value_string_size_add_or_fail(
                            rxvm_str_len(op1R), 1u);
                    extend_string_buffer_metric(op1R, next_length);
                    rxvm_mutable_str_ptr(op1R)[next_length - 1u] = (char)ch;
                }
            }
        }
        }
        RXVM_UTF8_ONLY(
        {
            size_t chars = 0;
            clear_string_normalization_certificates(op1R);
            if (validate_utf8_bytes(rxvm_str_ptr(op1R), rxvm_str_len(op1R), &chars) != 0) {
                clear_utf8_flags(op1R);
                SET_SIGNAL_MSG(RXSIGNAL_UNICODE_ERROR, "Invalid UTF-8 in text file read");
            } else {
                rxvm_value_set_string_chars_known(op1R, chars);
                string_cache_reset(op1R);
                if (chars == rxvm_str_len(op1R))
                    mark_ascii_string_valid_count(op1R);
                else mark_utf8_valid_count(op1R);
            }
        }
        )
        RXVM_BYTE_ONLY(
        clear_utf8_flags(op1R);
        clear_string_normalization_certificates(op1R);
        )
        DISPATCH;

    /* freadbyte - op1 (int) = read byte op2 file*(int) */

)
#endif /* !CREXX_VM_NO_FS_IO */


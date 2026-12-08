/*
 * cREXX License (MIT)
 *
 * Copyright (c) 2020-2026 Adrian Sutherland, Peter Jacob, René Jansen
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

/*
 * Built-in primary RXVM decimal engine and ABI-3 rxvmplugin implementation
 * using Mike Cowlishaw's decNumber library.
 *
 * Separated from mc_decimal.c's REGISTER_DECIMAL_PLUGIN TU so librxvml.a +
 * libdecnumber.a satisfy direct built-in rxvm_mc_* references even when a
 * custom embedder links an alternate manual decimal plugin archive (such as
 * rxvm_db_decimal_manual.a).
 */

#include <math.h>
#include <string.h>
#include <stdio.h>
#include <stdlib.h>
#include "platform.h"
#include "rxvmplugin.h"
#include "mc_decimal.h"
#include "decNumber.h"
#include "decNumberLocal.h"

typedef struct mc_private_context {
    decContext ctx; /* Must stay at offset 0 for ABI-3 private_context stability */
    int32_t synced_digits;
    int synced_standard;
    char signal_buffer[128];
} mc_private_context;

static inline decContext *mc_ensure_synced(decplugin *plugin) {
    mc_private_context *priv = (mc_private_context *)plugin->base.private_context;
    const numeric_context *nc = plugin->num_context;
    if (nc) {
        int32_t d = (int32_t)nc->digits;
        int std = (int)nc->standard;
        if (priv->synced_digits != d || priv->synced_standard != std) {
            priv->ctx.digits = d;
            priv->synced_digits = d;
            priv->synced_standard = std;
            if (std == NUMERIC_STANDARD_COMMON) {
                priv->ctx.clamp = 1;
                priv->ctx.round = DEC_ROUND_HALF_EVEN;
            } else {
                priv->ctx.clamp = 0;
                priv->ctx.round = DEC_ROUND_HALF_UP;
            }
        }
    } else if (priv->synced_digits != DEFAULT_NUMERIC_DIGITS ||
               priv->synced_standard != NUMERIC_STANDARD_COMMON) {
        priv->ctx.digits = DEFAULT_NUMERIC_DIGITS;
        priv->ctx.clamp = 1;
        priv->ctx.round = DEC_ROUND_HALF_EVEN;
        priv->synced_digits = DEFAULT_NUMERIC_DIGITS;
        priv->synced_standard = NUMERIC_STANDARD_COMMON;
    }
    return &priv->ctx;
}

/* Distinct sync entrypoints distinguish the built-in primary engine from an
 * external/dynamic -p rxvm_mc_decimal plugin across all platforms & linkers. */
static void builtin_syncNumericContext(decplugin *plugin) {
    (void)mc_ensure_synced(plugin);
}

static void plugin_syncNumericContext(decplugin *plugin) {
    (void)mc_ensure_synced(plugin);
}

int rxvm_mc_is_builtin_plugin(const decplugin *plugin) {
    return plugin != NULL && plugin->syncNumericContext == builtin_syncNumericContext;
}

static void report_dec_error(decplugin *plugin, decContext *dec_context, uint32_t errors) {
    mc_private_context *priv = (mc_private_context *)plugin->base.private_context;

    if (errors & (DEC_Conversion_syntax | DEC_Invalid_operation)) {
        plugin->base.signal_number = RXSIGNAL_CONVERSION_ERROR;
    } else if (errors & DEC_Division_by_zero) {
        plugin->base.signal_number = RXSIGNAL_DIVISION_BY_ZERO;
    } else if (errors & (DEC_Overflow | DEC_Underflow)) {
        plugin->base.signal_number = RXSIGNAL_OVERFLOW_UNDERFLOW;
    } else {
        plugin->base.signal_number = RXSIGNAL_ERROR;
    }
    snprintf(priv->signal_buffer, sizeof(priv->signal_buffer),
             "decNumber: %s", decContextStatusToString(dec_context));
    plugin->base.signal_string = priv->signal_buffer;
    dec_context->status = 0;
}

static inline void check_signal_fast(decplugin *plugin, decContext *dec_context) {
    uint32_t status = dec_context->status;
    plugin->base.signal_number = 0;
    plugin->base.signal_string = NULL;
    if (status) {
        if (status & DEC_Errors) {
            report_dec_error(plugin, dec_context, status & DEC_Errors);
            return;
        }
        dec_context->status = 0;
    }
}

/* Calculate the size of the decNumber */
static inline size_t getRequiredDecNumberSize(size_t digits) {
    if (digits <= DECNUMDIGITS) {
        return sizeof(decNumber);
    }
    size_t units = (digits + DECDPUN - 1u) / DECDPUN;
    return sizeof(decNumber) + ((units - DECNUMUNITS) * sizeof(decNumberUnit));
}

/* Ensure that the decNumber sidecar is big enough to hold the number.
 * Fast-paths pre-allocated capacity hits inline without indirect reserve_decimal call. */
static inline void EnsureCapacity(decplugin *plugin, value *number, size_t digits) {
    size_t size = getRequiredDecNumberSize(digits);
    rxvm_decimal_metadata *header = rxvm_value_decimal_header_from_data(number->decimal_value);
    if (header && size <= header->capacity) {
        header->length = size;
        return;
    }
    if (!plugin->reserve_decimal(number, size))
        RX_PANIC_OOM("reserve mc_decimal sidecar payload", size,
                     "decimal value");
}

/* Get the number of digits in the rxvmplugin context */
static size_t getDigits(decplugin *plugin) {
    return (size_t)((decContext *)(plugin->base.private_context))->digits;
}

static inline size_t required_string_size_ctx(const decContext *context, const value *number) {
    size_t digits = context->digits > 0 ? (size_t)context->digits : 0u;

    if (number && number->decimal_value &&
        rxvm_value_decimal_length(number) != 0) {
        const decNumber *dn = (const decNumber *)number->decimal_value;
        if (dn->digits > 0 && (size_t)dn->digits > digits) {
            digits = (size_t)dn->digits;
        }
    }
    return digits > SIZE_MAX - 14u ? SIZE_MAX : digits + 14u;
}

static size_t getRequiredStringSize(decplugin *plugin, const value *number) {
    return required_string_size_ctx((const decContext *)plugin->base.private_context, number);
}

size_t rxvm_mc_required_string_size(decplugin *plugin, const value *number) {
    const decContext *context = mc_ensure_synced(plugin);
    return required_string_size_ctx(context, number);
}

static size_t decNumberToCREXXString_len(decplugin *plugin, decContext *context,
                                         decNumber *number, char *buffer) {
    numeric_context *num_context = plugin->num_context;
    numeric_form form = num_context ? num_context->form : DEFAULT_NUMERIC_FORM;
    case_type casetype = num_context ? num_context->casetype : DEFAULT_NUMERIC_CASE;

    #define LOWER_THRESHOLD (-5)
    #define CONVERSION_BUFFER_LEN 100
    char conversion_buffer[CONVERSION_BUFFER_LEN];

    int32_t exponent;
    int32_t precision = context->digits;
    int32_t upper_threshold = precision - 1;

    if (number->exponent == 0) {
        exponent = number->digits - 1;
        if (exponent >= LOWER_THRESHOLD && exponent <= upper_threshold) {
            decNumberToString(number, buffer);
            return strlen(buffer);
        }
    }

    decNumberNormalize(number, number, context);
    exponent = number->exponent;

    if (exponent >= LOWER_THRESHOLD && exponent <= upper_threshold) {
        size_t bufferSize = (size_t)context->digits + 14u;
        if (bufferSize > CONVERSION_BUFFER_LEN) {
            char *temp_buffer = (char *)malloc(bufferSize);
            if (!temp_buffer) {
                RX_PANIC_OOM("malloc mc_decimal format buffer", bufferSize, "decimal format");
            }
            if (form == NUMERIC_FORM_ENGINEERING)
                decNumberToEngString(number, temp_buffer);
            else
                decNumberToString(number, temp_buffer);
            plugin->number_to_simple_format(temp_buffer, buffer);
            free(temp_buffer);
        } else {
            if (form == NUMERIC_FORM_ENGINEERING)
                decNumberToEngString(number, conversion_buffer);
            else
                decNumberToString(number, conversion_buffer);
            plugin->number_to_simple_format(conversion_buffer, buffer);
        }
    } else {
        if (form == NUMERIC_FORM_ENGINEERING)
            decNumberToEngString(number, buffer);
        else
            decNumberToString(number, buffer);
    }

    char *p = buffer;
    if (casetype == CASE_LOWER) {
        for (; *p; p++) {
            if (*p == 'E') *p = 'e';
        }
    } else if (casetype == CASE_UPPER) {
        for (; *p; p++) {
            if (*p == 'e') *p = 'E';
        }
    } else {
        p += strlen(buffer);
    }
    return (size_t)(p - buffer);
}

static void decimalFromString(decplugin *plugin, value *result, const char *string) {
    decContext *context = (decContext *)(plugin->base.private_context);
    EnsureCapacity(plugin, result, (size_t)context->digits);
    decNumberFromString(result->decimal_value, string, context);
    check_signal_fast(plugin, context);
}

void rxvm_mc_from_string(decplugin *plugin, value *result, const char *string) {
    decContext *context = mc_ensure_synced(plugin);
    EnsureCapacity(plugin, result, (size_t)context->digits);
    decNumberFromString(result->decimal_value, string, context);
    check_signal_fast(plugin, context);
}

static size_t decimalToString_impl(decplugin *plugin, decContext *context,
                                   const value *number, char *string) {
    decNumber *dn = number->decimal_value;
    size_t len;

    plugin->base.signal_number = 0;
    plugin->base.signal_string = NULL;

    if (!dn || rxvm_value_decimal_length(number) == 0) {
        memcpy(string, "nan", 4);
        return 3u;
    }

    if (decNumberIsInfinite(dn)) {
        if (dn->bits & DECNEG) {
            memcpy(string, "-inf", 5);
            len = 4u;
        } else {
            memcpy(string, "inf", 4);
            len = 3u;
        }
    } else if (decNumberIsNaN(dn)) {
        memcpy(string, "nan", 4);
        len = 3u;
    } else {
        len = decNumberToCREXXString_len(plugin, context, dn, string);
    }
    context->status = 0;
    plugin->base.signal_number = 0;
    plugin->base.signal_string = NULL;
    return len;
}

static void decimalToString(decplugin *plugin, const value *number, char *string) {
    decContext *context = (decContext *)(plugin->base.private_context);
    (void)decimalToString_impl(plugin, context, number, string);
}

size_t rxvm_mc_to_string_len(decplugin *plugin, const value *number, char *string) {
    decContext *context = mc_ensure_synced(plugin);
    return decimalToString_impl(plugin, context, number, string);
}

static void decimalFromInt(decplugin *plugin, value *result, const rxinteger val) {
    decContext *context = (decContext *)(plugin->base.private_context);
    plugin->base.signal_number = 0;
    plugin->base.signal_string = NULL;
    context->status = 0;
    EnsureCapacity(plugin, result, (size_t)context->digits);
    decNumberFromInt64(result->decimal_value, val);
    context->status = 0;
}

void rxvm_mc_from_int(decplugin *plugin, value *result, rxinteger input) {
    decContext *context = mc_ensure_synced(plugin);
    plugin->base.signal_number = 0;
    plugin->base.signal_string = NULL;
    context->status = 0;
    EnsureCapacity(plugin, result, (size_t)context->digits);
    decNumberFromInt64(result->decimal_value, input);
    context->status = 0;
}

static void decimalToInt(decplugin *plugin, const value *number, rxinteger *integer) {
    decContext *context = (decContext *)(plugin->base.private_context);
    *integer = decNumberToInt64(number->decimal_value, context);
    check_signal_fast(plugin, context);
}

void rxvm_mc_to_int(decplugin *plugin, const value *number, rxinteger *integer) {
    decContext *context = mc_ensure_synced(plugin);
    *integer = decNumberToInt64(number->decimal_value, context);
    check_signal_fast(plugin, context);
}

static void decimalFromDouble_impl(decplugin *plugin, decContext *context,
                                   value *result, double input) {
    char buffer[32];
    EnsureCapacity(plugin, result, (size_t)context->digits);
    decNumber *dn = result->decimal_value;

    if (isnan(input)) {
        decNumberZero(dn);
        dn->bits |= DECNAN;
        plugin->base.signal_number = 0;
        plugin->base.signal_string = NULL;
        return;
    }

    if (isinf(input)) {
        decNumberZero(dn);
        dn->bits |= DECINF;
        if (signbit(input)) dn->bits |= DECNEG;
        plugin->base.signal_number = 0;
        plugin->base.signal_string = NULL;
        return;
    }

    if (input == 0.0) {
        decNumberZero(dn);
        if (signbit(input)) dn->bits |= DECNEG;
        plugin->base.signal_number = 0;
        plugin->base.signal_string = NULL;
        return;
    }

    snprintf(buffer, sizeof(buffer), "%.16g", input);
    decNumberFromString(dn, buffer, context);
    check_signal_fast(plugin, context);
}

static void decimalFromDouble(decplugin *plugin, value *result, double input) {
    decimalFromDouble_impl(plugin, (decContext *)plugin->base.private_context, result, input);
}

void rxvm_mc_from_double(decplugin *plugin, value *result, double input) {
    decimalFromDouble_impl(plugin, mc_ensure_synced(plugin), result, input);
}

static void decimalToDouble_impl(decplugin *plugin, decContext *context,
                                 const value *input, double *result) {
    char stack_buf[96];
    decNumber *dn = input->decimal_value;

    if (dn->bits & DECNAN) {
        *result = NAN;
        plugin->base.signal_number = 0;
        plugin->base.signal_string = NULL;
        return;
    }

    if (dn->bits & DECINF) {
        *result = (dn->bits & DECNEG) ? -INFINITY : INFINITY;
        plugin->base.signal_number = 0;
        plugin->base.signal_string = NULL;
        return;
    }

    if (decNumberIsZero(dn)) {
        *result = (dn->bits & DECNEG) ? -0.0 : 0.0;
        plugin->base.signal_number = 0;
        plugin->base.signal_string = NULL;
        return;
    }

    size_t bufferSize = required_string_size_ctx(context, input);
    char *buffer = (bufferSize <= sizeof(stack_buf)) ? stack_buf : (char *)malloc(bufferSize);
    if (buffer == NULL) {
        RX_PANIC_OOM("malloc mc_decimal double conversion buffer", bufferSize, "decimal value");
    }

    decNumberToString(dn, buffer);
    *result = strtod(buffer, NULL);
    if (buffer != stack_buf) free(buffer);
    check_signal_fast(plugin, context);
}

static void decimalToDouble(decplugin *plugin, const value *input, double *result) {
    decimalToDouble_impl(plugin, (decContext *)plugin->base.private_context, input, result);
}

void rxvm_mc_to_double(decplugin *plugin, const value *input, double *result) {
    decimalToDouble_impl(plugin, mc_ensure_synced(plugin), input, result);
}

static inline decNumber *mc_parse_literal(decContext *context, const char *lit,
                                          decNumber *local_buf) {
    size_t digits = (size_t)context->digits;
    decNumber *dn = (digits <= DECNUMDIGITS)
        ? local_buf
        : (decNumber *)malloc(getRequiredDecNumberSize(digits));
    if (!dn) {
        RX_PANIC_OOM("malloc mc_decimal literal buffer",
                     getRequiredDecNumberSize(digits), "decimal literal");
    }
    decNumberFromString(dn, lit, context);
    return dn;
}

static void decimalAdd(decplugin *plugin, value *result, const value *op1, const value *op2) {
    decContext *context = (decContext *)(plugin->base.private_context);
    EnsureCapacity(plugin, result, (size_t)context->digits);
    decNumberAdd(result->decimal_value, op1->decimal_value, op2->decimal_value, context);
    check_signal_fast(plugin, context);
}

void rxvm_mc_add(decplugin *plugin, value *result, const value *op1, const value *op2) {
    decContext *context = mc_ensure_synced(plugin);
    EnsureCapacity(plugin, result, (size_t)context->digits);
    decNumberAdd(result->decimal_value, op1->decimal_value, op2->decimal_value, context);
    check_signal_fast(plugin, context);
}

void rxvm_mc_add_lit(decplugin *plugin, value *result, const value *op1, const char *lit) {
    decContext *context = mc_ensure_synced(plugin);
    decNumber lit_buf;
    decNumber *rhs = mc_parse_literal(context, lit, &lit_buf);
    EnsureCapacity(plugin, result, (size_t)context->digits);
    decNumberAdd(result->decimal_value, op1->decimal_value, rhs, context);
    if (rhs != &lit_buf) free(rhs);
    check_signal_fast(plugin, context);
}

static void decimalSub(decplugin *plugin, value *result, const value *op1, const value *op2) {
    decContext *context = (decContext *)(plugin->base.private_context);
    EnsureCapacity(plugin, result, (size_t)context->digits);
    decNumberSubtract(result->decimal_value, op1->decimal_value, op2->decimal_value, context);
    check_signal_fast(plugin, context);
}

void rxvm_mc_sub(decplugin *plugin, value *result, const value *op1, const value *op2) {
    decContext *context = mc_ensure_synced(plugin);
    EnsureCapacity(plugin, result, (size_t)context->digits);
    decNumberSubtract(result->decimal_value, op1->decimal_value, op2->decimal_value, context);
    check_signal_fast(plugin, context);
}

void rxvm_mc_sub_lit(decplugin *plugin, value *result, const value *op1, const char *lit) {
    decContext *context = mc_ensure_synced(plugin);
    decNumber lit_buf;
    decNumber *rhs = mc_parse_literal(context, lit, &lit_buf);
    EnsureCapacity(plugin, result, (size_t)context->digits);
    decNumberSubtract(result->decimal_value, op1->decimal_value, rhs, context);
    if (rhs != &lit_buf) free(rhs);
    check_signal_fast(plugin, context);
}

void rxvm_mc_rsub_lit(decplugin *plugin, value *result, const char *lit, const value *op2) {
    decContext *context = mc_ensure_synced(plugin);
    decNumber lit_buf;
    decNumber *lhs = mc_parse_literal(context, lit, &lit_buf);
    EnsureCapacity(plugin, result, (size_t)context->digits);
    decNumberSubtract(result->decimal_value, lhs, op2->decimal_value, context);
    if (lhs != &lit_buf) free(lhs);
    check_signal_fast(plugin, context);
}

static void decimalMul(decplugin *plugin, value *result, const value *op1, const value *op2) {
    decContext *context = (decContext *)(plugin->base.private_context);
    EnsureCapacity(plugin, result, (size_t)context->digits);
    decNumberMultiply(result->decimal_value, op1->decimal_value, op2->decimal_value, context);
    check_signal_fast(plugin, context);
}

void rxvm_mc_mul(decplugin *plugin, value *result, const value *op1, const value *op2) {
    decContext *context = mc_ensure_synced(plugin);
    EnsureCapacity(plugin, result, (size_t)context->digits);
    decNumberMultiply(result->decimal_value, op1->decimal_value, op2->decimal_value, context);
    check_signal_fast(plugin, context);
}

void rxvm_mc_mul_lit(decplugin *plugin, value *result, const value *op1, const char *lit) {
    decContext *context = mc_ensure_synced(plugin);
    decNumber lit_buf;
    decNumber *rhs = mc_parse_literal(context, lit, &lit_buf);
    EnsureCapacity(plugin, result, (size_t)context->digits);
    decNumberMultiply(result->decimal_value, op1->decimal_value, rhs, context);
    if (rhs != &lit_buf) free(rhs);
    check_signal_fast(plugin, context);
}

static void decimalDiv(decplugin *plugin, value *result, const value *op1, const value *op2) {
    decContext *context = (decContext *)(plugin->base.private_context);
    EnsureCapacity(plugin, result, (size_t)context->digits);
    decNumberDivide(result->decimal_value, op1->decimal_value, op2->decimal_value, context);
    check_signal_fast(plugin, context);
}

void rxvm_mc_div(decplugin *plugin, value *result, const value *op1, const value *op2) {
    decContext *context = mc_ensure_synced(plugin);
    EnsureCapacity(plugin, result, (size_t)context->digits);
    decNumberDivide(result->decimal_value, op1->decimal_value, op2->decimal_value, context);
    check_signal_fast(plugin, context);
}

void rxvm_mc_div_lit(decplugin *plugin, value *result, const value *op1, const char *lit) {
    decContext *context = mc_ensure_synced(plugin);
    decNumber lit_buf;
    decNumber *rhs = mc_parse_literal(context, lit, &lit_buf);
    EnsureCapacity(plugin, result, (size_t)context->digits);
    decNumberDivide(result->decimal_value, op1->decimal_value, rhs, context);
    if (rhs != &lit_buf) free(rhs);
    check_signal_fast(plugin, context);
}

void rxvm_mc_rdiv_lit(decplugin *plugin, value *result, const char *lit, const value *op2) {
    decContext *context = mc_ensure_synced(plugin);
    decNumber lit_buf;
    decNumber *lhs = mc_parse_literal(context, lit, &lit_buf);
    EnsureCapacity(plugin, result, (size_t)context->digits);
    decNumberDivide(result->decimal_value, lhs, op2->decimal_value, context);
    if (lhs != &lit_buf) free(lhs);
    check_signal_fast(plugin, context);
}

static int classic_power_whole(const decNumber *number) {
    int remaining;
    int unit = 0;
    uInt val;
    if (decNumberIsSpecial(number)) return 0;
    if (decNumberIsZero(number) || number->exponent >= 0) return 1;
    remaining = -number->exponent;
    if (remaining >= number->digits) return 0;
    while (remaining > 0) {
        int count = remaining < DECDPUN ? remaining : DECDPUN;
        val = number->lsu[unit++];
        while (count--) {
            if (val % 10) return 0;
            val /= 10;
            remaining--;
        }
    }
    return 1;
}

static int classic_power_odd(const decNumber *number) {
    int shift;
    uInt val;
    if (number->exponent > 0 || decNumberIsZero(number)) return 0;
    shift = -number->exponent;
    val = number->lsu[shift / DECDPUN];
    shift %= DECDPUN;
    while (shift--) val /= 10;
    return (int)(val % 2);
}

static void classic_large_power(decplugin *plugin, decContext *context, value *result,
                                const decNumber *base, const decNumber *power) {
    decContext work = *context;
    decNumber two, one, comparison;
    value exponent = {0}, accumulator = {0}, quotient = {0}, residue = {0};
    unsigned char *bits = NULL;
    size_t count = 0, capacity;
    int length = power->digits + power->exponent;
    int invert = decNumberIsNegative(power);
    uInt status = 0;
    decNumberFromInt32(&one, 1);
    if ((int64_t)length > (int64_t)context->digits + 10 &&
        (int64_t)length > (int64_t)base->digits + 10) {
        decNumberCompare(&comparison, base, &one, context);
        if (decNumberIsNegative(base)) {
            decNumberFromInt32(&one, -1);
            decNumberCompare(&comparison, base, &one, context);
            invert = !invert;
        }
        status = (decNumberIsNegative(&comparison) != invert) ? DEC_Underflow : DEC_Overflow;
        context->status |= status;
        decNumberZero(result->decimal_value);
        check_signal_fast(plugin, context);
        return;
    }
    work.digits = context->digits + length + 1;
    work.status = 0;
    capacity = (size_t)length * 4 + 1;
    bits = (unsigned char *)malloc(capacity);
    if (!bits) RX_PANIC_OOM("Classic power bits", capacity, "whole exponent");
    EnsureCapacity(plugin, &exponent,
                   (size_t)(power->digits > work.digits ? power->digits : work.digits));
    EnsureCapacity(plugin, &accumulator, (size_t)work.digits);
    EnsureCapacity(plugin, &quotient, (size_t)work.digits);
    EnsureCapacity(plugin, &residue, (size_t)work.digits);
    decNumberCopy(exponent.decimal_value, power);
    ((decNumber *)exponent.decimal_value)->bits &= ~DECNEG;
    decNumberFromInt32(&two, 2);
    while (!decNumberIsZero((decNumber *)exponent.decimal_value)) {
        decNumberRemainder(residue.decimal_value, exponent.decimal_value, &two, &work);
        bits[count++] = !decNumberIsZero((decNumber *)residue.decimal_value);
        decNumberDivideInteger(quotient.decimal_value, exponent.decimal_value, &two, &work);
        decNumberCopy(exponent.decimal_value, quotient.decimal_value);
    }
    decNumberFromInt32(accumulator.decimal_value, 1);
    while (count) {
        if (bits[--count]) decNumberMultiply(accumulator.decimal_value,
                                             accumulator.decimal_value, base, &work);
        if (work.status & DEC_Errors) break;
        if (count) decNumberMultiply(accumulator.decimal_value,
                                     accumulator.decimal_value, accumulator.decimal_value, &work);
        if (work.status & DEC_Errors) break;
    }
    if (!(work.status & DEC_Errors) && invert) {
        decNumberFromInt32(&one, 1);
        decNumberDivide(accumulator.decimal_value, &one, accumulator.decimal_value, &work);
    }
    context->status |= work.status & DEC_Errors;
    decNumberPlus(result->decimal_value, accumulator.decimal_value, context);
    plugin->release_value_storage(&exponent);
    plugin->release_value_storage(&accumulator);
    plugin->release_value_storage(&quotient);
    plugin->release_value_storage(&residue);
    free(bits);
    check_signal_fast(plugin, context);
}

static void decimalPow_dn(decplugin *plugin, decContext *context, value *result,
                          const decNumber *base, const decNumber *exponent) {
    EnsureCapacity(plugin, result, (size_t)context->digits);
    if (plugin->num_context && plugin->num_context->standard == NUMERIC_STANDARD_CLASSIC) {
        decNumber one, comparison;
        if (!classic_power_whole(exponent)) {
            context->status |= DEC_Invalid_operation;
            decNumberZero(result->decimal_value);
            ((decNumber *)result->decimal_value)->bits |= DECNAN;
            check_signal_fast(plugin, context);
            return;
        }
        decNumberFromInt32(&one, 1);
        decNumberCompare(&comparison, base, &one, context);
        if (decNumberIsZero(exponent) || decNumberIsZero(&comparison)) {
            decNumberFromInt32(result->decimal_value, 1);
            check_signal_fast(plugin, context);
            return;
        }
        if (decNumberIsZero(base)) {
            decNumberZero(result->decimal_value);
            if (decNumberIsNegative(exponent))
                context->status |= DEC_Division_by_zero;
            check_signal_fast(plugin, context);
            return;
        }
        decNumberFromInt32(&one, -1);
        decNumberCompare(&comparison, base, &one, context);
        if (decNumberIsZero(&comparison)) {
            decNumberFromInt32(result->decimal_value, classic_power_odd(exponent) ? -1 : 1);
            check_signal_fast(plugin, context);
            return;
        }
        if (exponent->digits + exponent->exponent > 9) {
            classic_large_power(plugin, context, result, base, exponent);
            return;
        }
    }
    decNumberPower(result->decimal_value, base, exponent, context);
    check_signal_fast(plugin, context);
}

static void decimalPow(decplugin *plugin, value *result, const value *op1, const value *op2) {
    decContext *context = (decContext *)(plugin->base.private_context);
    decimalPow_dn(plugin, context, result, op1->decimal_value, op2->decimal_value);
}

void rxvm_mc_pow(decplugin *plugin, value *result, const value *op1, const value *op2) {
    decContext *context = mc_ensure_synced(plugin);
    decimalPow_dn(plugin, context, result, op1->decimal_value, op2->decimal_value);
}

void rxvm_mc_pow_lit(decplugin *plugin, value *result, const value *op1, const char *lit) {
    decContext *context = mc_ensure_synced(plugin);
    decNumber lit_buf;
    decNumber *rhs = mc_parse_literal(context, lit, &lit_buf);
    if (context->status & DEC_Errors) {
        EnsureCapacity(plugin, result, (size_t)context->digits);
        decNumberZero(result->decimal_value);
        ((decNumber *)result->decimal_value)->bits |= DECNAN;
        if (rhs != &lit_buf) free(rhs);
        check_signal_fast(plugin, context);
        return;
    }
    decimalPow_dn(plugin, context, result, op1->decimal_value, rhs);
    if (rhs != &lit_buf) free(rhs);
}

void rxvm_mc_rpow_lit(decplugin *plugin, value *result, const char *lit, const value *op2) {
    decContext *context = mc_ensure_synced(plugin);
    decNumber lit_buf;
    decNumber *lhs = mc_parse_literal(context, lit, &lit_buf);
    if (context->status & DEC_Errors) {
        EnsureCapacity(plugin, result, (size_t)context->digits);
        decNumberZero(result->decimal_value);
        ((decNumber *)result->decimal_value)->bits |= DECNAN;
        if (lhs != &lit_buf) free(lhs);
        check_signal_fast(plugin, context);
        return;
    }
    decimalPow_dn(plugin, context, result, lhs, op2->decimal_value);
    if (lhs != &lit_buf) free(lhs);
}

static void decimalNeg(decplugin *plugin, value *result, const value *op1) {
    decContext *context = (decContext *)(plugin->base.private_context);
    if (op1 != result) EnsureCapacity(plugin, result, (size_t)context->digits);
    decNumberMinus(result->decimal_value, op1->decimal_value, context);
    check_signal_fast(plugin, context);
}

void rxvm_mc_neg(decplugin *plugin, value *result, const value *op1) {
    decContext *context = mc_ensure_synced(plugin);
    if (op1 != result) EnsureCapacity(plugin, result, (size_t)context->digits);
    decNumberMinus(result->decimal_value, op1->decimal_value, context);
    check_signal_fast(plugin, context);
}

static inline size_t getComparisonDigits_ctx(const decplugin *plugin, const decContext *context) {
    size_t digits = (size_t)context->digits;
    const numeric_context *num_context = plugin->num_context;

    if (num_context && num_context->fuzz > 0) {
        int requested_digits = num_context->digits - num_context->fuzz;
        if (requested_digits < 1) requested_digits = 1;
        if ((size_t)requested_digits < digits) digits = (size_t)requested_digits;
    }
    return digits;
}

static decNumber *comparisonNumber(size_t digits, decNumber *local) {
    if (digits <= DECNUMDIGITS) return local;
    decNumber *number = (decNumber *)malloc(getRequiredDecNumberSize(digits));
    if (!number) {
        RX_PANIC_OOM("malloc mc_decimal comparison value",
                     getRequiredDecNumberSize(digits), "decimal comparison value");
    }
    return number;
}

static inline int dec_compare_result_to_int(const decNumber *result) {
    if (result->bits & DECSPECIAL) return 0;
    if (result->lsu[0] == 0) return 0;
    return (result->bits & DECNEG) ? -1 : 1;
}

static int decimalCompareNumbers(decplugin *plugin, decContext *context,
                                 const decNumber *op1, const decNumber *op2) {
    int32_t arithmetic_digits = context->digits;
    size_t comparison_digits = getComparisonDigits_ctx(plugin, context);
    decNumber result;
    int cmp;

    if (comparison_digits == (size_t)arithmetic_digits) {
        decNumberCompareSignal(&result, op1, op2, context);
        cmp = dec_compare_result_to_int(&result);
        check_signal_fast(plugin, context);
        return cmp;
    }

    decNumber left_buffer;
    decNumber right_buffer;
    decNumber *left = comparisonNumber(comparison_digits, &left_buffer);
    decNumber *right = comparisonNumber(comparison_digits, &right_buffer);
    context->digits = (int32_t)comparison_digits;
    decNumberPlus(left, op1, context);
    decNumberPlus(right, op2, context);
    decNumberCompareSignal(&result, left, right, context);
    cmp = dec_compare_result_to_int(&result);
    context->digits = arithmetic_digits;

    if (left != &left_buffer) free(left);
    if (right != &right_buffer) free(right);
    check_signal_fast(plugin, context);
    return cmp;
}

static int decimalCompare(decplugin *plugin, const value *op1, const value *op2) {
    decContext *context = (decContext *)(plugin->base.private_context);
    return decimalCompareNumbers(plugin, context, op1->decimal_value, op2->decimal_value);
}

int rxvm_mc_compare(decplugin *plugin, const value *op1, const value *op2) {
    decContext *context = mc_ensure_synced(plugin);
    return decimalCompareNumbers(plugin, context, op1->decimal_value, op2->decimal_value);
}

static int decimalCompareString_impl(decplugin *plugin, decContext *context,
                                     const value *op1, const char *op2) {
    decNumber buffer;
    decNumber *op2dn = mc_parse_literal(context, op2, &buffer);
    int cmp = decimalCompareNumbers(plugin, context, op1->decimal_value, op2dn);
    if (op2dn != &buffer) {
        free(op2dn);
    }
    return cmp;
}

static int decimalCompareString(decplugin *plugin, const value *op1, const char *op2) {
    decContext *context = (decContext *)(plugin->base.private_context);
    return decimalCompareString_impl(plugin, context, op1, op2);
}

int rxvm_mc_compare_string(decplugin *plugin, const value *op1, const char *op2) {
    decContext *context = mc_ensure_synced(plugin);
    return decimalCompareString_impl(plugin, context, op1, op2);
}

static void trim_numeric_trailing_zeros(char *str, char *end_ptr) {
    if (end_ptr <= str)
        return;

    char *dot = strchr(str, '.');
    if (!dot)
        return;

    char *end = end_ptr - 1;
    while (end > dot && *end == '0') {
        *end = '\0';
        end--;
    }
    if (end == dot) {
        *end = '\0';
    }
}

static void decimalExtract(decplugin *plugin, char *coefficient, rxinteger *exponent, value *decimal) {
    const Unit *up;
    char *c = coefficient;
    uInt u, pow;
    Int cut;
    (void)plugin;

    decNumber *dn = decimal->decimal_value;
    if (decNumberIsNaN(dn)) {
        memcpy(coefficient, "nan", 4);
        *exponent = 0;
        return;
    }
    if (decNumberIsInfinite(dn)) {
        if (dn->bits & DECNEG) {
            memcpy(coefficient, "-inf", 5);
        } else {
            memcpy(coefficient, "inf", 4);
        }
        *exponent = 0;
        return;
    }

    if (decNumberIsZero(dn) || dn->digits == 0) {
        memcpy(coefficient, "0", 2);
        *exponent = 0;
        return;
    }

    *exponent = dn->exponent + dn->digits - 1;

    if (dn->bits & DECNEG) *c++ = '-';

    up = dn->lsu + D2U(dn->digits) - 1;
    cut = MSUDIGITS(dn->digits) - 1;
    u = *up;
    TODIGIT(u, cut, c, pow);
    c++;
    cut--;

    if (dn->digits > 1) {
        *c++ = '.';
    }

    for (; cut >= 0; c++, cut--) {
        TODIGIT(u, cut, c, pow);
    }

    cut = DECDPUN - 1;
    up--;
    for (; up >= dn->lsu; up--) {
        u = *up;
        for (; cut >= 0; c++, cut--) {
            TODIGIT(u, cut, c, pow);
        }
        cut = DECDPUN - 1;
    }
    *c = '\0';

    trim_numeric_trailing_zeros(coefficient, c);
}

void rxvm_mc_extract(decplugin *plugin, char *coefficient, rxinteger *exponent, value *decimal) {
    (void)mc_ensure_synced(plugin);
    decimalExtract(plugin, coefficient, exponent, decimal);
}

static int decimalIsZero(decplugin *plugin, const value *number) {
    decNumber *dn = number->decimal_value;
    plugin->base.signal_number = 0;
    plugin->base.signal_string = NULL;
    return decNumberIsZero(dn);
}

int rxvm_mc_is_zero(decplugin *plugin, const value *number) {
    decNumber *dn = number->decimal_value;
    plugin->base.signal_number = 0;
    plugin->base.signal_string = NULL;
    return decNumberIsZero(dn);
}

static void decimalTruncate(decplugin *plugin, value *result, const value *op1) {
    decContext *context = (decContext *)(plugin->base.private_context);
    EnsureCapacity(plugin, result, (size_t)context->digits);
    enum rounding rounding_value = decContextGetRounding(context);
    decContextSetRounding(context, DEC_ROUND_DOWN);
    decNumberToIntegralValue(result->decimal_value, op1->decimal_value, context);
    decContextSetRounding(context, rounding_value);
    check_signal_fast(plugin, context);
}

static void decimalRound(decplugin *plugin, value *result, const value *op1) {
    decContext *context = (decContext *)(plugin->base.private_context);
    EnsureCapacity(plugin, result, (size_t)context->digits);
    decNumberToIntegralValue(result->decimal_value, op1->decimal_value, context);
    check_signal_fast(plugin, context);
}

static void destroy_decplugin(rxvm_plugin *plugin) {
    free(plugin->private_context);
    free(plugin);
}

static rxvm_plugin *create_mc_decplugin(void (*sync_fn)(decplugin *)) {
    mc_private_context *priv = (mc_private_context *)calloc(1u, sizeof(mc_private_context));
    if (!priv) {
        RX_PANIC_OOM("calloc mc_decimal private_context", sizeof(mc_private_context), "mc_decimal");
    }
    decContext *context = &priv->ctx;
    decContextDefault(context, DEC_INIT_BASE);
    context->traps = 0;
    context->digits = DECNUMDIGITS;
    priv->synced_digits = -1;
    priv->synced_standard = -1;

    decplugin *plugin = (decplugin *)malloc(sizeof(decplugin));
    if (!plugin) {
        free(priv);
        RX_PANIC_OOM("malloc mc_decimal decplugin", sizeof(decplugin), "mc_decimal");
    }
    plugin->base.type = RXVM_PLUGIN_DECIMAL;
    plugin->base.signal_number = RXSIGNAL_NONE;
    plugin->base.signal_string = NULL;
    plugin->base.private_context = context;
    plugin->base.name = "mcdecimal";
    plugin->base.version = "Plugin:0.1 Library:3.64";
    plugin->base.description = "Decimal Plugin using Mike Cowlishaw's decNumber library";
    plugin->base.free = destroy_decplugin;
    plugin->syncNumericContext = sync_fn;
    plugin->getDigits = getDigits;
    plugin->getRequiredStringSize = getRequiredStringSize;
    plugin->decimalFromString = decimalFromString;
    plugin->decimalToString = decimalToString;
    plugin->decimalFromInt = decimalFromInt;
    plugin->decimalToInt = decimalToInt;
    plugin->decimalFromDouble = decimalFromDouble;
    plugin->decimalToDouble = decimalToDouble;
    plugin->decimalAdd = decimalAdd;
    plugin->decimalSub = decimalSub;
    plugin->decimalMul = decimalMul;
    plugin->decimalDiv = decimalDiv;
    plugin->decimalPow = decimalPow;
    plugin->decimalNeg = decimalNeg;
    plugin->decimalCompare = decimalCompare;
    plugin->decimalCompareString = decimalCompareString;
    plugin->decimalExtract = decimalExtract;
    plugin->decimalIsZero = decimalIsZero;
    plugin->decimalTruncate = decimalTruncate;
    plugin->decimalRound = decimalRound;

    return (rxvm_plugin *)plugin;
}

rxvm_plugin *rxvm_mc_new_builtin_decplugin(void) {
    return create_mc_decplugin(builtin_syncNumericContext);
}

rxvm_plugin *rxvm_mc_new_plugin_decplugin(void) {
    return create_mc_decplugin(plugin_syncNumericContext);
}

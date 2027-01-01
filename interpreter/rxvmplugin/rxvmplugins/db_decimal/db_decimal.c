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
 * Description: This file contains the implementation of the rxvmplugin plugin using
 *              platform-specific long double precision floating point numbers.
*/

#define RXVM_PLUGIN dbnumber

#include <ctype.h>
#include <errno.h>
#include <math.h>
#include <float.h>
#include <string.h>
#include <stdio.h>
#include <stdlib.h>

#include "platform.h"
#include "rxvmplugin.h"

/* Private Context */
typedef struct dbcontext {
    size_t digits;
    size_t max_digits;
} dbcontext;

#include <math.h>  // Ensure math.h is included before using math_errhandling

/* Check if the compiler supports C99 or later */
#if defined(__STDC_VERSION__) && __STDC_VERSION__ >= 199901L
/* C99 or later */
#if defined(MATH_ERRNO) && (math_errhandling & MATH_ERRNO)
#define USE_ERRNO 1
#else
#define USE_ERRNO 0
#endif
#else
/* C90 or earlier */
#define USE_ERRNO 0
#endif

// Macro to clear errno if it is used
#if USE_ERRNO
    #define CLEAR_ERRNO errno = 0
#else
    #define CLEAR_ERRNO
#endif

/* ABI 3 sync: cache effective values only; preserve diagnostics, not addresses. */
static void syncNumericContext(decplugin *plugin) {
    numeric_context default_context = {DEFAULT_NUMERIC_DIGITS, DEFAULT_NUMERIC_FUZZ, DEFAULT_NUMERIC_FORM, DEFAULT_NUMERIC_CASE, NUMERIC_STANDARD_COMMON};

    numeric_context *num_context = plugin->num_context;
    if (!num_context) {
        num_context = &default_context;
    }

    if (num_context->digits > ((dbcontext*)(plugin->base.private_context))->max_digits)
        ((dbcontext*)(plugin->base.private_context))->digits = ((dbcontext*)(plugin->base.private_context))->max_digits; /* Max for this double implementation */
    else
        ((dbcontext*)(plugin->base.private_context))->digits = num_context->digits;
}

// Note that signal_string is set to a static buffer in the check_signal function (or NULL)
static void check_signal(decplugin *plugin, long double value) {
    plugin->base.signal_number = 0;
    plugin->base.signal_string = NULL;

    // Detect the long double errors
#if USE_ERRNO
    if (errno == ERANGE) {
        plugin->base.signal_number = RXSIGNAL_OVERFLOW_UNDERFLOW;
        plugin->base.signal_string = "Overflow/Underflow";
        errno = 0; // Clear errno
        return;
    }
    if (errno == EDOM) {
        plugin->base.signal_number = RXSIGNAL_DIVISION_BY_ZERO;
        plugin->base.signal_string = "Divide by zero or domain error";
        errno = 0; // Clear errno
        return;
    }
#else
    if (value == HUGE_VALL || value == -HUGE_VALL) {
        plugin->base.signal_number = RXSIGNAL_DIVISION_BY_ZERO;
        plugin->base.signal_string = "Divide by zero";
        return;
    }
    if (value == LDBL_MAX || value == -LDBL_MAX) {
        plugin->base.signal_number = RXSIGNAL_OVERFLOW_UNDERFLOW;
        plugin->base.signal_string = "Overflow/Underflow";
        return;
    }
    if (value == LDBL_MIN || value == -LDBL_MIN) {
        plugin->base.signal_number = RXSIGNAL_OVERFLOW_UNDERFLOW;
        plugin->base.signal_string = "Overflow/Underflow";
        return;
    }
    if (isnan(value)) {
        plugin->base.signal_number = RXSIGNAL_CONVERSION_ERROR;
        plugin->base.signal_string = "Invalid operation";
        return;
    }
    if (value == 0.0 && signbit(value)) {
        plugin->base.signal_number = RXSIGNAL_DIVISION_BY_ZERO;
        plugin->base.signal_string = "Negative zero";
        return;
    }
#endif
}

// Precompute 10^decimal_digits to avoid repeated computation
static const long double powers_of_10[] = {
    1.0L, 10.0L, 100.0L, 1000.0L, 10000.0L,
    100000.0L, 1000000.0L, 10000000.0L, 100000000.0L,
    1000000000.0L, 10000000000.0L, 100000000000.0L,
    1000000000000.0L, 10000000000000.0L, 100000000000000.0L,
    1000000000000000.0L, 10000000000000000.0L,
    100000000000000000.0L, 1000000000000000000.0L
};

static numeric_standard getNumericStandard(decplugin *plugin) {
    if (plugin->num_context &&
        plugin->num_context->standard == NUMERIC_STANDARD_CLASSIC) {
        return NUMERIC_STANDARD_CLASSIC;
    }
    return NUMERIC_STANDARD_COMMON;
}

static size_t getComparisonDigits(decplugin *plugin) {
    size_t digits = ((dbcontext*)(plugin->base.private_context))->digits;
    numeric_context *num_context = plugin->num_context;

    if (num_context && num_context->fuzz > 0) {
        int requested_digits = num_context->digits - num_context->fuzz;
        if (requested_digits < 1) requested_digits = 1;
        if ((size_t)requested_digits < digits) digits = (size_t)requested_digits;
    }
    return digits;
}

/* C roundl() is half away from zero.  Common REXX requires half-even, while
 * Classic REXX retains the half-up/away behavior. */
static long double round_scaled(long double value, numeric_standard standard) {
    long double lower;
    long double fraction;

    if (standard == NUMERIC_STANDARD_CLASSIC) return roundl(value);

    lower = floorl(value);
    fraction = value - lower;
    if (fraction < 0.5L) return lower;
    if (fraction > 0.5L) return lower + 1.0L;
    if (fmodl(lower, 2.0L) == 0.0L) return lower;
    return lower + 1.0L;
}


// Rounding a long double to a given number of significant digits
static long double round_decimal_with_tie(long double value, size_t significant_digits,
                                          numeric_standard standard, int exact_half_tie) {
    // NaN is preserved for the caller's normal decimal signal handling.
    if (isnan(value)) {
        return value;
    }
    // Check for overflow
    if (value == HUGE_VALL || value == LDBL_MAX) {
        return HUGE_VALL;
    }
    if (value == -HUGE_VALL || value == -LDBL_MAX) {
        return -HUGE_VALL;
    }
    // Special case for 0 or -0
    if (value == 0.0L) {
        return value;
    }

    // Determine the exponent (base 10) of the value - we need to be careful about binary rounding
    // Get a provisional exponent from log10
    long double abs_value = fabsl(value);
    long double log_val = log10l(abs_value);
    int exponent = (int) floorl(log_val);

    // Compare back
    // Calculate 10^exponent using powers_of_10[] if the exponent is between -18 and 18, otherwise use powl()
    long double power;
    if (exponent == 0) {
        power = 1.0L;
    }
    else if (exponent > 0 && exponent <= 18) {
        power = powers_of_10[exponent];
    }
    else if (exponent < 0 && exponent >= -18) {
        power = 1.0L / powers_of_10[-exponent];
    }
    else {
        power = powl(10.0L, (long double)exponent);
    }
    // If abs_value is actually less than that power, it means a log10 overshot
    if (abs_value < power) {
        exponent--;
    }
    int exponent_shift = (int)(significant_digits) - 1 - exponent;

    /* - Clamping seens unecessary
    // Clamping to avoid overflow
#define CLAMP 4900
    if (exponent_shift > CLAMP) {
        // If exponent_shift > CLAMP the result effectively becomes 0 after scaling, so we just return 0.0 with the sign
        return (value > 0.0L) ? 0.0L : -0.0L;
    } else if (exponent_shift < -CLAMP) {
        // If exponent_shift < -CLAMPresult effectively is the unchanged 'value'
        return value;
    }
    */

    // Calculate a scaling factor:
    // We shift the decimal so 'roundl' will act on 'significant_digits' digits
    // Calculate multiplier = 10^exponent using powers_of_10[] if the exponent is between -18 and 18, otherwise use powl()
    long double multiplier;
    if (exponent_shift > 0) {
        if (exponent_shift <= 18) {
            multiplier = powers_of_10[exponent_shift];
        }
        else {
            multiplier = powl(10.0L, (long double)exponent_shift);
        }
    }
    else {
        if (exponent_shift >= -18) {
            multiplier = 1.0L / powers_of_10[-exponent_shift];
        }
        else {
            multiplier = 1.0L / powl(10.0L, (long double)-exponent_shift);
        }
    }

    // Scale the value
    long double scaled = value * multiplier;

    /* Decimal text can identify an exact half before strtold/scaling moves it
     * by a binary ULP. Do not infer ties for other binary values. */
    if (exact_half_tie) scaled = floorl(scaled) + 0.5L;

    // Round to the nearest integer
    long double rounded = round_scaled(scaled, standard);

    // Scale back to the original magnitude
    return rounded / multiplier;
}

static long double round_decimal(long double value, size_t significant_digits,
                                 numeric_standard standard) {
    return round_decimal_with_tie(value, significant_digits, standard, 0);
}

/* Exponents move the radix point but do not change significant-digit order.
 * Restrict this hint to decimal text consumed by strtold, retaining its existing
 * parsing boundary and binary/hex behavior. */
static int decimal_text_half_tie(const char *text, const char *end, size_t digits) {
    const char *p = text;
    size_t significant = 0;
    int started = 0, radix = 0, half = 0;
    while (p < end && isspace((unsigned char)*p)) ++p;
    if (p < end && (*p == '+' || *p == '-')) ++p;
    for (; p < end; ++p) {
        if (*p == '.' && !radix) { radix = 1; continue; }
        if (*p < '0' || *p > '9') break;
        if (!started && *p == '0') continue;
        started = 1;
        ++significant;
        if (significant == digits + 1) half = *p == '5';
        else if (significant > digits + 1 && *p != '0') half = 0;
    }
    if (p < end && (*p == 'e' || *p == 'E')) {
        ++p;
        if (p < end && (*p == '+' || *p == '-')) ++p;
        if (p == end) return 0;
        for (; p < end && *p >= '0' && *p <= '9'; ++p) {}
    }
    return p == end && half;
}

/* Ensure that the decNumber is big enough to hold the number */
static void EnsureCapacity(decplugin *plugin, value *number) {
    size_t size = sizeof(long double);
    if (!plugin->reserve_decimal(number, size))
        RX_PANIC_OOM("reserve db_decimal sidecar payload", size,
                     "decimal value");
}


/* Definitions the rxvmplugin functions */

/* Get the number of digits in the rxvmplugin context */
static size_t getDigits(decplugin *plugin) {
    return ((dbcontext*)(plugin->base.private_context))->digits;
}

/* Long-double storage has a fixed host precision, but retain the same
 * value-aware sizing contract as the arbitrary-precision provider. */
static size_t getRequiredStringSize(decplugin *plugin, const value *number) {
    size_t digits = plugin->num_context
            ? plugin->num_context->digits : DEFAULT_NUMERIC_DIGITS;
    /* C90 has LDBL_DIG but not the C11 LDBL_DECIMAL_DIG macro. Four extra
     * significant digits conservatively cover the supported binary long-
     * double formats; this value sizes storage and does not set precision. */
    size_t host_digits = (size_t)LDBL_DIG + 4u;
    (void)number;
    if (host_digits > digits) digits = host_digits;
    return digits > SIZE_MAX - 14u ? SIZE_MAX : digits + 14u;
}

static void decimalExtract(decplugin *plugin, char *coefficient,
                           rxinteger *exponent, value *decimal);

static void initLocalStringValue(decplugin *plugin, value *local) {
    size_t capacity = getRequiredStringSize(plugin, NULL);
    memset(local, 0, sizeof(*local));
    if (!plugin->reserve_string(local, capacity))
        RX_PANIC_OOM("reserve db_decimal temporary string sidecar", capacity,
                     "decimal formatting");
}

static void freeLocalStringValue(decplugin *plugin, value *local) {
    plugin->release_value_storage(local);
}

/* Convert a string to a rxvmplugin number */
static void decimalFromString(decplugin *plugin, value *result, const char *string) {
    char *endptr;
    EnsureCapacity(plugin, result);
    long double *number = (long double *)rxvm_value_decimal_data(result);
    CLEAR_ERRNO;

    // Handle NaN
    if (strcmp(string, "nan") == 0) {
        *number = NAN;
        return;
    }

    // Handle Infinity
    if (strcmp(string, "inf") == 0) {
        *number = INFINITY;
        return;
    }

    if (strcmp(string, "-inf") == 0) {
        *number = -INFINITY;
        return;
    }

    // Convert to double
    *number = strtold(string, &endptr);
    if (endptr == string) *number = NAN;
    else {
        size_t digits = ((dbcontext*)(plugin->base.private_context))->digits;
        *number = round_decimal_with_tie(*number, digits, getNumericStandard(plugin),
                                        decimal_text_half_tie(string, endptr, digits));
    }
    check_signal(plugin, *number);
}

/* Convert a rxvmplugin number to a string */
/* The string must be allocated by the caller and should be at least
 * getRequiredStringSize(plugin, number) bytes */
static void decimalToString(decplugin *plugin, const value *number, char *string) {
    numeric_context default_context = {
        DEFAULT_NUMERIC_DIGITS, DEFAULT_NUMERIC_FUZZ, DEFAULT_NUMERIC_FORM,
        DEFAULT_NUMERIC_CASE, NUMERIC_STANDARD_COMMON
    };
    numeric_context *num_context = plugin->num_context ?
                                   plugin->num_context : &default_context;
    value coefficient_value;
    value exponent_value;
    value formatted_value;

    /* Match mc_decimal's total DTOS contract, including logical absence when
     * lazy backing storage remains allocated with a zero payload length. */
    plugin->base.signal_number = 0;
    plugin->base.signal_string = NULL;
    if (!rxvm_value_decimal_data(number) || rxvm_value_decimal_length(number) == 0) {
        strcpy(string, "nan");
        return;
    }
    long double decimal_value = *(const long double *)rxvm_value_decimal_data(number);
    // Handle special cases
    if (isnan(decimal_value)) {
        strcpy(string, "nan");
        return;
    }
    if (decimal_value == HUGE_VALL || decimal_value == LDBL_MAX) {
        strcpy(string, "inf");
        return;
    }
    if (decimal_value == -HUGE_VALL || decimal_value == -LDBL_MAX) {
        strcpy(string, "-inf");
        return;
    }
    if (decimal_value == 0.0) {
        // Handle signed zero
        if (signbit(decimal_value)) {
            strcpy(string, "-0");
        }
        else {
            strcpy(string, "0");
        }
        return;
    }
    initLocalStringValue(plugin, &coefficient_value);
    memset(&exponent_value, 0, sizeof(exponent_value));
    initLocalStringValue(plugin, &formatted_value);
    {
        char *coeff_buf = rxvm_mutable_str_ptr(&coefficient_value);
        rxinteger exp_int = 0;
        size_t coeff_len;
        decimalExtract(plugin, coeff_buf, &exp_int, (value*)number);
        coeff_len = strlen(coeff_buf);
        if (coefficient_value.kind == RXVM_VAL_SSO) {
            coefficient_value.u.sso.byte_len = (uint8_t)coeff_len;
#ifndef NUTF8
            coefficient_value.u.sso.char_len = (uint8_t)coeff_len;
#endif
        } else if (coefficient_value.kind == RXVM_VAL_STR && coefficient_value.u.str) {
            coefficient_value.u.str->byte_len = (rxvm_string_metric)coeff_len;
#ifndef NUTF8
            coefficient_value.u.str->char_len = (rxvm_string_metric)coeff_len;
#endif
        }
        exponent_value.kind = RXVM_VAL_INT64;
        exponent_value.u.int_value = exp_int;
    }
    plugin->format_number_components(num_context, &coefficient_value,
                                     &exponent_value, &formatted_value);
    strcpy(string, rxvm_str_ptr(&formatted_value));
    freeLocalStringValue(plugin, &coefficient_value);
    freeLocalStringValue(plugin, &formatted_value);

    plugin->base.signal_number = 0;
    plugin->base.signal_string = NULL;
}

/* Convert an int to a rxvmplugin number */
void decimalFromInt(decplugin *plugin, value *result, const rxinteger value) {
    plugin->base.signal_number = 0;
    plugin->base.signal_string = NULL;
    CLEAR_ERRNO;
    EnsureCapacity(plugin, result);
    long double *number = (long double *)rxvm_value_decimal_data(result);
    *number = (long double)value;
    *number = round_decimal(*number,
                            ((dbcontext*)(plugin->base.private_context))->digits,
                            getNumericStandard(plugin));
    CLEAR_ERRNO;
}

/* Convert a rxvmplugin number to an int */

/* Precompute 10^decimal_digits to avoid repeated computation */
static const rxinteger int_powers_of_10[] = {
    1, 10, 100, 1000, 10000,
    100000, 1000000, 10000000, 100000000,
    1000000000, 10000000000, 100000000000,
    1000000000000, 10000000000000, 100000000000000,
    1000000000000000, 10000000000000000,
    100000000000000000, 1000000000000000000
};

void decimalToInt(decplugin *plugin, const value *number, rxinteger *int_value) {
    /* Sign, two rounded integer digits, decimal point, fraction and NUL. */
    char coefficient[LDBL_DIG + 4];
    rxinteger exponent;
    char* c = coefficient;
    size_t sig_digits;
    long double decimalValue = *(const long double *)rxvm_value_decimal_data(number);
    *int_value = 0;
    char is_neg = 0;
    uint64_t uvalue = 0;

    // Handle special cases
    if (isnan(decimalValue)) {
        plugin->base.signal_number = RXSIGNAL_CONVERSION_ERROR;
        plugin->base.signal_string = "Source is NaN";
        return;
    }
    if (decimalValue == HUGE_VALL || decimalValue == LDBL_MAX || decimalValue == -HUGE_VALL || decimalValue == -LDBL_MAX ||
        decimalValue > (long double)INT64_MAX || decimalValue < (long double)INT64_MIN) {
        plugin->base.signal_number = RXSIGNAL_OVERFLOW_UNDERFLOW;
        plugin->base.signal_string = "Overflow/Underflow";
        return;
    }

    // Extract coefficient and exponent
    decimalExtract(plugin, coefficient, &exponent, (value*)number);

    // Process the coefficient to get the number of digits
    if (*c == '-') {
        // Skip the negative sign
        c++;
        is_neg = 1;
    }
    if (exponent > 18) {
        // The value is too large to fit in an int64_t
        plugin->base.signal_number = RXSIGNAL_OVERFLOW_UNDERFLOW;
        plugin->base.signal_string = "Overflow/Underflow";
        return;
    }
    if (!isdigit(c[0])) {
        // Not a number - e.g. "nan" or "inf"
        plugin->base.signal_number = RXSIGNAL_CONVERSION_ERROR;
        plugin->base.signal_string = "Source is not a number";
        return;
    }

    // Accumulate the digits
    sig_digits = 0;
    for (; *c; c++) {
        if (!isdigit(*c)) continue;
        uvalue = uvalue * 10 + (*c - '0');
        sig_digits++;
    }

    // Apply the rule: exponent >= (sig_digits - 1)
    if (exponent >= (sig_digits - 1)) {
        // The value is an integer
        exponent -= ((rxinteger)sig_digits -1);
        // Note we are using unsigned ints here because of an edge case where INT64_MAX is exceeded because of rounding
        uvalue *= int_powers_of_10[exponent];
        if (is_neg) {
            if (-uvalue < INT64_MIN) {
                plugin->base.signal_number = RXSIGNAL_OVERFLOW_UNDERFLOW;
                plugin->base.signal_string = "Overflow/Underflow";
            }
            else {
                *int_value = -(rxinteger)uvalue;
            }
        }
        else {
            if (uvalue > INT64_MAX) {
                plugin->base.signal_number = RXSIGNAL_OVERFLOW_UNDERFLOW;
                plugin->base.signal_string = "Overflow/Underflow";
            }
            else {
                *int_value = (rxinteger)uvalue;
            }
        }
    } else {
        // The value is not an integer
        plugin->base.signal_number = RXSIGNAL_CONVERSION_ERROR;
        plugin->base.signal_string = "Source is not an integer";
    }
}

/* Convert a double to a rxvmplugin number */
void decimalFromDouble(decplugin *plugin, value *result, double input) {
    // CLEAR_ERRNO;
    // EnsureCapacity(result);
    // // Convert from double to long double
    // long double* target = result->decimal_value;
    // *target = (long double)input;
    // size_t digits = ((dbcontext*)(plugin->base.private_context))->digits;
    // if (digits > DBL_DIG) { // digits should not be bigger than the maximum precision of a double
    //     digits = DBL_DIG;
    // }
    // *target = round_decimal(*target, digits);
    // check_signal(plugin, *target);

    char buffer[32]; // Enough to hold a double in scientific notation.
    // Note that transforming via a string is the most feasible way to do this while maintaining precision;
    // printf uses advanced formatting logic (like Grisu or Dragon4) that decides the minimal decimal digits needed
    // so that parsing the result returns exactly the same binary double which we can't do here.
    // Otherwise we get lots of trailing "9s" in the result because of double precision limitations.
    // Special case for 0 and -0
    if (input == 0.0) {
        EnsureCapacity(plugin, result);
        long double *number = (long double *)rxvm_value_decimal_data(result);
        if (signbit(input)) {
            *number = -0.0;
        }
        else {
            *number = 0.0;
        }
    }
    else {
        snprintf(buffer, sizeof(buffer), "%.16g", input); // 16 digits for double precision
        decimalFromString(plugin, result, buffer);
    }
}

/* Convert a rxvmplugin number to a double */
void decimalToDouble(decplugin *plugin, const value *input, double *result) {
    CLEAR_ERRNO;
    *result = (double)*(const long double *)rxvm_value_decimal_data(input);
    /* Check if *result is a valid number - note that check_signal() works for long double but not double ... */
    if (isnan(*result)) {
        plugin->base.signal_number = RXSIGNAL_CONVERSION_ERROR;
        plugin->base.signal_string = "Source is NaN";
    }
    if (*result == HUGE_VAL || *result == -HUGE_VAL) {
        plugin->base.signal_number = RXSIGNAL_OVERFLOW_UNDERFLOW;
        plugin->base.signal_string = "Overflow/Underflow";
    }
    check_signal(plugin, *result);
}

/* Add two rxvmplugin numbers */
static void decimalAdd(decplugin *plugin, value *result, const value *op1, const value *op2) {
    CLEAR_ERRNO;
    long double lhs = *(const long double *)rxvm_value_decimal_data(op1);
    long double rhs = *(const long double *)rxvm_value_decimal_data(op2);
    EnsureCapacity(plugin, result);
    long double number;

    number = lhs + rhs;
    number = round_decimal(number,
                           ((dbcontext*)(plugin->base.private_context))->digits,
                           getNumericStandard(plugin));
    check_signal(plugin, number);
    *((long double *)rxvm_value_decimal_data(result)) = number;
}

/* Subtract two rxvmplugin numbers */
static void decimalSub(decplugin *plugin, value *result, const value *op1, const value *op2) {
    CLEAR_ERRNO;
    long double lhs = *(const long double *)rxvm_value_decimal_data(op1);
    long double rhs = *(const long double *)rxvm_value_decimal_data(op2);
    EnsureCapacity(plugin, result);
    long double number;
    number = lhs - rhs;
    number = round_decimal(number,
                           ((dbcontext*)(plugin->base.private_context))->digits,
                           getNumericStandard(plugin));
    check_signal(plugin, number);
    *((long double *)rxvm_value_decimal_data(result)) = number;
}

/* Multiply two rxvmplugin numbers */
static void decimalMul(decplugin *plugin, value *result, const value *op1, const value *op2) {
    CLEAR_ERRNO;
    long double lhs = *(const long double *)rxvm_value_decimal_data(op1);
    long double rhs = *(const long double *)rxvm_value_decimal_data(op2);
    EnsureCapacity(plugin, result);
    long double number;
    number = lhs * rhs;
    number = round_decimal(number,
                           ((dbcontext*)(plugin->base.private_context))->digits,
                           getNumericStandard(plugin));
    check_signal(plugin, number);
    *((long double *)rxvm_value_decimal_data(result)) = number;
}

/* Divide two rxvmplugin numbers */
static void decimalDiv(decplugin *plugin, value *result, const value *op1, const value *op2) {
    CLEAR_ERRNO;
    long double lhs = *(const long double *)rxvm_value_decimal_data(op1);
    long double rhs = *(const long double *)rxvm_value_decimal_data(op2);
    EnsureCapacity(plugin, result);
    long double number;
    number = lhs / rhs;
    number = round_decimal(number,
                           ((dbcontext*)(plugin->base.private_context))->digits,
                           getNumericStandard(plugin));
    check_signal(plugin, number);
    *((long double *)rxvm_value_decimal_data(result)) = number;
}

/* Power two rxvmplugin numbers */
static void decimalPow(decplugin *plugin, value *result, const value *op1, const value *op2) {
    CLEAR_ERRNO;
    long double lhs = *(const long double *)rxvm_value_decimal_data(op1);
    long double rhs = *(const long double *)rxvm_value_decimal_data(op2);
    EnsureCapacity(plugin, result);
    long double number;
    number = powl(lhs, rhs);
    number = round_decimal(number,
                           ((dbcontext*)(plugin->base.private_context))->digits,
                           getNumericStandard(plugin));
    check_signal(plugin, number);
    *((long double *)rxvm_value_decimal_data(result)) = number;
}

/* Change the sign of an rxvmplugin number */
static void decimalNeg(decplugin *plugin, value *result, const value *op1) {
    CLEAR_ERRNO;
    long double op_val = *(const long double *)rxvm_value_decimal_data(op1);
    EnsureCapacity(plugin, result);
    long double number;
    if (op_val == 0.0L) {
        number = 0.0L;
    } else {
        number = -op_val;
        number = round_decimal(number,
                               ((dbcontext*)(plugin->base.private_context))->digits,
                               getNumericStandard(plugin));
        check_signal(plugin, number);
    }
    *((long double *)rxvm_value_decimal_data(result)) = number;
}

/* Compare two rxvmplugin numbers returning -1, 0, 1 for less than, equal, greater than */
static int decimalCompare(decplugin *plugin, const value *op1, const value *op2) {
    long double number1 = *(const long double *)rxvm_value_decimal_data(op1);
    long double number2 = *(const long double *)rxvm_value_decimal_data(op2);
    if (isnan(number1)) {
        plugin->base.signal_number = RXSIGNAL_CONVERSION_ERROR;
        plugin->base.signal_string = "Invalid operation";
        return 0;
    }
    if (isnan(number2)) {
        plugin->base.signal_number = RXSIGNAL_CONVERSION_ERROR;
        plugin->base.signal_string = "Invalid operation";
        return 0;
    }

    // Round numbers to digits
    number1 = round_decimal(number1, getComparisonDigits(plugin),
                            getNumericStandard(plugin));
    number2 = round_decimal(number2, getComparisonDigits(plugin),
                            getNumericStandard(plugin));

    if (number1 < number2) return -1;
    if (number1 > number2) return 1;

    return 0;
}

/* Compare an rxvmplugin number to a string representation of a number returning -1, 0, 1 for less than, equal, greater than */
static int decimalCompareString(decplugin *plugin, const value *op1, const char *op2) {
    char *endptr;
    long double number1 = *(const long double *)rxvm_value_decimal_data(op1);
    if (isnan(number1)) {
        plugin->base.signal_number = RXSIGNAL_CONVERSION_ERROR;
        plugin->base.signal_string = "Invalid operation";
        return 0;
    }

    errno = 0;  // Reset errno before the call
    long double number2 = strtold(op2, &endptr);
    if (endptr == op2) {
        plugin->base.signal_number = RXSIGNAL_CONVERSION_ERROR;
        plugin->base.signal_string = "Invalid operation";
        return 0;
    }
    if (errno == ERANGE) {
        if (number2 == HUGE_VALL || number2 == -HUGE_VALL) {
            plugin->base.signal_number = RXSIGNAL_OVERFLOW_UNDERFLOW;
            plugin->base.signal_string = "Overflow";
        } else {
            plugin->base.signal_number = RXSIGNAL_OVERFLOW_UNDERFLOW;
            plugin->base.signal_string = "Underflow";
        }
        return 0;
    }
    if (number2 == HUGE_VALL || number2 == -HUGE_VALL) {
        plugin->base.signal_number = RXSIGNAL_OVERFLOW_UNDERFLOW;
        plugin->base.signal_string = "Overflow/Underflow";
        return 0;
    }
    if (isnan(number2)) {
        plugin->base.signal_number = RXSIGNAL_CONVERSION_ERROR;
        plugin->base.signal_string = "Invalid operation";
        return 0;
    }
    // Round numbers to digits
    number1 = round_decimal(number1, getComparisonDigits(plugin),
                            getNumericStandard(plugin));
    number2 = round_decimal(number2,
                            ((dbcontext*)(plugin->base.private_context))->digits,
                            getNumericStandard(plugin));
    number2 = round_decimal(number2, getComparisonDigits(plugin),
                            getNumericStandard(plugin));
    if (number1 < number2) return -1;
    if (number1 > number2) return 1;
    return 0;
}

// Static utility function to trim trailing zeros from a number format and including possibly the decimal point
static void trim_numeric_trailing_zeros(char *str) {
    size_t len = strlen(str);
    if (len == 0)
        return;

    // Find the decimal point
    char *dot = strchr(str, '.');
    if (!dot)
        return; // No decimal point, nothing to trim

    // Start from the end of the string
    char *end = str + len - 1;

    // Remove trailing zeros
    while (end > dot && *end == '0') {
        *end = '\0';
        end--;
    }

    // If the last character is a decimal point, remove it
    if (end == dot) {
        *end = '\0';
    }
}

/* Extract the coefficient, exponent and sign from a rxvmplugin number.
 * - `decimal` contains the float value.
 * - `coefficient' will store the coefficient as a string (or nan, inf, -inf).
 *    The callback contract requires getRequiredStringSize(plugin, decimal)
 *    bytes. The normalized output needs at most getDigits(plugin) + 4 bytes,
 *    including a sign, rounding to two integer digits and the NUL.
 * - `exponent` will store the exponent as an integer.
 * Normalized, round to context precision/digits, trim trailing zeros.
 */
static void decimalExtract(decplugin *plugin, char *coefficient,
                           rxinteger *exponent, value *decimal) {

    *exponent = 0;
    long double value = *(const long double *)rxvm_value_decimal_data(decimal);

    // Handle special cases
    if (isnan(value)) {
        strcpy(coefficient, "nan");
        return;
    }
    if (value == HUGE_VALL || value == LDBL_MAX) {
        strcpy(coefficient, "inf");
        return;

    }
    if (value == -HUGE_VALL || value == -LDBL_MAX) {
        strcpy(coefficient, "-inf");
        return;
    }
    if (value == 0.0L) {
        // Handle zero
        strcpy(coefficient, "0");
        return;
    }

    // Determine if negative
    int is_negative = value < 0.0L;
    long double abs_value = fabsl(value);

    // Calculate decimal exponent
    int64_t exp = (int64_t)floorl(log10l(abs_value));

    // Normalize the coefficient to [1.0, 10.0)
    long double coeff = abs_value / powl(10.0L, (long double)exp);

    // Adjust if coeff is exactly 10.0 due to floating-point inaccuracies
    if (coeff >= 10.0L) {
        coeff /= 10.0L;
        exp += 1;
    }
    // Adjust if coeff is smaller than 1 due to floating-point inaccuracies
    if (coeff < 1.0L) {
        coeff *= 10.0L;
        exp -= 1;
    }

    *exponent = exp;

    // Format the coefficient string with precision upto digits fractional digits
    snprintf(coefficient, getDigits(plugin) + 4u, is_negative ? "-%.*Lf" : "%.*Lf", (int)((dbcontext*)(plugin->base.private_context))->digits - 1, coeff);


    // Logic to [re-]check for edge case where rounding the coefficient could change the exponent - we look at the string
    char* abs_start = is_negative ? coefficient + 1 : coefficient;

    // If the coefficient starts with "10." it means rounding has caused it to become >= 10.0 so we need to adjust
    if (strncmp(abs_start, "10.", 3) == 0) {
        // Adjust coefficient and exponent but moving the decimal point left
        abs_start[2] = abs_start[1]; // Move the '0' to replace the '.'
        abs_start[1] = '.';          // Put the decimal point after the '1'
        (*exponent)++;               // Increment the exponent
    }
    else if (strncmp(abs_start, "0.", 2) == 0) {
        // If the coefficient starts with "0." it means rounding has caused it to become < 1.0 so we need to adjust
        if (abs_start[2] != '\0') { // Just in case of malformed string
            // Adjust coefficient and exponent by moving the decimal point right
            abs_start[0] = abs_start[2]; // Move the first digit after the '.' to the front
            // Shift the rest of the string left
            memmove(abs_start + 2, abs_start + 3, strlen(abs_start + 3) + 1);
            (*exponent)--;                 // Decrement the exponent
        }
    }

    /* Trim trailing zeros */
    trim_numeric_trailing_zeros(coefficient);
}

/* Is zero? */
static int decimalIsZero(decplugin *plugin, const value *number) {
    long double value = *(const long double *)rxvm_value_decimal_data(number);
    return (value == 0.0L || value == -0.0L);
}

/* Truncate the decimal value to an integer */
static void decimalTruncate(decplugin *plugin, value *result, const value *op1) {
    CLEAR_ERRNO;
    long double number = *(const long double *)rxvm_value_decimal_data(op1);
    EnsureCapacity(plugin, result);
    // Truncate the decimal part
    number = truncl(number);
    number = round_decimal(number,
                           ((dbcontext*)(plugin->base.private_context))->digits,
                           getNumericStandard(plugin));
    check_signal(plugin, number);
    *((long double *)rxvm_value_decimal_data(result)) = number;
}

/* Round the decimal value to the nearest integer */
static void decimalRound(decplugin *plugin, value *result, const value *op1) {
    CLEAR_ERRNO;
    long double number = *(const long double *)rxvm_value_decimal_data(op1);
    EnsureCapacity(plugin, result);
    // Round to the nearest integer
    number = roundl(number);
    number = round_decimal(number,
                           ((dbcontext*)(plugin->base.private_context))->digits,
                           getNumericStandard(plugin));
    check_signal(plugin, number);
    *((long double *)rxvm_value_decimal_data(result)) = number;
}


/* Function to destroy a rxvmplugin plugin */
static void destroy_decplugin(rxvm_plugin *plugin) {
    free(plugin->private_context);
    free(plugin);
}

/* Function to create a new rxvmplugin plugin */
static rxvm_plugin *new_decplugin() {
    /* Allocate memory for the context */
    dbcontext* context = malloc(sizeof(dbcontext)); // NOLINT

    context->max_digits = LDBL_DIG; // set max precision
    context->digits = context->max_digits; // set precision

    /* Allocate memory for the plugin */
    decplugin *plugin = malloc(sizeof(decplugin));
    plugin->base.type = RXVM_PLUGIN_DECIMAL;
    plugin->base.signal_number = RXSIGNAL_NONE;
    plugin->base.signal_string = NULL;
    plugin->base.private_context = context;
    plugin->base.name = "dbdecimal";
    plugin->base.version = "0.1";
    plugin->base.description = "Decimal Plugin based on long double";
    plugin->base.free = destroy_decplugin;
    plugin->syncNumericContext = syncNumericContext;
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

    return (rxvm_plugin*)plugin;
}

// Register the rxvmplugin plugin factory
REGISTER_DECIMAL_PLUGIN(new_decplugin)

#ifdef MANUAL_PLUGIN_LINK
/*
 * rxvml/rxvm currently hardcode the mandatory decimal manual initializer as
 * decnumber_register_rxvm_plugin(). Export a compatibility alias here so the
 * db_decimal manual archive can satisfy the same archive-link contract.
 */
void decnumber_register_rxvm_plugin(void) {
    dbnumber_register_rxvm_plugin();
}
#endif

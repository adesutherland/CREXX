//
// Created by Adrian Sutherland on 16/09/2024.
//
// Decimal Test 2
// Test functions we have added to decnumber or which
// are non-trivial functions in the mc_decimal plugin

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>

#include "rxvmplugin_framework.h"
#include "platform.h"
#include "rxbin.h"
#include "rxvmvars.h"

decplugin *plugin;

static int test_decimalToString_total_contract(void) {
    value number;
    char *output;
    int errors = 0;

    value_init(&number);
    output = malloc(plugin->getRequiredStringSize(plugin, NULL));
    plugin->base.signal_number = 999;
    plugin->base.signal_string = "stale";
    plugin->decimalToString(plugin, &number, output);
    if (strcmp(output, "nan") != 0 || plugin->base.signal_number != 0 ||
        plugin->base.signal_string != NULL)
        errors++;

    plugin->decimalFromString(plugin, &number, "1.25");
    plugin->base.signal_number = 999;
    plugin->base.signal_string = "stale";
    plugin->decimalToString(plugin, &number, output);
    if (strcmp(output, "1.25") != 0 || plugin->base.signal_number != 0 ||
        plugin->base.signal_string != NULL)
        errors++;

    rxvm_value_set_decimal_length(&number, 0u);
    plugin->base.signal_number = 999;
    plugin->base.signal_string = "stale";
    plugin->decimalToString(plugin, &number, output);
    if (strcmp(output, "nan") != 0 || plugin->base.signal_number != 0 ||
        plugin->base.signal_string != NULL)
        errors++;

    free(output);
    clear_value(&number);
    return errors;
}

static int test_decimalFromInt_total_contract(void) {
    value number;
    char *output;
    int errors = 0;

    value_init(&number);
    output = malloc(plugin->getRequiredStringSize(plugin, NULL));
    plugin->base.signal_number = 999;
    plugin->base.signal_string = "stale";
    plugin->decimalFromInt(plugin, &number, 42);
    if (plugin->base.signal_number != 0 || plugin->base.signal_string != NULL)
        errors++;
    plugin->decimalToString(plugin, &number, output);
    if (strcmp(output, "42") != 0 || plugin->base.signal_number != 0 ||
        plugin->base.signal_string != NULL)
        errors++;

    free(output);
    clear_value(&number);
    return errors;
}

// Do test
int aTestFromToInt(char* expected, int64_t int_input) {
    int64_t int_output;
    char* output;
    value a;
    int errors = 0;

    value_init(&a);

    /* Make a string buffer to hold the result as a string */
    output = malloc(plugin->getRequiredStringSize(plugin, NULL));

    printf("\nTesting with %s\n", expected);
    plugin->decimalFromInt(plugin, &a, int_input);
    plugin->decimalToString(plugin, &a, output);
    if (strcmp(output,expected) != 0) {
        printf("Error - ");
        errors++;
    }
    else printf("OK - ");
    printf("expected %s got %s for from int\n", expected, output);
    plugin->decimalToInt(plugin, &a, &int_output);
    if (int_output != int_input) {
        printf("Error - ");
        errors++;
    }
    else printf("OK - ");
    printf("expected %lld got %lld for to int\n", (long long)int_input, (long long)int_output);

    free(output);
    clear_value(&a);

    return errors;
}

// Do test
int aTestBeyondLimits(char* input) {
    int64_t int_output;
    value a;
    int errors = 0;

    value_init(&a);

    printf("\nTesting beyond limits with %s\n", input);
    plugin->decimalFromString(plugin, &a, input);
    plugin->decimalToInt(plugin, &a, &int_output);
    if (!plugin->base.signal_number) {
        printf("Error - ");
        errors++;
    }
    else printf("OK - ");
    printf("expected signal and got - %d \"%s\"\n", plugin->base.signal_number, plugin->base.signal_string);
    clear_value(&a);

    return errors;
}

static int aTestFromToIntSamples(const int64_t *samples, size_t sample_count) {
    char input[32];
    int errors = 0;
    size_t i;

    for (i = 0; i < sample_count; i++) {
        int written = snprintf(input, sizeof(input), "%lld", (long long)samples[i]);
        if (written < 0 || (size_t)written >= sizeof(input)) {
            printf("Error - could not format integer sample %lld\n", (long long)samples[i]);
            errors++;
            continue;
        }
        errors += aTestFromToInt(input, samples[i]);
    }

    return errors;
}

static int test_int_tofrom_conversions() {
    int errors = 0;

    printf("\nTesting integer conversions\n");

    // Test with zero
    errors += aTestFromToInt("0", 0);

    // Test with INT64_MAX (9223372036854775807)
    errors += aTestFromToInt("9223372036854775807", INT64_MAX);

    // Test with INT64_MIN (-9223372036854775808)
    errors += aTestFromToInt("-9223372036854775808", INT64_MIN);

    // Test with 1
    errors += aTestFromToInt("1", 1);

    // Test with -1
    errors += aTestFromToInt("-1", -1);

    // Test with a positive number between 32 and 64 bits
    errors += aTestFromToInt("4294967295", 4294967295ll);

    // Test with a negative number between 32 and 64 bits
    errors += aTestFromToInt("-4294967295", -4294967295ll);

    // Test with a positive number less than 32 bits
    errors += aTestFromToInt("255", 255);

    // Test with a negative number less than 32 bits
    errors += aTestFromToInt("-255", -255);

    /* Boundary Conditions Around Limits - Near INT64_MAX Test 9223372036854775806 (one less than INT64_MAX). */
    errors += aTestFromToInt("9223372036854775806", 9223372036854775806);

    /* Boundary Conditions Around Limits - Near INT64_MAX Test 9223372036854775800 (close to INT64_MAX but with trailing zeros).*/
    errors += aTestFromToInt("9223372036854775800", 9223372036854775800);

    /* Boundary Conditions Around Limits - Near INT64_MIN: Test -9223372036854775807 (one more than INT64_MIN). */
    errors += aTestFromToInt("-9223372036854775807", -9223372036854775807);

    /* Boundary Conditions Around Limits - Near INT64_MIN: Test -9223372036854775800 (close to INT64_MIN but with trailing zeros). */
    errors += aTestFromToInt("-9223372036854775800", -9223372036854775800);

    /* Values Just Beyond Limits: 9223372036854775808 - should trigger Invalid_operation. */
    errors += aTestBeyondLimits("9223372036854775808");

    /* Values Just Beyond Limits: -9223372036854775809 - should trigger Invalid_operation. */
    errors += aTestBeyondLimits("-9223372036854775809");

    /* Mid-Range Large Values: Positive: 1234567890123456789 */
    errors += aTestFromToInt("1234567890123456789", 1234567890123456789);

    /* Mid-Range Large Values: Negative: -1234567890123456789 */
    errors += aTestFromToInt("-1234567890123456789", -1234567890123456789);

    /* Values that are exactly powers of 10: 1000000000 */
    errors += aTestFromToInt("1000000000", 1000000000);

    /* Values that are exactly powers of 10: 1000000000000000000 */
    errors += aTestFromToInt("1000000000000000000", 1000000000000000000);

    /* Values that are exactly powers of 10: -1000000000 */
    errors += aTestFromToInt("-1000000000", -1000000000);

    /* Values that are exactly powers of 10: -1000000000000000000 */
    errors += aTestFromToInt("-1000000000000000000", -1000000000000000000);

    /* Values that are exactly powers of 10: 10 */
    errors += aTestFromToInt("10", 10);

    /* Values that are exactly powers of 10: -10 */
    errors += aTestFromToInt("-10", -10);

    /* All 9's: 999999999999999999 */
    errors += aTestFromToInt("999999999999999999", 999999999999999999);

    /* All 9's: -999999999999999999 */
    errors += aTestFromToInt("-999999999999999999", -999999999999999999);

    /* Deterministic representative values replace undefined signed-overflow random generation. */
    {
        static const int64_t samples[] = {
            1234567890123456789LL, -1234567890123456789LL,
            3141592653589793238LL, -3141592653589793238LL,
            2718281828459045235LL, -2718281828459045235LL,
            9007199254740991999LL, -9007199254740991999LL,
            1123581321345589144LL, -1123581321345589144LL,
            7071067811865475244LL, -7071067811865475244LL,
            5555555555555555555LL, -5555555555555555555LL,
            1000000000000000001LL, -1000000000000000001LL,
            8080174247945128755LL, -8080174247945128755LL,
            9223372036854775804LL, -9223372036854775804LL
        };
        errors += aTestFromToIntSamples(samples, sizeof(samples) / sizeof(samples[0]));
    }

    return errors;
} // test_int_conversion

// Tests for decimalFromDouble
int test_decimalFromDouble() {
    value result;
    int errors = 0;
    double inputs[] = { NAN, INFINITY, -INFINITY, 0.0, -0.0, 1.23456789, -1.23456789 };
    const char *descriptions[] = { "nan", "inf", "-inf", "0", "-0", "1.23456789", "-1.23456789" };
    int i;
    value_init(&result);

    printf("\nTesting decimalFromDouble()\n");

    for (i = 0; i < 7; i++) {
        plugin->decimalFromDouble(plugin, &result, inputs[i]);
        char buffer[32];
        plugin->decimalToString(plugin, &result, buffer);
        if (strcmp(descriptions[i], buffer) != 0) {
            printf("Error - ");
            errors++;
        }
        else printf("OK - ");
        printf("Input: %s, decNumber: %s\n", descriptions[i], buffer);
    }
        clear_value(&result);
    return errors;
}

// Tests for decimalToDouble
int test_decimalToDouble() {
    value input;
    double result;
    char buffer[32];
    int errors = 0;
    value_init(&input);

    printf("\nTesting decimalToDouble()\n");

    // Test NaN
    plugin->decimalFromDouble(plugin, &input, NAN);
    plugin->decimalToDouble(plugin, &input, &result);
    snprintf(buffer, sizeof(buffer), "%f", result);
    if (strcmp("nan", buffer) != 0) {
        printf("Error - ");
        errors++;
    }
    else printf("OK - ");
    printf("decNumber: nan, Result: %s\n", buffer);

    // Test Infinity
    plugin->decimalFromDouble(plugin, &input, INFINITY);
    plugin->decimalToDouble(plugin, &input, &result);
    snprintf(buffer, sizeof(buffer), "%f", result);
    if (strcmp("inf", buffer) != 0) {
        printf("Error - ");
        errors++;
    }
    else printf("OK - ");
    printf("decNumber: inf, Result: %s\n", buffer);

    // Test -Infinity
    plugin->decimalFromDouble(plugin, &input, -INFINITY);
    plugin->decimalToDouble(plugin, &input, &result);
    snprintf(buffer, sizeof(buffer), "%f", result);
    if (strcmp("-inf", buffer) != 0) {
        printf("Error - ");
        errors++;
    }
    else printf("OK - ");
    printf("decNumber: -inf, Result: %s\n", buffer);

    // Test 0.0
    plugin->decimalFromDouble(plugin, &input, 0.0);
    plugin->decimalToDouble(plugin, &input, &result);
    snprintf(buffer, sizeof(buffer), "%f", result);
    if (strcmp("0.000000", buffer) != 0) {
        printf("Error - ");
        errors++;
    }
    else printf("OK - ");
    printf("decNumber: 0.0, Result: %s\n", buffer);

    // Test -0.0
    plugin->decimalFromDouble(plugin, &input, -0.0);
    plugin->decimalToDouble(plugin, &input, &result);
    snprintf(buffer, sizeof(buffer), "%f", result);
    if (strcmp("-0.000000", buffer) != 0) {
        printf("Error - ");
        errors++;
    }
    else printf("OK - ");
    printf("decNumber: -0.0, Result: %s\n", buffer);

    // Test 1.23456789
    plugin->decimalFromDouble(plugin, &input, 1.23456789);
    plugin->decimalToDouble(plugin, &input, &result);
    snprintf(buffer, sizeof(buffer), "%f", result);
    if (strcmp("1.234568", buffer) != 0) {
        printf("Error - ");
        errors++;
    }
    else printf("OK - ");
    printf("decNumber: 1.23456789, Result: %s\n", buffer);

        clear_value(&input);
    return errors;
}

// Tests for decimalToString and decimalFromString
int test_decimalToString_decimalFromString() {
    value input;
    char buffer[32];
    int errors = 0;
    value_init(&input);

    printf("\nTesting decimalToString() and decimalFromString()\n");

    // Test NaN
    plugin->decimalFromString(plugin, &input, "nan");
    plugin->decimalToString(plugin, &input, buffer);
    if (strcmp("nan", buffer) != 0) {
        printf("Error - ");
        errors++;
    }
    else printf("OK - ");
    printf("decNumber: nan, Result: %s\n", buffer);

    // Test Infinity
    plugin->decimalFromString(plugin, &input, "inf");
    plugin->decimalToString(plugin, &input, buffer);
    if (strcmp("inf", buffer) != 0) {
        printf("Error - ");
        errors++;
    }
    else printf("OK - ");
    printf("decNumber: inf, Result: %s\n", buffer);

    // Test -Infinity
    plugin->decimalFromString(plugin, &input, "-inf");
    plugin->decimalToString(plugin, &input, buffer);
    if (strcmp("-inf", buffer) != 0) {
        printf("Error - ");
        errors++;
    }
    else printf("OK - ");
    printf("decNumber: -inf, Result: %s\n", buffer);

    // Test 0.0
    plugin->decimalFromString(plugin, &input, "0");
    plugin->decimalToString(plugin, &input, buffer);
    if (strcmp("0", buffer) != 0) {
        printf("Error - ");
        errors++;
    }
    else printf("OK - ");
    printf("decNumber: 0.0, Result: %s\n", buffer);

    // Test -0.0
    plugin->decimalFromString(plugin, &input, "-0");
    plugin->decimalToString(plugin, &input, buffer);
    if (strcmp("-0", buffer) != 0) {
        printf("Error - ");
        errors++;
    }
    else printf("OK - ");
    printf("decNumber: -0.0, Result: %s\n", buffer);

    // Test Simple number 123456789
    plugin->decimalFromString(plugin, &input, "123456789");
    plugin->decimalToString(plugin, &input, buffer);
    if (strcmp("123456789", buffer) != 0) {
        printf("Error - ");
        errors++;
    }
    else printf("OK - ");
    printf("decNumber: 123456789, Result: %s\n", buffer);

    // Test 1.23456789
    plugin->decimalFromString(plugin, &input, "1.23456789");
    plugin->decimalToString(plugin, &input, buffer);
    if (strcmp("1.23456789", buffer) != 0) {
        printf("Error - ");
        errors++;
    }
    else printf("OK - ");
    printf("decNumber: 1.23456789, Result: %s\n", buffer);

    // Test 123e3 -> 123000
    plugin->decimalFromString(plugin, &input, "123e3");
    plugin->decimalToString(plugin, &input, buffer);
    if (strcmp("123000", buffer) != 0) {
        printf("Error - ");
        errors++;
    }
    else printf("OK - ");
    printf("decNumber: 123e3 -> 123000, Result: %s\n", buffer);

    // Test 123e-3 -> 0.123
    plugin->decimalFromString(plugin, &input, "123e-3");
    plugin->decimalToString(plugin, &input, buffer);
    if (strcmp("0.123", buffer) != 0) {
        printf("Error - ");
        errors++;
    }
    else printf("OK - ");
    printf("decNumber: 123e-3 -> 0.123, Result: %s\n", buffer);

    // Test 123456789000000000000000000000 -> 1.23456789e+29
    plugin->decimalFromString(plugin, &input, "123456789000000000000000000000");
    plugin->decimalToString(plugin, &input, buffer);
    if (strcmp("1.23456789e+29", buffer) != 0) {
        printf("Error - ");
        errors++;
    }
    else printf("OK - ");
    printf("decNumber: 123456789000000000000000000000 -> 1.23456789e+29, Result: %s\n", buffer);

        clear_value(&input);
    return errors;
}

// Test decimalToInteger (considering signals)
int test_moreDecimalToInteger() {
    value input;
    int64_t result;
    int errors = 0;
    value_init(&input);

    printf("\nTesting decimalToInteger()\n");

    // Test NaN
    plugin->decimalFromString(plugin, &input, "nan");
    plugin->decimalToInt(plugin, &input, &result);
    if (!plugin->base.signal_number) {
        printf("Error - no signal - ");
        errors++;
    }
    else printf("OK - signal - ");
    printf("decNumber: nan, Result: %lld\n", (long long)result);

    // Test Infinity
    plugin->decimalFromString(plugin, &input, "inf");
    plugin->decimalToInt(plugin, &input, &result);
    if (!plugin->base.signal_number) {
        printf("Error - no signal - ");
        errors++;
    }
    else printf("OK - signal - ");
    printf("decNumber: inf, Result: %lld\n", (long long)result);

    // Test -Infinity
    plugin->decimalFromString(plugin, &input, "-inf");
    plugin->decimalToInt(plugin, &input, &result);
    if (!plugin->base.signal_number) {
        printf("Error - no signal - ");
        errors++;
    }
    else printf("OK - signal - ");
    printf("decNumber: -inf, Result: %lld\n", (long long)result);

    // Test 0.0
    plugin->decimalFromString(plugin, &input, "0");
    plugin->decimalToInt(plugin, &input, &result);
    if (result != 0) {
        printf("Error - ");
        errors++;
    }
    else printf("OK - ");
    printf("decNumber: 0.0, Result: %lld\n", (long long)result);

    // Test -0.0
    plugin->decimalFromString(plugin, &input, "-0");
    plugin->decimalToInt(plugin, &input, &result);
    if (result != 0) {
        printf("Error - ");
        errors++;
    }
    else printf("OK - ");
    printf("decNumber: -0.0, Result: %lld\n", (long long)result);

    // Test 1.23456789
    plugin->decimalFromString(plugin, &input, "1.23456789");
    plugin->decimalToInt(plugin, &input, &result);
    if (!plugin->base.signal_number) { // (result != 1) {
        printf("Error - no signal: 1.23456789, Result: %lld\n", (long long)result);
        errors++;
    }
    else printf("OK - signal: decNumber: 1.23456789, Result: %lld\n", (long long)result);

    // Test 1234567890123456789
    plugin->decimalFromString(plugin, &input, "1234567890123456789");
    plugin->decimalToInt(plugin, &input, &result);
    if (result != 1234567890123456789) {
        printf("Error - ");
        errors++;
    }
    else printf("OK - ");
    printf("decNumber: 1234567890123456789, Result: %lld\n", (long long)result);

        clear_value(&input);
    return errors;
}

/* Test basic decimal functions (add, subtract, multiply, divide) - these are just basic tests as they have low risk */
int test_basic_decimal_functions() {
    value a, b, result;
    int errors = 0;
    char buffer[32];
    value_init(&a);
    value_init(&b);
    value_init(&result);

    printf("\nTesting basic decimal functions\n");

    // Test 1 + 1 = 2
    plugin->decimalFromString(plugin, &a, "1");
    plugin->decimalFromString(plugin, &b, "1");
    plugin->decimalAdd(plugin, &result, &a, &b);
    plugin->decimalToString(plugin, &result, buffer);
    if (strcmp("2", buffer) != 0) {
        printf("Error - ");
        errors++;
    }
    else printf("OK - ");
    printf("1 + 1 = %s\n", buffer);

    // Test 1 - 1 = 0
    plugin->decimalFromString(plugin, &a, "1");
    plugin->decimalFromString(plugin, &b, "1");
    plugin->decimalSub(plugin, &result, &a, &b);
    plugin->decimalToString(plugin, &result, buffer);
    if (strcmp("0", buffer) != 0) {
        printf("Error - ");
        errors++;
    }
    else printf("OK - ");
    printf("1 - 1 = %s\n", buffer);

    // Test 2 * 2 = 4
    plugin->decimalFromString(plugin, &a, "2");
    plugin->decimalFromString(plugin, &b, "2");
    plugin->decimalMul(plugin, &result, &a, &b);
    plugin->decimalToString(plugin, &result, buffer);
    if (strcmp("4", buffer) != 0) {
        printf("Error - ");
        errors++;
    }
    else printf("OK - ");
    printf("2 * 2 = %s\n", buffer);

    // Test 4 / 2 = 2
    plugin->decimalFromString(plugin, &a, "4");
    plugin->decimalFromString(plugin, &b, "2");
    plugin->decimalDiv(plugin, &result, &a, &b);
    plugin->decimalToString(plugin, &result, buffer);
    if (strcmp("2", buffer) != 0) {
        printf("Error - ");
        errors++;
    }
    else printf("OK - ");
    printf("4 / 2 = %s\n", buffer);

        clear_value(&a);
    clear_value(&b);
    clear_value(&result);
    return errors;
}

/* Test Comparison Function */
int test_decimalCompare() {
    value a, b;
    int result;
    int errors = 0;
    value_init(&a);
    value_init(&b);

    printf("\nTesting decimalCompare()\n");

    // Test 1 == 1
    plugin->decimalFromString(plugin, &a, "1");
    plugin->decimalFromString(plugin, &b, "1");
    result = plugin->decimalCompare(plugin, &a, &b);
    if (result != 0) {
        printf("Error - ");
        errors++;
    }
    else printf("OK - ");
    printf("1 == 1\n");

    // Test 1 < 2
    plugin->decimalFromString(plugin, &a, "1");
    plugin->decimalFromString(plugin, &b, "2");
    result = plugin->decimalCompare(plugin, &a, &b);
    if (result != -1) {
        printf("Error - ");
        errors++;
    }
    else printf("OK - ");
    printf("1 < 2\n");

    // Test 2 > 1
    plugin->decimalFromString(plugin, &a, "2");
    plugin->decimalFromString(plugin, &b, "1");
    result = plugin->decimalCompare(plugin, &a, &b);
    if (result != 1) {
        printf("Error - ");
        errors++;
    }
    else printf("OK - ");
    printf("2 > 1\n");

    // Test with a NaN
    plugin->decimalFromString(plugin, &a, "nan");
    plugin->decimalFromString(plugin, &b, "1");
    // Clear the signal
    plugin->base.signal_number = 0;
    plugin->decimalCompare(plugin, &a, &b);
    if (!plugin->base.signal_number) {
        printf("Error - NaN -> No signal\n");
        errors++;
    }
    else printf("OK - NaN -> Signal\n");

    // Test with an Infinity
    plugin->decimalFromString(plugin, &a, "inf");
    plugin->decimalFromString(plugin, &b, "1");
    // Clear the signal
    plugin->base.signal_number = 0;
    result = plugin->decimalCompare(plugin, &a, &b);
    if (plugin->base.signal_number) {
        printf("Error - inf > 1 -> Unexpected signal\n");
        errors++;
    }
    if (result != 1) {
        printf("Error - ");
        errors++;
    }
    else printf("OK - ");
    printf("inf > 1\n");

        clear_value(&a);
    clear_value(&b);
    return errors;
}

/* Test decimalNeg */
int test_decimalNeg() {
    value a, result;
    int errors = 0;
    char buffer[32];
    value_init(&a);
    value_init(&result);

    printf("\nTesting decimalNeg()\n");

    // Test -1
    plugin->decimalFromString(plugin, &a, "1");
    plugin->decimalNeg(plugin, &result, &a);
    plugin->decimalToString(plugin, &result, buffer);
    if (strcmp("-1", buffer) != 0) {
        printf("Error - ");
        errors++;
    }
    else printf("OK - ");
    printf("1 -> %s\n", buffer);

    // Test 1
    plugin->decimalFromString(plugin, &a, "-1");
    plugin->decimalNeg(plugin, &result, &a);
    plugin->decimalToString(plugin, &result, buffer);
    if (strcmp("1", buffer) != 0) {
        printf("Error - ");
        errors++;
    }
    else printf("OK - ");
    printf("-1 -> %s\n", buffer);

    // Test 0
    plugin->decimalFromString(plugin, &a, "0");
    plugin->decimalNeg(plugin, &result, &a);
    plugin->decimalToString(plugin, &result, buffer);
    if (strcmp("0", buffer) != 0) {
        printf("Error - ");
        errors++;
    }
    else printf("OK - ");
    printf("0 -> %s\n", buffer);

    // Test with the result being the same as the input
    plugin->decimalFromString(plugin, &a, "1");
    plugin->decimalNeg(plugin, &a, &a);
    plugin->decimalToString(plugin, &a, buffer);
    if (strcmp("-1", buffer) != 0) {
        printf("Error - ");
        errors++;
    }
    else printf("OK - ");
    printf("1 -> %s (inplace)\n", buffer);

        clear_value(&a);
    clear_value(&result);
    return errors;
}

/* Test decimalPow */
int test_decimalPow() {
    value a, b, result;
    int errors = 0;
    char buffer[32];
    value_init(&a);
    value_init(&b);
    value_init(&result);

    printf("\nTesting decimalPow()\n");

    // Test 2^3 = 8
    plugin->decimalFromString(plugin, &a, "2");
    plugin->decimalFromString(plugin, &b, "3");
    plugin->decimalPow(plugin, &result, &a, &b);
    plugin->decimalToString(plugin, &result, buffer);
    if (strcmp("8", buffer) != 0) {
        printf("Error - ");
        errors++;
    }
    else printf("OK - ");
    printf("2^3 = %s\n", buffer);

    // Test 2^0 = 1
    plugin->decimalFromString(plugin, &a, "2");
    plugin->decimalFromString(plugin, &b, "0");
    plugin->decimalPow(plugin, &result, &a, &b);
    plugin->decimalToString(plugin, &result, buffer);
    if (strcmp("1", buffer) != 0) {
        printf("Error - ");
        errors++;
    }
    else printf("OK - ");
    printf("2^0 = %s\n", buffer);

    // Test 2^1 = 2
    plugin->decimalFromString(plugin, &a, "2");
    plugin->decimalFromString(plugin, &b, "1");
    plugin->decimalPow(plugin, &result, &a, &b);
    plugin->decimalToString(plugin, &result, buffer);
    if (strcmp("2", buffer) != 0) {
        printf("Error - ");
        errors++;
    }
    else printf("OK - ");
    printf("2^1 = %s\n", buffer);

    // Test 2^-1 = 0.5
    plugin->decimalFromString(plugin, &a, "2");
    plugin->decimalFromString(plugin, &b, "-1");
    plugin->decimalPow(plugin, &result, &a, &b);
    plugin->decimalToString(plugin, &result, buffer);
    if (strcmp("0.5", buffer) != 0) {
        printf("Error - ");
        errors++;
    }
    else printf("OK - ");
    printf("2^-1 = %s\n", buffer);

        clear_value(&a);
    clear_value(&b);
    clear_value(&result);
    return errors;
}

/* Test Comparison String Function */
int test_decimalCompareString() {
    value a;
    int result;
    int errors = 0;
    value_init(&a);

    printf("\nTesting decimalCompareString()\n");

    // Test 1 == 1
    plugin->decimalFromString(plugin, &a, "1");
    result = plugin->decimalCompareString(plugin, &a, "1");
    if (result != 0) {
        printf("Error - ");
        errors++;
    }
    else printf("OK - ");
    printf("1 == 1\n");

    // Test 1 < 2
    plugin->decimalFromString(plugin, &a, "1");
    result = plugin->decimalCompareString(plugin, &a, "2");
    if (result != -1) {
        printf("Error - ");
        errors++;
    }
    else printf("OK - ");
    printf("1 < 2\n");

    // Test 2 > 1
    plugin->decimalFromString(plugin, &a, "2");
    result = plugin->decimalCompareString(plugin, &a, "1");
    if (result != 1) {
        printf("Error - ");
        errors++;
    }
    else printf("OK - ");
    printf("2 > 1\n");

    // Test with a NaN
    plugin->decimalFromString(plugin, &a, "nan");
    // Clear the signal
    plugin->base.signal_number = 0;
    plugin->decimalCompareString(plugin, &a, "1");
    if (!plugin->base.signal_number) {
        printf("Error - NaN -> No signal\n");
        errors++;
    }
    else printf("OK - NaN -> Signal\n");

    // Test with an Infinity
    plugin->decimalFromString(plugin, &a, "inf");
    // Clear the signal
    plugin->base.signal_number = 0;
    result = plugin->decimalCompareString(plugin, &a, "1");
    if (plugin->base.signal_number) {
        printf("Error - inf > 1 -> Unexpected signal\n");
        errors++;
    }
    if (result != 1) {
        printf("Error - ");
        errors++;
    }
    else printf("OK - ");
    printf("inf > 1\n");

        clear_value(&a);
    return errors;
}

/* Test decimalExtract
 * This function extracts the coefficient and exponent from a decimal number.
 * It is bespoke to the mc_decimal plugin and therefore is high risk and needs
 * comprehensive testing including edge cases
 */

/* Utility function for a single test of decimalExtract */
int testDecimalExtract(char* input, char* expected_coefficient, int64_t expected_exponent) {
    value a;
    int64_t exponent;
    char *coefficient = malloc(plugin->getDigits(plugin) + 14);
    value_init(&a);
    int errors = 0;

    plugin->decimalFromString(plugin, &a, input);
    plugin->decimalExtract(plugin, coefficient, &exponent, &a);
    if (strcmp(expected_coefficient, coefficient) != 0 || exponent != expected_exponent) {
        printf("Error - ");
        errors++;
    }
    else printf("OK - ");
    if (exponent) printf("%s -> %se%lld\n", input, coefficient, (long long)exponent);
    else printf("%s -> %s\n", input, coefficient);

    clear_value(&a);
    free(coefficient);
    return errors;
}

/* Test decimalExtract - test cases */
int test_decimalExtract() {

    int errors = 0;

    printf("\nTesting decimalExtract()\n");

    // Test zero, nan, inf, -inf
    errors += testDecimalExtract("0", "0", 0);
    errors += testDecimalExtract("nan", "nan", 0);
    errors += testDecimalExtract("inf", "inf", 0);
    errors += testDecimalExtract("-inf", "-inf", 0);
    // Test Integer and negative integer
    errors += testDecimalExtract("1234567890123456789", "1.234567890123456789", 18);
    errors += testDecimalExtract("-1234567890123456789", "-1.234567890123456789", 18);
    // Test Normalized floating point numbers (positive and negative)
    errors += testDecimalExtract("1.23456789", "1.23456789", 0);
    errors += testDecimalExtract("-1.23456789", "-1.23456789", 0);
    // Test Normalized floating point numbers with exponent (positive and negative)
    errors += testDecimalExtract("1.23456789e3", "1.23456789", 3);
    errors += testDecimalExtract("-1.23456789e3", "-1.23456789", 3);
    // Test Normalized floating point numbers with negative exponent (positive and negative)
    errors += testDecimalExtract("1.23456789e-3", "1.23456789", -3);
    errors += testDecimalExtract("-1.23456789e-3", "-1.23456789", -3);
    // Test removal of leading zeros
    errors += testDecimalExtract("0000123456789", "1.23456789", 8);
    // Test removal of trailing zeros
    errors += testDecimalExtract("123456789000000000000000000000", "1.23456789", 29);
    // Test Large numbers
    plugin->num_context->digits = 50;
    plugin->syncNumericContext(plugin);
    errors += testDecimalExtract("123456789012345678901234567890", "1.2345678901234567890123456789", 29);
    errors += testDecimalExtract("-123456789012345678901234567890", "-1.2345678901234567890123456789", 29);
    // Test Large numbers with exponent
    errors += testDecimalExtract("123456789012345678901234567890e3", "1.2345678901234567890123456789", 32);
    errors += testDecimalExtract("-123456789012345678901234567890e3", "-1.2345678901234567890123456789", 32);
    // Test Large numbers with negative exponent
    errors += testDecimalExtract("123456789012345678901234567890e-3", "1.2345678901234567890123456789", 26);
    errors += testDecimalExtract("-123456789012345678901234567890e-3", "-1.2345678901234567890123456789", 26);
    // Test Large numbers with negative exponent and leading zeros
    errors += testDecimalExtract("1234567890123456789012345678901e-30", "1.234567890123456789012345678901", 0);
    errors += testDecimalExtract("-1234567890123456789012345678901e-30", "-1.234567890123456789012345678901", 0);
    // Test Large numbers with negative exponent and trailing zeros
    errors += testDecimalExtract("123456789012345678901234567890e-3", "1.2345678901234567890123456789", 26);
    errors += testDecimalExtract("-123456789012345678901234567890e-3", "-1.2345678901234567890123456789", 26);
    // Test Large numbers with negative exponent and leading and trailing zeros
    errors += testDecimalExtract("123456789012345678901234567890e-30", "1.2345678901234567890123456789", -1);
    errors += testDecimalExtract("-123456789012345678901234567890e-30", "-1.2345678901234567890123456789", -1);
    /* Test Large numbers with smaller digits setting */
    plugin->num_context->digits = 20;
    plugin->syncNumericContext(plugin);
    errors += testDecimalExtract("123456789012345678901234567890", "1.234567890123456789", 29);
    errors += testDecimalExtract("-123456789012345678901234567890", "-1.234567890123456789", 29);
    // Test Large numbers with exponent
    errors += testDecimalExtract("123456789012345678901234567890e3", "1.234567890123456789", 32);
    errors += testDecimalExtract("-123456789012345678901234567890e3", "-1.234567890123456789", 32);
    // Test Large numbers with negative exponent
    errors += testDecimalExtract("123456789012345678901234567890e-3", "1.234567890123456789", 26);
    errors += testDecimalExtract("-123456789012345678901234567890e-3", "-1.234567890123456789", 26);
    // Test Large numbers with negative exponent and leading zeros
    errors += testDecimalExtract("123456789012345678901234567890e-30", "1.234567890123456789", -1);
    errors += testDecimalExtract("-123456789012345678901234567890e-30", "-1.234567890123456789", -1);
    // Test Large numbers with negative exponent and trailing zeros
    errors += testDecimalExtract("123456789012345678901234567890e-3", "1.234567890123456789", 26);
    errors += testDecimalExtract("-123456789012345678901234567890e-3", "-1.234567890123456789", 26);
    // Test Large numbers with negative exponent and leading and trailing zeros
    errors += testDecimalExtract("123456789012345678901234567890e-30", "1.234567890123456789", -1);
    errors += testDecimalExtract("-123456789012345678901234567890e-30", "-1.234567890123456789", -1);
    // Test factors of 10
    errors += testDecimalExtract("1000000000", "1", 9);
    errors += testDecimalExtract("1000000000000000000", "1", 18);
    errors += testDecimalExtract("-1000000000", "-1", 9);
    errors += testDecimalExtract("-1000000000000000000", "-1", 18);
    errors += testDecimalExtract("10", "1", 1);
    errors += testDecimalExtract("-10", "-1", 1);
    errors += testDecimalExtract("0.00001", "1", -5);
    // Test all 9s
    errors += testDecimalExtract("999999999999999999", "9.99999999999999999", 17);
    errors += testDecimalExtract("-999999999999999999", "-9.99999999999999999", 17);
    // Finally, Test Floating point numbers (positive and negative) with over 100 digit
    plugin->num_context->digits = 200;
    plugin->syncNumericContext(plugin);
    errors += testDecimalExtract("1234567890123456789012345678900123456789001234567890012345678900123456789001234567890012345678900123456789001234567890012345678900123456789001234567890e-300",
        "1.23456789012345678901234567890012345678900123456789001234567890012345678900123456789001234567890012345678900123456789001234567890012345678900123456789",
        -150);

    /* A stored decimal can cross into a narrower numeric context without
     * losing its existing coefficient. Buffer sizing must account for the
     * value as well as the active context. */
    {
        value wide;
        rxinteger exponent;
        char *coefficient;
        size_t required;

        value_init(&wide);
        plugin->num_context->digits = 50;
        plugin->syncNumericContext(plugin);
        plugin->decimalFromString(
                plugin, &wide, "123456789012345678901234567890");
        plugin->num_context->digits = 18;
        plugin->syncNumericContext(plugin);
        required = plugin->getRequiredStringSize(plugin, &wide);
        coefficient = malloc(required);
        plugin->decimalExtract(plugin, coefficient, &exponent, &wide);
        if (strcmp(coefficient, "1.2345678901234567890123456789") != 0 ||
            exponent != 29 || required < strlen(coefficient) + 1u) {
            printf("Error - value-aware decimal extraction buffer sizing\n");
            errors++;
        }
        free(coefficient);
        clear_value(&wide);
        plugin->num_context->digits = 200;
        plugin->syncNumericContext(plugin);
    }

    return errors;
}

// Test is zero
int test_isZero() {
    value input;
    int result;
    int errors = 0;
    value_init(&input);

    printf("\nTesting isZero()\n");

    // Test 0
    plugin->decimalFromString(plugin, &input, "0");
    result = plugin->decimalIsZero(plugin, &input);
    if (result != 1) {
        printf("Error - ");
        errors++;
    }
    else printf("OK - ");
    printf("decNumber: 0 -> isZero: %d\n", result);

    // Test -0
    plugin->decimalFromString(plugin, &input, "-0");
    result = plugin->decimalIsZero(plugin, &input);
    if (result != 1) {
        printf("Error - ");
        errors++;
    }
    else printf("OK - ");
    printf("decNumber: -0 -> isZero: %d\n", result);

    // Test 1
    plugin->decimalFromString(plugin, &input, "1");
    result = plugin->decimalIsZero(plugin, &input);
    if (result != 0) {
        printf("Error - ");
        errors++;
    }
    else printf("OK - ");
    printf("decNumber: 1 -> isZero: %d\n", result);

    // Test -1
    plugin->decimalFromString(plugin, &input, "-1");
    result = plugin->decimalIsZero(plugin, &input);
    if (result != 0) {
        printf("Error - ");
        errors++;
    }
    else printf("OK - ");
    printf("decNumber: -1 -> isZero: %d\n", result);

    // Test with an exponent
    plugin->decimalFromString(plugin, &input, "1e-10");
    result = plugin->decimalIsZero(plugin, &input);
    if (result != 0) {
        printf("Error - ");
        errors++;
    }
    else printf("OK - ");
    printf("decNumber: 1e-10 -> isZero: %d\n", result);

        clear_value(&input);
    return errors;
}

// Test decimalTruncate - which truncates (round down - towards zero) to an integer
int test_decimalTruncate() {
    value input, result;
    int errors = 0;
    char buffer[32];
    value_init(&input);
    value_init(&result);

    printf("\nTesting decimalTruncate()\n");

    // Test 1.23456789 -> 1
    plugin->decimalFromString(plugin, &input, "1.23456789");
    plugin->decimalTruncate(plugin, &result, &input);
    plugin->decimalToString(plugin, &result, buffer);
    if (strcmp("1", buffer) != 0) {
        printf("Error - ");
        errors++;
    }
    else printf("OK - ");
    printf("1.23456789 -> %s\n", buffer);

    // Test -1.23456789 -> -1
    plugin->decimalFromString(plugin, &input, "-1.23456789");
    plugin->decimalTruncate(plugin, &result, &input);
    plugin->decimalToString(plugin, &result, buffer);
    if (strcmp("-1", buffer) != 0) {
        printf("Error - ");
        errors++;
    }
    else printf("OK - ");
    printf("-1.23456789 -> %s\n", buffer);

    // Test 1234567890123456789.987654321 -> 1234567890123456789
    plugin->decimalFromString(plugin, &input, "1234567890123456789.987654321");
    plugin->decimalTruncate(plugin, &result, &input);
    plugin->decimalToString(plugin, &result, buffer);
    if (strcmp("1234567890123456789", buffer) != 0) {
        printf("Error - ");
        errors++;
    }
    else printf("OK - ");
    printf("1234567890123456789.987654321 -> %s\n", buffer);

    // Test with an exponent
    plugin->decimalFromString(plugin, &input, "1234567890123456789.987654321e2");
    plugin->decimalTruncate(plugin, &result, &input);
    plugin->decimalToString(plugin, &result, buffer);
    if (strcmp("123456789012345678998", buffer) != 0) {
        printf("Error - ");
        errors++;
    }
    else printf("OK - ");
    printf("1234567890123456789.987654321e2 -> %s\n", buffer);

        clear_value(&input);
    clear_value(&result);
    return errors;
}

// Test decimalRound - which rounds (round half up even) to an integer
int test_decimalRound() {
    value input, result;
    int errors = 0;
    char buffer[32];
    value_init(&input);
    value_init(&result);

    printf("\nTesting decimalRound()\n");

    // Test 1.23456789 -> 1
    plugin->decimalFromString(plugin, &input, "1.23456789");
    plugin->decimalRound(plugin, &result, &input);
    plugin->decimalToString(plugin, &result, buffer);
    if (strcmp("1", buffer) != 0) {
        printf("Error - ");
        errors++;
    }
    else printf("OK - ");
    printf("1.23456789 -> %s\n", buffer);

    // Test -1.23456789 -> -1
    plugin->decimalFromString(plugin, &input, "-1.23456789");
    plugin->decimalRound(plugin, &result, &input);
    plugin->decimalToString(plugin, &result, buffer);
    if (strcmp("-1", buffer) != 0) {
        printf("Error - ");
        errors++;
    }
    else printf("OK - ");
    printf("-1.23456789 -> %s\n", buffer);

    // Test 1234567890123456789.987654321 -> 1234567890123456790
    plugin->decimalFromString(plugin, &input, "1234567890123456789.987654321");
    plugin->decimalRound(plugin, &result, &input);
    plugin->decimalToString(plugin, &result, buffer);
    if (strcmp("1234567890123456790", buffer) != 0) {
        printf("Error - ");
        errors++;
    }
    else printf("OK - ");
    printf("1234567890123456789.987654321 -> %s\n", buffer);

    // Test with an exponent
    plugin->decimalFromString(plugin, &input, "1234567890123456789.987654321e2");
    plugin->decimalRound(plugin, &result, &input);
    plugin->decimalToString(plugin, &result, buffer);
    if (strcmp("123456789012345678999", buffer) != 0) {
        printf("Error - ");
        errors++;
    }
    else printf("OK - ");
    printf("1234567890123456789.987654321e2 -> %s\n", buffer);

        clear_value(&input);
    clear_value(&result);
    return errors;
}

static int check_dec_str(const char *label, const value *v, const char *expected) {
    size_t req = plugin->getRequiredStringSize(plugin, v);
    char *buf = (char *)malloc(req);
    int err = 0;
    plugin->decimalToString(plugin, v, buf);
    if (strcmp(buf, expected) != 0 || plugin->base.signal_number != 0) {
        printf("Error - %s: expected '%s', got '%s' (sig=%d)\n",
               label, expected, buf, plugin->base.signal_number);
        err = 1;
    } else {
        printf("OK - %s: %s\n", label, buf);
    }
    free(buf);
    return err;
}

/* Comprehensive multi-limb 62-bit Base-10^18 tests across 34, 50, and 100 digits */
static int test_multilimb_64bit_decimals(void) {
    value a, b, r, one, three, seven, q1, q2;
    int errors = 0;

    value_init(&a);
    value_init(&b);
    value_init(&r);
    value_init(&one);
    value_init(&three);
    value_init(&seven);
    value_init(&q1);
    value_init(&q2);

    printf("\nTesting multi-limb 62-bit Base-10^18 arithmetic and conversions\n");

    /* 1. IEEE decimal128 width: NUMERIC DIGITS 34 (COMMON / HALF_EVEN) */
    plugin->num_context->digits = 34;
    plugin->num_context->fuzz = 0;
    plugin->num_context->form = NUMERIC_FORM_SCIENTIFIC;
    plugin->num_context->casetype = CASE_LOWER;
    plugin->num_context->standard = NUMERIC_STANDARD_COMMON;
    plugin->syncNumericContext(plugin);

    plugin->decimalFromString(plugin, &a, "123456789012345678901234567890.1234");
    plugin->decimalFromString(plugin, &b, "98765432109876543210987654321.8766");

    plugin->decimalAdd(plugin, &r, &a, &b);
    errors += check_dec_str("add34", &r, "222222221122222222112222222212");

    plugin->decimalSub(plugin, &r, &a, &b);
    errors += check_dec_str("sub34", &r, "24691356902469135690246913568.2468");

    plugin->decimalMul(plugin, &r, &a, &b);
    errors += check_dec_str("mul34", &r, "12193263113702179522618503273482700000000000000000000000000");

    plugin->decimalDiv(plugin, &r, &a, &b);
    errors += check_dec_str("div34", &r, "1.249999988609375000142382812488375");

    if (plugin->decimalCompare(plugin, &a, &b) != 1 ||
        plugin->decimalCompare(plugin, &b, &a) != -1 ||
        plugin->decimalCompare(plugin, &a, &a) != 0 ||
        plugin->decimalCompareString(plugin, &a, "123456789012345678901234567890.123400") != 0) {
        printf("Error - compare34 mismatch\n");
        errors++;
    }

    /* All-9s rollover and HALF_EVEN vs HALF_UP tie-break across 2-limb boundary */
    plugin->decimalFromString(plugin, &a, "9999999999999999999999999999999999");
    plugin->decimalFromString(plugin, &b, "0.5");
    plugin->decimalAdd(plugin, &r, &a, &b);
    errors += check_dec_str("rollover34_all9s", &r, "1e+34");

    plugin->decimalFromString(plugin, &a, "9999999999999999999999999999999998");
    plugin->decimalAdd(plugin, &r, &a, &b);
    errors += check_dec_str("tie34_half_even", &r, "9999999999999999999999999999999998");

    plugin->num_context->standard = NUMERIC_STANDARD_CLASSIC;
    plugin->syncNumericContext(plugin);
    plugin->decimalAdd(plugin, &r, &a, &b);
    errors += check_dec_str("tie34_half_up", &r, "9999999999999999999999999999999999");

    /* 2. 3-limb width: NUMERIC DIGITS 50 (COMMON) */
    plugin->num_context->digits = 50;
    plugin->num_context->standard = NUMERIC_STANDARD_COMMON;
    plugin->syncNumericContext(plugin);

    plugin->decimalFromString(plugin, &a, "123456789012345678901.6789");
    plugin->decimalFromString(plugin, &b, "3.125");
    plugin->decimalDiv(plugin, &r, &a, &b);
    errors += check_dec_str("exact_div50", &r, "39506172483950617248.537248");

    plugin->decimalFromInt(plugin, &one, 1);
    plugin->decimalFromInt(plugin, &three, 3);
    plugin->decimalFromInt(plugin, &seven, 7);
    plugin->decimalDiv(plugin, &q1, &one, &three);
    plugin->decimalDiv(plugin, &q2, &one, &seven);
    plugin->decimalDiv(plugin, &r, &q1, &q2);
    errors += check_dec_str("div50_knuth_3limb", &r, "2.3333333333333333333333333333333333333333333333334");

    /* Cross-context narrowing on DTOS and DNEG: 50 digits -> 18 digits (demotes to inline Tier-1) */
    plugin->num_context->digits = 18;
    plugin->syncNumericContext(plugin);
    errors += check_dec_str("narrow_dtos_50_to_18", &r, "2.33333333333333333");
    plugin->decimalNeg(plugin, &r, &r);
    errors += check_dec_str("narrow_dneg_50_to_18", &r, "-2.33333333333333333");

    /* Engineering + uppercase formatting on multi-limb exponential value (exp 35 > precision - 1 = 33) */
    plugin->num_context->digits = 34;
    plugin->num_context->form = NUMERIC_FORM_ENGINEERING;
    plugin->num_context->casetype = CASE_UPPER;
    plugin->syncNumericContext(plugin);
    plugin->decimalFromString(plugin, &a, "1234567890123456789012345e+35");
    errors += check_dec_str("eng_upper_34", &a, "123.4567890123456789012345E+57");

    /* Restore default context for cleanup */
    plugin->num_context->digits = 20;
    plugin->num_context->form = NUMERIC_FORM_SCIENTIFIC;
    plugin->num_context->casetype = CASE_LOWER;
    plugin->num_context->standard = NUMERIC_STANDARD_COMMON;
    plugin->syncNumericContext(plugin);

    clear_value(&q2);
    clear_value(&q1);
    clear_value(&seven);
    clear_value(&three);
    clear_value(&one);
    clear_value(&r);
    clear_value(&b);
    clear_value(&a);
    return errors;
}

// Main function
int main(int argc, char *argv[]) {
    int errors = 0;
    const char *provider_name = argc > 1 ? argv[1] : "rxvm_mc_decimal";

    // Load the plugin
    printf("decimal contract tests - Loading Dynamic Plugin %s\n",
           provider_name);
    if (load_rxvmplugin(".", (char *)provider_name) != 0) {
        printf("Unable to load the rxvmplugin plugin\n");
        return 1;
    }

    plugin = (decplugin*)get_rxvmplugin(RXVM_PLUGIN_DECIMAL);
    if (!plugin) {
        printf("No default rxvmplugin plugin\n");
        return 1;
    }

    // Create the numeric context and set the digits
    numeric_context num_context;
    num_context.digits = 20; // Big enough for 64-bit int
    num_context.fuzz = 0;
    num_context.form = NUMERIC_FORM_SCIENTIFIC;
    num_context.casetype = CASE_LOWER;
    num_context.standard = NUMERIC_STANDARD_COMMON;
    plugin->num_context = &num_context;
    plugin->syncNumericContext(plugin);

    errors += test_int_tofrom_conversions();
    errors += test_moreDecimalToInteger();
    errors += test_decimalFromDouble();
    errors += test_decimalToDouble();
    errors += test_decimalToString_decimalFromString();
    errors += test_decimalToString_total_contract();
    errors += test_decimalFromInt_total_contract();
    errors += test_basic_decimal_functions();
    errors += test_decimalCompare();
    errors += test_decimalCompareString();
    errors += test_decimalNeg();
    errors += test_decimalPow();
    errors += test_decimalExtract();
    errors += test_isZero();
    errors += test_decimalTruncate();
    errors += test_decimalRound();
    errors += test_multilimb_64bit_decimals();

    plugin->base.free((rxvm_plugin*)plugin);

    return errors;
} // main

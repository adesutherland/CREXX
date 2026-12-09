/*
 * cREXX License (MIT)
 *
 * Dedicated IEEE 754-2008 `Decimal64` / `Decimal128` (`hw_dfp128`) unit test runner.
 */

#include <stdio.h>
#include "dfp128_decimal.h"

int main(void) {
    int errors = rxvm_dfp128_selftest();
    if (errors != 0) {
        printf("FAILED: rxvm_dfp128_selftest (%d errors)\n", errors);
        return 1;
    }
    printf("PASSED: rxvm_dfp128_selftest (IEEE 754-2008 8B Decimal64 & 16B Decimal128 ALU)\n");
    return 0;
}

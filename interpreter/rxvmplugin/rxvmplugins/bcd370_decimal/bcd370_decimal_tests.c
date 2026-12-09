/*
 * cREXX License (MIT)
 *
 * Dedicated S/370 Packed BCD (`ibm_bcd370`) unit & GDA/IEEE/Kahan contract test runner.
 */

#include <stdio.h>
#include "bcd370_decimal.h"

int main(void) {
    int errors = rxvm_bcd370_selftest();
    if (errors != 0) {
        printf("FAILED: rxvm_bcd370_selftest (%d errors)\n", errors);
        return 1;
    }
    printf("PASSED: rxvm_bcd370_selftest (S/370 8B/16B big-endian Packed BCD layout & ALU)\n");
    return 0;
}

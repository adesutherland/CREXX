#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "rxcp_emit.h"

static int failures = 0;

static void expect_present(const char *output, const char *text) {
    if (!strstr(output, text)) {
        fprintf(stderr, "missing combined output: %s", text);
        failures++;
    }
}

static void expect_absent(const char *output, const char *text) {
    if (strstr(output, text)) {
        fprintf(stderr, "unexpected combined output: %s", text);
        failures++;
    }
}

int main(void) {
    const char *input =
        "case_isetattr1_rewrite:\n"
        "   attrlink r1,r2,3\n"
        "   icopy r1,r4\n"
        "   .traceevent \"A\" 6 \"R\" \"I\" \"r\" 1 1 1 0 \"v\" \"\"\n"
        "   unlink r1\n"
        "case_reg_attrseti_rewrite:\n"
        "   attrlink r9,r0,r2\n"
        "   load r10,0\n"
        "   icopy r9,r10\n"
        "   unlink r9\n"
        "case_reg_attrgetf_rewrite:\n"
        "   attrlink r5,r0,r2\n"
        "   .traceevent \"V\" 6 \"R\" \"F\" \"r\" 5 1 1 0 \"v\" \"\"\n"
        "   fcopy r6,r5\n"
        "   unlink r5\n"
        "case_attrgets_rewrite:\n"
        "   attrlink r5,r0,2\n"
        "   .traceevent \"V\" 6 \"R\" \"S\" \"r\" 5 1 1 0 \"sv\" \"\"\n"
        "   scopy r6,r5\n"
        "   unlink r5\n"
        "case_attrsets_rewrite:\n"
        "   attrlink r5,r0,2\n"
        "   scopy r5,r6\n"
        "   .traceevent \"A\" 6 \"R\" \"S\" \"r\" 5 1 1 0 \"sa\" \"\"\n"
        "   unlink r5\n"
        "case_attrgeti_rewrite:\n"
        "   attrlink r5,r0,r2\n"
        "   icopy r6,r5\n"
        "   unlink r5\n"
        "case_unlinked_different_reg:\n"
        "   attrlink r1,r2,3\n"
        "   icopy r1,r4\n"
        "   unlink r2\n"
        "case_barrier_prevents_combine:\n"
        "   attrlink r1,r2,3\n"
        "   .srcstep 1 1 17 \"x.crexx\" 1 1 1 \"x\"\n"
        "   icopy r1,r4\n"
        "   unlink r1\n"
        "case_no_retired_compounds:\n"
        "   setattrs r1,6\n"
        "   iadd r2,r3,1\n"
        "   attrlink r4,r1,r2\n"
        "   minattrs r1,r2,1\n"
        "   attrlink r3,r1,r2\n"
        "   unlink r1\n"
        "   unlink r2\n"
        "   unlink r3\n"
        "   br done10\n";
    char *output = rxcp_combine_superinstructions(input);

    if (!output) return 2;

    expect_present(output, "case_isetattr1_rewrite:\n   attrseti r2,3,r4\n");
    expect_present(output, "\"r\" 4 1 1 0 \"v\"");
    expect_present(output, "case_reg_attrseti_rewrite:\n   load r10,0\n   attrseti r0,r2,0\n");
    expect_present(output, "case_reg_attrgetf_rewrite:\n   attrgetf r6,r2,r0\n");
    expect_present(output, "\"r\" 6 1 1 0 \"v\"");
    expect_present(output, "case_attrgets_rewrite:\n   attrgets r6,2,r0\n");
    expect_present(output, "\"r\" 6 1 1 0 \"sv\"");
    expect_present(output, "case_attrsets_rewrite:\n   attrsets r0,2,r6\n");
    expect_present(output, "\"r\" 6 1 1 0 \"sa\"");
    expect_present(output, "case_attrgeti_rewrite:\n   attrgeti r6,r2,r0\n");
    expect_present(output, "case_unlinked_different_reg:\n   attrlink r1,r2,3\n   icopy r1,r4\n   unlink r2\n");
    expect_present(output, "case_barrier_prevents_combine:\n   attrlink r1,r2,3\n   .srcstep");
    expect_absent(output, "setlinkattr1");
    expect_absent(output, "minlinkattr1");
    expect_absent(output, "unlinkn");
    expect_absent(output, "unlinkbr");

    free(output);
    if (failures) return 1;
    puts("rxcp superinstruction combiner: pass");
    return 0;
}

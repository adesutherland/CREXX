#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "rxvmintp.h"
/* Host console fixture only: the entry must select the raw SDK contract. */
static void custom_say(const char *text, size_t length) {
    fwrite(text, 1, length, stdout);
}
void mainframe_set_text_conversion(int enabled) {
    const char *input = getenv("CREXX_TEST_READONLY_STDOUT");
    assert(!enabled);
    /* Force a real write failure in this VM only. Keep CTest's own output open. */
    if (input && !freopen(input, "rb", stdout)) {
        perror("read-only console fixture");
        exit(2);
    }
    if (getenv("CREXX_TEST_CUSTOM_SAY")) rxvm_setsayexit_bytes(custom_say);
    if (getenv("CREXX_TEST_CONSOLE_UNBUFFERED")) setvbuf(stdout, NULL, _IONBF, 0);
}

/* cREXX License (MIT).
 * Standalone native counterpart of condition-c.crexx's specific test contract.
 * Preserve one-shot NOVALUE transfer, saved 7, OFF fallback and exit zero.
 * This fixed-name model is not a general Rexx pool or runtime implementation.
 * Static state keeps modified values defined across longjmp.
 */
#include <setjmp.h>
#include <stdio.h>
#include <string.h>

typedef struct {
    jmp_buf trap;
    int novalue_on;
    const char *saved;
    const char *condition_name;
} Context;
static Context context;

static const char *read_symbol(const char *name) {
    if (strcmp(name, "saved") == 0) return context.saved;
    if (context.novalue_on) {
        context.novalue_on = 0;
        context.condition_name = "NOVALUE";
        longjmp(context.trap, 1);
    }
    return name;
}
int main(void) {
    context.saved = "7";
    context.novalue_on = 1;
    if (setjmp(context.trap) == 0) {
        puts(read_symbol("NEVER_SET"));
        puts("UNREACHED");
        return 99;
    }
    puts(context.condition_name);
    puts(context.novalue_on ? "ON" : "OFF");
    puts(read_symbol("saved"));
    puts(read_symbol("SECOND_UNSET"));
    return 0;
}

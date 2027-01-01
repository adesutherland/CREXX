/* Exercise value allocation failures without exhausting the host. */
#undef NDEBUG
#include <assert.h>
#include <setjmp.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include "platform.h"
#include "rxbin.h"
#include "rxvalue.h"
#include "rxvmmemory.h"
static jmp_buf failure;
static int fail_alloc;
static const char *reported;
static void *fault_malloc(size_t bytes) { return fail_alloc ? NULL : malloc(bytes); }
static void *fault_values(rxvm_memory_worker *worker, size_t count) {
    (void)worker;
    return fail_alloc ? NULL : calloc(count, sizeof(value));
}
static void fault_panic(const char *operation) { reported = operation; longjmp(failure, 1); }
#undef RX_PANIC_OOM
#define RX_PANIC_OOM(operation, bytes, detail) fault_panic(operation)
#define malloc fault_malloc
#define rxvm_memory_alloc_values fault_values
#include "rxvmvars.h"
#undef rxvm_memory_alloc_values
/* Use the same allocation and panic hooks in the linked-attribute owner. */
#include "../rxvmref.c"
#undef malloc

static void test_linked_attribute_allocation(void) {
    rxvm_obj_box parent = {0};
    value *slots[1] = {NULL};
    parent.attributes = slots;
    parent.max_num_attributes = 1;
    rxvm_attrlink_quarantine_enter();
    fail_alloc = 1;
    reported = NULL;
    if (!setjmp(failure)) {
        rxvm_attrlink_quarantine_try_defer(&parent, NULL, NULL);
        assert(!"a live alias cannot fall back to immediate storage release");
    }
    assert(reported && strstr(reported, "ATTRLINK"));
    fail_alloc = 0;
    rxvm_attrlink_quarantine_leave();
}

int main(void) {
    int worker;
    for (worker = 0; worker <= 1; worker++) {
        value *v;
        fail_alloc = 1; reported = NULL;
        if (!setjmp(failure)) {
            if (worker) value_f_in(NULL); else value_f();
            assert(!"value factory failed to report exhaustion");
        }
        assert(reported && strstr(reported, worker ? "worker value" : "standalone value"));
        fail_alloc = 0;
        v = worker ? value_f_in(NULL) : value_f();
        assert(v && v->kind == RXVM_VAL_NONE && !rxvm_str_len(v) &&
               !rxvm_attrs(v) && !rxvm_num_attrs(v));
        free(v);
    }
    test_linked_attribute_allocation();
    puts("PASS worker, standalone and linked attribute allocation failures");
    return 0;
}

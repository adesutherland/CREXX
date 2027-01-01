/* cREXX License (MIT). Finalizer ownership in retired value backing. */
#include "rxvm.h"
#include "platform.h"
#include "rxvmintp.h"
#include "rxvmvars.h"
#include "rxastree.h"
#include <stdio.h>
#if !defined(CREXX_VM_SINGLE_THREADED)
#ifdef _WIN32
#include <windows.h>
#else
#include <pthread.h>
#endif
#endif

static int failures;
static int finalizers;
#define CHECK(condition) do { if (!(condition)) { \
    fprintf(stderr, "FAIL line %d: %s\n", __LINE__, #condition); ++failures; \
} } while (0)

static void finalize_payload(void *item) {
    size_t length = 0;
    const rxvm_native_payload_ops *ops = NULL;
    const unsigned char *bytes = get_native_payload((value *)item, &length, &ops, NULL);
    CHECK(bytes && length == 1 && *bytes == 0x5a);
    ++finalizers;
}

static const rxvm_native_payload_ops payload_ops = {
    "retired-frame-test.payload", NULL, finalize_payload
};

static void mark(value *target) {
    const unsigned char byte = 0x5a;
    CHECK(set_native_payload(target, &byte, 1, &payload_ops, 0) == 0);
}

static const rxvm_native_payload_ops raw_ops = {
    "retired-frame-test.raw", NULL, NULL
};

#if !defined(CREXX_VM_SINGLE_THREADED)
static void copy_payload(void *destination, void *source);
static const rxvm_native_payload_ops copying_ops = {
    "retired-frame-test.copy", copy_payload, NULL
};

static void copy_payload(void *destination, void *source) {
    size_t length = 0;
    void *bytes = get_native_payload((value *)source, &length, NULL, NULL);
    /* The wrapper must admit the hook before its own setter can mark TLS. */
    CHECK(rxvm_native_payload_scan_required());
    CHECK(set_native_payload((value *)destination, bytes, length, &copying_ops, 0) == 0);
}

typedef struct admission_probe {
    value *source;
    int binary_only;
    int initially_clean, admitted, sticky;
} admission_probe;

static void check_copy_admission(admission_probe *probe) {
    value destination = {0};
    size_t length = 0;
    const unsigned char *bytes;
    probe->initially_clean = !rxvm_native_payload_scan_required();
    if (probe->binary_only) copy_binary_value(&destination, probe->source);
    else copy_value(&destination, probe->source);
    probe->admitted = rxvm_native_payload_scan_required();
    bytes = get_native_payload(&destination, &length, NULL, NULL);
    CHECK(bytes && length == 1 && *bytes == 0x5a);
    CHECK(rxvm_value_native_ops(&destination) == rxvm_value_native_ops(probe->source));
    clear_value(&destination);
    probe->sticky = rxvm_native_payload_scan_required();
}

#ifdef _WIN32
static DWORD WINAPI copy_on_fresh_thread(LPVOID argument) {
    check_copy_admission((admission_probe *)argument);
    return 0;
}
#else
static void *copy_on_fresh_thread(void *argument) {
    check_copy_admission((admission_probe *)argument);
    return NULL;
}
#endif

static void fresh_receiver(value *source, int binary_only) {
    admission_probe probe = {source, binary_only, 0, 0, 0};
#ifdef _WIN32
    HANDLE thread = CreateThread(NULL, 0, copy_on_fresh_thread, &probe, 0, NULL);
    CHECK(thread != NULL);
    if (!thread) return;
    CHECK(WaitForSingleObject(thread, INFINITE) == WAIT_OBJECT_0);
    CHECK(CloseHandle(thread));
#else
    pthread_t thread;
    int created = pthread_create(&thread, NULL, copy_on_fresh_thread, &probe);
    CHECK(created == 0);
    if (created != 0) return;
    CHECK(pthread_join(thread, NULL) == 0);
#endif
    CHECK(probe.initially_clean && probe.admitted && probe.sticky);
}
#endif

int main(void) {
    value owned = {0}, transferred = {0}, destination = {0}, borrowed = {0};
    value admitted = {0};
    const unsigned char byte = 0x5a;
    value *inactive;

    CHECK(!rxvm_native_payload_scan_required());
    rxvm_native_payload_note_ops(NULL);
    CHECK(!rxvm_native_payload_scan_required());
    CHECK(set_native_payload(&admitted, &byte, 1, &raw_ops, 0) == 0);
    CHECK(rxvm_native_payload_scan_required());
#if !defined(CREXX_VM_SINGLE_THREADED)
    /* A sender's sticky bit cannot stand in for admission on its receiver.
     * Join each read-only borrow before changing or releasing the source. */
    fresh_receiver(&admitted, 0);
    fresh_receiver(&admitted, 1);
    clear_value(&admitted);
    CHECK(set_native_payload(&admitted, &byte, 1, &copying_ops, 0) == 0);
    fresh_receiver(&admitted, 0);
#endif
    clear_value(&admitted);
    CHECK(rxvm_native_payload_scan_required());

    set_num_attributes(&owned, 3);
    set_num_attributes(&owned, 2);
    CHECK(rxvm_num_attrs(&owned) == 2 && rxvm_attrs(&owned));
    if (!rxvm_attrs(&owned)) return 1;
    set_num_attributes(rxvm_attr_at(&owned, 0), 2);
    mark(rxvm_attr_at(rxvm_attr_at(&owned, 0), 0));
    mark(rxvm_attr_at(&owned, 1));
    inactive = rxvm_attrs(&owned)[rxvm_value_max_attributes(&owned) - 1];
    CHECK(inactive != NULL && inactive != rxvm_attr_at(&owned, 0) &&
          inactive != rxvm_attr_at(&owned, 1));
    if (inactive) mark(inactive);

    /* Boxed references to external values never transfer native-payload ownership. */
    mark(&borrowed);
    {
        rxvm_reference_context refs = {0};
        rxvm_reference_cell *cell = rxvm_reference_identity_for_context(
                &refs, &borrowed, RXVM_REF_GLOBAL, NULL, 0, "borrowed");
        CHECK(cell != NULL);
        if (cell) rxvm_reference_value_set_payload(rxvm_attr_at(rxvm_attr_at(&owned, 0), 1), cell);
        finalize_retired_native_payloads(&owned);
        CHECK(finalizers == 3);
        CHECK(rxvm_value_native_ops(&borrowed) == &payload_ops);
        CHECK(rxvm_value_native_ops(rxvm_attr_at(&owned, 1)) == NULL);
        CHECK(rxvm_value_native_ops(rxvm_attr_at(rxvm_attr_at(&owned, 0), 0)) == NULL);
        CHECK(inactive && rxvm_value_native_ops(inactive) == NULL);
        finalize_retired_native_payloads(&owned);
        CHECK(finalizers == 3);
        clear_value(&owned);
        CHECK(finalizers == 3);
        rxvm_reference_identity_release(&borrowed);
        rxvm_reference_context_free(&refs);
    }

    mark(&transferred);
    move_value(&destination, &transferred);
    finalize_retired_native_payloads(&transferred);
    CHECK(finalizers == 3 && rxvm_value_native_ops(&transferred) == NULL);
    CHECK(rxvm_value_native_ops(&destination) == &payload_ops);
    clear_value(&destination);
    CHECK(finalizers == 4);
    clear_value(&transferred);
    clear_value(&borrowed);
    CHECK(finalizers == 5);

    printf("RETIRED_NATIVE_PAYLOAD|failures=%d\n", failures);
    return failures ? 1 : 0;
}

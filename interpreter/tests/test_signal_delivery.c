/* cREXX License (MIT). Public embedding oracle for atomic event publication. */
#include "rxvml.h"
#include "crexxpa.h"
#include <stdio.h>
#include <string.h>

typedef struct delivery_probe {
    rxvml_context *context;
    int mutate;
    int callback_calls;
    int nested_calls;
    int errors;
} delivery_probe;

static int failures;
void rxvm_addfunc(rxpa_libfunc, char *, char *, char *, char *);
static void copy_payload(void *destination, void *source);
static const rxvm_native_payload_ops payload_ops = {
    "signal.delivery.probe", copy_payload, NULL
};

static void check(int condition, const char *message) {
    if (condition) return;
    fprintf(stderr, "FAIL: %s\n", message);
    ++failures;
}

static void copy_payload(void *destination, void *source) {
    const rxvm_native_payload_ops *ops = NULL;
    unsigned int flags = 0;
    size_t length = 0;
    void *data = rxvml_get_native_payload((rxvml_value *)source,
                                         &length, &ops, &flags);
    if (data && ops == &payload_ops && length == sizeof(delivery_probe *))
        (void)rxvml_set_native_payload((rxvml_value *)destination,
                                       data, length, &payload_ops, flags);
}

/* Reentry and mutation are ordinary native-call effects, never COPY effects.
 * The bytecode handler captures its original tag before making this call. */
static void callback(rxinteger count, rxpa_attribute_value *arguments,
                     rxpa_attribute_value result, rxpa_attribute_value signal) {
    delivery_probe *probe = NULL;
    const rxvm_native_payload_ops *ops = NULL;
    size_t length = 0;
    void *data = count == 1 && arguments
            ? rxvml_get_native_payload(arguments[0], &length, &ops, NULL) : NULL;
    rxvml_set_int(result, 0); rxvml_set_int(signal, 0);
    if (!data || ops != &payload_ops || length != sizeof(probe)) {
        rxvml_set_int(signal, SIGNAL_FAILURE);
        return;
    }
    memcpy(&probe, data, sizeof(probe));
    ++probe->callback_calls;
    if (probe->mutate) {
        rxvml_value *reference = rxvml_get_attribute(probe->context, arguments[0], 1);
        rxvml_value *reply = NULL;
        int status = -1;
        ++probe->nested_calls;
        if (reference) status = rxvml_call_procedure_descriptor(probe->context,
                "rxsig1|signal_delivery.mutate|.int|reference=.object",
                1, &reference, &reply);
        if (status != 0) ++probe->errors;
        if (reply) rxvml_value_free(reply);
        if (reference) rxvml_value_free(reference);
        if (status != 0) {
            rxvml_set_int(signal, SIGNAL_FAILURE);
            return;
        }
    }
    rxvml_set_int(result, 1);
}

static void run_case(const char *image, int mutate) {
    delivery_probe probe;
    delivery_probe *payload_probe = &probe;
    rxvml_value *target = NULL, *payload = NULL, *reply = NULL, *tag = NULL;
    rxvml_value *arguments[2];
    rxinteger handler_tag = -1, final_tag = -1;
    int status;
    memset(&probe, 0, sizeof(probe));
    probe.mutate = mutate;
    probe.context = rxvml_create(NULL, 0);
    check(probe.context != NULL, "could not create delivery context");
    if (!probe.context) return;
    if (rxvml_load_module_file(probe.context, image) <= 0) {
        check(0, "could not load delivery image");
        goto cleanup;
    }
    target = rxvml_value_new(probe.context);
    payload = rxvml_object_new(probe.context, 1);
    if (!target || !payload) {
        check(0, "could not allocate owned delivery values");
        goto cleanup;
    }
    if (rxvml_set_native_payload(payload, &payload_probe, sizeof(payload_probe),
                                &payload_ops, 0)) {
        check(0, "could not attach delivery payload");
        goto cleanup;
    }
    arguments[0] = target; arguments[1] = payload;
    status = rxvml_call_procedure_descriptor(probe.context,
        "rxsig1|signal_delivery.trigger|.int|target=.object,payload=.object",
        2, arguments, &reply);
    check(status == 0, "event delivery or nested callback did not return normally");
    if (reply) check(rxvml_to_int(probe.context, reply, &handler_tag) == 0,
                     "handler did not return its scalar observation");
    check(handler_tag == 1, "handler did not receive an initialized runtime_signal shell");
    tag = rxvml_get_attribute(probe.context, target, 1);
    check(tag && rxvml_to_int(probe.context, tag, &final_tag) == 0 &&
          final_tag == (mutate ? 17 : 1), "ordinary callback did not preserve its actual mutation");
    check(probe.callback_calls == 1 && probe.nested_calls == (mutate ? 1 : 0) &&
          probe.errors == 0, "ordinary callback lost reference identity or nested-call cleanup");
    if (status || handler_tag != 1 || final_tag != (mutate ? 17 : 1) ||
        probe.callback_calls != 1 || probe.nested_calls != (mutate ? 1 : 0) || probe.errors) {
        fprintf(stderr, "delivery mode=%d status=%d handler=%lld final=%lld callbacks=%d nested=%d errors=%d\n",
                mutate, status, (long long)handler_tag, (long long)final_tag,
                probe.callback_calls, probe.nested_calls, probe.errors);
    }
cleanup:
    if (tag) rxvml_value_free(tag);
    if (reply) rxvml_value_free(reply);
    if (payload) rxvml_value_free(payload);
    if (target) rxvml_value_free(target);
    rxvml_destroy(probe.context);
}

int main(int argc, char **argv) {
    int image;
    if (argc != 3) return 2;
    rxvm_addfunc(callback, "signal_delivery.callback", "b", ".int", "payload=.object");
    for (image = 1; image < argc; ++image) {
        run_case(argv[image], 0);
        run_case(argv[image], 1);
    }
    printf("SIGNAL_DELIVERY|failures=%d\n", failures);
    return failures ? 1 : 0;
}

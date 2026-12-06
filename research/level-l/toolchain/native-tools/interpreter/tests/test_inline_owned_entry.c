/* cREXX License (MIT). Exact private entry ownership and context lifetime. */
#include "rxvml_inline_private.h"
#include "rxvmref.h"
#include <stdio.h>

static int failures;
#define CHECK(c) do { if (!(c)) { fprintf(stderr, "FAIL line %d: %s\n", __LINE__, #c); ++failures; } } while (0)

static rxvml_inline_procedure *resolve(rxvml_context *ctx, size_t first,
        size_t last, const char *member, const char *descriptor, int method) {
    rxvml_inline_procedure *pin = NULL;
    int status = rxvml_inline_resolve_owned(ctx, first, last, member,
            descriptor, method, &pin);
    if (status) {
        const char *message = NULL;
        rxvml_last_error(ctx, &message);
        fprintf(stderr, "owned resolve %s: %d %s\n", descriptor, status,
                message ? message : "unavailable");
    }
    CHECK(status == 0 && pin);
    return pin;
}

static void expect_int(rxvml_context *ctx, rxvml_inline_procedure *pin,
        rxvml_value *receiver, size_t argc, rxvml_value **arguments,
        rxinteger expected, const char *label) {
    rxvml_value *result = NULL;
    rxinteger number = 0;
    int status = rxvml_inline_call_owned(ctx, pin, receiver, argc, arguments, &result);
    int matches = result && !rxvml_to_int(ctx, result, &number) && number == expected;
    if (status || !matches) {
        const char *message = NULL;
        rxvml_last_error(ctx, &message);
        fprintf(stderr, "owned call %s: status=%d result=%s value=%lld expected=%lld: %s\n",
                label, status, result ? "present" : "absent", (long long)number,
                (long long)expected, message ? message : "unavailable");
    }
    CHECK(status == 0);
    CHECK(matches);
    rxvml_value_free(result);
}

int main(int argc, char **argv) {
    rxvml_context *ctx, *other, *bad, *replacement;
    rxvml_inline_procedure *echo = NULL, *method = NULL, *imported = NULL, *aliased = NULL, *absent = NULL;
    rxvml_inline_procedure *setref = NULL, *storevoid = NULL, *rebind = NULL, *fail = NULL;
    rxvml_value *argument = NULL, *receiver = NULL, *field = NULL, *result = NULL;
    size_t shadow_first, shadow_last, first, last;
    int loaded;
    if (argc != 5) return 2;
    ctx = rxvml_create(NULL, 0u); other = rxvml_create(NULL, 0u);
    CHECK(ctx && other);
    if (!ctx || !other) {
        rxvml_destroy(ctx); rxvml_destroy(other); return 1;
    }
    shadow_first = rxvml_inline_module_count(ctx) + 1u;
    loaded = rxvml_load_module_file(ctx, argv[1]); CHECK(loaded > 0);
    shadow_last = (size_t)loaded;
    first = rxvml_inline_module_count(ctx) + 1u;
    loaded = rxvml_load_module_file(ctx, argv[2]); CHECK(loaded > 0);
    last = (size_t)loaded;
    CHECK(last > first); /* One load contains the owner and its import member. */
    CHECK(rxvml_inline_seal_context(ctx) == 0);
    echo = resolve(ctx, first, last, "rxvml_inline_owner",
            "rxsig1|authority.echo|.int|x=.int", 0);
    method = resolve(ctx, first, last, "rxvml_inline_owner.rxas",
            "rxsig1|authority.box.add|.int|x=.int", 1);
    imported = resolve(ctx, first, last, "rxvml_inline_import",
            "rxsig1|authority.imported|.int|", 0);
    aliased = resolve(ctx, first, last, "rxvml_inline_owner",
            "rxsig1|authority.aliased|.int|", 0);
    setref = resolve(ctx, first, last, "rxvml_inline_owner",
            "rxsig1|authority.box.setref|reference .int|x=.int", 1);
    storevoid = resolve(ctx, first, last, "rxvml_inline_owner",
            "rxsig1|authority.box.storevoid|.void|x=.int", 1);
    rebind = resolve(ctx, first, last, "rxvml_inline_owner",
            "rxsig1|authority.box.rebind|.int|other=.object", 1);
    fail = resolve(ctx, first, last, "rxvml_inline_owner",
            "rxsig1|authority.box.fail|.void|", 1);
    CHECK(rxvml_inline_resolve_owned(ctx, shadow_first, shadow_last,
            "rxvml_inline_owner", "rxsig1|authority.echo|.int|x=.int", 0, &absent) == 1 && !absent);
    rxvml_inline_procedure_free(absent); absent = NULL;
    if (setref && storevoid && rebind && fail) {
        rxvml_value *owned = rxvml_array_new(ctx, 1u), *other_value = rxvml_array_new(ctx, 1u);
        rxvml_value *number = rxvml_value_new(ctx), *first_ref = NULL, *second_ref = NULL;
        rxvml_value *out = NULL;
        value *first_target = NULL;
        rxinteger copied = 0;
        CHECK(owned && other_value && number);
        if (owned && other_value && number) {
            rxvml_set_int(number, 42);
            CHECK(rxvml_inline_call_owned(ctx, setref, owned, 1u, &number, &first_ref) == 0 && first_ref);
            if (first_ref) first_target = rxvm_reference_cell_target(((value *)first_ref)->reference_payload);
            CHECK(first_target && first_target->int_value == 42);
            rxvml_set_int(number, 43);
            CHECK(rxvml_inline_call_owned(ctx, setref, owned, 1u, &number, &second_ref) == 0 && second_ref);
            CHECK(first_target && first_target->int_value == 43 && first_ref && second_ref &&
                    ((value *)first_ref)->reference_payload == ((value *)second_ref)->reference_payload);
            rxvml_set_int(number, 44);
            CHECK(rxvml_inline_call_owned(ctx, storevoid, owned, 1u, &number, &out) == 0);
            rxvml_value_free(out); out = NULL;
            CHECK(first_target && first_target->int_value == 44);
            CHECK(!rxvml_to_int(ctx, number, &copied) && copied == 50); /* Explicit copyback remains. */
            rxvml_set_int(number, 99);
            CHECK(rxvml_array_set(ctx, other_value, 1u, number) == 0);
            expect_int(ctx, rebind, owned, 1u, &other_value, 0, "receiver rebinding is local");
            CHECK(first_target && first_target->int_value == 44);
            CHECK(rxvml_inline_call_owned(ctx, fail, owned, 0u, NULL, &out) == -1 && !out);
            CHECK(first_target && first_target->int_value == 9);
            rxvml_set_int(number, 45);
            rxvml_value_free(second_ref); second_ref = NULL;
            CHECK(rxvml_inline_call_owned(ctx, setref, owned, 1u, &number, &second_ref) == 0 && second_ref);
            CHECK(first_target && first_target->int_value == 45);
        }
        rxvml_value_free(owned);
        CHECK(!first_ref || !rxvm_reference_cell_target(((value *)first_ref)->reference_payload));
        CHECK(!second_ref || !rxvm_reference_cell_target(((value *)second_ref)->reference_payload));
        rxvml_value_free(out); rxvml_value_free(first_ref); rxvml_value_free(second_ref);
        rxvml_value_free(other_value); rxvml_value_free(number);
    }
    CHECK(rxvml_inline_resolve_owned(ctx, first, last,
            "rxvml_inline_owner", "rxsig1|authority.absent|.int|", 0, &absent) == 1 && !absent);
    rxvml_inline_procedure_free(absent); absent = NULL;
    CHECK(rxvml_inline_resolve_owned(ctx, first, last,
            "rxvml_inline_owner", "rxsig1|authority.echo|.float|x=.int", 0, &absent) == -1 && !absent);
    rxvml_inline_procedure_free(absent); absent = NULL;
    CHECK(rxvml_inline_resolve_owned(ctx, first, last,
            "rxvml_inline_import", "rxsig1|authority.helper|.int|", 0, &absent) == -1 && !absent);
    rxvml_inline_procedure_free(absent); absent = NULL;
    CHECK(rxvml_inline_resolve_owned(ctx, first, last,
            "rxvml_inline_owner", "rxsig1|authority.unbound|.int|", 0, &absent) == -1 && !absent);
    rxvml_inline_procedure_free(absent); absent = NULL;
    argument = rxvml_value_new(ctx); receiver = rxvml_array_new(ctx, 1u);
    field = rxvml_value_new(ctx); CHECK(argument && receiver && field);
    if (argument && receiver && field && echo && method && imported && aliased) {
        rxvml_set_int(argument, 37);
        expect_int(ctx, echo, NULL, 1u, &argument, 37, "direct private echo");
        rxvml_set_int(argument, 5); rxvml_set_int(field, 8);
        CHECK(rxvml_array_set(ctx, receiver, 1u, field) == 0);
        expect_int(ctx, method, receiver, 1u, &argument, 13, "receiver method add");
        expect_int(ctx, imported, NULL, 0u, NULL, 43, "owned imported helper");
        expect_int(ctx, aliased, NULL, 0u, NULL, 47, "owned namespaced local procedure");
        CHECK(rxvml_inline_call_owned(ctx, method, NULL, 1u, &argument, &result) == -1 && !result);
        CHECK(rxvml_inline_call_owned(ctx, echo, receiver, 1u, &argument, &result) == -1 && !result);
        CHECK(rxvml_inline_call_owned(other, echo, NULL, 1u, &argument, &result) == -1 && !result);
        CHECK(rxvml_load_module_file(ctx, argv[3]) > 0);
        CHECK(rxvml_inline_call_owned(ctx, echo, NULL, 1u, &argument, &result) == -1 && !result);
        CHECK(rxvml_inline_seal_context(ctx) == -1);
    }
    rxvml_value_free(field); rxvml_value_free(receiver); rxvml_value_free(argument);
    rxvml_destroy(ctx);
    replacement = rxvml_create(NULL, 0u); CHECK(replacement);
    CHECK(rxvml_inline_call_owned(replacement, echo, NULL, 0u, NULL, &result) == -1 && !result);
    CHECK(rxvml_inline_call_owned(other, echo, NULL, 0u, NULL, &result) == -1 && !result);
    rxvml_inline_procedure_free(echo); rxvml_inline_procedure_free(method);
    rxvml_inline_procedure_free(imported); rxvml_inline_procedure_free(aliased);
    rxvml_inline_procedure_free(setref); rxvml_inline_procedure_free(storevoid);
    rxvml_inline_procedure_free(rebind); rxvml_inline_procedure_free(fail);
    rxvml_destroy(other); rxvml_destroy(replacement);
    bad = rxvml_create(NULL, 0u); CHECK(bad);
    if (bad) {
        CHECK(rxvml_load_module_file(bad, argv[2]) > 0);
        CHECK(rxvml_load_module_file(bad, argv[4]) > 0);
        CHECK(rxvml_inline_seal_context(bad) == -1);
        rxvml_destroy(bad);
    }
    printf("PRIVATE_INLINE_OWNED|failures=%d\n", failures);
    return failures ? 1 : 0;
}

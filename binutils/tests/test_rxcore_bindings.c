/* cREXX License (MIT). Core ownership uses the runtime's exact signatures. */
#include "../rxcore_bindings.h"
#include "rxbin.h"
#include "rxsignature.h"
#include <stdio.h>

/* Exercise the production walker with the two allocation failure paths under
 * test control. Nothing in the installed library needs a fault-injection API. */
static int fail_index, fail_signature, index_attempts, live_indexes;
static void *test_index_alloc(size_t count, size_t size) {
    void *memory;
    ++index_attempts;
    memory = fail_index ? NULL : calloc(count, size);
    if (memory) ++live_indexes;
    return memory;
}
static void test_index_free(void *memory) {
    if (memory) --live_indexes;
    free(memory);
}
static int test_signature_equal(const char *left, const char *right) {
    return fail_signature ? -1 : rx_sig_provider_text_equal(left, right);
}
#define calloc test_index_alloc
#define free test_index_free
#define rx_sig_provider_text_equal test_signature_equal
#include "../rxcore_bindings.c"
#undef rx_sig_provider_text_equal
#undef free
#undef calloc

#define CHECK(test) do { if (!(test)) { \
    fprintf(stderr, "Core binding check failed at line %d: %s\n", __LINE__, #test); \
    return 1; } } while (0)

/* Hand-build the in-memory layout so the assembler cannot normalize the
 * original symbol spelling, reorder metadata, or reject a negative fixture. */
enum { fixture_capacity = 256 * 1024 };
typedef struct fixture {
    unsigned char *bytes;
    size_t used;
    int head, tail;
} fixture;

static size_t add_record(fixture *f, enum const_pool_type kind, size_t size) {
    size_t offset = f->used;
    chameleon_constant *record;
    size = (size + 7u) & ~(size_t)7u;
    if (size > fixture_capacity - offset) abort();
    record = (chameleon_constant *)(f->bytes + offset);
    memset(record, 0, size);
    record->size_in_pool = size;
    record->type = kind;
    f->used += size;
    if (kind >= META_FUNC) {
        meta_entry *entry = (meta_entry *)record;
        entry->prev = f->tail;
        entry->next = -1;
        if (f->tail < 0) f->head = (int)offset;
        else ((meta_entry *)(f->bytes + f->tail))->next = (int)offset;
        f->tail = (int)offset;
    }
    return offset;
}

static size_t add_string(fixture *f, const char *text) {
    size_t length = strlen(text);
    size_t offset = add_record(f, STRING_CONST, offsetof(string_constant, string) + length + 1u);
    string_constant *s = (string_constant *)(f->bytes + offset);
    s->string_len = length;
#ifndef NUTF8
    s->string_chars = length;
#endif
    memcpy(s->string, text, length + 1u);
    return offset;
}

static meta_provider_constant *add_provider(fixture *f, const char *id, const char *symbol, unsigned flags) {
    size_t offset = add_record(f, META_PROVIDER, sizeof(meta_provider_constant));
    meta_provider_constant *record = (meta_provider_constant *)(f->bytes + offset);
    record->provider = add_string(f, id);
    record->symbol = add_string(f, symbol);
    record->flags = flags;
    return record;
}

static meta_func_constant *add_function(fixture *f, const char *symbol, const char *type, const char *args) {
    size_t offset = add_record(f, META_FUNC, sizeof(meta_func_constant));
    meta_func_constant *record = (meta_func_constant *)(f->bytes + offset);
    record->symbol = add_string(f, symbol);
    record->option = add_string(f, "b");
    record->type = add_string(f, type);
    record->args = add_string(f, args);
    return record;
}

typedef struct expected_row {
    const char *id, *symbol, *type, *args;
    unsigned flags;
    enum rx_core_binding_class classification;
} expected_row;

static const expected_row examples[] = {
    {"rxparse", "rxparse.cursor.next", ".int", "", 1u, RX_CORE_BINDING_MANDATORY},
    {"rxcstream", "_rxcstream.transport.read", ".string", "count=.int", 0u, RX_CORE_BINDING_EXTERNAL},
    {"rxfs", "rxfs.isfile", ".int", "path=.string", 1u, RX_CORE_BINDING_EXTERNAL},
    {"rxinvoke", "rxinvoke.prepare", ".rxinvoke..invocation",
     "binding=.rxinvoke..binding,cells=.rxinvoke..scalar[*],presence=.int[*],extent=.int,bytebudget=.int",
     1u, RX_CORE_BINDING_MANDATORY},
    {"rxroots", "_rxroots.collect_handles", ".int", "expose out=.binary",
     1u, RX_CORE_BINDING_MANDATORY},
    {"rxcheckpoint", "_rxcheckpoint.arm", ".int", "symbol=.string",
     1u, RX_CORE_BINDING_MANDATORY},
    {"rxcheckpoint", "_rxcheckpoint.pending", ".int", "",
     1u, RX_CORE_BINDING_MANDATORY}
};

static int expect_example(const rx_provider_binding *binding, void *data) {
    size_t *count = (size_t *)data;
    const expected_row *row;
    if (*count >= sizeof(examples) / sizeof(examples[0])) return 0;
    row = &examples[(*count)++];
    return strcmp(binding->provider_id, row->id) == 0 && strcmp(binding->symbol, row->symbol) == 0 &&
           strcmp(binding->type, row->type) == 0 && strcmp(binding->args, row->args) == 0 &&
           strcmp(binding->options, "b") == 0 && binding->flags == row->flags &&
           binding->classification == row->classification && binding->function;
}

static int check_examples(fixture f) {
    size_t i, visits = 0u, rows = sizeof(examples) / sizeof(examples[0]);
    for (i = 0u; i < rows; ++i)
        add_provider(&f, examples[i].id, examples[i].symbol, examples[i].flags);
    for (i = rows; i > 0u; --i) {
        const expected_row *row = &examples[i - 1u];
        add_function(&f, row->symbol, row->type, row->args);
    }
    add_function(&f, "rxparse.cursor.next", ".ignored-duplicate", "");
    CHECK(rx_provider_bindings_visit(f.bytes, f.used, f.head, 0, expect_example, &visits, NULL)
          == RX_PROVIDER_OK);
    CHECK(visits == rows && !live_indexes);
    /* A visitor can reject a binding without leaking the per-module index. */
    CHECK(rx_provider_bindings_visit(f.bytes, f.used, f.head, 0, expect_example, &visits, NULL)
          == RX_PROVIDER_VISITOR_FAILED && !live_indexes);
    return 0;
}

static enum rx_provider_status validate(fixture *f, int fold, rx_provider_binding *detail) {
    return rx_provider_bindings_visit(f->bytes, f->used, f->head, fold, NULL, NULL, detail);
}

static int check_errors(fixture f) {
    rx_provider_binding detail;
    meta_func_constant *fn = add_function(&f, "RXPARSE.CURSOR.NEXT", ".int", "");
    meta_provider_constant *provider;
    string_constant *id;
    size_t saved, args, provider_offset;
    fail_index = 1;
    index_attempts = 0;
    CHECK(validate(&f, 0, NULL) == RX_PROVIDER_OK && index_attempts == 0);
    provider = add_provider(&f, "rxparse", "rxparse.cursor.next", 1);
    CHECK(validate(&f, 1, NULL) == RX_PROVIDER_OOM && index_attempts == 1);
    fail_index = 0;
    CHECK(validate(&f, 0, &detail) == RX_PROVIDER_MISSING_FUNCTION);
    CHECK(!strcmp(detail.symbol, "rxparse.cursor.next"));
    CHECK(validate(&f, 1, NULL) == RX_PROVIDER_OK);
    fail_signature = 1;
    CHECK(validate(&f, 1, &detail) == RX_PROVIDER_OOM && detail.classification == RX_CORE_BINDING_ERROR);
    fail_signature = 0;
    fn->type = add_string(&f, ".string");
    CHECK(validate(&f, 1, &detail) == RX_PROVIDER_CONFLICT && detail.classification == RX_CORE_BINDING_CONFLICT);
    fn->type = add_string(&f, ".int");
    args = fn->args;
    fn->args = f.used;
    CHECK(validate(&f, 1, NULL) == RX_PROVIDER_MALFORMED);
    fn->args = args;
    provider_offset = provider->provider;
    provider->provider = add_string(&f, "../provider");
    CHECK(validate(&f, 1, &detail) == RX_PROVIDER_INVALID_ID && !strcmp(detail.provider_id, "../provider"));
    id = (string_constant *)(f.bytes + provider->provider);
    id->string_len = SIZE_MAX;
    CHECK(validate(&f, 1, NULL) == RX_PROVIDER_MALFORMED);
    provider->provider = provider_offset;
    CHECK(validate(&f, 1, NULL) == RX_PROVIDER_OK);
    provider->base.next = f.head;
    CHECK(validate(&f, 1, NULL) == RX_PROVIDER_MALFORMED);
    provider->base.next = -2;
    CHECK(validate(&f, 1, NULL) == RX_PROVIDER_MALFORMED);
    provider->base.next = (int)f.used;
    CHECK(validate(&f, 1, NULL) == RX_PROVIDER_MALFORMED);
    provider->base.next = -1;
    saved = fn->base.base.size_in_pool;
    fn->base.base.size_in_pool = sizeof(meta_entry);
    CHECK(validate(&f, 1, NULL) == RX_PROVIDER_MALFORMED);
    fn->base.base.size_in_pool = saved;
    provider->base.base.size_in_pool = SIZE_MAX;
    CHECK(validate(&f, 1, NULL) == RX_PROVIDER_MALFORMED);
    CHECK(!live_indexes);
    return 0;
}

static int expect_numbered(const rx_provider_binding *binding, void *context) {
    char name[32];
    unsigned *number = (unsigned *)context;
    snprintf(name, sizeof(name), "test.entry%u", *number);
    return !strcmp(binding->symbol, name) && !strcmp(binding->provider_id, "rxfs") &&
           binding->classification == RX_CORE_BINDING_EXTERNAL &&
           !strcmp(binding->type, ((*number)++ % 2u) ? ".string" : ".int");
}

static int check_large_module(fixture f) {
    char name[32];
    unsigned i, visits = 0u;
    for (i = 0u; i < 400u; ++i) {
        snprintf(name, sizeof(name), "test.entry%u", i);
        add_provider(&f, "rxfs", name, 1u);
    }
    for (i = 400u; i > 0u; --i) {
        snprintf(name, sizeof(name), "test.entry%u", i - 1u);
        add_function(&f, name, ((i - 1u) % 2u) ? ".string" : ".int", "");
    }
    CHECK(rx_provider_bindings_visit(f.bytes, f.used, f.head, 0, expect_numbered, &visits, NULL)
          == RX_PROVIDER_OK);
    CHECK(visits == 400u && !live_indexes);
    return 0;
}

int main(void) {
    fixture f = {NULL, 0u, -1, -1};
    CHECK(rx_core_binding_classify("rxparse", "rxparse.cursor.next", "b", ".int", "") == RX_CORE_BINDING_MANDATORY);
    CHECK(rx_core_binding_classify("rxinvoke", "rxinvoke.catalogue.\xc2\xa7" "factory", "b",
        ".rxinvoke..catalogue", "names=.string[*],results=.string[*],args=.string[*],providers=.string[*]") == RX_CORE_BINDING_MANDATORY);
    CHECK(rx_core_binding_classify("rxinvoke", "rxinvoke.prepare", " b ",
        ".rxinvoke..invocation", "binding = .rxinvoke..binding, cells = .rxinvoke..scalar[ ], presence = .int[*], extent = .int, bytebudget = .int") == RX_CORE_BINDING_MANDATORY);
    CHECK(rx_core_binding_classify("rxparse", "rxparse.cursor.next", "b", ".string", "") == RX_CORE_BINDING_CONFLICT);
    CHECK(rx_core_binding_classify("rxparse", "rxparse.cursor.supply", "b", ".void", "renamed=.string") == RX_CORE_BINDING_CONFLICT);
    CHECK(rx_core_binding_classify("rxparse", "rxparse.cursor.supply", "b", ".void", "expose text=.string") == RX_CORE_BINDING_CONFLICT);
    CHECK(rx_core_binding_classify("rxparse", "rxparse.cursor.supply", "b", ".void", "?text=.string") == RX_CORE_BINDING_CONFLICT);
    CHECK(rx_core_binding_classify("rxparse", "rxparse.cursor.next", "g", ".int", "") == RX_CORE_BINDING_CONFLICT);
    CHECK(rx_core_binding_classify("other", "rxparse.cursor.next", "b", ".int", "") == RX_CORE_BINDING_CONFLICT);
    CHECK(rx_core_binding_classify("rxparse", "other.call", "b", ".int", "") == RX_CORE_BINDING_CONFLICT);
    CHECK(rx_core_binding_classify("rxinvoke", "rxparse.cursor.next", "b", ".int", "") == RX_CORE_BINDING_CONFLICT);
    CHECK(rx_core_binding_classify("other", "other.call", "b", ".int", "") == RX_CORE_BINDING_EXTERNAL);
    CHECK(rx_sig_provider_text_equal(" cells = .rxinvoke..scalar[ ], presence=.int[] ",
                                     "cells=.rxinvoke..scalar[*],presence=.int[*]") == 1);
    CHECK(rx_sig_provider_text_equal("text=.string", "renamed=.string") == 0);
    CHECK(rx_sig_provider_text_equal("expose text=.string", "text=.string") == 0);
    CHECK(rx_sig_provider_text_equal("cells=.int[2]", "cells=.int[*]") == 0);
    CHECK(rx_provider_id_valid("9a.Z-0_1") && !rx_provider_id_valid(NULL) &&
          !rx_provider_id_valid("") && !rx_provider_id_valid(".rxfs") &&
          !rx_provider_id_valid("path/module") && !rx_provider_id_valid("x\x80"));
    f.bytes = (unsigned char *)malloc(fixture_capacity);
    CHECK(f.bytes && check_examples(f) == 0 && check_errors(f) == 0 && check_large_module(f) == 0);
    free(f.bytes);
    puts("PASS: provider metadata pairing, catalogue signatures and failure handling");
    return 0;
}

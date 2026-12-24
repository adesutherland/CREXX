#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "platform.h"
#include "rxbin.h"
#include "rxgraph.h"

static uint32_t read_u32le(const unsigned char *bytes) {
    return (uint32_t)bytes[0] |
           ((uint32_t)bytes[1] << 8u) |
           ((uint32_t)bytes[2] << 16u) |
           ((uint32_t)bytes[3] << 24u);
}

static uint64_t read_u64le(const unsigned char *bytes) {
    uint64_t value = 0u;
    unsigned int i;
    for (i = 0u; i < 8u; i++) value |= (uint64_t)bytes[i] << (i * 8u);
    return value;
}

static int check_008_header(FILE *fp, uint32_t expected_modules) {
    unsigned char header[RXBIN008_HEADER_SIZE];
    unsigned char directory[RXBIN008_SECTION_COUNT * RXBIN008_DIRECTORY_ENTRY_SIZE];
    uint32_t i;

    if (fread(header, 1u, sizeof(header), fp) != sizeof(header) ||
        memcmp(header, RXBIN008_MAGIC, 8u) != 0 ||
        read_u32le(header + 8u) != RXBIN008_HEADER_SIZE ||
        read_u32le(header + 12u) != 0u ||
        read_u32le(header + 24u) != RXBIN008_SECTION_COUNT ||
        read_u32le(header + 28u) != expected_modules ||
        read_u64le(header + 32u) != RXBIN008_HEADER_SIZE ||
        fread(directory, 1u, sizeof(directory), fp) != sizeof(directory)) return 0;
    for (i = 0u; i < RXBIN008_SECTION_COUNT; i++) {
        const unsigned char *row = directory + (size_t)i * RXBIN008_DIRECTORY_ENTRY_SIZE;
        uint32_t flags = read_u32le(row + 4u);
        uint64_t stored_size = read_u64le(row + 24u);
        uint64_t expanded_size = read_u64le(row + 32u);
        if (read_u32le(row) != i + 1u ||
            (flags != 0u && flags != RXBIN008_SECTION_LZSS) ||
            read_u32le(row + 8u) != 8u || read_u32le(row + 12u) != 0u ||
            (flags == RXBIN008_SECTION_LZSS
                ? stored_size >= expanded_size
                : stored_size != expanded_size)) return 0;
    }
    return 1;
}

static void free_loaded_modules(module_file **modules, size_t count) {
    size_t i;

    for (i = 0; i < count; i++) {
        if (modules[i]) free_module(modules[i]);
    }
}

static int module_has_source_metadata(const module_file *module) {
    int meta = module->header.meta_head;

    while (meta != -1) {
        const meta_entry *entry = (const meta_entry *)(module->constant + meta);
        if (entry->base.type == META_SOURCE_STEP) return 1;
        meta = entry->next;
    }

    return 0;
}

static int module_has_trace_event_metadata(const module_file *module) {
    int meta = module->header.meta_head;

    while (meta != -1) {
        const meta_entry *entry = (const meta_entry *)(module->constant + meta);
        if (entry->base.type == META_TRACE_EVENT) return 1;
        meta = entry->next;
    }

    return 0;
}

static int module_has_inline_metadata(const module_file *module) {
    int meta = module->header.meta_head;

    while (meta != -1) {
        const meta_entry *entry = (const meta_entry *)(module->constant + meta);
        if (entry->base.type == META_INLINE) return 1;
        meta = entry->next;
    }

    return 0;
}

static int module_task_binding(const module_file *module,
                               const char *expected_symbol,
                               unsigned char binding_out[RX_GRAPH_TASK_BINDING_SIZE]) {
    int meta = module->header.meta_head;

    while (meta != -1) {
        const meta_entry *entry = (const meta_entry *)(module->constant + meta);
        if (entry->base.type == META_TASK_TARGET) {
            const meta_task_target_constant *target =
                (const meta_task_target_constant *)entry;
            const string_constant *symbol =
                (const string_constant *)(module->constant + target->symbol);
            const string_constant *binding =
                (const string_constant *)(module->constant + target->binding);
            RxCallableId callable;
            unsigned int kind;
            RxGraphCallableView view;
            if (symbol->base.type != STRING_CONST ||
                binding->base.type != BINARY_CONST ||
                binding->string_len != RX_GRAPH_TASK_BINDING_SIZE ||
                symbol->string_len != strlen(expected_symbol) ||
                memcmp(symbol->string, expected_symbol, symbol->string_len) != 0 ||
                !rx_graph_task_binding_validate(module->semantic_graph,
                                                (const unsigned char *)binding->string,
                                                &callable,
                                                &kind) ||
                kind != 1u ||
                !rx_graph_callable(module->semantic_graph, callable, &view) ||
                strcmp(view.symbol, expected_symbol) != 0) return 0;
            if (binding_out) {
                memcpy(binding_out,
                       binding->string,
                       RX_GRAPH_TASK_BINDING_SIZE);
            }
            return 1;
        }
        meta = entry->next;
    }
    return 0;
}

static int read_standalone_task_binding(
        unsigned char binding_out[RX_GRAPH_TASK_BINDING_SIZE]) {
    FILE *fp;
    rxbin_reader reader;
    module_file *module = 0;
    int ok;

    fp = fopen("tests_link_provider_a.rxbin", "rb");
    if (!fp) return 0;
    rxbin_reader_init_file(&reader, fp);
    ok = rxbin_reader_next_module(&reader, &module) == 0 &&
         module_task_binding(module, "linktest.helper", binding_out);
    rxbin_reader_close(&reader);
    fclose(fp);
    free_module(module);
    return ok;
}

static int check_linked_success_format(void) {
    FILE *fp;
    rxbin_reader reader;
    module_file *module_a = 0;
    module_file *module_b = 0;
    int rc = 1;
    expose_proc_constant *imported_expose;
    proc_constant *imported_proc;
    unsigned char standalone_binding[RX_GRAPH_TASK_BINDING_SIZE];
    unsigned char linked_binding[RX_GRAPH_TASK_BINDING_SIZE];

    if (!read_standalone_task_binding(standalone_binding)) {
        fprintf(stderr, "Standalone image has an invalid sealed task binding\n");
        return 0;
    }

    fp = fopen("tests_linked_success.rxbin", "rb");
    if (!fp) {
        fprintf(stderr, "Failed to open tests_linked_success.rxbin\n");
        return 0;
    }

    if (!check_008_header(fp, 2u)) {
        fprintf(stderr, "Linked image is not a canonical two-module RXBIN 008 container\n");
        goto done;
    }

    rewind(fp);
    rxbin_reader_init_file(&reader, fp);
    if (rxbin_reader_next_module(&reader, &module_a) != 0 ||
        rxbin_reader_next_module(&reader, &module_b) != 0) {
        fprintf(stderr, "Failed to decode linked modules through rxbin_reader\n");
        rxbin_reader_close(&reader);
        goto done;
    }
    rxbin_reader_close(&reader);

    if (!module_a->shared_constant_pool || !module_b->shared_constant_pool) {
        fprintf(stderr, "Linked modules are not backed by a shared pool object\n");
        goto done;
    }

    if (module_a->shared_constant_pool != module_b->shared_constant_pool ||
        module_a->constant != module_b->constant) {
        fprintf(stderr, "Linked modules do not share the same pool in memory\n");
        goto done;
    }
    if (!module_a->semantic_graph ||
        module_a->semantic_graph != module_b->semantic_graph) {
        fprintf(stderr, "Linked modules do not share the image semantic graph\n");
        goto done;
    }

    imported_expose = (expose_proc_constant *)(module_a->constant + module_a->header.expose_head);
    if (imported_expose->base.type != EXPOSE_PROC_CONST || !imported_expose->imported) {
        fprintf(stderr, "Linked root module lost its imported expose entry\n");
        goto done;
    }
    imported_proc = (proc_constant *)(module_a->constant + imported_expose->procedure);
    if (imported_proc->base.type != PROC_CONST || imported_proc->next != -1) {
        fprintf(stderr, "Linked imported procedure stub has an invalid next pointer\n");
        goto done;
    }
    if (module_has_inline_metadata(module_a) || module_has_inline_metadata(module_b)) {
        fprintf(stderr, "Default linked image still contains inline metadata\n");
        goto done;
    }
    if (!module_has_trace_event_metadata(module_a)) {
        fprintf(stderr, "Default linked image lost trace-event metadata\n");
        goto done;
    }
    if (!(module_task_binding(module_a, "linktest.helper", linked_binding) ||
          module_task_binding(module_b, "linktest.helper", linked_binding))) {
        fprintf(stderr, "Linked image has an invalid sealed task binding\n");
        goto done;
    }
    if (memcmp(standalone_binding + 12u,
               linked_binding + 12u,
               32u) == 0) {
        fprintf(stderr, "Linker did not reseal the task binding for the linked graph\n");
        goto done;
    }

    rc = 0;

done:
    if (fp) fclose(fp);
    free_module(module_a);
    free_module(module_b);
    return rc == 0;
}

static int check_inline_preserve_format(void) {
    FILE *fp;
    rxbin_reader reader;
    module_file *module_a = 0;
    module_file *module_b = 0;
    int ok = 0;

    fp = fopen("tests_linked_inline.rxbin", "rb");
    if (!fp) {
        fprintf(stderr, "Failed to open tests_linked_inline.rxbin\n");
        return 0;
    }

    rxbin_reader_init_file(&reader, fp);
    if (rxbin_reader_next_module(&reader, &module_a) != 0 ||
        rxbin_reader_next_module(&reader, &module_b) != 0) {
        fprintf(stderr, "Failed to decode inline-preserving linked modules through rxbin_reader\n");
        goto done;
    }

    if (!module_has_inline_metadata(module_a) && !module_has_inline_metadata(module_b)) {
        fprintf(stderr, "Inline-preserving linked image lost inline metadata\n");
        goto done;
    }

    ok = 1;

done:
    rxbin_reader_close(&reader);
    fclose(fp);
    free_module(module_a);
    free_module(module_b);
    return ok;
}

static int check_stripped_format(void) {
    FILE *fp;
    rxbin_reader reader;
    module_file *module_a = 0;
    module_file *module_b = 0;
    int ok = 0;

    fp = fopen("tests_linked_stripped.rxbin", "rb");
    if (!fp) {
        fprintf(stderr, "Failed to open tests_linked_stripped.rxbin\n");
        return 0;
    }

    rxbin_reader_init_file(&reader, fp);
    if (rxbin_reader_next_module(&reader, &module_a) != 0 ||
        rxbin_reader_next_module(&reader, &module_b) != 0) {
        fprintf(stderr, "Failed to decode stripped linked modules through rxbin_reader\n");
        goto done;
    }

    if (module_has_source_metadata(module_a) || module_has_source_metadata(module_b)) {
        fprintf(stderr, "Stripped linked image still contains source-step metadata\n");
        goto done;
    }
    if (module_has_trace_event_metadata(module_a) || module_has_trace_event_metadata(module_b)) {
        fprintf(stderr, "Stripped linked image still contains trace-event metadata\n");
        goto done;
    }

    ok = 1;

done:
    rxbin_reader_close(&reader);
    fclose(fp);
    free_module(module_a);
    free_module(module_b);
    return ok;
}

static int check_record_stream_concatenation(void) {
    FILE *fp;
    rxbin_reader reader;
    module_file *modules[8];
    size_t count = 0;
    int read_rc;
    int ok = 0;

    memset(modules, 0, sizeof(modules));

    fp = fopen("tests_record_stream_combo.rxbin", "rb");
    if (!fp) {
        fprintf(stderr, "Failed to open tests_record_stream_combo.rxbin\n");
        return 0;
    }

    rxbin_reader_init_file(&reader, fp);
    do {
        read_rc = rxbin_reader_next_module(&reader, &modules[count]);
        if (read_rc == 0) {
            count++;
            if (count > sizeof(modules) / sizeof(modules[0])) {
                fprintf(stderr, "Too many modules decoded from concatenated record stream\n");
                goto done;
            }
        }
    } while (read_rc == 0);

    if (read_rc != 1 || count != 6) {
        fprintf(stderr, "Unexpected module count in concatenated record stream (rc=%d count=%lu)\n",
                read_rc, (unsigned long)count);
        goto done;
    }

    if (!modules[0]->shared_constant_pool || !modules[3]->shared_constant_pool ||
        modules[0]->shared_constant_pool == modules[3]->shared_constant_pool) {
        fprintf(stderr, "Standalone RXBIN 008 containers did not retain distinct pool ownership\n");
        goto done;
    }

    if (!modules[1]->shared_constant_pool || modules[1]->shared_constant_pool != modules[2]->shared_constant_pool) {
        fprintf(stderr, "First linked image did not keep a shared pool across its members\n");
        goto done;
    }

    if (!modules[4]->shared_constant_pool || modules[4]->shared_constant_pool != modules[5]->shared_constant_pool) {
        fprintf(stderr, "Second linked image did not keep a shared pool across its members\n");
        goto done;
    }

    if (modules[1]->shared_constant_pool == modules[4]->shared_constant_pool) {
        fprintf(stderr, "Concatenated linked images incorrectly reused the previous shared pool\n");
        goto done;
    }
    if (modules[1]->semantic_graph != modules[2]->semantic_graph ||
        modules[4]->semantic_graph != modules[5]->semantic_graph ||
        modules[1]->semantic_graph == modules[4]->semantic_graph) {
        fprintf(stderr, "Concatenated RXBIN 008 containers have invalid graph ownership boundaries\n");
        goto done;
    }

    ok = 1;

done:
    rxbin_reader_close(&reader);
    fclose(fp);
    free_loaded_modules(modules, count);
    return ok;
}

int main(void) {
    if (!check_linked_success_format()) return 1;
    if (!check_inline_preserve_format()) return 1;
    if (!check_stripped_format()) return 1;
    if (!check_record_stream_concatenation()) return 1;
    return 0;
}

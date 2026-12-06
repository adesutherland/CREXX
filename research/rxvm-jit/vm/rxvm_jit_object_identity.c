#include "rxvmintp.h"
#include "rxvm_jit_sites.h"
#include "rxsha256.h"

static int hash_module(rx_sha256_context *hash, const module *mod)
{
    const module_file *file = mod->file;
    const bin_space *image = &mod->segment;
    if (!file || mod->native || !mod->name || !image->binary ||
        image->inst_size > SIZE_MAX / sizeof(*image->binary))
        return 0;

    const uint64_t header[] = {
        image->inst_size, image->const_size, (uint64_t)image->globals,
        (uint64_t)mod->proc_head, (uint64_t)mod->expose_head, (uint64_t)mod->meta_head,
        file->semantic_module_index, file->graph_operands, file->semantic_graph != NULL
    };
    if (!rx_sha256_update(hash, header, sizeof(header)) ||
        !rx_sha256_update(hash, file->header.FILE_VERSION, sizeof(file->header.FILE_VERSION)) ||
        !rx_sha256_update(hash, mod->name, strlen(mod->name) + 1) ||
        !rx_sha256_update(hash, image->binary, image->inst_size * sizeof(*image->binary)) ||
        !rx_sha256_update(hash, image->const_pool, image->const_size))
        return 0;
    if (file->semantic_graph) {
        unsigned char digest[RX_SHA256_DIGEST_SIZE];
        return rx_graph_digest(file->semantic_graph, digest) &&
               rx_sha256_update(hash, digest, sizeof(digest));
    }
    return 1;
}

static int hash_frame(rx_sha256_context *hash, const rxvm_jit_general_frame *frame,
                      size_t module_index)
{
    const uint64_t fields[] = {
        module_index, frame->entry_pc, frame->locals_count, frame->owned_locals,
        frame->parent, frame->call_node, frame->continuation_node, frame->continuation_pc,
        frame->argument_reg, frame->argument_count, frame->call_form,
        frame->warm_call1_pc != NULL, frame->warm_argument, frame->warm_result
    };
    return rx_sha256_update(hash, fields, sizeof(fields));
}

static int hash_node(rx_sha256_context *hash, const rxvm_jit_general_node *node)
{
    const uint64_t shape[] = {
        node->pc, node->frame, node->op, node->predicate, node->operand_count,
        node->edge_count, node->helper != NULL, node->reference_source,
        node->type_flags, node->type_preserve
    };
    if (!rx_sha256_update(hash, shape, sizeof(shape))) return 0;
    for (size_t i = 0; i < node->operand_count; ++i) {
        const rxvm_jit_general_operand *operand = &node->operands[i];
        uint64_t value = 0;
        if (operand->kind == 'R') value = operand->value.reg;
        if (operand->kind == 'I') value = (uint64_t)operand->value.literal;
        const uint64_t fields[] = {(unsigned char)operand->kind, value};
        if (!rx_sha256_update(hash, fields, sizeof(fields))) return 0;
    }
    for (size_t i = 0; i < node->edge_count; ++i) {
        const rxvm_jit_general_edge *edge = &node->edges[i];
        const uint64_t fields[] = {edge->pc, edge->node, edge->reason};
        if (!rx_sha256_update(hash, fields, sizeof(fields))) return 0;
    }
    return 1;
}

int rxvm_jit_reusable_identity(const module *mod, const rxvm_jit_region *region,
                               unsigned char digest[RXVM_JIT_IMAGE_DIGEST_SIZE])
{
    if (!mod || !region || region->kind != RXVM_JIT_GENERAL_LOOP || region->latch_pc != SIZE_MAX ||
        !region->general || !digest)
        return 0;

    const rxvm_jit_general *general = region->general;
    const uint64_t shape[] = {
        region->header_pc, region->exit_pc, general->count, general->direct_nodes,
        general->helper_nodes, general->exit_edges, general->frame_count, general->vm_step_nodes,
        general->locals_count, general->int_offset, general->reference_payload_offset,
        general->native_ops_offset, general->strlen_nodes, general->string_length_offset,
        general->string_chars_offset, general->status_offset, general->utf8_valid_count_mask,
        (uint64_t)general->profile, (uint64_t)general->test_poll, (uint64_t)general->warm_call1,
        general->frame_counts != NULL
    };
    rx_sha256_context hash;
    rx_sha256_init(&hash);
    if (!rx_sha256_update(&hash, shape, sizeof(shape)) || !hash_module(&hash, mod)) return 0;

    /* CALL targets use live bindings. Include the current canonical inputs
     * for every module whose code was actually admitted to this region. */
    const module *modules[RXVM_JIT_GENERAL_MAX_FRAMES] = {mod};
    size_t module_count = 1;
    for (size_t i = 0; i < general->frame_count; ++i) {
        const rxvm_jit_general_frame *frame = &general->frames[i];
        const proc_runtime *procedure = frame->procedure;
        if (!procedure || !procedure->binarySpace || !procedure->binarySpace->module) return 0;
        const module *owner = procedure->binarySpace->module;
        size_t index = 0;
        while (index < module_count && modules[index] != owner) ++index;
        if (index == module_count) {
            if (module_count == RXVM_JIT_GENERAL_MAX_FRAMES || !hash_module(&hash, owner)) return 0;
            modules[module_count++] = owner;
        }
        if (!hash_frame(&hash, frame, index)) return 0;
    }
    for (size_t i = 0; i < general->count; ++i)
        if (!hash_node(&hash, &general->nodes[i])) return 0;
    rx_sha256_final(&hash, digest);
    return 1;
}

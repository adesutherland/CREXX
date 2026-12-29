/* cREXX License (MIT). Mandatory VM-core heap-root & checkpoint declarations. */
#ifndef CREXX_RXVMROOTS_H
#define CREXX_RXVMROOTS_H

#include <stddef.h>
#include <stdint.h>

struct rxvm_context;
struct stack_frame;

enum {
    RXVM_FRAME_HEAP_HANDLE_DIRTY = 4u
};

typedef struct rxvm_core_func_binding {
    const char *provider_id;
    const char *symbol;
    const char *type;
    const char *args;
} rxvm_core_func_binding;

extern const rxvm_core_func_binding rxvm_roots_bindings[];
extern const size_t rxvm_roots_binding_count;
extern const char rxvm_roots_provider_id[];
extern const char rxvm_checkpoint_provider_id[];

void rxvm_roots_init(void);
void rxvm_roots_free_context(struct rxvm_context *context);
void rxvm_clear_frame_heap_handles(struct stack_frame *frame);
int rxvm_checkpoint_is_armed(const struct rxvm_context *context);
void rxvm_checkpoint_disarm_context(struct rxvm_context *context);
int rxvm_checkpoint_poll(struct rxvm_context *context, struct stack_frame *current_frame);

#endif

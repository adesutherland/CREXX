#pragma once
#include <stddef.h>

typedef struct { const char *data; size_t length; } Text;
typedef struct { void *context; void (*write)(void *, int, Text); } Output;
void *ae_create(void);
void ae_destroy(void *engine);
// Fields 0..2 are bundle identifier, scalar result and diagnostic.
int ae_command(void *engine, Text environment, Text operation, Text source,
               Text *bindings, size_t count, Output output);

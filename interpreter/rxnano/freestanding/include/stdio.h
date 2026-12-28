#ifndef RXNANO_FS_STDIO_H
#define RXNANO_FS_STDIO_H
#include <stddef.h>
#include <stdarg.h>
typedef struct FILE FILE;
int vsnprintf(char *buf, size_t cap, const char *fmt, va_list ap);
int snprintf(char *buf, size_t cap, const char *fmt, ...);
int sscanf(const char *str, const char *fmt, ...);
#endif

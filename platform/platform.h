/*
 * cREXX License (MIT)
 *
 * Copyright (c) 2020-2026 Adrian Sutherland, Peter Jacob, René Jansen
 *
 * Permission is hereby granted, free of charge, to any person obtaining a copy
 * of this software and associated documentation files (the "Software"), to deal
 * in the Software without restriction, including without limitation the rights
 * to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
 * copies of the Software, and to permit persons to whom the Software is
 * furnished to do so, subject to the following conditions:
 *
 * The above copyright notice and this permission notice shall be included in all
 * copies or substantial portions of the Software.
 *
 * THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
 * IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
 * FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
 * AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
 * LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
 * OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE
 * SOFTWARE.
 */

//
// Platform Specific functions
//

#ifndef CREXX_PLATFORM_H
#define CREXX_PLATFORM_H
#define MAXFILEPATH 4096
#include "platform_config.h"

#include <stdio.h>
#include <stddef.h>
#include <stdarg.h>
#include "crexx_license.h"
#include "rxinteger.h"

#if defined(CREXX_VM_COMPACT) && defined(__OPTIMIZE_SIZE__)
/* Let a size-optimizing compiler (-Os/-Oz) share helpers instead of forcing
 * expansion at every VM handler; -O3 Release rxlean builds inline hot helpers. */
# define RX_INLINE static
# define RX_MOSTLYINLINE static
# define RX_FLATTEN
#elif defined(__clang__) || defined(__GNUC__)
# ifdef NDEBUG  // RELEASE
#  define RX_INLINE static inline __attribute__((always_inline))
#  define RX_MOSTLYINLINE static inline
#  define RX_FLATTEN __attribute__((flatten))
# else // DEBUG
#  define RX_INLINE static
#  define RX_MOSTLYINLINE static
#  define RX_FLATTEN
# endif
#elif defined(_MSC_VER)
# ifdef NDEBUG  // RELEASE
#  define RX_INLINE static inline
#  define RX_MOSTLYINLINE static inline
#  define RX_FLATTEN
# else
#  define RX_INLINE static
#  define RX_MOSTLYINLINE static
#  define RX_FLATTEN
# endif
#else
# define RX_INLINE static
# define RX_MOSTLYINLINE static
# define RX_FLATTEN
# warning "Functions may not be inlined as intended"
#endif

#if defined(__STDC_VERSION__) && __STDC_VERSION__ >= 199901L
#define RX_FUNCTION_NAME __func__
#elif defined(__GNUC__) || defined(__clang__) || defined(_MSC_VER)
#define RX_FUNCTION_NAME __FUNCTION__
#else
#define RX_FUNCTION_NAME "unknown"
#endif

#define RX_OOM_UNKNOWN_SIZE ((size_t)-1)

/*
 * Standard allocation failure diagnostics. Use RX_REPORT_OOM when the caller
 * can return an error, and RX_PANIC_OOM when the current code path already
 * treats allocation failure as unrecoverable. Detail is optional and goes
 * straight to stderr. Pass NULL for environment-derived paths and arguments.
 */
void rx_report_out_of_memory(const char *operation, size_t requested_bytes,
                             const char *detail, const char *source_file,
                             int source_line, const char *function_name);
#if defined(_MSC_VER)
__declspec(noreturn)
#elif defined(__GNUC__) || defined(__clang__)
__attribute__((__noreturn__))
#endif
void rx_panic_out_of_memory(const char *operation, size_t requested_bytes,
                            const char *detail, const char *source_file,
                            int source_line, const char *function_name);

#define RX_REPORT_OOM(operation, requested_bytes, detail) \
    rx_report_out_of_memory((operation), (requested_bytes), (detail), __FILE__, __LINE__, RX_FUNCTION_NAME)

#define RX_PANIC_OOM(operation, requested_bytes, detail) \
    rx_panic_out_of_memory((operation), (requested_bytes), (detail), __FILE__, __LINE__, RX_FUNCTION_NAME)

/*
 * Read a seekable file from the beginning, or a sequential stream from its
 * current position. The caller frees the buffer; two trailing NUL bytes are
 * provided for scanners. Returns NULL with *bytes == 0 on failure.
 */
char* file2buf(FILE *file, size_t *bytes);

/*
 * Function checks if a file exists
 * dir can be null
 * returns 1 if the file exists
 */
int fileexists(char *name, char *type, char *dir);

/*
 * Function opens and returns a file handle
 * dir can be null - the default is platform specific (e.g. ./ )
 * mode - is the fopen() file mode
 */
FILE *openfile(char *name, char *type, char *dir, char *mode);
/* Binary build artifacts use openfile's naming and search rules. On hosted
 * filesystems, finish publishes a complete sibling atomically only when bytes
 * differ. CMS and TSO retain their native stream and dataset semantics.
 * Call finish exactly once after a successful open, passing zero to discard
 * a failed writer's output. Finish returns zero on success, -1 on failure. */
typedef struct {
    FILE *stream;
    char *destination;
    char *temporary;
} platform_output;
FILE *platform_output_open(platform_output *output, const char *name,
                           const char *type, const char *dir);
int platform_output_finish(platform_output *output, int success);
/* A complete logical path through the same text/native naming boundary. */
FILE *platform_fopen(const char *path, const char *mode);
/* Native text storage is independent of its codec. DEFAULT preserves the
 * platform's established exchange-file policy; explicit layouts are captured
 * by the newly opened stream. Binary modes always preserve raw bytes. */
#define CREXX_TEXT_STORAGE_DEFAULT (-1)
#define CREXX_TEXT_STORAGE_BYTES 0
#define CREXX_TEXT_STORAGE_RECORDS 1
FILE *platform_fopen_storage(const char *path, const char *mode, int storage);
#if defined(CREXX_PLATFORM_TSO)
FILE *crexx_tso_openfile(const char *, const char *, const char *, const char *);
FILE *crexx_tso_openfile_storage(const char *, const char *, const char *, const char *, int);
char *crexx_tso_dirfirst(const char *, const char *, const char *, void **);
char *crexx_tso_dirnext(void **);
void crexx_tso_dirclose(void **);
#endif

/* Select the external encoding for subsequently opened text streams. Existing
 * streams retain their selected codec and storage layout; binary modes bypass
 * conversion. Native IBM1047 defaults to records, exchange pages to bytes. */
int platform_text_encoding(const char *encoding);
/* Text emitted by cREXX to a native mainframe standard stream. */
int platform_console_text_write(FILE *stream, const char *text, size_t length);
/* UTF-8 bytes at the VM text boundary; stdin is native IBM1047. Ordinary
 * file streams have already selected their codec when opened. */
int platform_text_getc(FILE *stream);
/* A diagnostic character, never a binary/byte instruction. */
int platform_text_putc(int byte, FILE *stream);
#if defined(CREXX_MAINFRAME_ELF)
int platform_vfprintf(FILE *stream, const char *format, va_list args);
int platform_fprintf(FILE *stream, const char *format, ...);
int platform_printf(const char *format, ...);
int platform_fputs(const char *text, FILE *stream);
int platform_puts(const char *text);
/* stdio declarations above are complete before forwarding first-party text
 * diagnostics. Non-console streams retain their existing libc behavior. */
#if !defined(CREXX_PLATFORM_STDIO_IMPLEMENTATION)
#define vfprintf platform_vfprintf
#define fprintf platform_fprintf
#define printf platform_printf
#define fputs platform_fputs
#define puts platform_puts
#endif
#endif

/*
 * Get the first file from a directory (or null if there isn't one)
 * (pass the & of void *dir_ptr to hold an opaque directory context)
 * if dir is null then the "current" (platform specific) dir is searched
 */
char *dirfstfl(const char *dir, char* prefix, char *type, void **dir_ptr);

/*
 * Get the next file from a directory (or null if there isn't one)
 * (pass the & of void *dir_ptr to hold an opaque directory context)
 */
char *dirnxtfl(void **dir_ptr);

/*
 * Close the opaque directory context
 */
/* Iteration returns NULL with errno=0 at clean EOF, or nonzero on error.
 * ENOENT/ENOTDIR mean an absent root. close always releases and nulls the
 * context, preserving a previous error or setting errno for a close failure. */
void dirclose(void **dir_ptr);

/* Returns the executable directory path in a malloced buffer */
char* exepath();

/* Returns the executable fully qualified name in a malloced buffer */
char* exefqname();

/* Gets the file extention of a path */
const char *filenext(const char *filename);

/* Gets the filename of a path */
const char *filename(const char *path);

/* Gets the directory of a filename in a malloced buffer */
/* returns null if there is no directory part */
char *file_dir(const char *path);

/* Checks if a file has any extension */
int has_any_extension(const char *name);

/* Strips the rightmost extension from a filename if it matches the provided extension */
char *strip_rightmost_extension_if(const char *name, const char *ext);

/*
 * Terminal management functions for ensuring sane terminal state on exit or
 * crash.  A snapshot is bound to the foreground terminal endpoint and owning
 * process that saved it.  Restore never applies that snapshot to a replacement
 * stdin and safely abandons it if the terminal has disconnected.
 */
void platform_term_save(void);
void platform_term_restore(void);
void platform_install_signal_handlers(void);

#endif //CREXX_PLATFORM_H

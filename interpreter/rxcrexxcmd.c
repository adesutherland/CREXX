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

#include "rxcrexxcmd.h"
#include "rxvmintp.h"

#ifdef _WIN32
#ifndef _WIN32_WINNT
#define _WIN32_WINNT 0x0600
#endif
#include <winsock2.h>
#include <ws2tcpip.h>
#include <windows.h>
#include <direct.h>
#include <io.h>
#include <process.h>
#include <sys/stat.h>
#include <sys/utime.h>
#define RX_GETCWD _getcwd
#define RX_MKDIR(path) _mkdir(path)
#define RX_RMDIR _rmdir
#define RX_UNLINK _unlink
#define RX_STAT _stat
#define RX_UTIME _utime
#define RX_PATH_SEP '\\'
#define RX_PATH_LIST_SEP ';'
typedef struct _stat rx_stat_t;
#else
#include <arpa/inet.h>
#include <dirent.h>
#include <fcntl.h>
#include <netdb.h>
#include <signal.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/time.h>
#include <sys/types.h>
#include <sys/utsname.h>
#include <time.h>
#include <unistd.h>
#include <utime.h>
#define RX_GETCWD getcwd
#define RX_MKDIR(path) mkdir((path), 0777)
#define RX_RMDIR rmdir
#define RX_UNLINK unlink
#define RX_STAT stat
#define RX_UTIME utime
#define RX_PATH_SEP '/'
#define RX_PATH_LIST_SEP ':'
typedef struct stat rx_stat_t;
extern char **environ;
#endif

#include <ctype.h>
#include <errno.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#define RXCREXXCMD_RC_USAGE 2
#define RXCREXXCMD_RC_NOT_FOUND 4
#define RXCREXXCMD_RC_ERROR 8
#define RXCREXXCMD_RC_UNKNOWN 127
#define RXCREXXCMD_MAX_STACK 64

typedef struct rxcrexxcmd_env_entry {
    char *name;
    char *value;
    unsigned char removed;
    struct rxcrexxcmd_env_entry *next;
} rxcrexxcmd_env_entry;

typedef struct rxcrexxcmd_state {
    char *current_directory;
    char *directory_stack[RXCREXXCMD_MAX_STACK];
    int directory_stack_count;
    rxcrexxcmd_env_entry *base_environment;
    rxcrexxcmd_env_entry *environment;
} rxcrexxcmd_state;

typedef struct rxcrexxcmd_context {
    const rxcrexxcmd_io *io;
    rxcrexxcmd_state *state;
} rxcrexxcmd_context;

typedef struct rxcrexxcmd_args {
    int argc;
    char **argv;
} rxcrexxcmd_args;

enum {
    RXCREXXCMD_ANCHOR_NONE = 0,
    RXCREXXCMD_ANCHOR_VAR = 1,
    RXCREXXCMD_ANCHOR_STEM = 2
};

typedef int (*rxcrexxcmd_handler)(rxcrexxcmd_context *ctx,
                                  const char *command,
                                  rxcrexxcmd_args *args);

typedef struct rxcrexxcmd_entry {
    const char *name;
    rxcrexxcmd_handler handler;
} rxcrexxcmd_entry;

static void *rxcmd_memory_alloc(size_t size) {
    return rxvm_memory_alloc_bytes(rxvm_memory_current_worker(), size);
}

static void *rxcmd_memory_alloc_detached(size_t size) {
    return rxvm_memory_alloc_unowned_bytes(size);
}

static void *rxcmd_memory_resize(void *pointer,
                                 size_t copy_size,
                                 size_t new_size) {
    rxvm_memory_worker *worker = pointer
        ? rxvm_memory_owner(pointer)
        : rxvm_memory_current_worker();
    rxvm_memory_worker *previous = rxvm_memory_enter(worker);
    void *resized = rxvm_memory_resize_bytes(worker, pointer,
                                             copy_size, new_size);
    rxvm_memory_leave(previous);
    return resized;
}

static void rxcmd_memory_free(void *pointer) {
    rxvm_memory_worker *previous;
    if (!pointer) return;
    previous = rxvm_memory_enter(rxvm_memory_owner(pointer));
    (void)rxvm_memory_release(pointer);
    rxvm_memory_leave(previous);
}

/* Callback-returned text has the historical libc/free contract. */
static char *rxcmd_callback_empty_value(void) {
    char *value = (char *)malloc(1u);
    if (value) value[0] = '\0';
    return value;
}

static int cmd_help(rxcrexxcmd_context *ctx, const char *command, rxcrexxcmd_args *args);
static int cmd_echo(rxcrexxcmd_context *ctx, const char *command, rxcrexxcmd_args *args);
static int cmd_pwd(rxcrexxcmd_context *ctx, const char *command, rxcrexxcmd_args *args);
static int cmd_cd(rxcrexxcmd_context *ctx, const char *command, rxcrexxcmd_args *args);
static int cmd_pushd(rxcrexxcmd_context *ctx, const char *command, rxcrexxcmd_args *args);
static int cmd_popd(rxcrexxcmd_context *ctx, const char *command, rxcrexxcmd_args *args);
static int cmd_ls(rxcrexxcmd_context *ctx, const char *command, rxcrexxcmd_args *args);
static int cmd_exists(rxcrexxcmd_context *ctx, const char *command, rxcrexxcmd_args *args);
static int cmd_stat(rxcrexxcmd_context *ctx, const char *command, rxcrexxcmd_args *args);
static int cmd_mkdir(rxcrexxcmd_context *ctx, const char *command, rxcrexxcmd_args *args);
static int cmd_rmdir(rxcrexxcmd_context *ctx, const char *command, rxcrexxcmd_args *args);
static int cmd_rm(rxcrexxcmd_context *ctx, const char *command, rxcrexxcmd_args *args);
static int cmd_copy(rxcrexxcmd_context *ctx, const char *command, rxcrexxcmd_args *args);
static int cmd_move(rxcrexxcmd_context *ctx, const char *command, rxcrexxcmd_args *args);
static int cmd_touch(rxcrexxcmd_context *ctx, const char *command, rxcrexxcmd_args *args);
static int cmd_cat(rxcrexxcmd_context *ctx, const char *command, rxcrexxcmd_args *args);
static int cmd_head(rxcrexxcmd_context *ctx, const char *command, rxcrexxcmd_args *args);
static int cmd_tail(rxcrexxcmd_context *ctx, const char *command, rxcrexxcmd_args *args);
static int cmd_lines(rxcrexxcmd_context *ctx, const char *command, rxcrexxcmd_args *args);
static int cmd_write(rxcrexxcmd_context *ctx, const char *command, rxcrexxcmd_args *args);
static int cmd_append(rxcrexxcmd_context *ctx, const char *command, rxcrexxcmd_args *args);
static int cmd_which(rxcrexxcmd_context *ctx, const char *command, rxcrexxcmd_args *args);
static int cmd_now(rxcrexxcmd_context *ctx, const char *command, rxcrexxcmd_args *args);
static int cmd_sleep(rxcrexxcmd_context *ctx, const char *command, rxcrexxcmd_args *args);
static int cmd_platform(rxcrexxcmd_context *ctx, const char *command, rxcrexxcmd_args *args);
static int cmd_env(rxcrexxcmd_context *ctx, const char *command, rxcrexxcmd_args *args);
static int cmd_setenv(rxcrexxcmd_context *ctx, const char *command, rxcrexxcmd_args *args);
static int cmd_unsetenv(rxcrexxcmd_context *ctx, const char *command, rxcrexxcmd_args *args);
static int cmd_pid(rxcrexxcmd_context *ctx, const char *command, rxcrexxcmd_args *args);
static int cmd_ps(rxcrexxcmd_context *ctx, const char *command, rxcrexxcmd_args *args);
static int cmd_kill(rxcrexxcmd_context *ctx, const char *command, rxcrexxcmd_args *args);
static int cmd_resolve(rxcrexxcmd_context *ctx, const char *command, rxcrexxcmd_args *args);
static int cmd_tcp(rxcrexxcmd_context *ctx, const char *command, rxcrexxcmd_args *args);
static int cmd_batch(rxcrexxcmd_context *ctx, const char *command, rxcrexxcmd_args *args);
static int cmd_run(rxcrexxcmd_context *ctx, const char *command, rxcrexxcmd_args *args);

static const rxcrexxcmd_entry command_table[] = {
    {"help", cmd_help},
    {"echo", cmd_echo},
    {"pwd", cmd_pwd},
    {"cd", cmd_cd},
    {"pushd", cmd_pushd},
    {"popd", cmd_popd},
    {"ls", cmd_ls},
    {"dir", cmd_ls},
    {"exists", cmd_exists},
    {"stat", cmd_stat},
    {"mkdir", cmd_mkdir},
    {"rmdir", cmd_rmdir},
    {"rm", cmd_rm},
    {"del", cmd_rm},
    {"copy", cmd_copy},
    {"cp", cmd_copy},
    {"move", cmd_move},
    {"mv", cmd_move},
    {"rename", cmd_move},
    {"touch", cmd_touch},
    {"cat", cmd_cat},
    {"type", cmd_cat},
    {"head", cmd_head},
    {"tail", cmd_tail},
    {"lines", cmd_lines},
    {"write", cmd_write},
    {"append", cmd_append},
    {"which", cmd_which},
    {"now", cmd_now},
    {"date", cmd_now},
    {"sleep", cmd_sleep},
    {"platform", cmd_platform},
    {"os", cmd_platform},
    {"env", cmd_env},
    {"setenv", cmd_setenv},
    {"unsetenv", cmd_unsetenv},
    {"pid", cmd_pid},
    {"ps", cmd_ps},
    {"kill", cmd_kill},
    {"resolve", cmd_resolve},
    {"tcp", cmd_tcp},
    {"batch", cmd_batch},
    {"run", cmd_run},
    {NULL, NULL}
};

static int rx_stricmp(const char *left, const char *right) {
    unsigned char lc;
    unsigned char rc;

    if (!left) left = "";
    if (!right) right = "";

    while (*left || *right) {
        lc = (unsigned char)tolower((unsigned char)*left);
        rc = (unsigned char)tolower((unsigned char)*right);
        if (lc != rc) return (int)lc - (int)rc;
        if (*left) left++;
        if (*right) right++;
    }

    return 0;
}

static char *rx_strdup(const char *text) {
    size_t length;
    char *copy;

    if (!text) text = "";
    length = strlen(text);
    copy = (char *)rxcmd_memory_alloc(length + 1u);
    if (!copy) return NULL;
    memcpy(copy, text, length + 1);
    return copy;
}

static char *rx_strndup(const char *text, size_t length) {
    char *copy;

    copy = (char *)rxcmd_memory_alloc(length + 1u);
    if (!copy) return NULL;
    if (length) memcpy(copy, text, length);
    copy[length] = '\0';
    return copy;
}

static char *rx_join_path(const char *left, const char *right) {
    size_t left_len;
    size_t right_len;
    int needs_sep;
    char *path;

    if (!left || !*left) return rx_strdup(right ? right : "");
    if (!right || !*right) return rx_strdup(left);

    left_len = strlen(left);
    right_len = strlen(right);
    needs_sep = left[left_len - 1] != '/' && left[left_len - 1] != '\\';
    path = (char *)rxcmd_memory_alloc(
        left_len + (needs_sep ? 1u : 0u) + right_len + 1u);
    if (!path) return NULL;

    memcpy(path, left, left_len);
    if (needs_sep) path[left_len++] = RX_PATH_SEP;
    memcpy(path + left_len, right, right_len + 1);
    return path;
}

static int append_bytes(char **text, size_t *length, const char *bytes, size_t byte_count) {
    char *new_text;

    if (!bytes) byte_count = 0;
    if (byte_count > ((size_t)-1) - *length - 1) return -1;

    new_text = (char *)rxcmd_memory_resize(
        *text, *length, *length + byte_count + 1u);
    if (!new_text) return -1;

    if (byte_count) memcpy(new_text + *length, bytes, byte_count);
    *length += byte_count;
    new_text[*length] = '\0';
    *text = new_text;
    return 0;
}

static int ctx_write(rxcrexxcmd_context *ctx, int is_error, const char *text, size_t length) {
    rxcrexxcmd_write_fn writer;
    FILE *fallback;

    if (!text) text = "";
    writer = NULL;
    if (ctx && ctx->io) writer = is_error ? ctx->io->write_error : ctx->io->write_output;
    if (writer) return writer(ctx->io->userdata, text, length);

    fallback = is_error ? stderr : stdout;
    if (rxvm_console_text_write(rxvm_active_context_current(),
                                fallback, text, length)) return -1;
    return rxvm_console_flush(rxvm_active_context_current(), fallback) == 0 ? 0 : -1;
}

static int ctx_write_process_text(rxcrexxcmd_context *ctx, int is_error, const char *text, size_t length) {
#ifdef _WIN32
    char *normalized;
    size_t i;
    size_t out;
    int saw_crlf;
    int result;

    if (!text || length == 0) return 0;
    saw_crlf = 0;
    for (i = 0; i < length - 1; i++) {
        if (text[i] == '\r' && text[i + 1] == '\n') {
            saw_crlf = 1;
            break;
        }
    }
    if (!saw_crlf) return ctx_write(ctx, is_error, text, length);

    normalized = (char *)rxcmd_memory_alloc(length);
    if (!normalized) return -1;

    out = 0;
    for (i = 0; i < length; i++) {
        if (text[i] == '\r' && i + 1 < length && text[i + 1] == '\n') continue;
        normalized[out++] = text[i];
    }

    result = ctx_write(ctx, is_error, normalized, out);
    rxcmd_memory_free(normalized);
    return result;
#else
    return ctx_write(ctx, is_error, text, length);
#endif
}

static int ctx_puts(rxcrexxcmd_context *ctx, const char *text) {
    return ctx_write(ctx, 0, text, text ? strlen(text) : 0);
}

static int ctx_putln(rxcrexxcmd_context *ctx, const char *text) {
    if (ctx_write(ctx, 0, text, text ? strlen(text) : 0) != 0) return -1;
    return ctx_write(ctx, 0, "\n", 1);
}

static int ctx_errln(rxcrexxcmd_context *ctx, const char *text) {
    if (ctx_write(ctx, 1, text, text ? strlen(text) : 0) != 0) return -1;
    return ctx_write(ctx, 1, "\n", 1);
}

static int ctx_printf(rxcrexxcmd_context *ctx, const char *format, ...) {
    va_list ap;
    va_list ap2;
    int needed;
    char stack_buffer[512];
    char *heap_buffer;
    int result;

    va_start(ap, format);
    va_copy(ap2, ap);
    needed = vsnprintf(stack_buffer, sizeof(stack_buffer), format, ap);
    va_end(ap);

    if (needed < 0) {
        va_end(ap2);
        return -1;
    }

    if ((size_t)needed < sizeof(stack_buffer)) {
        va_end(ap2);
        return ctx_write(ctx, 0, stack_buffer, (size_t)needed);
    }

    heap_buffer = (char *)rxcmd_memory_alloc((size_t)needed + 1u);
    if (!heap_buffer) {
        va_end(ap2);
        return -1;
    }

    vsnprintf(heap_buffer, (size_t)needed + 1, format, ap2);
    va_end(ap2);
    result = ctx_write(ctx, 0, heap_buffer, (size_t)needed);
    rxcmd_memory_free(heap_buffer);
    return result;
}

static int ctx_errorf(rxcrexxcmd_context *ctx, const char *format, ...) {
    va_list ap;
    va_list ap2;
    int needed;
    char stack_buffer[512];
    char *heap_buffer;
    int result;

    va_start(ap, format);
    va_copy(ap2, ap);
    needed = vsnprintf(stack_buffer, sizeof(stack_buffer), format, ap);
    va_end(ap);

    if (needed < 0) {
        va_end(ap2);
        return -1;
    }

    if ((size_t)needed < sizeof(stack_buffer)) {
        va_end(ap2);
        if (ctx_write(ctx, 1, stack_buffer, (size_t)needed) != 0) return -1;
        return ctx_write(ctx, 1, "\n", 1);
    }

    heap_buffer = (char *)rxcmd_memory_alloc((size_t)needed + 1u);
    if (!heap_buffer) {
        va_end(ap2);
        return -1;
    }

    vsnprintf(heap_buffer, (size_t)needed + 1, format, ap2);
    va_end(ap2);
    result = ctx_write(ctx, 1, heap_buffer, (size_t)needed);
    if (result == 0) result = ctx_write(ctx, 1, "\n", 1);
    rxcmd_memory_free(heap_buffer);
    return result;
}

static void free_args(rxcrexxcmd_args *args) {
    int i;

    if (!args || !args->argv) return;
    for (i = 0; i < args->argc; i++) rxcmd_memory_free(args->argv[i]);
    rxcmd_memory_free(args->argv);
    args->argv = NULL;
    args->argc = 0;
}

static int push_arg(rxcrexxcmd_args *args, const char *text, size_t length) {
    char **new_argv;
    char *copy;

    copy = rx_strndup(text, length);
    if (!copy) return -1;

    new_argv = (char **)rxcmd_memory_resize(
        args->argv,
        sizeof(char *) * (size_t)args->argc,
        sizeof(char *) * (size_t)(args->argc + 1));
    if (!new_argv) {
        rxcmd_memory_free(copy);
        return -1;
    }

    args->argv = new_argv;
    args->argv[args->argc++] = copy;
    return 0;
}

static int token_append(char **token, size_t *length, size_t *capacity, char ch) {
    char *new_token;
    size_t new_capacity;

    if (*length + 1 >= *capacity) {
        new_capacity = *capacity ? *capacity * 2 : 32;
        new_token = (char *)rxcmd_memory_resize(*token, *length,
                                               new_capacity);
        if (!new_token) return -1;
        *token = new_token;
        *capacity = new_capacity;
    }

    (*token)[(*length)++] = ch;
    return 0;
}

static int parse_args(const char *command, rxcrexxcmd_args *args, char **diagnostic) {
    const char *cursor;
    char quote;
    char *token;
    size_t token_len;
    size_t token_cap;

    args->argc = 0;
    args->argv = NULL;
    if (diagnostic) *diagnostic = NULL;
    if (!command) return 0;

    cursor = command;
    while (*cursor) {
        while (*cursor && isspace((unsigned char)*cursor)) cursor++;
        if (!*cursor) break;

        token = NULL;
        token_len = 0;
        token_cap = 0;
        quote = 0;

        while (*cursor) {
            if (quote) {
                if (*cursor == quote) {
                    quote = 0;
                    cursor++;
                    continue;
                }
                if (*cursor == '\\' && cursor[1]) cursor++;
                if (token_append(&token, &token_len, &token_cap, *cursor++) != 0) {
                    rxcmd_memory_free(token);
                    return -1;
                }
                continue;
            }

            if (isspace((unsigned char)*cursor)) break;
            if (*cursor == '"' || *cursor == '\'') {
                quote = *cursor++;
                continue;
            }
            if (*cursor == '\\' && cursor[1]) cursor++;
            if (token_append(&token, &token_len, &token_cap, *cursor++) != 0) {
                rxcmd_memory_free(token);
                return -1;
            }
        }

        if (quote) {
            rxcmd_memory_free(token);
            if (diagnostic) *diagnostic = rx_strdup("unterminated quoted string");
            free_args(args);
            return RXCREXXCMD_RC_USAGE;
        }

        if (push_arg(args, token ? token : "", token_len) != 0) {
            rxcmd_memory_free(token);
            free_args(args);
            return -1;
        }
        rxcmd_memory_free(token);
    }

    return 0;
}

static int is_anchor_start(int ch) {
    return ch == '_' || isalpha((unsigned char)ch);
}

static int is_anchor_part(int ch) {
    return is_anchor_start(ch) || isdigit((unsigned char)ch);
}

static int parse_anchor_spec(const char *text, size_t length, char **name, int *kind) {
    size_t name_length;

    if (name) *name = NULL;
    if (kind) *kind = RXCREXXCMD_ANCHOR_NONE;
    if (!text || length == 0 || !is_anchor_start((unsigned char)text[0])) return 0;

    name_length = 1;
    while (name_length < length && is_anchor_part((unsigned char)text[name_length])) name_length++;
    if (name_length == length) {
        if (name) *name = rx_strndup(text, name_length);
        if (kind) *kind = RXCREXXCMD_ANCHOR_VAR;
        return name && !*name ? -1 : 1;
    }

    if (name_length + 2 == length && text[name_length] == '[' && text[name_length + 1] == ']') {
        if (name) *name = rx_strndup(text, name_length);
        if (kind) *kind = RXCREXXCMD_ANCHOR_STEM;
        return name && !*name ? -1 : 1;
    }

    if (name_length + 1 == length && text[name_length] == '.') {
        if (name) *name = rx_strndup(text, name_length);
        if (kind) *kind = RXCREXXCMD_ANCHOR_STEM;
        return name && !*name ? -1 : 1;
    }

    return 0;
}

static int parse_anchor_token(const char *text, char **name, int *kind) {
    size_t length;

    if (name) *name = NULL;
    if (kind) *kind = RXCREXXCMD_ANCHOR_NONE;
    if (!text || !*text) return 0;

    if (text[0] == ':') return parse_anchor_spec(text + 1, strlen(text + 1), name, kind);

    length = strlen(text);
    if (length > 3 && text[0] == '$' && text[1] == '{' && text[length - 1] == '}') {
        return parse_anchor_spec(text + 2, length - 3, name, kind);
    }

    return 0;
}

static int expand_args(rxcrexxcmd_context *ctx, rxcrexxcmd_args *args, rxcrexxcmd_args *expanded) {
    int i;

    expanded->argc = 0;
    expanded->argv = NULL;

    for (i = 0; i < args->argc; i++) {
        if (i == 0) {
            if (push_arg(expanded, args->argv[i], strlen(args->argv[i])) != 0) {
                free_args(expanded);
                return RXCREXXCMD_RC_ERROR;
            }
            continue;
        }

        char *name = NULL;
        int kind = RXCREXXCMD_ANCHOR_NONE;
        int parse_rc = parse_anchor_token(args->argv[i], &name, &kind);

        if (parse_rc < 0) {
            free_args(expanded);
            return RXCREXXCMD_RC_ERROR;
        }

        if (parse_rc == 0) {
            if (push_arg(expanded, args->argv[i], strlen(args->argv[i])) != 0) {
                free_args(expanded);
                return RXCREXXCMD_RC_ERROR;
            }
            continue;
        }

        if (kind == RXCREXXCMD_ANCHOR_VAR) {
            char *value = NULL;
            int found = 0;

            if (ctx && ctx->io && ctx->io->get_binding) {
                found = ctx->io->get_binding(ctx->io->userdata, name, &value);
                if (found < 0) {
                    rxcmd_memory_free(name);
                    free(value);
                    free_args(expanded);
                    return RXCREXXCMD_RC_ERROR;
                }
            }

            if (found) {
                if (push_arg(expanded, value ? value : "", value ? strlen(value) : 0) != 0) {
                    rxcmd_memory_free(name);
                    free(value);
                    free_args(expanded);
                    return RXCREXXCMD_RC_ERROR;
                }
            } else if (push_arg(expanded, args->argv[i], strlen(args->argv[i])) != 0) {
                rxcmd_memory_free(name);
                free(value);
                free_args(expanded);
                return RXCREXXCMD_RC_ERROR;
            }

            rxcmd_memory_free(name);
            free(value);
            continue;
        }

        if (kind == RXCREXXCMD_ANCHOR_STEM) {
            size_t count = 0;
            size_t index;
            int found = 0;

            if (ctx && ctx->io && ctx->io->get_stem_count) {
                found = ctx->io->get_stem_count(ctx->io->userdata, name, &count);
                if (found < 0) {
                    rxcmd_memory_free(name);
                    free_args(expanded);
                    return RXCREXXCMD_RC_ERROR;
                }
            }

            if (!found) {
                ctx_errorf(ctx, "CREXX: missing stem binding: %s", name);
                rxcmd_memory_free(name);
                free_args(expanded);
                return RXCREXXCMD_RC_USAGE;
            }

            for (index = 1; index <= count; index++) {
                char *value = NULL;
                int value_found = 0;

                if (ctx && ctx->io && ctx->io->get_stem_value) {
                    value_found = ctx->io->get_stem_value(ctx->io->userdata, name, index, &value);
                    if (value_found < 0) {
                        rxcmd_memory_free(name);
                        free(value);
                        free_args(expanded);
                        return RXCREXXCMD_RC_ERROR;
                    }
                }
                if (!value_found) value = rxcmd_callback_empty_value();
                if (!value) {
                    rxcmd_memory_free(name);
                    free_args(expanded);
                    return RXCREXXCMD_RC_ERROR;
                }
                if (push_arg(expanded, value, strlen(value)) != 0) {
                    rxcmd_memory_free(name);
                    free(value);
                    free_args(expanded);
                    return RXCREXXCMD_RC_ERROR;
                }
                free(value);
            }

            rxcmd_memory_free(name);
        }
    }

    return 0;
}

static char *join_args(rxcrexxcmd_args *args, int start) {
    size_t length;
    int i;
    char *text;

    if (!args || start >= args->argc) return rx_strdup("");

    length = 0;
    for (i = start; i < args->argc; i++) {
        if (i > start) length++;
        length += strlen(args->argv[i]);
    }

    text = (char *)rxcmd_memory_alloc(length + 1u);
    if (!text) return NULL;
    text[0] = '\0';

    for (i = start; i < args->argc; i++) {
        if (i > start) strcat(text, " ");
        strcat(text, args->argv[i]);
    }

    return text;
}

static int is_shell_operator_token(const char *text) {
    return text &&
           (strcmp(text, ";") == 0 ||
            strcmp(text, "&&") == 0 ||
            strcmp(text, "||") == 0 ||
            strcmp(text, "|") == 0);
}

#ifdef _WIN32
static char *rxcmd_utf8_from_wide(const wchar_t *wide) {
    int length;
    char *text;
    if (!wide) return NULL;
    length = WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS,
                                 wide, -1, NULL, 0, NULL, NULL);
    if (length <= 0) return NULL;
    text = (char *)rxcmd_memory_alloc((size_t)length);
    if (!text) return NULL;
    if (!WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS,
                             wide, -1, text, length, NULL, NULL)) {
        rxcmd_memory_free(text);
        return NULL;
    }
    return text;
}
#endif

static int rx_env_name_equal(const char *left, const char *right) {
#ifdef _WIN32
    return rx_stricmp(left, right) == 0;
#else
    return strcmp(left, right) == 0;
#endif
}

static rxcrexxcmd_env_entry *environment_find(rxcrexxcmd_env_entry *head,
                                              const char *name) {
    rxcrexxcmd_env_entry *entry;
    if (!name) return NULL;
    for (entry = head; entry; entry = entry->next) {
        if (rx_env_name_equal(entry->name, name)) return entry;
    }
    return NULL;
}

static rxcrexxcmd_env_entry *state_find_environment(rxcrexxcmd_state *state,
                                                    const char *name) {
    return state ? environment_find(state->environment, name) : NULL;
}

static const char *state_get_environment(rxcrexxcmd_state *state,
                                         const char *name) {
    rxcrexxcmd_env_entry *entry = state_find_environment(state, name);
    if (entry) return entry->removed ? NULL : entry->value;
    if (state) {
        entry = environment_find(state->base_environment, name);
        return entry ? entry->value : NULL;
    }
    return getenv(name);
}

static int state_set_environment(rxcrexxcmd_state *state,
                                 const char *name,
                                 const char *value,
                                 int removed) {
    rxcrexxcmd_env_entry *entry;
    char *copy;

    if (!state || !name || !*name || strchr(name, '=')) return -1;
    copy = removed ? NULL : rx_strdup(value ? value : "");
    if (!removed && !copy) return -1;
    entry = state_find_environment(state, name);
    if (!entry) {
        entry = (rxcrexxcmd_env_entry *)rxcmd_memory_alloc(sizeof(*entry));
        if (!entry) {
            rxcmd_memory_free(copy);
            return -1;
        }
        memset(entry, 0, sizeof(*entry));
        entry->name = rx_strdup(name);
        if (!entry->name) {
            rxcmd_memory_free(copy);
            rxcmd_memory_free(entry);
            return -1;
        }
        entry->next = state->environment;
        state->environment = entry;
    }
    rxcmd_memory_free(entry->value);
    entry->value = copy;
    entry->removed = removed ? 1u : 0u;
    return 0;
}

static int state_append_base_environment(rxcrexxcmd_state *state,
                                         const char *text) {
    const char *equals;
    rxcrexxcmd_env_entry *entry;
    rxcrexxcmd_env_entry **tail;
    size_t name_length;

    if (!state || !text) return -1;
    equals = strchr(text + (text[0] == '=' ? 1 : 0), '=');
    if (!equals || equals == text) return 0;
    name_length = (size_t)(equals - text);
    entry = (rxcrexxcmd_env_entry *)rxcmd_memory_alloc(sizeof(*entry));
    if (!entry) return -1;
    memset(entry, 0, sizeof(*entry));
    entry->name = rx_strndup(text, name_length);
    entry->value = rx_strdup(equals + 1);
    if (!entry->name || !entry->value) {
        rxcmd_memory_free(entry->name);
        rxcmd_memory_free(entry->value);
        rxcmd_memory_free(entry);
        return -1;
    }
    tail = &state->base_environment;
    while (*tail) tail = &(*tail)->next;
    *tail = entry;
    return 0;
}

static int state_capture_process_environment(rxcrexxcmd_state *state) {
#ifdef _WIN32
    LPWCH block = GetEnvironmentStringsW();
    LPWCH cursor = block;
    if (!block) return -1;
    while (*cursor) {
        char *entry = rxcmd_utf8_from_wide(cursor);
        if (!entry || state_append_base_environment(state, entry) != 0) {
            rxcmd_memory_free(entry);
            FreeEnvironmentStringsW(block);
            return -1;
        }
        rxcmd_memory_free(entry);
        cursor += wcslen(cursor) + 1u;
    }
    FreeEnvironmentStringsW(block);
#else
    char **cursor;
    for (cursor = environ; cursor && *cursor; cursor++) {
        if (state_append_base_environment(state, *cursor) != 0) return -1;
    }
#endif
    return 0;
}

static char *default_home(rxcrexxcmd_context *ctx) {
#ifdef _WIN32
    const char *home;
    const char *drive;
    const char *path;
    char *combined;

    home = state_get_environment(ctx ? ctx->state : NULL, "USERPROFILE");
    if (home && *home) return rx_strdup(home);

    drive = state_get_environment(ctx ? ctx->state : NULL, "HOMEDRIVE");
    path = state_get_environment(ctx ? ctx->state : NULL, "HOMEPATH");
    if (drive && *drive && path && *path) {
        combined = (char *)rxcmd_memory_alloc(strlen(drive) + strlen(path) + 1u);
        if (!combined) return NULL;
        strcpy(combined, drive);
        strcat(combined, path);
        return combined;
    }

    return rx_strdup(".");
#else
    const char *home = state_get_environment(ctx ? ctx->state : NULL, "HOME");
    return rx_strdup((home && *home) ? home : ".");
#endif
}

static char *current_directory(void) {
#ifdef _WIN32
    DWORD wide_length;
    wchar_t *wide_buffer;
    char *utf8_buffer;

    wide_length = GetCurrentDirectoryW(0, NULL);
    if (!wide_length) return NULL;
    wide_buffer = (wchar_t *)rxcmd_memory_alloc_detached(
        (size_t)wide_length * sizeof(wchar_t));
    if (!wide_buffer) return NULL;
    if (!GetCurrentDirectoryW(wide_length, wide_buffer)) {
        rxcmd_memory_free(wide_buffer);
        return NULL;
    }
    utf8_buffer = rxcmd_utf8_from_wide(wide_buffer);
    rxcmd_memory_free(wide_buffer);
    return utf8_buffer;
#else
    size_t size;
    char *buffer;

    size = 256;
    for (;;) {
        buffer = (char *)rxcmd_memory_alloc_detached(size);
        if (!buffer) return NULL;
        if (RX_GETCWD(buffer, (int)size)) return buffer;
        rxcmd_memory_free(buffer);
        if (errno != ERANGE) return NULL;
        if (size > ((size_t)-1) / 2) return NULL;
        size *= 2;
    }
#endif
}

static int path_exists(const char *path, rx_stat_t *st);
static int is_directory_stat(const rx_stat_t *st);

static void state_clear(rxcrexxcmd_state *state) {
    rxcrexxcmd_env_entry *entry;
    int i;
    if (!state) return;
    rxcmd_memory_free(state->current_directory);
    state->current_directory = NULL;
    for (i = 0; i < state->directory_stack_count; i++) {
        rxcmd_memory_free(state->directory_stack[i]);
        state->directory_stack[i] = NULL;
    }
    state->directory_stack_count = 0;
    while ((entry = state->base_environment) != NULL) {
        state->base_environment = entry->next;
        rxcmd_memory_free(entry->name);
        rxcmd_memory_free(entry->value);
        rxcmd_memory_free(entry);
    }
    while ((entry = state->environment) != NULL) {
        state->environment = entry->next;
        rxcmd_memory_free(entry->name);
        rxcmd_memory_free(entry->value);
        rxcmd_memory_free(entry);
    }
}

static int state_initialize(rxcrexxcmd_state *state) {
    if (!state) return -1;
    memset(state, 0, sizeof(*state));
    state->current_directory = current_directory();
    if (!state->current_directory ||
        state_capture_process_environment(state) != 0) {
        state_clear(state);
        return -1;
    }
    return 0;
}

static rxcrexxcmd_state *active_state(int create) {
    rxvm_context *context = rxvm_active_context_current();
    rxcrexxcmd_state *state;
    if (!context) return NULL;
    state = (rxcrexxcmd_state *)context->active.crexx_command_state;
    if (!state && create) {
        state = (rxcrexxcmd_state *)rxcmd_memory_alloc(sizeof(*state));
        if (!state || state_initialize(state) != 0) {
            rxcmd_memory_free(state);
            return NULL;
        }
        context->active.crexx_command_state = state;
    }
    return state;
}

static int path_is_absolute(const char *path) {
    if (!path || !*path) return 0;
#ifdef _WIN32
    return path[0] == '/' || path[0] == '\\' ||
           (isalpha((unsigned char)path[0]) && path[1] == ':');
#else
    return path[0] == '/';
#endif
}

static char *resolve_path(rxcrexxcmd_context *ctx, const char *path) {
    if (!path) return NULL;
    if (path_is_absolute(path) || !ctx || !ctx->state ||
        !ctx->state->current_directory) return rx_strdup(path);
    return rx_join_path(ctx->state->current_directory, path);
}

static char *canonical_directory(rxcrexxcmd_context *ctx, const char *path) {
    char *candidate = resolve_path(ctx, path);
    char *system_path;
    char *result;
    rx_stat_t st;
    if (!candidate) return NULL;
    if (!path_exists(candidate, &st) || !is_directory_stat(&st)) {
        rxcmd_memory_free(candidate);
        return NULL;
    }
#ifdef _WIN32
    system_path = _fullpath(NULL, candidate, 0);
#else
    system_path = realpath(candidate, NULL);
#endif
    rxcmd_memory_free(candidate);
    if (!system_path) return NULL;
    result = rx_strdup(system_path);
    free(system_path);
    return result;
}

static int path_exists(const char *path, rx_stat_t *st) {
    rx_stat_t local_st;

    if (!st) st = &local_st;
    if (!path || RX_STAT(path, st) != 0) return 0;
#ifdef _WIN32
    /* Windows normalizes a final "/." before stat. ADDRESS uses that
     * traversal to distinguish a child directory from a regular file. */
    if (!is_directory_stat(st)) {
        size_t n = strlen(path);
        if (n >= 2 && path[n-1] == '.' && (path[n-2] == '/' || path[n-2] == '\\')) {
            errno = ENOTDIR;
            return 0;
        }
    }
#endif
    return 1;
}

static int is_directory_stat(const rx_stat_t *st) {
#ifdef _WIN32
    return st && (st->st_mode & _S_IFDIR) != 0;
#else
    return st && S_ISDIR(st->st_mode);
#endif
}

static int is_regular_stat(const rx_stat_t *st) {
#ifdef _WIN32
    return st && (st->st_mode & _S_IFREG) != 0;
#else
    return st && S_ISREG(st->st_mode);
#endif
}

static int make_directory_recursive(const char *path) {
    char *copy;
    char *cursor;
    int rc;

    if (!path || !*path) return -1;
    copy = rx_strdup(path);
    if (!copy) return -1;

    cursor = copy;
#ifdef _WIN32
    if (isalpha((unsigned char)cursor[0]) && cursor[1] == ':') cursor += 2;
#endif
    while (*cursor == '/' || *cursor == '\\') cursor++;

    for (; *cursor; cursor++) {
        if (*cursor != '/' && *cursor != '\\') continue;
        *cursor = '\0';
        if (*copy && !path_exists(copy, NULL) && RX_MKDIR(copy) != 0) {
            rxcmd_memory_free(copy);
            return -1;
        }
        *cursor = RX_PATH_SEP;
    }

    rc = 0;
    if (!path_exists(copy, NULL) && RX_MKDIR(copy) != 0) rc = -1;
    rxcmd_memory_free(copy);
    return rc;
}

static int copy_file(const char *source, const char *target) {
    FILE *in;
    FILE *out;
    char buffer[8192];
    size_t nread;
    int rc;

    in = fopen(source, "rb");
    if (!in) return -1;
    out = fopen(target, "wb");
    if (!out) {
        fclose(in);
        return -1;
    }

    rc = 0;
    while ((nread = fread(buffer, 1, sizeof(buffer), in)) > 0) {
        if (fwrite(buffer, 1, nread, out) != nread) {
            rc = -1;
            break;
        }
    }
    if (ferror(in)) rc = -1;
    if (fclose(out) != 0) rc = -1;
    fclose(in);
    return rc;
}

static int remove_path_recursive(const char *path) {
    rx_stat_t st;
    char *child;
    int rc;

    if (!path_exists(path, &st)) return -1;
    if (!is_directory_stat(&st)) return RX_UNLINK(path);

#ifdef _WIN32
    {
        WIN32_FIND_DATAA entry;
        HANDLE handle;
        char *pattern;

        pattern = rx_join_path(path, "*");
        if (!pattern) return -1;
        handle = FindFirstFileA(pattern, &entry);
        rxcmd_memory_free(pattern);
        if (handle == INVALID_HANDLE_VALUE) return RX_RMDIR(path);

        rc = 0;
        do {
            if (strcmp(entry.cFileName, ".") == 0 || strcmp(entry.cFileName, "..") == 0) continue;
            child = rx_join_path(path, entry.cFileName);
            if (!child) {
                rc = -1;
                break;
            }
            if (remove_path_recursive(child) != 0) rc = -1;
            rxcmd_memory_free(child);
            if (rc != 0) break;
        } while (FindNextFileA(handle, &entry));
        FindClose(handle);
        if (rc != 0) return rc;
    }
#else
    {
        DIR *dir;
        struct dirent *entry;

        dir = opendir(path);
        if (!dir) return -1;

        rc = 0;
        while ((entry = readdir(dir)) != NULL) {
            if (strcmp(entry->d_name, ".") == 0 || strcmp(entry->d_name, "..") == 0) continue;
            child = rx_join_path(path, entry->d_name);
            if (!child) {
                rc = -1;
                break;
            }
            if (remove_path_recursive(child) != 0) rc = -1;
            rxcmd_memory_free(child);
            if (rc != 0) break;
        }
        closedir(dir);
        if (rc != 0) return rc;
    }
#endif

    return RX_RMDIR(path);
}

static int list_directory(rxcrexxcmd_context *ctx, const char *path) {
#ifdef _WIN32
    WIN32_FIND_DATAA entry;
    HANDLE handle;
    char *pattern;

    pattern = rx_join_path(path, "*");
    if (!pattern) return -1;
    handle = FindFirstFileA(pattern, &entry);
    rxcmd_memory_free(pattern);
    if (handle == INVALID_HANDLE_VALUE) return -1;

    do {
        if (strcmp(entry.cFileName, ".") == 0 || strcmp(entry.cFileName, "..") == 0) continue;
        if (ctx_putln(ctx, entry.cFileName) != 0) {
            FindClose(handle);
            return -1;
        }
    } while (FindNextFileA(handle, &entry));

    FindClose(handle);
    return 0;
#else
    DIR *dir;
    struct dirent *entry;

    dir = opendir(path);
    if (!dir) return -1;

    while ((entry = readdir(dir)) != NULL) {
        if (strcmp(entry->d_name, ".") == 0 || strcmp(entry->d_name, "..") == 0) continue;
        if (ctx_putln(ctx, entry->d_name) != 0) {
            closedir(dir);
            return -1;
        }
    }

    closedir(dir);
    return 0;
#endif
}

static const char *os_name(void) {
#ifdef _WIN32
    return "windows";
#elif defined(__APPLE__)
    return "macos";
#elif defined(__linux__)
    return "linux";
#elif defined(__unix__)
    return "unix";
#else
    return "unknown";
#endif
}

static const char *architecture_name(void) {
#if defined(__x86_64__) || defined(_M_X64)
    return "x86_64";
#elif defined(__aarch64__) || defined(_M_ARM64)
    return "arm64";
#elif defined(__arm__) || defined(_M_ARM)
    return "arm";
#elif defined(__i386__) || defined(_M_IX86)
    return "x86";
#else
    return "unknown";
#endif
}

static int command_found_at(const char *path) {
    rx_stat_t st;

    if (!path_exists(path, &st) || is_directory_stat(&st)) return 0;
#ifdef _WIN32
    return 1;
#else
    return access(path, X_OK) == 0;
#endif
}

static char *find_executable(rxcrexxcmd_context *ctx, const char *name) {
    const char *path_list;
    const char *cursor;
    const char *next;
    size_t dir_len;
    char *dir;
    char *candidate;
#ifdef _WIN32
    static const char *extensions[] = {"", ".exe", ".cmd", ".bat", NULL};
    int ext_index;
#endif

    if (!name || !*name) return NULL;
    if (strchr(name, '/') || strchr(name, '\\')) {
        char *resolved = resolve_path(ctx, name);
        if (resolved && command_found_at(resolved)) return resolved;
        rxcmd_memory_free(resolved);
#ifdef _WIN32
        for (ext_index = 1; extensions[ext_index]; ext_index++) {
            char *candidate_name;
            candidate = (char *)rxcmd_memory_alloc(
                strlen(name) + strlen(extensions[ext_index]) + 1u);
            if (!candidate) return NULL;
            strcpy(candidate, name);
            strcat(candidate, extensions[ext_index]);
            candidate_name = resolve_path(ctx, candidate);
            rxcmd_memory_free(candidate);
            if (candidate_name && command_found_at(candidate_name)) {
                return candidate_name;
            }
            rxcmd_memory_free(candidate_name);
        }
#endif
        return NULL;
    }

    path_list = state_get_environment(ctx ? ctx->state : NULL, "PATH");
    if (!path_list || !*path_list) return NULL;

    cursor = path_list;
    while (cursor) {
        next = strchr(cursor, RX_PATH_LIST_SEP);
        dir_len = next ? (size_t)(next - cursor) : strlen(cursor);
        dir = dir_len ? rx_strndup(cursor, dir_len)
                      : rx_strdup(ctx && ctx->state
                                  ? ctx->state->current_directory : ".");
        if (!dir) return NULL;
        if (!path_is_absolute(dir)) {
            char *resolved_dir = resolve_path(ctx, dir);
            rxcmd_memory_free(dir);
            dir = resolved_dir;
            if (!dir) return NULL;
        }

#ifdef _WIN32
        for (ext_index = 0; extensions[ext_index]; ext_index++) {
            char *with_ext;
            with_ext = (char *)rxcmd_memory_alloc(
                strlen(name) + strlen(extensions[ext_index]) + 1u);
            if (!with_ext) {
                rxcmd_memory_free(dir);
                return NULL;
            }
            strcpy(with_ext, name);
            strcat(with_ext, extensions[ext_index]);
            candidate = rx_join_path(dir, with_ext);
            rxcmd_memory_free(with_ext);
            if (!candidate) {
                rxcmd_memory_free(dir);
                return NULL;
            }
            if (command_found_at(candidate)) {
                rxcmd_memory_free(dir);
                return candidate;
            }
            rxcmd_memory_free(candidate);
        }
#else
        candidate = rx_join_path(dir, name);
        if (!candidate) {
            rxcmd_memory_free(dir);
            return NULL;
        }
        if (command_found_at(candidate)) {
            rxcmd_memory_free(dir);
            return candidate;
        }
        rxcmd_memory_free(candidate);
#endif

        rxcmd_memory_free(dir);
        cursor = next ? next + 1 : NULL;
    }

    return NULL;
}

static int read_stream_to_output(rxcrexxcmd_context *ctx, FILE *file) {
    char buffer[8192];
    size_t nread;

    while ((nread = fread(buffer, 1, sizeof(buffer), file)) > 0) {
        if (ctx_write(ctx, 0, buffer, nread) != 0) return -1;
    }
    return ferror(file) ? -1 : 0;
}

static int read_input_text(rxcrexxcmd_context *ctx, char **text, size_t *length) {
    if (text) *text = NULL;
    if (length) *length = 0;
    if (!ctx || !ctx->io || !ctx->io->read_input) return 0;
    return ctx->io->read_input(ctx->io->userdata, text, length);
}

static int command_usage(rxcrexxcmd_context *ctx, const char *usage) {
    ctx_errorf(ctx, "usage: %s", usage);
    return RXCREXXCMD_RC_USAGE;
}

static int cmd_help(rxcrexxcmd_context *ctx, const char *command, rxcrexxcmd_args *args) {
    (void)command;
    (void)args;

    ctx_putln(ctx, "CREXX command environment");
    ctx_putln(ctx, "commands:");
    ctx_putln(ctx, "  help");
    ctx_putln(ctx, "  echo [text...]");
    ctx_putln(ctx, "  pwd | cd [path] | pushd path | popd");
    ctx_putln(ctx, "  ls [path...] | dir [path...] | exists path... | stat path...");
    ctx_putln(ctx, "  mkdir [-p] path... | rmdir path... | rm [-r] path... | del [-r] path...");
    ctx_putln(ctx, "  copy source target | move source target | touch path...");
    ctx_putln(ctx, "  cat path... | head [-n count] path | tail [-n count] path | lines [path]");
    ctx_putln(ctx, "  write path text... | append path text...");
    ctx_putln(ctx, "  which command | now [local|utc] | date [local|utc] | sleep seconds");
    ctx_putln(ctx, "  platform | os | env [name...] | setenv name value... | unsetenv name...");
    ctx_putln(ctx, "  pid | ps [pid] | kill pid [signal]");
    ctx_putln(ctx, "  resolve host | tcp host port | batch | run command...");
    return 0;
}

static int cmd_echo(rxcrexxcmd_context *ctx, const char *command, rxcrexxcmd_args *args) {
    char *text;
    int rc;

    (void)command;
    text = join_args(args, 1);
    if (!text) return RXCREXXCMD_RC_ERROR;
    rc = ctx_putln(ctx, text) == 0 ? 0 : RXCREXXCMD_RC_ERROR;
    rxcmd_memory_free(text);
    return rc;
}

static int cmd_pwd(rxcrexxcmd_context *ctx, const char *command, rxcrexxcmd_args *args) {
    (void)command;
    if (args->argc != 1) return command_usage(ctx, "pwd");
    if (!ctx || !ctx->state || !ctx->state->current_directory) {
        ctx_errorf(ctx, "pwd: %s", strerror(errno));
        return RXCREXXCMD_RC_ERROR;
    }
    return ctx_putln(ctx, ctx->state->current_directory) == 0
        ? 0 : RXCREXXCMD_RC_ERROR;
}

static int cmd_cd(rxcrexxcmd_context *ctx, const char *command, rxcrexxcmd_args *args) {
    const char *path;
    char *home = NULL;
    char *new_directory;

    (void)command;
    if (args->argc > 2) return command_usage(ctx, "cd [path]");
    if (args->argc == 1) {
        home = default_home(ctx);
        if (!home) return RXCREXXCMD_RC_ERROR;
    }
    path = home ? home : args->argv[1];
    new_directory = canonical_directory(ctx, path);
    if (!new_directory) {
        ctx_errorf(ctx, "cd: %s: %s", path, strerror(errno));
        rxcmd_memory_free(home);
        return RXCREXXCMD_RC_NOT_FOUND;
    }
    rxcmd_memory_free(home);
    rxcmd_memory_free(ctx->state->current_directory);
    ctx->state->current_directory = new_directory;
    return 0;
}

static int cmd_pushd(rxcrexxcmd_context *ctx, const char *command, rxcrexxcmd_args *args) {
    char *new_cwd;
    int rc;

    (void)command;
    if (args->argc != 2) return command_usage(ctx, "pushd path");
    if (ctx->state->directory_stack_count >= RXCREXXCMD_MAX_STACK) {
        ctx_errln(ctx, "pushd: directory stack full");
        return RXCREXXCMD_RC_ERROR;
    }

    new_cwd = canonical_directory(ctx, args->argv[1]);
    if (!new_cwd) {
        ctx_errorf(ctx, "pushd: %s: %s", args->argv[1], strerror(errno));
        return RXCREXXCMD_RC_NOT_FOUND;
    }

    ctx->state->directory_stack[ctx->state->directory_stack_count++] =
        ctx->state->current_directory;
    ctx->state->current_directory = new_cwd;
    rc = ctx_putln(ctx, new_cwd) == 0 ? 0 : RXCREXXCMD_RC_ERROR;
    return rc;
}

static int cmd_popd(rxcrexxcmd_context *ctx, const char *command, rxcrexxcmd_args *args) {
    char *target;

    (void)command;
    if (args->argc != 1) return command_usage(ctx, "popd");
    if (ctx->state->directory_stack_count == 0) {
        ctx_errln(ctx, "popd: directory stack empty");
        return RXCREXXCMD_RC_ERROR;
    }

    target = ctx->state->directory_stack[--ctx->state->directory_stack_count];
    ctx->state->directory_stack[ctx->state->directory_stack_count] = NULL;
    if (!path_exists(target, NULL)) {
        ctx_errorf(ctx, "popd: %s: %s", target, strerror(errno));
        rxcmd_memory_free(target);
        return RXCREXXCMD_RC_NOT_FOUND;
    }
    rxcmd_memory_free(ctx->state->current_directory);
    ctx->state->current_directory = target;
    return cmd_pwd(ctx, command, args);
}

static int cmd_ls(rxcrexxcmd_context *ctx, const char *command, rxcrexxcmd_args *args) {
    int i;
    int rc;

    (void)command;
    if (args->argc == 1) {
        if (list_directory(ctx, ctx->state->current_directory) != 0) {
            ctx_errorf(ctx, "ls: .: %s", strerror(errno));
            return RXCREXXCMD_RC_NOT_FOUND;
        }
        return 0;
    }

    rc = 0;
    for (i = 1; i < args->argc; i++) {
        char *path = resolve_path(ctx, args->argv[i]);
        if (!path || list_directory(ctx, path) != 0) {
            ctx_errorf(ctx, "ls: %s: %s", args->argv[i], strerror(errno));
            rc = RXCREXXCMD_RC_NOT_FOUND;
        }
        rxcmd_memory_free(path);
    }
    return rc;
}

static int cmd_exists(rxcrexxcmd_context *ctx, const char *command, rxcrexxcmd_args *args) {
    int i;
    int all_exist;

    (void)command;
    if (args->argc < 2) return command_usage(ctx, "exists path...");
    all_exist = 1;
    for (i = 1; i < args->argc; i++) {
        char *path = resolve_path(ctx, args->argv[i]);
        int exists = path && path_exists(path, NULL);
        if (!exists) all_exist = 0;
        if (ctx_printf(ctx, "%d %s\n", exists ? 1 : 0, args->argv[i]) != 0) {
            rxcmd_memory_free(path);
            return RXCREXXCMD_RC_ERROR;
        }
        rxcmd_memory_free(path);
    }
    return all_exist ? 0 : RXCREXXCMD_RC_NOT_FOUND;
}

static const char *type_name_for_stat(const rx_stat_t *st) {
    if (is_directory_stat(st)) return "directory";
    if (is_regular_stat(st)) return "file";
    return "other";
}

static int cmd_stat(rxcrexxcmd_context *ctx, const char *command, rxcrexxcmd_args *args) {
    int i;
    int rc;

    (void)command;
    if (args->argc < 2) return command_usage(ctx, "stat path...");
    rc = 0;
    for (i = 1; i < args->argc; i++) {
        rx_stat_t st;
        char *path = resolve_path(ctx, args->argv[i]);
        if (!path || !path_exists(path, &st)) {
            ctx_errorf(ctx, "stat: %s: %s", args->argv[i], strerror(errno));
            rc = RXCREXXCMD_RC_NOT_FOUND;
            rxcmd_memory_free(path);
            continue;
        }
        if (ctx_printf(ctx, "%s type=%s size=%lld mtime=%lld\n",
                       args->argv[i],
                       type_name_for_stat(&st),
                       (long long)st.st_size,
                       (long long)st.st_mtime) != 0) {
            rxcmd_memory_free(path);
            return RXCREXXCMD_RC_ERROR;
        }
        rxcmd_memory_free(path);
    }
    return rc;
}

static int cmd_mkdir(rxcrexxcmd_context *ctx, const char *command, rxcrexxcmd_args *args) {
    int recursive;
    int start;
    int i;
    int rc;

    (void)command;
    if (args->argc < 2) return command_usage(ctx, "mkdir [-p] path...");
    recursive = args->argc > 1 && strcmp(args->argv[1], "-p") == 0;
    start = recursive ? 2 : 1;
    if (start >= args->argc) return command_usage(ctx, "mkdir [-p] path...");

    rc = 0;
    for (i = start; i < args->argc; i++) {
        char *path = resolve_path(ctx, args->argv[i]);
        if (!path || (recursive ? make_directory_recursive(path) : RX_MKDIR(path)) != 0) {
            ctx_errorf(ctx, "mkdir: %s: %s", args->argv[i], strerror(errno));
            rc = RXCREXXCMD_RC_ERROR;
        }
        rxcmd_memory_free(path);
    }
    return rc;
}

static int cmd_rmdir(rxcrexxcmd_context *ctx, const char *command, rxcrexxcmd_args *args) {
    int i;
    int rc;

    (void)command;
    if (args->argc < 2) return command_usage(ctx, "rmdir path...");
    rc = 0;
    for (i = 1; i < args->argc; i++) {
        char *path = resolve_path(ctx, args->argv[i]);
        if (!path || RX_RMDIR(path) != 0) {
            ctx_errorf(ctx, "rmdir: %s: %s", args->argv[i], strerror(errno));
            rc = RXCREXXCMD_RC_ERROR;
        }
        rxcmd_memory_free(path);
    }
    return rc;
}

static int cmd_rm(rxcrexxcmd_context *ctx, const char *command, rxcrexxcmd_args *args) {
    int recursive;
    int start;
    int i;
    int rc;

    (void)command;
    if (args->argc < 2) return command_usage(ctx, "rm [-r] path...");
    recursive = args->argc > 1 && strcmp(args->argv[1], "-r") == 0;
    start = recursive ? 2 : 1;
    if (start >= args->argc) return command_usage(ctx, "rm [-r] path...");

    rc = 0;
    for (i = start; i < args->argc; i++) {
        char *path = resolve_path(ctx, args->argv[i]);
        if (!path || (recursive ? remove_path_recursive(path) : RX_UNLINK(path)) != 0) {
            ctx_errorf(ctx, "%s: %s: %s", args->argv[0], args->argv[i], strerror(errno));
            rc = RXCREXXCMD_RC_ERROR;
        }
        rxcmd_memory_free(path);
    }
    return rc;
}

static int cmd_copy(rxcrexxcmd_context *ctx, const char *command, rxcrexxcmd_args *args) {
    char *source;
    char *target;
    int copy_rc;
    (void)command;
    if (args->argc != 3) return command_usage(ctx, "copy source target");
    source = resolve_path(ctx, args->argv[1]);
    target = resolve_path(ctx, args->argv[2]);
    copy_rc = (!source || !target) ? -1 : copy_file(source, target);
    rxcmd_memory_free(source);
    rxcmd_memory_free(target);
    if (copy_rc != 0) {
        ctx_errorf(ctx, "copy: %s -> %s: %s", args->argv[1], args->argv[2], strerror(errno));
        return RXCREXXCMD_RC_ERROR;
    }
    return 0;
}

static int cmd_move(rxcrexxcmd_context *ctx, const char *command, rxcrexxcmd_args *args) {
    char *source;
    char *target;
    int move_rc;
    (void)command;
    if (args->argc != 3) return command_usage(ctx, "move source target");
    source = resolve_path(ctx, args->argv[1]);
    target = resolve_path(ctx, args->argv[2]);
    move_rc = (!source || !target) ? -1 : rename(source, target);
    rxcmd_memory_free(source);
    rxcmd_memory_free(target);
    if (move_rc != 0) {
        ctx_errorf(ctx, "move: %s -> %s: %s", args->argv[1], args->argv[2], strerror(errno));
        return RXCREXXCMD_RC_ERROR;
    }
    return 0;
}

static int cmd_touch(rxcrexxcmd_context *ctx, const char *command, rxcrexxcmd_args *args) {
    int i;
    int rc;

    (void)command;
    if (args->argc < 2) return command_usage(ctx, "touch path...");
    rc = 0;
    for (i = 1; i < args->argc; i++) {
        char *path = resolve_path(ctx, args->argv[i]);
        FILE *file = path ? fopen(path, "ab") : NULL;
        if (!file) {
            ctx_errorf(ctx, "touch: %s: %s", args->argv[i], strerror(errno));
            rc = RXCREXXCMD_RC_ERROR;
            rxcmd_memory_free(path);
            continue;
        }
        fclose(file);
        if (RX_UTIME(path, NULL) != 0) {
            ctx_errorf(ctx, "touch: %s: %s", args->argv[i], strerror(errno));
            rc = RXCREXXCMD_RC_ERROR;
        }
        rxcmd_memory_free(path);
    }
    return rc;
}

static int cmd_cat(rxcrexxcmd_context *ctx, const char *command, rxcrexxcmd_args *args) {
    int i;
    int rc;

    (void)command;
    if (args->argc < 2) return command_usage(ctx, "cat path...");
    rc = 0;
    for (i = 1; i < args->argc; i++) {
        char *path = resolve_path(ctx, args->argv[i]);
        FILE *file = path ? fopen(path, "rb") : NULL;
        if (!file) {
            ctx_errorf(ctx, "cat: %s: %s", args->argv[i], strerror(errno));
            rc = RXCREXXCMD_RC_NOT_FOUND;
            rxcmd_memory_free(path);
            continue;
        }
        if (read_stream_to_output(ctx, file) != 0) rc = RXCREXXCMD_RC_ERROR;
        fclose(file);
        rxcmd_memory_free(path);
    }
    return rc;
}

static int parse_line_count(rxcrexxcmd_args *args, int *start, long *count, const char *usage, rxcrexxcmd_context *ctx) {
    char *end;

    *start = 1;
    *count = 10;
    if (args->argc > 2 && strcmp(args->argv[1], "-n") == 0) {
        errno = 0;
        *count = strtol(args->argv[2], &end, 10);
        if (errno || !end || *end || *count < 0) return command_usage(ctx, usage);
        *start = 3;
    }
    return 0;
}

static int cmd_head(rxcrexxcmd_context *ctx, const char *command, rxcrexxcmd_args *args) {
    int start;
    long count;
    long emitted;
    FILE *file;
    char *path;
    char line[4096];
    int rc;

    (void)command;
    rc = parse_line_count(args, &start, &count, "head [-n count] path", ctx);
    if (rc != 0) return rc;
    if (args->argc != start + 1) return command_usage(ctx, "head [-n count] path");

    path = resolve_path(ctx, args->argv[start]);
    file = path ? fopen(path, "rb") : NULL;
    if (!file) {
        ctx_errorf(ctx, "head: %s: %s", args->argv[start], strerror(errno));
        rxcmd_memory_free(path);
        return RXCREXXCMD_RC_NOT_FOUND;
    }

    emitted = 0;
    while (emitted < count && fgets(line, sizeof(line), file)) {
        if (ctx_puts(ctx, line) != 0) {
            fclose(file);
            rxcmd_memory_free(path);
            return RXCREXXCMD_RC_ERROR;
        }
        if (strchr(line, '\n')) emitted++;
    }

    fclose(file);
    rxcmd_memory_free(path);
    return 0;
}

static int cmd_tail(rxcrexxcmd_context *ctx, const char *command, rxcrexxcmd_args *args) {
    int start;
    long count;
    FILE *file;
    char *path;
    char line[4096];
    char **ring;
    long index;
    long stored;
    long i;
    int rc;

    (void)command;
    rc = parse_line_count(args, &start, &count, "tail [-n count] path", ctx);
    if (rc != 0) return rc;
    if (args->argc != start + 1) return command_usage(ctx, "tail [-n count] path");
    if (count == 0) return 0;

    path = resolve_path(ctx, args->argv[start]);
    file = path ? fopen(path, "rb") : NULL;
    if (!file) {
        ctx_errorf(ctx, "tail: %s: %s", args->argv[start], strerror(errno));
        rxcmd_memory_free(path);
        return RXCREXXCMD_RC_NOT_FOUND;
    }

    ring = (char **)rxvm_memory_calloc_bytes(
        rxvm_memory_current_worker(), (size_t)count, sizeof(char *));
    if (!ring) {
        fclose(file);
        rxcmd_memory_free(path);
        return RXCREXXCMD_RC_ERROR;
    }

    index = 0;
    stored = 0;
    while (fgets(line, sizeof(line), file)) {
        rxcmd_memory_free(ring[index % count]);
        ring[index % count] = rx_strdup(line);
        if (!ring[index % count]) {
            fclose(file);
            rxcmd_memory_free(path);
            for (i = 0; i < count; i++) rxcmd_memory_free(ring[i]);
            rxcmd_memory_free(ring);
            return RXCREXXCMD_RC_ERROR;
        }
        index++;
        if (stored < count) stored++;
    }

    fclose(file);
    rxcmd_memory_free(path);
    for (i = 0; i < stored; i++) {
        char *item = ring[(index - stored + i) % count];
        if (item && ctx_puts(ctx, item) != 0) rc = RXCREXXCMD_RC_ERROR;
    }

    for (i = 0; i < count; i++) rxcmd_memory_free(ring[i]);
    rxcmd_memory_free(ring);
    return rc;
}

static int count_lines_in_text(const char *text, size_t length, long *line_count) {
    size_t i;
    long count;

    count = 0;
    for (i = 0; i < length; i++) {
        if (text[i] == '\n') count++;
    }
    if (length > 0 && text[length - 1] != '\n') count++;
    *line_count = count;
    return 0;
}

static int cmd_lines(rxcrexxcmd_context *ctx, const char *command, rxcrexxcmd_args *args) {
    long count;

    (void)command;
    if (args->argc > 2) return command_usage(ctx, "lines [path]");

    if (args->argc == 1) {
        char *input = NULL;
        size_t input_length = 0;
        if (read_input_text(ctx, &input, &input_length) != 0) return RXCREXXCMD_RC_ERROR;
        count_lines_in_text(input, input_length, &count);
        free(input);
    } else {
        FILE *file;
        char *path;
        int ch;
        int saw_any;
        int last;

        path = resolve_path(ctx, args->argv[1]);
        file = path ? fopen(path, "rb") : NULL;
        if (!file) {
            ctx_errorf(ctx, "lines: %s: %s", args->argv[1], strerror(errno));
            rxcmd_memory_free(path);
            return RXCREXXCMD_RC_NOT_FOUND;
        }
        count = 0;
        saw_any = 0;
        last = '\n';
        while ((ch = fgetc(file)) != EOF) {
            saw_any = 1;
            last = ch;
            if (ch == '\n') count++;
        }
        if (saw_any && last != '\n') count++;
        fclose(file);
        rxcmd_memory_free(path);
    }

    return ctx_printf(ctx, "%ld\n", count) == 0 ? 0 : RXCREXXCMD_RC_ERROR;
}

static int write_text_file(rxcrexxcmd_context *ctx, rxcrexxcmd_args *args, const char *mode, const char *usage) {
    FILE *file;
    char *path;
    char *text;
    int rc;

    if (args->argc < 3) return command_usage(ctx, usage);
    text = join_args(args, 2);
    if (!text) return RXCREXXCMD_RC_ERROR;
    path = resolve_path(ctx, args->argv[1]);
    file = path ? fopen(path, mode) : NULL;
    if (!file) {
        ctx_errorf(ctx, "%s: %s: %s", args->argv[0], args->argv[1], strerror(errno));
        rxcmd_memory_free(text);
        rxcmd_memory_free(path);
        return RXCREXXCMD_RC_ERROR;
    }
    rc = fputs(text, file) == EOF ? RXCREXXCMD_RC_ERROR : 0;
    if (fclose(file) != 0) rc = RXCREXXCMD_RC_ERROR;
    rxcmd_memory_free(text);
    rxcmd_memory_free(path);
    return rc;
}

static int cmd_write(rxcrexxcmd_context *ctx, const char *command, rxcrexxcmd_args *args) {
    (void)command;
    return write_text_file(ctx, args, "wb", "write path text...");
}

static int cmd_append(rxcrexxcmd_context *ctx, const char *command, rxcrexxcmd_args *args) {
    (void)command;
    return write_text_file(ctx, args, "ab", "append path text...");
}

static int cmd_which(rxcrexxcmd_context *ctx, const char *command, rxcrexxcmd_args *args) {
    char *path;

    (void)command;
    if (args->argc != 2) return command_usage(ctx, "which command");
    path = find_executable(ctx, args->argv[1]);
    if (!path) {
        ctx_errorf(ctx, "which: %s: not found", args->argv[1]);
        return RXCREXXCMD_RC_NOT_FOUND;
    }
    ctx_putln(ctx, path);
    rxcmd_memory_free(path);
    return 0;
}

static int cmd_now(rxcrexxcmd_context *ctx, const char *command, rxcrexxcmd_args *args) {
    time_t now;
    struct tm tm_value;
    char buffer[64];
    int use_utc;

    (void)command;
    if (args->argc > 2) return command_usage(ctx, "now [local|utc]");
    use_utc = args->argc == 2 && rx_stricmp(args->argv[1], "utc") == 0;
    if (args->argc == 2 && !use_utc && rx_stricmp(args->argv[1], "local") != 0) {
        return command_usage(ctx, "now [local|utc]");
    }

    now = time(NULL);
#ifdef _WIN32
    if (use_utc) gmtime_s(&tm_value, &now);
    else localtime_s(&tm_value, &now);
#else
    if (use_utc) gmtime_r(&now, &tm_value);
    else localtime_r(&now, &tm_value);
#endif
    strftime(buffer, sizeof(buffer), "%Y-%m-%dT%H:%M:%S%z", &tm_value);
    return ctx_putln(ctx, buffer) == 0 ? 0 : RXCREXXCMD_RC_ERROR;
}

static int cmd_sleep(rxcrexxcmd_context *ctx, const char *command, rxcrexxcmd_args *args) {
    double seconds;
    char *end;

    (void)command;
    if (args->argc != 2) return command_usage(ctx, "sleep seconds");
    errno = 0;
    seconds = strtod(args->argv[1], &end);
    if (errno || !end || *end || seconds < 0) return command_usage(ctx, "sleep seconds");

#ifdef _WIN32
    Sleep((DWORD)(seconds * 1000.0));
#else
    {
        struct timespec req;
        req.tv_sec = (time_t)seconds;
        req.tv_nsec = (long)((seconds - (double)req.tv_sec) * 1000000000.0);
        while (nanosleep(&req, &req) != 0 && errno == EINTR) {
        }
    }
#endif
    return 0;
}

static int cmd_platform(rxcrexxcmd_context *ctx, const char *command, rxcrexxcmd_args *args) {
    (void)command;
    if (args->argc != 1) return command_usage(ctx, "platform");

    ctx_printf(ctx, "os=%s\n", os_name());
    ctx_printf(ctx, "arch=%s\n", architecture_name());
#ifdef _WIN32
    ctx_putln(ctx, "line_end=crlf");
#else
    ctx_putln(ctx, "line_end=lf");
#endif
    ctx_printf(ctx, "path_separator=%c\n", RX_PATH_SEP);
    ctx_printf(ctx, "path_list_separator=%c\n", RX_PATH_LIST_SEP);
#if !defined(_WIN32)
    {
        struct utsname uts;
        if (uname(&uts) == 0) {
            ctx_printf(ctx, "sysname=%s\n", uts.sysname);
            ctx_printf(ctx, "release=%s\n", uts.release);
            ctx_printf(ctx, "machine=%s\n", uts.machine);
        }
    }
#endif
    return 0;
}

static int cmd_env(rxcrexxcmd_context *ctx, const char *command, rxcrexxcmd_args *args) {
    (void)command;

    if (args->argc == 2) {
        const char *value = state_get_environment(ctx->state, args->argv[1]);
        if (!value) return RXCREXXCMD_RC_NOT_FOUND;
        return ctx_putln(ctx, value) == 0 ? 0 : RXCREXXCMD_RC_ERROR;
    }

    if (args->argc > 2) {
        int i;
        int rc = 0;
        for (i = 1; i < args->argc; i++) {
            const char *value = state_get_environment(ctx->state, args->argv[i]);
            if (!value) {
                rc = RXCREXXCMD_RC_NOT_FOUND;
                continue;
            }
            if (ctx_printf(ctx, "%s=%s\n", args->argv[i], value) != 0) return RXCREXXCMD_RC_ERROR;
        }
        return rc;
    }

    {
        rxcrexxcmd_env_entry *entry;
        for (entry = ctx->state->base_environment; entry;
             entry = entry->next) {
            if (!state_find_environment(ctx->state, entry->name) &&
                ctx_printf(ctx, "%s=%s\n", entry->name,
                           entry->value) != 0) {
                return RXCREXXCMD_RC_ERROR;
            }
        }
    }
    {
        rxcrexxcmd_env_entry *entry;
        for (entry = ctx->state->environment; entry; entry = entry->next) {
            if (!entry->removed &&
                ctx_printf(ctx, "%s=%s\n", entry->name, entry->value) != 0) {
                return RXCREXXCMD_RC_ERROR;
            }
        }
    }
    return 0;
}

static int cmd_setenv(rxcrexxcmd_context *ctx, const char *command, rxcrexxcmd_args *args) {
    char *value;
    int rc;

    (void)command;
    if (args->argc < 3) return command_usage(ctx, "setenv name value...");
    value = join_args(args, 2);
    if (!value) return RXCREXXCMD_RC_ERROR;
    rc = state_set_environment(ctx->state, args->argv[1], value, 0);
    if (rc != 0) ctx_errorf(ctx, "setenv: %s: %s", args->argv[1], strerror(errno));
    rxcmd_memory_free(value);
    return rc == 0 ? 0 : RXCREXXCMD_RC_ERROR;
}

static int cmd_unsetenv(rxcrexxcmd_context *ctx, const char *command, rxcrexxcmd_args *args) {
    int i;
    int rc;
    int result;

    (void)command;
    if (args->argc < 2) return command_usage(ctx, "unsetenv name...");
    result = 0;
    for (i = 1; i < args->argc; i++) {
        rc = state_set_environment(ctx->state, args->argv[i], NULL, 1);
        if (rc != 0) {
            ctx_errorf(ctx, "unsetenv: %s: %s", args->argv[i], strerror(errno));
            result = RXCREXXCMD_RC_ERROR;
        }
    }
    return result;
}

static int cmd_pid(rxcrexxcmd_context *ctx, const char *command, rxcrexxcmd_args *args) {
    (void)command;
    if (args->argc != 1) return command_usage(ctx, "pid");
#ifdef _WIN32
    return ctx_printf(ctx, "%lu\n", (unsigned long)GetCurrentProcessId()) == 0 ? 0 : RXCREXXCMD_RC_ERROR;
#else
    return ctx_printf(ctx, "%ld\n", (long)getpid()) == 0 ? 0 : RXCREXXCMD_RC_ERROR;
#endif
}

static int cmd_ps(rxcrexxcmd_context *ctx, const char *command, rxcrexxcmd_args *args) {
    (void)command;
    if (args->argc > 2) return command_usage(ctx, "ps [pid]");

    if (args->argc == 1) {
#ifdef _WIN32
        ctx_printf(ctx, "pid=%lu\n", (unsigned long)GetCurrentProcessId());
#else
        ctx_printf(ctx, "pid=%ld\n", (long)getpid());
        ctx_printf(ctx, "ppid=%ld\n", (long)getppid());
#endif
        return 0;
    }

    {
        char *end;
        long pid;
        errno = 0;
        pid = strtol(args->argv[1], &end, 10);
        if (errno || !end || *end || pid <= 0) return command_usage(ctx, "ps [pid]");
#ifdef _WIN32
        {
            HANDLE process = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, (DWORD)pid);
            if (!process) return RXCREXXCMD_RC_NOT_FOUND;
            CloseHandle(process);
        }
#else
        if (kill((pid_t)pid, 0) != 0) return RXCREXXCMD_RC_NOT_FOUND;
#endif
        return ctx_printf(ctx, "pid=%ld alive=1\n", pid) == 0 ? 0 : RXCREXXCMD_RC_ERROR;
    }
}

static int cmd_kill(rxcrexxcmd_context *ctx, const char *command, rxcrexxcmd_args *args) {
    char *end;
    long pid;
    long signal_number;

    (void)command;
    if (args->argc < 2 || args->argc > 3) return command_usage(ctx, "kill pid [signal]");
    errno = 0;
    pid = strtol(args->argv[1], &end, 10);
    if (errno || !end || *end || pid <= 0) return command_usage(ctx, "kill pid [signal]");

    signal_number = 15;
    if (args->argc == 3) {
        errno = 0;
        signal_number = strtol(args->argv[2], &end, 10);
        if (errno || !end || *end) return command_usage(ctx, "kill pid [signal]");
    }

#ifdef _WIN32
    {
        HANDLE process = OpenProcess(PROCESS_TERMINATE, FALSE, (DWORD)pid);
        (void)signal_number;
        if (!process) {
            ctx_errorf(ctx, "kill: %ld: not found", pid);
            return RXCREXXCMD_RC_NOT_FOUND;
        }
        if (!TerminateProcess(process, 1)) {
            CloseHandle(process);
            ctx_errorf(ctx, "kill: %ld: failed", pid);
            return RXCREXXCMD_RC_ERROR;
        }
        CloseHandle(process);
    }
#else
    if (kill((pid_t)pid, (int)signal_number) != 0) {
        ctx_errorf(ctx, "kill: %ld: %s", pid, strerror(errno));
        return RXCREXXCMD_RC_ERROR;
    }
#endif
    return 0;
}

#ifdef _WIN32
static BOOL CALLBACK socket_startup_once(PINIT_ONCE once,
                                         PVOID parameter,
                                         PVOID *context) {
    WSADATA data;
    (void)once;
    (void)parameter;
    (void)context;
    return WSAStartup(MAKEWORD(2, 2), &data) == 0;
}
#endif

static void socket_startup(void) {
#ifdef _WIN32
    static INIT_ONCE once = INIT_ONCE_STATIC_INIT;
    (void)InitOnceExecuteOnce(&once, socket_startup_once, NULL, NULL);
#endif
}

static int cmd_resolve(rxcrexxcmd_context *ctx, const char *command, rxcrexxcmd_args *args) {
    struct addrinfo hints;
    struct addrinfo *result;
    struct addrinfo *cursor;
    int rc;
    int emitted;
    char host[NI_MAXHOST];

    (void)command;
    if (args->argc != 2) return command_usage(ctx, "resolve host");
    socket_startup();
    memset(&hints, 0, sizeof(hints));
    hints.ai_socktype = SOCK_STREAM;
    hints.ai_family = AF_UNSPEC;

    rc = getaddrinfo(args->argv[1], NULL, &hints, &result);
    if (rc != 0) {
        ctx_errorf(ctx, "resolve: %s: %s", args->argv[1], gai_strerror(rc));
        return RXCREXXCMD_RC_NOT_FOUND;
    }

    emitted = 0;
    for (cursor = result; cursor; cursor = cursor->ai_next) {
        if (getnameinfo(cursor->ai_addr, (socklen_t)cursor->ai_addrlen,
                        host, sizeof(host), NULL, 0, NI_NUMERICHOST) == 0) {
            ctx_putln(ctx, host);
            emitted++;
        }
    }

    freeaddrinfo(result);
    return emitted ? 0 : RXCREXXCMD_RC_NOT_FOUND;
}

static int cmd_tcp(rxcrexxcmd_context *ctx, const char *command, rxcrexxcmd_args *args) {
    struct addrinfo hints;
    struct addrinfo *result;
    struct addrinfo *cursor;
    int rc;
    int connected;

    (void)command;
    if (args->argc != 3) return command_usage(ctx, "tcp host port");
    socket_startup();

    memset(&hints, 0, sizeof(hints));
    hints.ai_socktype = SOCK_STREAM;
    hints.ai_family = AF_UNSPEC;

    rc = getaddrinfo(args->argv[1], args->argv[2], &hints, &result);
    if (rc != 0) {
        ctx_errorf(ctx, "tcp: %s:%s: %s", args->argv[1], args->argv[2], gai_strerror(rc));
        return RXCREXXCMD_RC_NOT_FOUND;
    }

    connected = 0;
    for (cursor = result; cursor; cursor = cursor->ai_next) {
#ifdef _WIN32
        SOCKET sock = socket(cursor->ai_family, cursor->ai_socktype, cursor->ai_protocol);
        if (sock == INVALID_SOCKET) continue;
        if (connect(sock, cursor->ai_addr, (int)cursor->ai_addrlen) == 0) connected = 1;
        closesocket(sock);
#else
        int sock = socket(cursor->ai_family, cursor->ai_socktype, cursor->ai_protocol);
        if (sock < 0) continue;
        if (connect(sock, cursor->ai_addr, cursor->ai_addrlen) == 0) connected = 1;
        close(sock);
#endif
        if (connected) break;
    }

    freeaddrinfo(result);
    if (!connected) {
        ctx_errorf(ctx, "tcp: %s:%s: connection failed", args->argv[1], args->argv[2]);
        return RXCREXXCMD_RC_ERROR;
    }

    return ctx_printf(ctx, "ok %s %s\n", args->argv[1], args->argv[2]) == 0 ? 0 : RXCREXXCMD_RC_ERROR;
}

static int execute_line(rxcrexxcmd_context *ctx, const char *line);

static int cmd_batch(rxcrexxcmd_context *ctx, const char *command, rxcrexxcmd_args *args) {
    char *input;
    size_t input_length;
    size_t start;
    size_t i;
    int rc;

    (void)command;
    if (args->argc != 1) return command_usage(ctx, "batch");
    input = NULL;
    input_length = 0;
    if (read_input_text(ctx, &input, &input_length) != 0) return RXCREXXCMD_RC_ERROR;

    rc = 0;
    start = 0;
    for (i = 0; i <= input_length; i++) {
        if (i == input_length || input[i] == '\n') {
            char *line;
            size_t line_length = i - start;
            char *trim;

            if (line_length > 0 && input[start + line_length - 1] == '\r') line_length--;
            line = rx_strndup(input + start, line_length);
            if (!line) {
                free(input);
                return RXCREXXCMD_RC_ERROR;
            }
            trim = line;
            while (*trim && isspace((unsigned char)*trim)) trim++;
            if (*trim && !(trim[0] == '-' && trim[1] == '-')) {
                rc = execute_line(ctx, trim);
                if (rc != 0) {
                    rxcmd_memory_free(line);
                    break;
                }
            }
            rxcmd_memory_free(line);
            start = i + 1;
        }
    }

    free(input);
    return rc;
}

static int cmd_run(rxcrexxcmd_context *ctx, const char *command, rxcrexxcmd_args *args) {
    char *tail;
    char *out_text;
    char *err_text;
    char *run_error;
    int command_rc;
    int run_rc;

    if (args->argc < 2) return command_usage(ctx, "run command...");
    if (!ctx || !ctx->io || (!ctx->io->run_argv && !ctx->io->run_path)) {
        ctx_errln(ctx, "run: PATH execution callback is unavailable");
        return RXCREXXCMD_RC_ERROR;
    }

    (void)command;
    tail = NULL;
    out_text = NULL;
    err_text = NULL;
    run_error = NULL;
    command_rc = 0;
    if (ctx->io->run_argv) {
        run_rc = ctx->io->run_argv(ctx->io->userdata,
                                   args->argc - 1,
                                   (const char *const *)&args->argv[1],
                                   &out_text,
                                   &err_text,
                                   &command_rc,
                                   &run_error);
    } else {
        tail = join_args(args, 1);
        if (!tail) return RXCREXXCMD_RC_ERROR;
        run_rc = ctx->io->run_path(ctx->io->userdata, tail, &out_text, &err_text, &command_rc, &run_error);
    }
    if (run_rc != 0) {
        if (run_error) ctx_errorf(ctx, "run: %s", run_error);
        else if (tail) ctx_errorf(ctx, "run: %s", tail);
        else ctx_errorf(ctx, "run: %s", args->argv[1]);
        free(out_text);
        free(err_text);
        free(run_error);
        rxcmd_memory_free(tail);
        return command_rc ? command_rc : RXCREXXCMD_RC_ERROR;
    }

    if (out_text) ctx_write_process_text(ctx, 0, out_text, strlen(out_text));
    if (err_text) ctx_write_process_text(ctx, 1, err_text, strlen(err_text));
    free(out_text);
    free(err_text);
    free(run_error);
    rxcmd_memory_free(tail);
    return command_rc;
}

static int execute_line(rxcrexxcmd_context *ctx, const char *line) {
    rxcrexxcmd_args raw_args;
    rxcrexxcmd_args args;
    char *diagnostic;
    int parse_rc;
    int i;
    int rc;

    diagnostic = NULL;
    parse_rc = parse_args(line, &raw_args, &diagnostic);
    if (parse_rc == -1) return RXCREXXCMD_RC_ERROR;
    if (parse_rc != 0) {
        if (diagnostic) ctx_errorf(ctx, "CREXX: %s", diagnostic);
        rxcmd_memory_free(diagnostic);
        return parse_rc;
    }

    if (raw_args.argc == 0) {
        free_args(&raw_args);
        return 0;
    }

    for (i = 0; i < raw_args.argc; i++) {
        if (is_shell_operator_token(raw_args.argv[i])) {
            ctx_errorf(ctx, "CREXX: shell operator '%s' is not supported; use multiple ADDRESS statements or batch input", raw_args.argv[i]);
            free_args(&raw_args);
            return RXCREXXCMD_RC_USAGE;
        }
    }

    rc = expand_args(ctx, &raw_args, &args);
    free_args(&raw_args);
    if (rc != 0) return rc;

    if (args.argc == 0) {
        free_args(&args);
        return 0;
    }

    for (i = 0; command_table[i].name; i++) {
        if (rx_stricmp(args.argv[0], command_table[i].name) == 0) {
            rc = command_table[i].handler(ctx, line, &args);
            free_args(&args);
            return rc;
        }
    }

    ctx_errorf(ctx, "CREXX: unknown command: %s", args.argv[0]);
    free_args(&args);
    return RXCREXXCMD_RC_UNKNOWN;
}

int rxcrexxcmd_execute(const char *command,
                       const rxcrexxcmd_io *io,
                       int *rc,
                       char **error_text) {
    rxcrexxcmd_context ctx;
    rxcrexxcmd_state local_state;
    int owns_local_state = 0;
    int command_rc;

    if (error_text) *error_text = NULL;
    if (rc) *rc = 0;
    ctx.io = io;
    ctx.state = active_state(1);
    if (!ctx.state) {
        if (rxvm_active_context_current() || state_initialize(&local_state) != 0) {
            if (rc) *rc = RXCREXXCMD_RC_ERROR;
            return -1;
        }
        ctx.state = &local_state;
        owns_local_state = 1;
    }

    if (!command) command = "";
    command_rc = execute_line(&ctx, command);
    if (rc) *rc = command_rc;
    if (owns_local_state) state_clear(&local_state);
    return 0;
}

void rxcrexxcmd_free(char *text) {
    rxcmd_memory_free(text);
}

void rxcrexxcmd_context_state_free(struct rxvm_context *context) {
    rxcrexxcmd_state *state;
    if (!context) return;
    state = (rxcrexxcmd_state *)context->active.crexx_command_state;
    if (!state) return;
    state_clear(state);
    rxcmd_memory_free(state);
    context->active.crexx_command_state = NULL;
}

const char *rxcrexxcmd_active_getenv(const char *name) {
    rxcrexxcmd_state *state = active_state(1);
    return state_get_environment(state, name);
}

const char *rxcrexxcmd_active_working_directory(void) {
    rxcrexxcmd_state *state = active_state(0);
    return state ? state->current_directory : NULL;
}

static char *snapshot_strdup(const char *text) {
    size_t length;
    char *copy;
    if (!text) text = "";
    length = strlen(text);
    copy = (char *)malloc(length + 1u);
    if (copy) memcpy(copy, text, length + 1u);
    return copy;
}

int rxcrexxcmd_active_resource_snapshot(char **working_directory) {
    rxcrexxcmd_state *state;
    if (!working_directory) return -1;
    *working_directory = NULL;
    state = active_state(1);
    if (!state || !state->current_directory) return -1;
    *working_directory = snapshot_strdup(state->current_directory);
    return *working_directory ? 0 : -1;
}

static int snapshot_append(char ***items, size_t *count, const char *text) {
    char **resized;
    char *copy = snapshot_strdup(text);
    if (!copy) return -1;
    resized = (char **)realloc(*items, (*count + 2u) * sizeof(char *));
    if (!resized) {
        free(copy);
        return -1;
    }
    resized[*count] = copy;
    resized[*count + 1u] = NULL;
    *items = resized;
    (*count)++;
    return 0;
}

static int snapshot_append_environment_pair(char ***items,
                                            size_t *count,
                                            const char *name,
                                            const char *value) {
    size_t size;
    char *entry;
    int rc;
    if (!name || !value) return -1;
    size = strlen(name) + strlen(value) + 2u;
    entry = (char *)malloc(size);
    if (!entry) return -1;
    snprintf(entry, size, "%s=%s", name, value);
    rc = snapshot_append(items, count, entry);
    free(entry);
    return rc;
}

int rxcrexxcmd_active_process_snapshot(char **working_directory,
                                       char ***environment) {
    rxcrexxcmd_state *state = active_state(1);
    rxcrexxcmd_state local_state;
    int owns_local_state = 0;
    char **items = NULL;
    size_t count = 0;
    rxcrexxcmd_env_entry *base;
    rxcrexxcmd_env_entry *override;

    if (working_directory) *working_directory = NULL;
    if (environment) *environment = NULL;
    if (!state) {
        if (rxvm_active_context_current() ||
            state_initialize(&local_state) != 0) return -1;
        state = &local_state;
        owns_local_state = 1;
    }

    if (working_directory) {
        *working_directory = snapshot_strdup(state->current_directory);
        if (!*working_directory) goto fail;
    }

    for (base = state->base_environment; base; base = base->next) {
        if (state_find_environment(state, base->name)) continue;
        if (snapshot_append_environment_pair(&items, &count,
                                             base->name,
                                             base->value) != 0) goto fail;
    }

    for (override = state->environment; override; override = override->next) {
        if (override->removed) continue;
        if (snapshot_append_environment_pair(&items, &count,
                                             override->name,
                                             override->value) != 0) goto fail;
    }

    if (environment) *environment = items;
    else rxcrexxcmd_process_snapshot_free(NULL, items);
    if (owns_local_state) state_clear(&local_state);
    return 0;

fail:
    rxcrexxcmd_process_snapshot_free(
        working_directory ? *working_directory : NULL, items);
    if (working_directory) *working_directory = NULL;
    if (owns_local_state) state_clear(&local_state);
    return -1;
}

void rxcrexxcmd_process_snapshot_free(char *working_directory,
                                      char **environment) {
    size_t i;
    free(working_directory);
    if (!environment) return;
    for (i = 0; environment[i]; i++) free(environment[i]);
    free(environment);
}

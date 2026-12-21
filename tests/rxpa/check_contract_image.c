/* cREXX License (MIT). Exercise SDK contract capture, native binary records
 * and host DECL_ONLY parity without external scripting dependencies. */
#ifndef _WIN32
#define _POSIX_C_SOURCE 200809L
#define _XOPEN_SOURCE 700
#ifdef __APPLE__
#define _DARWIN_C_SOURCE
#endif
#else
#ifdef _MSC_VER
#define _CRT_SECURE_NO_WARNINGS
#endif
#define WIN32_LEAN_AND_MEAN
#endif

#include "rxbin.h"

#include <errno.h>
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef _WIN32
#include <windows.h>
#else
#include <dirent.h>
#include <fcntl.h>
#include <poll.h>
#include <signal.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <unistd.h>
#endif

#ifdef _WIN32
#define PATH_SEP_STR "\\"
#else
#define PATH_SEP_STR "/"
#endif

typedef struct {
    unsigned char *data;
    size_t len;
    size_t cap;
} byte_buf;

typedef struct {
    int exit_code;
    byte_buf out;
    byte_buf err;
} proc_result;

static int buf_init(byte_buf *b) {
    b->data = (unsigned char *)malloc(1);
    if (!b->data) {
        b->len = 0;
        b->cap = 0;
        return 0;
    }
    b->data[0] = 0;
    b->len = 0;
    b->cap = 1;
    return 1;
}

static void buf_free(byte_buf *b) {
    free(b->data);
    b->data = NULL;
    b->len = 0;
    b->cap = 0;
}

static int buf_append(byte_buf *b, const void *src, size_t n) {
    if (!b->data && !buf_init(b)) return 0;
    if (n == 0) return 1;
    if (b->len + n + 1 > b->cap) {
        size_t ncap = b->cap < 256 ? 256 : b->cap;
        unsigned char *ndata;
        while (ncap < b->len + n + 1) ncap *= 2;
        ndata = (unsigned char *)realloc(b->data, ncap);
        if (!ndata) return 0;
        b->data = ndata;
        b->cap = ncap;
    }
    memcpy(b->data + b->len, src, n);
    b->len += n;
    b->data[b->len] = 0;
    return 1;
}

static void normalize_newlines_inplace(byte_buf *b) {
    size_t r, w = 0;
    if (!b->data) return;
    for (r = 0; r < b->len; ++r) {
        if (b->data[r] == '\r' && r + 1 < b->len && b->data[r + 1] == '\n') continue;
        b->data[w++] = b->data[r];
    }
    b->len = w;
    b->data[w] = 0;
}

static char *xstrdup(const char *s) {
    size_t n = strlen(s);
    char *copy = (char *)malloc(n + 1);
    if (copy) memcpy(copy, s, n + 1);
    return copy;
}

#if defined(__GNUC__) || defined(__clang__)
__attribute__((format(printf, 1, 2)))
#endif
static char *xasprintf(const char *fmt, ...) {
    va_list ap, ap2;
    int needed;
    char *out;
    va_start(ap, fmt);
    va_copy(ap2, ap);
    needed = vsnprintf(NULL, 0, fmt, ap);
    va_end(ap);
    if (needed < 0) {
        va_end(ap2);
        return NULL;
    }
    out = (char *)malloc((size_t)needed + 1);
    if (out) vsnprintf(out, (size_t)needed + 1, fmt, ap2);
    va_end(ap2);
    return out;
}

static const char *last_path_sep(const char *p) {
    const char *last = NULL;
    for (; *p; ++p) {
        if (*p == '/' || *p == '\\') last = p;
    }
    return last;
}

static const char *path_filename(const char *p) {
    const char *sep = last_path_sep(p);
    return sep ? sep + 1 : p;
}

static char *path_dirname(const char *p) {
    const char *sep = last_path_sep(p);
    size_t len;
    char *dir;
    if (!sep) return xstrdup(".");
    len = (size_t)(sep - p);
    if (len == 0) return xstrdup("/");
    if (len == 2 && p[1] == ':') len = 3;
    dir = (char *)malloc(len + 1);
    if (dir) {
        memcpy(dir, p, len);
        dir[len] = 0;
    }
    return dir;
}

static char *path_stem(const char *p) {
    const char *base = path_filename(p);
    const char *dot = strrchr(base, '.');
    size_t len = dot ? (size_t)(dot - base) : strlen(base);
    char *stem = (char *)malloc(len + 1);
    if (stem) {
        memcpy(stem, base, len);
        stem[len] = 0;
    }
    return stem;
}

static char *path_with_suffix(const char *p, const char *suffix) {
    const char *base = path_filename(p);
    const char *dot = strrchr(base, '.');
    size_t prefix_len = dot ? (size_t)(dot - p) : strlen(p);
    size_t suffix_len = strlen(suffix);
    char *out = (char *)malloc(prefix_len + suffix_len + 1);
    if (out) {
        memcpy(out, p, prefix_len);
        memcpy(out + prefix_len, suffix, suffix_len + 1);
    }
    return out;
}

static char *path_join(const char *dir, const char *leaf) {
    size_t dlen = strlen(dir);
    if (dlen > 0 && (dir[dlen - 1] == '/' || dir[dlen - 1] == '\\'))
        return xasprintf("%s%s", dir, leaf);
    return xasprintf("%s" PATH_SEP_STR "%s", dir, leaf);
}

static int read_file_bytes(const char *path, byte_buf *out) {
    unsigned char chunk[4096];
    FILE *f;
    if (!buf_init(out)) return 0;
    f = fopen(path, "rb");
    if (!f) {
        buf_free(out);
        return 0;
    }
    for (;;) {
        size_t got = fread(chunk, 1, sizeof(chunk), f);
        if (got > 0 && !buf_append(out, chunk, got)) {
            fclose(f);
            buf_free(out);
            return 0;
        }
        if (got < sizeof(chunk)) {
            int err = ferror(f);
            fclose(f);
            if (err) {
                buf_free(out);
                return 0;
            }
            return 1;
        }
    }
}

static int write_file_bytes(const char *path, const void *data, size_t len) {
    FILE *f = fopen(path, "wb");
    int ok = 1;
    if (!f) return 0;
    if (len > 0 && fwrite(data, 1, len, f) != len) ok = 0;
    if (fflush(f) != 0) ok = 0;
    if (fclose(f) != 0) ok = 0;
    return ok;
}

static int copy_file_bytes(const char *src, const char *dst) {
    byte_buf tmp;
    int ok;
    if (!read_file_bytes(src, &tmp)) return 0;
    ok = write_file_bytes(dst, tmp.data, tmp.len);
    buf_free(&tmp);
    return ok;
}

static int cmp_cstr_ptr(const void *a, const void *b) {
    const char *sa = *(const char *const *)a;
    const char *sb = *(const char *const *)b;
    return strcmp(sa, sb);
}

static void free_dir_list(char **items, size_t count) {
    size_t i;
    for (i = 0; i < count; ++i) free(items[i]);
    free(items);
}

static int dir_lists_equal(char *const *a, size_t na, char *const *b, size_t nb) {
    size_t i;
    if (na != nb) return 0;
    for (i = 0; i < na; ++i) {
        if (strcmp(a[i], b[i]) != 0) return 0;
    }
    return 1;
}

#ifdef _WIN32

static char *resolve_abs_path(const char *p) {
    DWORD needed = GetFullPathNameA(p, 0, NULL, NULL);
    char *full;
    if (!needed) return xstrdup(p);
    full = (char *)malloc(needed + 1);
    if (!full) return NULL;
    if (!GetFullPathNameA(p, needed + 1, full, NULL)) {
        free(full);
        return xstrdup(p);
    }
    return full;
}

static int path_exists(const char *p) {
    return GetFileAttributesA(p) != INVALID_FILE_ATTRIBUTES;
}

static int path_is_dir(const char *p) {
    DWORD attr = GetFileAttributesA(p);
    return attr != INVALID_FILE_ATTRIBUTES && (attr & FILE_ATTRIBUTE_DIRECTORY) != 0;
}

static int make_dir(const char *p) {
    return CreateDirectoryA(p, NULL) != 0;
}

static int remove_file(const char *p) {
    return DeleteFileA(p) != 0;
}

static char *create_temp_work_dir(void) {
    char base[MAX_PATH + 1];
    DWORD len = GetTempPathA(MAX_PATH, base);
    unsigned int attempt;
    if (len == 0 || len > MAX_PATH) return NULL;
    for (attempt = 0; attempt < 1000; ++attempt) {
        char *candidate = xasprintf("%srxpa-contract-%lu-%lu-%u", base,
                                    (unsigned long)GetCurrentProcessId(),
                                    (unsigned long)GetTickCount(), attempt);
        if (!candidate) return NULL;
        if (CreateDirectoryA(candidate, NULL)) return candidate;
        free(candidate);
        if (GetLastError() != ERROR_ALREADY_EXISTS) return NULL;
    }
    return NULL;
}

static int remove_tree(const char *p) {
    DWORD attr = GetFileAttributesA(p);
    if (attr == INVALID_FILE_ATTRIBUTES) return 1;
    if ((attr & FILE_ATTRIBUTE_DIRECTORY) && !(attr & FILE_ATTRIBUTE_REPARSE_POINT)) {
        WIN32_FIND_DATAA ffd;
        char *pattern = path_join(p, "*");
        HANDLE h;
        int ok = 1;
        if (!pattern) return 0;
        h = FindFirstFileA(pattern, &ffd);
        free(pattern);
        if (h != INVALID_HANDLE_VALUE) {
            do {
                if (strcmp(ffd.cFileName, ".") != 0 && strcmp(ffd.cFileName, "..") != 0) {
                    char *child = path_join(p, ffd.cFileName);
                    if (!child || !remove_tree(child)) ok = 0;
                    free(child);
                }
            } while (FindNextFileA(h, &ffd));
            FindClose(h);
        }
        if (!RemoveDirectoryA(p)) ok = 0;
        return ok;
    }
    return DeleteFileA(p) != 0;
}

static int list_dir_sorted(const char *dir, char ***out_items, size_t *out_count) {
    WIN32_FIND_DATAA ffd;
    char *pattern = path_join(dir, "*");
    HANDLE h;
    char **items = NULL;
    size_t count = 0, cap = 0;
    if (!pattern) return 0;
    h = FindFirstFileA(pattern, &ffd);
    free(pattern);
    if (h == INVALID_HANDLE_VALUE) return 0;
    do {
        char *copy;
        if (!strcmp(ffd.cFileName, ".") || !strcmp(ffd.cFileName, "..")) continue;
        if (count == cap) {
            size_t ncap = cap ? cap * 2 : 8;
            char **nitems = (char **)realloc(items, ncap * sizeof(*items));
            if (!nitems) {
                FindClose(h);
                free_dir_list(items, count);
                return 0;
            }
            items = nitems;
            cap = ncap;
        }
        copy = xstrdup(ffd.cFileName);
        if (!copy) {
            FindClose(h);
            free_dir_list(items, count);
            return 0;
        }
        items[count++] = copy;
    } while (FindNextFileA(h, &ffd));
    FindClose(h);
    if (count > 1) qsort(items, count, sizeof(*items), cmp_cstr_ptr);
    *out_items = items;
    *out_count = count;
    return 1;
}

typedef struct {
    HANDLE handle;
    byte_buf buf;
    int ok;
} win_pipe_reader;

static DWORD WINAPI win_read_pipe_thread(LPVOID param) {
    win_pipe_reader *r = (win_pipe_reader *)param;
    unsigned char chunk[4096];
    DWORD got = 0;
    r->ok = buf_init(&r->buf);
    for (;;) {
        if (!ReadFile(r->handle, chunk, sizeof(chunk), &got, NULL)) {
            if (GetLastError() != ERROR_BROKEN_PIPE) r->ok = 0;
            break;
        }
        if (!got) break;
        /* Drain through EOF even if the capture buffer could not grow. */
        if (r->ok && !buf_append(&r->buf, chunk, (size_t)got)) r->ok = 0;
    }
    CloseHandle(r->handle);
    return 0;
}

static int win_append_quoted_arg(byte_buf *cmd, const char *arg) {
    const char *p;
    int needs_quotes = (*arg == '\0');
    for (p = arg; *p && !needs_quotes; ++p) {
        if (*p == ' ' || *p == '\t' || *p == '\n' || *p == '\v' || *p == '"')
            needs_quotes = 1;
    }
    if (!needs_quotes) return buf_append(cmd, arg, strlen(arg));
    if (!buf_append(cmd, "\"", 1)) return 0;
    for (p = arg; *p;) {
        size_t backslashes = 0;
        while (*p == '\\') {
            ++backslashes;
            ++p;
        }
        if (*p == '\0') {
            while (backslashes-- > 0) {
                if (!buf_append(cmd, "\\\\", 2)) return 0;
            }
            break;
        } else if (*p == '"') {
            while (backslashes-- > 0) {
                if (!buf_append(cmd, "\\\\", 2)) return 0;
            }
            if (!buf_append(cmd, "\\\"", 2)) return 0;
            ++p;
        } else {
            while (backslashes-- > 0) {
                if (!buf_append(cmd, "\\", 1)) return 0;
            }
            if (!buf_append(cmd, p, 1)) return 0;
            ++p;
        }
    }
    return buf_append(cmd, "\"", 1);
}

static int spawn_capture(const char *const *argv, const char *cwd,
                         const char *fixture_env, proc_result *res) {
    SECURITY_ATTRIBUTES sa;
    HANDLE out_rd = NULL, out_wr = NULL, err_rd = NULL, err_wr = NULL;
    HANDLE threads[2] = {NULL, NULL};
    STARTUPINFOA si;
    PROCESS_INFORMATION pi;
    win_pipe_reader out_reader, err_reader;
    byte_buf cmd;
    size_t i;
    BOOL created, got_exit_code;
    DWORD wait_rc, code = 1;

    memset(res, 0, sizeof(*res));
    memset(&out_reader, 0, sizeof(out_reader));
    memset(&err_reader, 0, sizeof(err_reader));
    if (!buf_init(&cmd)) return 0;
    for (i = 0; argv[i]; ++i) {
        if (i > 0 && !buf_append(&cmd, " ", 1)) {
            buf_free(&cmd);
            return 0;
        }
        if (!win_append_quoted_arg(&cmd, argv[i])) {
            buf_free(&cmd);
            return 0;
        }
    }

    memset(&sa, 0, sizeof(sa));
    sa.nLength = sizeof(sa);
    sa.bInheritHandle = TRUE;
    if (!CreatePipe(&out_rd, &out_wr, &sa, 65536) ||
        !SetHandleInformation(out_rd, HANDLE_FLAG_INHERIT, 0) ||
        !CreatePipe(&err_rd, &err_wr, &sa, 65536) ||
        !SetHandleInformation(err_rd, HANDLE_FLAG_INHERIT, 0)) {
        if (out_rd) CloseHandle(out_rd);
        if (out_wr) CloseHandle(out_wr);
        if (err_rd) CloseHandle(err_rd);
        if (err_wr) CloseHandle(err_wr);
        buf_free(&cmd);
        return 0;
    }

    memset(&si, 0, sizeof(si));
    memset(&pi, 0, sizeof(pi));
    si.cb = sizeof(si);
    si.dwFlags = STARTF_USESTDHANDLES;
    si.hStdInput = GetStdHandle(STD_INPUT_HANDLE);
    si.hStdOutput = out_wr;
    si.hStdError = err_wr;

    SetEnvironmentVariableA("CREXX_RXPA_CONTRACT_FIXTURE", fixture_env);
    created = CreateProcessA(argv[0], (LPSTR)cmd.data, NULL, NULL, TRUE, 0, NULL, cwd, &si, &pi);
    SetEnvironmentVariableA("CREXX_RXPA_CONTRACT_FIXTURE", NULL);
    buf_free(&cmd);

    CloseHandle(out_wr);
    CloseHandle(err_wr);

    if (!created) {
        CloseHandle(out_rd);
        CloseHandle(err_rd);
        return 0;
    }

    out_reader.handle = out_rd;
    err_reader.handle = err_rd;
    threads[0] = CreateThread(NULL, 0, win_read_pipe_thread, &out_reader, 0, NULL);
    threads[1] = CreateThread(NULL, 0, win_read_pipe_thread, &err_reader, 0, NULL);
    if (!threads[0] || !threads[1]) {
        /* A reader owns its end once started. Without both readers the
         * child could block permanently writing a full pipe. */
        if (!threads[0]) CloseHandle(out_rd);
        if (!threads[1]) CloseHandle(err_rd);
        TerminateProcess(pi.hProcess, 125);
    }
    wait_rc = WaitForSingleObject(pi.hProcess, INFINITE);
    if (wait_rc != WAIT_OBJECT_0) {
        TerminateProcess(pi.hProcess, 125);
        WaitForSingleObject(pi.hProcess, INFINITE);
    }
    for (i = 0; i < 2; ++i) {
        if (!threads[i]) continue;
        /* A live reader still refers to this stack frame. */
        if (WaitForSingleObject(threads[i], INFINITE) != WAIT_OBJECT_0) exit(1);
        CloseHandle(threads[i]);
    }
    got_exit_code = GetExitCodeProcess(pi.hProcess, &code);
    CloseHandle(pi.hThread);
    CloseHandle(pi.hProcess);

    if (!out_reader.ok || !err_reader.ok || wait_rc != WAIT_OBJECT_0 || !got_exit_code) {
        buf_free(&out_reader.buf);
        buf_free(&err_reader.buf);
        return 0;
    }
    res->exit_code = (int)code;
    res->out = out_reader.buf;
    res->err = err_reader.buf;
    return 1;
}

static void clear_fixture_env(void) {
    SetEnvironmentVariableA("CREXX_RXPA_CONTRACT_FIXTURE", NULL);
}

#else /* POSIX */

static char *resolve_abs_path(const char *p) {
    char *resolved = realpath(p, NULL);
    return resolved ? resolved : xstrdup(p);
}

static int path_exists(const char *p) {
    struct stat st;
    return stat(p, &st) == 0;
}

static int path_is_dir(const char *p) {
    struct stat st;
    return stat(p, &st) == 0 && S_ISDIR(st.st_mode);
}

static int make_dir(const char *p) {
    return mkdir(p, 0700) == 0;
}

static int remove_file(const char *p) {
    return unlink(p) == 0;
}

static char *create_temp_work_dir(void) {
    const char *base = getenv("TMPDIR");
    char *tmpl;
    if (!base || !*base) base = "/tmp";
    tmpl = path_join(base, "rxpa-contract-XXXXXX");
    if (!tmpl) return NULL;
    if (!mkdtemp(tmpl)) {
        free(tmpl);
        return NULL;
    }
    return tmpl;
}

static int remove_tree(const char *p) {
    struct stat st;
    if (lstat(p, &st) != 0) return errno == ENOENT;
    if (S_ISDIR(st.st_mode)) {
        DIR *d = opendir(p);
        struct dirent *ent;
        int ok = 1;
        if (!d) return 0;
        while ((ent = readdir(d)) != NULL) {
            char *child;
            if (!strcmp(ent->d_name, ".") || !strcmp(ent->d_name, "..")) continue;
            child = path_join(p, ent->d_name);
            if (!child || !remove_tree(child)) ok = 0;
            free(child);
        }
        closedir(d);
        if (rmdir(p) != 0) ok = 0;
        return ok;
    }
    return unlink(p) == 0;
}

static int list_dir_sorted(const char *dir, char ***out_items, size_t *out_count) {
    DIR *d = opendir(dir);
    struct dirent *ent;
    char **items = NULL;
    size_t count = 0, cap = 0;
    if (!d) return 0;
    while ((ent = readdir(d)) != NULL) {
        char *copy;
        if (!strcmp(ent->d_name, ".") || !strcmp(ent->d_name, "..")) continue;
        if (count == cap) {
            size_t ncap = cap ? cap * 2 : 8;
            char **nitems = (char **)realloc(items, ncap * sizeof(*items));
            if (!nitems) {
                closedir(d);
                free_dir_list(items, count);
                return 0;
            }
            items = nitems;
            cap = ncap;
        }
        copy = xstrdup(ent->d_name);
        if (!copy) {
            closedir(d);
            free_dir_list(items, count);
            return 0;
        }
        items[count++] = copy;
    }
    closedir(d);
    if (count > 1) qsort(items, count, sizeof(*items), cmp_cstr_ptr);
    *out_items = items;
    *out_count = count;
    return 1;
}

static int spawn_capture(const char *const *argv, const char *cwd,
                         const char *fixture_env, proc_result *res) {
    int out_pipe[2] = {-1, -1}, err_pipe[2] = {-1, -1};
    char **child_argv = NULL;
    size_t argc = 0, i;
    pid_t pid;
    struct pollfd pfds[2];
    int open_pipes = 2, status = 0, io_ok = 1;

    memset(res, 0, sizeof(*res));
    if (!buf_init(&res->out) || !buf_init(&res->err)) {
        buf_free(&res->out);
        buf_free(&res->err);
        return 0;
    }

    while (argv[argc]) ++argc;
    child_argv = (char **)calloc(argc + 1, sizeof(*child_argv));
    if (!child_argv) {
        buf_free(&res->out);
        buf_free(&res->err);
        return 0;
    }
    for (i = 0; i < argc; ++i) {
        child_argv[i] = xstrdup(argv[i]);
        if (!child_argv[i]) {
            free_dir_list(child_argv, i);
            buf_free(&res->out);
            buf_free(&res->err);
            return 0;
        }
    }

    if (pipe(out_pipe) != 0 || pipe(err_pipe) != 0) {
        if (out_pipe[0] >= 0) { close(out_pipe[0]); close(out_pipe[1]); }
        if (err_pipe[0] >= 0) { close(err_pipe[0]); close(err_pipe[1]); }
        free_dir_list(child_argv, argc);
        buf_free(&res->out);
        buf_free(&res->err);
        return 0;
    }

    fflush(NULL);
    pid = fork();
    if (pid < 0) {
        close(out_pipe[0]); close(out_pipe[1]);
        close(err_pipe[0]); close(err_pipe[1]);
        free_dir_list(child_argv, argc);
        buf_free(&res->out);
        buf_free(&res->err);
        return 0;
    }
    if (pid == 0) {
        while (dup2(out_pipe[1], STDOUT_FILENO) < 0 && errno == EINTR) {}
        while (dup2(err_pipe[1], STDERR_FILENO) < 0 && errno == EINTR) {}
        close(out_pipe[0]); close(out_pipe[1]);
        close(err_pipe[0]); close(err_pipe[1]);
        if (cwd && chdir(cwd) != 0) _exit(126);
        if (fixture_env) {
            if (setenv("CREXX_RXPA_CONTRACT_FIXTURE", fixture_env, 1) != 0) _exit(126);
        } else {
            unsetenv("CREXX_RXPA_CONTRACT_FIXTURE");
        }
        execv(child_argv[0], child_argv);
        _exit(127);
    }

    free_dir_list(child_argv, argc);
    close(out_pipe[1]);
    close(err_pipe[1]);

    pfds[0].fd = out_pipe[0];
    pfds[0].events = POLLIN;
    pfds[1].fd = err_pipe[0];
    pfds[1].events = POLLIN;

    while (open_pipes > 0) {
        int prc = poll(pfds, 2, -1);
        if (prc < 0) {
            if (errno == EINTR) continue;
            io_ok = 0;
            break;
        }
        for (i = 0; i < 2; ++i) {
            if (pfds[i].fd < 0) continue;
            if (pfds[i].revents & POLLNVAL) {
                io_ok = 0;
                pfds[i].fd = -1;
                --open_pipes;
                continue;
            }
            if (pfds[i].revents & (POLLIN | POLLHUP | POLLERR)) {
                unsigned char chunk[4096];
                ssize_t got;
                do {
                    got = read(pfds[i].fd, chunk, sizeof(chunk));
                } while (got < 0 && errno == EINTR);
                if (got > 0) {
                    byte_buf *dst = (i == 0) ? &res->out : &res->err;
                    if (io_ok && !buf_append(dst, chunk, (size_t)got)) io_ok = 0;
                } else {
                    if (got < 0) io_ok = 0;
                    close(pfds[i].fd);
                    pfds[i].fd = -1;
                    --open_pipes;
                }
            }
        }
    }
    if (pfds[0].fd >= 0) close(pfds[0].fd);
    if (pfds[1].fd >= 0) close(pfds[1].fd);

    while (waitpid(pid, &status, 0) < 0) {
        if (errno != EINTR) {
            io_ok = 0;
            break;
        }
    }
    if (!io_ok) {
        buf_free(&res->out);
        buf_free(&res->err);
        return 0;
    }
    if (WIFEXITED(status)) res->exit_code = WEXITSTATUS(status);
    else if (WIFSIGNALED(status)) res->exit_code = 128 + WTERMSIG(status);
    else res->exit_code = -1;
    return 1;
}

static void clear_fixture_env(void) {
    unsetenv("CREXX_RXPA_CONTRACT_FIXTURE");
}

#endif

static void proc_result_free(proc_result *res) {
    buf_free(&res->out);
    buf_free(&res->err);
}

static void dump_command(const char *const *argv) {
    size_t i;
    for (i = 0; argv[i]; ++i)
        fprintf(stderr, "%s%s", i ? " " : "", argv[i]);
    fputc('\n', stderr);
}

static int run_expect_ok(const char *const *argv, const char *cwd,
                         const char *fixture_env, byte_buf *stdout_out) {
    proc_result res;
    if (!spawn_capture(argv, cwd, fixture_env, &res)) {
        fprintf(stderr, "FAIL: could not execute command: ");
        dump_command(argv);
        return 0;
    }
    if (res.exit_code != 0) {
        fprintf(stderr, "FAIL: command exited with %d: ", res.exit_code);
        dump_command(argv);
        fprintf(stderr, "stderr:\n%s\n", (const char *)res.err.data);
        proc_result_free(&res);
        return 0;
    }
    if (stdout_out) {
        *stdout_out = res.out;
        res.out.data = NULL;
        res.out.len = 0;
        res.out.cap = 0;
    }
    proc_result_free(&res);
    return 1;
}

static int run_expect_err(const char *const *argv, const char *cwd,
                          const char *fixture_env, const char *expected_err) {
    proc_result res;
    const char *err_text;
    int ok;
    if (!spawn_capture(argv, cwd, fixture_env, &res)) {
        fprintf(stderr, "FAIL: could not execute command: ");
        dump_command(argv);
        return 0;
    }
    err_text = (const char *)res.err.data;
    ok = (res.exit_code != 0) && (strstr(err_text, expected_err) != NULL) && (res.out.len == 0);
    if (!ok) {
        fprintf(stderr, "FAIL: expected failure containing '%s' with empty stdout\ncommand: ",
                expected_err);
        dump_command(argv);
        fprintf(stderr, "exit_code=%d stdout_len=%lu\nstdout:\n%s\nstderr:\n%s\n",
                res.exit_code, (unsigned long)res.out.len,
                (const char *)res.out.data, err_text);
    }
    proc_result_free(&res);
    return ok;
}

static int text_has_exact_line(const char *text, const char *target) {
    size_t tlen = strlen(target);
    const char *p = text;
    while (*p) {
        const char *nl = strchr(p, '\n');
        size_t len = nl ? (size_t)(nl - p) : strlen(p);
        if (len == tlen && memcmp(p, target, tlen) == 0) return 1;
        if (!nl) break;
        p = nl + 1;
    }
    return 0;
}

static int count_lines_containing(const char *text, const char *needle) {
    int count = 0;
    const char *p = text;
    size_t nlen = strlen(needle);
    while (*p) {
        const char *nl = strchr(p, '\n');
        size_t len = nl ? (size_t)(nl - p) : strlen(p);
        size_t i;
        if (len >= nlen) {
            for (i = 0; i + nlen <= len; ++i) {
                if (memcmp(p + i, needle, nlen) == 0) {
                    ++count;
                    break;
                }
            }
        }
        if (!nl) break;
        p = nl + 1;
    }
    return count;
}

/* Equivalent to len(re.findall(r" EXPOSED-PROC .*? <-- as ", dump)). */
static int count_exposed_proc_matches(const char *dump) {
    const char *p1 = " EXPOSED-PROC ";
    const char *p2 = " <-- as ";
    size_t l1 = strlen(p1), l2 = strlen(p2);
    int count = 0;
    const char *line = dump;
    while (*line) {
        const char *nl = strchr(line, '\n');
        const char *end = nl ? nl : line + strlen(line);
        const char *cur = line;
        while (cur < end) {
            const char *m1 = NULL, *m2 = NULL, *s;
            for (s = cur; s + l1 <= end; ++s) {
                if (memcmp(s, p1, l1) == 0) { m1 = s; break; }
            }
            if (!m1) break;
            for (s = m1 + l1; s + l2 <= end; ++s) {
                if (memcmp(s, p2, l2) == 0) { m2 = s; break; }
            }
            if (!m2) break;
            ++count;
            cur = m2 + l2;
        }
        if (!nl) break;
        line = nl + 1;
    }
    return count;
}

static int is_word_char(unsigned char c) {
    return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
           (c >= '0' && c <= '9') || c == '_';
}

/* Equivalent to len(re.findall(r" META-PROVIDER @\w+ flags=1 ", dump)). */
static int count_meta_provider_matches(const char *dump) {
    const char *p1 = " META-PROVIDER @";
    const char *p2 = " flags=1 ";
    size_t l1 = strlen(p1), l2 = strlen(p2);
    int count = 0;
    const char *line = dump;
    while (*line) {
        const char *nl = strchr(line, '\n');
        const char *end = nl ? nl : line + strlen(line);
        const char *cur = line;
        while (cur + l1 < end) {
            const char *m1 = NULL, *s, *w;
            for (s = cur; s + l1 <= end; ++s) {
                if (memcmp(s, p1, l1) == 0) { m1 = s; break; }
            }
            if (!m1) break;
            w = m1 + l1;
            while (w < end && is_word_char((unsigned char)*w)) ++w;
            if (w > m1 + l1 && (size_t)(end - w) >= l2 && memcmp(w, p2, l2) == 0) {
                ++count;
                cur = w + l2;
            } else {
                cur = m1 + 1;
            }
        }
        if (!nl) break;
        line = nl + 1;
    }
    return count;
}

static int verify_contract_image(const char *image_path, int expected_procs) {
    module_file *module = NULL;
    rxbin_reader reader;
    int next, count = 0, ok;
    FILE *input = fopen(image_path, "rb");
    if (!input) {
        fprintf(stderr, "Invalid host declaration records: cannot open %s\n", image_path);
        return 0;
    }
    rxbin_reader_init_file(&reader, input);
    ok = rxbin_reader_next_module(&reader, &module) == 0 && module != NULL;
    if (ok) {
        ok = !module->header.globals && !module->header.instruction_size &&
             module->header.proc_head == -1;
        for (next = module->header.expose_head; ok && next != -1; ++count) {
            expose_proc_constant *e = (expose_proc_constant *)(void *)(module->constant + next);
            proc_constant *p;
            if (e->base.type != EXPOSE_PROC_CONST || !e->imported ||
                e->procedure >= module->header.constant_size) {
                ok = 0;
                break;
            }
            p = (proc_constant *)(void *)(module->constant + e->procedure);
            ok = p->base.type == PROC_CONST && p->exposed == (size_t)next &&
                 p->start == SIZE_MAX && p->locals == 0 && !strcmp(e->index, p->name);
            next = e->next;
        }
        ok = ok && count == expected_procs;
    }
    if (module) free_module(module);
    rxbin_reader_close(&reader);
    fclose(input);
    if (!ok) fprintf(stderr, "Invalid host declaration records in %s\n", image_path);
    return ok;
}

#define ASSERT_TRUE(cond) do { \
    if (!(cond)) { \
        fprintf(stderr, "FAIL: %s:%d: %s\n", __FILE__, __LINE__, #cond); \
        goto cleanup; \
    } \
} while (0)

static int check_pair(const char *tool, const char *das, const char *work,
                      const char *plugin, const char *table, int expected_count,
                      const char *name, const char *result_type, const char *args,
                      const char *const *headers, size_t header_count,
                      const char *const *extra_dump, size_t extra_dump_count,
                      byte_buf *out_rxas, byte_buf *out_rxbin) {
    int ok = 0;
    char *provider = NULL, *plugin_dir = NULL, *table_dir = NULL;
    char *contracts_dir = NULL, *table_contracts_dir = NULL;
    char *sidecar_name = NULL, *sidecar = NULL, *table_sidecar = NULL;
    char *adjacent_rxbin = NULL, *image = NULL, *table_out = NULL;
    char *stage_dir = NULL, *stage_contracts = NULL, *staged_plugin = NULL;
    char *staged_contract = NULL, *staged_adjacent = NULL;
    char *line_expose = NULL, *line_meta = NULL, *line_prov = NULL;
    char *d_mod = NULL, *d_proc = NULL, *d_eproc = NULL, *d_mfunc = NULL, *d_mprov = NULL;
    byte_buf plugin_text = {0}, table_text = {0}, data = {0}, table_data = {0};
    byte_buf image_data = {0}, dump_buf = {0};
    const char *text, *dump;
    size_t i;

    provider = path_stem(plugin);
    ASSERT_TRUE(provider != NULL);

    {
        const char *cmd_p[] = {tool, "--rxas", plugin, NULL};
        const char *cmd_t[] = {tool, "--rxas", table, NULL};
        ASSERT_TRUE(run_expect_ok(cmd_p, NULL, NULL, &plugin_text));
        ASSERT_TRUE(run_expect_ok(cmd_t, NULL, NULL, &table_text));
    }
    normalize_newlines_inplace(&plugin_text);
    normalize_newlines_inplace(&table_text);
    text = (const char *)plugin_text.data;

    ASSERT_TRUE(plugin_text.len > 0);
    ASSERT_TRUE(strncmp(text, "/* RXAS 1.0 */\n.globals=0\n", 26) == 0);
    ASSERT_TRUE(plugin_text.len == table_text.len &&
                memcmp(plugin_text.data, table_text.data, plugin_text.len) == 0);
    ASSERT_TRUE(count_lines_containing(text, " .expose=") == expected_count);

    line_expose = xasprintf("%s() .expose=%s", name, name);
    line_meta = xasprintf(".meta \"%s\"=\"b\" \"%s\" %s() \"%s\"", name, result_type, name, args);
    line_prov = xasprintf(".meta \"%s\"=\".provider\" \"%s\"", name, provider);
    ASSERT_TRUE(line_expose && line_meta && line_prov);
    ASSERT_TRUE(text_has_exact_line(text, line_expose));
    ASSERT_TRUE(text_has_exact_line(text, line_meta));
    ASSERT_TRUE(text_has_exact_line(text, line_prov));
    for (i = 0; i < header_count; ++i)
        ASSERT_TRUE(text_has_exact_line(text, headers[i]));

    plugin_dir = path_dirname(plugin);
    table_dir = path_dirname(table);
    ASSERT_TRUE(plugin_dir && table_dir);
    contracts_dir = path_join(plugin_dir, "contracts");
    table_contracts_dir = path_join(table_dir, "contracts");
    sidecar_name = xasprintf("%s.rxbin", provider);
    ASSERT_TRUE(contracts_dir && table_contracts_dir && sidecar_name);
    sidecar = path_join(contracts_dir, sidecar_name);
    table_sidecar = path_join(table_contracts_dir, sidecar_name);
    adjacent_rxbin = path_with_suffix(plugin, ".rxbin");
    ASSERT_TRUE(sidecar && table_sidecar && adjacent_rxbin);

    ASSERT_TRUE(!path_exists(adjacent_rxbin));
    ASSERT_TRUE(read_file_bytes(sidecar, &data));
    ASSERT_TRUE(data.len >= 8 && memcmp(data.data, "cReXx008", 8) == 0);
    ASSERT_TRUE(read_file_bytes(table_sidecar, &table_data));
    ASSERT_TRUE(data.len == table_data.len &&
                memcmp(data.data, table_data.data, data.len) == 0);

    /* Fresh export from host DECL_ONLY table plugin matches byte-for-byte. */
    table_out = path_join(work, "table-check.rxbin");
    ASSERT_TRUE(table_out != NULL);
    {
        const char *cmd_tbl[] = {tool, "--rxbin", "--provider", provider, table, "-o", table_out, NULL};
        byte_buf fresh_tbl = {0};
        ASSERT_TRUE(run_expect_ok(cmd_tbl, NULL, NULL, NULL));
        ASSERT_TRUE(read_file_bytes(table_out, &fresh_tbl));
        ASSERT_TRUE(data.len == fresh_tbl.len &&
                    memcmp(data.data, fresh_tbl.data, data.len) == 0);
        buf_free(&fresh_tbl);
        ASSERT_TRUE(remove_file(table_out));
    }

    /* Staged copy exporting to stage/contracts/<provider>.rxbin never creates stage/<provider>.rxbin. */
    stage_dir = path_join(work, "stage");
    ASSERT_TRUE(stage_dir && make_dir(stage_dir));
    stage_contracts = path_join(stage_dir, "contracts");
    ASSERT_TRUE(stage_contracts && make_dir(stage_contracts));
    staged_plugin = path_join(stage_dir, path_filename(plugin));
    staged_contract = path_join(stage_contracts, sidecar_name);
    staged_adjacent = path_join(stage_dir, sidecar_name);
    ASSERT_TRUE(staged_plugin && staged_contract && staged_adjacent);
    ASSERT_TRUE(copy_file_bytes(plugin, staged_plugin));
    {
        const char *cmd_stage[] = {tool, "--rxbin", staged_plugin, "-o", staged_contract, NULL};
        byte_buf staged_bytes = {0};
        ASSERT_TRUE(run_expect_ok(cmd_stage, NULL, NULL, NULL));
        ASSERT_TRUE(path_exists(staged_contract));
        ASSERT_TRUE(!path_exists(staged_adjacent));
        ASSERT_TRUE(read_file_bytes(staged_contract, &staged_bytes));
        ASSERT_TRUE(data.len == staged_bytes.len &&
                    memcmp(data.data, staged_bytes.data, data.len) == 0);
        buf_free(&staged_bytes);
    }
    ASSERT_TRUE(remove_tree(stage_dir));

    /* Atomic replacement of pre-existing output file is byte-exact. */
    image = path_join(work, sidecar_name);
    ASSERT_TRUE(image != NULL);
    ASSERT_TRUE(write_file_bytes(image, "previous contract", 17));
    {
        const char *cmd_bin[] = {tool, "--rxbin", plugin, "-o", image, NULL};
        ASSERT_TRUE(run_expect_ok(cmd_bin, NULL, NULL, NULL));
    }
    ASSERT_TRUE(read_file_bytes(image, &image_data));
    ASSERT_TRUE(data.len == image_data.len &&
                memcmp(data.data, image_data.data, data.len) == 0);
    ASSERT_TRUE(verify_contract_image(image, expected_count));

    {
        const char *cmd_das[] = {das, "-p", image, NULL};
        ASSERT_TRUE(run_expect_ok(cmd_das, NULL, NULL, &dump_buf));
    }
    normalize_newlines_inplace(&dump_buf);
    dump = (const char *)dump_buf.data;

    d_mod = xasprintf("* MODULE - %s\n", provider);
    d_proc = xasprintf("PROC %s() exposed from external <-- %s\n", name, name);
    d_eproc = xasprintf("EXPOSED-PROC %s() <-- as %s\n", name, name);
    d_mfunc = xasprintf("META-FUNC @0x000000 \"%s\" \"b\" \"%s\" %s() \"%s\"",
                        name, result_type, name, args);
    d_mprov = xasprintf("META-PROVIDER @0x000000 flags=1 \"%s\" \"%s\"", name, provider);
    ASSERT_TRUE(d_mod && d_proc && d_eproc && d_mfunc && d_mprov);

    ASSERT_TRUE(strstr(dump, d_mod) != NULL);
    ASSERT_TRUE(strstr(dump, "* CODE SEGMENT - Size 0x0\n") != NULL);
    ASSERT_TRUE(strstr(dump, ".globals=0\n") != NULL);
    ASSERT_TRUE(count_exposed_proc_matches(dump) == expected_count);
    ASSERT_TRUE(count_meta_provider_matches(dump) == expected_count);
    ASSERT_TRUE(strstr(dump, d_proc) != NULL);
    ASSERT_TRUE(strstr(dump, d_eproc) != NULL);
    ASSERT_TRUE(strstr(dump, d_mfunc) != NULL);
    ASSERT_TRUE(strstr(dump, d_mprov) != NULL);
    for (i = 0; i < extra_dump_count; ++i)
        ASSERT_TRUE(strstr(dump, extra_dump[i]) != NULL);

    if (out_rxas) {
        *out_rxas = plugin_text;
        plugin_text.data = NULL;
        plugin_text.len = 0;
        plugin_text.cap = 0;
    }
    if (out_rxbin) {
        *out_rxbin = data;
        data.data = NULL;
        data.len = 0;
        data.cap = 0;
    }
    ok = 1;

cleanup:
    buf_free(&plugin_text);
    buf_free(&table_text);
    buf_free(&data);
    buf_free(&table_data);
    buf_free(&image_data);
    buf_free(&dump_buf);
    free(provider);
    free(plugin_dir);
    free(table_dir);
    free(contracts_dir);
    free(table_contracts_dir);
    free(sidecar_name);
    free(sidecar);
    free(table_sidecar);
    free(adjacent_rxbin);
    free(image);
    free(table_out);
    free(stage_dir);
    free(stage_contracts);
    free(staged_plugin);
    free(staged_contract);
    free(staged_adjacent);
    free(line_expose);
    free(line_meta);
    free(line_prov);
    free(d_mod);
    free(d_proc);
    free(d_eproc);
    free(d_mfunc);
    free(d_mprov);
    return ok;
}

static int run_export_suite(const char *tool_arg, const char *das_arg,
                            const char *fs, const char *fs_table,
                            const char *objects, const char *objects_table,
                            const char *probe, const char *no_init) {
    static const char *const fs_headers[] = {
        ".meta \"rxfs.source\"=\"b\" \".unknown\" .class",
        ".meta \"rxfs.fileguard\"=\"method\" \"held\" \".int\" \"\" .member"
    };
    static const char *const fs_extra_dump[] = {
        "META-CLASS @0x000000 \"rxfs.source\" \"b\" \".unknown\""
    };
    static const char *const obj_headers[] = {
        ".meta \"rxpa_objects.box\"=\"rxpa_objects.counter\" .implements",
        ".meta \"rxpa_objects.counter\"=\"final method\" \"doubled\" \".int\" \"\" .member",
        ".meta \"rxpa_objects.counter\"=\"b\" \".unknown\" .interface"
    };
    static const char *const obj_extra_dump[] = {
        "META-CLASS @0x000000 \"rxpa_objects.box\" \"b\" \".unknown\"",
        "META-IMPLEMENTS @0x000000 \"rxpa_objects.box\" \"rxpa_objects.counter\"",
        "META-INTERFACE @0x000000 \"rxpa_objects.counter\" \"b\" \".unknown\"",
        "META-MEMBER @0x000000 \"rxpa_objects.box\" \"method\" \"exchange\" \".void\" \"expose amount=.int\""
    };
    static const struct {
        const char *fixture;
        const char *diagnostic;
    } invalid_cases[] = {
        {"header", "invalid class header"},
        {"header_type", "invalid metadata type"},
        {"implements", "invalid class header"},
        {"return", "return at offset"},
        {"args", "arguments at offset"},
        {"member", "arguments at offset"},
        {"kind", "unsupported member kind"},
        {"slot", "invalid slot"},
        {"type", "void attribute"}
    };

    int ok = 0;
    char *tool = NULL, *das = NULL, *work = NULL;
    char *objects_stem = NULL, *probe_stem = NULL;
    char *renamed_path = NULL, *renamed_bin = NULL;
    char *generated_rxas = NULL, *generated_rxbin = NULL, *bad_rxbin = NULL;
    char *probe_dir = NULL, *probe_contracts = NULL, *probe_sidecar_name = NULL, *probe_sidecar = NULL;
    char *missing_plugin = NULL, *missing_dir = NULL, *missing_out = NULL, *occupied = NULL;
    byte_buf fs_rxas = {0}, fs_bytes = {0}, obj_rxas = {0}, obj_bytes = {0};
    byte_buf override_text = {0}, probe_dump = {0}, override_dump = {0};
    char **before_items = NULL, **after_items = NULL;
    size_t before_count = 0, after_count = 0, i;

    clear_fixture_env();
    tool = resolve_abs_path(tool_arg);
    das = resolve_abs_path(das_arg);
    work = create_temp_work_dir();
    ASSERT_TRUE(tool && das && work);

    /* 1. Pair checks for fs (28 procs) and _rxpa_objects (17 procs). */
    ASSERT_TRUE(check_pair(tool, das, work, fs, fs_table, 28,
                           "rxfs.source.\xC2\xA7" "factory", ".rxfs..source",
                           "path=.string,bytebudget=.int",
                           fs_headers, sizeof(fs_headers) / sizeof(fs_headers[0]),
                           fs_extra_dump, sizeof(fs_extra_dump) / sizeof(fs_extra_dump[0]),
                           &fs_rxas, &fs_bytes));
    ASSERT_TRUE(check_pair(tool, das, work, objects, objects_table, 17,
                           "rxpa_objects.counter.doubled", ".int", "",
                           obj_headers, sizeof(obj_headers) / sizeof(obj_headers[0]),
                           obj_extra_dump, sizeof(obj_extra_dump) / sizeof(obj_extra_dump[0]),
                           &obj_rxas, &obj_bytes));

    /* 2. Query precedence survives renaming; table-only module falls back to filename. */
    objects_stem = path_stem(objects);
    probe_stem = path_stem(probe);
    renamed_path = path_join(work, "renamed.rxplugin");
    renamed_bin = path_join(work, "renamed-out.rxbin");
    ASSERT_TRUE(objects_stem && probe_stem && renamed_path && renamed_bin);

    {
        struct {
            const char *src;
            const char *expected_provider;
            const byte_buf *expected_rxas;
            const byte_buf *expected_rxbin;
        } rename_cases[4];
        rename_cases[0].src = objects;
        rename_cases[0].expected_provider = objects_stem;
        rename_cases[0].expected_rxas = &obj_rxas;
        rename_cases[0].expected_rxbin = &obj_bytes;

        rename_cases[1].src = probe;
        rename_cases[1].expected_provider = probe_stem;
        rename_cases[1].expected_rxas = NULL;
        rename_cases[1].expected_rxbin = NULL;

        rename_cases[2].src = fs_table;
        rename_cases[2].expected_provider = "renamed";
        rename_cases[2].expected_rxas = NULL;
        rename_cases[2].expected_rxbin = NULL;

        rename_cases[3].src = fs;
        rename_cases[3].expected_provider = "rxfs";
        rename_cases[3].expected_rxas = &fs_rxas;
        rename_cases[3].expected_rxbin = &fs_bytes;

        for (i = 0; i < 4; ++i) {
            const char *cmd_rxas[] = {tool, "--rxas", "renamed.rxplugin", NULL};
            const char *cmd_rxbin[] = {tool, "--rxbin", "renamed.rxplugin", "-o", renamed_bin, NULL};
            byte_buf out_text = {0}, out_bin = {0};
            char *needle = xasprintf("=\".provider\" \"%s\"", rename_cases[i].expected_provider);
            ASSERT_TRUE(needle != NULL);
            ASSERT_TRUE(copy_file_bytes(rename_cases[i].src, renamed_path));
            ASSERT_TRUE(run_expect_ok(cmd_rxas, work, NULL, &out_text));
            normalize_newlines_inplace(&out_text);
            ASSERT_TRUE(strstr((const char *)out_text.data, needle) != NULL);
            if (strcmp(rename_cases[i].expected_provider, "renamed") != 0)
                ASSERT_TRUE(strstr((const char *)out_text.data, "=\".provider\" \"renamed\"") == NULL);
            if (rename_cases[i].expected_rxas) {
                ASSERT_TRUE(out_text.len == rename_cases[i].expected_rxas->len &&
                            memcmp(out_text.data, rename_cases[i].expected_rxas->data, out_text.len) == 0);
            }
            if (rename_cases[i].expected_rxbin) {
                ASSERT_TRUE(run_expect_ok(cmd_rxbin, work, NULL, NULL));
                ASSERT_TRUE(read_file_bytes(renamed_bin, &out_bin));
                ASSERT_TRUE(out_bin.len == rename_cases[i].expected_rxbin->len &&
                            memcmp(out_bin.data, rename_cases[i].expected_rxbin->data, out_bin.len) == 0);
                buf_free(&out_bin);
                ASSERT_TRUE(remove_file(renamed_bin));
            }
            free(needle);
            buf_free(&out_text);
            ASSERT_TRUE(remove_file(renamed_path));
        }
    }

    /* 3. --provider override on probe (--rxas and --rxbin) + probe sidecar META-ATTR check. */
    generated_rxas = path_join(work, "override.rxas");
    generated_rxbin = path_join(work, "override.rxbin");
    ASSERT_TRUE(generated_rxas && generated_rxbin);
    {
        const char *cmd_ovr_as[] = {
            tool, "--rxas", "--provider", "alternate.provider-1", probe, "-o", generated_rxas, NULL
        };
        const char *cmd_ovr_bin[] = {
            tool, "--rxbin", "--provider", "alternate.provider-1", probe, "-o", generated_rxbin, NULL
        };
        const char *cmd_ovr_das[] = {das, "-p", generated_rxbin, NULL};
        ASSERT_TRUE(run_expect_ok(cmd_ovr_as, NULL, NULL, NULL));
        ASSERT_TRUE(read_file_bytes(generated_rxas, &override_text));
        ASSERT_TRUE(strstr((const char *)override_text.data,
                           ".meta \"probe.box.field\"=\"b\" \".int\" .attr 1") != NULL);
        ASSERT_TRUE(strstr((const char *)override_text.data,
                           ".meta \"probe.first\"=\"b\" \".int\" probe.first() \"\"") != NULL);
        ASSERT_TRUE(strstr((const char *)override_text.data,
                           ".meta \"probe.first\"=\".provider\" \"alternate.provider-1\"") != NULL);
        ASSERT_TRUE(strstr((const char *)override_text.data,
                           "probe.default() \"value=\\\"a\\\\b\\\"\"") != NULL);

        ASSERT_TRUE(run_expect_ok(cmd_ovr_bin, NULL, NULL, NULL));
        ASSERT_TRUE(verify_contract_image(generated_rxbin, 2));
        ASSERT_TRUE(run_expect_ok(cmd_ovr_das, NULL, NULL, &override_dump));
        normalize_newlines_inplace(&override_dump);
        ASSERT_TRUE(strstr((const char *)override_dump.data,
                           "* MODULE - alternate.provider-1\n") != NULL);
        ASSERT_TRUE(strstr((const char *)override_dump.data,
                           "META-PROVIDER @0x000000 flags=1 \"probe.first\" \"alternate.provider-1\"") != NULL);
        ASSERT_TRUE(strstr((const char *)override_dump.data,
                           "META-ATTR @0x000000 \"probe.box.field\" \"b\" \".int\" 1") != NULL);
    }

    probe_dir = path_dirname(probe);
    ASSERT_TRUE(probe_dir != NULL);
    probe_contracts = path_join(probe_dir, "contracts");
    probe_sidecar_name = xasprintf("%s.rxbin", probe_stem);
    ASSERT_TRUE(probe_contracts && probe_sidecar_name);
    probe_sidecar = path_join(probe_contracts, probe_sidecar_name);
    ASSERT_TRUE(probe_sidecar != NULL);
    {
        const char *cmd_pdas[] = {das, "-p", probe_sidecar, NULL};
        ASSERT_TRUE(run_expect_ok(cmd_pdas, NULL, NULL, &probe_dump));
        normalize_newlines_inplace(&probe_dump);
        ASSERT_TRUE(strstr((const char *)probe_dump.data,
                           "META-ATTR @0x000000 \"probe.box.field\" \"b\" \".int\" 1") != NULL);
    }

    /* 4. All 9 CREXX_RXPA_CONTRACT_FIXTURE negative cases preserve existing output and create no bad file. */
    bad_rxbin = path_join(work, "bad.rxbin");
    ASSERT_TRUE(bad_rxbin != NULL);
    for (i = 0; i < sizeof(invalid_cases) / sizeof(invalid_cases[0]); ++i) {
        const char *modes[2] = {"--rxas", "--rxbin"};
        size_t m;
        for (m = 0; m < 2; ++m) {
            const char *cmd_keep[] = {tool, modes[m], probe, "-o", generated_rxas, NULL};
            byte_buf still = {0};
            ASSERT_TRUE(run_expect_err(cmd_keep, NULL, invalid_cases[i].fixture,
                                       invalid_cases[i].diagnostic));
            ASSERT_TRUE(read_file_bytes(generated_rxas, &still));
            ASSERT_TRUE(still.len == override_text.len &&
                        memcmp(still.data, override_text.data, still.len) == 0);
            buf_free(&still);
        }
        {
            const char *cmd_new[] = {tool, "--rxbin", probe, "-o", bad_rxbin, NULL};
            ASSERT_TRUE(run_expect_err(cmd_new, NULL, invalid_cases[i].fixture,
                                       invalid_cases[i].diagnostic));
            ASSERT_TRUE(!path_exists(bad_rxbin));
        }
    }

    /* 5. CLI usage, load/symbol/path error diagnostics, and failed replacement cleanup. */
    missing_plugin = path_join(work, "missing.rxplugin");
    missing_dir = path_join(work, "missing");
    ASSERT_TRUE(missing_plugin && missing_dir);
    missing_out = path_join(missing_dir, "file");
    ASSERT_TRUE(missing_out != NULL);

    {
        const char *c1[] = {tool, "--rxbin", fs, NULL};
        const char *c2[] = {tool, "--rxbin", "--rxas", fs, NULL};
        const char *c3[] = {tool, "--rxas", "--provider", "bad/id", fs, NULL};
        const char *c4[] = {tool, "--rxas", "--provider", "", fs, NULL};
        const char *c5[] = {tool, "--rxas", no_init, NULL};
        const char *c6[] = {tool, "--rxas", missing_plugin, NULL};
        const char *c7[] = {tool, "--rxbin", fs, "-o", missing_out, NULL};
        const char *c8[] = {tool, "--rxbin", fs, "-o", "", NULL};
        const char *c9[] = {tool, "--rxas", fs, objects, NULL};

        ASSERT_TRUE(run_expect_err(c1, NULL, NULL, "Usage"));
        ASSERT_TRUE(run_expect_err(c2, NULL, NULL, "Usage"));
        ASSERT_TRUE(run_expect_err(c3, NULL, NULL, "invalid provider ID"));
        ASSERT_TRUE(run_expect_err(c4, NULL, NULL, "invalid provider ID"));
        ASSERT_TRUE(run_expect_err(c5, NULL, NULL, "no _initfuncs"));
        ASSERT_TRUE(run_expect_err(c6, NULL, NULL, "cannot load"));
        ASSERT_TRUE(run_expect_err(c7, NULL, NULL, "rxpa-contract:"));
        ASSERT_TRUE(run_expect_err(c8, work, NULL, "rxpa-contract:"));
        ASSERT_TRUE(run_expect_err(c9, NULL, NULL, "Usage"));
    }

    occupied = path_join(work, "occupied");
    ASSERT_TRUE(occupied && make_dir(occupied));
    ASSERT_TRUE(list_dir_sorted(work, &before_items, &before_count));
    {
        const char *c_occ[] = {tool, "--rxbin", fs, "-o", occupied, NULL};
        ASSERT_TRUE(run_expect_err(c_occ, NULL, NULL, "cannot write"));
    }
    ASSERT_TRUE(path_is_dir(occupied));
    ASSERT_TRUE(list_dir_sorted(work, &after_items, &after_count));
    ASSERT_TRUE(dir_lists_equal(before_items, before_count, after_items, after_count));

    ASSERT_TRUE(remove_tree(work));
    ASSERT_TRUE(!path_exists(work));
    ok = 1;

cleanup:
    free_dir_list(before_items, before_count);
    free_dir_list(after_items, after_count);
    buf_free(&fs_rxas);
    buf_free(&fs_bytes);
    buf_free(&obj_rxas);
    buf_free(&obj_bytes);
    buf_free(&override_text);
    buf_free(&probe_dump);
    buf_free(&override_dump);
    free(tool);
    free(das);
    free(work);
    free(objects_stem);
    free(probe_stem);
    free(renamed_path);
    free(renamed_bin);
    free(generated_rxas);
    free(generated_rxbin);
    free(bad_rxbin);
    free(probe_dir);
    free(probe_contracts);
    free(probe_sidecar_name);
    free(probe_sidecar);
    free(missing_plugin);
    free(missing_dir);
    free(missing_out);
    free(occupied);
    return ok;
}

int main(int argc, char **argv) {
    if (argc == 3) return verify_contract_image(argv[1], atoi(argv[2])) ? 0 : 1;
    if (argc != 9) {
        fprintf(stderr,
                "Usage: %s RXPA_CONTRACT RXDAS FS FS_TABLE OBJECTS OBJECTS_TABLE PROBE NO_INIT\n",
                argv[0]);
        return 1;
    }
    return run_export_suite(argv[1], argv[2], argv[3], argv[4],
                            argv[5], argv[6], argv[7], argv[8]) ? 0 : 1;
}

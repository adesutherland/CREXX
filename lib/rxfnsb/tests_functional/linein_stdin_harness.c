/*
 * Keep a child VM's stdin open after writing one newline-terminated answer.
 * The child must complete without waiting for another byte from stdin.
 * Only the newline-to-PASS interval tests for a blocked read. Let the
 * driver compile before its prompt and clean up after PASS in its own time.
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define LINEIN_PROMPT "READY: linein stdin prompt"
#define LINEIN_PASS "PASS: linein stdin returns after one newline"

#ifdef _WIN32
#include <windows.h>

static int run_child(const char *runner, const char *program,
                     char *output, size_t output_size,
                     unsigned long response_milliseconds) {
    SECURITY_ATTRIBUTES attributes;
    STARTUPINFOA startup;
    PROCESS_INFORMATION process;
    HANDLE stdin_read = NULL;
    HANDLE stdin_write = NULL;
    HANDLE output_read = NULL;
    HANDLE output_write = NULL;
    DWORD written = 0;
    DWORD exit_code = 1;
    DWORD wait_result;
    ULONGLONG response_deadline = 0;
    int input_sent = 0;
    HANDLE job = NULL;
    JOBOBJECT_EXTENDED_LIMIT_INFORMATION limits;
    size_t command_size;
    char *command = NULL;
    size_t used = 0;
    int result = 1;

    ZeroMemory(&attributes, sizeof(attributes));
    attributes.nLength = sizeof(attributes);
    attributes.bInheritHandle = TRUE;

    if (!CreatePipe(&stdin_read, &stdin_write, &attributes, 0) ||
            !SetHandleInformation(stdin_write, HANDLE_FLAG_INHERIT, 0) ||
            !CreatePipe(&output_read, &output_write, &attributes, 0) ||
            !SetHandleInformation(output_read, HANDLE_FLAG_INHERIT, 0)) {
        fprintf(stderr, "linein stdin harness: pipe setup failed (%lu)\n",
                GetLastError());
        goto cleanup;
    }

    command_size = strlen(runner) + strlen(program) + 8;
    command = (char *)malloc(command_size);
    if (!command) {
        fprintf(stderr, "linein stdin harness: out of memory\n");
        goto cleanup;
    }
    snprintf(command, command_size, "\"%s\" \"%s\"", runner, program);

    ZeroMemory(&startup, sizeof(startup));
    startup.cb = sizeof(startup);
    startup.dwFlags = STARTF_USESTDHANDLES;
    startup.hStdInput = stdin_read;
    startup.hStdOutput = output_write;
    startup.hStdError = output_write;
    ZeroMemory(&process, sizeof(process));

    /* Own the driver tree before it can launch any inheriting descendants. */
    job = CreateJobObjectA(NULL, NULL);
    ZeroMemory(&limits, sizeof(limits));
    limits.BasicLimitInformation.LimitFlags = JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE;
    if (!job || !SetInformationJobObject(job, JobObjectExtendedLimitInformation,
                                         &limits, sizeof(limits))) {
        fprintf(stderr, "linein stdin harness: job setup failed (%lu)\n",
                GetLastError());
        goto cleanup;
    }
    if (!CreateProcessA(runner, command, NULL, NULL, TRUE, CREATE_SUSPENDED, NULL, NULL,
                        &startup, &process)) {
        fprintf(stderr, "linein stdin harness: CreateProcess failed (%lu)\n",
                GetLastError());
        goto cleanup;
    }

    if (!AssignProcessToJobObject(job, process.hProcess) ||
            ResumeThread(process.hThread) == (DWORD)-1) {
        fprintf(stderr, "linein stdin harness: child startup failed (%lu)\n",
                GetLastError());
        goto terminate;
    }

    CloseHandle(stdin_read);
    stdin_read = NULL;
    CloseHandle(output_write);
    output_write = NULL;

    for (;;) {
        DWORD available = 0;
        DWORD count = 0;
        DWORD capacity = (DWORD)(output_size - used - 1);
        if (!PeekNamedPipe(output_read, NULL, 0, NULL, &available, NULL)) {
            if (GetLastError() == ERROR_BROKEN_PIPE && input_sent &&
                    strstr(output, LINEIN_PASS)) {
                wait_result = WaitForSingleObject(process.hProcess, INFINITE);
                break;
            }
            fprintf(stderr, "linein stdin harness: output closed before %s (%lu)\n",
                    input_sent ? "PASS" : "prompt", GetLastError());
            goto terminate;
        }
        if (available > capacity) {
            fprintf(stderr, "linein stdin harness: output buffer exhausted\n");
            goto terminate;
        }
        if (available > 0 &&
                (!ReadFile(output_read, output + used, available,
                           &count, NULL) || count == 0)) {
            fprintf(stderr, "linein stdin harness: pipe read failed (%lu)\n",
                    GetLastError());
            goto terminate;
        }
        used += count;
        output[used] = '\0';
        if (!input_sent && strstr(output, LINEIN_PASS)) {
            fprintf(stderr, "linein stdin harness: PASS before input\n");
            goto terminate;
        }
        if (!input_sent && strstr(output, LINEIN_PROMPT)) {
            if (!WriteFile(stdin_write, "Ada\n", 4, &written, NULL) || written != 4) {
                fprintf(stderr, "linein stdin harness: input write failed (%lu)\n",
                        GetLastError());
                goto terminate;
            }
            input_sent = 1;
            response_deadline = GetTickCount64() + response_milliseconds;
        }
        if (input_sent && !strstr(output, LINEIN_PASS) &&
                GetTickCount64() >= response_deadline) {
            fprintf(stderr, "linein stdin harness: child waited for input after newline\n");
            goto terminate;
        }
        wait_result = WaitForSingleObject(process.hProcess, 10);
        if (wait_result != WAIT_TIMEOUT) break;
    }

    if (wait_result != WAIT_OBJECT_0 ||
            !GetExitCodeProcess(process.hProcess, &exit_code)) {
        fprintf(stderr, "linein stdin harness: child wait failed (%lu)\n",
                GetLastError());
        goto terminate;
    }

    /* No descendant may hold the pipe open while we drain the final output. */
    CloseHandle(job);
    job = NULL;
    while (used + 1 < output_size) {
        DWORD count = 0;
        DWORD capacity = (DWORD)(output_size - used - 1);
        if (!ReadFile(output_read, output + used, capacity, &count, NULL) ||
                count == 0) {
            break;
        }
        used += count;
    }
    output[used] = '\0';
    if (!input_sent) {
        fprintf(stderr, "linein stdin harness: child exited before its prompt was visible\n");
    } else if (exit_code != 0) {
        fprintf(stderr, "linein stdin harness: child exited with code %lu\n", exit_code);
    } else {
        result = 0;
    }
    goto process_cleanup;

terminate:
    TerminateProcess(process.hProcess, 1);
    WaitForSingleObject(process.hProcess, INFINITE);

process_cleanup:
    CloseHandle(process.hThread);
    CloseHandle(process.hProcess);

cleanup:
    if (job) CloseHandle(job);
    if (stdin_read) CloseHandle(stdin_read);
    if (stdin_write) CloseHandle(stdin_write);
    if (output_read) CloseHandle(output_read);
    if (output_write) CloseHandle(output_write);
    free(command);
    return result;
}

#else

#include <errno.h>
#include <fcntl.h>
#include <signal.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

static double monotonic_seconds(void) {
    struct timespec now;
    if (clock_gettime(CLOCK_MONOTONIC, &now) != 0) return 0.0;
    return (double)now.tv_sec + (double)now.tv_nsec / 1000000000.0;
}

static int run_child(const char *runner, const char *program,
                     char *output, size_t output_size,
                     unsigned long response_milliseconds) {
    int stdin_pipe[2];
    int output_pipe[2];
    pid_t child;
    int status = 0;
    int input_sent = 0;
    int output_flags;
    size_t used = 0;
    double response_deadline = 0.0;
    struct timespec pause_time = {0, 10000000};

    if (pipe(stdin_pipe) != 0) {
        perror("linein stdin harness: pipe");
        return 1;
    }
    if (pipe(output_pipe) != 0) {
        close(stdin_pipe[0]);
        close(stdin_pipe[1]);
        perror("linein stdin harness: pipe");
        return 1;
    }

    child = fork();
    if (child < 0) {
        perror("linein stdin harness: fork");
        close(stdin_pipe[0]);
        close(stdin_pipe[1]);
        close(output_pipe[0]);
        close(output_pipe[1]);
        return 1;
    }

    if (child == 0) {
        /* Give this conversation its own group for failure cleanup. */
        if (setpgid(0, 0) != 0 ||
                dup2(stdin_pipe[0], STDIN_FILENO) < 0 ||
                dup2(output_pipe[1], STDOUT_FILENO) < 0 ||
                dup2(output_pipe[1], STDERR_FILENO) < 0) {
            _exit(126);
        }
        close(stdin_pipe[0]);
        close(stdin_pipe[1]);
        close(output_pipe[0]);
        close(output_pipe[1]);
        execl(runner, runner, program, (char *)NULL);
        _exit(127);
    }

    close(stdin_pipe[0]);
    close(output_pipe[1]);

    /* A child that exits immediately after its prompt can close the pipe
     * before our write. Treat EPIPE as a test failure and still reap it. */
    if (signal(SIGPIPE, SIG_IGN) == SIG_ERR) {
        perror("linein stdin harness: signal");
        goto terminate;
    }
    output_flags = fcntl(output_pipe[0], F_GETFL, 0);
    if (output_flags < 0 ||
            fcntl(output_pipe[0], F_SETFL, output_flags | O_NONBLOCK) < 0) {
        perror("linein stdin harness: pipe flags");
        goto terminate;
    }

    for (;;) {
        pid_t wait_result;
        ssize_t count = read(output_pipe[0], output + used,
                             output_size - used - 1);
        if (count > 0) {
            used += (size_t)count;
            output[used] = '\0';
            if (used + 1 == output_size) {
                fprintf(stderr, "linein stdin harness: output buffer exhausted\n");
                goto terminate;
            }
        } else if (count < 0 && errno != EAGAIN && errno != EWOULDBLOCK &&
                   errno != EINTR) {
            perror("linein stdin harness: pipe read");
            goto terminate;
        }
        if (!input_sent && strstr(output, LINEIN_PASS)) {
            fprintf(stderr, "linein stdin harness: PASS before input\n");
            goto terminate;
        }
        if (!input_sent && strstr(output, LINEIN_PROMPT)) {
            if (write(stdin_pipe[1], "Ada\n", 4) != 4) {
                perror("linein stdin harness: write");
                goto terminate;
            }
            input_sent = 1;
            response_deadline = monotonic_seconds() +
                    (double)response_milliseconds / 1000.0;
        }

        wait_result = waitpid(child, &status, WNOHANG | WUNTRACED);
        if (wait_result == child) {
            if (WIFSTOPPED(status)) {
                fprintf(stderr, "linein stdin harness: child stopped by signal %d\n",
                        WSTOPSIG(status));
                goto terminate;
            }
            /* The driver may exit first, leaving inherited descriptors
             * open. Only its private group remains ours after reaping. */
            (void)kill(-child, SIGKILL);
            break;
        }
        if (wait_result < 0 && errno != EINTR) {
            perror("linein stdin harness: waitpid");
            goto terminate;
        }
        if (count == 0 && !strstr(output, LINEIN_PASS)) {
            fprintf(stderr, "linein stdin harness: output closed before %s\n",
                    input_sent ? "PASS" : "prompt");
            goto terminate;
        }
        if (input_sent && !strstr(output, LINEIN_PASS) &&
                monotonic_seconds() >= response_deadline) {
            fprintf(stderr, "linein stdin harness: child waited for input after newline\n");
            goto terminate;
        }
        nanosleep(&pause_time, NULL);
    }

    close(stdin_pipe[1]);
    /* Keep the final drain nonblocking even if a descendant inherited stdout. */
    while (used + 1 < output_size) {
        ssize_t count = read(output_pipe[0], output + used,
                             output_size - used - 1);
        if (count > 0) {
            used += (size_t)count;
        } else if (count < 0 && errno == EINTR) {
            continue;
        } else {
            break;
        }
    }
    close(output_pipe[0]);
    output[used] = '\0';

    if (!input_sent) {
        fprintf(stderr, "linein stdin harness: child exited before its prompt was visible\n");
        return 1;
    }
    if (!WIFEXITED(status) || WEXITSTATUS(status) != 0) {
        if (WIFEXITED(status)) {
            fprintf(stderr, "linein stdin harness: child exited with code %d\n",
                    WEXITSTATUS(status));
        } else if (WIFSIGNALED(status)) {
            fprintf(stderr, "linein stdin harness: child died from signal %d\n",
                    WTERMSIG(status));
        }
        return 1;
    }
    return 0;

terminate:
    close(stdin_pipe[1]);
    close(output_pipe[0]);
    if (kill(-child, SIGKILL) < 0) (void)kill(child, SIGKILL);
    while (waitpid(child, &status, 0) == -1 && errno == EINTR) {
    }
    return 1;
}

#endif

int main(int argc, char **argv) {
    char output[4096] = {0};
    unsigned long response_milliseconds = 3000;
    int result;

    if (argc != 3 && argc != 4) {
        fprintf(stderr,
                "usage: %s <runner> <program> [response-milliseconds]\n",
                argv[0]);
        return 2;
    }
    if (argc == 4) {
        char *end = NULL;
        response_milliseconds = strtoul(argv[3], &end, 10);
        if (end == argv[3] || *end != '\0' ||
                response_milliseconds == 0 ||
                response_milliseconds > 60000) {
            fprintf(stderr,
                    "linein stdin harness: timeout must be 1..60000 ms\n");
            return 2;
        }
    }

    result = run_child(argv[1], argv[2], output, sizeof(output),
                       response_milliseconds);
    if (output[0] != '\0') fputs(output, stdout);
    if (result != 0) return result;

    if (!strstr(output, LINEIN_PASS)) {
        fprintf(stderr, "linein stdin harness: expected PASS output missing\n");
        return 1;
    }
    return 0;
}

#ifdef __linux__
#define _DEFAULT_SOURCE
#endif
#include "signal_protocol.h"
#include <errno.h>
#include <signal.h>
#include <strings.h>
#include <sys/wait.h>
#include <unistd.h>
#ifdef __APPLE__
#include <util.h>
#else
#include <pty.h>
#endif

static int signal_name_to_posix(const char *name) {
    if (strcasecmp(name, "INT") == 0) return SIGINT;
    if (strcasecmp(name, "QUIT") == 0) return SIGQUIT;
    if (strcasecmp(name, "TERM") == 0) return SIGTERM;
    return -1;
}

int main(int argc, char **argv) {
    signal_protocol test = {0};
    if (!init_protocol(&test, argc, argv)) return 2;
    int signum = signal_name_to_posix(argv[1]);
    if (signum == -1) {
        fprintf(stderr, "Unsupported signal: %s\n", argv[1]);
        return 2;
    }

    /* A terminal keeps SAY output line-buffered during the wait loop. */
    int master, slave;
    if (openpty(&master, &slave, NULL, NULL, NULL) == -1) {
        perror("openpty");
        return 1;
    }
    pid_t child = fork();
    if (child == 0) {
        close(master);
        if (dup2(slave, STDIN_FILENO) < 0 || dup2(slave, STDOUT_FILENO) < 0 ||
            dup2(slave, STDERR_FILENO) < 0) {
            perror("dup2");
            _exit(127);
        }
        if (slave > STDERR_FILENO) close(slave);
        execv(argv[4], argv + 4);
        perror("execv");
        _exit(127);
    }
    close(slave);
    if (child < 0) {
        perror("fork");
        close(master);
        return 1;
    }

    int failed = 0;
    for (;;) {
        char buffer[4096];
        ssize_t n = read(master, buffer, sizeof(buffer));
        if (n == 0) break;
        if (n < 0) {
            if (errno == EINTR) continue;
#ifdef __linux__
            if (errno == EIO) break; /* Last PTY slave closed. */
#endif
            perror("read");
            failed = 1;
            break;
        }
        int ready = accept_output(&test, buffer, (size_t)n);
        if (ready < 0) {
            failed = 1;
            break;
        }
        if (ready) {
            if (kill(child, signum) < 0) {
                perror("kill");
                failed = 1;
                break;
            }
            test.sent = 1;
        }
    }

    if (failed && kill(child, SIGKILL) < 0 && errno != ESRCH) perror("SIGKILL");
    close(master);
    int status;
    while (waitpid(child, &status, 0) < 0) {
        if (errno == EINTR) continue;
        perror("waitpid");
        return 1;
    }
    if (failed) return 1;
    if (!WIFEXITED(status)) {
        fprintf(stderr, "Signal fixture terminated abnormally (status=%d)\n", status);
        return 1;
    }
    return check_result(&test, (unsigned long)WEXITSTATUS(status));
}

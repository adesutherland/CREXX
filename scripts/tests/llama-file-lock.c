/* Hold the native manager's lock in a different process while running a
 * real competing operation. The lock lifetime is the child's lifetime. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifdef _WIN32
#include <windows.h>
#include <process.h>
#else
#include <errno.h>
#include <fcntl.h>
#include <unistd.h>
#include <sys/file.h>
#include <sys/wait.h>
#endif

int main(int argc, char **argv) {
    if (argc < 4) return 125;
#ifdef _WIN32
    DWORD sharing = !strcmp(argv[2], "read") ? FILE_SHARE_READ : 0;
    HANDLE file = CreateFileA(argv[1], GENERIC_READ, sharing, NULL, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, NULL);
    if (file == INVALID_HANDLE_VALUE) return 125;
    /* _spawnv joins arguments without quoting spaces. The fixture paths
     * contain spaces, never embedded quotes or terminal backslashes. */
    char *program = argv[3];
    for (int i = 3; i < argc; i++) {
        size_t size = strlen(argv[i]) + 3;
        char *quoted = malloc(size);
        if (!quoted) return 125;
        snprintf(quoted, size, "\"%s\"", argv[i]);
        argv[i] = quoted;
    }
    intptr_t status = _spawnv(_P_WAIT, program, (const char *const *)(argv + 3));
    CloseHandle(file);
    for (int i = 3; i < argc; i++) free(argv[i]);
    return status < 0 ? 125 : (int)status;
#else
    int fd = open(argv[1], O_RDWR);
    if (fd < 0 || flock(fd, LOCK_EX | LOCK_NB) < 0) return 125;
    pid_t child = fork();
    if (child < 0) return 125;
    if (!child) {
        close(fd);
        execv(argv[3], argv + 3);
        perror("execv");
        _exit(125);
    }
    int status;
    while (waitpid(child, &status, 0) < 0) if (errno != EINTR) return 125;
    close(fd);
    return WIFEXITED(status) ? WEXITSTATUS(status) : 125;
#endif
}

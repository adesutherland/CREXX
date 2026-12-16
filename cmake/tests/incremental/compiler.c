/* The fixture separates native build identity, driver implementation and
 * compile flags while the real installed/build-tree compiler processes Rexx. */
#include <stdio.h>
#include <string.h>
#ifdef _WIN32
#include <process.h>
#else
#include <unistd.h>
#endif

extern const char fixture_sha[];

int main(int argc, char **argv) {
    if (argc == 2 && strcmp(argv[1], "--fixture-version") == 0) {
        printf("%s/%d/%d\n", fixture_sha, FIXTURE_FLAG, 1);
        return 0;
    }
    argv[0] = REAL_COMPILER;
#ifdef _WIN32
    return (int)_spawnv(_P_WAIT, REAL_COMPILER, (const char *const *)argv);
#else
    execv(REAL_COMPILER, argv);
    perror(REAL_COMPILER);
    return 1;
#endif
}

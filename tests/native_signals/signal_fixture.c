/* Independently drive the signal harness, including errors after readiness. */
#include <stdio.h>
#include <string.h>
#ifdef _WIN32
#include <windows.h>
static volatile LONG delivered;
static BOOL WINAPI handler(DWORD event) {
    if (event != CTRL_BREAK_EVENT) return FALSE;
    InterlockedExchange(&delivered, 1);
    return TRUE;
}
#else
#include <signal.h>
#include <unistd.h>
static volatile sig_atomic_t delivered;
static void handler(int event) { delivered = (event == SIGQUIT); }
#endif

int main(int argc, char **argv) {
    if (argc != 2) return 10;
    const char *mode = argv[1];
#ifdef _WIN32
    if (!SetConsoleCtrlHandler(handler, TRUE)) return 11;
    if (!strcmp(mode, "slow")) Sleep(11000);
#else
    if (signal(SIGQUIT, handler) == SIG_ERR) return 11;
    if (!strcmp(mode, "slow")) sleep(6);
#endif
    puts("Set signals");
    if (!strcmp(mode, "early_exit")) return 1;
    if (!strcmp(mode, "premature")) {
        puts("QUIT Signal received");
        return 1;
    }
    puts("waiting for signal");
    fflush(stdout);
#ifdef _WIN32
    while (!delivered) Sleep(1);
#else
    while (!delivered) sleep(1);
#endif
    puts(!strcmp(mode, "wrong_marker") ? "TERM Signal received" : "QUIT Signal received");
    puts("Terminating with rc=1");
    if (!strcmp(mode, "trailing_error")) puts("unexpected failure");
    return !strcmp(mode, "wrong_exit") ? 47 : 1;
}

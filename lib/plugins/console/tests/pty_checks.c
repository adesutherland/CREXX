/* Drive real foreground terminal sessions. Each expected screen or process
 * exit is the rendezvous. Polling checks child liveness, never elapsed time. */
#ifdef __linux__
#define _DEFAULT_SOURCE
#endif
#include <errno.h>
#include <limits.h>
#include <poll.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <sys/wait.h>
#include <termios.h>
#include <unistd.h>
#ifdef __APPLE__
#include <util.h>
#else
#include <pty.h>
#endif

static int master = -1, slave = -1;
static pid_t child = -1;
static struct termios before;
static char output[4 * 1024 * 1024 + 1];
static size_t used, cursor;
static char source[PATH_MAX], build[PATH_MAX];
static char paths[32][PATH_MAX];
static size_t path_count;

static void cleanup(void) {
    if (child > 0) {
        if (kill(-child, SIGKILL) < 0 && errno == ESRCH) kill(child, SIGKILL);
        while (waitpid(child, NULL, 0) < 0 && errno == EINTR) {}
        child = -1;
    }
    if (master >= 0) close(master);
    if (slave >= 0) close(slave);
    master = slave = -1;
    path_count = 0;
}

static void fail(const char *reason) {
    fprintf(stderr, "PTY failed: %s\nTerminal tail:\n%s\n", reason, output + (used > 3000 ? used - 3000 : 0));
    exit(1);
}

static char *path(const char *base, const char *leaf) {
    if (path_count == sizeof paths / sizeof paths[0]) fail("too many modules");
    char *value = paths[path_count++];
    int n = snprintf(value, PATH_MAX, "%s/%s", base, leaf);
    if (n < 0 || n >= PATH_MAX) fail("path too long");
    return value;
}

static void resize(unsigned short columns, unsigned short rows) {
    struct winsize size = { rows, columns, 0, 0 };
    if (ioctl(slave, TIOCSWINSZ, &size) < 0) fail(strerror(errno));
}

static void start(char **argv, int hold) {
    used = cursor = 0;
    output[0] = 0;
    if (openpty(&master, &slave, NULL, NULL, NULL) || tcgetattr(slave, &before)) fail(strerror(errno));
    resize(80, 24);
    child = fork();
    if (child < 0) fail(strerror(errno));
    if (!child) {
        close(master);
        if (setsid() < 0 || ioctl(slave, TIOCSCTTY, 0) < 0) _exit(125);
        for (int fd = 0; fd < 3; ++fd) if (dup2(slave, fd) < 0) _exit(125);
        if (slave > 2) close(slave);
        if (chdir(source) || setenv("TERM", "xterm-256color", 1)) _exit(125);
        if (hold) {
            /* On Darwin a dead session leader invalidates the slave. Keep a
             * real shell alive to check restoration after the command exits. */
            char *shell[40] = { "/bin/sh", "-c",
                ("\"$@\"; status=$?; printf '\\nPTY_EXIT:%s\\n' \"$status\"; "
                "read -r ready; printf '\\nPTY_READ_READY\\n'; read -r release; exit \"$status\""),
                "rxconsole-pty" };
            for (size_t i = 0; argv[i]; ++i) shell[i + 4] = argv[i];
            execv(shell[0], shell);
        } else {
            signal(SIGHUP, SIG_IGN);
            execvp(argv[0], argv);
        }
        _exit(127);
    }
}

static void send_keys(const char *keys) {
    size_t remaining = strlen(keys);
    while (remaining) {
        ssize_t n = write(master, keys, remaining);
        if (n < 0 && errno == EINTR) continue;
        if (n <= 0) fail("terminal write failed");
        remaining -= (size_t)n;
        keys += n;
    }
}

static void expect(const char *event) {
    for (;;) {
        char *found = strstr(output + cursor, event);
        if (found) {
            cursor = (size_t)(found - output) + strlen(event);
            return;
        }
        char *ended = strstr(output + cursor, "PTY_EXIT:");
        if (ended && strchr(ended, '\n')) fail(event);
        struct pollfd fd = {master, POLLIN, 0};
        int ready = poll(&fd, 1, 100);
        if (ready < 0 && errno == EINTR) continue;
        if (ready < 0) fail(strerror(errno));
        if (!ready) {
            pid_t result = waitpid(child, NULL, WNOHANG);
            if (result < 0 && errno != EINTR) fail(strerror(errno));
            if (result > 0) {
                child = -1;
                fail(event);
            }
            continue;
        }
        if (used == sizeof output - 1) fail("unbounded terminal output");
        ssize_t n = read(master, output + used, sizeof output - 1 - used);
        if (n < 0 && errno == EINTR) continue;
        if (n <= 0) fail(event);
        used += (size_t)n;
        output[used] = 0;
    }
}

static void wait_success(void) {
    int status;
    /* Drain the echo of the release line before waiting. Darwin can hold a
     * session leader in exit until all queued terminal output is consumed. */
    if (master >= 0) {
        char buffer[4096];
        close(slave);
        slave = -1;
        for (;;) {
            ssize_t n = read(master, buffer, sizeof buffer);
            if (n < 0 && errno == EINTR) continue;
            if (n < 0 && errno != EIO) fail(strerror(errno));
            if (n <= 0) break;
        }
    }
    while (waitpid(child, &status, 0) < 0) if (errno != EINTR) fail(strerror(errno));
    child = -1;
    if (!WIFEXITED(status) || WEXITSTATUS(status)) fail("nonzero child status");
    cleanup();
}

static void finish(void) {
    expect("PTY_EXIT:0\r\n");
    /* One shell read clears Darwin's transient PENDIN. Compare every
     * setting and speed, without comparing implementation padding. */
    send_keys("\n");
    expect("PTY_READ_READY");
    struct termios after;
    if (tcgetattr(slave, &after) || after.c_iflag != before.c_iflag || after.c_oflag != before.c_oflag ||
        after.c_cflag != before.c_cflag || after.c_lflag != before.c_lflag ||
        cfgetispeed(&after) != cfgetispeed(&before) || cfgetospeed(&after) != cfgetospeed(&before) ||
        memcmp(after.c_cc, before.c_cc, sizeof before.c_cc)) fail("terminal modes not restored");
    if (!strstr(output, "\033[?1049l")) fail("alternate screen not restored");
    if (!strstr(output, "\033[?25h")) fail("cursor not restored");
    send_keys("\n");
    wait_success();
}

static void console_test(void) {
    for (int run = 0; run < 3; ++run) {
        char *argv[] = {path(build, "bin/rxvm"), path(build, "lib/plugins/console/console_pty.rxbin"),
                        path(build, "bin/library"), "-a", run == 1 ? "abandon" : "normal", NULL};
        start(argv, run != 2);
        expect("CONSOLE_READY");
        if (run == 2) {
            close(master);
            master = -1;
            wait_success();
            return;
        }
        resize(91, 27); expect("EVENT 4 0 0 91 27");
        send_keys("\033[<4;12;7M"); expect("EVENT 5 11 6 0 0 1 1");
        send_keys("\033[<4;12;7m"); expect("EVENT 5 11 6 0 0 1 2");
        send_keys("\033[200~q is paste\033[201~"); expect("EVENT 3 0 0 0 0 0 0 q is paste");
        send_keys("\xc3\xa9"); expect("EVENT 2 0 0 0 0 0 0 \xc3\xa9");
        send_keys("q");
        finish();
    }
}

static void ui(const char *launcher, const char *feature, const char *extra) {
    const char *shared[] = {"bin/ui_ansi", "bin/ui_dialogs", "bin/ui_terminal_view", "bin/ui_local_resources",
                            "bin/ui_scene", "bin/ui_contract", "bin/ui_catalog", "bin/ui", "bin/library", NULL};
    char *argv[20] = {path(build, "bin/rxvm"), path(build, launcher), path(build, feature)};
    size_t n = 3;
    if (extra) argv[n++] = path(build, extra);
    for (size_t i = 0; shared[i]; ++i) argv[n++] = path(build, shared[i]);
    start(argv, 1);
}

static void inspector(int gui) {
    if (gui) ui("examples/ui/text-inspector/text_inspector_gui_macro_ansi",
                "examples/ui/text-inspector/text_inspector_gui_macro", "examples/ui/text-inspector/text_inspector");
    else ui("examples/ui/text-inspector/text_inspector_ansi", "examples/ui/text-inspector/text_inspector", NULL);
    expect("Status: Ready");
    send_keys("o"); expect("Open a text file");
    resize(20, 5); expect("Resize terminal");
    resize(80, 24); expect("Open a text file");
    send_keys("\033"); expect("Open cancelled");
    send_keys("o"); expect("Open a text file");
    send_keys("\033[200~"); send_keys(path(source, "examples/ui/text-inspector/fixtures/sample.txt"));
    send_keys("\033[201~\r"); expect("Count complete");
    send_keys("c"); expect("Clear results?");
    send_keys("\033"); expect("Clear cancelled");
    send_keys("c"); expect("Clear results?");
    /* Text must not steal focus from OK. */
    send_keys("ignored\r"); expect("Status: Ready");
    send_keys("c"); expect("Clear results?");
    resize(40, 12); expect("Clear results?");
    send_keys("\033[<0;3;5M\033[<0;3;5m"); expect("Status: Ready");
    resize(80, 24); expect("[ Quit ]");
    send_keys("q"); finish();
}

static void editors(int package) {
    for (int map = 0; map < 2; ++map) {
        if (package) {
            char *argv[] = {"node", path(source, "web/ui/run-package.mjs"),
                path(source, map ? "examples/ui/app-effects/map.package.json" : "examples/ui/app-effects/graph.package.json"),
                build, "ansi", NULL};
            start(argv, 1);
        } else ui(map ? "examples/ui/scene/map_editor_ansi" : "examples/ui/scene/graph_editor_ansi",
                  "examples/ui/scene/scene_editors", NULL);
        if (!map) {
            expect("Graph objects");
            if (!package) expect("node-a");
            send_keys("c"); expect("C: 1");
            if (package) send_keys("v");
            else {
                send_keys("m"); expect("A: 10240");
                send_keys("u"); expect("A: 7680");
            }
        } else {
            expect("Map cell viewport 4x4");
            if (!package) {
                expect("+--+--+--+--+"); expect("|B |  |  |  |"); expect("|^^|__|__|^^|");
            }
            send_keys("t");
            if (!package) expect("|  |B |  |  |");
            expect("Turn: 2 Unit x: 20480");
            if (!package) {
                send_keys("z"); expect("Scale: 128");
                send_keys("p"); expect("Pan: 4096");
            }
        }
        if (package) expect("unsupported_capability");
        send_keys("q"); finish();
    }
}

int main(int argc, char **argv) {
    const char *mode = "", *variant = "opt";
    if (atexit(cleanup) || argc % 2 != 1) return 2;
    for (int i = 1; i < argc; i += 2) {
        if (!strcmp(argv[i], "--build")) { if (!realpath(argv[i+1], build)) fail(strerror(errno)); }
        else if (!strcmp(argv[i], "--source")) { if (!realpath(argv[i+1], source)) fail(strerror(errno)); }
        else if (!strcmp(argv[i], "--mode")) mode = argv[i+1];
        else if (!strcmp(argv[i], "--variant")) variant = argv[i+1];
        else return 2;
    }
    if (!*source || !*build || (strcmp(variant, "opt") && strcmp(variant, "noopt"))) return 2;
    if (!strcmp(mode, "console")) console_test();
    else if (!strcmp(mode, "host-edges")) {
        char *args[] = {path(build, "bin/rxvm"), path(build, !strcmp(variant, "opt") ?
            "lib/ui/tests_functional/ui_ansi_edges_opt.rxbin" : "lib/ui/tests_functional/ui_ansi_edges_noopt.rxbin"), NULL};
        start(args, 1); expect("PASS: ANSI shared host edges"); finish();
    } else if (!strcmp(mode, "scene")) {
        ui("examples/ui/scene/graph_ansi", "examples/ui/scene/scene_examples", NULL);
        expect("Graph objects"); expect("node-a");
        send_keys("m"); expect("A x: 10240"); send_keys("a"); expect("node-c");
        send_keys("q"); finish();
    } else if (!strcmp(mode, "process-designer")) {
        ui("examples/ui/process-designer/process_ansi", "examples/ui/process-designer/process_designer", NULL);
        expect("Process steps (select 1-4)"); send_keys("2"); expect("Step 2 of 3 (step-2)");
        send_keys("\t\t\t\t"); send_keys("Verified"); expect("> Verified");
        send_keys("\r"); send_keys("\t\t\t"); send_keys("q"); finish();
    } else if (!strcmp(mode, "app") || !strcmp(mode, "app-gui")) inspector(!strcmp(mode, "app-gui"));
    else if (!strcmp(mode, "scene-editors") || !strcmp(mode, "application-packages")) editors(!strcmp(mode, "application-packages"));
    else return 2;
    printf("PASS: real PTY %s input, resize, dialogs and restoration\n", mode);
    return 0;
}

/* cREXX License (MIT)
 * End-to-end qualification of the mobile host: the embedded showcase RXBIN
 * runs on the host's VM thread while this (UI) thread injects line input,
 * resize, touch and key events, exactly as the Android/iOS UIs do. */
#include "crexx_mobile_host.h"

#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

static int failures;

#define CHECK(cond, label) do { if (!(cond)) { failures++; \
    fprintf(stderr, "FAIL line %d: %s\n", __LINE__, label); } } while (0)

static void dump(CrexxMobileHost *h) {
    CrexxAnsiInfo info;
    char text[1024];
    int r;
    crexx_mobile_host_snapshot(h, NULL, 0, &info);
    fprintf(stderr, "---- screen %dx%d ----\n", info.cols, info.rows);
    for (r = 0; r < info.rows; ++r) {
        crexx_mobile_host_row_text(h, r, text, sizeof(text));
        fprintf(stderr, "|%s\n", text);
    }
}

static int screen_has(CrexxMobileHost *h, const char *needle) {
    CrexxAnsiInfo info;
    char text[1024];
    int r;
    crexx_mobile_host_snapshot(h, NULL, 0, &info);
    for (r = 0; r < info.rows; ++r) {
        crexx_mobile_host_row_text(h, r, text, sizeof(text));
        if (strstr(text, needle)) return 1;
    }
    return 0;
}

static void sleep_ms(int ms) {
    struct timespec ts;
    ts.tv_sec = ms / 1000;
    ts.tv_nsec = (long)(ms % 1000) * 1000000L;
    nanosleep(&ts, NULL);
}

static int wait_for(CrexxMobileHost *h, const char *needle, int timeout_ms) {
    int waited = 0;
    while (waited < timeout_ms) {
        if (screen_has(h, needle)) return 1;
        if (crexx_mobile_host_state(h) != CREXX_MOBILE_RUNNING && !screen_has(h, needle)) {
            sleep_ms(20);
            return screen_has(h, needle);
        }
        sleep_ms(10);
        waited += 10;
    }
    fprintf(stderr, "timeout waiting for [%s]\n", needle);
    dump(h);
    return 0;
}

static int wait_console(CrexxMobileHost *h, int open, int timeout_ms) {
    int waited = 0;
    while (waited < timeout_ms) {
        if (crexx_mobile_host_console_open(h) == open) return 1;
        sleep_ms(10);
        waited += 10;
    }
    return 0;
}

static volatile int notifications;
static void on_notify(void *data) { (void)data; notifications++; }

static int has_truecolor(CrexxMobileHost *h) {
    CrexxAnsiInfo info;
    CrexxAnsiCell *cells;
    long n, i;
    int found = 0;
    crexx_mobile_host_snapshot(h, NULL, 0, &info);
    cells = (CrexxAnsiCell *)malloc(sizeof(CrexxAnsiCell) * (size_t)info.cols * (size_t)info.rows);
    n = crexx_mobile_host_snapshot(h, cells, (size_t)info.cols * (size_t)info.rows, &info);
    for (i = 0; i < n; ++i) {
        /* banner frame colour 120;200;255 */
        if (cells[i].fg == 0x78C8FFFFu) { found = 1; break; }
    }
    free(cells);
    return found;
}

static void batch_run(void) {
    CrexxMobileHost *h = crexx_mobile_host_create(72, 40);
    const char *argv[] = {"--batch"};
    char error[512];
    CrexxAnsiInfo info;
    CHECK(h != NULL, "create host");
    if (!h) return;
    CHECK(crexx_mobile_demo_size() > 1000, "demo embedded");
    crexx_mobile_host_set_notify(h, on_notify, NULL);
    CHECK(crexx_mobile_host_start(h, 1, argv) == -1, "start without modules refused");
    CHECK(crexx_mobile_host_add_demo(h) == 0, "add demo");
    CHECK(crexx_mobile_host_start(h, 1, argv) == 0, "start batch");
    CHECK(crexx_mobile_host_wait(h, 30000) == CREXX_MOBILE_FINISHED, "batch finished");
    crexx_mobile_host_error(h, error, sizeof(error));
    if (error[0]) fprintf(stderr, "host error: %s\n", error);
    CHECK(crexx_mobile_host_exit_code(h) == 0, "batch rc 0");
    CHECK(screen_has(h, "ALL 13 SELF-TESTS PASSED"), "self-tests passed");
    CHECK(screen_has(h, "MOBILE_SHOWCASE_BATCH|passed=13|failed=0"), "batch marker");
    CHECK(screen_has(h, "profile : rxlean"), "rxlean profile");
    CHECK(screen_has(h, "NET_TLS"), "NET_TLS capability enabled on mobile");
    CHECK(screen_has(h, "CONCURRENCY"), "CONCURRENCY capability enabled on mobile");
    CHECK(screen_has(h, "REFLECTION"), "REFLECTION capability enabled on mobile");
    CHECK(screen_has(h, "CLOCK"), "CLOCK capability enabled on mobile");
    CHECK(screen_has(h, "absent  : none"), "zero excluded capabilities on mobile");
    CHECK(has_truecolor(h), "24-bit colour cells rendered");
    crexx_mobile_host_snapshot(h, NULL, 0, &info);
    CHECK(strcmp(info.title, "cREXX Mobile (rxlean)") == 0, "OSC title");
    CHECK(notifications > 0, "notify callback");
    if (failures) dump(h);

    /* Reset and run again in the same host (restart path). */
    CHECK(crexx_mobile_host_reset(h) == 0, "reset");
    CHECK(crexx_mobile_host_state(h) == CREXX_MOBILE_IDLE, "idle after reset");
    CHECK(crexx_mobile_host_add_demo(h) == 0 && crexx_mobile_host_start(h, 1, argv) == 0, "restart");
    CHECK(crexx_mobile_host_wait(h, 30000) == CREXX_MOBILE_FINISHED, "second run finished");
    CHECK(crexx_mobile_host_destroy(h, 1000) == 0, "destroy batch host");
}

static void bad_module(void) {
    CrexxMobileHost *h = crexx_mobile_host_create(40, 10);
    static const unsigned char stale[64] = "cReXx007";
    char error[512];
    CHECK(crexx_mobile_host_add_module(h, stale, sizeof(stale)) == 0, "add stale");
    CHECK(crexx_mobile_host_start(h, 0, NULL) == 0, "start stale");
    CHECK(crexx_mobile_host_wait(h, 10000) == CREXX_MOBILE_FAILED, "stale image fails");
    crexx_mobile_host_error(h, error, sizeof(error));
    CHECK(strstr(error, "cannot load RXBIN module 1") != NULL, "stale image error");
    CHECK(screen_has(h, "[cREXX]"), "error shown on terminal");
    CHECK(crexx_mobile_host_destroy(h, 1000) == 0, "destroy failed host");
}

static void interactive_run(void) {
    CrexxMobileHost *h = crexx_mobile_host_create(44, 24);
    CrexxAnsiInfo info;
    CHECK(crexx_mobile_host_add_demo(h) == 0, "add demo interactive");
    CHECK(crexx_mobile_host_start(h, 0, NULL) == 0, "start interactive");

    /* Line mode: LINEIN through the host's stdin pipe, echoed locally. */
    CHECK(wait_for(h, "Type your name", 30000), "name prompt");
    crexx_mobile_host_send_text(h, "Testerx");
    crexx_mobile_host_send_key(h, "Backspace", 0);
    CHECK(wait_for(h, "Tester", 2000), "local echo");
    crexx_mobile_host_send_key(h, "Enter", 0);

    /* rxconsole lease: alternate screen + touch mode. */
    CHECK(wait_console(h, 1, 30000), "console opened");
    CHECK(wait_for(h, "cREXX Mobile · rxconsole", 5000), "console title bar");
    CHECK(wait_for(h, "Hello, Tester", 5000), "name reached the program");
    crexx_mobile_host_snapshot(h, NULL, 0, &info);
    CHECK(info.alt_screen, "alternate screen active");

    crexx_mobile_host_resize(h, 50, 22);
    CHECK(wait_for(h, "Grid: 50x22", 5000), "resize event delivered");

    crexx_mobile_host_send_tap(h, 14, 13);  /* Decimal button */
    CHECK(wait_for(h, "e = 2.71828182845904523536028747", 5000), "tap -> decimal action");
    CHECK(wait_for(h, "Last tap : col 14 row 13", 2000), "tap coordinates");

    crexx_mobile_host_send_key(h, "Up", CREXX_MOBILE_SHIFT);
    CHECK(wait_for(h, "Last key : mod1+Up", 5000), "named key with modifier");

    crexx_mobile_host_send_text(h, "c");
    CHECK(wait_for(h, "Accent colour 41", 5000), "text key action");

    crexx_mobile_host_send_tap(h, 38, 13);  /* Threads button */
    CHECK(wait_for(h, "4 threads sum = 250", 5000), "tap -> 4-thread parallel task action");

    crexx_mobile_host_send_tap(h, 27, 13);  /* Quit button */
    CHECK(crexx_mobile_host_wait(h, 10000) == CREXX_MOBILE_FINISHED, "interactive finished");
    CHECK(!crexx_mobile_host_console_open(h), "console lease released");
    crexx_mobile_host_snapshot(h, NULL, 0, &info);
    CHECK(!info.alt_screen && info.cursor_visible, "terminal restored");
    CHECK(screen_has(h, "Console closed after"), "closing message");
    CHECK(crexx_mobile_host_exit_code(h) == 0, "interactive rc 0");
    if (failures) dump(h);
    CHECK(crexx_mobile_host_destroy(h, 1000) == 0, "destroy interactive host");
}

static void stop_run(void) {
    CrexxMobileHost *h = crexx_mobile_host_create(44, 24);
    CHECK(crexx_mobile_host_add_demo(h) == 0, "add demo stop");
    CHECK(crexx_mobile_host_start(h, 0, NULL) == 0, "start stop");
    CHECK(wait_for(h, "Type your name", 30000), "stop prompt");
    crexx_mobile_host_send_text(h, "S");
    crexx_mobile_host_send_key(h, "Enter", 0);
    CHECK(wait_console(h, 1, 30000), "stop console opened");
    /* First Stop is an rxconsole interruption event the program handles. */
    crexx_mobile_host_interrupt(h);
    CHECK(crexx_mobile_host_wait(h, 10000) == CREXX_MOBILE_FINISHED, "graceful stop");
    CHECK(screen_has(h, "Console closed after"), "program handled stop");
    CHECK(crexx_mobile_host_destroy(h, 1000) == 0, "destroy stop host");

    /* Destroy while blocked in LINEIN: the stdin pipe closes and the VM
     * thread finishes; the host must never be freed under a live thread. */
    h = crexx_mobile_host_create(44, 24);
    CHECK(crexx_mobile_host_add_demo(h) == 0 && crexx_mobile_host_start(h, 0, NULL) == 0, "start blocked");
    CHECK(wait_for(h, "Type your name", 30000), "blocked prompt");
    CHECK(crexx_mobile_host_destroy(h, 10000) == 0, "destroy while blocked in LINEIN");
}

typedef struct parallel_host_job {
    int failed;
} parallel_host_job;

static void *parallel_host_worker(void *arg) {
    parallel_host_job *job = (parallel_host_job *)arg;
    CrexxMobileHost *h = crexx_mobile_host_create(56, 40);
    const char *argv[] = {"--batch"};
    if (!h) {
        job->failed = 1;
        return NULL;
    }
    if (crexx_mobile_host_add_demo(h) != 0 ||
        crexx_mobile_host_start(h, 1, argv) != 0 ||
        crexx_mobile_host_wait(h, 30000) != CREXX_MOBILE_FINISHED ||
        crexx_mobile_host_exit_code(h) != 0 ||
        !screen_has(h, "ALL 13 SELF-TESTS PASSED")) {
        dump(h);
        job->failed = 1;
    }
    if (crexx_mobile_host_destroy(h, 2000) != 0) job->failed = 1;
    return NULL;
}

static void parallel_hosts_run(void) {
    pthread_t threads[2];
    parallel_host_job jobs[2] = {{0}, {0}};
    int i;
    for (i = 0; i < 2; ++i) {
        CHECK(pthread_create(&threads[i], NULL, parallel_host_worker, &jobs[i]) == 0,
              "spawn concurrent mobile host thread");
    }
    for (i = 0; i < 2; ++i) {
        pthread_join(threads[i], NULL);
        CHECK(jobs[i].failed == 0, "concurrent mobile host batch run succeeded");
    }
}

int main(void) {
    printf("%s\n", crexx_mobile_version());
    batch_run();
    bad_module();
    interactive_run();
    stop_run();
    parallel_hosts_run();
    if (failures) {
        printf("MOBILE_HOST_FAIL|failures=%d\n", failures);
        return 1;
    }
    printf("MOBILE_HOST_PASS\n");
    return 0;
}

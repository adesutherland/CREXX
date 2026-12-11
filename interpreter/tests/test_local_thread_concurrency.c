/* cREXX License (MIT)
 * End-to-end embedded local-thread concurrency qualification:
 * 1. Loads a linked Level G RXBIN from an in-memory buffer (rxvml_load_module_buffer).
 * 2. Verifies multi-worker TaskPool.local / DO PARALLEL execution (34-digit mc_dec64
 *    decimals, UTF-8 strings, recursive tasks, object channel transfer, cancellation).
 * 3. Verifies worker pthreads inherit the context's rxvml_output_writer cleanly.
 * 4. Spawns 4 concurrent host OS threads, each owning an independent rxvml_context
 *    with its own inner multi-thread worker pool (12+ VM threads in one process),
 *    verifying thread-local isolation of active contexts, allocators, and output.
 */
#include "rxvml.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#if defined(_WIN32)
#include <windows.h>
typedef CRITICAL_SECTION test_mutex;
static void mutex_init(test_mutex *m) { InitializeCriticalSection(m); }
static void mutex_destroy(test_mutex *m) { DeleteCriticalSection(m); }
static void mutex_lock(test_mutex *m) { EnterCriticalSection(m); }
static void mutex_unlock(test_mutex *m) { LeaveCriticalSection(m); }
#else
#include <pthread.h>
typedef pthread_mutex_t test_mutex;
static void mutex_init(test_mutex *m) { pthread_mutex_init(m, NULL); }
static void mutex_destroy(test_mutex *m) { pthread_mutex_destroy(m); }
static void mutex_lock(test_mutex *m) { pthread_mutex_lock(m); }
static void mutex_unlock(test_mutex *m) { pthread_mutex_unlock(m); }
#endif

typedef struct captured_output {
    test_mutex lock;
    char *data;
    size_t length;
    size_t capacity;
    int calls;
} captured_output;

static int thread_safe_writer(int stream, const char *bytes, size_t length, void *userdata) {
    captured_output *cap = (captured_output *)userdata;
    (void)stream;
    if (!cap) return 1;
    mutex_lock(&cap->lock);
    if (length > 0) {
        if (cap->length + length + 1u > cap->capacity) {
            size_t next = cap->capacity ? cap->capacity * 2u : 4096u;
            char *grown;
            while (next < cap->length + length + 1u) next *= 2u;
            grown = (char *)realloc(cap->data, next);
            if (!grown) {
                mutex_unlock(&cap->lock);
                return 1;
            }
            cap->data = grown;
            cap->capacity = next;
        }
        memcpy(cap->data + cap->length, bytes, length);
        cap->length += length;
        cap->data[cap->length] = '\0';
    }
    cap->calls++;
    mutex_unlock(&cap->lock);
    return 0;
}

static unsigned char *read_file_bytes(const char *path, size_t *length_out) {
    FILE *f = fopen(path, "rb");
    long size;
    unsigned char *buf;
    if (!f) return NULL;
    if (fseek(f, 0, SEEK_END) != 0) { fclose(f); return NULL; }
    size = ftell(f);
    if (size <= 0 || fseek(f, 0, SEEK_SET) != 0) { fclose(f); return NULL; }
    buf = (unsigned char *)malloc((size_t)size);
    if (!buf) { fclose(f); return NULL; }
    if (fread(buf, 1u, (size_t)size, f) != (size_t)size) {
        free(buf);
        fclose(f);
        return NULL;
    }
    fclose(f);
    *length_out = (size_t)size;
    return buf;
}

typedef struct host_job {
    const unsigned char *rxbin;
    size_t rxbin_length;
    char tag[16];
    int failed;
} host_job;

static void run_one_host(host_job *job) {
    captured_output cap;
    rxvml_context *ctx;
    const char *argv[1];
    int program_rc = -1;
    int run_rc;
    int slot;

    memset(&cap, 0, sizeof(cap));
    mutex_init(&cap.lock);

    ctx = rxvml_create(NULL, 0);
    if (!ctx) {
        fprintf(stderr, "FAIL [%s]: rxvml_create failed\n", job->tag);
        job->failed = 1;
        mutex_destroy(&cap.lock);
        return;
    }
    if (rxvml_set_context_output_writer(ctx, thread_safe_writer, &cap) != 0) {
        fprintf(stderr, "FAIL [%s]: set_context_output_writer failed\n", job->tag);
        job->failed = 1;
        rxvml_destroy(ctx);
        mutex_destroy(&cap.lock);
        return;
    }
    if (rxvml_load_module_buffer(ctx, job->rxbin, job->rxbin_length) <= 0) {
        const char *err = NULL;
        rxvml_last_error(ctx, &err);
        fprintf(stderr, "FAIL [%s]: load_module_buffer failed: %s\n",
                job->tag, err ? err : "unknown");
        job->failed = 1;
        rxvml_destroy(ctx);
        mutex_destroy(&cap.lock);
        return;
    }

    argv[0] = job->tag;
    run_rc = rxvml_run(ctx, 1, argv, &program_rc);
    if (run_rc != 0 || program_rc != 0) {
        const char *err = NULL;
        rxvml_last_error(ctx, &err);
        fprintf(stderr, "FAIL [%s]: rxvml_run rc=%d program_rc=%d err=%s\n",
                job->tag, run_rc, program_rc, err ? err : "none");
        job->failed = 1;
    }

    for (slot = 1; slot <= 8; ++slot) {
        char needle[64];
        snprintf(needle, sizeof(needle), "%s|WORKER_SAY|%d|", job->tag, slot);
        if (!cap.data || !strstr(cap.data, needle)) {
            fprintf(stderr, "FAIL [%s]: missing worker output '%s' in:\n%s\n",
                    job->tag, needle, cap.data ? cap.data : "(empty)");
            job->failed = 1;
        }
    }
    {
        char done_needle[64];
        snprintf(done_needle, sizeof(done_needle), "%s|MAIN_DONE", job->tag);
        if (!cap.data || !strstr(cap.data, done_needle)) {
            fprintf(stderr, "FAIL [%s]: missing '%s'\n", job->tag, done_needle);
            job->failed = 1;
        }
        /* Ensure no cross-context output leaked from sibling host threads. */
        for (slot = 0; slot < 4; ++slot) {
            char foreign[16];
            snprintf(foreign, sizeof(foreign), "PAR%d|", slot);
            if (strcmp(foreign, "") != 0 && strncmp(job->tag, foreign, strlen(job->tag)) != 0 &&
                cap.data && strstr(cap.data, foreign)) {
                fprintf(stderr, "FAIL [%s]: foreign output '%s' leaked into buffer!\n",
                        job->tag, foreign);
                job->failed = 1;
            }
        }
    }

    rxvml_set_context_output_writer(ctx, NULL, NULL);
    rxvml_destroy(ctx);
    free(cap.data);
    mutex_destroy(&cap.lock);
}

#if defined(_WIN32)
static DWORD WINAPI host_thread_entry(LPVOID arg) {
    run_one_host((host_job *)arg);
    return 0;
}
#else
static void *host_thread_entry(void *arg) {
    run_one_host((host_job *)arg);
    return NULL;
}
#endif

int main(int argc, char **argv) {
    unsigned char *rxbin;
    size_t rxbin_length = 0;
    host_job single_job;
    host_job parallel_jobs[4];
    int i, failures = 0;

    if (argc != 2) {
        fprintf(stderr, "usage: %s <linked_fixture.rxbin>\n", argv[0]);
        return 2;
    }
    rxbin = read_file_bytes(argv[1], &rxbin_length);
    if (!rxbin) {
        fprintf(stderr, "cannot read %s\n", argv[1]);
        return 2;
    }

    /* Phase 1: single embedded host spawning multi-thread local worker pool. */
    memset(&single_job, 0, sizeof(single_job));
    single_job.rxbin = rxbin;
    single_job.rxbin_length = rxbin_length;
    snprintf(single_job.tag, sizeof(single_job.tag), "SINGLE");
    run_one_host(&single_job);
    failures += single_job.failed;

    /* Phase 2: 4 concurrent host threads, each with its own VM + worker pool. */
    for (i = 0; i < 4; ++i) {
        memset(&parallel_jobs[i], 0, sizeof(parallel_jobs[i]));
        parallel_jobs[i].rxbin = rxbin;
        parallel_jobs[i].rxbin_length = rxbin_length;
        snprintf(parallel_jobs[i].tag, sizeof(parallel_jobs[i].tag), "PAR%d", i);
    }
#if defined(_WIN32)
    {
        HANDLE threads[4];
        for (i = 0; i < 4; ++i) {
            threads[i] = CreateThread(NULL, 8u * 1024u * 1024u,
                                      host_thread_entry, &parallel_jobs[i], 0, NULL);
            if (!threads[i]) { parallel_jobs[i].failed = 1; }
        }
        for (i = 0; i < 4; ++i) {
            if (threads[i]) {
                WaitForSingleObject(threads[i], INFINITE);
                CloseHandle(threads[i]);
            }
            failures += parallel_jobs[i].failed;
        }
    }
#else
    {
        pthread_t threads[4];
        int started[4] = {0, 0, 0, 0};
        pthread_attr_t attr;
        pthread_attr_init(&attr);
        (void)pthread_attr_setstacksize(&attr, (size_t)8u * 1024u * 1024u);
        for (i = 0; i < 4; ++i) {
            if (pthread_create(&threads[i], &attr, host_thread_entry, &parallel_jobs[i]) == 0) {
                started[i] = 1;
            } else {
                parallel_jobs[i].failed = 1;
            }
        }
        pthread_attr_destroy(&attr);
        for (i = 0; i < 4; ++i) {
            if (started[i]) pthread_join(threads[i], NULL);
            failures += parallel_jobs[i].failed;
        }
    }
#endif

    free(rxbin);
    if (failures) {
        printf("LOCAL_THREAD_CONCURRENCY_FAIL|failures=%d\n", failures);
        return 1;
    }
    printf("LOCAL_THREAD_CONCURRENCY_PASS\n");
    return 0;
}

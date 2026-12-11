/* cREXX License (MIT). Same-file native RXBIN admission diagnostic.
 * Calls the owning reader; implements no second parser or decompressor.
 * Admission includes all six sections, executable/graph validation and module
 * materialisation. It is a broader-work control for the Level B metadata reader.
 */
#include "rxbin.h"
#include <time.h>

static double monotonic_seconds(void) {
    struct timespec now;
    if (clock_gettime(CLOCK_MONOTONIC, &now) != 0) {
        perror("clock_gettime");
        exit(1);
    }
    return (double)now.tv_sec + (double)now.tv_nsec / 1000000000.0;
}

int main(int argc, char **argv) {
    int file;
    if (argc < 2) return 2;
    for (file = 1; file < argc; ++file) {
        rxbin_reader reader;
        module_file **modules = NULL;
        size_t count = 0, capacity = 0, i;
        double started = monotonic_seconds(), admitted, cleaned;
        FILE *input = fopen(argv[file], "rb");
        int result = -1;
        if (!input) { perror(argv[file]); return 1; }
        rxbin_reader_init_file(&reader, input);
        for (;;) {
            module_file *module = NULL;
            result = rxbin_reader_next_module(&reader, &module);
            if (result != 0) break;
            if (count == capacity) {
                size_t next = capacity ? capacity * 2 : 16;
                module_file **grown = realloc(modules, next * sizeof(*modules));
                if (!grown) { free_module(module); result = -1; break; }
                modules = grown;
                capacity = next;
            }
            modules[count++] = module;
        }
        admitted = monotonic_seconds();
        rxbin_reader_close(&reader);
        if (fclose(input) != 0) result = -1;
        for (i = 0; i < count; ++i) free_module(modules[i]);
        free(modules);
        cleaned = monotonic_seconds();
        if (result != 1 || count == 0) {
            fprintf(stderr, "native import failed: %s: %s\n", argv[file], rxbin_last_error());
            return 1;
        }
        printf("RXIR_NATIVE_IMPORT|file=%s|modules=%zu|admission_us=%.0f|cleanup_us=%.0f\n",
               argv[file], count, (admitted - started) * 1000000.0,
               (cleaned - admitted) * 1000000.0);
    }
    return 0;
}

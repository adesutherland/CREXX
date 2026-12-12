/* cREXX License (MIT). Read the exported image through the binutils consumer
 * API and check imported procedure storage omitted in the human-readable dump. */
#include "rxbin.h"

int main(int argc, char **argv) {
    module_file *module = NULL;
    rxbin_reader reader;
    int next, count = 0, ok;
    FILE *input;
    if (argc != 3 || !(input = fopen(argv[1], "rb"))) return 1;
    rxbin_reader_init_file(&reader, input);
    ok = rxbin_reader_next_module(&reader, &module) == 0 && module;
    if (ok) {
        ok = !module->header.globals && !module->header.instruction_size &&
             module->header.proc_head == -1;
        for (next = module->header.expose_head; ok && next != -1; ++count) {
            expose_proc_constant *e = (expose_proc_constant *)(module->constant + next);
            proc_constant *p;
            if (e->base.type != EXPOSE_PROC_CONST || !e->imported ||
                e->procedure >= module->header.constant_size) { ok = 0; break; }
            p = (proc_constant *)(module->constant + e->procedure);
            ok = p->base.type == PROC_CONST && p->exposed == (size_t)next &&
                 p->start == SIZE_MAX && p->locals == 0 && !strcmp(e->index, p->name);
            next = e->next;
        }
        ok = ok && count == atoi(argv[2]);
    }
    if (module) free_module(module);
    rxbin_reader_close(&reader);
    fclose(input);
    if (!ok) fprintf(stderr, "Invalid host declaration records in %s\n", argv[1]);
    return ok ? 0 : 1;
}

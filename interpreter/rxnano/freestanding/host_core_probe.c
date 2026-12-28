/*
 * cREXX License (MIT)
 *
 * Minimal 64-bit host core harness linking only rxnano's freestanding core API
 * (without CLI / dlopen front-end) to measure reproducible stripped core size
 * and verify fixed 32 KiB zero-malloc SRAM execution on the 64-bit host.
 */

#include <string.h>
#include "../rxnano.h"

int main(int argc, char **argv) {
    static unsigned char arena[32768];
    static unsigned char vm_storage[2048];
    rxnano_vm *vm = (rxnano_vm *)(void *)vm_storage;
    int exit_rc = 0;
    if (rxnano_vm_struct_size() > sizeof(vm_storage)) return 2;
    if (rxnano_init(vm, arena, sizeof(arena), NULL) != RXNANO_OK) return 2;
    if (argc > 1 && argv[1]) {
        /* Anchor XIP + link + run entry points against linker dead-stripping */
        (void)rxnano_mount_xip(vm, (const unsigned char *)argv[1], 0u);
        (void)rxnano_link(vm);
        (void)rxnano_run(vm, 0, NULL, &exit_rc);
    }
    rxnano_destroy(vm);
    return exit_rc;
}

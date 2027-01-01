/* cREXX License (MIT), Copyright (c) 2026-2027 the cREXX contributors.
 *
 * Regression harness for rxforge AOT ATTRLINK warm-frame link mirroring:
 *   1. Executes the stripped forged tests_attrlink_lifetime package with
 *      RXVM_FORGE_PKG_FLAG_WF_LINKS enabled (exact direct-slot scan).
 *   2. Executes a shallow header clone with RXVM_FORGE_PKG_FLAG_WF_LINKS
 *      cleared, proving older forged packages without warm-frame link
 *      visibility fall back conservatively without UAF.
 *   3. Repeats execution on the same context before teardown to exercise
 *      repeated entry and cleanup between runs.
 */

#include "platform.h"
#include "rxvmintp.h"
#include "rxvmplugin_framework.h"
#include "rxvm.h"
#include "jit/rxvm_jit_auto.h"

#include <stdio.h>

extern const rxvm_forge_package_v1 rxforge_pkg_attrlink_lifetime;
extern int rxvm_forge_entry_main(int argc, char **argv, uint32_t pkg_count,
                                 const rxvm_forge_package_v1 *const *pkgs);

static int run_package_twice_on_one_context(const rxvm_forge_package_v1 *pkg) {
    rxvm_context ctx;
    const rxvm_program_generation *generation = NULL;
    int rc = 1;

    /* A stripped package has no fallback RXBIN. Use the launcher's snapshot
     * path and keep the sealed generation alive across both invocations. */
    if (!pkg->snapshot ||
        !(pkg->header->flags & RXVM_FORGE_PKG_FLAG_HAS_SNAPSHOT)) return 1;
    rxinimod(&ctx);
    ctx.autoload_enabled = 0u;
    CALL_PLUGIN_INITIALIZER(CREXX_STATIC_DECIMAL_PLUGIN_ID);
    if (rxvm_load_forge_snapshot(&ctx, pkg) == 1 &&
        rxvm_register_forge_package_range(&ctx, pkg, 0u, pkg->snapshot->module_count) == 0 &&
        rxvm_program_generation_seal(&ctx, &generation) == RXVM_PROGRAM_OK) {
        rc = rxvm_run_command(&ctx, 0, NULL);
        if (rc == 0) rc = rxvm_run_command(&ctx, 0, NULL);
    }
    rxfremod(&ctx);
    clear_rxvmplugin_factories();
    return rc;
}

int main(void) {
    char arg0[] = "test_rxvm_attrlink_forge";
    char *argv_run[2] = { arg0, NULL };
    const rxvm_forge_package_v1 *modern_pkgs[1] = {
        &rxforge_pkg_attrlink_lifetime
    };
    rxvm_forge_package_header legacy_hdr;
    rxvm_forge_package_v1 legacy_pkg;
    const rxvm_forge_package_v1 *legacy_pkgs[1];
    int rc;

    if (!rxforge_pkg_attrlink_lifetime.header ||
        (rxforge_pkg_attrlink_lifetime.header->flags &
         RXVM_FORGE_PKG_FLAG_WF_LINKS) == 0u) {
        fprintf(stderr, "FAIL: forged package missing RXVM_FORGE_PKG_FLAG_WF_LINKS\n");
        return 1;
    }

    rc = rxvm_forge_entry_main(1, argv_run, 1u, modern_pkgs);
    if (rc != 0) {
        fprintf(stderr, "FAIL: modern forged package returned %d\n", rc);
        return 1;
    }

    rc = run_package_twice_on_one_context(&rxforge_pkg_attrlink_lifetime);
    if (rc != 0) {
        fprintf(stderr, "FAIL: repeated modern context run returned %d\n", rc);
        return 1;
    }

    legacy_hdr = *rxforge_pkg_attrlink_lifetime.header;
    legacy_hdr.flags &= ~RXVM_FORGE_PKG_FLAG_WF_LINKS;
    legacy_pkg = rxforge_pkg_attrlink_lifetime;
    legacy_pkg.header = &legacy_hdr;
    legacy_pkgs[0] = &legacy_pkg;

    rc = rxvm_forge_entry_main(1, argv_run, 1u, legacy_pkgs);
    if (rc != 0) {
        fprintf(stderr, "FAIL: legacy-flag forged package returned %d\n", rc);
        return 1;
    }

    rc = run_package_twice_on_one_context(&legacy_pkg);
    if (rc != 0) {
        fprintf(stderr, "FAIL: repeated legacy-flag context run returned %d\n", rc);
        return 1;
    }

    printf("RXVM_ATTRLINK_FORGE_PASS\n");
    return 0;
}

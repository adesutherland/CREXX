/* cREXX License (MIT), Copyright (c) 2026 the cREXX contributors.
 *
 * Focused C regressions for forge binding and execution:
 *   1. Direct [mod_begin, mod_end) provenance (rxvm_register_forge_package_range)
 *      binds multi-module shared-pool forged packages with zero bytecode or
 *      constant-pool scans (cpool_scans == 0, modules_digested == 0).
 *   2. Range-less external registration (rxvm_register_forge_package) pre-filters
 *      non-matching un-forged modules by owned_proc_count before digesting and
 *      memoizes shared constant pools so a 60+-module shared pool is scanned
 *      and hashed exactly once (cpool_scans == 1).
 *   3. A stripped leaf called by the interpreter acknowledges ignored events
 *      at entry and a backedge, or unwinds to a selected ancestor handler.
 */

#include "platform.h"
#include "rxvmintp.h"
#include "rxvmplugin_framework.h"
#include "rxvm.h"
#include "rxvml.h"
#include "jit/rxvm_jit_auto.h"

#include <inttypes.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

extern const rxvm_forge_package_v1 rxforge_pkg_library;
extern const rxvm_forge_package_v1 rxforge_pkg_classlib;
extern const rxvm_forge_package_v1 rxforge_pkg_rxfnsc;
extern const rxvm_forge_package_v1 rxforge_pkg_root_pending;

typedef struct captured_out {
    char buf[512];
    size_t len;
} captured_out;

static int capture_writer(int stream, const char *bytes, size_t length, void *userdata) {
    captured_out *cap = (captured_out *)userdata;
    if (stream == 1 && cap && bytes && length > 0u) {
        size_t avail = sizeof(cap->buf) - 1u - cap->len;
        size_t copy_n = (length < avail) ? length : avail;
        if (copy_n > 0u) {
            memcpy(cap->buf + cap->len, bytes, copy_n);
            cap->len += copy_n;
            cap->buf[cap->len] = '\0';
        }
    }
    return 0;
}

static int failures = 0;

#define CHECK(cond, fmt, ...) do { \
    if (!(cond)) { \
        fprintf(stderr, "FAIL (%s:%d): " fmt "\n", __FILE__, __LINE__, ##__VA_ARGS__); \
        failures++; \
    } \
} while (0)

static char *dup_cstr(const char *s) {
    size_t n;
    char *p;
    if (!s) return NULL;
    n = strlen(s) + 1u;
    p = (char *)malloc(n);
    if (p) memcpy(p, s, n);
    return p;
}

static void test_direct_provenance_zero_scans(const char *decoy_rxbin_path,
                                              const char *provider_dir) {
    static const rxvm_forge_package_v1 *const pkgs[] = {
        &rxforge_pkg_library,
        &rxforge_pkg_classlib,
        &rxforge_pkg_rxfnsc
    };
    rxvm_context ctx;
    const rxvm_program_generation *gen = NULL;
    volatile sig_atomic_t pending = 0;
    rxvm_auto_vm_hooks dummy_hooks;
    rxvm_jit_auto_state *st;
    uint64_t aot_procs = 999u, cpool_scans = 999u, modules_digested = 999u;
    captured_out out;
    int rc;
    size_t pk;

    memset(&ctx, 0, sizeof(ctx));
    memset(&dummy_hooks, 0, sizeof(dummy_hooks));
    memset(&out, 0, sizeof(out));

    rxinimod(&ctx);
    ctx.autoload_enabled = 0u;
    if (provider_dir && provider_dir[0]) {
        ctx.provider_location = dup_cstr(provider_dir);
    }
    CHECK(rxldmod(&ctx, (char *)decoy_rxbin_path) > 0,
          "failed loading decoy rxbin %s", decoy_rxbin_path);

    for (pk = 0u; pk < sizeof(pkgs) / sizeof(pkgs[0]); ++pk) {
        const rxvm_forge_package_v1 *sp = pkgs[pk];
        size_t mb = ctx.num_modules;
        CHECK(sp && sp->rxbin_data && sp->rxbin_size > 0u, "empty stdlib forge pkg %zu", pk);
        CHECK(rxldmodm(&ctx, (char *)sp->rxbin_data, sp->rxbin_size) > 0,
              "rxldmodm failed on stdlib forge pkg %zu", pk);
        CHECK(rxvm_register_forge_package_range(&ctx, sp, mb, ctx.num_modules) == 0,
              "rxvm_register_forge_package_range failed");
    }

    CHECK(ctx.num_modules > 150u,
          "expected >150 modules across decoy + library + classlib + rxfnsc, got %zu",
          ctx.num_modules);
    CHECK(rxvm_program_generation_seal(&ctx, &gen) == RXVM_PROGRAM_OK,
          "rxvm_program_generation_seal failed");
    CHECK(rxldmodp(&ctx) != -1, "rxldmodp failed");

    st = rxvm_jit_auto_create(&ctx, &pending, &dummy_hooks);
    CHECK(st != NULL, "rxvm_jit_auto_create returned NULL");
    if (st) {
        rxvm_jit_auto_get_bind_stats(st, &aot_procs, &cpool_scans, &modules_digested);
        CHECK(aot_procs >= 500u,
              "expected >=500 bound forged stdlib procs, got %" PRIu64, aot_procs);
        CHECK(cpool_scans == 0u,
              "direct [mod_begin, mod_end) provenance must do 0 cpool scans, got %" PRIu64,
              cpool_scans);
        CHECK(modules_digested == 0u,
              "direct [mod_begin, mod_end) provenance must digest 0 modules, got %" PRIu64,
              modules_digested);
        rxvm_jit_auto_destroy(st);
    }

    ctx.active.output_writer = capture_writer;
    ctx.active.output_userdata = &out;
    rc = rxvm_run(&ctx, 0, NULL);
    CHECK(rc == 0, "direct provenance run() exited %d", rc);
    CHECK(strstr(out.buf, "SHARED_CPOOL_FORGE_OK:edcba") != NULL,
          "unexpected output: %s", out.buf);
    {
        size_t mj, lazy_unthreaded = 0u;
        for (mj = 0u; mj < ctx.num_modules; ++mj) {
            const module *m = ctx.modules[mj];
            if (m && !m->native && m->segment.inst_size > 0u &&
                m->state == RXVM_MOD_LINKED && m->execution_image == NULL) {
                lazy_unthreaded++;
            }
        }
        CHECK(ctx.modules[0]->state == RXVM_MOD_THREADED,
              "executed root module 0 must be lazily threaded on entry");
        CHECK(lazy_unthreaded > 100u,
              "expected >100 untouched modules to remain lazily unthreaded (RXVM_MOD_LINKED), got %zu",
              lazy_unthreaded);
    }

    rxfremod(&ctx);
}

static void test_rangeless_prefilter_and_shared_pool_memo(const char *decoy_rxbin_path,
                                                          const char *provider_dir) {
    rxvm_context ctx;
    const rxvm_program_generation *gen = NULL;
    volatile sig_atomic_t pending = 0;
    rxvm_auto_vm_hooks dummy_hooks;
    rxvm_jit_auto_state *st;
    uint64_t aot_procs = 0u, cpool_scans = 999u, modules_digested = 999u;
    uint32_t lib_mod_count = rxforge_pkg_library.header->module_count;
    uint32_t lib_compiled_count = rxforge_pkg_library.header->compiled_proc_count;
    captured_out out;
    int rc;

    memset(&ctx, 0, sizeof(ctx));
    memset(&dummy_hooks, 0, sizeof(dummy_hooks));
    memset(&out, 0, sizeof(out));

    rxinimod(&ctx);
    ctx.autoload_enabled = 0u;
    if (provider_dir && provider_dir[0]) {
        ctx.provider_location = dup_cstr(provider_dir);
    }

    /* Module 0 is un-forged decoy with 25 owned procs (distinct constant pool). */
    CHECK(rxldmod(&ctx, (char *)decoy_rxbin_path) > 0,
          "failed loading decoy rxbin %s", decoy_rxbin_path);
    /* Modules 1..N share rxforge_pkg_library's single linked constant pool. */
    CHECK(rxldmodm(&ctx, (char *)rxforge_pkg_library.rxbin_data,
                   rxforge_pkg_library.rxbin_size) > 0,
          "failed loading library rxbin buffer");
    /* Register WITHOUT range provenance so Pass 1b pre-filtering + shared-pool memo runs. */
    CHECK(rxvm_register_forge_package(&ctx, &rxforge_pkg_library) == 0,
          "rxvm_register_forge_package failed");

    CHECK(lib_mod_count > 50u,
          "expected >50 modules in rxforge_pkg_library, got %" PRIu32, lib_mod_count);
    CHECK(rxvm_program_generation_seal(&ctx, &gen) == RXVM_PROGRAM_OK,
          "rxvm_program_generation_seal failed");
    CHECK(rxldmodp(&ctx) != -1, "rxldmodp failed");

    st = rxvm_jit_auto_create(&ctx, &pending, &dummy_hooks);
    CHECK(st != NULL, "rxvm_jit_auto_create returned NULL");
    if (st) {
        rxvm_jit_auto_get_bind_stats(st, &aot_procs, &cpool_scans, &modules_digested);
        CHECK(aot_procs == (uint64_t)lib_compiled_count && aot_procs > 40u,
              "expected %" PRIu32 " compiled library procs bound, got %" PRIu64,
              lib_compiled_count, aot_procs);
        /* Decoy module (25 owned procs) must be pre-filtered out without scanning its pool,
         * and all 60+ library modules sharing one pool must scan that shared pool ONCE! */
        CHECK(cpool_scans == 1u,
              "expected exactly 1 shared-pool scan (not %" PRIu32 "+1), got %" PRIu64,
              lib_mod_count, cpool_scans);
        CHECK(modules_digested <= (uint64_t)lib_mod_count,
              "decoy module should be skipped by owned_proc_count pre-filter (digested=%"
              PRIu64 ", lib_mod_count=%" PRIu32 ")",
              modules_digested, lib_mod_count);
        rxvm_jit_auto_destroy(st);
    }

    ctx.active.output_writer = capture_writer;
    ctx.active.output_userdata = &out;
    rc = rxvm_run(&ctx, 0, NULL);
    CHECK(rc == 0, "rangeless memoized run() exited %d", rc);
    CHECK(strstr(out.buf, "SHARED_CPOOL_FORGE_OK:edcba") != NULL,
          "unexpected output: %s", out.buf);

    rxfremod(&ctx);
}

enum pending_case { PENDING_AT_ENTRY, PENDING_AT_BACKEDGE, PENDING_MIXED_AT_BACKEDGE };

typedef struct pending_probe {
    rxvm_context *context;
    enum pending_case scenario;
    unsigned posts;
    unsigned observations;
} pending_probe;

static void pending_finalize(void *raw, int post) {
    pending_probe *probe = NULL;
    size_t len = 0;
    void *bytes = rxvml_get_native_payload((rxvml_value *)raw, &len, NULL, NULL);
    if (bytes && len == sizeof(probe)) memcpy(&probe, bytes, sizeof(probe));
    CHECK(probe != NULL, "missing pending-event probe");
    if (!probe || !probe->context->active.pending_interrupts) return;
    volatile sig_atomic_t *pending = probe->context->active.pending_interrupts;
    sig_atomic_t mask = rxsignal_mask(RXSIGNAL_POSIX_USR1);
    if (probe->scenario == PENDING_MIXED_AT_BACKEDGE) mask |= rxsignal_mask(RXSIGNAL_OTHER);
    CHECK(!(*pending & mask), "test signals still pending at %s",
          post ? "post" : "observation");
    if (post) {
        probe->posts++;
        raise_signal(RXSIGNAL_POSIX_USR1);
        if (probe->scenario == PENDING_MIXED_AT_BACKEDGE) raise_signal(RXSIGNAL_OTHER);
        CHECK((*pending & mask) == mask, "test signals did not reach the running VM");
    } else {
        probe->observations++;
        CHECK(probe->posts == 1u, "observation preceded the event");
    }
}

static void post_ignored_signal(void *raw) { pending_finalize(raw, 1); }
static void observe_ignored_signal(void *raw) { pending_finalize(raw, 0); }

static void test_compact_pending(enum pending_case scenario) {
    static const rxvm_native_payload_ops post_ops = {"post USR1", NULL, post_ignored_signal};
    static const rxvm_native_payload_ops observe_ops = {"observe USR1", NULL, observe_ignored_signal};
    const rxvm_forge_package_v1 *pkg = &rxforge_pkg_root_pending;
    const rxvm_forge_snapshot_v1 *snap = pkg->snapshot;
    rxvm_context ctx;
    pending_probe probe = {&ctx, scenario, 0, 0};
    pending_probe *payload = &probe;
    const rxvm_program_generation *generation = NULL;
    captured_out out = {0};
    unsigned compact = 0;
    int post_at_entry = scenario == PENDING_AT_ENTRY;
    const char *expected = scenario == PENDING_MIXED_AT_BACKEDGE ? "handled\n1\n" : "22\n3\n";

    CHECK(snap && snap->module_count == 1u, "missing pending-event snapshot");
    if (!snap || snap->module_count != 1u) return;
    for (uint32_t i = 0; i < snap->proc_count; ++i)
        if (snap->procs[i].has_guard_tokens) compact++;
    CHECK(compact == 1u, "expected exactly one compact leaf, got %u", compact);
    rxinimod(&ctx);
    ctx.autoload_enabled = 0;
    if (rxvm_load_forge_snapshot(&ctx, pkg) != 1 ||
        rxvm_register_forge_package_range(&ctx, pkg, 0u, snap->module_count) != 0 ||
        rxvm_program_generation_seal(&ctx, &generation) != RXVM_PROGRAM_OK ||
        !ctx.num_modules || ctx.modules[0]->segment.globals != 4) {
        CHECK(0, "could not load pending-event snapshot");
        goto done;
    }
    /* CALL clears g0 before entering leaf. SEQ writes g1 on iteration one.
     * The backedge target and the ancestor handler both observe via g3. */
    value **globals = ctx.modules[0]->globals;
    if (rxvml_set_native_payload((rxvml_value *)globals[post_at_entry ? 0 : 1],
                                 &payload, sizeof(payload), &post_ops, 0) != 0 ||
        rxvml_set_native_payload((rxvml_value *)globals[post_at_entry ? 1 : 3],
                                 &payload, sizeof(payload), &observe_ops, 0) != 0) {
        CHECK(0, "could not install pending-event probes");
        goto done;
    }
    ctx.active.output_writer = capture_writer;
    ctx.active.output_userdata = &out;
    CHECK(rxvm_run(&ctx, 0, NULL) == 0, "compact pending-event run failed");
    CHECK(probe.posts == 1u && probe.observations == 1u,
          "expected one post and observation, got %u and %u", probe.posts, probe.observations);
    CHECK(strcmp(out.buf, expected) == 0, "compact poll expected:\n%sactual:\n%s", expected, out.buf);
done:
    rxfremod(&ctx);
}

int main(int argc, char **argv) {
    const char *provider_dir = (argc >= 3) ? argv[2] : NULL;
    if (argc < 2 || !argv[1] || !argv[1][0]) {
        fprintf(stderr, "Usage: %s <test_shared_cpool_decoy.rxbin> [provider_dir]\n", argv[0]);
        return 2;
    }
    CALL_PLUGIN_INITIALIZER(CREXX_STATIC_DECIMAL_PLUGIN_ID);
    test_direct_provenance_zero_scans(argv[1], provider_dir);
    test_rangeless_prefilter_and_shared_pool_memo(argv[1], provider_dir);
    test_compact_pending(PENDING_AT_ENTRY);
    test_compact_pending(PENDING_AT_BACKEDGE);
    test_compact_pending(PENDING_MIXED_AT_BACKEDGE);
    clear_rxvmplugin_factories();

    if (failures != 0) {
        fprintf(stderr, "RXVM_SHARED_CPOOL_FORGE_FAIL (%d failures)\n", failures);
        return 1;
    }
    printf("RXVM_SHARED_CPOOL_FORGE_PASS\n");
    return 0;
}

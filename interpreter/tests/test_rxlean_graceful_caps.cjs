'use strict';

// Exercise the compact VM capability surface, rejection of incompatible
// images, the shared decimal oracle and a consumer linked only to librxlean.
const assert = require('node:assert/strict');
const fs = require('node:fs');
const {basename, dirname, join, resolve} = require('node:path');
const {tmpdir} = require('node:os');
const {run, assemble, oracle, DECIMAL_REGRESSION_RXAS} = require('./test_rxvm_decimal_regression_pack.cjs');

const GRACEFUL_RXAS = String.raw`.globals=0

main() .locals=10
    getenv r1, "__CREXX_VM_PROFILE"
    seq r0, r1, "rxlean"
    brf bad_prof, r0

    getenv r2, "__CREXX_VM_CAPS"
    getenv r3, "__CREXX_VM_EXCLUDED_CAPS"
    getenv r4, "__CREXX_VM_DECIMAL"

    load r5, 0

    sigbr c_sock, "NOT_IMPLEMENTED"
    socknew r6
    ret 31
c_sock:
    inc r5

    sigbr c_chan, "NOT_IMPLEMENTED"
    chanopen r6, r7, r8, r9, r0
    ret 32
c_chan:
    inc r5

    sigbr c_meta, "NOT_IMPLEMENTED"
    metaloadedmodules r6
    ret 33
c_meta:
    inc r5

    sigbr c_time, "NOT_IMPLEMENTED"
    time r6
    ret 34
c_time:
    inc r5
    sighalt "NOT_IMPLEMENTED"

    bne bad_cnt, r5, 4
    itos r5
    concat r0, "GRACEFUL_OK|caught=", r5
    concat r0, r0, "|profile="
    append r0, r1
    concat r0, r0, "|dec="
    append r0, r4
    concat r0, r0, "|caps="
    append r0, r2
    concat r0, r0, "|excl="
    append r0, r3
    say r0
    ret 0

bad_prof:
    say "BAD_PROF"
    ret 41
bad_cnt:
    say "BAD_CNT"
    ret 42
`;

const EMBED_RXAS = String.raw`.globals=0

rxlean_twice() .locals=2 .expose=leanembed.twice
    .meta "leanembed.twice"="b" ".int" rxlean_twice() "x=.int"
    imult r1, a1, 2
    ret r1
`;

const EMBED_C = String.raw`#include "rxvml.h"
#include "rxvmcaps.h"
#include <stdint.h>
#include <stdio.h>
#include <string.h>

int main(int argc, char **argv) {
    rxvml_context *ctx;
    rxvml_value *arg, *res = NULL;
    rxinteger out = 0;
    if (argc != 2) return 2;
    if (strcmp(RXVM_PROFILE_NAME, "rxlean") != 0) return 3;
    if (strstr(rxvm_excluded_caps_string(), "NET_TLS") == NULL) return 4;
    if (strstr(rxvm_excluded_caps_string(), "REFLECTION") == NULL) return 5;

    ctx = rxvml_create(NULL, 0);
    if (!ctx) return 10;
    if (rxvml_load_module_file(ctx, argv[1]) <= 0) return 11;
    arg = rxvml_value_new(ctx);
    if (!arg) return 12;
    rxvml_set_int(arg, INT64_C(2147483659));
    if (rxvml_call_procedure_descriptor(
            ctx, "rxsig1|leanembed.twice|.int|x=.int", 1, &arg, &res) != 0 || !res) {
        return 13;
    }
    if (rxvml_to_int(ctx, res, &out) != 0 || out != INT64_C(4294967318)) return 14;
    rxvml_value_free(res);
    rxvml_value_free(arg);
    rxvml_destroy(ctx);
    puts("LIBRXLEAN_EMBED_OK");
    return 0;
}
`;

const [assembler, vm, library, cc, root, gen, ...flags] = process.argv.slice(2);
const rxas = resolve(assembler), rxlean = resolve(vm), archive = resolve(library);
const source = root ? resolve(root) : resolve(__dirname, '../..');
const generated = gen ? resolve(gen) : resolve(dirname(rxlean), '../generated');
for (const path of [rxas, rxlean, archive]) assert(fs.statSync(path).isFile(), 'missing ' + path);
const env = process.env;
const version = run([rxlean, '-v'], env).out;
for (const marker of ['profile: rxlean', 'NET_TLS', 'REFLECTION']) assert(version.includes(marker), version);

const work = fs.mkdtempSync(join(tmpdir(), 'crexx-rxlean-qa-'));
try {
    const stem = join(work, 'graceful');
    const image = assemble(rxas, stem, GRACEFUL_RXAS, env, false);
    const line = run([rxlean, '--no-autoload', stem], env).out.trim();
    assert(line.startsWith('GRACEFUL_OK|caught=4|profile=rxlean|dec=') && line.includes('CORE DECIMAL FS_IO') &&
        line.includes('NET_TLS CONCURRENCY REFLECTION CLOCK'), line);
    const stdlib = join(dirname(rxlean), 'library.rxbin');
    if (fs.existsSync(stdlib)) assert.equal(run([rxlean, stem, stdlib], env).out.trim(), line);

    const bytes = fs.readFileSync(image);
    assert.equal(bytes.subarray(0, 8).toString(), 'cReXx008');
    assert.equal(bytes.readUInt32LE(12), 0);
    for (const [name, offset, value] of [['stale_007', 7, 55], ['bad_reserved', 12, 1]]) {
        const copy = Buffer.from(bytes);
        copy[offset] = value;
        const path = join(work, name + '.rxbin');
        fs.writeFileSync(path, copy);
        run([rxlean, '--no-autoload', path], env, undefined, true);
    }
    const decimal = join(work, 'dec_pack');
    assemble(rxas, decimal, DECIMAL_REGRESSION_RXAS, env, false);
    oracle(run([rxlean, '--no-autoload', decimal], env).out);

    if (cc && process.platform !== 'win32') {
        const module = assemble(rxas, join(work, 'embed_mod'), EMBED_RXAS, env, false);
        const file = join(work, 'embed_consumer.c'), exe = join(work, 'embed_consumer');
        fs.writeFileSync(file, EMBED_C);
        run([cc, ...flags, '-std=c99', '-DCREXX_VM_SINGLE_THREADED=1', '-DCREXX_VM_COMPACT=1',
            '-DCREXX_VM_NO_SOCKETS=1', '-DCREXX_VM_NO_CLOCK=1', '-DCREXX_VM_NO_REFLECTION=1',
            '-I' + generated, ...['interpreter', 'interpreter/rxvml', 'binutils/include', 'platform']
                .map(dir => '-I' + join(source, dir)), file, archive, '-lm', '-o', exe], env);
        assert.equal(run([exe, module], env).out.trim(), 'LIBRXLEAN_EMBED_OK');
    }
} finally { fs.rmSync(work, {recursive: true}); }
console.log('RXLEAN_GRACEFUL_CAPS_PASS|rxlean=' + basename(rxlean) + '|lib=' + basename(archive));

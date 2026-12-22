'use strict';

const {test} = require('node:test');
const assert = require('node:assert/strict');
const fs = require('node:fs');
const path = require('node:path');
const {spawnSync} = require('node:child_process');
const {create, cleanup} = require('../../tools/qa_workspace.cjs');
const vmSuite = require('../qa-vm-suite.cjs');
const ownerAsan = require('../qa-owner-asan.cjs');

const REPO = path.resolve(__dirname, '../..');

test('previewing a VM export needs no producer and cannot authorize execution', () => {
    const options = {explicitOwners: ['vm'], platform: 'linux', runTool: () => assert.fail('ran a tool')};
    const preview = ownerAsan.executeOwnerAsan({...options, dryRun: true, exportVmSuiteTo: 'planned-suite'});
    const args = preview.commands[0].args;
    assert.equal(args[args.indexOf('--vm-suite') + 1], 'planned-suite');
    assert.equal(args[args.indexOf('--vm-suite-digest') + 1], '<digest-from-export>');
    for (const vmSuiteDigest of ['', '<digest-from-export>']) {
        assert.throws(() => ownerAsan.executeOwnerAsan({...options, vmSuiteDir: 'planned-suite', vmSuiteDigest}),
            /sealed suite and expected digest/);
    }
});

test('M4 handwritten VM qualification oracle and owner-only ASan preserve all SAN gates and enforce Linux leaks=on', () => {
    // 1. Handwritten oracle contract check
    const oracle = vmSuite.loadHandwrittenOracle();
    assert.equal(oracle.data.suite, 'vm-qual-rxbin-v1');
    assert.equal(oracle.data.oraclePolicy, 'handwritten-independent-contract-expectations');
    assert.ok(oracle.data.cases.length >= 5);
    assert.ok(oracle.data.forbiddenDiagnosticPatterns.includes('ERROR: AddressSanitizer:'));
    assert.ok(oracle.data.forbiddenDiagnosticPatterns.includes('ERROR: LeakSanitizer:'));

    // 2. Every single SAN-nnn gate in `tools/sanitizer-memory-tests.json` is preserved intact
    const policy = ownerAsan.loadMemoryPolicy();
    for (const requiredGate of [
        'SAN-001', 'SAN-002', 'SAN-003', 'SAN-004', 'SAN-005', 'SAN-006',
        'SAN-007', 'SAN-008', 'SAN-010', 'SAN-011', 'SAN-012', 'SAN-013',
        'SAN-014', 'SAN-015', 'SAN-016', 'SAN-017',
        'legacy-keyaccess', 'legacy-tcpreceive', 'legacy-parser-tools'
    ]) {
        assert.ok(Array.isArray(policy.regressions[requiredGate]) && policy.regressions[requiredGate].length > 0,
            `missing required SAN regression gate ${requiredGate}`);
    }
    assert.ok(policy.external_regressions['SAN-009'], 'SAN-009 external regression gate must remain recorded');

    // 3. Linux LeakSanitizer (`leaks=on`, `build-leaks=on`) is mandatory and fail-closed
    const linuxDefault = ownerAsan.resolveLeakPolicy('linux');
    assert.equal(linuxDefault.leaks, 'on');
    assert.equal(linuxDefault.buildLeaks, 'on');
    assert.throws(() => ownerAsan.resolveLeakPolicy('linux', {leaks: 'off'}), /Refusing to disable LeakSanitizer on Linux/);
    assert.throws(() => ownerAsan.resolveLeakPolicy('linux', {buildLeaks: 'off'}), /Refusing to disable LeakSanitizer on Linux/);

    const macDefault = ownerAsan.resolveLeakPolicy('macos');
    assert.equal(macDefault.leaks, 'off');
    assert.match(macDefault.platformLimit, /AppleClang macOS LSan unsupported/);

    // 4. Pure-Rexx B/G/C/L, examples, docs, and CI script edits do NOT trigger native ASan rebuilds
    const pureRexxPlan = ownerAsan.planOwnerAsan({
        changedFiles: [
            'lib/rxfnsg/rexx/llm.crexx',
            'langtools/rxas/llrxas.crexx',
            'examples/hello.rexx',
            'docs/README.md',
            'scripts/crexx-dev.cjs'
        ],
        platform: 'linux'
    });
    assert.equal(pureRexxPlan.requiresNativeAsan, false);
    assert.deepEqual(pureRexxPlan.selectedOwners, []);
    assert.deepEqual(ownerAsan.buildRunnerCommands(pureRexxPlan), []);

    // 5. Native C compiler edit instruments ONLY `compiler` (`SAN-003`..`SAN-012`), NOT `vm` or `providers`
    const compilerPlan = ownerAsan.planOwnerAsan({
        changedFiles: ['compiler/rxcp_val_check.c'],
        platform: 'linux'
    });
    assert.equal(compilerPlan.requiresNativeAsan, true);
    assert.deepEqual(compilerPlan.selectedOwners, ['compiler']);
    assert.equal(compilerPlan.useRxvmPhase, false);
    assert.equal(compilerPlan.runVmQualSuite, false);
    assert.ok(compilerPlan.activeSanGates.includes('SAN-003'));
    assert.ok(compilerPlan.activeSanGates.includes('SAN-008'));
    const compilerCmds = ownerAsan.buildRunnerCommands(compilerPlan, {
        ordinaryDir: '/tmp/ord',
        asanDir: '/tmp/asan'
    });
    assert.equal(compilerCmds.length, 1);
    assert.equal(compilerCmds[0].step, 'owner-components-asan');
    assert.ok(compilerCmds[0].args.includes('--leaks') && compilerCmds[0].args[compilerCmds[0].args.indexOf('--leaks') + 1] === 'on');

    // 6. Native VM edit selects `vm` (`--phase rxvm --vm-suite ...` inside ASan receiver lifetime + `vm_regressions` `SAN-002`!)
    const vmPlan = ownerAsan.planOwnerAsan({
        changedFiles: ['interpreter/rxvm_int.c'],
        platform: 'linux'
    });
    assert.deepEqual(vmPlan.selectedOwners, ['vm']);
    assert.equal(vmPlan.useRxvmPhase, true);
    assert.equal(vmPlan.runVmQualSuite, true);
    assert.ok(vmPlan.activeSanGates.includes('SAN-002'));
    assert.ok(vmPlan.activeSanGates.includes('SAN-016'));
    const vmCmds = ownerAsan.buildRunnerCommands(vmPlan, {
        ordinaryDir: '/tmp/ord',
        asanDir: '/tmp/asan',
        vmFixturesDir: '/tmp/fixtures',
        vmSuiteDir: '/tmp/vm-suite', vmSuiteDigest: 'a'.repeat(64)
    });
    assert.deepEqual(vmCmds.map(c => c.step), ['rxvm-paired-asan', 'owner-components-asan']);
    assert.ok(vmCmds[0].args.includes('--vm-suite') && vmCmds[0].args[vmCmds[0].args.indexOf('--vm-suite') + 1] === '/tmp/vm-suite');
    assert.ok(vmCmds[0].args.includes('--vm-fixtures') && vmCmds[0].args[vmCmds[0].args.indexOf('--vm-fixtures') + 1] === '/tmp/fixtures');
    assert.equal(vmCmds.some(c => c.args.some(a => a.includes('asan-runtime'))), false, 'must never reference deleted post-rxvm ordinaryDir/asan-runtime');

    // `tools/asan-run.sh` CLI contract: documents `--vm-suite` and rejects `--vm-suite` outside `--phase rxvm`
    const helpRes = spawnSync('bash', [path.join(REPO, 'tools/asan-run.sh'), '--help'], {encoding: 'utf8'});
    assert.equal(helpRes.status, 0);
    assert.match(helpRes.stdout, /--vm-suite DIR/);
    const badPhaseRes = spawnSync('bash', [path.join(REPO, 'tools/asan-run.sh'), '--phase', 'ctest', '--vm-suite', '/tmp/suite'], {encoding: 'utf8'});
    assert.notEqual(badPhaseRes.status, 0);
    assert.match(badPhaseRes.stderr, /VM package controls require --phase rxvm/);

    assert.ok(vmCmds[0].args.includes('a'.repeat(64)));
    assert.ok(vmCmds[1].args.includes('owners'));
    assert.throws(()=>ownerAsan.buildRunnerCommands(vmPlan,{vmSuiteDir: 'untrusted'}), /expected digest/);
    assert.ok(ownerAsan.classifyPathOwners('interpreter/CMakeLists.txt').includes('vm'));
    assert.ok(ownerAsan.classifyPathOwners('interpreter/tests/vm_qual/smoke.crexx').includes('vm'));
    assert.ok(ownerAsan.classifyPathOwners('lib/plugins/precomp/native.c').includes('native_precomp'));
    const asm = ownerAsan.planOwnerAsan({changedFiles:['assembler/CMakeLists.txt'],platform:'linux'});
    assert.ok(asm.componentTests.includes('rxasintoverflowpositive'));
    assert.ok(asm.componentTests.includes('rxasintoverflownegative'));
    const providers = ownerAsan.planOwnerAsan({explicitOwners:['providers'],platform:'linux'});
    assert.ok(providers.useRxvmPhase);
    assert.ok(!providers.componentTests.includes('rxvml_utf_boundaries'));
    // 7. Shared `binutils/` C edit expands safely to all dependent native owners
    const sharedPlan = ownerAsan.planOwnerAsan({
        changedFiles: ['binutils/src/rxbin_read.c'],
        platform: 'linux'
    });
    for (const expectedOwner of ['native_support', 'compiler', 'assembler', 'linker', 'disassembler', 'vm', 'providers']) {
        assert.ok(sharedPlan.selectedOwners.includes(expectedOwner), `missing dependent owner ${expectedOwner}`);
    }
});

test('M4 qa-vm-suite enforces RXBIN008 magic, zero host paths, tamper/contract/oracle fail-closed checks, and ASan diagnostic rejection', t => {
    const root = create();
    t.after(() => cleanup(root));

    // 1. Portable RXBIN scanner rejects invalid magic and embedded host paths
    const badMagic = path.join(root, 'bad_magic.rxbin');
    fs.writeFileSync(badMagic, 'NOT_RX08_PAYLOAD_BYTES');
    assert.throws(() => vmSuite.scanPortableRxbin(badMagic, 'bad_magic.rxbin'), /Invalid or incompatible RXBIN008 header/);

    const leakedPath = path.join(root, 'leaked.rxbin');
    fs.writeFileSync(leakedPath, Buffer.concat([
        Buffer.from('cReXx008\0\0\0\0\0\0\0\0'),
        Buffer.from('/Users/developer/secret-build/vm_qual.crexx')
    ]));
    assert.throws(() => vmSuite.scanPortableRxbin(leakedPath, 'leaked.rxbin'), /Non-portable embedded host path/);

    // A sealed v1 suite always contains seven distinct entry points and its library.
    const oracle = vmSuite.loadHandwrittenOracle();
    const oraclePath = path.join(root, 'windows-expected.json');
    fs.writeFileSync(oraclePath, fs.readFileSync(vmSuite.ORACLE_PATH, 'utf8').replace(/\r?\n/g, '\r\n'));
    assert.equal(vmSuite.loadHandwrittenOracle(oraclePath).sha256, oracle.sha256);
    const short = {...oracle.data, cases: oracle.data.cases.slice(0, -1)};
    fs.writeFileSync(path.join(root, 'short.json'), JSON.stringify(short));
    assert.throws(() => vmSuite.loadHandwrittenOracle(path.join(root, 'short.json')), /Malformed/);
    const sha256 = buf => require('node:crypto').createHash('sha256').update(buf).digest('hex');
    const suiteDir = path.join(root, 'sealed');
    fs.mkdirSync(suiteDir);
    const image = Buffer.from('cReXx00801234567portable-bytecode-payload');
    const files = {};
    assert.equal(oracle.data.cases.length, 7);
    for (const name of ['library.rxbin', ...oracle.data.cases.map(tc => tc.entry)]) {
        fs.writeFileSync(path.join(suiteDir, name), image);
        files[name] = sha256(image);
    }
    const manifest = {
        schema: 1, suite: 'vm-qual-rxbin-v1', rxbin: '008', producerProfile: 'linux-x86_64',
        oracleSha256: oracle.sha256, catalogue: sha256('catalogue'),
        contracts: {rxfs: sha256('rxfs'), rxhash: sha256('rxhash')}, files
    };
    function seal(changes = {}) {
        const bytes = JSON.stringify({...manifest, ...changes});
        fs.writeFileSync(path.join(suiteDir, vmSuite.MANIFEST_NAME), bytes);
        return sha256(bytes);
    }
    for (const missing of ['test_context_output.rxbin', 'test_initializer_lineage.rxbin', 'library.rxbin']) {
        const partial = {...files};
        delete partial[missing];
        assert.throws(() => vmSuite.inspectSuite(suiteDir, {digest: seal({files: partial})}), /inventory/);
    }
    assert.throws(() => vmSuite.inspectSuite(suiteDir, {digest: seal({contracts: {}})}), /RXPA contracts/);
    assert.throws(() => vmSuite.inspectSuite(suiteDir, {digest: seal({oracleSha256: '0'.repeat(64)})}), /oracle mismatch/);
    const suiteDigest = seal();
    assert.equal(vmSuite.inspectSuite(suiteDir, {digest: suiteDigest, oraclePath}).digest, suiteDigest);
    assert.throws(() => vmSuite.inspectSuite(suiteDir, {digest: '0'.repeat(64)}), /Untrusted VM suite manifest digest/);
    fs.writeFileSync(path.join(suiteDir, 'library.rxbin'), Buffer.concat([image, Buffer.from('tampered')]));
    assert.throws(() => vmSuite.inspectSuite(suiteDir, {digest: suiteDigest}), /Corrupt VM suite member/);
    fs.writeFileSync(path.join(suiteDir, 'library.rxbin'), image);

    const fakeBuild = path.join(root, 'receiver-build');
    const bin = path.join(fakeBuild, 'bin');
    fs.mkdirSync(bin, {recursive: true});
    const exe = process.platform === 'win32' ? '.exe' : '';
    for (const vm of ['rxbvm', 'rxtvm']) fs.writeFileSync(path.join(bin, vm + exe), vm);
    const calls = [];
    const mock = (program, args, {env}) => {
        const tool = path.basename(program, '.exe');
        calls.push(tool);
        const success = (stdout = '', stderr = '') => ({status: 0, stdout: Buffer.from(stdout), stderr: Buffer.from(stderr)});
        if (tool === 'llrxascataloggen' || tool === 'rxpa-contract') {
            fs.writeFileSync(args.at(-1), tool === 'llrxascataloggen' ? 'catalogue' : args[2]);
            return success();
        }
        if (tool === 'rxforge') return success();
        const forge = tool === 'forge_qual_bin';
        if (!forge) assert.ok(['rxbvm', 'rxtvm'].includes(tool), 'Unexpected consumer tool ' + tool);
        const tc = oracle.data.cases.find(c => forge ? c.forgeEligible : c.entry === args[2]);
        if (forge || args[0] === '--jit') {
            assert.equal(env.CREXX_RXVM_JIT_AUTO_STATS, '1');
            if (!forge) assert.equal(env.CREXX_RXVM_JIT_HOT_THRESHOLD, '1');
            const stats = forge ? 'aot_procs=1 batches=0 procs=0' : 'aot_procs=0 batches=1 procs=1';
            return success(tc.stdout, '[rxvm_jit_auto] ' + stats + ' root_calls=2 failed_batches=0\r\n');
        }
        assert.equal(args[0], '--no-jit');
        return success(tc.stdout, tc.stderr);
    };
    const verify = options => vmSuite.verifySuite({
        suiteDir, buildDir: fakeBuild, digest: suiteDigest, oraclePath, runSpawn: mock, ...options
    });
    assert.throws(() => verify({digest: ''}), /requires the expected manifest digest/);
    assert.throws(() => verify(), /requires llrxascataloggen/);
    for (const tool of ['llrxascataloggen', 'rxpa-contract']) fs.writeFileSync(path.join(bin, tool + exe), tool);
    for (const plugin of ['rxfs.rxplugin', 'rx_hash.rxplugin']) fs.writeFileSync(path.join(bin, plugin), plugin);
    assert.throws(() => verify({testJit: true}), /required receiver rxvm_jit_orc/);
    fs.writeFileSync(path.join(bin, 'librxvm_jit_orc.dll'), 'MinGW backend');
    assert.throws(() => verify({testForge: true}), /required receiver rxforge/);
    fs.writeFileSync(path.join(bin, 'rxforge' + exe), 'rxforge');
    assert.throws(() => verify({testForge: true}), /required receiver VM static link archives/);
    for (const name of ['librxvml.a', 'librxpashim.a']) fs.writeFileSync(path.join(bin, name), name);
    assert.throws(() => verify({digest: seal({catalogue: sha256('other')})}), /Incompatible RXAS/);
    assert.throws(() => verify({digest: seal({contracts: {...manifest.contracts, rxhash: sha256('other')}})}), /Incompatible RXPA rxhash/);
    seal();
    calls.length = 0;
    const result = verify({testJit: true, testForge: true});
    assert.equal(result.executedCases.length, 7);
    assert.equal(result.contractsVerified, true);
    assert.deepEqual(Object.keys(result.jit), result.engines);
    assert.equal(result.forgeAot.executed, true);
    assert.equal(result.compilerInvocationsOnConsumer, 0);
    for (const vm of result.engines) assert.equal(calls.filter(tool => tool === vm).length, 8);
    function alterStats(mode, replacement) {
        return (program, args, opts) => {
            const result = mock(program, args, opts);
            if (mode === 'JIT' ? args[0] === '--jit' : path.basename(program, '.exe') === 'forge_qual_bin') {
                result.stderr = Buffer.from(replacement);
            }
            return result;
        };
    }
    assert.throws(() => verify({testJit: true, runSpawn: alterStats('JIT', '')}), /No JIT execution statistics/);
    assert.throws(() => verify({testJit: true, runSpawn: alterStats('JIT',
        '[rxvm_jit_auto] procs=2 root_calls=0 failed_batches=0 batches=1 aot_procs=0\n')}), /No successful JIT native entry/);
    assert.throws(() => verify({testForge: true, runSpawn: alterStats('AOT',
        '[rxvm_jit_auto] procs=1 root_calls=2 failed_batches=0 batches=1 aot_procs=1\n')}), /No successful AOT native entry/);
    assert.throws(() => verify({testJit: true, runSpawn: alterStats('JIT',
        '==1234==ERROR: LeakSanitizer: detected memory leaks\n')}), /Forbidden diagnostic 'ERROR: LeakSanitizer:'/);

    // An ASan receiver build MUST never silently substitute normal plugins from contractToolsDir!
    const fakeAsanBuild = path.join(root, 'asan-receiver-missing-plugin');
    fs.mkdirSync(path.join(fakeAsanBuild, 'bin'), {recursive: true});
    fs.writeFileSync(path.join(fakeAsanBuild, 'bin/rxbvm' + exe), 'asan-vm-b');
    fs.writeFileSync(path.join(fakeAsanBuild, 'bin/rxtvm' + exe), 'asan-vm-t');
    fs.writeFileSync(path.join(fakeAsanBuild, 'bin/crexx_native_cflags'), '-fsanitize=address -g\n');
    const normalHostWithPlugin = path.join(root, 'normal-host');
    fs.mkdirSync(path.join(normalHostWithPlugin, 'bin'), {recursive: true});
    fs.writeFileSync(path.join(normalHostWithPlugin, 'bin/rxfs.rxplugin'), 'normal-uninstrumented-plugin');
    fs.writeFileSync(path.join(normalHostWithPlugin, 'bin/rx_hash.rxplugin'), 'normal-uninstrumented-hash');
    assert.throws(() => vmSuite.verifySuite({
        suiteDir,
        buildDir: fakeAsanBuild,
        contractToolsDir: normalHostWithPlugin,
        digest: suiteDigest,
        oraclePath,
        runSpawn: () => ({status: 0, stdout: Buffer.from('MINI_OK\n'), stderr: Buffer.alloc(0)})
    }), /missing instrumented rxfs\.rxplugin/);
});

test('M4 real producers seal vm-qual-rxbin-v1 once and execute relocated bytecode across concrete VMs against handwritten expected.json', t => {
    const debugBuild = path.join(REPO, 'cmake-build-debug');
    const exe = process.platform === 'win32' ? '.exe' : '';
    const needed = ['rxc', 'rxas', 'rxlink', 'rxbvm', 'llrxascataloggen', 'rxpa-contract']
        .map(n => path.join(debugBuild, 'bin', n + exe));
    if (!needed.every(p => fs.existsSync(p)) || !fs.existsSync(path.join(debugBuild, 'bin/library.rxbin'))) {
        t.skip('Local cmake-build-debug producer binaries not present');
        return;
    }

    const root = create();
    t.after(() => cleanup(root));
    const sealedDir = path.join(root, 'vm-qual-sealed');
    // Simulate independent `<overlay>/host` producer and `<overlay>/fixtures` donor (bytecode-only, no bin/rxbvm)
    const fixturesOnlyDonor = path.join(root, 'fixtures-donor');
    fs.mkdirSync(path.join(fixturesOnlyDonor, 'interpreter'), {recursive: true});
    assert.throws(() => vmSuite.exportSuite({
        producerDir: debugBuild, donorBuildDir: fixturesOnlyDonor, outputDir: sealedDir
    }), /Missing required VM donor fixture/);
    for (const rel of ['interpreter/test_context_output.rxbin', 'interpreter/test_initializer_lineage.rxbin']) {
        fs.copyFileSync(path.join(debugBuild, rel), path.join(fixturesOnlyDonor, rel));
    }

    // A partial donor must never displace the complete producer during verification.
    fs.mkdirSync(path.join(fixturesOnlyDonor, 'bin'), {recursive: true});
    fs.writeFileSync(path.join(fixturesOnlyDonor, 'bin', 'rxbvm' + exe), 'not an executable');
    const exported = vmSuite.exportSuite({
        producerDir: debugBuild,
        donorBuildDir: fixturesOnlyDonor,
        outputDir: sealedDir,
        verifyAfterExport: true
    });
    assert.equal(exported.ok, true);
    assert.match(exported.digest, /^[0-9a-f]{64}$/);
    for (const reqFile of [
        'library.rxbin',
        'vm_qual_opcodes_types.rxbin',
        'vm_qual_opcodes_types-linked.rxbin',
        'vm_qual_memory_lifetime-linked.rxbin',
        'vm_qual_signals_unwind-linked.rxbin',
        'vm_qual_rxpa_address.rxbin',
        'test_context_output.rxbin', 'test_initializer_lineage.rxbin'
    ]) {
        assert.ok(Object.hasOwn(exported.manifest.files, reqFile), `missing sealed member ${reqFile}`);
    }

    // Relocate sealed suite to a completely separate directory and verify on both rxbvm and rxtvm with 0 compiler invocations!
    const relocatedDir = path.join(root, 'relocated-consumer-input');
    fs.cpSync(sealedDir, relocatedDir, {recursive: true});

    const hasBackend = ['librxvm_jit_orc.so', 'rxvm_jit_orc.so', 'librxvm_jit_orc.dylib',
        'rxvm_jit_orc.dll', 'librxvm_jit_orc.dll'].some(n => fs.existsSync(path.join(debugBuild, 'bin', n)));

    const verified = vmSuite.verifySuite({
        suiteDir: relocatedDir,
        buildDir: debugBuild,
        contractToolsDir: debugBuild,
        digest: exported.digest,
        testJit: hasBackend,
        testForge: hasBackend
    });
    assert.equal(verified.ok, true);
    assert.equal(verified.contractsVerified, true);
    assert.equal(verified.compilerInvocationsOnConsumer, 0);
    assert.equal(verified.executedCases.length, 7);
    assert.ok(verified.executedCases.includes('saa_private_context_isolation'));
    assert.ok(verified.executedCases.includes('module_initializer_lineage'));
    if (hasBackend) {
        for (const vm of verified.engines) {
            assert.ok(verified.jit[vm].rootCalls > 0);
            assert.ok(verified.jit[vm].procedures > 0);
        }
        assert.ok(verified.forgeAot.rootCalls > 0);
        assert.equal(verified.forgeAot.batches, 0);
        assert.equal(verified.forgeAot.executed, true, `expected rxforge AOT link & run to succeed via receiver VM archives, got ${JSON.stringify(verified.forgeAot)}`);
    }
    assert.ok(verified.executedCases.includes('opcodes_types_unlinked'));
    assert.ok(verified.executedCases.includes('opcodes_types_linked'));
    assert.ok(verified.executedCases.includes('memory_lifetime_linked'));
    assert.ok(verified.executedCases.includes('signals_unwind_linked'));
    assert.ok(verified.executedCases.includes('rxpa_providers_unlinked'));
});

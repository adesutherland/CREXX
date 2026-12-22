'use strict';

const {test} = require('node:test');
const assert = require('node:assert/strict');
const fs = require('node:fs');
const path = require('node:path');
const {execFileSync} = require('node:child_process');
const {create, cleanup} = require('../../tools/qa_workspace.cjs');
const dev = require('../crexx-dev.cjs');

const REPO = path.resolve(__dirname, '../..');

function buildSyntheticBootstrapBundle(destDir, contract) {
    const exe = process.platform === 'win32' ? '.exe' : '';
    const srcC = path.join(destDir, '_stub_src');
    const bldC = path.join(destDir, '_stub_bld');
    fs.mkdirSync(srcC, {recursive: true});
    fs.writeFileSync(path.join(srcC, 'stub.c'), [
        '#include <stdio.h>',
        '#include <string.h>',
        'int main(int argc, char **argv){',
        '  if(argc > 1 && strcmp(argv[1], "-h") == 0){ puts("cREXX Compiler stub"); return 0; }',
        '  for(int i = 1; i < argc; i++){',
        '    if(strstr(argv[i], "broken.crexx")){ fprintf(stderr, "2:5 #SYNTAX_ERROR\\n"); return 2; }',
        '  }',
        '  const char *out = NULL;',
        '  for(int i = 1; i < argc; i++){ if(strcmp(argv[i], "-o") == 0 && i + 1 < argc) out = argv[++i]; }',
        '  if(!out && argc == 3 && !strstr(argv[1], ".rxbin")) out = argv[2];',
        '  if(!out && argc == 2 && !strstr(argv[1], ".rxbin")) out = argv[1];',
        '  if(out){',
        '    int is_rxc = strstr(argv[0], "rxc") && !strstr(argv[0], "rxcpack");',
        '    int is_rxas = strstr(argv[0], "rxas") != NULL;',
        '    int is_rxlink = strstr(argv[0], "rxlink") != NULL;',
        '    char buf[1024];',
        '    if(is_rxc){',
        '      snprintf(buf, sizeof(buf), "%s.rxas", out);',
        '      FILE *f = fopen(buf, "wb");',
        '      if(f){ fprintf(f, ".autoload\\n\\"rxfnsb.upper\\"=\\".autoload\\" \\"library\\"\\n\\"rxfnsb.substr\\"=\\".autoload\\" \\"library\\"\\n"); fclose(f); }',
        '      return 0;',
        '    }',
        '    if(is_rxas || is_rxlink){',
        '      if(strstr(out, ".rxbin")) snprintf(buf, sizeof(buf), "%s", out);',
        '      else snprintf(buf, sizeof(buf), "%s.rxbin", out);',
        '      FILE *f = fopen(buf, "wb"); if(f){ fprintf(f, "RXBIN\\n"); fclose(f); }',
        '      return 0;',
        '    }',
        '    FILE *f = fopen(out, "wb"); if(f){ fprintf(f, "OUT\\n"); fclose(f); }',
        '    return 0;',
        '  }',
        '  if(argc > 1){',
        '    if(strstr(argv[1], "hello")) { puts("hello cRexx world!"); return 0; }',
        '    if(strstr(argv[1], "public_level_g") || strstr(argv[1], "driver_level_g")) { puts("42"); return 0; }',
        '    if(strstr(argv[1], "library_import")) { puts("BCD"); return 0; }',
        '    if(strstr(argv[1], "levelbtut1")) { printf("Hello Level B\\nlength=4\\n"); return 0; }',
        '  }',
        '  puts("app-run-ok");',
        '  return 0;',
        '}'
    ].join('\n') + '\n');
    fs.writeFileSync(path.join(srcC, 'CMakeLists.txt'), [
        'cmake_minimum_required(VERSION 3.24)',
        'project(stub_host C)',
        'add_executable(stub stub.c)'
    ].join('\n') + '\n');
    execFileSync('cmake', ['-S', srcC, '-B', bldC, '-G', 'Ninja', '-DCMAKE_BUILD_TYPE=Release'], {stdio: 'pipe'});
    execFileSync('ninja', ['-C', bldC, 'stub'], {stdio: 'pipe'});
    const stubBin = path.join(bldC, 'stub' + exe);

    const bundle = path.join(destDir, 'bootstrap-source');
    const shaLines = [];
    for (const rel of contract.files) {
        const dst = path.join(bundle, rel);
        fs.mkdirSync(path.dirname(dst), {recursive: true});
        if (rel.startsWith('bin/') && !rel.includes('/', 4) && !rel.endsWith('.rxbin') && !rel.endsWith('.rexx') && !rel.endsWith('.rxplugin')) {
            fs.copyFileSync(stubBin, dst);
            fs.chmodSync(dst, 0o755);
        } else {
            fs.writeFileSync(dst, 'payload-for-' + rel + '\n');
        }
        const sha = dev.parseBootstrapManifest
            ? require('node:crypto').createHash('sha256').update(fs.readFileSync(dst)).digest('hex')
            : '';
        shaLines.push(`SHA256=${sha}  ${rel}`);
    }
    fs.writeFileSync(path.join(bundle, 'bootstrap.manifest'), [...contract.header, ...shaLines, ''].join('\n'));
    fs.rmSync(srcC, {recursive: true});
    fs.rmSync(bldC, {recursive: true});
    return {bundle, stubBin};
}

test('CMakePresets.json lists all four laptop workflows while keeping plain source builds as default', t => {
    const out = execFileSync('cmake', ['--list-presets'], {cwd: REPO, encoding: 'utf8'});
    for (const preset of ['docs', 'app-fast', 'lib-dev', 'compiler-debug']) {
        assert.match(out, new RegExp(`"${preset}"`), `missing preset ${preset}`);
    }
    const presets = JSON.parse(fs.readFileSync(path.join(REPO, 'CMakePresets.json')));
    // Docs needs configure + CTest only. A build preset without targets
    // here would schedule every default product and bootstrap target.
    const targets = Object.fromEntries(presets.buildPresets.map(p => [p.name, p.targets]));
    assert.deepEqual(targets, {
        'app-fast': ['crexx-examples'],
        'lib-dev': ['library', 'classlib', 'rxfnsg', 'rxfnsc'],
        'compiler-debug': ['rxc', 'rxas', 'rxlink', 'rxbvm']
    });
    const appTests = presets.testPresets.find(p => p.name === 'app-fast');
    assert.equal(appTests.filter.include.label, '^qa-applications$');
    const cli = path.join(REPO, 'scripts', 'crexx-dev.cjs');
    const plan = JSON.parse(execFileSync(process.execPath, [
        cli, 'compiler-debug', '--target', 'rxc', 'rxas', 'rxlink', '--plan', '--json',
        '--build-dir', path.join(REPO, 'cmake-build-compiler', 'plan-only')
    ], {cwd: REPO}));
    assert.deepEqual(plan.sections.cmakeAndNinjaTargets.targets, ['rxc', 'rxas', 'rxlink']);

    // Verify plain unconfigured `cmake -S <dir> -B <build>` remains a pure source build with empty CREXX_BOOTSTRAP_DIR
    const root = create();
    t.after(() => cleanup(root));
    const src = path.join(root, 'plain-src'), bld = path.join(root, 'plain-bld');
    fs.mkdirSync(src, {recursive: true});
    fs.writeFileSync(path.join(src, 'tool.c'), 'int main(void){return 0;}\n');
    fs.writeFileSync(path.join(src, 'CMakeLists.txt'), [
        'cmake_minimum_required(VERSION 3.24)',
        'project(default_source_check C)',
        'set(CREXX_VERSION_CORE "1.0.0")',
        'set(CREXX_THREADED_VM_SUPPORTED OFF)',
        'set(CREXX_MESSAGE_CATALOGS)',
        'set(CMAKE_SOURCE_DIR "' + REPO.replaceAll('\\', '/') + '")',
        'include("' + path.join(REPO, 'cmake/CrexxToolDependencies.cmake').replaceAll('\\', '/') + '")',
        'include("' + path.join(REPO, 'cmake/CrexxBootstrap.cmake').replaceAll('\\', '/') + '")',
        'add_executable(rxc tool.c)',
        'crexx_resolve_producer(_resolved rxc)',
        'if(NOT _resolved STREQUAL "rxc")',
        '  message(FATAL_ERROR "Plain source build unexpectedly imported ${_resolved}")',
        'endif()'
    ].join('\n') + '\n');
    execFileSync('cmake', ['-S', src, '-B', bld, '-G', 'Ninja'], {stdio: 'pipe'});
});

test('both laptop prefixes retain the verified MinGW runtime DLL inventory', t => {
    const root = create();
    t.after(() => cleanup(root));
    const cacheRoot = path.join(root, 'cache');
    // Exercise the install-time inventory extension on every test host.
    const runTool = (cmd, args, opts) => {
        const result = execFileSync(cmd, args, opts);
        if (cmd === 'cmake' && args.includes('-B'))
            fs.writeFileSync(path.join(args[args.indexOf('-B') + 1], 'mingw.txt'), '1');
        return result;
    };
    const contract = dev.probeHostContract(REPO, {runTool});
    const dll = 'bin/extra-runtime.dll';
    assert.ok(!contract.files.includes(dll));
    const {bundle} = buildSyntheticBootstrapBundle(root, {...contract, files: [...contract.files, dll].sort()});
    dev.populateHostCacheFromBootstrap(bundle, {cacheRoot, runTool});
    for (const name of ['current', 'current-stage1']) {
        const prefix = path.join(cacheRoot, name);
        assert.deepEqual(fs.readFileSync(path.join(prefix, dll)), fs.readFileSync(path.join(bundle, dll)));
        assert.ok(dev.verifyBootstrapPrefix(prefix, {contract}).files.includes(dll));
    }
    fs.appendFileSync(path.join(bundle, dll), 'corrupted');
    assert.throws(() => dev.populateHostCacheFromBootstrap(bundle, {cacheRoot, runTool}), /SHA-256 mismatch/);
    dev.verifyBootstrapPrefix(path.join(cacheRoot, 'current'), {contract});
});

test('fetch-tools enforces provenance, complete inventory, symlink ban and Host ABI match, and rejects missing/corrupt/partial bundles', t => {
    const root = create();
    t.after(() => cleanup(root));
    const contract = dev.probeHostContract(REPO, {jit: false});
    const {bundle} = buildSyntheticBootstrapBundle(root, contract);
    const cacheRoot = path.join(root, 'cmake-build-host-cache');

    // 1. Offline without cache fails closed without network calls
    let networkCalled = false;
    const forbidNetRun = (cmd, args, opts) => {
        if (cmd === 'gh' || cmd === 'oras') {
            networkCalled = true;
            throw Error('unexpected network tool call');
        }
        return execFileSync(cmd, args, opts);
    };
    assert.throws(() => dev.fetchTools({root: REPO, cacheRoot, offline: true, runTool: forbidNetRun}), /Offline mode requested/);
    assert.equal(networkCalled, false);

    // 2. Partial bundle (missing one file) fails closed before touching cacheRoot/current
    const missingTarget = path.join(bundle, 'bin/rxfs.rxplugin');
    const savedFsBytes = fs.readFileSync(missingTarget);
    fs.unlinkSync(missingTarget);
    assert.throws(() => dev.fetchTools({root: REPO, cacheRoot, fromBootstrap: bundle}), /partial\/missing bin\/rxfs\.rxplugin/);
    assert.equal(fs.existsSync(path.join(cacheRoot, 'current')), false);
    fs.writeFileSync(missingTarget, savedFsBytes);

    // 3. Corrupted binary bytes fail SHA-256 verification
    fs.writeFileSync(missingTarget, 'tampered-bytes');
    assert.throws(() => dev.fetchTools({root: REPO, cacheRoot, fromBootstrap: bundle}), /Corrupt host bootstrap file bin\/rxfs\.rxplugin/);
    fs.writeFileSync(missingTarget, savedFsBytes);

    // 4. Unexpected unlisted file fails closed
    const rogue = path.join(bundle, 'bin/rogue-helper');
    fs.writeFileSync(rogue, 'unlisted');
    assert.throws(() => dev.fetchTools({root: REPO, cacheRoot, fromBootstrap: bundle}), /Unexpected unlisted file/);
    fs.unlinkSync(rogue);

    // 5. Symlinked file inside bundle fails closed (Unix/macOS)
    if (process.platform !== 'win32') {
        const sym = path.join(bundle, 'bin/sym-tool');
        fs.symlinkSync(missingTarget, sym);
        assert.throws(() => dev.fetchTools({root: REPO, cacheRoot, fromBootstrap: bundle}), /Rejected symlink/);
        fs.unlinkSync(sym);
    }

    // 6. Incompatible Host ABI / OS / catalogue fingerprint fails closed
    const manifestFile = path.join(bundle, 'bootstrap.manifest');
    const goodManifest = fs.readFileSync(manifestFile, 'utf8');
    fs.writeFileSync(manifestFile, goodManifest.replace(/HOST_ABI=[^\n]+/, 'HOST_ABI=IncompatibleABI-999'));
    assert.throws(() => dev.fetchTools({root: REPO, cacheRoot, fromBootstrap: bundle}), /Incompatible host bootstrap HOST_ABI/);
    fs.writeFileSync(manifestFile, goodManifest);

    // 7. Valid bundle populates BOTH FORMAT=1 (`current`) and FORMAT=4 (`current-stage1`) + provenance.json
    const fetched = dev.fetchTools({root: REPO, cacheRoot, fromBootstrap: bundle, commit: 'a'.repeat(40)});
    assert.equal(fetched.ok, true);
    assert.ok(fs.existsSync(path.join(cacheRoot, 'current/bin/library.rxbin')));
    assert.equal(fs.existsSync(path.join(cacheRoot, 'current-stage1/bin/library.rxbin')), false, 'FORMAT=4 must omit library.rxbin so lib-dev rebuilds libraries cleanly');
    assert.ok(fs.existsSync(path.join(cacheRoot, 'provenance.json')));

    // 8. Offline verification succeeds with zero network traffic when cache is valid
    const offlineOk = dev.fetchTools({root: REPO, cacheRoot, offline: true, runTool: forbidNetRun});
    assert.equal(offlineOk.ok, true);
    assert.equal(offlineOk.reusedExistingCache, true);
    assert.equal(networkCalled, false);
});

test('cold/warm app-fast and lib-dev rebuild only edited Rexx targets without building compilers, support --plan, refresh and selected clean', t => {
    const root = create();
    t.after(() => cleanup(root));
    const contract = dev.probeHostContract(REPO, {jit: false});
    const {bundle} = buildSyntheticBootstrapBundle(root, contract);

    const workspace = path.join(root, 'ws');
    fs.mkdirSync(workspace, {recursive: true});
    const cacheRoot = path.join(workspace, 'cmake-build-host-cache');
    dev.fetchTools({root: REPO, cacheRoot, fromBootstrap: bundle, commit: 'b'.repeat(40)});

    // Create a real CMake project importing CrexxToolDependencies.cmake + CrexxBootstrap.cmake
    // If CREXX_BOOTSTRAP_DIR is NOT active, `rxc` builds from `fail_if_built.c` (which fails compilation!),
    // proving 100% that `app-fast` and `lib-dev` NEVER compile host compilers!
    const projSrc = path.join(workspace, 'proj');
    fs.mkdirSync(projSrc, {recursive: true});
    fs.writeFileSync(path.join(projSrc, 'fail_if_compiler_built.c'), '#error "Compiler should NEVER be compiled in app-fast or lib-dev!"\n');
    fs.writeFileSync(path.join(projSrc, 'ok_compiler.c'), 'int main(void){return 0;}\n');
    fs.writeFileSync(path.join(projSrc, 'app.crexx'), 'say "app-v1"\n');
    fs.writeFileSync(path.join(projSrc, 'rxfnsg.crexx'), 'say "rxfnsg-v1"\n');

    const threadedSupported = process.platform === 'win32' && !process.env.MSYSTEM ? 'OFF' : 'ON';
    const messagesDir = path.join(REPO, 'messages');
    const catalogs = fs.readdirSync(messagesDir).filter(f => f.endsWith('.msg')).sort().map(f => path.join(messagesDir, f).replaceAll('\\', '/')).join(';');
    fs.writeFileSync(path.join(projSrc, 'CMakeLists.txt'), [
        'cmake_minimum_required(VERSION 3.24)',
        'project(laptop_fast_paths C)',
        'enable_testing()',
        `set(CREXX_VERSION_CORE "${contract.versionCore}")`,
        `set(CREXX_THREADED_VM_SUPPORTED ${threadedSupported})`,
        `set(CREXX_MESSAGE_CATALOGS "${catalogs}")`,
        'set(CMAKE_SOURCE_DIR "' + REPO.replaceAll('\\', '/') + '")',
        'include("' + path.join(REPO, 'cmake/CrexxRxasCatalog.cmake').replaceAll('\\', '/') + '")',
        'include("' + path.join(REPO, 'cmake/CrexxBootstrapManifest.cmake').replaceAll('\\', '/') + '")',
        'include("' + path.join(REPO, 'cmake/CrexxToolDependencies.cmake').replaceAll('\\', '/') + '")',
        'include("' + path.join(REPO, 'cmake/CrexxBootstrap.cmake').replaceAll('\\', '/') + '")',
        'if(CREXX_BOOTSTRAP_DIR)',
        '  add_executable(rxc EXCLUDE_FROM_ALL fail_if_compiler_built.c)',
        '  add_executable(rxas EXCLUDE_FROM_ALL fail_if_compiler_built.c)',
        '  add_executable(rxbvm EXCLUDE_FROM_ALL fail_if_compiler_built.c)',
        'else()',
        '  add_executable(rxc ok_compiler.c)',
        '  add_executable(rxas ok_compiler.c)',
        '  add_executable(rxbvm ok_compiler.c)',
        'endif()',
        'crexx_add_tool_command(OUTPUT "${CMAKE_BINARY_DIR}/bin/rxfnsg.rxbin"',
        '  COMMAND $<TARGET_FILE:rxc> -o "${CMAKE_BINARY_DIR}/bin/rxfnsg" "${CMAKE_CURRENT_SOURCE_DIR}/rxfnsg.crexx"',
        '  COMMAND $<TARGET_FILE:rxas> -o "${CMAKE_BINARY_DIR}/bin/rxfnsg" "${CMAKE_BINARY_DIR}/bin/rxfnsg"',
        '  DEPENDS rxc rxas "${CMAKE_CURRENT_SOURCE_DIR}/rxfnsg.crexx" VERBATIM)',
        'add_custom_target(rxfnsg DEPENDS "${CMAKE_BINARY_DIR}/bin/rxfnsg.rxbin")',
        'crexx_add_tool_command(OUTPUT "${CMAKE_BINARY_DIR}/app.rxbin"',
        '  COMMAND $<TARGET_FILE:rxc> -o "${CMAKE_BINARY_DIR}/app" "${CMAKE_CURRENT_SOURCE_DIR}/app.crexx"',
        '  COMMAND $<TARGET_FILE:rxas> -o "${CMAKE_BINARY_DIR}/app" "${CMAKE_BINARY_DIR}/app"',
        '  DEPENDS rxc rxas "${CMAKE_CURRENT_SOURCE_DIR}/app.crexx" VERBATIM)',
        'add_custom_target(crexx-examples DEPENDS "${CMAKE_BINARY_DIR}/app.rxbin")',
        'crexx_resolve_producer(_vm rxbvm)',
        'add_test(NAME app_smoke_test COMMAND $<TARGET_FILE:${_vm}> "${CMAKE_BINARY_DIR}/app.rxbin")',
        'set_tests_properties(app_smoke_test PROPERTIES LABELS "smoke;essential" PASS_REGULAR_EXPRESSION "app-run-ok")'
    ].join('\n') + '\n');

    // 1. `--plan` is strictly read-only (does not create build directories) and emits CREXX_QA_SUMMARY_V1
    const appBuildDir = path.join(workspace, 'cmake-build-app');
    const libBuildDir = path.join(workspace, 'cmake-build-lib');
    const planReport = dev.executeWorkflow('app-fast', {
        root: REPO, sourceDir: projSrc, cacheRoot, buildDir: appBuildDir, offline: true, planOnly: true
    });
    assert.equal(planReport.ok, true);
    assert.equal(planReport.sections.downloadsAndHostTools.state, 'VERIFIED_HIT');
    assert.equal(fs.existsSync(appBuildDir), false, '--plan must not mutate disk');
    assert.match(dev.formatPlanText(planReport), /CREXX_QA_SUMMARY_V1/);

    // 2. Cold `app-fast` builds app.rxbin & passes CTest with 0 C compiles!
    const coldApp = dev.executeWorkflow('app-fast', {
        root: REPO, sourceDir: projSrc, cacheRoot, buildDir: appBuildDir,
        targets: ['crexx-examples'], testRegex: '^app_smoke_test$', offline: true
    });
    assert.equal(coldApp.counts.compiled, 0);
    assert.equal(coldApp.counts.links, 0);
    assert.equal(coldApp.counts.bytecode, 1);
    assert.equal(coldApp.testExecuted, true);

    // 3. Warm `app-fast` executes 0 actions!
    const warmApp = dev.executeWorkflow('app-fast', {
        root: REPO, sourceDir: projSrc, cacheRoot, buildDir: appBuildDir,
        targets: ['crexx-examples'], offline: true
    });
    assert.equal(warmApp.counts.compiled + warmApp.counts.links + warmApp.counts.bytecode, 0);

    // 4. Editing `app.crexx` rebuilds ONLY `app.rxbin` (1 bytecode action, 0 compiler C builds)!
    fs.writeFileSync(path.join(projSrc, 'app.crexx'), 'say "app-v2"\n');
    const editedApp = dev.executeWorkflow('app-fast', {
        root: REPO, sourceDir: projSrc, cacheRoot, buildDir: appBuildDir,
        targets: ['crexx-examples'], offline: true
    });
    assert.equal(editedApp.counts.compiled, 0);
    assert.equal(editedApp.counts.bytecode, 1);

    // 5. `lib-dev` (`FORMAT=4` Stage-1 compilers without stale library.rxbin) builds & edits `rxfnsg` with 0 compiler C builds!
    const coldLib = dev.executeWorkflow('lib-dev', {
        root: REPO, sourceDir: projSrc, cacheRoot, buildDir: libBuildDir,
        targets: ['rxfnsg'], offline: true
    });
    assert.equal(coldLib.counts.compiled, 0);
    assert.equal(coldLib.counts.bytecode, 1);
    fs.writeFileSync(path.join(projSrc, 'rxfnsg.crexx'), 'say "rxfnsg-v2"\n');
    const editedLib = dev.executeWorkflow('lib-dev', {
        root: REPO, sourceDir: projSrc, cacheRoot, buildDir: libBuildDir,
        targets: ['rxfnsg'], offline: true
    });
    assert.equal(editedLib.counts.compiled, 0);
    assert.equal(editedLib.counts.bytecode, 1);

    // 6. Corrupting a cached host file after fetch fails closed on next workflow invocation
    const cachedFs = path.join(cacheRoot, 'current/bin/rxfs.rxplugin');
    const origCachedFs = fs.readFileSync(cachedFs);
    fs.writeFileSync(cachedFs, 'corrupt-after-fetch');
    assert.throws(() => dev.executeWorkflow('app-fast', {
        root: REPO, sourceDir: projSrc, cacheRoot, buildDir: appBuildDir, targets: ['crexx-examples'], offline: true
    }), /Corrupt host bootstrap file/);
    fs.writeFileSync(cachedFs, origCachedFs);

    // 7. `refresh --tools` updates cache atomically without deleting `cmake-build-app` or `cmake-build-lib`
    const refreshed = dev.refreshWorkflow({
        root: REPO, cacheRoot, tools: true, fromBootstrap: bundle
    });
    assert.equal(refreshed.ok, true);
    assert.ok(fs.existsSync(appBuildDir) && fs.existsSync(libBuildDir));

    // 8. Selected `clean` removes ONLY the selected preset directory and leaves user `cmake-build-debug` untouched!
    const userDebugDir = path.join(workspace, 'cmake-build-debug');
    fs.mkdirSync(userDebugDir, {recursive: true});
    const cleanedApp = dev.cleanSelected('app-fast', {root: workspace});
    assert.deepEqual(cleanedApp.removed, [fs.realpathSync.native(workspace) + path.sep + 'cmake-build-app']);
    assert.equal(fs.existsSync(appBuildDir), false);
    assert.equal(fs.existsSync(libBuildDir), true, 'lib-dev directory must survive clean app-fast');
    assert.equal(fs.existsSync(cacheRoot), true, 'host cache must survive clean app-fast');
    assert.equal(fs.existsSync(userDebugDir), true, 'user cmake-build-debug must never be deleted by crexx-dev clean');

    dev.cleanSelected('all', {root: workspace});
    assert.equal(fs.existsSync(userDebugDir), true, 'user cmake-build-debug must survive clean all');

    // 9. Deliberate `compiler-debug` source workflow builds compilers directly from local C source without CREXX_BOOTSTRAP_DIR
    const compBuildDir = path.join(workspace, 'cmake-build-compiler');
    const compPlan = dev.executeWorkflow('compiler-debug', {
        root: REPO, sourceDir: projSrc, cacheRoot, buildDir: compBuildDir, targets: ['rxc', 'rxas', 'rxbvm'], planOnly: true
    });
    assert.equal(compPlan.sections.downloadsAndHostTools.state, 'SOURCE_DEFAULT');
    const compBuilt = dev.executeWorkflow('compiler-debug', {
        root: REPO, sourceDir: projSrc, cacheRoot, buildDir: compBuildDir, targets: ['rxc', 'rxas', 'rxbvm'], offline: true
    });
    assert.equal(compBuilt.counts.compiled, 3);
    assert.equal(compBuilt.counts.links, 3);

    // 10. Empty CTest selection MUST fail closed via `--no-tests=error`!
    assert.throws(() => dev.executeWorkflow('compiler-debug', {
        root: REPO, sourceDir: projSrc, cacheRoot, buildDir: compBuildDir,
        targets: [], testRegex: '^nonexistent_test_selector$', offline: true
    }), /Command failed: ctest/);

    // 11. `docs --offline` runs full tutorial output validation against FORMAT=1 host (`rxbvm`/`rxtvm` only, NO `rxvm` or `crexx`) AND requires nonempty CTest!
    dev.fetchTools({root: REPO, cacheRoot, fromBootstrap: bundle, commit: 'd'.repeat(40)});
    const exe = process.platform === 'win32' ? '.exe' : '';
    assert.equal(fs.existsSync(path.join(cacheRoot, 'current/bin/rxvm' + exe)), false, 'FORMAT=1 bootstrap must not contain rxvm');
    assert.equal(fs.existsSync(path.join(cacheRoot, 'current/bin/crexx' + exe)), false, 'FORMAT=1 bootstrap must not contain crexx');
    const docsBuildDir = path.join(workspace, 'cmake-build-docs');
    // Pre-populate stale CMakeCache.txt + CTestTestfile.cmake WITHOUT build.ninja (simulating a failed prior Generate)
    fs.mkdirSync(docsBuildDir, {recursive: true});
    fs.writeFileSync(path.join(docsBuildDir, 'CMakeCache.txt'), '# stale partial cache without build.ninja\n');
    fs.writeFileSync(path.join(docsBuildDir, 'CTestTestfile.cmake'), 'add_test(stale_only_test "/usr/bin/false")\n');
    const stalePlan = dev.executeWorkflow('docs', {
        root: REPO, sourceDir: projSrc, cacheRoot, buildDir: docsBuildDir, offline: true, planOnly: true
    });
    assert.equal(stalePlan.sections.cmakeAndNinjaTargets.configured, false);
    assert.match(stalePlan.sections.cmakeAndNinjaTargets.summary, /without build\.ninja/);

    const docsOk = dev.executeWorkflow('docs', {
        root: REPO, sourceDir: projSrc, cacheRoot, buildDir: docsBuildDir,
        testRegex: '^app_smoke_test$', offline: true
    });
    assert.ok(fs.existsSync(path.join(docsBuildDir, 'build.ninja')), 'docs must regenerate missing build.ninja instead of using stale CTest files');
    assert.equal(docsOk.ok, true);
    assert.equal(docsOk.compiledCompilers, 0);
    assert.equal(docsOk.testExecuted, true);
    assert.ok(docsOk.vmsTested.includes('rxbvm'));
    assert.ok(docsOk.verifiedSnippets.includes('levelbtut1'));

    // 12. Warm CMakeLists.txt changes are re-evaluated via `ninja build.ninja` BEFORE command audit and CTest!
    fs.appendFileSync(
        path.join(projSrc, 'CMakeLists.txt'),
        'add_test(NAME warm_added_doc_test COMMAND $<TARGET_FILE:${_vm}> "${CMAKE_BINARY_DIR}/app.rxbin")\n' +
        'set_tests_properties(warm_added_doc_test PROPERTIES PASS_REGULAR_EXPRESSION "app-run-ok")\n'
    );
    const warmDocsOk = dev.executeWorkflow('docs', {
        root: REPO, sourceDir: projSrc, cacheRoot, buildDir: docsBuildDir,
        testRegex: '^warm_added_doc_test$', offline: true
    });
    assert.equal(warmDocsOk.testExecuted, true);
});

test('real repository docs CTest and lib-dev rxfnsg ninja -t commands exclude Stage-0 rxfnsl and unwanted native compiler compiles', t => {
    const root = create();
    t.after(() => cleanup(root));
    const contract = dev.probeHostContract(REPO, {jit: true});
    const {bundle} = buildSyntheticBootstrapBundle(root, contract);
    const cacheRoot = path.join(root, 'cmake-build-host-cache');
    dev.fetchTools({root: REPO, cacheRoot, fromBootstrap: bundle, commit: 'c'.repeat(40)});

    // 1. Real repository `docs --offline` executes full tutorial validation AND real nonempty CTest (`rxunicode_contract_surface`, `gate_f_levelb_bridge_inspection`)
    const docsBuild = path.join(root, 'cmake-build-docs');
    const docsRes = dev.executeWorkflow('docs', {
        root: REPO, sourceDir: REPO, cacheRoot, buildDir: docsBuild, offline: true
    });
    assert.equal(docsRes.ok, true);
    assert.equal(docsRes.testExecuted, true);
    assert.equal(docsRes.counts.compiled, 0);

    // Verify Forge branch of CrexxPackExecutable.cmake selects rxlang-forge.o when LLVM JIT/Forge is available
    const docsCacheText = fs.readFileSync(path.join(docsBuild, 'CMakeCache.txt'), 'utf8');
    const docsRxlangCmds = execFileSync('ninja', ['-C', docsBuild, '-t', 'commands', 'rxlang'], {encoding: 'utf8'});
    if (/rxvm_jit_orc/.test(docsCacheText) || fs.existsSync(path.join(docsBuild, 'interpreter/rxvmplugin/jit_llvm'))) {
        assert.match(docsRxlangCmds, /rxlang-forge\.o/, 'Release Forge branch must select rxlang-forge.o');
    }

    // 2. Real repository `lib-dev` graph for `rxfnsg` inspected via `ninja -t commands`
    //    (configured with `-DCREXX_FORGE_DEBUG_TOOLS=OFF` so we also prove the non-Forge rxcpack branch of CrexxPackExecutable.cmake!):
    //    - 0 Stage-0 (`stage0/rxfnsb`, `stage0/rxfnsl`) or `langtools/bootstrap` commands!
    //    - 0 compiler/VM/binutils/_hash native compiles (only the 1 target `rxfs.c` provider compile imported by `rxfnsg/llm.crexx`)!
    const libBuild = path.join(root, 'cmake-build-lib');
    execFileSync('cmake', [
        '-S', REPO,
        '-B', libBuild,
        '-G', 'Ninja',
        '-DCMAKE_BUILD_TYPE=Debug',
        '-DBUILD_TESTING=ON',
        '-DCREXX_FORGE_DEBUG_TOOLS=OFF',
        '-DCREXX_LIBRARY_HOST_TOOLS=ON',
        '-DCREXX_BOOTSTRAP_DIR=' + path.join(cacheRoot, 'current-stage1').replaceAll('\\', '/'),
        '-DCREXX_BUILD_RESEARCH_COMPILERS=OFF',
        '-DENABLE_LLAMA=OFF',
        '-DENABLE_PARSER_MODE=OFF',
        '-DCREXX_ALLOW_NETWORK_DOWNLOADS=OFF'
    ], {stdio: 'pipe'});
    const inlineCheck = JSON.parse(execFileSync('ctest', ['--test-dir', libBuild,
        '--show-only=json-v1', '-R', '^rxfnsg_rxdas_inline_preserve_smoke$'], {encoding: 'utf8'}))
        .tests.find(t => t.name === 'rxfnsg_rxdas_inline_preserve_smoke');
    const disassembler = inlineCheck.command.find(arg => arg.startsWith('-DRXDAS=')).slice('-DRXDAS='.length);
    assert.equal(fs.realpathSync(disassembler), fs.realpathSync(path.join(cacheRoot, 'current-stage1',
        'bin', process.platform === 'win32' ? 'rxdas.exe' : 'rxdas')));
    const nonForgeRxlangCmds = execFileSync('ninja', ['-C', libBuild, '-t', 'commands', 'rxlang'], {encoding: 'utf8'});
    assert.match(nonForgeRxlangCmds, /rxcpack.*rxlang/, 'non-Forge branch must invoke rxcpack for rxlang.c');
    assert.doesNotMatch(nonForgeRxlangCmds, /rxlang-forge\.o/, 'non-Forge branch must not emit rxlang-forge.o');

    const rxfnsgClosure = dev.inspectTargetCommands(libBuild, ['rxfnsg']);
    assert.equal(rxfnsgClosure.stage0Commands, 0, 'lib-dev rxfnsg must not pull in Stage-0 rxfnsb/rxfnsl or rxlang_bootstrap');
    assert.equal(rxfnsgClosure.compilerProducerCommands, 0, 'lib-dev rxfnsg must not build compilers/assemblers/linkers/VMs');
    assert.ok(rxfnsgClosure.nativeCompiles <= 1, `expected <= 1 target provider C compile (rxfs.c), got ${rxfnsgClosure.nativeCompiles}: ${rxfnsgClosure.nativeCompileFiles.join(', ')}`);
    assert.doesNotThrow(() => dev.auditFastPathNoCompilerBuilds('lib-dev', libBuild, ['rxfnsg']));

    // Also verify `--plan` reports the full `ninja -t commands` closure even when CMake CONFIGURE_DEPENDS is touched!
    const libPlan = dev.executeWorkflow('lib-dev', {
        root: REPO, sourceDir: REPO, cacheRoot, buildDir: libBuild, targets: ['rxfnsg'], offline: true, planOnly: true
    });
    assert.equal(libPlan.sections.cmakeAndNinjaTargets.commandClosure.stage0Commands, 0);
    assert.ok(libPlan.sections.cmakeAndNinjaTargets.commandClosure.totalCommands > 100);

    // Exercise the full group. The array example alone does not depend on
    // the linked test fixtures for Lotto and Text Inspector.
    const app = path.join(root, 'cmake-build-app');
    execFileSync('cmake', ['--preset', 'app-fast', '-B', app,
        '-DCREXX_BOOTSTRAP_DIR=' + path.join(cacheRoot, 'current'),
        '-DCREXX_QA_IMPORT=' + path.join(cacheRoot, 'qa-import')
    ], {cwd: REPO, stdio: 'pipe'});
    const group = dev.auditFastPathNoCompilerBuilds('app-fast', app, ['crexx-examples']);
    assert.equal(group.stage0Commands, 0);
    assert.equal(group.compilerProducerCommands, 0);
    const listing = execFileSync('ctest', ['--test-dir', app, '-N', '-L', '^qa-applications$'], {encoding: 'utf8'});
    for (const name of ['example_array_formatting', 'example_pprint_exit', 'franz_lotto_surface_opt',
        'text_inspector_core_opt', 'text_inspector_tui_opt']) assert.ok(listing.includes(name), name);

    // Switch the same configured tree to source tools. Imported example
    // targets no longer exist, so even configuration catches stale bindings.
    dev.refreshWorkflow({root: REPO, sourceDir: REPO, buildDir: app, fromSource: 'app-fast'});
    const sourceCache = fs.readFileSync(path.join(app, 'CMakeCache.txt'), 'utf8');
    assert.doesNotMatch(sourceCache, /^CREXX_EXAMPLE_HOST_TOOLS:[^=]+=ON$/m);
    assert.doesNotMatch(sourceCache, /^CREXX_(?:BOOTSTRAP_DIR|QA_IMPORT):[^=]+=.+$/m);
    assert.throws(() => dev.refreshWorkflow({fromSource: 'docs', planOnly: true}), /Expected --from-source/);
});

test('network fetch-tools exercises real qa-package-exchange.cjs restore contract with dynamic Unix parser, private scratch, zero publication, and verified seed digests', {skip: process.platform === 'win32'}, t => {
    const root = create();
    t.after(() => cleanup(root));
    const pkg = require('../qa-package.cjs');
    const stage = require('../qa-stage.cjs');
    const seed = require('../qa-seed.cjs');
    const sha256Hex = buf => require('node:crypto').createHash('sha256').update(buf).digest('hex');

    const profile = dev.detectLocalProfile();
    const contract = dev.probeHostContract(REPO, {jit: true});
    const {bundle} = buildSyntheticBootstrapBundle(root, contract);
    const stubExe = path.join(bundle, 'bin/rxc');

    // Partition FORMAT=1 bundle into genuine `qa-package.cjs` `.tar.gz` archives (`HOST` + `bootstrap-tools`)
    const partsRoot = path.join(root, 'parts');
    const archivesRoot = path.join(root, 'registry-blobs');
    fs.mkdirSync(archivesRoot, {recursive: true});
    const hostKinds = ['boot-runtime', 'public-rxc', 'vm', 'bootstrap', 'toolchain-g0', 'libraries', 'product'];
    const hostFilesByKind = Object.fromEntries(hostKinds.map(k => [k, {}]));

    for (const rel of contract.files) {
        const owner = stage.hostKind(rel);
        const src = path.join(bundle, rel);
        const dst = path.join(partsRoot, owner, rel);
        fs.mkdirSync(path.dirname(dst), {recursive: true});
        fs.copyFileSync(src, dst);
        fs.chmodSync(dst, fs.statSync(src).mode & 0o777);
        hostFilesByKind[owner][rel] = sha256Hex(fs.readFileSync(dst));
    }
    for (const k of hostKinds) {
        const dir = path.join(partsRoot, k);
        fs.mkdirSync(dir, {recursive: true});
        fs.writeFileSync(path.join(dir, 'host.json'), JSON.stringify({
            header: contract.header,
            files: hostFilesByKind[k]
        }) + '\n');
    }
    // Satisfy `qa-package.cjs` `validate` & `qa-stage.cjs` `compose` invariants for toolchain-g0, libraries, product, bootstrap-tools
    for (const rel of ['L1/llsyntax.rxas', 'L2/llsyntax.rxas']) {
        const p = path.join(partsRoot, 'toolchain-g0', rel);
        fs.mkdirSync(path.dirname(p), {recursive: true});
        fs.writeFileSync(p, '; converged\n');
    }
    const bCmd = path.join(partsRoot, 'toolchain-g0', stage.B_COMMAND);
    fs.mkdirSync(path.dirname(bCmd), {recursive: true});
    fs.writeFileSync(bCmd, 'cReXx008-b\n');

    for (const libName of ['library', 'rxcexits', 'classlib', 'rxfnsc', 'rxfnsg', 'rxfnsl', 'llctarget', 'llccompiler', 'llcdynamic', 'llrexx', 'llcbrowser']) {
        const p = path.join(partsRoot, 'libraries/bin', libName + '.rxbin');
        if (!fs.existsSync(p)) {
            fs.mkdirSync(path.dirname(p), {recursive: true});
            fs.writeFileSync(p, 'cReXx008-' + libName + '\n');
        }
    }
    const cCmd = path.join(partsRoot, 'libraries', stage.C_COMMAND);
    fs.mkdirSync(path.dirname(cCmd), {recursive: true});
    fs.writeFileSync(cCmd, 'cReXx008-c\n');

    for (const prodTool of ['crexx', 'llrexx', 'rxdb', 'rxbuild', 'llperf']) {
        const p = path.join(partsRoot, 'product/bin', prodTool);
        if (!fs.existsSync(p)) {
            fs.mkdirSync(path.dirname(p), {recursive: true});
            fs.copyFileSync(stubExe, p);
            fs.chmodSync(p, 0o755);
        }
    }
    if (!profile.endsWith('arm64')) {
        for (const [k, list] of [['toolchain-g0', pkg.tools['toolchain-g0']], ['product', ['llperf', 'rxvme', 'rxc-c', 'llrexx']]]) {
            const isaFiles = {};
            for (const t of list) isaFiles['bin/' + t] = sha256Hex(fs.readFileSync(path.join(partsRoot, k, 'bin', t)));
            fs.writeFileSync(path.join(partsRoot, k, 'isa.json'), JSON.stringify({target: 'x86-64', files: isaFiles}) + '\n');
        }
    }

    // Also create `bootstrap-tools` seed package
    const btDir = path.join(partsRoot, 'bootstrap-tools');
    fs.mkdirSync(path.join(btDir, 'bin'), {recursive: true});
    const btFiles = {};
    for (const t of ['bin/rxc-boot', 'bin/rxas-boot']) {
        const dst = path.join(btDir, t);
        fs.copyFileSync(stubExe, dst);
        fs.chmodSync(dst, 0o755);
        btFiles[t] = sha256Hex(fs.readFileSync(dst));
    }
    fs.writeFileSync(path.join(btDir, 'host.json'), JSON.stringify({header: contract.header, files: btFiles}) + '\n');

    const dynamicParserSha = 'e'.repeat(40);
    const sourceCommitSha = 'f'.repeat(40);
    const savedEnv = {
        CREXX_QA_PROFILE: process.env.CREXX_QA_PROFILE,
        CREXX_QA_DSL_REVISION: process.env.CREXX_QA_DSL_REVISION,
        GITHUB_SHA: process.env.GITHUB_SHA
    };
    const archiveIndex = {};
    try {
        process.env.CREXX_QA_PROFILE = profile;
        process.env.CREXX_QA_DSL_REVISION = dynamicParserSha;
        process.env.GITHUB_SHA = sourceCommitSha;
        for (const k of [...hostKinds, 'bootstrap-tools']) {
            const tarPath = path.join(archivesRoot, k + '.tar.gz');
            pkg.pack(k, tarPath, path.join(partsRoot, k));
            archiveIndex[k] = {
                tarPath,
                digest: 'sha256:' + sha256Hex(fs.readFileSync(tarPath))
            };
        }
    } finally {
        for (const [k, v] of Object.entries(savedEnv)) {
            if (v === undefined) delete process.env[k];
            else process.env[k] = v;
        }
    }

    // Create hermetic `gh`, `oras`, and `git` wrappers on PATH to exercise real `qa-package-exchange.cjs` with zero network/publication
    const mockBin = path.join(root, 'mock-bin');
    const eventLog = path.join(root, 'exchange-events.jsonl');
    const indexFile = path.join(root, 'archive-index.json');
    fs.mkdirSync(mockBin, {recursive: true});
    fs.writeFileSync(indexFile, JSON.stringify(archiveIndex, null, 2));

    const writeWrapper = (name, jsBody) => {
        const scriptFile = path.join(mockBin, name + '.cjs');
        const shFile = path.join(mockBin, name);
        fs.writeFileSync(scriptFile, jsBody);
        fs.writeFileSync(shFile, `#!/bin/sh\nexec "${process.execPath}" "${scriptFile}" "$@"\n`);
        fs.chmodSync(shFile, 0o755);
    };

    writeWrapper('gh', `
        const fs = require('node:fs');
        const args = process.argv.slice(2);
        fs.appendFileSync(${JSON.stringify(eventLog)}, JSON.stringify({tool: 'gh', args, hasGhToken: Boolean(process.env.GH_TOKEN)}) + '\\n');
        if (args[0] === '--version') { console.log('gh version 2.60.0-hermetic'); process.exit(0); }
        if (args[0] === 'auth' && args[1] === 'token') { console.log('ephemeral-local-test-placeholder'); process.exit(0); }
        if (args[0] === 'api' && args[1] === 'user') { console.log('hermetic-actor'); process.exit(0); }
        if (args[0] === 'attestation' && args[1] === 'verify') {
            if (!fs.existsSync(args[2])) { console.error('missing subject ' + args[2]); process.exit(1); }
            console.log('verified'); process.exit(0);
        }
        console.error('unexpected gh args: ' + args.join(' '));
        process.exit(2);
    `);

    writeWrapper('git', `
        const fs = require('node:fs');
        const {spawnSync} = require('node:child_process');
        const args = process.argv.slice(2);
        if (args[0] === 'ls-remote') {
            fs.appendFileSync(${JSON.stringify(eventLog)}, JSON.stringify({tool: 'git-ls-remote', url: args[1]}) + '\\n');
            console.log('${dynamicParserSha}\\trefs/heads/develop');
            process.exit(0);
        }
        const res = spawnSync('/usr/bin/git', args, {stdio: 'inherit'});
        process.exit(res.status ?? 1);
    `);

    writeWrapper('oras', `
        const fs = require('node:fs');
        const path = require('node:path');
        const idx = JSON.parse(fs.readFileSync(${JSON.stringify(indexFile)}, 'utf8'));
        const args = process.argv.slice(2);
        if (process.env.GH_TOKEN) { console.error('GH_TOKEN must be stripped from oras env'); process.exit(98); }
        if (args[0] === 'push') { console.error('EXTERNAL PUBLICATION FORBIDDEN IN FETCH-TOOLS'); process.exit(99); }
        if (args[0] === 'version') { console.log('Version: 1.3.0-hermetic'); process.exit(0); }
        if (args[0] === 'login') {
            const stdin = fs.readFileSync(0, 'utf8').trim();
            fs.appendFileSync(${JSON.stringify(eventLog)}, JSON.stringify({
                tool: 'oras-login',
                op: process.env.OPERATION,
                hasStdin: stdin.length > 0,
                dockerCfgInRunnerTemp: (process.env.DOCKER_CONFIG || '').startsWith(process.env.RUNNER_TEMP || '/none')
            }) + '\\n');
            process.exit(0);
        }
        if (args[0] === 'resolve') {
            const m = /\\/qa-([a-z0-9-]+):/.exec(args[1]);
            const entry = m && idx[m[1]];
            if (!entry) { console.error('manifest unknown'); process.exit(1); }
            console.log(entry.digest);
            process.exit(0);
        }
        if (args[0] === 'pull') {
            const m = /\\/qa-([a-z0-9-]+)@(sha256:[0-9a-f]{64})$/.exec(args[1]);
            const outIdx = args.indexOf('--output');
            const outDir = args[outIdx + 1];
            const entry = m && idx[m[1]];
            if (!entry || entry.digest !== m[2]) { console.error('digest mismatch'); process.exit(1); }
            fs.mkdirSync(outDir, {recursive: true});
            fs.copyFileSync(entry.tarPath, path.join(outDir, m[1] + '.tar.gz'));
            process.exit(0);
        }
        console.error('unexpected oras args: ' + args.join(' '));
        process.exit(2);
    `);

    const cacheRoot = path.join(root, 'net-host-cache');
    const hermeticEnv = {
        ...process.env,
        PATH: mockBin + path.delimiter + (process.env.PATH || '')
    };
    delete hermeticEnv.GH_TOKEN;
    delete hermeticEnv.GITHUB_TOKEN;
    delete hermeticEnv.GITHUB_ACTOR;
    delete hermeticEnv.CREXX_QA_DSL_REVISION;
    delete hermeticEnv.REQUESTED_PARSER;
    // Simulate ambient CI env vars to prove fetchTools strips them and forces OPERATION=restore!
    hermeticEnv.GITHUB_REF = 'refs/heads/develop';
    hermeticEnv.GITHUB_WORKFLOW_REF = 'adesutherland/CREXX/.github/workflows/build.yml@refs/heads/develop';

    const netRes = dev.fetchTools({
        root: REPO,
        cacheRoot,
        commit: sourceCommitSha,
        env: hermeticEnv
    });
    assert.equal(netRes.ok, true);
    assert.ok(fs.existsSync(path.join(cacheRoot, 'current/bootstrap.manifest')));
    assert.ok(fs.existsSync(path.join(cacheRoot, 'current-stage1/bootstrap.manifest')));
    const provRaw = fs.readFileSync(path.join(cacheRoot, 'provenance.json'), 'utf8');
    assert.equal(provRaw.includes('ephemeral-local-test-placeholder'), false, 'no credential/placeholder may ever enter provenance.json');

    const events = fs.readFileSync(eventLog, 'utf8').trim().split('\n').map(l => JSON.parse(l));
    assert.ok(events.some(e => e.tool === 'git-ls-remote'), 'Unix parser revision must resolve dynamically via git ls-remote when unpinned');
    const loginEvt = events.find(e => e.tool === 'oras-login');
    assert.ok(loginEvt && loginEvt.op === 'restore' && loginEvt.hasStdin && loginEvt.dockerCfgInRunnerTemp);

    // Also prove verified digest forwarding enforces pinned seed digests in `seed.stage`!
    const unpackedSeedRoot = path.join(root, 'unpacked-seed');
    fs.mkdirSync(unpackedSeedRoot, {recursive: true});
    const savedProf = process.env.CREXX_QA_PROFILE;
    const savedDsl = process.env.CREXX_QA_DSL_REVISION;
    process.env.CREXX_QA_PROFILE = profile;
    process.env.CREXX_QA_DSL_REVISION = dynamicParserSha;
    try {
        pkg.unpack('bootstrap-tools', archiveIndex['bootstrap-tools'].tarPath, path.join(unpackedSeedRoot, 'bootstrap-tools'));
        const tempPolicyFile = path.join(root, 'temp-approved-seeds.json');
        const pinRecord = {
            key: pkg.sourceKey('bootstrap-tools'),
            digest: archiveIndex['bootstrap-tools'].digest,
            commit: sourceCommitSha,
            compatibility: seed.compatibility(profile, 'bootstrap-tools', REPO)
        };
        fs.writeFileSync(tempPolicyFile, JSON.stringify({schema: 1, profiles: {[profile]: {'bootstrap-tools': pinRecord}}}) + '\n');
        assert.throws(() => seed.stage({
            profile,
            kind: 'bootstrap-tools',
            packages: unpackedSeedRoot,
            output: path.join(root, 'bad-seed-out'),
            digests: {'bootstrap-tools': 'sha256:' + '0'.repeat(64)}
        }, {file: tempPolicyFile, root: REPO}), /approved bootstrap-tools was not restored/);
        seed.stage({
            profile,
            kind: 'bootstrap-tools',
            packages: unpackedSeedRoot,
            output: path.join(root, 'good-seed-out'),
            digests: {'bootstrap-tools': archiveIndex['bootstrap-tools'].digest}
        }, {file: tempPolicyFile, root: REPO});
        assert.ok(fs.existsSync(path.join(root, 'good-seed-out/bootstrap-tools/bootstrap.manifest')));
    } finally {
        if (savedProf === undefined) delete process.env.CREXX_QA_PROFILE;
        else process.env.CREXX_QA_PROFILE = savedProf;
        if (savedDsl === undefined) delete process.env.CREXX_QA_DSL_REVISION;
        else process.env.CREXX_QA_DSL_REVISION = savedDsl;
    }
});

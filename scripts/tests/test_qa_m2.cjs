'use strict';

const {test} = require('node:test');
const assert = require('node:assert/strict');
const fs = require('node:fs');
const os = require('node:os');
const path = require('node:path');
const {execFileSync, spawnSync} = require('node:child_process');
const {create, cleanup} = require('../../tools/qa_workspace.cjs');
const plan = require('../qa-plan.cjs');
const seed = require('../qa-seed.cjs');
const pkg = require('../qa-package.cjs');
const stage = require('../qa-stage.cjs');
const actions = require('../qa-actions.cjs');

const REPO = path.resolve(__dirname, '../..');

test('bootstrap-library seed isolates toolchain-g0 from ordinary product B edits without masking product library rebuilds', t => {
    const root = create();
    t.after(() => cleanup(root));
    const host = 'linux-x86_64';
    const env = {CREXX_QA_DSL_REVISION: 'a'.repeat(40), CREXX_QA_PROFILE: host};

    // Export, pack, unpack and stage bootstrap-library with all 6 required stage0/unlinked artifacts
    const fakeBuild = path.join(root, 'build');
    for (const rel of seed.BOOTSTRAP_LIBRARY_FILES) {
        const full = path.join(fakeBuild, rel);
        fs.mkdirSync(path.dirname(full), {recursive: true});
        fs.writeFileSync(full, 'stage0-payload-' + rel);
    }
    const localProfile = process.platform === 'darwin'
        ? 'macos-' + (process.arch === 'arm64' ? 'arm64' : 'x86_64')
        : process.platform === 'win32' ? 'windows-msvc' : 'linux-x86_64';
    const savedEnv = {...process.env};
    t.after(() => { process.env = savedEnv; });
    process.env.CREXX_QA_PROFILE = localProfile;
    process.env.CREXX_QA_DSL_REVISION = 'a'.repeat(40);
    process.env.CREXX_QA_SEED_MODE = 'source';

    const outDir = path.join(root, 'exported');
    fs.mkdirSync(outDir, {recursive: true});
    fs.writeFileSync(path.join(outDir, 'parser-revision'), 'a'.repeat(40) + '\n');
    seed.exportPair({profile: localProfile, kind: 'bootstrap-library', build: fakeBuild, output: outDir});
    const tar = path.join(outDir, 'bootstrap-library.tar.gz');
    assert.ok(fs.existsSync(tar));

    const packages = path.join(root, 'packages');
    fs.mkdirSync(packages, {recursive: true});
    pkg.unpack('bootstrap-library', tar, path.join(packages, 'bootstrap-library'));

    // Verify seed.stage validates digest, compatibility and all 6 files, and rejects tampered files
    const importDir = path.join(root, 'import');
    const pinDigest = 'sha256:' + 'e'.repeat(64);
    const policyFile = path.join(root, 'approved-seeds.json');
    const record = {
        key: 'd'.repeat(64),
        digest: pinDigest,
        commit: 'f'.repeat(40),
        compatibility: seed.compatibility(localProfile, 'bootstrap-library', REPO)
    };
    fs.writeFileSync(policyFile, JSON.stringify({
        schema: 1,
        profiles: {[localProfile]: {'bootstrap-library': record}}
    }, null, 2) + '\n');

    process.env.CREXX_QA_SEED_MODE = 'approved';
    assert.throws(() => seed.stage({
        profile: localProfile, kind: 'bootstrap-library', packages, output: importDir, digests: {}
    }, {file: policyFile, root: REPO}), /not restored/);

    const targetMember = path.join(packages, 'bootstrap-library/stage0/rxfnsb/stage0/library.rxbin');
    const origBytes = fs.readFileSync(targetMember);
    fs.writeFileSync(targetMember, 'corrupted');
    assert.throws(() => seed.stage({
        profile: localProfile, kind: 'bootstrap-library', packages, output: importDir, digests: {'bootstrap-library': pinDigest}
    }, {file: policyFile, root: REPO}), /changed bootstrap-library member/);
    fs.writeFileSync(targetMember, origBytes);

    seed.stage({
        profile: localProfile, kind: 'bootstrap-library', packages, output: importDir, digests: {'bootstrap-library': pinDigest}
    }, {file: policyFile, root: REPO});
    for (const rel of seed.BOOTSTRAP_LIBRARY_FILES) {
        assert.equal(fs.readFileSync(path.join(importDir, 'bootstrap-library', rel), 'utf8'), 'stage0-payload-' + rel);
    }

    // Selective invalidation check:
    // With bootstrap-library pinned, an ordinary product B edit (`lib/rxfnsb/rexx/wordrep.crexx`)
    // MUST NOT invalidate `toolchain-g0`, `bootstrap-tools` or `bootstrap-library`,
    // and MUST genuinely invalidate `libraries`, `forge`, `product` and `fixtures`!
    const pinnedPin = (_h, k) => (k === 'bootstrap-tools' || k === 'bootstrap-library')
        ? {key: plan.hash('pin-' + k), digest: 'sha256:' + plan.hash('dig-' + k)}
        : null;
    const keyWith = (k, editedFile, pinFn = pinnedPin) => plan.sourceKey(
        k, host, editedFile ? ['100644 blob ' + plan.hash('edited') + '\t' + editedFile] : [], env, pinFn
    );

    for (const untouched of ['dependencies', 'foundation', 'boot-runtime', 'bootstrap-tools',
        'bootstrap-library', 'vm', 'public-rxc', 'bootstrap', 'toolchain-g0', 'native']) {
        assert.equal(
            keyWith(untouched, 'lib/rxfnsb/rexx/wordrep.crexx'),
            keyWith(untouched, null),
            `${untouched} must stay unchanged on ordinary product B edit when bootstrap-library is pinned`
        );
    }
    for (const rebuilt of ['libraries', 'forge', 'product', 'fixtures']) {
        assert.notEqual(
            keyWith(rebuilt, 'lib/rxfnsb/rexx/wordrep.crexx'),
            keyWith(rebuilt, null),
            `${rebuilt} must genuinely invalidate on ordinary product B edit`
        );
    }

    // When unpinned (`() => null`), `toolchain-g0` honestly invalidates on `lib/rxfnsb/rexx/wordrep.crexx`
    assert.notEqual(
        keyWith('toolchain-g0', 'lib/rxfnsb/rexx/wordrep.crexx', () => null),
        keyWith('toolchain-g0', null, () => null)
    );
});

test('granular ownership spares unaffected packages across QA/staging scripts, RXPA helpers and compiler exits', () => {
    const env = {CREXX_QA_DSL_REVISION: 'a'.repeat(40)};
    const countChanged = editedFile => {
        let changed = 0;
        for (const p of plan.profiles) {
            for (const k of plan.kinds(p)) {
                const before = plan.sourceKey(k, p, [], env, () => null);
                const after = plan.sourceKey(k, p, ['100644 blob ' + plan.hash('new') + '\t' + editedFile], env, () => null);
                if (before !== after) changed++;
            }
        }
        return changed;
    };

    // QA, staging, retention, preflight, dev and test-mode scripts invalidate 0 of 67 packages
    for (const qaOnly of [
        'scripts/qa-stage.cjs', 'scripts/qa-package.cjs', 'scripts/qa-actions.cjs',
        'scripts/qa-preflight.cjs', 'scripts/qa-reuse.cjs', 'scripts/steward.cjs',
        'scripts/crexx-dev.cjs', 'cmake/CrexxQaPortable.cmake', 'cmake/CrexxTestModes.cmake',
        'CMakePresets.json', '.github/workflows/build.yml'
    ]) {
        assert.equal(countChanged(qaOnly), 0, `${qaOnly} should invalidate 0 packages`);
    }

    assert.equal(countChanged('cmake/CrexxQaFixtures.cmake'), 2);
    assert.equal(countChanged('driver/CMakeLists.txt'), 5);
    // compiler/exits only invalidates libraries + forge + product (5*3=15) + fixtures (2) = 17, sparing toolchain-g0!
    assert.equal(countChanged('compiler/exits/CMakeLists.txt'), 17);
    // rxpa/RXPluginFunction.cmake spares dependencies, foundation, boot-runtime, bootstrap-tools, vm, public-rxc (30 packages spared!)
    assert.equal(countChanged('rxpa/RXPluginFunction.cmake'), 37);
});

test('whole-product warm replay achieves zero compile/archive/link/bytecode actions, enforces consumer proof and catches edits/corruption', t => {
    const root = create(), src = path.join(root, 'src'), cache = path.join(root, 'cache');
    t.after(() => cleanup(root));
    fs.mkdirSync(path.join(src, 'imports'), {recursive: true});
    fs.mkdirSync(path.join(src, 'examples/functions/array-formatting'), {recursive: true});

    const rxpaCMake = path.join(REPO, 'rxpa/RXPluginFunction.cmake').replaceAll('\\', '/');
    const rxpaInclude = path.join(REPO, 'rxpa').replaceAll('\\', '/');
    fs.writeFileSync(path.join(src, 'lib.c'), '#include "lib.h"\nint core_val(void){return BASE_VAL;}\n');
    fs.writeFileSync(path.join(src, 'lib.h'), '#define BASE_VAL 11\n');
    fs.writeFileSync(path.join(src, 'tool.c'), [
        '#include <stdio.h>',
        '#include <string.h>',
        'int core_val(void);',
        'int main(int argc, char **argv){',
        '  if(argc > 1 && strcmp(argv[1], "-h") == 0){ puts("cREXX Compiler stub"); return 0; }',
        '  for(int i = 1; i < argc; i++){',
        '    if(strcmp(argv[i], "-c") == 0 && i + 1 < argc){',
        '      FILE *ctl = fopen(argv[i + 1], "rb"); if(!ctl) return 4;',
        '      char line[1024], outPath[1024] = {0};',
        '      while(fgets(line, sizeof(line), ctl)){',
        '        if(strncmp(line, "OUTPUT ", 7) == 0){',
        '          sscanf(line + 7, "%1000s", outPath);',
        '        }',
        '      }',
        '      fclose(ctl);',
        '      if(!outPath[0]) return 5;',
        '      char full[1040]; snprintf(full, sizeof(full), "%s.rxbin", outPath);',
        '      FILE *f = fopen(full, "wb"); if(!f) return 6; fprintf(f, "LINKED:%d\\n", core_val()); fclose(f);',
        '      return 0;',
        '    }',
        '    if(strcmp(argv[i], "-o") == 0 && i + 1 < argc){',
        '      const char *stem = argv[i + 1];',
        '      FILE *f = fopen(stem, "wb");',
        '      if(f){ fprintf(f, "RXBIN:%d\\n", core_val()); fclose(f); }',
        '      if(!strstr(stem, ".rxbin") && !strstr(stem, ".rxas")){',
        '        char buf[1024];',
        '        snprintf(buf, sizeof(buf), "%s.rxas", stem); f = fopen(buf, "wb"); if(f){ fprintf(f, "RXAS\\n"); fclose(f); }',
        '        snprintf(buf, sizeof(buf), "%s.rxbin", stem); f = fopen(buf, "wb"); if(f){ fprintf(f, "RXBIN\\n"); fclose(f); }',
        '      }',
        '      return 0;',
        '    }',
        '  }',
        '  puts("vm-exec-ok");',
        '  return 0;',
        '}'
    ].join('\n') + '\n');
    fs.writeFileSync(path.join(src, 'plug.c'), 'int rxpa_entry(void){return 9;}\n');
    fs.writeFileSync(path.join(src, 'app.crexx'), 'say "hello"\n');
    fs.writeFileSync(path.join(src, 'rxfnsg.crexx'), 'say "g-v1"\n');
    fs.writeFileSync(path.join(src, 'cmod.crexx'), 'say "cmod-v1"\n');
    fs.writeFileSync(path.join(src, 'imports/helper.crexx'), 'say "helper-v1"\n');
    fs.writeFileSync(path.join(src, 'examples/functions/array-formatting/array_formatting_example.crexx'), 'say "vm-exec-ok"\n');
    fs.writeFileSync(path.join(src, 'examples/functions/array-formatting/array_formatting_example.out'), 'vm-exec-ok\n');

    fs.writeFileSync(path.join(src, 'CMakeLists.txt'), [
        'cmake_minimum_required(VERSION 3.24)',
        'project(whole_product_reuse C)',
        'set(CMAKE_ARCHIVE_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin")',
        'set(CMAKE_LIBRARY_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin")',
        'set(CMAKE_RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin")',
        'add_library(crexx_rxpa_sdk INTERFACE)',
        'target_include_directories(crexx_rxpa_sdk INTERFACE "' + rxpaInclude + '")',
        'set(CREXX_RXPA_PLUGIN_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin")',
        'include("' + rxpaCMake + '")',
        'add_library(rxbin STATIC lib.c)',
        'add_library(platform STATIC lib.c)',
        'foreach(tool crexx rxc rxc-b rxc-c rxas rxlink rxbvm)',
        '  add_executable(${tool} tool.c)',
        '  target_link_libraries(${tool} PRIVATE rxbin platform)',
        'endforeach()',
        'foreach(p id _keyaccess _platform cstream fs sqlite vector _hash)',
        '  if(p STREQUAL "_hash")',
        '    add_dynamic_plugin_target(_hash PROVIDER_ID rx_hash NO_CONTRACT plug.c)',
        '    add_static_plugin_target(_hash PROVIDER_ID rx_hash plug.c)',
        '    add_rxpa_provider_package(_hash PROVIDER_ID rx_hash)',
        '  elseif(p STREQUAL "_platform")',
        '    add_dynamic_plugin_target(_platform PROVIDER_ID rxplatform NO_CONTRACT plug.c)',
        '    add_static_plugin_target(_platform PROVIDER_ID rxplatform plug.c)',
        '    add_rxpa_provider_package(_platform PROVIDER_ID rxplatform)',
        '  else()',
        '    add_dynamic_plugin_target(${p} NO_CONTRACT plug.c)',
        '    add_static_plugin_target(${p} plug.c)',
        '    add_rxpa_provider_package(${p})',
        '  endif()',
        'endforeach()',
        'foreach(img rxcexits classlib classlib_native rxfnsc rxfnsl)',
        '  add_custom_command(OUTPUT "${CMAKE_BINARY_DIR}/bin/${img}.rxbin"',
        '    COMMAND "$<TARGET_FILE:rxc>" -o "${CMAKE_BINARY_DIR}/bin/${img}.rxbin" "${CMAKE_CURRENT_SOURCE_DIR}/app.crexx"',
        '    DEPENDS rxc "${CMAKE_CURRENT_SOURCE_DIR}/app.crexx" VERBATIM)',
        '  add_custom_target(${img}_tgt DEPENDS "${CMAKE_BINARY_DIR}/bin/${img}.rxbin")',
        'endforeach()',
        // Exercise `file(GENERATE)` linker `.ctl` embedding absolute `${CMAKE_BINARY_DIR}` INPUT/OUTPUT paths across different build pathnames!
        'option(CTL_STRIP "Add STRIP SOURCE to library.ctl" OFF)',
        'set(_lib_member "${CMAKE_BINARY_DIR}/stage0/member.rxbin")',
        'add_custom_command(OUTPUT "${_lib_member}"',
        '  COMMAND "${CMAKE_COMMAND}" -E make_directory "${CMAKE_BINARY_DIR}/stage0"',
        '  COMMAND "$<TARGET_FILE:rxc>" -o "${_lib_member}" "${CMAKE_CURRENT_SOURCE_DIR}/app.crexx"',
        '  DEPENDS rxc "${CMAKE_CURRENT_SOURCE_DIR}/app.crexx" VERBATIM)',
        'set(_lib_ctl "${CMAKE_BINARY_DIR}/library_link_Release.ctl")',
        'set(_strip_line "")',
        'if(CTL_STRIP)',
        '  set(_strip_line "STRIP SOURCE\\n")',
        'endif()',
        'file(GENERATE OUTPUT "${_lib_ctl}" CONTENT "INPUT ${_lib_member}\\nINCLUDE app\\nPRESERVE INLINE\\n${_strip_line}OUTPUT ${CMAKE_BINARY_DIR}/bin/library\\n")',
        'add_custom_command(OUTPUT "${CMAKE_BINARY_DIR}/bin/library.rxbin"',
        '  COMMAND "$<TARGET_FILE:rxlink>" -c "${_lib_ctl}"',
        '  DEPENDS rxlink "${_lib_member}" "${_lib_ctl}" VERBATIM)',
        'add_custom_target(library_tgt DEPENDS "${CMAKE_BINARY_DIR}/bin/library.rxbin")',
        'add_custom_command(OUTPUT "${CMAKE_BINARY_DIR}/bin/rxfnsg.rxbin"',
        '  COMMAND "$<TARGET_FILE:rxc>" -o "${CMAKE_BINARY_DIR}/bin/rxfnsg.rxbin" "${CMAKE_CURRENT_SOURCE_DIR}/rxfnsg.crexx"',
        '  DEPENDS rxc "${CMAKE_CURRENT_SOURCE_DIR}/rxfnsg.crexx" VERBATIM)',
        'add_custom_target(rxfnsg DEPENDS "${CMAKE_BINARY_DIR}/bin/rxfnsg.rxbin")',
        'add_custom_command(OUTPUT "${CMAKE_BINARY_DIR}/custom-imports/cmod.rxbin"',
        '  COMMAND "${CMAKE_COMMAND}" -E make_directory "${CMAKE_BINARY_DIR}/custom-imports"',
        '  COMMAND "$<TARGET_FILE:rxc>" -o "${CMAKE_BINARY_DIR}/custom-imports/cmod.rxbin" "${CMAKE_CURRENT_SOURCE_DIR}/cmod.crexx"',
        '  DEPENDS rxc "${CMAKE_CURRENT_SOURCE_DIR}/cmod.crexx" VERBATIM)',
        'add_custom_target(cmod_tgt DEPENDS "${CMAKE_BINARY_DIR}/custom-imports/cmod.rxbin")',
        // Example consumer depends on rxfnsg AND cmod_tgt ONLY via phony targets, with BOTH build-tree and source-tree `-i` roots!
        'add_custom_command(OUTPUT "${CMAKE_BINARY_DIR}/example-artifacts/functions/array-formatting/arrayformatdemo.rxbin"',
        '  COMMAND "${CMAKE_COMMAND}" -E make_directory "${CMAKE_BINARY_DIR}/example-artifacts/functions/array-formatting"',
        '  COMMAND "$<TARGET_FILE:rxc>" -i "${CMAKE_BINARY_DIR}/custom-imports;${CMAKE_CURRENT_SOURCE_DIR}/imports" -o "${CMAKE_BINARY_DIR}/example-artifacts/functions/array-formatting/arrayformatdemo.rxbin" "${CMAKE_CURRENT_SOURCE_DIR}/app.crexx"',
        '  DEPENDS rxc rxfnsg cmod_tgt "${CMAKE_CURRENT_SOURCE_DIR}/app.crexx" VERBATIM)',
        'add_custom_target(stage-optional DEPENDS "${CMAKE_BINARY_DIR}/example-artifacts/functions/array-formatting/arrayformatdemo.rxbin")',
        'add_custom_target(stage-product DEPENDS crexx rxc rxc-b rxc-c rxas rxlink rxbvm',
        '  id _keyaccess _platform cstream fs _hash_provider_package sqlite_provider_package vector_provider_package',
        '  library_tgt rxcexits_tgt classlib_tgt classlib_native_tgt rxfnsg rxfnsc_tgt rxfnsl_tgt)'
    ].join('\n') + '\n');

    const coldDir = path.join(root, 'cold-path-alpha');
    const b = path.join(root, 'warm-path-beta');
    const targets = ['stage-product', 'stage-optional', 'sqlite', 'sqlite_static', 'vector', 'vector_static'];
    function configure(dirPath = b, extraArgs = []) {
        execFileSync('cmake', ['-S', src, '-B', dirPath, '-G', 'Ninja', '-DCMAKE_BUILD_TYPE=Release', ...extraArgs]);
        const cfg = {CMAKE_HOME_DIRECTORY: src};
        for (const m of fs.readFileSync(path.join(dirPath, 'CMakeCache.txt'), 'utf8').matchAll(/^(CMAKE_(?:C|CXX)_COMPILER):[^=]+=(.*)$/gm)) cfg[m[1]] = m[2];
        if (!cfg.CMAKE_CXX_COMPILER) cfg.CMAKE_CXX_COMPILER = cfg.CMAKE_C_COMPILER;
        fs.writeFileSync(path.join(dirPath, 'qa-fixture-config.json'), JSON.stringify(cfg));
        return actions.materialize(dirPath, cache);
    }

    // 1. Cold build at `cold-path-alpha` records nonzero compile, archive, link and bytecode producer counts
    assert.equal(configure(coldDir).length, 0);
    const coldRes = actions.buildTargets(coldDir, 4, targets);
    assert.ok(coldRes.compiled > 0 && coldRes.archives > 0 && coldRes.links > 0 && coldRes.bytecode > 0);
    const captured = actions.capture(coldDir, cache);
    assert.ok(captured.length >= 25);

    // 2. Warm build on a DIFFERENT pathname (`warm-path-beta`) normalizes `.ctl` INPUT/OUTPUT paths, restores all outputs, and proves 0 producers + real consumer execution!
    const restored = configure(b);
    assert.equal(restored.length, captured.length, 'all captured actions including .ctl linker rule must restore at a different pathname');
    const warmProof = actions.proveReuse(b, 4, targets);
    assert.equal(warmProof.compiled, 0);
    assert.equal(warmProof.archives, 0);
    assert.equal(warmProof.links, 0);
    assert.equal(warmProof.bytecode, 0);
    assert.ok(warmProof.cold.compiled > 0 && warmProof.cold.links > 0 && warmProof.cold.bytecode > 0);

    // 2b. Changing a flag inside `.ctl` (`-DCTL_STRIP=ON`) at another pathname MUST invalidate `bin/library.rxbin`!
    const ctlFlagDir = path.join(root, 'warm-path-gamma-strip');
    const ctlFlagRestored = configure(ctlFlagDir, ['-DCTL_STRIP=ON']);
    assert.ok(!ctlFlagRestored.includes('bin/library.rxbin'), 'changed flag in .ctl control file must invalidate linker output');

    // 3. Deleting or corrupting a restored dynamic plugin fails closed
    const sqlitePlugin = path.join(b, 'bin/rxsqlite.rxplugin');
    const sqliteBytes = fs.readFileSync(sqlitePlugin);
    fs.unlinkSync(sqlitePlugin);
    assert.throws(() => actions.proveReuse(b, 4, targets), /missing imported output/);
    fs.writeFileSync(sqlitePlugin, Buffer.concat([sqliteBytes, Buffer.from('bad')]));
    assert.throws(() => actions.proveReuse(b, 4, targets), /modified imported output/);
    fs.writeFileSync(sqlitePlugin, sqliteBytes);
    fs.renameSync(b, path.join(root, 'warm-tree'));

    // 4. Editing `rxfnsg.crexx` invalidates BOTH `rxfnsg.rxbin` AND `arrayformatdemo.rxbin` (via phony target `DEPENDS rxfnsg`), while C compiles/archives/links stay 0!
    fs.writeFileSync(path.join(src, 'rxfnsg.crexx'), 'say "g-v2-changed"\n');
    configure();
    const leafEdit = actions.buildTargets(b, 4, targets);
    assert.equal(leafEdit.compiled, 0);
    assert.equal(leafEdit.archives, 0);
    assert.equal(leafEdit.links, 0);
    assert.equal(leafEdit.bytecode, 2, 'both rxfnsg.rxbin and its phony-order-only consumer arrayformatdemo.rxbin must rebuild');
    actions.capture(b, cache);
    fs.renameSync(b, path.join(root, 'leaf-tree'));

    // 5. Editing `cmod.crexx` in an explicit `-i <buildDir>/custom-imports` phony target ALSO invalidates both `cmod.rxbin` and `arrayformatdemo.rxbin`!
    fs.writeFileSync(path.join(src, 'cmod.crexx'), 'say "cmod-v2-changed"\n');
    configure();
    const explicitBuildImportEdit = actions.buildTargets(b, 4, targets);
    assert.equal(explicitBuildImportEdit.compiled + explicitBuildImportEdit.archives + explicitBuildImportEdit.links, 0);
    assert.equal(explicitBuildImportEdit.bytecode, 2, 'both explicit -i phony producer cmod.rxbin and consumer arrayformatdemo.rxbin must rebuild');
    actions.capture(b, cache);
    fs.renameSync(b, path.join(root, 'explicit-i-tree'));

    // 6. Adding a new sibling file in a source-tree `-i` root invalidates the cached compiler action
    fs.writeFileSync(path.join(src, 'imports/extra.crexx'), 'say "new-sibling"\n');
    configure();
    const importRootEdit = actions.buildTargets(b, 4, targets);
    assert.equal(importRootEdit.compiled + importRootEdit.archives + importRootEdit.links, 0);
    assert.equal(importRootEdit.bytecode, 1);
    fs.renameSync(b, path.join(root, 'sibling-tree'));

    // 6. Incompatible ABI / system name falls back cleanly to a full source build (0 admitted actions)
    execFileSync('cmake', ['-S', src, '-B', b, '-G', 'Ninja', '-DCMAKE_BUILD_TYPE=Release']);
    const badCfg = JSON.parse(fs.readFileSync(path.join(root, 'warm-tree/qa-fixture-config.json'), 'utf8'));
    badCfg.CMAKE_SYSTEM_NAME = 'IncompatibleHostOS';
    fs.writeFileSync(path.join(b, 'qa-fixture-config.json'), JSON.stringify(badCfg));
    assert.equal(actions.materialize(b, cache).length, 0);
    const fallbackRes = actions.buildTargets(b, 4, ['rxbin', 'platform']);
    assert.ok(fallbackRes.compiled > 0 && fallbackRes.archives > 0);
});

test('repository Ninja graph deduplicates identical rxas.rxl grammar generation and retains imported provider edges', t => {
    const root = create();
    t.after(() => cleanup(root));

    // Configure real repo with a synthetic CREXX_QA_IMPORT supplying bootstrap-library + classlib_native + rxfnsc
    const fakeImport = path.join(root, 'qa-import');
    for (const rel of seed.BOOTSTRAP_LIBRARY_FILES) {
        const full = path.join(fakeImport, 'bootstrap-library', rel);
        fs.mkdirSync(path.dirname(full), {recursive: true});
        fs.writeFileSync(full, 'seed-' + rel);
    }
    for (const img of ['bin/classlib_native.rxbin', 'bin/rxfnsc.rxbin', 'bin/classlib.rxbin', 'bin/library.rxbin', 'bin/rxcexits.rxbin']) {
        const full = path.join(fakeImport, 'libraries', img);
        fs.mkdirSync(path.dirname(full), {recursive: true});
        fs.writeFileSync(full, 'imported-' + img);
    }

    const buildDir = path.join(root, 'repo-build');
    execFileSync('cmake', [
        '-S', REPO, '-B', buildDir, '-G', 'Ninja',
        '-DCMAKE_BUILD_TYPE=Release',
        '-DCREXX_BUILD_RESEARCH_COMPILERS=OFF',
        '-DENABLE_LLAMA=OFF',
        '-DENABLE_PARSER_MODE=OFF',
        '-DCREXX_ENABLE_JIT=OFF',
        '-DCREXX_ALLOW_NETWORK_DOWNLOADS=OFF',
        '-DCREXX_QA_IMPORT=' + fakeImport.replaceAll('\\', '/')
    ], {stdio: 'pipe'});

    const g = actions.graph(buildDir);

    // 1. Verify rxas.rxl runs generate.cmake ONCE across both stage0 and product rxfnsl/assemble
    const rxasGrammarGenerators = [...new Set(g.edges.values())].filter(e =>
        e.command.includes('langtools/cmake/generate.cmake') && e.command.includes('rxas.rxl'));
    assert.equal(rxasGrammarGenerators.length, 1, 'rxas.rxl must have exactly one shared source generator');
    assert.ok(g.edges.has('stage0/rxfnsl/assemble/llrxasgrammar.rxas'));
    assert.ok(g.edges.has('lib/rxfnsl/assemble/llrxasgrammar.rxas'));
    assert.match(g.edges.get('stage0/rxfnsl/assemble/llrxasgrammar.rxbin').command, /rxas-boot/);
    assert.doesNotMatch(g.edges.get('lib/rxfnsl/assemble/llrxasgrammar.rxbin').command, /rxas-boot/);

    // 2. Verify Stage-0 rxfnsb uses imported bootstrap-library (zero stage0/rxfnsb/rexx/*.crexx compile rules)
    const stage0BifCompiles = [...new Set(g.edges.values())].filter(e =>
        e.main.startsWith('stage0/rxfnsb/rexx/') && !e.main.endsWith('library-rexx.rxbin'));
    assert.equal(stage0BifCompiles.length, 0, 'imported bootstrap-library must skip 135 Stage-0 BIF compiles');

    // 3. Verify imported classlib_native and rxfnsc still depend on their native runtime .rxplugin providers
    const dot = execFileSync('ninja', ['-C', buildDir, '-t', 'graph', 'bin/classlib_native.rxbin', 'bin/rxfnsc.rxbin'], {
        encoding: 'utf8', maxBuffer: 64 << 20
    });
    for (const requiredPlugin of ['bin/rxid.rxplugin', 'bin/rx_keyaccess.rxplugin', 'bin/rxplatform.rxplugin', 'bin/rxcstream.rxplugin', 'bin/rxfs.rxplugin']) {
        assert.ok(dot.includes(`label="${requiredPlugin}"`), `imported library graph missing runtime provider ${requiredPlugin}`);
    }

    // The same six files must have actual Ninja producers on both routes.
    // A cold compile can leave an undeclared file that disappears on replay.
    execFileSync('cmake', ['-S', REPO, '-B', buildDir, '-UCREXX_QA_IMPORT'], {stdio: 'pipe'});
    const sourceGraph = actions.graph(buildDir);
    for (const file of seed.BOOTSTRAP_LIBRARY_FILES) {
        assert.ok(g.edges.has(file), 'missing imported seed member ' + file);
        assert.ok(sourceGraph.edges.has(file), 'missing source seed member ' + file);
        if (file.endsWith('.rxas'))
            assert.equal(sourceGraph.edges.get(file), sourceGraph.edges.get(file.replace(/\.rxas$/, '.rxbin')));
    }

    // 4. Verify CrexxBootstrap.cmake accepts FORMAT=4 host manifest (Stage-1 compilers without library.rxbin/rxcexits.rxbin)
    const fmt4Test = path.join(root, 'fmt4');
    fs.mkdirSync(fmt4Test, {recursive: true});
    const hostDir = path.join(fmt4Test, 'host');
    fs.mkdirSync(path.join(hostDir, 'bin/providers'), {recursive: true});
    fs.mkdirSync(path.join(hostDir, 'bin/messages'), {recursive: true});
    fs.writeFileSync(path.join(fmt4Test, 'CMakeLists.txt'), [
        'cmake_minimum_required(VERSION 3.24)',
        'project(fmt4_check C)',
        'set(CREXX_VERSION_CORE "1.0.0")',
        'set(CREXX_THREADED_VM_SUPPORTED OFF)',
        'set(CREXX_MESSAGE_CATALOGS)',
        'set(CMAKE_SOURCE_DIR "' + REPO.replaceAll('\\', '/') + '")',
        'include("' + path.join(REPO, 'cmake/CrexxToolDependencies.cmake').replaceAll('\\', '/') + '")',
        'include("' + path.join(REPO, 'cmake/CrexxBootstrap.cmake').replaceAll('\\', '/') + '")',
        'if(NOT TARGET crexx-host-rxc-b OR NOT TARGET crexx-host-rxas)',
        '  message(FATAL_ERROR "FORMAT=4 failed to import Stage-1 host compilers")',
        'endif()'
    ].join('\n') + '\n');
    // Populate minimal FORMAT=4 host files and inspect header generated by _crexx_bootstrap_inventory
    const probeDir = path.join(fmt4Test, 'probe');
    fs.writeFileSync(path.join(fmt4Test, 'probe.cmake'), [
        'cmake_minimum_required(VERSION 3.24)',
        'project(p C)',
        'set(CREXX_VERSION_CORE "1.0.0")',
        'set(CREXX_THREADED_VM_SUPPORTED OFF)',
        'set(CREXX_MESSAGE_CATALOGS)',
        'set(CMAKE_SOURCE_DIR "' + REPO.replaceAll('\\', '/') + '")',
        'include("' + path.join(REPO, 'cmake/CrexxRxasCatalog.cmake').replaceAll('\\', '/') + '")',
        'include("' + path.join(REPO, 'cmake/CrexxBootstrapManifest.cmake').replaceAll('\\', '/') + '")',
        'include("' + path.join(REPO, 'cmake/CrexxToolDependencies.cmake').replaceAll('\\', '/') + '")',
        'include("' + path.join(REPO, 'cmake/CrexxBootstrap.cmake').replaceAll('\\', '/') + '")',
        '_crexx_bootstrap_inventory(OFF)',
        'list(POP_FRONT _bootstrap_header)',
        'list(PREPEND _bootstrap_header "FORMAT=4")',
        'file(WRITE "${CMAKE_BINARY_DIR}/header.txt" "${_bootstrap_header}")'
    ].join('\n') + '\n');
    const probeSrc = path.join(fmt4Test, 'probe-src');
    fs.mkdirSync(probeSrc, {recursive: true});
    fs.copyFileSync(path.join(fmt4Test, 'probe.cmake'), path.join(probeSrc, 'CMakeLists.txt'));
    execFileSync('cmake', ['-S', probeSrc, '-B', probeDir, '-G', 'Ninja'], {stdio: 'pipe'});
    const headerLines = fs.readFileSync(path.join(probeDir, 'header.txt'), 'utf8').split(';');
    const exe = process.platform === 'win32' ? '.exe' : '';
    const fmt4Tools = [
        'rxc', 'rxc-boot', 'rxc-b', 'rxas', 'rxas-boot', 'rxlink', 'rxdas', 'rxcpack',
        'rxbvm', 'rxforge', 'rxlang', 'llrxascataloggen',
        'crexx-import-image', 'rxpa-contract', 'crexx-provider-package', 'crexx-contract'
    ].map(n => 'bin/' + n + exe).concat(['bin/providers/rx_hash.rxplugin', 'bin/rxfs.rxplugin']).sort();
    const shaLines = [];
    for (const rel of fmt4Tools) {
        const dst = path.join(hostDir, rel);
        fs.mkdirSync(path.dirname(dst), {recursive: true});
        fs.writeFileSync(dst, 'tool-' + rel, {mode: 0o755});
        shaLines.push('SHA256=' + plan.hash('tool-' + rel) + '  ' + rel);
    }
    fs.writeFileSync(path.join(hostDir, 'bootstrap.manifest'), [...headerLines, ...shaLines, ''].join('\n'));
    const res = spawnSync('cmake', ['-S', fmt4Test, '-B', path.join(fmt4Test, 'build'), '-G', 'Ninja', '-DCREXX_BOOTSTRAP_DIR=' + hostDir.replaceAll('\\', '/')], {encoding: 'utf8'});
    assert.equal(res.status, 0, res.stdout + res.stderr);
});

test('ordered (kind, version) layout pairs detect mismatched packageVersion bumps while preserving v1-only legacy keys', t => {
    const saved = {...plan.packageVersion};
    t.after(() => {
        for (const k of Object.keys(plan.packageVersion)) delete plan.packageVersion[k];
        Object.assign(plan.packageVersion, saved);
    });
    const env = {CREXX_QA_DSL_REVISION: 'a'.repeat(40)};
    const host = 'macos-arm64';

    // 1. Mismatched version bump regression (`toolchain-g0`=3, raising `libraries` 2 -> 3 must change `libraries`' own key)
    plan.packageVersion['toolchain-g0'] = 3;
    plan.packageVersion.libraries = 2;
    const libV2 = plan.sourceKey('libraries', host, [], env, () => null);
    const prodV2 = plan.sourceKey('product', host, [], env, () => null);

    plan.packageVersion.libraries = 3;
    const libV3 = plan.sourceKey('libraries', host, [], env, () => null);
    const prodV3 = plan.sourceKey('product', host, [], env, () => null);
    assert.notEqual(libV2, libV3, 'raising libraries 2 -> 3 under toolchain-g0=3 must change libraries sourceKey');
    assert.notEqual(prodV2, prodV3, 'raising libraries 2 -> 3 under toolchain-g0=3 must change downstream product sourceKey');

    // 2. Swapped version assignments `(3, 2)` vs `(2, 3)` must never collide
    plan.packageVersion['toolchain-g0'] = 2;
    plan.packageVersion.libraries = 3;
    const libSwapped = plan.sourceKey('libraries', host, [], env, () => null);
    assert.notEqual(libV2, libSwapped, '(toolchain-g0=3, libraries=2) must differ from (toolchain-g0=2, libraries=3)');

    // 3. v1-only closures omit `layout-versions` completely (legacy key compatibility)
    for (const k of Object.keys(plan.packageVersion)) plan.packageVersion[k] = 1;
    const foundationKey = plan.sourceKey('foundation', host, [], env, () => null);
    const expectedLegacyFoundation = plan.hash(JSON.stringify([
        'crexx-qa-v4', 'foundation', host, {}, null, 'Release-jit', null, null
    ]));
    assert.equal(foundationKey, expectedLegacyFoundation, 'v1-only closure must preserve exact legacy key encoding');

    // 4. Invalid packageVersion values fail closed
    plan.packageVersion.libraries = 0;
    assert.throws(() => plan.sourceKey('libraries', host, [], env, () => null), /invalid package version/);
});

test('real repository Ninja graph classifies cat bundles, re2c bootstrap copies and wrapped generators accurately and fails closed on unverified scripts or undeclared inputs', t => {
    const root = create();
    t.after(() => cleanup(root));

    // 1. Inspect the actual repository source-build Ninja graph (no CREXX_QA_IMPORT)
    const repoBuild = path.join(root, 'repo-src-build');
    execFileSync('cmake', [
        '-S', REPO, '-B', repoBuild, '-G', 'Ninja',
        '-DCMAKE_BUILD_TYPE=Release',
        '-DCREXX_BUILD_RESEARCH_COMPILERS=OFF',
        '-DENABLE_LLAMA=OFF',
        '-DENABLE_PARSER_MODE=OFF',
        '-DCREXX_ENABLE_JIT=OFF',
        '-DCREXX_ALLOW_NETWORK_DOWNLOADS=OFF'
    ], {stdio: 'pipe'});
    const g = actions.graph(repoBuild);

    // All 6 `cmake -E cat` RXBIN bundle rules must classify as `bytecode` (not `copies`) and be cacheable
    for (const catTarget of [
        'bin/rxcexits.rxbin',
        'stage0/rxfnsb/rexx/library-rexx.rxbin',
        'lib/rxfnsb/rexx/library-rexx.rxbin',
        'stage0/rxfnsb/stage0/library.rxbin',
        'example-artifacts/functions/array-formatting/arrayformatdemo.rxbin',
        'example-artifacts/exits/pprint/pprint_example.rxbin'
    ]) {
        const edge = g.edges.get(catTarget);
        assert.ok(edge, `expected ${catTarget} in real repository Ninja graph`);
        assert.equal(actions.classifyEdge(edge, repoBuild, g), 'bytecode', `${catTarget} cat bundle must classify as bytecode`);
        assert.equal(actions.analyzeCustomEdge(repoBuild, edge, g).cacheable, true, `${catTarget} cat bundle must be cacheable`);
    }

    // `third_party/re2c/src/parse/lexer.cc` (`cd .../third_party/re2c && cmake -E copy ...`) must classify as `copies`
    const re2cCopy = g.edges.get('third_party/re2c/src/parse/lexer.cc');
    assert.ok(re2cCopy, 'expected third_party/re2c/src/parse/lexer.cc in source-build Ninja graph');
    assert.equal(actions.classifyEdge(re2cCopy, repoBuild, g), 'copies', 're2c bootstrap cmake -E copy must not classify as bytecode');

    // Wrapped `cmake -E env` and `cmake -E chdir` compiler edges must classify as `bytecode` and be cacheable
    for (const wrapped of [
        'compiler/exits/token.rxbin',
        'crexx_driver/crexx-build-worker/crexx_build_worker.rxbin'
    ]) {
        const edge = g.edges.get(wrapped);
        assert.ok(edge, `expected wrapped generator edge ${wrapped}`);
        assert.equal(actions.classifyEdge(edge, repoBuild, g), 'bytecode');
        assert.equal(actions.analyzeCustomEdge(repoBuild, edge, g).cacheable, true);
    }

    // Dynamic `qa_runtime_*_produce.cmake` / unverified `-P` edges in the repository graph must fail closed (`cacheable: false`)
    const dynamicScriptEdge = [...new Set(g.edges.values())].find(e =>
        e.rule === 'CUSTOM_COMMAND' && /\s-P\s/.test(e.command) &&
        !/(?:CrexxPublish|CheckSharedTokens|-prune|langtools\/cmake\/generate|prepare-front|prepare-generator|lib\/ui\/contracts\/Generate|unicode\/generate-properties|stamp_rxpp_build)\.cmake/.test(e.command));
    if (dynamicScriptEdge) {
        assert.equal(actions.analyzeCustomEdge(repoBuild, dynamicScriptEdge, g).cacheable, false);
    }
    const synthDynamicEdge = {
        rule: 'CUSTOM_COMMAND',
        main: 'providers/rx_hash/rx_hash.native.json',
        outs: ['providers/rx_hash/rx_hash.native.json'],
        inputs: ['CMakeLists.txt'],
        orderInputs: [],
        command: 'cd ' + repoBuild + ' && cmake -DOUT=' + repoBuild + '/providers/rx_hash/rx_hash.native.json -P ' + REPO + '/rxpa/WriteProviderPackage.cmake'
    };
    assert.equal(actions.analyzeCustomEdge(repoBuild, synthDynamicEdge, g).cacheable, false);

    // Unknown producer executable must classify as `bytecode` and fail closed
    const unknownAnalysis = actions.analyzeCustomEdge(repoBuild, {
        rule: 'CUSTOM_COMMAND',
        main: 'bin/mystery.rxbin',
        outs: ['bin/mystery.rxbin'],
        inputs: ['CMakeLists.txt'],
        orderInputs: [],
        command: 'cd ' + repoBuild + ' && ' + repoBuild + '/bin/unknown-generator -o ' + repoBuild + '/bin/mystery.rxbin ' + REPO + '/CMakeLists.txt'
    }, g);
    assert.equal(unknownAnalysis.kind, 'bytecode');
    assert.equal(unknownAnalysis.cacheable, false);

    // 2. End-to-end capture & restore fail-closed check for unverified dynamic `-P` scripts and undeclared producer inputs
    const fcSrc = path.join(root, 'fc-src'), fcCache = path.join(root, 'fc-cache');
    fs.mkdirSync(fcSrc, {recursive: true});
    fs.writeFileSync(path.join(fcSrc, 'lib.c'), 'int x(void){return 7;}\n');
    fs.writeFileSync(path.join(fcSrc, 'rxc.c'), [
        '#include <stdio.h>',
        'int main(int argc, char **argv){',
        '  FILE *in = fopen(argv[argc - 1], "rb");',
        '  if(!in) return 2;',
        '  int ch = fgetc(in); fclose(in);',
        '  FILE *out = fopen(argv[2], "wb");',
        '  if(!out) return 3;',
        '  fprintf(out, "OUT:%d\\n", ch); fclose(out);',
        '  return 0;',
        '}'
    ].join('\n') + '\n');
    fs.writeFileSync(path.join(fcSrc, 'declared.crexx'), 'say 1\n');
    fs.writeFileSync(path.join(fcSrc, 'undeclared.crexx'), 'say 2\n');
    fs.writeFileSync(path.join(fcSrc, 'dyn.cmake'), 'file(WRITE "${OUT}" "dynamic-payload\\n")\n');
    fs.writeFileSync(path.join(fcSrc, 'CMakeLists.txt'), [
        'cmake_minimum_required(VERSION 3.24)',
        'project(fail_closed_check C)',
        'set(CMAKE_RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin")',
        'add_library(oklib STATIC lib.c)',
        'add_executable(rxc rxc.c)',
        'add_custom_command(OUTPUT "${CMAKE_BINARY_DIR}/bin/good.rxbin"',
        '  COMMAND "$<TARGET_FILE:rxc>" -o "${CMAKE_BINARY_DIR}/bin/good.rxbin" "${CMAKE_CURRENT_SOURCE_DIR}/declared.crexx"',
        '  DEPENDS rxc "${CMAKE_CURRENT_SOURCE_DIR}/declared.crexx" VERBATIM)',
        // Undeclared input: reads undeclared.crexx, but omits it from DEPENDS!
        'add_custom_command(OUTPUT "${CMAKE_BINARY_DIR}/bin/undeclared.rxbin"',
        '  COMMAND "$<TARGET_FILE:rxc>" -o "${CMAKE_BINARY_DIR}/bin/undeclared.rxbin" "${CMAKE_CURRENT_SOURCE_DIR}/undeclared.crexx"',
        '  DEPENDS rxc "${CMAKE_CURRENT_SOURCE_DIR}/declared.crexx" VERBATIM)',
        // Unverified dynamic -P script
        'add_custom_command(OUTPUT "${CMAKE_BINARY_DIR}/bin/dyn.rxbin"',
        '  COMMAND "${CMAKE_COMMAND}" "-DOUT=${CMAKE_BINARY_DIR}/bin/dyn.rxbin" -P "${CMAKE_CURRENT_SOURCE_DIR}/dyn.cmake"',
        '  DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/dyn.cmake" VERBATIM)',
        'add_custom_target(all_outs ALL DEPENDS oklib "${CMAKE_BINARY_DIR}/bin/good.rxbin" "${CMAKE_BINARY_DIR}/bin/undeclared.rxbin" "${CMAKE_BINARY_DIR}/bin/dyn.rxbin")'
    ].join('\n') + '\n');

    const b1 = path.join(root, 'fc-b1'), b2 = path.join(root, 'fc-b2');
    const prep = bDir => {
        execFileSync('cmake', ['-S', fcSrc, '-B', bDir, '-G', 'Ninja', '-DCMAKE_BUILD_TYPE=Release'], {stdio: 'pipe'});
        const cfg = {};
        for (const m of fs.readFileSync(path.join(bDir, 'CMakeCache.txt'), 'utf8').matchAll(/^(CMAKE_(?:C|CXX)_COMPILER):[^=]+=(.*)$/gm)) cfg[m[1]] = m[2];
        if (!cfg.CMAKE_CXX_COMPILER) cfg.CMAKE_CXX_COMPILER = cfg.CMAKE_C_COMPILER;
        fs.writeFileSync(path.join(bDir, 'qa-fixture-config.json'), JSON.stringify(cfg));
        return actions.materialize(bDir, fcCache);
    };
    prep(b1);
    actions.buildTargets(b1, 2, ['all_outs']);
    const savedKeys = actions.capture(b1, fcCache);
    assert.ok(savedKeys.includes('bin/good.rxbin'), 'valid declared producer must be captured');
    assert.ok(!savedKeys.includes('bin/undeclared.rxbin'), 'undeclared-input producer must fail closed on capture');
    assert.ok(!savedKeys.includes('bin/dyn.rxbin'), 'unverified dynamic -P script must fail closed on capture');

    // Plant forged action entries for `bin/undeclared.rxbin` and `bin/dyn.rxbin` into `actions.json` and verify `materialize` rejects both on restore!
    const dbFile = path.join(fcCache, 'actions.json');
    const db = JSON.parse(fs.readFileSync(dbFile, 'utf8'));
    const goodEntry = db.actions['bin/good.rxbin'];
    const sampleOut = Object.values(goodEntry.outputs)[0];
    for (const badMain of ['bin/undeclared.rxbin', 'bin/dyn.rxbin']) {
        const e = actions.graph(b1).edges.get(badMain);
        db.actions[badMain] = {
            recipe: e.recipe,
            inputs: ['bin/rxc', '<SOURCE>/declared.crexx'],
            headers: [],
            files: goodEntry.files,
            outputs: {[badMain]: sampleOut}
        };
    }
    fs.writeFileSync(dbFile, JSON.stringify(db));

    const restoredKeys = prep(b2);
    assert.ok(restoredKeys.includes('bin/good.rxbin'));
    assert.ok(!restoredKeys.includes('bin/undeclared.rxbin'), 'undeclared-input producer must fail closed on restore');
    assert.ok(!restoredKeys.includes('bin/dyn.rxbin'), 'unverified dynamic -P script must fail closed on restore');
});

test('seed projection preserves quoted Windows CMake paths and rejects other commands', () => {
    for (const binary of ['"C:/Program Files/CMake/bin/cmake.exe"', 'C:/tools/cmake.exe', '/usr/bin/cmake']) {
        const command = 'cd /D <BUILD>/langtools && ' + binary + ' -E make_directory <BUILD>/imports';
        assert.equal(actions.stagingCmake(command), binary);
        assert.equal(actions.stagingCmake(command.replace('cmake', 'fakecmake')), null);
        assert.equal(actions.stagingCmake(command.replace('make_directory', 'remove_directory')), null);
    }
});
test('symlinked build-root aliases and Stage-0 rxfs seed-contract projection enforce strict canonical recipe and bijective input closure', t => {
    const root = create();
    t.after(() => cleanup(root));

    const src = path.join(root, 'src'), cache = path.join(root, 'cache');
    fs.mkdirSync(path.join(src, 'langtools/common'), {recursive: true});
    fs.writeFileSync(path.join(src, 'tool.c'), [
        '#include <stdio.h>',
        '#include <string.h>',
        'int main(int argc, char **argv){',
        '  const char *out = NULL;',
        '  for(int i = 1; i < argc; i++){ if(strcmp(argv[i], "-o") == 0 && i + 1 < argc) out = argv[++i]; }',
        '  if(!out && argc == 3) out = argv[2];',
        '  if(!out && argc == 2) out = argv[1];',
        '  if(!out) return 2;',
        '  char buf[1024]; snprintf(buf, sizeof(buf), "%s", out);',
        '  FILE *f = fopen(buf, "wb"); if(!f) return 3; fprintf(f, "BIN:%d\\n", argc); fclose(f);',
        '  if(!strstr(buf, ".rxbin") && !strstr(buf, ".rxplugin")){',
        '    snprintf(buf, sizeof(buf), "%s.rxbin", out);',
        '    FILE *f2 = fopen(buf, "wb"); if(f2){ fprintf(f2, "RXBIN:%d\\n", argc); fclose(f2); }',
        '  }',
        '  return 0;',
        '}'
    ].join('\n') + '\n');
    fs.writeFileSync(path.join(src, 'plug.c'), 'int rxpa_init(void){return 1;}\n');
    fs.writeFileSync(path.join(src, 'lib.crexx'), 'say "lib"\n');
    fs.writeFileSync(path.join(src, 'extra.crexx'), 'say "extra"\n');
    fs.writeFileSync(path.join(src, 'langtools/common/llpublish.crexx'), 'say "pub"\n');

    const writeCmake = ({extraFlag = '', extraImport = false} = {}) => {
        fs.writeFileSync(path.join(src, 'CMakeLists.txt'), [
            'cmake_minimum_required(VERSION 3.24)',
            'project(topology_strict C)',
            'set(CMAKE_RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin")',
            'set(CMAKE_LIBRARY_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin")',
            'option(USE_BOOT "Use external bootstrap dir" OFF)',
            'if(USE_BOOT)',
            '  add_executable(rxc IMPORTED GLOBAL)',
            '  set_target_properties(rxc PROPERTIES IMPORTED_LOCATION "${CREXX_BOOTSTRAP_DIR}/bin/rxc' + (process.platform === 'win32' ? '.exe' : '') + '")',
            '  add_executable(rxas IMPORTED GLOBAL)',
            '  set_target_properties(rxas PROPERTIES IMPORTED_LOCATION "${CREXX_BOOTSTRAP_DIR}/bin/rxas' + (process.platform === 'win32' ? '.exe' : '') + '")',
            '  add_executable(crexx-import-image IMPORTED GLOBAL)',
            '  set_target_properties(crexx-import-image PROPERTIES IMPORTED_LOCATION "${CREXX_BOOTSTRAP_DIR}/bin/crexx-import-image' + (process.platform === 'win32' ? '.exe' : '') + '")',
            '  add_executable(rxpa-contract IMPORTED GLOBAL)',
            '  set_target_properties(rxpa-contract PROPERTIES IMPORTED_LOCATION "${CREXX_BOOTSTRAP_DIR}/bin/rxpa-contract' + (process.platform === 'win32' ? '.exe' : '') + '")',
            'else()',
            '  foreach(t rxc rxas crexx-import-image rxpa-contract)',
            '    add_executable(${t} tool.c)',
            '  endforeach()',
            'endif()',
            'add_library(fs MODULE plug.c)',
            'set_target_properties(fs PROPERTIES PREFIX "rx" SUFFIX ".rxplugin")',
            'add_custom_command(OUTPUT "${CMAKE_BINARY_DIR}/stage0/bin/library.rxbin"',
            '  COMMAND "${CMAKE_COMMAND}" -E make_directory "${CMAKE_BINARY_DIR}/stage0/bin"',
            '  COMMAND "$<TARGET_FILE:rxc>" -o "${CMAKE_BINARY_DIR}/stage0/bin/library.rxbin" "${CMAKE_CURRENT_SOURCE_DIR}/lib.crexx"',
            '  DEPENDS rxc "${CMAKE_CURRENT_SOURCE_DIR}/lib.crexx" VERBATIM)',
            ...(extraImport ? [
                'add_custom_command(OUTPUT "${CMAKE_BINARY_DIR}/stage0/bin/extra.rxbin"',
                '  COMMAND "$<TARGET_FILE:rxc>" -o "${CMAKE_BINARY_DIR}/stage0/bin/extra.rxbin" "${CMAKE_CURRENT_SOURCE_DIR}/extra.crexx"',
                '  DEPENDS rxc "${CMAKE_CURRENT_SOURCE_DIR}/extra.crexx" VERBATIM)'
            ] : []),
            'if(USE_BOOT)',
            '  add_custom_command(OUTPUT "${CMAKE_BINARY_DIR}/langtools/seed-contracts/rxfs.rxbin"',
            '    COMMAND "${CMAKE_COMMAND}" -E make_directory "${CMAKE_BINARY_DIR}/langtools/seed-contracts"',
            '    COMMAND "$<TARGET_FILE:rxpa-contract>" --rxbin --provider rxfs "${CREXX_BOOTSTRAP_DIR}/bin/rxfs.rxplugin" -o "${CMAKE_BINARY_DIR}/langtools/seed-contracts/rxfs.rxbin"',
            '    DEPENDS rxpa-contract "${CREXX_BOOTSTRAP_DIR}/bin/rxfs.rxplugin" VERBATIM)',
            '  add_custom_command(OUTPUT "${CMAKE_BINARY_DIR}/langtools/common/llpublish-imports/library.rxbin" "${CMAKE_BINARY_DIR}/langtools/common/llpublish-imports/rxfs.rxbin"' +
                (extraImport ? ' "${CMAKE_BINARY_DIR}/langtools/common/llpublish-imports/extra.rxbin"' : ''),
            '    COMMAND "${CMAKE_COMMAND}" -E make_directory "${CMAKE_BINARY_DIR}/langtools/common/llpublish-imports"',
            '    COMMAND "$<TARGET_FILE:crexx-import-image>" "${CMAKE_BINARY_DIR}/stage0/bin/library.rxbin" "${CMAKE_BINARY_DIR}/langtools/common/llpublish-imports/library.rxbin"',
            '    COMMAND "$<TARGET_FILE:crexx-import-image>" "${CMAKE_BINARY_DIR}/langtools/seed-contracts/rxfs.rxbin" "${CMAKE_BINARY_DIR}/langtools/common/llpublish-imports/rxfs.rxbin"',
            ...(extraImport ? ['    COMMAND "$<TARGET_FILE:crexx-import-image>" "${CMAKE_BINARY_DIR}/stage0/bin/extra.rxbin" "${CMAKE_BINARY_DIR}/langtools/common/llpublish-imports/extra.rxbin"'] : []),
            '    DEPENDS crexx-import-image "${CMAKE_BINARY_DIR}/stage0/bin/library.rxbin" "${CMAKE_BINARY_DIR}/langtools/seed-contracts/rxfs.rxbin"' +
                (extraImport ? ' "${CMAKE_BINARY_DIR}/stage0/bin/extra.rxbin"' : '') + ' VERBATIM)',
            '  set(_fs_imp "${CMAKE_BINARY_DIR}/langtools/common/llpublish-imports/rxfs.rxbin")',
            'else()',
            '  add_custom_command(OUTPUT "${CMAKE_BINARY_DIR}/langtools/common/llpublish-imports/library.rxbin" "${CMAKE_BINARY_DIR}/langtools/common/llpublish-imports/rxfs.rxplugin"',
            '    COMMAND "${CMAKE_COMMAND}" -E make_directory "${CMAKE_BINARY_DIR}/langtools/common/llpublish-imports"',
            '    COMMAND "$<TARGET_FILE:crexx-import-image>" "${CMAKE_BINARY_DIR}/stage0/bin/library.rxbin" "${CMAKE_BINARY_DIR}/langtools/common/llpublish-imports/library.rxbin"',
            '    COMMAND "${CMAKE_COMMAND}" -E copy_if_different "$<TARGET_FILE:fs>" "${CMAKE_BINARY_DIR}/langtools/common/llpublish-imports/rxfs.rxplugin"',
            '    DEPENDS crexx-import-image fs "${CMAKE_BINARY_DIR}/stage0/bin/library.rxbin" "$<TARGET_FILE:fs>" VERBATIM)',
            '  set(_fs_imp "${CMAKE_BINARY_DIR}/langtools/common/llpublish-imports/rxfs.rxplugin")',
            'endif()',
            'add_custom_command(OUTPUT "${CMAKE_BINARY_DIR}/langtools/common/llpublish.rxbin"',
            '  COMMAND "$<TARGET_FILE:rxc>" ' + (extraFlag ? extraFlag + ' ' : '') + '-x --no-exe-import -i "${CMAKE_BINARY_DIR}/langtools/common/llpublish-imports" -o "${CMAKE_BINARY_DIR}/langtools/common/llpublish" "${CMAKE_CURRENT_SOURCE_DIR}/langtools/common/llpublish.crexx"',
            '  COMMAND "$<TARGET_FILE:rxas>" "${CMAKE_BINARY_DIR}/langtools/common/llpublish"',
            '  DEPENDS rxc rxas "${CMAKE_BINARY_DIR}/langtools/common/llpublish-imports/library.rxbin" "${_fs_imp}"' +
                (extraImport ? ' "${CMAKE_BINARY_DIR}/langtools/common/llpublish-imports/extra.rxbin"' : '') +
                ' "${CMAKE_CURRENT_SOURCE_DIR}/langtools/common/llpublish.crexx" VERBATIM)',
            'add_custom_target(all_pub ALL DEPENDS "${CMAKE_BINARY_DIR}/langtools/common/llpublish.rxbin")'
        ].join('\n') + '\n');
    };

    const writeCfg = (bDir, extra = {}) => {
        const cfg = {...extra};
        for (const m of fs.readFileSync(path.join(bDir, 'CMakeCache.txt'), 'utf8').matchAll(/^(CMAKE_(?:C|CXX)_COMPILER|CMAKE_HOME_DIRECTORY):[^=]+=(.*)$/gm)) cfg[m[1]] = m[2];
        if (!cfg.CMAKE_CXX_COMPILER) cfg.CMAKE_CXX_COMPILER = cfg.CMAKE_C_COMPILER;
        fs.writeFileSync(path.join(bDir, 'qa-fixture-config.json'), JSON.stringify(cfg));
    };

    // 1. Cold build via a symlinked build-root alias (`/var` vs `/private/var` equivalent)
    writeCmake();
    const realCold = path.join(root, 'phys-cold');
    fs.mkdirSync(realCold, {recursive: true});
    const aliasCold = process.platform === 'win32' ? realCold : path.join(root, 'alias-cold');
    if (aliasCold !== realCold) fs.symlinkSync(realCold, aliasCold);
    execFileSync('cmake', ['-S', src, '-B', aliasCold, '-G', 'Ninja', '-DCMAKE_BUILD_TYPE=Release'], {stdio: 'pipe'});
    writeCfg(aliasCold);
    actions.materialize(aliasCold, cache);
    actions.buildTargets(aliasCold, 2, ['all_pub', 'rxpa-contract']);
    const captured = actions.capture(aliasCold, cache);
    assert.ok(captured.includes('langtools/common/llpublish.rxbin'));

    // Populate bootstrap host dir from exact cold binaries
    const boot = path.join(root, 'boot-host');
    fs.mkdirSync(path.join(boot, 'bin'), {recursive: true});
    const exe = process.platform === 'win32' ? '.exe' : '';
    for (const f of ['rxc' + exe, 'rxas' + exe, 'crexx-import-image' + exe, 'rxpa-contract' + exe, 'rxfs.rxplugin']) {
        fs.copyFileSync(path.join(realCold, 'bin', f), path.join(boot, 'bin', f));
    }

    // 2. Unchanged warm imported build (`USE_BOOT=ON`, `CREXX_BOOTSTRAP_DIR`) admits seed-contract + import root + llpublish with 0 bytecode runs!
    const bWarmOk = path.join(root, 'warm-ok');
    execFileSync('cmake', ['-S', src, '-B', bWarmOk, '-G', 'Ninja', '-DCMAKE_BUILD_TYPE=Release', '-DUSE_BOOT=ON', '-DCREXX_BOOTSTRAP_DIR=' + boot.replaceAll('\\', '/')], {stdio: 'pipe'});
    writeCfg(bWarmOk, {CREXX_BOOTSTRAP_DIR: boot});
    const okRestored = actions.materialize(bWarmOk, cache);
    assert.ok(okRestored.includes('langtools/seed-contracts/rxfs.rxbin'));
    assert.ok(okRestored.includes('langtools/common/llpublish-imports/library.rxbin'));
    assert.ok(okRestored.includes('langtools/common/llpublish.rxbin'));
    const warmRun = actions.buildTargets(bWarmOk, 2, ['all_pub']);
    assert.equal(warmRun.bytecode, 0);

    // 3. Changing a compiler flag (`-n`) on `llpublish.rxbin` under `CREXX_BOOTSTRAP_DIR` MUST reject stale `llpublish.rxbin`!
    writeCmake({extraFlag: '-n'});
    const bChangedOpt = path.join(root, 'warm-changed-opt');
    execFileSync('cmake', ['-S', src, '-B', bChangedOpt, '-G', 'Ninja', '-DCMAKE_BUILD_TYPE=Release', '-DUSE_BOOT=ON', '-DCREXX_BOOTSTRAP_DIR=' + boot.replaceAll('\\', '/')], {stdio: 'pipe'});
    writeCfg(bChangedOpt, {CREXX_BOOTSTRAP_DIR: boot});
    const optRestored = actions.materialize(bChangedOpt, cache);
    assert.ok(!optRestored.includes('langtools/common/llpublish.rxbin'), 'changed compiler option on llpublish.rxbin must fail closed');

    // 4. Adding an import member to `llpublish_imports` / `llpublish.rxbin` MUST reject both!
    writeCmake({extraImport: true});
    const bAddedImp = path.join(root, 'warm-added-imp');
    execFileSync('cmake', ['-S', src, '-B', bAddedImp, '-G', 'Ninja', '-DCMAKE_BUILD_TYPE=Release', '-DUSE_BOOT=ON', '-DCREXX_BOOTSTRAP_DIR=' + boot.replaceAll('\\', '/')], {stdio: 'pipe'});
    writeCfg(bAddedImp, {CREXX_BOOTSTRAP_DIR: boot});
    const impRestored = actions.materialize(bAddedImp, cache);
    assert.ok(!impRestored.includes('langtools/common/llpublish-imports/library.rxbin'), 'added import member must reject llpublish-imports');
    assert.ok(!impRestored.includes('langtools/common/llpublish.rxbin'), 'added import member must reject llpublish.rxbin');
});

test('Windows IMPORTED crexx-import-image.exe projection, RC_COMPILER__ utf8 manifest, drive-letter casing, and toolchain mismatch diagnostics', t => {
    const root = create();
    t.after(() => cleanup(root));
    const exe = process.platform === 'win32' ? '.exe' : '';

    // Part A: Windows `crexx-import-image.exe` in command string when Ninja `edge.inputs` only lists `.rxbin` files
    // (because `crexx-host-crexx-import-image` is an IMPORTED executable target in CrexxImportRoots.cmake),
    // PLUS mixed Windows drive-letter casing (`D:/` vs `d:/`).
    const ctxWin = {
        hasCMakeTree: true,
        build: 'D:/a/_temp/core-build',
        bAbs: 'D:/a/_temp/core-build',
        bReal: 'D:/a/_temp/core-build',
        buildRoots: ['D:/a/_temp/core-build', 'd:/a/_temp/core-build'],
        srcRoots: ['D:/a/CREXX/CREXX', 'd:/a/CREXX/CREXX'],
        impRoots: ['D:/a/_temp/qa-replay', 'd:/a/_temp/qa-replay'],
        bootRoots: ['D:/a/_temp/qa-replay/host', 'd:/a/_temp/qa-replay/host'],
        cfg: {},
        g: null,
        realCache: new Map(),
        normCache: new Map()
    };
    const rawWinCmd = 'cmd.exe /C "cd /D d:\\a\\_temp\\core-build && "C:\\Program Files\\CMake\\bin\\cmake.exe" -E make_directory d:/a/_temp/core-build/langtools/common/llpublish-imports && D:/a/_temp/qa-replay/host/bin/crexx-import-image.exe d:/a/_temp/core-build/stage0/bin/library.rxbin D:/a/_temp/core-build/langtools/common/llpublish-imports/library.rxbin && d:/a/_temp/qa-replay/host/bin/crexx-import-image.exe D:/a/_temp/core-build/langtools/seed-contracts/rxfs.rxbin d:/a/_temp/core-build/langtools/common/llpublish-imports/rxfs.rxbin"';
    const canonWinCmd = actions.canonicalizeCommand(ctxWin, rawWinCmd);
    assert.match(canonWinCmd, /<BUILD>\/bin\/crexx-import-image\.exe <BUILD>\/langtools\/seed-contracts\/rxfs\.rxbin <BUILD>\/langtools\/common\/llpublish-imports\/rxfs\.rxbin/);

    // Simulate a cold Windows `.exe` capture + warm IMPORTED `.exe` replay where `edge.inputs` has ONLY `.rxbin` inputs (zero `.exe` inputs!)
    const winSrc = path.join(root, 'win-src');
    const winCold = path.join(root, 'win-cold');
    const winWarm = path.join(root, 'win-warm');
    const winBoot = path.join(root, 'win-boot');
    const winCache = path.join(root, 'win-cache');
    fs.mkdirSync(path.join(winSrc, 'langtools/common'), {recursive: true});
    fs.mkdirSync(winCold, {recursive: true});
    fs.mkdirSync(winWarm, {recursive: true});
    fs.mkdirSync(path.join(winBoot, 'bin'), {recursive: true});

    // Build real helper binary named with explicit `.exe` suffix even on Unix to exercise exact `.exe` command tokens!
    const helperC = path.join(root, 'helper.c');
    const helperBld = path.join(root, 'helper-bld');
    fs.writeFileSync(helperC, [
        '#include <stdio.h>',
        '#include <string.h>',
        'int main(int argc, char **argv){',
        '  const char *out = NULL;',
        '  for(int i = 1; i < argc; i++){ if(strcmp(argv[i], "-o") == 0 && i + 1 < argc) out = argv[++i]; }',
        '  if(!out && argc >= 3) out = argv[argc - 1];',
        '  if(!out) return 2;',
        '  FILE *f = fopen(out, "wb"); if(!f) return 3; fprintf(f, "WINEXE:%d\\n", argc); fclose(f);',
        '  return 0;',
        '}'
    ].join('\n') + '\n');
    fs.writeFileSync(path.join(root, 'CMakeLists.txt'), 'cmake_minimum_required(VERSION 3.24)\nproject(h C)\nadd_executable(h helper.c)\n');
    execFileSync('cmake', ['-S', root, '-B', helperBld, '-G', 'Ninja', '-DCMAKE_BUILD_TYPE=Release'], {stdio: 'pipe'});
    execFileSync('ninja', ['-C', helperBld, 'h'], {stdio: 'pipe'});
    const helperBin = path.join(helperBld, 'h' + exe);

    for (const dir of [path.join(winCold, 'bin'), path.join(winBoot, 'bin')]) {
        fs.mkdirSync(dir, {recursive: true});
        for (const name of ['crexx-import-image.exe', 'rxpa-contract.exe']) {
            const dst = path.join(dir, name);
            fs.copyFileSync(helperBin, dst);
            fs.chmodSync(dst, 0o755);
        }
        fs.writeFileSync(path.join(dir, 'rxfs.rxplugin'), 'PLUGIN_BYTES\n');
    }
    for (const bDir of [winCold, winWarm]) {
        fs.mkdirSync(path.join(bDir, 'stage0/bin'), {recursive: true});
        fs.writeFileSync(path.join(bDir, 'stage0/bin/library.rxbin'), 'LIB_BYTES\n');
    }

    const cmakeBin = 'cmake';
    const writeWinNinja = (bDir, useImportedBoot) => {
        const bootSlash = winBoot.replaceAll('\\', '/');
        const bSlash = bDir.replaceAll('\\', '/');
        const lines = [
            'rule CUSTOM_COMMAND',
            '  command = $COMMAND',
            '  description = $DESC',
            ''
        ];
        if (!useImportedBoot) {
            lines.push(
                'build langtools/common/llpublish-imports/library.rxbin langtools/common/llpublish-imports/rxfs.rxplugin: CUSTOM_COMMAND stage0/bin/library.rxbin bin/rxfs.rxplugin bin/crexx-import-image.exe',
                `  COMMAND = cd ${bSlash} && ${cmakeBin} -E make_directory ${bSlash}/langtools/common/llpublish-imports && ${bSlash}/bin/crexx-import-image.exe ${bSlash}/stage0/bin/library.rxbin ${bSlash}/langtools/common/llpublish-imports/library.rxbin && ${cmakeBin} -E copy_if_different ${bSlash}/bin/rxfs.rxplugin ${bSlash}/langtools/common/llpublish-imports/rxfs.rxplugin`,
                ''
            );
        } else {
            // Notice: just like CMake Ninja with IMPORTED `crexx-host-crexx-import-image` (`CrexxImportRoots.cmake`),
            // `crexx-import-image.exe` is ONLY in `||` (`orderInputs`), NOT in `edge.inputs` (`canonInputs`)!
            lines.push(
                `build langtools/seed-contracts/rxfs.rxbin: CUSTOM_COMMAND ${bootSlash}/bin/rxpa-contract.exe ${bootSlash}/bin/rxfs.rxplugin`,
                `  COMMAND = cd ${bSlash} && ${cmakeBin} -E make_directory ${bSlash}/langtools/seed-contracts && ${bootSlash}/bin/rxpa-contract.exe --rxbin --provider rxfs ${bootSlash}/bin/rxfs.rxplugin -o ${bSlash}/langtools/seed-contracts/rxfs.rxbin`,
                `build langtools/common/llpublish-imports/library.rxbin langtools/common/llpublish-imports/rxfs.rxbin: CUSTOM_COMMAND stage0/bin/library.rxbin langtools/seed-contracts/rxfs.rxbin || ${bootSlash}/bin/crexx-import-image.exe`,
                `  COMMAND = cd ${bSlash} && ${cmakeBin} -E make_directory ${bSlash}/langtools/common/llpublish-imports && ${bootSlash}/bin/crexx-import-image.exe ${bSlash}/stage0/bin/library.rxbin ${bSlash}/langtools/common/llpublish-imports/library.rxbin && ${bootSlash}/bin/crexx-import-image.exe ${bSlash}/langtools/seed-contracts/rxfs.rxbin ${bSlash}/langtools/common/llpublish-imports/rxfs.rxbin`,
                ''
            );
        }
        fs.writeFileSync(path.join(bDir, 'build.ninja'), lines.join('\n'));
        fs.writeFileSync(path.join(bDir, 'CMakeCache.txt'), [
            `CMAKE_HOME_DIRECTORY:INTERNAL=${winSrc.replaceAll('\\', '/')}`,
            `CMAKE_CACHEFILE_DIR:INTERNAL=${bSlash}`,
            ...(useImportedBoot ? [`CREXX_BOOTSTRAP_DIR:PATH=${bootSlash}`] : [])
        ].join('\n') + '\n');
        fs.writeFileSync(path.join(bDir, 'qa-fixture-config.json'), JSON.stringify({
            CMAKE_HOME_DIRECTORY: winSrc,
            CMAKE_C_COMPILER: helperBin,
            CMAKE_CXX_COMPILER: helperBin,
            ...(useImportedBoot ? {CREXX_BOOTSTRAP_DIR: winBoot} : {})
        }));
    };

    const savedProfile = process.env.CREXX_QA_PROFILE;
    t.after(() => {
        if (savedProfile === undefined) delete process.env.CREXX_QA_PROFILE;
        else process.env.CREXX_QA_PROFILE = savedProfile;
    });
    process.env.CREXX_QA_PROFILE = 'windows-mingw';

    writeWinNinja(winCold, false);
    actions.materialize(winCold, winCache);
    execFileSync('ninja', ['-C', winCold], {stdio: 'pipe'});
    const winCaptured = actions.capture(winCold, winCache);
    assert.ok(winCaptured.includes('langtools/common/llpublish-imports/library.rxbin'));

    writeWinNinja(winWarm, true);
    const winAdmitted = actions.materialize(winWarm, winCache);
    assert.ok(winAdmitted.includes('langtools/seed-contracts/rxfs.rxbin'), 'seed contract must admit on Windows');
    assert.ok(
        winAdmitted.includes('langtools/common/llpublish-imports/library.rxbin'),
        'Windows crexx-import-image.exe import-root rule MUST admit even when edge.inputs has only .rxbin files'
    );

    // Part B: MinGW `RC_COMPILER__` (`windows-utf8.rc` + `windows-utf8.manifest` with `#deps 0 (VALID)`)
    const rcCold = path.join(root, 'rc-cold');
    const rcWarm = path.join(root, 'rc-warm');
    const rcCache = path.join(root, 'rc-cache');
    fs.mkdirSync(rcCold, {recursive: true});
    fs.mkdirSync(rcWarm, {recursive: true});
    fs.writeFileSync(path.join(winSrc, 'windows-utf8.rc'), '/* manifest */\n1 24 "windows-utf8.manifest"\n');
    fs.writeFileSync(path.join(winSrc, 'windows-utf8.manifest'), '<assembly/>\n');
    fs.writeFileSync(path.join(winSrc, 'undeclared.rc'), '1 24 "secret.manifest"\n');
    fs.writeFileSync(path.join(root, 'fake-windres.cjs'), [
        'const fs = require("node:fs");',
        'const [dep, src, out] = process.argv.slice(2);',
        'fs.writeFileSync(dep, out + ": \\n");',
        'fs.writeFileSync(out, "COFF:" + fs.readFileSync(src, "utf8"));'
    ].join('\n'));
    const writeRcNinja = bDir => {
        const sSlash = winSrc.replaceAll('\\', '/');
        const rSlash = root.replaceAll('\\', '/');
        fs.writeFileSync(path.join(bDir, 'build.ninja'), [
            'rule RC_COMPILER__rxc_Release',
            '  depfile = $DEP_FILE',
            '  deps = gcc',
            `  command = "${process.execPath.replaceAll('\\', '/')}" ${rSlash}/fake-windres.cjs $DEP_FILE $in $out`,
            `build windows-utf8.rc.obj: RC_COMPILER__rxc_Release ${sSlash}/windows-utf8.rc | ${sSlash}/windows-utf8.manifest`,
            '  DEP_FILE = windows-utf8.rc.obj.d',
            `build undeclared.rc.obj: RC_COMPILER__rxc_Release ${sSlash}/undeclared.rc`,
            '  DEP_FILE = undeclared.rc.obj.d',
            ''
        ].join('\n'));
        fs.writeFileSync(path.join(bDir, 'CMakeCache.txt'), `CMAKE_HOME_DIRECTORY:INTERNAL=${sSlash}\n`);
        fs.writeFileSync(path.join(bDir, 'qa-fixture-config.json'), JSON.stringify({
            CMAKE_HOME_DIRECTORY: winSrc, CMAKE_C_COMPILER: helperBin, CMAKE_CXX_COMPILER: helperBin
        }));
    };
    writeRcNinja(rcCold);
    actions.materialize(rcCold, rcCache);
    execFileSync('ninja', ['-C', rcCold], {stdio: 'pipe'});
    const rcCaptured = actions.capture(rcCold, rcCache);
    assert.deepEqual(rcCaptured, ['windows-utf8.rc.obj'], 'declared RC_COMPILER__ object must capture while undeclared .rc resource fails closed');
    writeRcNinja(rcWarm);
    assert.deepEqual(actions.materialize(rcWarm, rcCache), ['windows-utf8.rc.obj']);
    assert.equal(actions.buildTargets(rcWarm, 1, ['windows-utf8.rc.obj']).compiled, 0);

    // Part C: Explicit toolchain mismatch diagnostic in qa-import.json and proveReuse
    fs.writeFileSync(path.join(rcWarm, 'qa-fixture-config.json'), JSON.stringify({
        CMAKE_HOME_DIRECTORY: winSrc, CMAKE_C_COMPILER: helperBin, CMAKE_CXX_COMPILER: helperBin, CMAKE_SYSTEM_NAME: 'MismatchedOS'
    }));
    assert.deepEqual(actions.materialize(rcWarm, rcCache), []);
    const importMeta = JSON.parse(fs.readFileSync(path.join(rcWarm, 'qa-import.json'), 'utf8'));
    assert.match(importMeta.rejectReason, /toolchain mismatch/);
    assert.throws(() => actions.proveReuse(rcWarm, 1, ['windows-utf8.rc.obj']), /no authenticated archive for rxbin \(toolchain mismatch/);
});

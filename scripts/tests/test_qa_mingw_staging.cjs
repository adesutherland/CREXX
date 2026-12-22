'use strict';

const {test} = require('node:test');
const assert = require('node:assert/strict');
const fs = require('node:fs');
const {join, resolve} = require('node:path');
const {execFileSync, spawnSync} = require('node:child_process');
const {create, cleanup} = require('../../tools/qa_workspace.cjs');
const actions = require('../qa-actions.cjs');

test('MinGW backend replay stages and installs current DLLs without relinking', t => {
    const root = create();
    t.after(() => cleanup(root));
    const repo = resolve(__dirname, '../..');
    const src = join(root, 'src'), cache = join(root, 'cache');
    const cold = join(root, 'cold'), warm = join(root, 'warm');
    const inventory = 'interpreter/jit/jit-runtime-Release.txt';
    const backend = 'bin/librxvm_jit_orc.dll';
    const dll = 'bin/fixture-llvm.dll';

    // Use the production module rules, PE dependency scanner and installer
    // with tiny host binaries and deterministic objdump output.
    for (const name of ['interpreter/jit', 'rxpa', 'sdk']) fs.mkdirSync(join(src, name), {recursive: true});
    for (const file of ['interpreter/jit/CMakeLists.txt', 'interpreter/jit/StageMinGWRuntime.cmake',
                        'rxpa/RuntimePackagePaths.cmake']) fs.copyFileSync(join(repo, file), join(src, file));
    fs.writeFileSync(join(src, 'interpreter/jit/rxvm_jit_orc.cc'), 'int backend() { return 1; }\n');
    fs.writeFileSync(join(src, 'forge.cc'), 'int main() { return 0; }\n');
    fs.writeFileSync(join(src, 'sdk/fixture-llvm.dll'), 'llvm');
    fs.writeFileSync(join(src, 'provider.dll'), 'provider');
    fs.writeFileSync(join(src, 'dump.cc'), `
#include <cstdio>
#include <cstring>
int main(int argc, char **argv) {
    if (argc != 3 || std::strcmp(argv[1], "-p")) return 1;
    FILE *input = std::fopen(argv[2], "rb");
    if (!input) return 2;
    std::fclose(input);
    if (std::strstr(argv[2], "rxvm_jit_orc.dll")) std::puts("  DLL Name: fixture-llvm.dll");
    if (std::strstr(argv[2], "fixture-llvm.dll")) std::puts("  DLL Name: provider.dll");
    return 0;
}
`);
    fs.writeFileSync(join(src, 'CMakeLists.txt'), `
cmake_minimum_required(VERSION 3.24)
project(staging CXX)
include("${actions.slash(join(repo, 'cmake/CrexxInstall.cmake'))}")
set(CMAKE_RUNTIME_OUTPUT_DIRECTORY "\${CMAKE_BINARY_DIR}/bin")
add_executable(crexx-provider-package dump.cc)
add_custom_command(TARGET crexx-provider-package POST_BUILD
    COMMAND "\${CMAKE_COMMAND}" -E copy_if_different "\${CMAKE_SOURCE_DIR}/provider.dll" "\${CMAKE_BINARY_DIR}/bin/provider.dll"
    BYPRODUCTS "\${CMAKE_BINARY_DIR}/bin/provider.dll" VERBATIM)
set_property(TARGET crexx-provider-package APPEND PROPERTY LINK_DEPENDS "\${CMAKE_SOURCE_DIR}/provider.dll")
set(CMAKE_OBJDUMP "\${CMAKE_BINARY_DIR}/bin/crexx-provider-package\${CMAKE_EXECUTABLE_SUFFIX}")
set(MINGW TRUE)
set(CMAKE_SHARED_MODULE_PREFIX "lib")
set(CMAKE_SHARED_MODULE_SUFFIX ".dll")
set(LLVM_TOOLS_BINARY_DIR "\${CMAKE_SOURCE_DIR}/sdk")
add_library(LLVM INTERFACE)
add_subdirectory(interpreter/jit)
add_executable(rxforge forge.cc)
add_dependencies(rxforge rxvm_jit_orc_runtime)
`);
    function configure(build) {
        execFileSync('cmake', ['-S', src, '-B', build, '-G', 'Ninja', '-DCMAKE_BUILD_TYPE=Release']);
        const config = {CMAKE_HOME_DIRECTORY: src};
        config.CMAKE_CXX_COMPILER = /^CMAKE_CXX_COMPILER:[^=]+=(.*)$/m.exec(
            fs.readFileSync(join(build, 'CMakeCache.txt'), 'utf8'))[1];
        fs.writeFileSync(join(build, 'qa-fixture-config.json'), JSON.stringify(config));
        return actions.materialize(build, cache);
    }

    configure(cold);
    const graph = actions.graph(cold);
    const stage = graph.edges.get(inventory);
    assert.equal(actions.classifyEdge(stage, cold, graph), 'copies');
    assert.equal(actions.analyzeCustomEdge(cold, stage, graph).cacheable, false);
    assert.ok(stage.orderInputs.some(name => /^bin\/crexx-provider-package(?:\.exe)?$/.test(name)));
    assert.ok(stage.orderInputs.includes(backend));
    assert.deepEqual(actions.linkerSideEffectErrors(cold, graph.edges.get(backend)), []);
    actions.buildTargets(cold, 4, ['rxforge']);
    assert.ok(actions.capture(cold, cache).includes(backend));
    assert.ok(configure(warm).includes(backend));
    assert.equal(fs.existsSync(join(warm, inventory)), false);
    const result = actions.buildTargets(warm, 4, ['rxforge']);
    assert.equal(result.compiled + result.archives + result.links + result.bytecode, 0);
    assert.ok(result.copies > 0);
    assert.deepEqual(fs.readFileSync(join(warm, inventory), 'utf8').trim().split(/\r?\n/).sort(),
        [dll, 'bin/provider.dll'].map(name => actions.slash(join(warm, name))));
    const installed = join(root, 'installed');
    execFileSync('cmake', ['--install', warm, '--prefix', installed]);
    for (const name of [backend, dll, 'bin/provider.dll'])
        assert.deepEqual(fs.readFileSync(join(installed, name)), fs.readFileSync(join(warm, name)));

    fs.unlinkSync(join(warm, dll));
    assert.equal(actions.buildTargets(warm, 4, ['rxforge']).links, 0);
    assert.equal(fs.readFileSync(join(warm, dll), 'utf8'), 'llvm');
    fs.unlinkSync(join(warm, dll));
    fs.unlinkSync(join(src, 'sdk/fixture-llvm.dll'));
    const failed = spawnSync('ninja', ['-C', warm, '-f', 'qa-import.ninja', 'rxforge'], {encoding: 'utf8'});
    assert.notEqual(failed.status, 0);
    assert.match(failed.stdout + failed.stderr, /fixture-llvm\.dll/);
    assert.equal(fs.existsSync(join(warm, inventory)), false);
});

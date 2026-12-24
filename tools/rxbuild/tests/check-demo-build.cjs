'use strict';

// Build the real demo rule in an isolated tree with private import producers.
const assert = require('node:assert/strict');
const fs = require('node:fs');
const path = require('node:path');
const {tmpdir} = require('node:os');
const {execFileSync} = require('node:child_process');
const {setTimeout: delay} = require('node:timers/promises');
const {parseArgs} = require('node:util');

async function exercise(root, args) {
    const source = path.resolve(args.source);
    const bin = path.resolve(args.bin);
    const fixture = path.join(root, 'source');
    const build = path.join(root, 'build');
    const library = path.join(fixture, 'library');
    const run = (tool, ...argv) => execFileSync(tool, argv, {encoding: 'utf8', cwd: root});
    fs.mkdirSync(library, {recursive: true});
    const imports = ['library.rxbin', 'rxcexits.rxbin'];
    for (const name of imports) fs.copyFileSync(path.join(bin, name), path.join(library, name));
    fs.writeFileSync(path.join(library, 'CMakeLists.txt'), `
foreach(name library rxcexits)
add_custom_command(OUTPUT "\${CMAKE_BINARY_DIR}/bin/\${name}.rxbin"
  COMMAND \${CMAKE_COMMAND} -E make_directory "\${CMAKE_BINARY_DIR}/bin"
  COMMAND \${CMAKE_COMMAND} -E copy "\${CMAKE_CURRENT_SOURCE_DIR}/\${name}.rxbin"
    "\${CMAKE_BINARY_DIR}/bin/\${name}.rxbin"
  DEPENDS "\${CMAKE_CURRENT_SOURCE_DIR}/\${name}.rxbin" VERBATIM)
endforeach()
add_custom_target(library DEPENDS "\${CMAKE_BINARY_DIR}/bin/library.rxbin")
add_custom_target(compiler_exit_bin DEPENDS "\${CMAKE_BINARY_DIR}/bin/rxcexits.rxbin")
`);
    const declarations = ['rxc', 'rxas', 'rxlink', 'rxcpack', 'rxlang'].map(tool =>
        `add_executable(${tool} IMPORTED GLOBAL)
set_target_properties(${tool} PROPERTIES IMPORTED_LOCATION "${bin}/${tool}")`);
    fs.writeFileSync(path.join(fixture, 'CMakeLists.txt'), `cmake_minimum_required(VERSION 3.24)
project(rxbuild_demo_order C)
set(BUILD_TESTING OFF)
function(configure_linker_for_static_lib)
endfunction()
function(crexx_install_targets)
endfunction()
foreach(target rxfnsl fs fs_static _platform _platform_static _hash _hash_static)
  add_custom_target(\${target})
endforeach()
add_library(rxvml INTERFACE)
add_library(rxpashim INTERFACE)
add_subdirectory(library)
${declarations.join('\n')}
include("${source}/cmake/CrexxToolDependencies.cmake")
include("${source}/cmake/CrexxImportRoots.cmake")
add_subdirectory("${source}/tools/rxbuild" rxbuild)
`);
    run(args.cmake, '-S', fixture, '-B', build, '-G', args.generator, '-DCMAKE_MAKE_PROGRAM=' + args['make-program']);
    const generate = () => run(args.cmake, '--build', build, '--target', 'rxbuild_example', '--parallel', '8');
    const products = ['bin/library.rxbin', 'bin/rxcexits.rxbin', 'build/build_demo.rxas', 'build/build_demo.rxbin']
        .map(name => path.join(build, name));
    const snapshot = () => products.map(file => fs.statSync(file, {bigint: true}).mtimeNs);
    const execute = () => assert.equal(run(path.join(bin, 'rxbvm'), products[3], products[0], '-a', 'smoke'),
        'RXBUILD DEMO: generated program executed\nRXBUILD DEMO ARGUMENT: smoke\n');
    function noop() {
        const previous = snapshot();
        generate();
        assert.deepEqual(snapshot(), previous, 'unchanged inputs regenerated the demo');
    }
    generate();
    execute();
    const original = fs.readFileSync(products[3]);
    noop();
    for (const [index, name] of imports.entries()) for (const change of ['missing', 'changed']) {
        const previous = snapshot();
        await delay(1050); // Some Make generators and filesystems use whole seconds.
        if (change === 'missing') fs.unlinkSync(products[index]);
        else fs.utimesSync(path.join(library, name), new Date(), new Date());
        generate();
        const current = snapshot();
        assert(current[index] > previous[index] && current[2] > previous[2], name + ' ' + change + ': demo not rebuilt');
        assert.equal(current[1-index], previous[1-index], 'unrelated import rebuilt');
        assert.deepEqual(fs.readFileSync(products[3]), original);
        execute();
        noop();
    }
    fs.unlinkSync(products[3]);
    generate();
    assert.deepEqual(fs.readFileSync(products[3]), original);
    execute();
    noop();
}

async function main() {
    const options = Object.fromEntries(['source', 'bin', 'cmake', 'generator', 'make-program'].map(key => [key, {type: 'string'}]));
    const {values} = parseArgs({options});
    const start = performance.now();
    const root = fs.mkdtempSync(path.join(tmpdir(), 'rxbuild demo '));
    try { await exercise(root, values); } finally { fs.rmSync(root, {recursive: true}); }
    console.log('RXBUILD_DEMO_BUILD|PASS|clean,missing-imports,changed-imports,noops,execution');
    console.log('Fixture elapsed:', ((performance.now() - start) / 1000).toFixed(2), 's (scheduling observation only)');
}
main().catch(error => { console.error(error.message); process.exitCode = 1; });

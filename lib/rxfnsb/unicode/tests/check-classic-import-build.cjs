'use strict'
// Isolate the real Classic import rule with fixed producer inputs.
const assert = require('node:assert/strict')
const fs = require('node:fs')
const { join, resolve } = require('node:path')
const { tmpdir } = require('node:os')
const { spawnSync } = require('node:child_process')
const { parseArgs } = require('node:util')
const { values: { cmake, generator } } = parseArgs({ options: {
    cmake: { type: 'string', default: 'cmake' },
    generator: { type: 'string', default: 'Unix Makefiles' }
} })
assert(['Unix Makefiles', 'Ninja'].includes(generator))
const root = resolve(__dirname, '../../../..')
const owner = fs.readFileSync(join(root, 'lib/rxfnsc/CMakeLists.txt'), 'utf8')
const start = owner.indexOf('set(RXFNSC_IMPORT_ROOT ')
const end = owner.indexOf('set(RXFNSC_SELECTORS ', start)
assert(start >= 0 && end > start, 'Classic import staging declarations changed')
const notice = 'Staging deterministic compiler imports for rxfnsc_imports'
const files = ['library.rxbin', 'classlib.rxbin', 'rxcexits.rxbin',
    'rxunicode-core.rxbin', 'rxcstream.rxplugin', 'rxfs.rxplugin']
const work = fs.mkdtempSync(join(tmpdir(), 'crexx-classic-import-'))
const source = join(work, 'source with spaces')
const build = join(work, 'build with spaces')
const inputs = join(build, 'bin')
const imports = join(build, 'compiler-imports')
const stale = join(imports, 'rxfnsg.rxbin')

function run(...args) {
    const result = spawnSync(cmake, args, { encoding: 'utf8', maxBuffer: Infinity })
    if (result.error) throw result.error
    const output = result.stdout + result.stderr
    assert.equal(result.status, 0, output)
    return output
}
const mtime = file => fs.statSync(file, { bigint: true }).mtimeNs
const snapshot = () => new Map(files.map(name => [name, mtime(join(imports, name))]))
function stage(label, refreshed) {
    const output = run('--build', build, '--target', 'rxfnsc_imports', '--parallel', '1')
    assert.equal(output.includes(notice), refreshed, label + '\n' + output)
    assert.deepEqual(fs.readdirSync(imports).sort(), [...files].sort(), label)
    for (const file of files) {
        assert.deepEqual(fs.readFileSync(join(imports, file)), fs.readFileSync(join(inputs, file)), label + ': ' + file)
    }
}
function noop(label) {
    const before = snapshot()
    stage(label, false)
    assert.deepEqual(snapshot(), before, label + ': unchanged inputs changed staged timestamps')
}
try {
    for (const directory of [source, inputs, imports]) fs.mkdirSync(directory, { recursive: true })
    for (const file of files) fs.writeFileSync(join(inputs, file), 'stand-in input: ' + file + '\n')
    fs.writeFileSync(stale, 'obsolete G metadata\n')
    fs.writeFileSync(join(source, 'CMakeLists.txt'), `cmake_minimum_required(VERSION 3.24)
project(ClassicImportStaging NONE)
include("\${CREXX_SOURCE}/cmake/CrexxImportRoots.cmake")
foreach(provider IN ITEMS cstream fs)
  add_library(\${provider} UNKNOWN IMPORTED GLOBAL)
  set_target_properties(\${provider} PROPERTIES
    IMPORTED_LOCATION "\${CMAKE_BINARY_DIR}/bin/rx\${provider}.rxplugin")
endforeach()
add_custom_target(library DEPENDS "\${CMAKE_BINARY_DIR}/bin/library.rxbin")
add_custom_target(classlib DEPENDS "\${CMAKE_BINARY_DIR}/bin/classlib.rxbin")
add_custom_target(compiler_exit_bin DEPENDS "\${CMAKE_BINARY_DIR}/bin/rxcexits.rxbin")
add_custom_target(rxunicode_core DEPENDS "\${CMAKE_BINARY_DIR}/bin/rxunicode-core.rxbin")
` + owner.slice(start, end))
    run('-S', source, '-B', build, '-G', generator, '-DCREXX_SOURCE=' + root)
    stage('cold staging', true)
    assert(!fs.existsSync(stale))
    noop('cold no-op')
    for (const file of files) {
        const before = snapshot()
        fs.unlinkSync(join(imports, file))
        stage('missing ' + file, true)
        const after = snapshot()
        for (const name of files) if (name !== file) assert.equal(after.get(name), before.get(name), file)
        noop('recovered ' + file + ' no-op')
    }
    const core = join(inputs, 'rxunicode-core.rxbin')
    for (const changed of [false, true]) {
        const before = snapshot()
        // Older Make compares whole seconds. Advance the input past the stamp
        // while preserving the old bytes for the first refresh.
        Atomics.wait(new Int32Array(new SharedArrayBuffer(4)), 0, 0, 1020 - Date.now() % 1000)
        if (changed) fs.writeFileSync(core, 'changed core input\n')
        else {
            fs.utimesSync(core, new Date(), new Date())
            fs.writeFileSync(stale, 'obsolete G metadata\n')
        }
        assert([...before.values()].every(time => mtime(core) > time))
        const label = (changed ? 'changed' : 'same') + '-byte core refresh'
        stage(label, true)
        const after = snapshot()
        assert.deepEqual(files.filter(name => after.get(name) !== before.get(name)), changed ? ['rxunicode-core.rxbin'] : [])
        noop(label + ' no-op')
    }
} finally {
    fs.rmSync(work, { recursive: true })
}
console.log('PASS: Classic import staging (' + generator + '; cold, six missing outputs, same-byte and changed-byte refreshes, no-ops)')

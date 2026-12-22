import assert from 'node:assert/strict'
import {execFileSync} from 'node:child_process'
import {createHash} from 'node:crypto'
import fs from 'node:fs'
import {tmpdir} from 'node:os'
import {dirname, join, resolve} from 'node:path'
import test from 'node:test'
import {collect, compileProbe, contracts, engines, files, inspect, inventory, prepare, prove, relocate, sourceKey}
    from '../qa-portable.mjs'

const hash = data => createHash('sha256').update(data).digest('hex')
function scratch(t) {
    const root = fs.mkdtempSync(join(tmpdir(), 'crexx-portable-test-'))
    t.after(() => fs.rmSync(root, {recursive: true}))
    return root
}

function fixture(dir, build) {
    for (const name of files()) {
        const path = join(dir, name)
        fs.mkdirSync(dirname(path), {recursive: true})
        if (build) fs.copyFileSync(join(build, name), path)
        else fs.writeFileSync(path, name.endsWith('.rxbin') ? 'cReXx008test' : 'fixture')
    }
    if (!build) fs.writeFileSync(join(dir, 'probe.rxbin'), 'cReXx008probe')
}

test('the key tracks catalogue, selected fixtures and seed but excludes unrelated leaves and research', () => {
    const key = (path, seed = null) => sourceKey('100644 blob abc\t' + path + '\0', seed)
    const empty = key('docs/QA.md')
    for (const path of ['scripts/qa-actions.cjs', 'scripts/qa-retention.cjs', 'cmake/tests/scheduling.cmake',
                        'driver/driver.c', 'research/level-l/file.crexx', 'compiler/tests/a.crexx',
                        'lib/rxfnsg/rexx/unicode.md', 'interpreter/rxvm.c']) assert.equal(key(path), empty, path)
    for (const path of ['interpreter/rxvalue.h', 'compiler/exits/CMakeLists.txt', 'binutils/include/rxbin.h',
                        'lib/plugins/fs/fs.c', 'lib/rxfnsg/rexx/unicode.crexx',
                        'interpreter/tests/rexx/test_context_output.crexx', 'tools/generate-rxas-catalog.c'])
        assert.notEqual(key(path), empty, path)
    assert.notEqual(key('docs/QA.md', {digest: 'new'}), empty)
})

test('only tracked CRLF translations may be restored, with no partial rewrite on a conflict', t => {
    const dir = scratch(t)
    fs.writeFileSync(join(dir, 'input'), 'a\r\nb\r\n')
    fs.writeFileSync(join(dir, 'changed'), 'other')
    const blob = () => Buffer.from('a\nb\n')
    assert.throws(() => prepare(dir, ['input', 'changed'], blob), /unexpected catalogue edit/)
    assert.equal(fs.readFileSync(join(dir, 'input'), 'utf8'), 'a\r\nb\r\n')
    assert.equal(prepare(dir, ['input'], blob), 1)
    assert.equal(prepare(dir, ['input'], blob), 0)
})

test('only the concrete supported VM sets can qualify', () => {
    for (const [profile, target] of [['linux-x86_64', 'linux-x64'], ['macos-arm64', 'darwin-arm64'],
        ['macos-x86_64', 'darwin-x64'], ['windows-mingw', 'win32-x64']])
        assert.deepEqual(engines(profile, target), ['rxbvm', 'rxtvm'])
    assert.deepEqual(engines('windows-msvc', 'win32-x64'), ['rxbvm'])
    assert.throws(() => engines('windows-mingw', 'linux-x64'), /unsupported/)
    assert.throws(() => collect('.', '.', 'macos-arm64'), /canonical producer/)
})

test('manifest authentication, revision and exact portable inventory', t => {
    const dir = scratch(t)
    fixture(dir)
    const manifest = join(dir, 'portable.json')
    const commit = execFileSync('git', ['rev-parse', 'HEAD'], {encoding: 'utf8'}).trim()
    const record = {schema: 1, producer: 'linux-x86_64', commit, key: sourceKey(),
        files: inventory(dir), rxfs: 'a'.repeat(64), catalogue: 'b'.repeat(64)}
    assert.equal(Object.keys(record.files).length, 26)
    assert(files().every(name => !name.includes('research/') && !name.includes('_native')))
    function set(changes = {}) {
        const bytes = JSON.stringify({...record, ...changes})
        fs.writeFileSync(manifest, bytes)
        return hash(bytes)
    }
    assert.deepEqual(inspect(dir, set(), true), record)
    assert.throws(() => inspect(dir, '0'.repeat(64)), /digest/)
    const old = set({commit: 'c'.repeat(40)})
    inspect(dir, old)
    assert.throws(() => inspect(dir, old, true), /revision/)
    for (const changes of [{producer: 'windows-msvc'}, {key: '0'.repeat(64)}, {extra: 'changed'}])
        assert.throws(() => inspect(dir, set(changes)), /incompatible/)
    const valid = set()
    const extra = join(dir, 'bin/launcher.a')
    fs.writeFileSync(extra, 'native')
    assert.throws(() => inspect(dir, valid), /unexpected portable member/)
    fs.unlinkSync(extra)
    const target = join(dir, 'bin/library.rxbin')
    fs.writeFileSync(target, 'cReXx008other')
    assert.throws(() => inspect(dir, valid), /incompatible/)
    fs.writeFileSync(target, 'cReXx007')
    assert.throws(() => inspect(dir, valid), /incompatible RXBIN/)
    fs.unlinkSync(target)
    assert.throws(() => inspect(dir, valid), /missing portable members/)
    if (process.platform !== 'win32') {
        fs.symlinkSync('rxcexits.rxbin', target)
        assert.throws(() => inspect(dir, valid), /linked portable member/)
    }
})

const buildPath = process.env.CREXX_TEST_PORTABLE_BUILD
if (buildPath) test('private replay of native admission and installed consumer on an existing build', t => {
    const work = scratch(t)
    const build = resolve(buildPath), dir = join(work, 'donor'), tmp = join(work, 'producer')
    fixture(dir, build)
    relocate(dir, build, tmp)
    compileProbe(build, tmp)
    fs.copyFileSync(join(tmp, 'consumer.rxbin'), join(dir, 'probe.rxbin'))
    const data = {files: inventory(dir), ...contracts(build, work), commit: 'local test only'}
    const profile = process.env.CREXX_QA_PROFILE
    prove(dir, build, data, profile, true)
    prove(dir, build, data, profile)
    for (const key of ['rxfs', 'catalogue'])
        assert.throws(() => prove(dir, build, {...data, [key]: 'bad'}, profile), /incompatible/)

    // Exercise the receiver's CMake dependency graph with a temporary test
    // manifest. This never invokes export or creates an authenticated donor.
    const project = join(work, 'project'), out = join(work, 'build')
    const member = files().find(name => name.endsWith('/http.rxas'))
    const commit = execFileSync('git', ['rev-parse', 'HEAD'], {encoding: 'utf8'}).trim()
    const document = JSON.stringify({...data, schema: 1, producer: 'linux-x86_64', commit, key: sourceKey()})
    fs.writeFileSync(join(dir, 'portable.json'), document)
    fs.mkdirSync(project)
    fs.mkdirSync(join(out, 'bin'), {recursive: true})
    const lines = ['cmake_minimum_required(VERSION 3.24)', 'project(receiver NONE)',
        'include("' + resolve('cmake/CrexxQaPortable.cmake').replaceAll('\\', '/') + '")']
    for (const name of [...engines(profile), 'fs', 'llrxascataloggen', 'rxpa-contract']) {
        const file = name === 'fs' ? 'rxfs.rxplugin' : name + (process.platform === 'win32' ? '.exe' : '')
        fs.copyFileSync(join(build, 'bin', file), join(out, 'bin', file))
        lines.push('add_executable(' + name + ' IMPORTED)',
            'set_property(TARGET ' + name + ' PROPERTY IMPORTED_LOCATION "${CMAKE_BINARY_DIR}/bin/' + file + '")')
    }
    lines.push('crexx_portable_copy("bin/rxfnsg.rxbin" "${CMAKE_BINARY_DIR}/bin/rxfnsg.rxbin" "${CMAKE_BINARY_DIR}/' + member + '")',
        'add_custom_target(receive ALL DEPENDS "${CMAKE_BINARY_DIR}/bin/rxfnsg.rxbin")', 'crexx_portable_admission()')
    fs.writeFileSync(join(project, 'CMakeLists.txt'), lines.join('\n') + '\n')
    const configure = ['-S', project, '-B', out, '-G', 'Ninja', '-DCREXX_QA_PORTABLE_DIR=' + dir,
        '-DCREXX_QA_PORTABLE_SHA256=' + hash(document)]
    const cmake = (...args) => execFileSync('cmake', args, {stdio: 'pipe', encoding: 'utf8'})
    assert.throws(() => cmake(...configure, '-DCMAKE_BUILD_TYPE=Debug'))
    cmake(...configure, '-DCMAKE_BUILD_TYPE=Release')
    cmake('--build', out)
    for (const name of ['bin/rxfnsg.rxbin', member])
        assert.deepEqual(hash(fs.readFileSync(join(out, name))), data.files[name])
    assert.match(cmake('--build', out), /no work to do/)
    fs.appendFileSync(join(dir, member), 'changed')
    assert.throws(() => cmake('--build', out), /incompatible portable source/)
})

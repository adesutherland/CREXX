import test from 'node:test'
import assert from 'node:assert/strict'
import fs from 'node:fs'
import {execFileSync} from 'node:child_process'
import {tmpdir} from 'node:os'
import {dirname, join} from 'node:path'
import {archive, extract, inventory} from '../release-archive.cjs'
import {checkBuildRevision} from '../release-consumer.mjs'
import {verifyCoreInventory} from '../package-core-release.mjs'
import {verifyCore, overlayCore, checkSdk} from '../package-sdk-release.mjs'
import {runner, windowsExecutionEnvironment} from '../release-consumer.mjs'

function scratch(t) {
    const root = fs.mkdtempSync(join(tmpdir(), 'crexx release tests '))
    t.after(() => fs.rmSync(root, {recursive: true}))
    return root
}
function put(path, contents) {
    fs.mkdirSync(dirname(path), {recursive: true})
    fs.writeFileSync(path, contents, {mode: 0o755})
}

test('ZIP preserves files, execute bits, aliases and the HTTP example under a relocated core', t => {
    const tmp = scratch(t), payload = join(tmp, 'CREXX-platform')
    put(join(payload, 'bin/rxbvm'), 'qualified executable')
    const example = 'examples/llm/ollama_generate.crexx'
    put(join(payload, example), fs.readFileSync(new URL('../../' + example, import.meta.url)))
    if (process.platform !== 'win32') fs.symlinkSync('rxbvm', join(payload, 'bin/rxvm'))
    const zip = join(tmp, 'core.zip')
    archive(payload, zip)
    const relocated = join(tmp, 'extracted with spaces')
    extract(zip, relocated)
    const core = join(relocated, 'CREXX-platform')
    assert.deepEqual(inventory(core), inventory(payload))
    if (process.platform !== 'win32') {
        assert.equal(fs.readlinkSync(join(core, 'bin/rxvm')), 'rxbvm')
        fs.accessSync(join(core, 'bin/rxvm'), fs.constants.X_OK)
    }
    verifyCoreInventory(core)
    assert.throws(() => extract(zip, relocated), /collision/)
    const plugin = join(tmp, 'plugin/CREXX-platform')
    put(join(plugin, 'bin/providers/addition'), 'optional')
    archive(plugin, join(tmp, 'plugin.zip'))
    extract(join(tmp, 'plugin.zip'), relocated)
    assert.equal(fs.readFileSync(join(core, 'bin/providers/addition'), 'utf8'), 'optional')
})

test('core rejects lookalikes, provider directories, model files and links to the exception', t => {
    const tmp = scratch(t)
    for (const [i, name] of ['bin/rxllama.rxplugin', 'bin/providers/libllama.dylib', 'bin/providers/LLAMA.dll',
        'bin/providers/rxllama.native.json', 'bin/ollama_generate.crexx', 'examples/llm/ollama_generate.rxbin',
        'examples/llm/ollama_generate.crexx.rxplugin', 'share/llama/other', 'examples/llm/ollama_generate.crexx/file',
        'model.gguf', 'MODEL.GGUF'].entries()) {
        const core = join(tmp, String(i))
        put(join(core, name), 'leak')
        assert.throws(() => verifyCoreInventory(core), /leaked into core/)
    }
    if (process.platform !== 'win32') {
        const core = join(tmp, 'links')
        const path = join(core, 'examples/llm/ollama_generate.crexx')
        fs.mkdirSync(dirname(path), {recursive: true})
        fs.symlinkSync('../../bin/rxbvm', path)
        assert.throws(() => verifyCoreInventory(core), /llama component/)
        assert.throws(() => archive(core, join(tmp, 'unsafe.zip')), /Nonlocal archive/)
    }
})

test('archive rejects nonlocal paths before creating the destination', t => {
    const tmp = scratch(t), dir = join(tmp, 'one')
    put(join(tmp, 'escape'), 'nonlocal')
    fs.mkdirSync(dir)
    execFileSync('cmake', ['-E', 'tar', 'cf', 'bad.zip', '--format=zip', '--', '../escape'], {cwd: dir})
    assert.throws(() => extract(join(dir, 'bad.zip'), join(tmp, 'installed')), /Nonlocal archive/)
    assert(!fs.existsSync(join(tmp, 'installed')))
})

test('an archive cannot claim a stale or ambiguous configured revision', t => {
    const dir = scratch(t), sha = 'a'.repeat(40), info = join(dir, 'BUILDINFO')
    put(info, 'version=1\r\ncommit=' + sha + '\r\n')
    checkBuildRevision(dir, sha)
    assert.throws(() => checkBuildRevision(dir, 'b'.repeat(40)), /BUILDINFO/)
    fs.appendFileSync(info, 'commit=' + sha + '\n')
    assert.throws(() => checkBuildRevision(dir, sha), /BUILDINFO/)
})

test('SDK overlay requires the exact tested core, source revision and platform', t => {
    const tmp = scratch(t), core = join(tmp, 'core')
    const id = {platform: 'windows-x64', toolchain: 'msvc', commit: 'a'.repeat(40)}
    put(join(core, 'BUILDINFO'), 'commit=' + id.commit + '\n')
    put(join(core, 'bin/crexx.exe'), 'signed')
    const seal = () => put(join(core, 'core-package.json'), JSON.stringify({schema: 1, component: 'core',
        ...id, llama_enabled: false, files: inventory(core, 'core-package.json')}))
    seal()
    verifyCore(core, id)
    for (const change of [{commit: 'b'.repeat(40)}, {toolchain: 'mingw'}, {platform: 'linux-x64'}])
        assert.throws(() => verifyCore(core, {...id, ...change}), /mismatch/)
    const sdk = join(tmp, 'sdk')
    put(join(sdk, 'bin/crexx.exe'), 'unsigned')
    overlayCore(core, sdk)
    assert.equal(fs.readFileSync(join(sdk, 'bin/crexx.exe'), 'utf8'), 'signed')
    assert.throws(() => checkSdk(sdk, id.platform, tmp), /SDK is missing/)
    put(join(core, 'BUILDINFO'), 'commit=stale\n')
    assert.throws(() => verifyCore(core, id), /hash mismatch/)
    seal()
    assert.throws(() => verifyCore(core, id), /BUILDINFO/)
})

test('Windows execution drops development paths regardless of key case', () => {
    for (const [sys, path] of [['SYSTEMROOT', 'PATH'], ['SystemRoot', 'Path']]) {
        const env = {[sys]: 'C:\\Windows', [path]: 'compiler path', TEMP: 'tmp'}
        const runtime = windowsExecutionEnvironment(env)
        assert.equal(runtime.PATH, 'C:\\Windows\\System32;C:\\Windows')
        assert.equal(runtime.TEMP, 'tmp')
        assert.deepEqual(Object.keys(runtime).filter(k => k.toUpperCase() === 'PATH'), ['PATH'])
        assert.equal(env[path], 'compiler path')
    }
})

test('consumer command recorder checks status and actual output independently', t => {
    const tmp = scratch(t), records = []
    const run = runner(tmp, tmp, records)
    run('negative', [process.execPath, '-e', 'console.error("EXPECTED");process.exit(1)'], 'EXPECTED', {status: 1})
    assert.equal(records[0].returncode, 1)
    assert.throws(() => run('no-output', [process.execPath, '-e', '// marker'], 'marker'), /missing expected/)
    assert.throws(() => run('panic', [process.execPath, '-e', 'console.log("PANIC:")']), /failed/)
})

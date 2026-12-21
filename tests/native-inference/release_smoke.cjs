'use strict'
// Release qualification runs only local random-weight fixtures. Timed sampling
// is an explicit diagnostic request and can never produce a passing result.
const fs = require('node:fs')
const path = require('node:path')
const os = require('node:os')
const assert = require('node:assert/strict')
const { spawn, spawnSync } = require('node:child_process')
const { once } = require('node:events')
const { join, resolve, basename, dirname } = path
const { args, json, write, lines, copy, files, digest, local, verifyProvider } = require('../../scripts/llama-package.cjs')
const windows = process.platform === 'win32', ext = windows ? '.exe' : ''
const mkdir = dir => fs.mkdirSync(dir, { recursive: true })

function environments() {
    const clean = { ...process.env }
    for (const key of Object.keys(clean))
        if (['CREXX_HOME', 'DYLD_LIBRARY_PATH', 'DYLD_FALLBACK_LIBRARY_PATH', 'LD_LIBRARY_PATH',
            'GGML_BACKEND_PATH', 'CREXX_PROVIDER_PATH', 'CREXX_LLAMA_GLUE_PROBES'].includes(key.toUpperCase())) delete clean[key]
    const consumer = { ...clean }
    if (windows) {
        for (const key of Object.keys(consumer)) if (key.toUpperCase() === 'PATH') delete consumer[key]
        consumer.PATH = join(process.env.SystemRoot, 'System32') + ';' + process.env.SystemRoot
    }
    return { clean, consumer }
}

function runner(work, logs, records, diagnostics = {}) {
    const { clean, consumer } = environments()
    return async function run(label, argv, marker, options = {}) {
        const { expected = 0, cwd = work, env = options.build ? clean : consumer } = options
        const log = join(logs, label + '.log')
        const fd = fs.openSync(log, 'w')
        const capture = diagnostics.command || (label === 'engine' && diagnostics.engine)
        let alarm, stopped = false, status, signal
        try {
            const child = spawn(argv[0], argv.slice(1), { cwd, env, stdio: ['ignore', fd, fd] })
            if (capture) alarm = setTimeout(() => {
                stopped = true
                const output = fs.openSync(join(logs, label + '-sampler.log'), 'w')
                try {
                    spawnSync('/usr/bin/sample', [String(child.pid), '3', '1', '-file', join(logs, label + '-stack.txt')],
                        { stdio: ['ignore', output, output] })
                } finally {
                    fs.closeSync(output)
                    child.kill('SIGKILL')
                }
            }, capture * 1000)
            ;[status, signal] = await once(child, 'close')
        } finally {
            clearTimeout(alarm)
            fs.closeSync(fd)
        }
        records.push({ label, argv, returncode: status, signal, consumer_environment: !options.build })
        const text = fs.readFileSync(log, 'utf8')
        if (stopped) throw Error(label + ' stopped for diagnostic stack capture')
        if (signal || status !== expected || /ERROR: (Address|Leak)Sanitizer|PANIC:/.test(text) ||
            (!expected && text.includes('FAIL:')) || (marker && !text.includes(marker)))
            throw Error(label + ' exited ' + (signal || status) + ', expected ' + expected + ' ' + (marker || '') + '\n' + text.slice(-3000))
        console.log('PASS:', label)
    }
}

function copyRuntime(source, target) {
    mkdir(dirname(target))
    // JSON files are modified in the negative controls. Never share those.
    if (!source.endsWith('.json')) {
        try { fs.linkSync(fs.realpathSync(source), target); return } catch { /* fall back across volumes */ }
    }
    copy(source, target)
}

function coreImports(bin, imports) {
    mkdir(imports)
    for (const name of ['library.rxbin', 'classlib.rxbin', 'rxfnsg.rxbin', 'rxcexits.rxbin', 'rxfs.rxplugin', 'rxjson.rxplugin'])
        if (fs.existsSync(join(bin, name))) copy(join(bin, name), join(imports, name))
}

async function bytecode(run, work, bin, imports, source, mode, label, runners, tail, marker, assembleNoopt = false) {
    const program = join(work, label || 'consumer'), linked = program + '-linked'
    const prefix = label ? label + '-' : ''
    const flags = mode === 'noopt' ? ['-n'] : []
    await run(prefix + 'compile', [join(bin, 'rxc' + ext), '--no-exe-import', ...flags, '-i', imports, '-o', program, source])
    await run(prefix + 'assemble', [join(bin, 'rxas' + ext), ...(assembleNoopt ? flags : []), '-o', program, program])
    await run(prefix + 'link', [join(bin, 'rxlink' + ext), '-o', linked, program,
        ...['library', 'classlib', 'rxfnsg'].map(name => join(imports, name))])
    for (const vm of runners)
        await run(label ? prefix + vm : 'run', [join(bin, vm + ext), linked, '-a', ...tail], marker)
    return linked
}

async function verify(options, work, logs, records, preferred, configured, diagnostics) {
    const build = resolve(options.build), source = resolve(options.source)
    const tests = join(source, 'tests/native-inference'), helper = resolve(options.helper)
    const run = runner(work, logs, records, diagnostics)
    const info = json(join(tests, 'fixtures/manifest.json'))
    const fixture = join(work, 'fixture.gguf')
    copy(join(tests, 'fixtures', local(info.filename)), fixture)
    assert(fs.statSync(fixture).size === info.bytes && info.bytes < 5 * 1024 * 1024)
    assert.equal(digest(fixture), info.sha256)
    const prefix = options.payload ? resolve(options.payload) : join(work, 'payload')
    const bin = join(prefix, 'bin')
    if (!options.payload) {
        fs.cpSync(join(build, 'bin'), bin, {recursive: true, verbatimSymlinks: true})
        await run('stage-guides', ['cmake', '--install', build, '--prefix', prefix, '--component', 'llama-docs'], null, { build: true })
    }
    const providers = join(bin, 'providers')
    const manifest = verifyProvider(providers, options.backends || 'cpu')
    assert.equal(manifest.engine, info.upstream)
    assert.equal(manifest.provider, 'rxllama')
    const bootstrap = windows ? lines(join(build, 'lib/plugins/llama/tests/release-smoke-bootstrap-files.txt')) : []
    assert(!windows || bootstrap.length)
    const engines = ['rxvm', ...configured.filter(vm => vm !== preferred)]
    for (const name of [...bootstrap, 'rxllama.rxplugin', ...['crexx-provider-package', 'rxvm', ...configured].map(n => n + ext)]) {
        assert.equal(basename(name), name)
        assert(fs.statSync(join(bin, name)).isFile(), name)
    }
    const contract = join(work, 'rebuilt-contract.rxbin')
    await run('provider-contract', [join(bin, 'rxpa-contract' + ext), '--rxbin', join(bin, 'rxllama.rxplugin'), '-o', contract])
    const image = fs.readFileSync(contract)
    assert(image.subarray(0, 8).toString() === 'cReXx008' && image.equals(fs.readFileSync(join(build, 'bin/contracts/rxllama.rxbin'))))
    fs.unlinkSync(contract)
    if (windows) assert.equal(digest(join(bin, 'rxvm.exe')), digest(join(bin, preferred + '.exe')))
    else assert.equal(fs.readlinkSync(join(bin, 'rxvm')), preferred)
    assert(!files(prefix).some(name => name.endsWith('.gguf')), 'Model leaked into payload')
    for (const name of ['README.md', 'common.md', 'installation.md', 'models.md', 'reference.md', 'qualification.md',
        ...['common', 'persistent', 'shared'].flatMap(kind => ['generation', 'embeddings'].map(type => 'examples/' + kind + '_' + type + '.crexx'))])
        assert(fs.statSync(join(prefix, 'share/crexx/llama', name)).isFile())
    write(join(logs, 'payload-manifest.json'), manifest)
    const engine = join(work, 'engine')
    for (const entry of manifest.runtime_files) copyRuntime(join(providers, entry.path), join(engine, entry.path))
    const command = [join(engine, basename(helper)), fixture]
    copy(helper, command[0])
    await run('engine', command, 'PASS: release engine smoke', { cwd: engine })
    const runtime = join(engine, 'rxllama.runtime.json'), broken = json(runtime)
    for (const entry of broken.backends) if (entry.backend.startsWith('cpu')) entry.sha256 = '0'.repeat(64)
    write(runtime, broken)
    await run('altered-backend-rejected', command, 'no usable verified CPU backend variant', { expected: 1, cwd: engine })
    fs.unlinkSync(runtime)
    await run('missing-manifest-rejected', command, 'FAIL:', { expected: 1, cwd: engine })
    fs.rmSync(engine, { recursive: true })

    const src = join(work, 'smoke.crexx'), marker = 'PASS: public llama release provider'
    copy(join(tests, 'release_provider_smoke.crexx'), src)
    for (const mode of ['opt', 'noopt'])
        await bytecode(run, work, bin, bin, src, mode, mode, engines, [fixture, info.sha256], marker)
    const buildNative = async (label, output, src) => {
        mkdir(dirname(output))
        await run(label, [join(bin, 'crexx' + ext), '--program', output, src, '--jobs', '1', '--native'],
            'PUBLISHED: native program', { build: true, env: { ...environments().clean, CREXX_HOME: prefix } })
    }
    const native = join(work, 'native'), relocated = join(work, 'relocated')
    await buildNative('native-build', join(native, 'smoke'), src)
    const exe = 'smoke' + ext
    copy(join(native, exe), join(relocated, exe))
    assert(fs.existsSync(join(native, 'rxllama.native.json')))
    for (const name of fs.readdirSync(native).filter(name => name.endsWith('.native.json'))) {
        copy(join(native, name), join(relocated, name))
        for (const item of json(join(native, name)).runtime_files)
            copyRuntime(join(native, local(item.path)), join(relocated, item.path))
    }
    fs.rmSync(native, { recursive: true })
    await run('relocated-native', [join(relocated, exe), fixture, info.sha256], marker, { cwd: relocated })

    const text = join(tests, 'fixtures/llama-text.gguf'), hash = json(join(tests, 'fixtures/text-manifest.json')).sha256
    assert.equal(digest(text), hash)
    const common = join(tests, 'common_package.crexx'), imports = join(work, 'core-imports')
    coreImports(bin, imports)
    for (const mode of ['opt', 'noopt'])
        await bytecode(run, work, bin, imports, common, mode, 'common-' + mode, engines, ['present', text, hash], 'PASS: common package present')
    const from = join(work, 'common-native'), target = join(work, 'common-relocated')
    await buildNative('common-native-build', join(from, 'consumer'), common)
    assert(!fs.existsSync(join(from, 'rxllama.native.json')))
    fs.cpSync(from, target, { recursive: true, verbatimSymlinks: true })
    fs.rmSync(from, { recursive: true })
    const check = (name, status) => run('common-relocated-' + name,
        [join(target, 'consumer' + ext), status, text, hash], 'PASS: common package ' + status, { cwd: target })
    await check('absent', 'provider_unavailable')
    const plugin = join(target, 'rxllama.rxplugin')
    copy(join(bin, 'rxfs.rxplugin'), plugin)
    await check('incompatible', 'provider_incompatible')
    copy(join(bin, 'rxllama.rxplugin'), plugin)
    for (const name of files(providers)) copyRuntime(join(providers, name), join(target, 'providers', name))
    for (const name of bootstrap) copy(join(bin, name), join(target, name))
    await check('present', 'present')
    fs.unlinkSync(plugin)
    await check('removed', 'provider_unavailable')
}

async function main() {
    const options = args(['build', 'source', 'helper', 'output-root'], ['payload', 'backends', 'capture-engine-after', 'capture-command-after'])
    const diagnostics = {}
    for (const name of ['engine', 'command']) {
        const seconds = Number(options['capture-' + name + '-after'] || 0)
        assert(seconds === 0 || (Number.isInteger(seconds) && seconds > 0 && seconds < 1800 && process.platform === 'darwin'))
        diagnostics[name] = seconds
    }
    const tests = join(options.build, 'lib/plugins/llama/tests')
    const preferred = fs.readFileSync(join(tests, 'release-smoke-default-vm.txt'), 'utf8').trim()
    const configured = fs.readFileSync(join(tests, 'release-smoke-vms.txt'), 'utf8').trim().split(';')
    assert(['rxbvm', 'rxbvm;rxtvm'].includes(configured.join(';')) && configured.includes(preferred))
    mkdir(options['output-root'])
    const logs = fs.mkdtempSync(join(resolve(options['output-root']), 'release-smoke-'))
    const work = fs.mkdtempSync(join(os.tmpdir(), 'crexx-release-smoke-'))
    console.log('SMOKE_RECORD=' + logs)
    const started = performance.now(), commands = []
    let outcome = 'failed'
    try {
        await verify(options, work, logs, commands, preferred, configured, diagnostics)
        outcome = 'passed'
    } finally {
        write(join(logs, 'summary.json'), { outcome, elapsed_seconds: (performance.now() - started) / 1000, commands,
            work, build: resolve(options.build), required_backends: options.backends || 'cpu', preferred_vm: preferred,
            model_downloads: 0, scope: 'Package and fixture smoke only' })
        if (outcome === 'passed') fs.rmSync(work, {recursive: true})
    }
}
if (require.main === module) main().catch(error => { console.error(error); process.exitCode = 1 })
module.exports = { runner, coreImports, bytecode, environments }

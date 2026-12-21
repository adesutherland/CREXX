'use strict'
// Check wrapper metadata and real Classic consumers in exact, isolated roots.
const assert = require('node:assert/strict')
const fs = require('node:fs')
const { tmpdir } = require('node:os')
const { basename, join, resolve } = require('node:path')
const { spawnSync } = require('node:child_process')
const { parseArgs } = require('node:util')
const { values: { 'bin-root': binRoot, vm, mode } } = parseArgs({ options: {
    'bin-root': { type: 'string' }, vm: { type: 'string', default: 'rxbvm' },
    mode: { type: 'string', default: 'opt' }
} })
assert(binRoot && ['rxbvm', 'rxtvm'].includes(vm) && ['opt', 'noopt'].includes(mode))
const bin = resolve(binRoot), root = resolve(__dirname, '../../../..')
const flags = mode === 'noopt' ? ['-n'] : []
const ext = process.platform === 'win32' ? '.exe' : ''
const libraries = ['library', 'classlib', 'rxfnsc', 'llctarget']
const dlls = ext ? fs.readdirSync(bin).filter(name => /\.dll$/i.test(name)) : []
const work = fs.mkdtempSync(join(tmpdir(), 'crexx-classic-provider-'))
const env = { ...process.env }
for (const key of Object.keys(env)) if (['PATH', 'CREXX_PROVIDER_PATH'].includes(key.toUpperCase())) delete env[key]
env.PATH = join(work, 'no-tools')
let commands = 0
function run(label, argv, cwd, failure = false) {
    ++commands
    const result = spawnSync(argv[0], argv.slice(1), { cwd, env, maxBuffer: Infinity })
    if (result.error) throw result.error
    const detail = label + ': ' + (result.signal || result.status) + '\n' +
        result.stdout.subarray(-4000) + result.stderr.subarray(-4000)
    assert(failure ? result.status > 0 : result.status === 0, detail)
    return result
}
function exact(dir, names) {
    assert.deepEqual(fs.readdirSync(dir).sort(), [...names].sort(), dir)
}
function stage(name, files) {
    const dir = join(work, name)
    fs.mkdirSync(dir)
    for (const file of files) fs.copyFileSync(join(bin, file), join(dir, file))
    exact(dir, files)
    return dir
}
const rxbin = name => name + '.rxbin'
function runtime(name, libs) {
    const files = [vm + ext, ...dlls, ...libs.map(rxbin)]
    const dir = stage(name, files)
    const providers = join(dir, 'providers')
    fs.mkdirSync(providers)
    for (const file of ['rxfs.rxplugin', 'rxcstream.rxplugin']) {
        const source = join(bin, 'providers', file)
        fs.copyFileSync(fs.existsSync(source) ? source : join(bin, file), join(providers, file))
    }
    exact(dir, [...files, 'providers'])
    exact(providers, ['rxfs.rxplugin', 'rxcstream.rxplugin'])
    return dir
}
const normalize = bytes => bytes.toString('latin1').replaceAll('\r\n', '\n')
try {
    fs.mkdirSync(env.PATH)
    const tools = stage('tools', [...['rxc-c', 'rxas', 'rxlink', 'rxdas'].map(name => name + ext), ...dlls])
    const tool = name => join(tools, name + ext)
    assert(!fs.existsSync(tool('rxc')))
    const imports = stage('imports', [...libraries, 'rxunicode-core'].map(rxbin))
    const assembly = run('Classic wrapper metadata', [tool('rxdas'), join(imports, 'rxfnsc.rxbin')], tools).stdout.toString()
    const hints = [...assembly.matchAll(/^\s*\.meta\s+"(_?rxunicode\.[^"]+)"\s*=\s*"\.autoload"\s+"([^"]+)"/gmi)]
    assert(hints.length, 'Classic wrappers have no Unicode autoload hints')
    const symbols = new Set(hints.map(match => match[1].toLowerCase()))
    for (const proc of ['tonfd', 'tonfc', 'tonfkd', 'tonfkc', 'isnfd', 'isnfc', 'isnfkd', 'isnfkc']) {
        assert(symbols.has('rxunicode.' + proc), proc)
    }
    for (const hint of hints) assert.equal(hint[2], 'rxunicode-core', hint[1])
    const core = runtime('core autoload', [...libraries, 'rxunicode-core'])
    const combined = runtime('G preloaded', [...libraries, 'rxfnsg'])
    const linkedRoot = runtime('static target', [])
    const fixture = join(root, 'compiler/tests/rexx_src/levelc_unicode_services')
    for (const [source, expected, stream] of [
        [fixture + '.rexx', normalize(fs.readFileSync(fixture + '.expected')), false],
        [join(root, 'tests/rxpa/classic_stream_package.rexx'), 'PASS: packaged Classic encoded stream\n', true]
    ]) {
        const label = basename(source, '.rexx')
        const dir = join(tools, label)
        fs.mkdirSync(dir)
        const staged = join(dir, basename(source))
        fs.copyFileSync(source, staged)
        const out = join(dir, 'program')
        run(label + ' compile', [tool('rxc-c'), ...flags, '--no-exe-import', '-i', imports, '-o', out, staged], dir)
        run(label + ' assemble', [tool('rxas'), ...flags, out], dir)
        const linked = join(linkedRoot, label)
        const inputs = [rxbin(out), ...[...libraries, 'rxunicode-core'].map(name => join(imports, rxbin(name)))]
        run(label + ' static link', [tool('rxlink'), '-o', linked, ...inputs], dir)
        for (const target of [core, combined, linkedRoot]) {
            const argv = [join(target, vm + ext)]
            if (target === linkedRoot) argv.push('--no-autoload', rxbin(linked))
            else {
                const program = join(target, rxbin(label))
                fs.copyFileSync(rxbin(out), program)
                argv.push(program, ...libraries.map(name => join(target, rxbin(name))))
                // Only G is preloaded. The wrapper hint must discover B itself.
                if (target === combined) argv.push(join(target, 'rxfnsg.rxbin'))
            }
            const result = run(label + ' ' + basename(target), argv, target)
            assert.equal(normalize(result.stdout), expected, label + ' ' + target)
            assert.equal(result.stderr.length, 0, result.stderr.toString())
            if (stream) assert.deepEqual(fs.readFileSync(join(target, 'classic-stream.bin')), Buffer.from([0x80, 0xe9]))
        }
        if (!stream) {
            const duplicate = join(work, 'duplicate')
            const result = run('duplicate Unicode providers', [tool('rxlink'), '-o', duplicate,
                ...inputs, join(combined, 'rxfnsg.rxbin')], dir, true)
            assert.match(result.stdout.toString() + result.stderr, /Duplicate (providers|exported symbol)/)
            assert(!fs.existsSync(rxbin(duplicate)))
        }
    }
} finally {
    fs.rmSync(work, { recursive: true })
}
console.log(`PASS: Classic Unicode providers (${commands} commands; ${vm} ${mode})`)

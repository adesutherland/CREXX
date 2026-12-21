'use strict'
// LLAMA_MANAGER points to a compiled native manager tree. Tests use isolated
// staged manifests; they neither download models nor require GPU hardware.
const { test, before, after } = require('node:test')
const assert = require('node:assert/strict')
const fs = require('node:fs')
const { join, resolve } = require('node:path')
const { tmpdir } = require('node:os')
const { spawnSync, execFileSync } = require('node:child_process')
const { digest, json, write, temporary } = require('../llama-package.cjs')
const { prepare } = require('../package-llama-installer.cjs')
const { inventory } = require('../release-archive.cjs')
const windows = process.platform === 'win32'
const exe = windows ? 'crexx-llama.exe' : 'crexx-llama'
const tools = process.env.LLAMA_MANAGER && resolve(process.env.LLAMA_MANAGER)
let build, lock
before(() => {
    if (!tools) return
    build = fs.mkdtempSync(join(tmpdir(), 'llama-lock-'))
    const source = join(__dirname, 'llama-file-lock.c')
    lock = join(build, windows ? 'hold.exe' : 'hold')
    if (windows) execFileSync('cl', ['/nologo', source, '/Fe:' + lock], { cwd: build })
    else execFileSync(process.env.CC || 'cc', ['-std=c99', '-Wall', '-Wextra', '-Werror', source, '-o', lock], { cwd: build })
})
after(() => { if (build) fs.rmSync(build, { recursive: true }) })
function scenario(label, check, extra = {}) {
    test(label, { skip: !tools && 'Set LLAMA_MANAGER to the compiled tool tree' }, () => temporary('llama native tests ', temp => {
        // macOS exposes TMPDIR through /var, a system symlink. The native
        // manager deliberately rejects even a symlink in a parent directory.
        const work = fs.realpathSync(temp)
        const root = join(work, 'cREXX with spaces')
        const file = name => join(root, name)
        fs.mkdirSync(file('bin'), { recursive: true })
        fs.writeFileSync(file('bin/core'), 'untouched core')
        const identity = { schema: 1, commit: 'a'.repeat(40), platform: 'windows-x64', toolchain: 'msvc' }
        const base = { ...identity, component: 'core', llama_enabled: false, files: inventory(root) }
        write(file('core-package.json'), base)
        fs.writeFileSync(file('model.gguf'), 'user model')
        const initial = inventory(root)
        function unchanged() {
            for (const [name, hash] of Object.entries(initial)) assert.equal(digest(file(name)), hash, name)
        }
        const stages = {}
        for (const backend of ['vulkan', 'cuda']) {
            const plugin = join(work, 'plugin-' + backend), stage = join(work, 'stage-' + backend)
            for (const [name, bytes] of Object.entries({ 'bin/rxllama.rxplugin': backend,
                'bin/providers/backend.dll': backend + ' engine', ...extra[backend] })) {
                fs.mkdirSync(require('node:path').dirname(join(plugin, name)), { recursive: true })
                fs.writeFileSync(join(plugin, name), bytes)
            }
            write(join(plugin, 'llama-package.json'), { ...identity, component: 'llama.rexx', backend, files: inventory(plugin) })
            prepare(root, plugin, stage)
            fs.cpSync(tools, join(stage, 'tool'), { recursive: true })
            const manifest = join(stage, 'tool/manager.json')
            write(manifest, { ...json(manifest), core_commit: identity.commit })
            stages[backend] = stage
        }
        const manager = file('bin/' + exe)
        const active = file('bin/rxllama.rxplugin')
        function run(action, backend, { fails, hold, activate } = {}) {
            const command = ['status', 'use'].includes(action) ? manager : join(tools, 'bin', exe)
            const args = [command, ...[action, backend].filter(Boolean), '--root', root]
            if (action === 'install') args.push('--stage', stages[backend])
            if (activate) args.push('--activate')
            if (hold) args.unshift(lock, hold, hold === active ? 'read' : 'exclusive')
            const result = spawnSync(args[0], args.slice(1), { encoding: 'utf8', maxBuffer: Infinity })
            if (result.error) throw result.error
            const detail = args.join(' ') + ' ' + result.status + '\n' + result.stdout + result.stderr
            assert(fails ? result.status > 0 && result.status !== 125 : result.status === 0, detail)
            assert.doesNotMatch(result.stdout + result.stderr, /PANIC:/)
            return result.stdout
        }
        check({ root, file, run, active, manager, base, unchanged, stages })
    }))
}
const read = file => fs.readFileSync(file, 'utf8')
scenario('Coexist, switch, reinstall and remove independently', ({ run, active, manager, unchanged }) => {
    run('install', 'vulkan')
    run('install', 'cuda')
    assert.match(run('status'), /Active backend: vulkan/)
    run('use', 'cuda')
    assert.equal(read(active), 'cuda')
    run('use', 'cuda')
    run('install', 'vulkan')
    assert.match(run('status'), /Active backend: cuda/)
    run('remove', 'vulkan')
    assert(fs.statSync(manager).isFile())
    run('remove', 'cuda')
    assert(!fs.existsSync(manager) && !fs.existsSync(active))
    unchanged()
})
scenario('Removing active does not activate another backend', ({ run, unchanged }) => {
    run('install', 'cuda')
    run('install', 'vulkan')
    run('remove', 'cuda')
    assert.match(run('status'), /Active backend: none/)
    run('use', 'vulkan')
    unchanged()
})
scenario('Active reinstall preserves every projected file', ({ run, file, stages, unchanged }) => {
    run('install', 'vulkan')
    run('install', 'vulkan')
    const metadata = json(join(stages.vulkan, 'installer.json'))
    for (const [name, hash] of Object.entries(metadata.plugin_files)) assert.equal(digest(file(name)), hash, name)
    run('remove', 'vulkan')
    unchanged()
}, { vulkan: Object.fromEntries(Array.from({ length: 12 }, (_, i) => ['bin/providers/extra-' + i + '.dll', 'backend dependency'])) })
scenario('Installer activation option', ({ run }) => {
    run('install', 'vulkan')
    run('install', 'cuda', { activate: true })
    assert.match(run('status'), /Active backend: cuda/)
})
scenario('Reject a changed core or payload', ({ run, file, stages, manager }) => {
    fs.writeFileSync(file('bin/core'), 'changed')
    run('install', 'vulkan', { fails: true })
    fs.writeFileSync(file('bin/core'), 'untouched core')
    fs.writeFileSync(join(stages.vulkan, 'payload/bin/rxllama.rxplugin'), 'changed')
    run('install', 'vulkan', { fails: true })
    assert(!fs.existsSync(manager))
})
scenario('Preserve unowned files', ({ run, active }) => {
    fs.writeFileSync(active, 'mine')
    run('install', 'vulkan', { fails: true })
    assert.equal(read(active), 'mine')
})
scenario('Reject unknown backend', ({ run }) => {
    run('install', 'vulkan')
    assert.match(run('use', 'cuda', { fails: true }), /Backend is not installed: cuda/)
    assert.match(run('status'), /Active backend: vulkan/)
})
scenario('Reject tampered store', ({ run, file, active }) => {
    run('install', 'vulkan')
    run('install', 'cuda')
    fs.writeFileSync(file('.llama-backends/cuda/payload/bin/rxllama.rxplugin'), 'changed')
    run('use', 'cuda', { fails: true })
    assert.equal(read(active), 'vulkan')
})
scenario('Restore previous installation after partial publication', ({ run, root, file, active, unchanged }) => {
    run('install', 'vulkan')
    run('install', 'cuda')
    fs.writeFileSync(file('bin/blocked'), 'user-owned')
    assert.match(run('use', 'cuda', { fails: true }), /Previous installation restored\./)
    assert.equal(read(active), 'vulkan')
    assert.equal(read(file('bin/blocked')), 'user-owned')
    assert(!fs.readdirSync(root).some(name => name.startsWith('.llama-transaction-')))
    unchanged()
}, { cuda: { 'bin/blocked/library': 'new' } })
scenario('File in use refuses switch', ({ run, active }) => {
    run('install', 'vulkan')
    run('install', 'cuda')
    assert.match(run('use', 'cuda', { fails: true, hold: active }), /in use or not writable/)
    assert.equal(read(active), 'vulkan')
})
scenario('Refuse concurrent mutation', ({ run, file }) => {
    const hold = file('.llama-operation.lock')
    fs.writeFileSync(hold, '')
    assert.match(run('install', 'vulkan', { fails: true, hold }), /Another plugin operation/)
})
scenario('Refuse interrupted transaction', ({ run, file, active }) => {
    fs.mkdirSync(file('.llama-transaction-interrupted'))
    run('install', 'vulkan', { fails: true })
    assert(!fs.existsSync(active))
})
scenario('Refuse unknown management schema', ({ run, file, active }) => {
    run('install', 'vulkan')
    const path = file('.llama-installer/manager.json')
    write(path, { ...json(path), schema: 2 })
    run('install', 'cuda', { fails: true })
    assert.equal(read(active), 'vulkan')
})
scenario('Removal protects upgraded core ownership', ({ run, file, base, active }) => {
    run('install', 'vulkan')
    base.files['bin/rxllama.rxplugin'] = digest(active)
    write(file('core-package.json'), base)
    run('remove', 'vulkan', { fails: true })
    assert(fs.statSync(active).isFile())
})

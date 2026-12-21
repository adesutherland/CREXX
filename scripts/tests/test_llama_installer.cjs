'use strict'
// Run the macOS installer scripts against a private staging root and user
// files. No real model, downloaded engine or system installation is used.
const test = require('node:test')
const assert = require('node:assert/strict')
const { spawnSync } = require('node:child_process')
const fs = require('node:fs')
const { join, dirname } = require('node:path')
const { digest, write, temporary } = require('../llama-package.cjs')
const { inventory } = require('../release-archive.cjs')
const { prepare } = require('../package-llama-installer.cjs')
function scenario(name, check) {
    test(name, { skip: process.platform !== 'darwin' && 'Requires macOS installer scripts' }, () => {
        temporary('llama installer tests ', root => {
            const core = join(root, 'cREXX with spaces'), plugin = join(root, 'plugin'), stage = join(root, 'stage')
            const file = name => join(core, name)
            const identity = { schema: 1, commit: 'a'.repeat(40), platform: 'macos-arm64', toolchain: 'clang' }
            for (const [path, bytes] of [[file('bin/core'), 'core'], [join(plugin, 'bin/plugin'), 'plugin'],
                [join(plugin, 'bin/providers/backend'), 'backend']]) {
                fs.mkdirSync(dirname(path), { recursive: true })
                fs.writeFileSync(path, bytes)
            }
            const base = { ...identity, component: 'core', llama_enabled: false, files: inventory(core) }
            const addon = { ...identity, component: 'llama.rexx', backend: 'metal', files: inventory(plugin) }
            write(file('core-package.json'), base)
            write(join(plugin, 'llama-package.json'), addon)
            prepare(core, plugin, stage)
            fs.copyFileSync(join(__dirname, '../../packaging/llama/manage.sh'), join(stage, 'manage.sh'))
            const before = inventory(core)
            const unchanged = () => {
                for (const [name, hash] of Object.entries(before)) assert.equal(digest(file(name)), hash)
            }
            function run(action, fails = false, env = {}, discover = false) {
                const helper = join(action === 'remove' ? file('.llama-installer') : stage, 'manage.sh')
                const result = spawnSync('/bin/sh', [helper, action, ...discover ? [] : [core]],
                    { env: { ...process.env, ...env }, encoding: 'utf8', maxBuffer: Infinity })
                if (result.error) throw result.error
                assert(fails ? result.status > 0 : result.status === 0, result.stdout + result.stderr)
                return result.stderr
            }
            check({ root, core, plugin, stage, file, run, addon, base, unchanged })
        })
    })
}
const read = path => fs.readFileSync(path, 'utf8')
scenario('Reinstall and remove preserve core and models', ({ file, run, unchanged }) => {
    fs.writeFileSync(file('my-model.gguf'), 'user data')
    run('check')
    run('install')
    run('install')
    assert.equal(read(file('bin/plugin')), 'plugin')
    run('remove')
    assert(!fs.existsSync(file('bin/plugin')))
    assert.equal(read(file('my-model.gguf')), 'user data')
    unchanged()
})
for (const [name, alter] of [
    ['altered core', ({ file }) => fs.writeFileSync(file('bin/core'), 'changed')],
    ['missing core', ({ file }) => fs.unlinkSync(file('core-package.json'))],
    ['changed payload', ({ stage }) => fs.writeFileSync(join(stage, 'payload/bin/plugin'), 'changed')],
    ['overlapping installers', ({ file }) => fs.mkdirSync(file('.llama-install-lock'))]
]) scenario('Reject ' + name + ' before copying', fixture => {
    alter(fixture)
    fixture.run('install', true)
    assert(!fs.existsSync(fixture.file('bin/plugin')))
})
scenario('Preserve unowned file', ({ run, file }) => {
    fs.writeFileSync(file('bin/plugin'), 'mine')
    run('install', true)
    assert.equal(read(file('bin/plugin')), 'mine')
})
scenario('Refuse to remove a modified plugin', ({ run, file, unchanged }) => {
    run('install')
    fs.writeFileSync(file('bin/plugin'), 'changed')
    run('remove', true)
    assert.equal(read(file('bin/plugin')), 'changed')
    unchanged()
})
scenario('Reject mismatched identity at packaging', ({ root, core, plugin, addon }) => {
    write(join(plugin, 'llama-package.json'), { ...addon, commit: 'b'.repeat(40) })
    assert.throws(() => prepare(core, plugin, join(root, 'other')), /identity mismatch/)
})
scenario('Reject ownership overlap at packaging', ({ root, core, plugin, file, addon, base }) => {
    fs.copyFileSync(file('bin/core'), join(plugin, 'bin/core'))
    addon.files['bin/core'] = base.files['bin/core']
    write(join(plugin, 'llama-package.json'), addon)
    assert.throws(() => prepare(core, plugin, join(root, 'other')), /overlaps/)
})
scenario('Reject mixed signing modes via the CLI', ({ root, core, plugin }) => {
    const target = join(root, 'bad.pkg')
    const result = spawnSync(process.execPath, [join(__dirname, '../package-llama-installer.cjs'),
        '--core', core, '--plugin', plugin, '--output', target, '--unsigned-qa', '--sign-identity', 'test'],
    { encoding: 'utf8' })
    assert(result.status > 0 && /exactly one/.test(result.stderr))
    assert(!fs.existsSync(target))
})
scenario('Restore previous plugin on partial copy failure', ({ root, run, file, unchanged }) => {
    run('install')
    const mock = join(root, 'mock')
    fs.mkdirSync(mock)
    fs.writeFileSync(join(mock, 'cp'), '#!/bin/sh\ncase "$*" in *payload/bin/providers/backend*) exit 1;; esac\nexec /bin/cp "$@"\n',
        { mode: 0o755 })
    run('install', true, { PATH: mock + ':' + process.env.PATH })
    assert.equal(read(file('bin/plugin')), 'plugin')
    assert.equal(read(file('bin/providers/backend')), 'backend')
    run('remove')
    unchanged()
})
scenario('Reject destination symlink', ({ root, run, file }) => {
    const elsewhere = join(root, 'elsewhere')
    fs.mkdirSync(elsewhere)
    fs.symlinkSync(elsewhere, file('bin/providers'))
    run('install', true)
    assert.deepEqual(fs.readdirSync(elsewhere), [])
})
scenario('Discover one root and reject ambiguous locations', ({ core, root, run }) => {
    const env = { CREXX_HOME: core, REXX_HOME: core }
    run('check', false, env, true)
    env.REXX_HOME = join(root, 'other core')
    fs.cpSync(core, env.REXX_HOME, { recursive: true })
    assert.match(run('check', true, env, true), /No unique/)
})

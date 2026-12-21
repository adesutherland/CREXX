'use strict'
// Build the native Rexx manager against the retained core and matching SDK.
const fs = require('node:fs')
const path = require('node:path')
const { join } = path
const assert = require('node:assert/strict')
const { spawnSync } = require('node:child_process')
const { inventory } = require('./release-archive.cjs')
const { args, temporary, verifyManifest, copy, write, run } = require('./llama-package.cjs')
const root = path.resolve(__dirname, '..')
const windows = process.platform === 'win32', ext = windows ? '.exe' : ''
const options = args(['core', 'output'])
const core = path.resolve(options.core), output = path.resolve(options.output)
assert(!fs.existsSync(output), 'Output must be a new directory')
const manifest = verifyManifest(core, 'core-package.json')
assert(/^[a-f0-9]{40}$/.test(manifest.commit))

temporary('crexx-llama-native-', work => {
    const bin = join(work, 'core/bin'), providers = join(bin, 'providers')
    fs.cpSync(join(core, 'bin'), bin, { recursive: true, verbatimSymlinks: true })
    for (const dir of ['platform', 'rxpa']) fs.mkdirSync(join(work, 'sdk', dir), { recursive: true })
    for (const name of ['rxpa/crexxpa.h', 'platform/rxinteger.h'])
        fs.writeFileSync(join(work, 'sdk', name), run('git', ['show', manifest.commit + ':' + name], { cwd: root, stdio: 'pipe' }))
    const include = join(work, 'sdk/rxpa')
    fs.writeFileSync(join(include, 'crexx_version.h'), '#define rxpa_version "llama-manager-1"\n')
    fs.mkdirSync(providers, { recursive: true })
    for (const name of fs.readdirSync(providers)) if (name.startsWith('rxfs')) fs.unlinkSync(join(providers, name))
    fs.rmSync(join(bin, 'rxfs.rxplugin'), { force: true })
    const source = join(root, 'lib/plugins/fs/rxfs.c')
    const plugin = join(providers, 'rxfs.rxplugin')
    const archive = windows ? '.lib' : '.a'
    const library = join(providers, 'rxfs' + archive)
    const compile = (tool, opts) => run(tool, opts, { cwd: work })
    if (windows) {
        const flags = ['/nologo', '/O2', '/MD', '/I' + include, '/DPLUGIN_ID=rxfs']
        compile('cl', [...flags, '/LD', '/DBUILD_DLL', source, '/Fe:' + plugin])
        compile('cl', [...flags, '/c', source, '/Fo:io.obj'])
        compile('lib', ['/nologo', '/OUT:' + library, 'io.obj'])
    } else {
        const cc = process.env.CC || 'cc'
        const flags = ['-O2', '-fPIC', '-I' + include, '-DPLUGIN_ID=rxfs']
        compile(cc, [...flags, '-shared', '-DBUILD_DLL', source, '-o', plugin])
        compile(cc, [...flags, '-c', source, '-o', 'io.o'])
        compile('ar', ['rcs', library, 'io.o'])
    }
    copy(library, join(providers, 'rxfs_static' + archive))
    copy(plugin, join(bin, 'rxfs.rxplugin'))
    const build = (src, name) => {
        const program = join(work, name + '.crexx')
        copy(join(root, src), program)
        run(join(bin, 'crexx' + ext), [program, '--native', '--noexec', '--nocolor', '-i', providers],
            { cwd: work, env: { ...process.env, CREXX_HOME: join(work, 'core') } })
        return join(work, name + ext)
    }
    const manager = build('packaging/llama/native/crexx-llama.crexx', 'crexx_llama')
    compile(manager, ['--help'])
    const rejected = spawnSync(manager, ['invalid-command'], { cwd: work, encoding: 'utf8' })
    assert(rejected.status === 1 && rejected.stdout.includes('Unknown command: invalid-command') &&
        rejected.stdout.includes('no backend change is committed'), 'Native manager did not handle an invalid command')
    compile(build('lib/plugins/fs/rxfs_test.crexx', 'fs_contract'), ['native-manager'])
    copy(manager, join(output, 'bin/crexx-llama' + ext))
    for (const name of ['packaging/llama/native/crexx-llama.crexx', 'lib/plugins/fs/rxfs.c', 'lib/plugins/fs/rxfs_ops.h'])
        copy(join(root, name), join(output, 'share/llama-management', path.basename(name)))
    const files = inventory(output)
    const bootstrap_files = {}
    if (windows) for (const [name, hash] of Object.entries(manifest.files)) {
        if (!/^bin\/(?:vcruntime|msvcp|vccorlib|concrt)[^/]*\.dll$/i.test(name)) continue
        copy(join(core, name), join(output, name))
        bootstrap_files[name] = hash
    }
    write(join(output, 'manager.json'), { schema: 1, core_commit: manifest.commit, files, bootstrap_files })
    console.log('Built cREXX native manager:', output)
})

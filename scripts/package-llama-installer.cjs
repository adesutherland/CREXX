'use strict'
// Wrap post-signing artifacts. Installation uses native tools only.
const fs = require('node:fs')
const { join, resolve } = require('node:path')
const assert = require('node:assert/strict')
const { args, verifyManifest, checkedFile, digest, files, copy, write, run, temporary } = require('./llama-package.cjs')
const resources = join(__dirname, '../packaging/llama')

function prepare(core, plugin, work) {
    const base = verifyManifest(core, 'core-package.json')
    const addon = verifyManifest(plugin, 'llama-package.json')
    assert(base.component === 'core' && base.llama_enabled === false, 'Expected a llama-free core')
    assert.equal(addon.component, 'llama.rexx')
    for (const key of ['commit', 'platform', 'toolchain'])
        assert(addon[key] && addon[key] === base[key], 'Core/plugin identity mismatch: ' + key)
    const { platform, backend, commit, toolchain } = addon
    assert(['windows-x64-vulkan', 'windows-x64-cuda', 'macos-arm64-metal', 'macos-x86_64-cpu'].includes(platform + '-' + backend))
    const core_files = { ...base.files, 'core-package.json': digest(join(core, 'core-package.json')) }
    const plugin_files = { ...addon.files, 'llama-package.json': digest(join(plugin, 'llama-package.json')) }
    const owned = new Set(Object.keys(core_files).map(n => n.toLowerCase()))
    const declared = Object.keys(plugin_files).sort()
    assert(!declared.some(name => owned.has(name.toLowerCase())), 'Plugin overlaps a core file')
    assert.deepEqual(files(plugin), declared, 'Unlisted files in plugin payload')
    assert(!declared.some(name => /\.gguf$/i.test(name)), 'Model weights in plugin')
    for (const name of declared) copy(join(plugin, name), join(work, 'payload', name))
    const result = { schema: 1, commit, platform, toolchain, backend, core_files, plugin_files }
    write(join(work, 'installer.json'), result)
    for (const [kind, entries] of [['core', core_files], ['plugin', plugin_files]])
        fs.writeFileSync(join(work, kind + '.sha256'), Object.keys(entries).sort().map(name => entries[name] + '  ' + name + '\n').join(''))
    fs.writeFileSync(join(work, 'backend'), backend + '\n')
    return result
}

function signatures(root, windows) {
    for (const name of files(root)) {
        const file = join(root, name)
        if (fs.lstatSync(file).isSymbolicLink()) continue
        const fd = fs.openSync(file, 'r'), bytes = Buffer.alloc(4)
        try { fs.readSync(fd, bytes) } finally { fs.closeSync(fd) }
        if (windows && bytes.toString('ascii', 0, 2) === 'MZ') run('osslsigncode', ['verify', '-in', file])
        if (!windows && ['cffaedfe','cefaedfe','feedfacf','feedface','cafebabe','bebafeca'].includes(bytes.toString('hex')))
            run('codesign', ['--verify', '--strict', '-R', '=anchor apple generic', file])
    }
}

function stageManager(manager, meta, work) {
    assert(manager, 'Windows requires --manager')
    const manifest = verifyManifest(manager, 'manager.json')
    assert(manifest.schema === 1 && manifest.core_commit === meta.commit, 'Manager/core identity mismatch')
    assert(manifest.files['bin/crexx-llama.exe'], 'Windows native cREXX manager is missing')
    const bootstrap = manifest.bootstrap_files || {}
    for (const [name, expected] of Object.entries(bootstrap)) {
        assert(!manifest.files[name] && meta.core_files[name] === expected, 'Manager bootstrap does not match core: ' + name)
        checkedFile(manager, name, expected)
    }
    assert.deepEqual(files(manager), [...Object.keys(manifest.files), ...Object.keys(bootstrap), 'manager.json'].sort())
    fs.cpSync(manager, join(work, 'tool'), { recursive: true, dereference: true })
}

function installer(options) {
    const { core, plugin, version = '1.0.0', manager, keychain, makensis = 'makensis',
        'sign-identity': identity, 'sign-helper': helper, 'unsigned-qa': unsigned, 'prepare-only': prepareOnly } = options
    const output = resolve(options.output)
    assert(/^[A-Za-z0-9.+~-]+$/.test(version), 'Invalid package version')
    const choices = [identity, helper, unsigned].filter(Boolean).length
    assert(choices === 1 || (prepareOnly && !choices), 'Choose exactly one of --unsigned-qa, --sign-identity or --sign-helper')
    temporary('crexx-llama-installer-', work => {
        const meta = prepare(core, plugin, work)
        const windows = meta.platform.startsWith('windows-')
        if (windows) stageManager(manager, meta, work)
        else copy(join(resources, 'manage.sh'), join(work, 'manage.sh'))
        if (prepareOnly) {
            assert(!fs.existsSync(output))
            fs.cpSync(work, output, { recursive: true })
            return
        }
        if (!unsigned) {
            assert(windows ? helper : identity, 'Signing method does not match target')
            for (const root of windows ? [core, plugin, manager] : [core, plugin]) signatures(root, windows)
        }
        fs.mkdirSync(require('node:path').dirname(output), { recursive: true })
        if (windows) {
            const flags = ['V2', 'DLLAMA_STAGE=' + work, 'DLLAMA_OUT=' + output,
                'DLLAMA_BACKEND=' + meta.backend, 'DLLAMA_VERSION=' + version]
            if (helper) flags.push('DCREXX_SIGN_HELPER=' + resolve(helper), 'DCREXX_SIGNED_PLUGIN_DIR=' + join(work, 'signed-nsis-plugins'))
            run(makensis, [...flags.map(flag => (process.platform === 'win32' ? '/' : '-') + flag), join(resources, 'llama.nsi')])
            if (helper) run(resolve(helper), [output])
        } else {
            for (const name of ['preinstall', 'postinstall']) {
                copy(join(resources, name), join(work, name))
                fs.chmodSync(join(work, name), 0o755)
            }
            const options = ['--nopayload', '--scripts', work, '--identifier', 'org.crexx.llama.' + meta.platform + '.' + meta.backend,
                '--version', version, '--install-location', '/']
            if (identity) {
                options.push('--sign', identity, '--timestamp')
                if (keychain) options.push('--keychain', keychain)
            }
            run('pkgbuild', [...options, output])
        }
        console.log('Packaged optional plugin installer:', output)
    })
}

if (require.main === module) installer(args(['core','plugin','output'],
    ['version','manager','makensis','sign-identity','sign-helper','keychain'], ['unsigned-qa','prepare-only']))
module.exports = { prepare, signatures, installer }

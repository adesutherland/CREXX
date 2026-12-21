'use strict'
// Prepare a complete signed Windows set locally. Validate every package and
// bootstrap identity before the first call to the signing helper.
const fs = require('node:fs')
const assert = require('node:assert/strict')
const { join, parse, basename, resolve } = require('node:path')
const { parseArgs } = require('node:util')
const { temporary, run, verifyManifest, digest, json, write, copy } = require('./llama-package.cjs')
const { update } = require('./refresh-package-manifests.cjs')
const { archive, extract } = require('./release-archive.cjs')
const { installer } = require('./package-llama-installer.cjs')

function unpack(source, destination, manifest) {
    extract(source, destination)
    const roots = fs.readdirSync(destination).map(dir => join(destination, dir))
        .filter(dir => fs.existsSync(join(dir, manifest)))
    assert.equal(roots.length, 1, 'Expected one ' + manifest + ' in ' + source)
    return { root: roots[0], data: verifyManifest(roots[0], manifest), source }
}
function validatePair(core, addon) {
    assert(core.component === 'core' && core.llama_enabled === false, 'Expected llama-free core')
    assert(addon.component === 'llama.rexx' && ['vulkan', 'cuda'].includes(addon.backend), 'Expected Windows Vulkan/CUDA plugin')
    for (const key of ['commit', 'platform', 'toolchain']) {
        assert(core[key] && core[key] === addon[key], 'Core/plugin identity mismatch: ' + key)
    }
    assert(core.platform === 'windows-x64' && core.toolchain === 'msvc', 'Expected Windows MSVC delivery')
    const files = new Set(Object.keys(core.files).map(name => name.toLowerCase()))
    assert(!Object.keys(addon.files).some(name => files.has(name.toLowerCase())), 'Plugin overlaps a core file')
}
function sign(root) {
    run('bash', ['-c', 'set -euo pipefail; source "$1"; sign_windows_payload "$2" "$3" "$4" "$5"',
        'sign-windows-package', join(__dirname, 'windows-signing-common.sh'), root,
        process.env.PROVIDER || join(__dirname, 'provider.macos.cfg'),
        process.env.CERTUM_ALIAS || '7DDC0FE9C4D43C9D1D900B39548410F1', process.env.TSA_URL || 'http://time.certum.pl'])
}
function signPackages({ core, plugin, manager, output }) {
    assert(core && plugin?.length && manager && output, 'Expected --core --plugin --manager --output')
    assert(!fs.existsSync(output), 'Output must be a new directory')
    temporary('crexx-signed-delivery-', work => {
        const base = unpack(core, join(work, 'core'), 'core-package.json')
        const plugins = plugin.map((file, i) => unpack(file, join(work, 'plugin-' + i), 'llama-package.json'))
        for (const addon of plugins) validatePair(base.data, addon.data)
        assert.equal(new Set(plugins.map(item => item.data.backend)).size, plugins.length, 'Duplicate plugin backend')
        const managerData = verifyManifest(manager, 'manager.json')
        update(manager, true)
        assert.equal(managerData.core_commit, base.data.commit, 'Manager/core identity mismatch')
        for (const [name, expected] of Object.entries(managerData.bootstrap_files || {})) {
            assert.equal(base.data.files[name], expected, 'Manager bootstrap differs from core: ' + name)
        }
        fs.mkdirSync(output, { recursive: true })
        const staged = join(work, 'manager')
        fs.cpSync(manager, staged, { recursive: true })
        sign(base.root)
        // Timestamped signatures can differ. Reuse the core-owned signed bytes.
        for (const name of Object.keys(managerData.bootstrap_files || {})) copy(join(base.root, name), join(staged, name))
        update(staged)
        sign(staged)
        for (const addon of plugins) sign(addon.root)
        const outputs = []
        for (const item of [base, ...plugins]) {
            const target = join(output, parse(item.source).name + '-signed.zip')
            archive(item.root, target)
            outputs.push(target)
        }
        const setup = join(output, parse(outputs[0]).name + '-setup.exe')
        run('bash', [join(__dirname, 'package-latest-windows-installer.sh'), '--zip', outputs[0],
            '--sign', '--no-upload', '--output', setup])
        outputs.push(setup)
        const version = fs.readFileSync(join(base.root, 'VERSION'), 'utf8').trim().replace(/^crexx-/, '')
        for (const addon of plugins) {
            const target = join(output, parse(addon.source).name + '-signed-setup.exe')
            installer({ core: base.root, plugin: addon.root, manager: staged, version, output: target,
                'sign-helper': join(__dirname, 'sign-windows-file.sh') })
            outputs.push(target)
        }
        write(join(output, 'signed-delivery.json'), {
            commit: base.data.commit, platform: base.data.platform,
            inputs: Object.fromEntries([core, ...plugin].map(file => [resolve(file), digest(file)])),
            manager_input: managerData, manager_signed: json(join(staged, 'manager.json')),
            files: Object.fromEntries(outputs.map(file => [basename(file), digest(file)]))
        })
    })
    console.log('Signed archives/installers prepared and verified locally; nothing published.')
}
if (require.main === module) signPackages(parseArgs({ options: {
    core: { type: 'string' }, plugin: { type: 'string', multiple: true },
    manager: { type: 'string' }, output: { type: 'string' }
} }).values)
module.exports = { unpack, validatePair, signPackages }

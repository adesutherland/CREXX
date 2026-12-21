'use strict'
const assert = require('node:assert/strict')
const fs = require('node:fs')
const { join, resolve, dirname, basename } = require('node:path')
const { archive, extract, inventory } = require('./release-archive.cjs')
const { args, copy, lines, verifyManifest, verifyProvider, checkedFile, digest, files, local, write, run } =
    require('./llama-package.cjs')

function verifyCore(base, commit, platform, toolchain) {
    const manifest = verifyManifest(base, 'core-package.json')
    for (const [key, expected] of Object.entries({ component: 'core', commit, platform, toolchain, llama_enabled: false }))
        assert.equal(manifest[key], expected, 'Core identity mismatch: ' + key)
    return manifest
}
function addFile(source, name, plugin, base) {
    const destination = join(plugin, local(name))
    if (fs.existsSync(join(base, name))) {
        assert.equal(digest(join(base, name)), digest(source), 'Plugin would replace a qualified core file: ' + name)
    } else if (fs.lstatSync(source).isSymbolicLink()) {
        const target = local(fs.readlinkSync(source))
        fs.mkdirSync(dirname(destination), { recursive: true })
        fs.symlinkSync(target, destination)
    } else copy(source, destination)
}
function verifyMSVC(build, base) {
    const runtimes = lines(join(build, 'lib/plugins/llama/tests/release-smoke-msvc-runtime-files.txt'))
    assert(runtimes.length, 'MSVC runtime inventory is empty')
    for (const runtime of runtimes) {
        const qualified = join(base, 'bin', basename(runtime))
        assert(fs.existsSync(qualified) && digest(qualified) === digest(runtime),
            'MSVC runtime differs from qualified core: ' + basename(runtime))
        console.log('SHARED_RUNTIME:', basename(runtime), digest(runtime))
    }
}
function packagePlugin(options) {
    const { commit, platform, toolchain, backend, 'core-archive': input } = options
    const output = resolve(options.output), build = resolve(options.build)
    assert(['cpu', 'cuda', 'metal', 'vulkan'].includes(backend))
    assert(['stage-only', 'finalize-only', 'check-msvc-runtime-only'].filter(k => options[k]).length < 2)
    const name = 'CREXX-' + local(platform)
    if (!options['finalize-only']) extract(input, join(output, 'base'))
    const base = join(output, 'base', name)
    const checked = verifyCore(base, commit, platform, toolchain)
    const windows = platform.startsWith('windows-')
    const helper = 'bin/crexx-provider-package' + (windows ? '.exe' : '')
    assert(checked.files[helper], 'Core package is missing its provider helper: ' + helper)
    if (options['check-msvc-runtime-only']) {
        assert.equal(toolchain, 'msvc')
        return verifyMSVC(build, base)
    }
    const plugin = join(output, 'plugin-stage', name)
    if (!options['finalize-only']) {
        assert(!fs.existsSync(plugin))
        const providers = join(build, 'bin/providers')
        verifyProvider(providers, backend)
        for (const item of files(providers)) addFile(join(providers, item), 'bin/providers/' + item, plugin, base)
        addFile(join(build, 'bin/rxllama.rxplugin'), 'bin/rxllama.rxplugin', plugin, base)
        if (windows) {
            const bootstrap = lines(join(build, 'lib/plugins/llama/tests/release-smoke-bootstrap-files.txt'))
            assert(bootstrap.length, 'Empty Windows bootstrap inventory')
            for (const item of bootstrap) {
                assert.equal(basename(item), item)
                addFile(join(build, 'bin', item), 'bin/' + item, plugin, base)
            }
        }
        run('cmake', ['--install', build, '--prefix', plugin, '--component', 'llama-docs'])
    }
    if (options['stage-only']) return console.log('PLUGIN_PAYLOAD:', plugin)
    verifyProvider(join(plugin, 'bin/providers'), backend)
    for (const item of files(plugin)) {
        assert(!fs.existsSync(join(base, item)), 'Plugin stage overlaps a core file: ' + item)
        assert(!/\.gguf$/i.test(item), 'Model leaked into plugin archive')
    }
    const identity = { schema: 1, component: 'llama.rexx', commit, platform, toolchain, backend,
        core_archive: basename(input), core_archive_sha256: digest(input), core_binaries_rebuilt: false }
    const members = inventory(plugin, 'llama-package.json')
    write(join(plugin, 'llama-package.json'), { ...identity, files: members })
    const zip = join(output, 'assets', ['llama.rexx-user-test', commit, platform, backend].join('-') + '.zip')
    archive(plugin, zip)
    const combined = join(output, 'combined')
    extract(input, combined)
    extract(zip, combined)
    const prefix = join(combined, name)
    verifyCore(prefix, commit, platform, toolchain)
    for (const [key, hash] of Object.entries(members)) checkedFile(prefix, key, hash)
    fs.mkdirSync(join(output, 'qa'))
    write(join(output, 'qa/archive.json'), { name: basename(zip), bytes: fs.statSync(zip).size, sha256: digest(zip), ...identity })
    console.log('PACKAGED:', zip, '\nCONSUMER_PAYLOAD:', prefix)
}
if (require.main === module) packagePlugin(args(['core-archive', 'build', 'output', 'commit', 'platform', 'toolchain', 'backend'],
    [], ['stage-only', 'finalize-only', 'check-msvc-runtime-only']))
module.exports = { packagePlugin, verifyCore, addFile, verifyMSVC }

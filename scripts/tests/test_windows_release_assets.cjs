'use strict'
// In-memory GitHub release. Mutate the source generation or uploads at each
// operation boundary to exercise incomplete and stale signing runs.
const test = require('node:test')
const assert = require('node:assert/strict')
const { spawnSync } = require('node:child_process')
const { join, basename, resolve } = require('node:path')
const fs = require('node:fs')
const { assets, sha256 } = require('../windows-release-assets.cjs')
const { temporary, write, json, digest } = require('../llama-package.cjs')
const { update } = require('../refresh-package-manifests.cjs')
const { validatePair } = require('../sign-windows-packages.cjs')
const scripts = resolve(__dirname, '..')
const core = 'CREXX-dev-snapshot-windows-x64'
const plugin = 'llama.rexx-dev-snapshot-windows-x64-vulkan'
function scenario(name, check) {
    test(name, () => temporary('windows-signing-control-', root => {
        const source = { id: 1, name: core + '.zip', size: 123, digest: 'sha256:' + '1'.repeat(64), updated_at: 'today' }
        const info = { id: 10, assets: [{ ...source }] }
        const state = { repo: 'owner/repo', tag: 'dev-snapshot', commit: 'a'.repeat(40), release_id: info.id, asset: { ...source } }
        const hooks = { commit: state.commit, calls: [], afterPatch() {}, afterUpload() {} }
        let id = 100
        const api = assets({
            api(path, ...args) {
                hooks.calls.push([path, args])
                if (path.endsWith('/git/ref/tags/dev-snapshot')) return { object: { type: 'commit', sha: hooks.commit } }
                if (path.endsWith('/releases/tags/dev-snapshot')) return structuredClone(info)
                const target = Number(path.split('/').at(-1))
                if (args[1] === 'DELETE') info.assets = info.assets.filter(item => item.id !== target)
                else if (args[1] === 'PATCH') {
                    info.assets.find(item => item.id === target).name = args[3].slice('name='.length)
                    hooks.afterPatch()
                } else assert.fail('Unexpected API operation: ' + args)
            },
            gh(...args) {
                assert.deepEqual(args.slice(0, 3), ['release', 'upload', 'dev-snapshot'])
                const file = args[3]
                info.assets.push({ id: id++, name: basename(file), digest: sha256(file) })
                hooks.afterUpload()
            }
        })
        function dependency() {
            const item = { ...source, id: 2, name: plugin + '.zip' }
            info.assets.push(item)
            state.dependencies = [{ ...state, asset: { ...item } }]
            return item
        }
        function output(name = core + '-signed-setup.exe') {
            const file = join(root, name)
            fs.writeFileSync(file, 'signed output fixture')
            return file
        }
        check({ root, source, info, state, hooks, api, output, dependency })
    }))
}
scenario('Windows capture and payload commit', ({ root, source, api, state }) => {
    assert.deepEqual(api.capture(state.repo, state.tag, source.name), state)
    const build = join(root, 'BUILDINFO')
    fs.writeFileSync(build, 'commit=' + state.commit + '\r\n')
    api.verifyPayload(state, root)
    fs.writeFileSync(build, 'commit=old\n')
    assert.throws(() => api.verifyPayload(state, root), /BUILDINFO/)
})
scenario('Plugin identity uses manifest without BUILDINFO', ({ root, state, api }) => {
    const path = join(root, 'llama-package.json')
    write(path, { commit: state.commit, platform: 'windows-x64' })
    api.verifyPayload(state, root)
    write(path, { commit: 'b'.repeat(40), platform: 'windows-x64' })
    assert.throws(() => api.verifyPayload(state, root), /Package identity/)
})
scenario('A replacement under the same name fails', ({ info, state, api }) => {
    info.assets[0].id = 2
    assert.throws(() => api.verify(state), /changed/)
})
scenario('Unsigned ZIP and setup survive signed publication', ({ source, info, state, api, output }) => {
    const unsigned = { id: 2, name: core + '-unsigned-setup.exe' }
    info.assets.push(unsigned)
    const paths = [output(), output(core + '-signed.zip')]
    api.publish(state, paths)
    assert.deepEqual(info.assets.map(item => item.name), [source.name, unsigned.name, ...paths.map(file => basename(file))])
    assert.deepEqual(info.assets[0], source)
})
scenario('A tag move during upload removes only owned uploads', ({ info, source, state, api, hooks, output }) => {
    const old = { id: 3, name: basename(output()) }
    info.assets.push(old)
    hooks.afterUpload = () => { hooks.commit = 'b'.repeat(40) }
    assert.throws(() => api.publish(state, [output()]), /changed/)
    assert.deepEqual(info.assets, [source, old])
})
scenario('An upload with lost response is cleaned by unique name', ({ hooks, api, output, state, info, source }) => {
    hooks.afterUpload = () => { throw Error('lost upload response') }
    assert.throws(() => api.publish(state, [output()]), /lost upload response/)
    assert.deepEqual(info.assets, [source])
})
scenario('Cleanup leaves a newer asset under the same name', ({ hooks, api, output, state, info, source }) => {
    const newer = { id: 999, name: basename(output()), digest: 'newer' }
    hooks.afterPatch = () => { hooks.commit = 'b'.repeat(40); info.assets = [source, newer] }
    assert.throws(() => api.publish(state, [output()]), /changed/)
    assert.deepEqual(info.assets, [source, newer])
})
scenario('A corrupt upload is removed', ({ hooks, api, output, state, info, source }) => {
    hooks.afterUpload = () => { info.assets.at(-1).digest = 'wrong' }
    assert.throws(() => api.publish(state, [output()]), /digest mismatch/)
    assert.deepEqual(info.assets, [source])
})
for (const name of ['core', 'plugin']) {
    scenario('Reject overwriting ' + name + ' source before API access', ({ state, api, output, source, hooks, dependency }) => {
        const sourceName = name === 'core' ? source.name : dependency().name
        assert.throws(() => api.publish(state, [output(sourceName)]), /source ZIP/)
        assert.deepEqual(hooks.calls, [])
    })
}
scenario('Four outputs pin both inputs', ({ state, api, info, dependency, output }) => {
    dependency()
    const paths = [core, plugin].flatMap(name => [output(name + '-signed.zip'), output(name + '-signed-setup.exe')])
    api.publish(state, paths)
    assert.equal(info.assets.length, 6)
    for (const path of paths) assert(info.assets.some(item => item.name === basename(path)))
})
scenario('Replacing a plugin during upload aborts all outputs', ({ hooks, state, api, info, dependency, output }) => {
    const item = dependency()
    hooks.afterUpload = () => { item.id = 999 }
    assert.throws(() => api.publish(state, [output()]), /changed/)
    assert.equal(info.assets.length, 2)
    assert.equal(info.assets[1].id, 999)
})
scenario('Mixed commits fail', ({ state, api, dependency }) => {
    dependency()
    state.dependencies[0].commit = 'b'.repeat(40)
    assert.throws(() => api.verify(state), /same snapshot/)
})
scenario('Validate the complete manager bootstrap before refreshing hashes', ({ root, output }) => {
    const file = output('rxvm.exe')
    const manifest = join(root, 'manager.json')
    write(manifest, { files: {}, bootstrap_files: { 'rxvm.exe': digest(file) } })
    update(root, true)
    fs.writeFileSync(file, 'signed bytes')
    assert.throws(() => update(root, true), /changed/)
    update(root)
    assert.equal(json(manifest).bootstrap_files['rxvm.exe'], digest(file))
    const base = { commit: 'a', platform: 'windows-x64', toolchain: 'msvc', component: 'core',
        llama_enabled: false, files: { 'bin/rxvm.exe': 'core' } }
    const addon = { ...base, component: 'llama.rexx', backend: 'vulkan', files: {} }
    validatePair(base, addon)
    assert.throws(() => validatePair(base, { ...addon, toolchain: 'mingw' }), /identity/)
    assert.throws(() => validatePair(base, { ...addon, files: { 'bin/RXVM.exe': 'plugin' } }), /overlaps/)
})
scenario('Sign PE providers and propagate signing failures', ({ root, output }) => {
    for (const name of ['rxc.exe', 'library.dll', 'plugin.rxplugin', 'README.md']) output(name)
    const harness = `
set -euo pipefail
source "$1/windows-signing-common.sh"
file() { case "$2" in *.exe|*.dll|*.rxplugin) echo 'PE32+ executable';; *) echo text;; esac; }
osslsigncode() { test -e "$3.verified"; }
jsign() {
    local target="\${@: -1}"
    test "\${FAIL_SIGN:-0}" != 1 || return 9
    touch "$target.verified"
}
sign_windows_payload "$2" provider alias timestamp
`
    const run = fail => spawnSync('bash', ['-c', harness, 'bash', scripts, root],
        { env: { ...process.env, FAIL_SIGN: fail }, encoding: 'utf8' })
    const result = run('0')
    assert.equal(result.status, 0, result.stderr)
    assert(fs.existsSync(join(root, 'plugin.rxplugin.verified')))
    assert(!fs.existsSync(join(root, 'README.md.verified')))
    for (const name of ['rxc.exe', 'library.dll', 'plugin.rxplugin']) fs.unlinkSync(join(root, name + '.verified'))
    assert.equal(run('1').status, 9)
})
scenario('Sign the selected VM once and refresh only declared hashes', ({ root }) => {
    const payload = join(root, 'payload')
    fs.mkdirSync(join(payload, 'bin'), { recursive: true })
    const files = {}
    for (const name of ['bin/rxvm.exe', 'bin/rxbvm.exe']) {
        fs.writeFileSync(join(payload, name), 'MZ original')
        files[name] = digest(join(payload, name))
    }
    const manifest = join(payload, 'core-package.json')
    write(manifest, { commit: 'pin', files })
    const harness = [
        'set -euo pipefail',
        'source "$1/windows-signing-common.sh"',
        'file() { case "$2" in *.exe) echo PE32;; *) echo JSON;; esac; }',
        'osslsigncode() { grep -q SIGNED "$3"; }',
        'jsign() { local last; for last; do :; done; printf "SIGNED %s" "$last" >> "$last"; }',
        'sign_windows_payload "$2" unused unused unused'
    ].join('\n')
    const result = spawnSync('bash', ['-c', harness, 'sign-control', scripts, payload], { encoding: 'utf8' })
    assert.equal(result.status, 0, result.stdout + result.stderr)
    const current = json(manifest)
    assert.equal(current.commit, 'pin')
    assert.deepEqual(Object.keys(current.files), Object.keys(files))
    assert.notEqual(current.files['bin/rxvm.exe'], files['bin/rxvm.exe'])
    assert.equal(current.files['bin/rxvm.exe'], current.files['bin/rxbvm.exe'])
    update(payload, true)
    const original = fs.readFileSync(manifest)
    fs.unlinkSync(join(payload, 'bin/rxbvm.exe'))
    assert.throws(() => update(payload), /Missing\/nonlocal/)
    assert.deepEqual(fs.readFileSync(manifest), original)
})
scenario('Manifest refresh cannot escape its root or bless a missing bootstrap DLL', ({ root }) => {
    for (const name of ['../escape', 'bin/missing.dll']) {
        write(join(root, 'manager.json'), { files: {}, bootstrap_files: { [name]: 'x' } })
        assert.throws(() => update(root), /Unsafe package path|Missing\/nonlocal/)
    }
})

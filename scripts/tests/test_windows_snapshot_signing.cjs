'use strict'
const test = require('node:test')
const assert = require('node:assert/strict')
const fs = require('node:fs')
const { basename, join } = require('node:path')
const { temporary, write, digest } = require('../llama-package.cjs')
const { captureInputs, managerArtifact, downloadManager, signSnapshot } = require('../sign-windows-snapshot.cjs')

const repo = 'owner/repo', tag = 'dev-snapshot', commit = 'a'.repeat(40)
const core = 'CREXX-dev-snapshot-windows-x64.zip', plugin = 'llama.rexx-dev-snapshot-windows-x64-vulkan.zip'
const input = name => ({ repo, tag, commit, release_id: 10, asset: { name } })
const state = { ...input(core), dependencies: [input(plugin)] }
const item = { id: 1, name: 'llama-manager-' + commit + '-windows-x64', expired: false,
    workflow_run: { id: 7, head_sha: commit }, digest: 'sha256:' + '2'.repeat(64) }
test('Pin unsigned core and plugin, excluding signed derivatives', () => {
    let verified = 0
    const api = {
        release: () => ({ assets: [core, plugin, plugin.replace('.zip', '-signed.zip')].map(name => ({ name })) }),
        capture: (_repo, _tag, name) => input(name),
        verify(value) { assert.deepEqual(value, state); ++verified }
    }
    assert.deepEqual(captureInputs(api, repo, tag), state)
    assert.equal(verified, 1)
})
test('No plugin fails closed', () => {
    const api = { release: () => ({ assets: [{ name: core }] }) }
    assert.throws(() => captureInputs(api, repo, tag), /no Windows llama/)
})
test('Only retained managers from a successful matching Build with a digest qualify', () => {
    const run = { head_sha: commit, status: 'completed', conclusion: 'success', path: '.github/workflows/build.yml',
        repository: { full_name: repo }, head_repository: { full_name: repo } }
    const lookup = (changes = {}, artifact = {}) => managerArtifact({
        api: path => path.includes('/artifacts?') ? [{ artifacts: [{ ...item, ...artifact }] }] : { ...run, ...changes }
    }, repo, commit)
    assert.deepEqual(lookup(), item)
    for (const change of [{ conclusion: 'failure' }, { head_sha: 'b'.repeat(40) },
        { path: '.github/workflows/unrelated.yml' }, { head_repository: { full_name: 'fork/repo' } }]) {
        assert.throws(() => lookup(change), /No retained manager/)
    }
    assert.throws(() => lookup({}, { expired: true }), /No retained manager/)
    assert.throws(() => lookup({}, { digest: null }), /SHA-256/)
})
test('Reject corrupt manager before extraction', () => temporary('manager-signing-', work => {
    const client = { download: (_resource, file) => fs.writeFileSync(file, 'broken') }
    assert.throws(() => downloadManager(client, repo, item, work), /SHA-256/)
    assert(!fs.existsSync(join(work, 'manager')))
}))
test('Publish only the complete signed and hash-verified set', () => temporary('signed-snapshot-', work => {
    const expected = [core, plugin].flatMap(name => ['-signed.zip', '-signed-setup.exe'].map(ext => name.slice(0, -4) + ext))
    let published = 0
    const api = {
        download() {}, verifyPayload() {}, verify() {},
        publish(_state, paths) {
            assert.deepEqual(paths.map(file => basename(file)).sort(), [...expected].sort())
            ++published
        }
    }
    let corrupt = false
    const tools = {
        unpack: () => ({ root: work }),
        signPackages(options) {
            assert.equal(options.core, join(work, core))
            assert.deepEqual(options.plugin, [join(work, plugin)])
            fs.mkdirSync(options.output, { recursive: true })
            const files = {}
            for (const name of expected) {
                const file = join(options.output, name)
                fs.writeFileSync(file, 'signed fixture')
                files[name] = corrupt ? 'wrong' : digest(file)
            }
            write(join(options.output, 'signed-delivery.json'), { commit, files })
        }
    }
    const sign = () => signSnapshot(api, state, item, work, tools, () => join(work, 'manager'))
    sign()
    assert.equal(published, 1)
    corrupt = true
    assert.throws(sign, /hash mismatch/)
    corrupt = false
    expected.pop()
    assert.throws(sign, /Incomplete/)
    assert.equal(published, 1)
}))

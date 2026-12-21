'use strict'
// Pin a release and its source ZIPs. Upload derived assets under unique names
// and recheck the release, tag and all source identities before replacement.
const assert = require('node:assert/strict')
const fs = require('node:fs')
const { basename, join, parse } = require('node:path')
const { randomUUID } = require('node:crypto')
const { parseArgs } = require('node:util')
const { digest, run, json, write, temporary } = require('./llama-package.cjs')

const sha256 = file => 'sha256:' + digest(file)
const github = {
    gh(...argv) {
        return run('gh', argv, { stdio: ['ignore', 'pipe', 'inherit'], encoding: 'utf8', maxBuffer: Infinity })
    },
    api(...argv) {
        const result = this.gh('api', ...argv)
        return result.trim() ? JSON.parse(result) : null
    },
    download(resource, file) {
        const fd = fs.openSync(file, 'w')
        try {
            run('gh', ['api', resource, '-H', 'Accept: application/octet-stream'], { stdio: ['ignore', fd, 'inherit'] })
        } finally { fs.closeSync(fd) }
    }
}
function asset(info, name) {
    const matches = info.assets.filter(item => item.name === name)
    assert.equal(matches.length, 1, 'Expected exactly one release asset: ' + name)
    return matches[0]
}
function verifyPayload(state, directory) {
    const manifests = ['core-package.json', 'llama-package.json'].filter(name => fs.existsSync(join(directory, name)))
    if (manifests.length) {
        assert.equal(manifests.length, 1, 'Expected a separate core or plugin payload')
        const meta = json(join(directory, manifests[0]))
        assert(meta.commit === state.commit && meta.platform === 'windows-x64', 'Package identity does not match release tag')
        if (manifests[0] === 'llama-package.json') return
    }
    const rows = fs.readFileSync(join(directory, 'BUILDINFO'), 'utf8').split(/\r?\n/).filter(s => s.startsWith('commit='))
    assert.deepEqual(rows, ['commit=' + state.commit], 'ZIP BUILDINFO does not match release tag')
}
function assets(client = github) {
    const release = (repo, tag) => client.api(`repos/${repo}/releases/tags/${tag}`)
    function tagCommit(repo, tag) {
        let { object } = client.api(`repos/${repo}/git/ref/tags/${tag}`)
        for (let i = 0; i < 10; ++i) {
            if (object.type === 'commit') return object.sha
            if (object.type !== 'tag') break
            object = client.api(`repos/${repo}/git/tags/${object.sha}`).object
        }
        throw Error('Release tag does not resolve to a commit')
    }
    function capture(repo, tag, name) {
        const info = release(repo, tag)
        const item = asset(info, name)
        assert(/^sha256:[a-f0-9]{64}$/.test(item.digest), 'The source ZIP has no GitHub SHA-256 digest')
        const state = { repo, tag, commit: tagCommit(repo, tag), release_id: info.id,
            asset: Object.fromEntries(['id', 'name', 'size', 'digest', 'updated_at'].map(key => [key, item[key]])) }
        verify(state)
        return state
    }
    function verify(state) {
        const info = release(state.repo, state.tag)
        const current = asset(info, state.asset.name)
        assert(info.id === state.release_id && Object.keys(state.asset).every(key => current[key] === state.asset[key])
            && tagCommit(state.repo, state.tag) === state.commit, 'Release changed during packaging/signing')
        for (const dependency of state.dependencies || []) {
            assert(['repo', 'tag', 'commit', 'release_id'].every(key => dependency[key] === state[key]),
                'Release inputs do not identify the same snapshot')
            verify(dependency)
        }
        return info
    }
    function download(state, file) {
        verify(state)
        client.download(`repos/${state.repo}/releases/assets/${state.asset.id}`, file)
        assert.equal(sha256(file), state.asset.digest, 'Downloaded source ZIP does not match GitHub SHA-256')
    }
    function publish(state, paths) {
        const { repo, tag } = state
        const sources = [state, ...state.dependencies || []].map(s => s.asset.name)
        const names = paths.map(file => basename(file))
        assert(paths.length && new Set(names).size === paths.length, 'Empty or duplicate output asset names')
        assert(names.every(name => !sources.includes(name)), 'Derived assets must not overwrite the source ZIP')
        const expected = paths.map(sha256)
        const prefix = `repos/${repo}/releases/assets/`
        const owned = [], staged = new Set()
        const nonce = randomUUID()
        let success = false
        try {
            verify(state)
            temporary('crexx-sign-upload-', work => {
                for (const [i, file] of paths.entries()) {
                    const { name, ext } = parse(file)
                    const unique = `${name}-sign-${nonce}.tmp${ext}`
                    const target = join(work, unique)
                    fs.copyFileSync(file, target)
                    staged.add(unique)
                    client.gh('release', 'upload', tag, target, '-R', repo)
                    const item = asset(release(repo, tag), unique)
                    owned.push(item.id)
                    assert.equal(item.digest, expected[i], 'Uploaded digest mismatch: ' + names[i])
                }
                verify(state)
                for (const [i, id] of owned.entries()) {
                    for (const previous of verify(state).assets) {
                        if (previous.name === names[i]) client.api(prefix + previous.id, '--method', 'DELETE')
                    }
                    client.api(prefix + id, '--method', 'PATCH', '-f', 'name=' + names[i])
                }
                const info = verify(state)
                for (const [i, id] of owned.entries()) {
                    const current = asset(info, names[i])
                    assert(current.id === id && current.digest === expected[i], 'Published asset verification failed: ' + names[i])
                }
                success = true
            })
        } finally {
            // A lost response can leave an upload without a recorded id.
            // Do not delete another run's asset even if it now has the final name.
            if (!success) for (const item of release(repo, tag).assets) {
                if (owned.includes(item.id) || staged.has(item.name)) client.api(prefix + item.id, '--method', 'DELETE')
            }
        }
    }
    return { release, capture, verify, download, publish, verifyPayload }
}
if (require.main === module) {
    const options = Object.fromEntries(['state', 'repo', 'tag', 'asset'].map(key => [key, { type: 'string' }]))
    const { values, positionals: [command, ...paths] } = parseArgs({ options, allowPositionals: true })
    const api = assets()
    assert(values.state, 'Expected --state')
    if (command === 'capture') {
        assert(values.repo && values.tag && values.asset && !paths.length)
        write(values.state, api.capture(values.repo, values.tag, values.asset))
    } else {
        const state = json(values.state)
        if (command === 'verify' && !paths.length) api.verify(state)
        else if (command === 'payload' && paths.length === 1) verifyPayload(state, paths[0])
        else if (command === 'download' && paths.length === 1) api.download(state, paths[0])
        else if (command === 'publish' && paths.length) api.publish(state, paths)
        else throw Error('Expected capture, verify, download, payload or publish with the required arguments')
    }
}
module.exports = { assets, github, sha256, verifyPayload }

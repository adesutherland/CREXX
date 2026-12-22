'use strict';
// Development publication owns one serialized release. Keep old assets by ID
// until the new names, bytes, tag and notes have all been read back.
const fs = require('node:fs')
const path = require('node:path')
const { execFileSync } = require('node:child_process')
const { randomUUID } = require('node:crypto')
const assert = require('node:assert/strict')
const { digest } = require('./release-archive.cjs')

const tag = 'dev-snapshot'
const journal = 'crexx-snapshot-transaction.json'
const staged = 'crexx-snapshot-stage-'
const backup = 'crexx-snapshot-old-'
const owned = /^(CREXX|llama\.rexx)-dev-snapshot-|^CREXX-sdk-[a-f0-9]{40}-/
// Retain historical SDKs named by commit, concurrent signing uploads and any
// unrecognized attachment. Only these optional/legacy names can go stale.
function superseded(name) {
    return /^CREXX-dev-snapshot-((language-reference|programming-guide|vm-specification|library-reference)\.pdf|docs\.json)$/.test(name)
        || /^CREXX-dev-snapshot-windows-x64-(signed\.zip|(signed-)?setup\.exe)$/.test(name)
        || /^(CREXX|llama\.rexx)-dev-snapshot-(linux|windows)-x64-cuda\.zip$/.test(name)
        || /^llama\.rexx-dev-snapshot-windows-x64-(vulkan|cuda)-signed(\.zip|-setup\.exe)$/.test(name)
        || /^CREXX-dev-snapshot-macos-(arm64|x86_64)\.pkg$/.test(name)
        || /^llama\.rexx-dev-snapshot-macos-(arm64-metal|x86_64-cpu)\.pkg$/.test(name)
        || (owned.test(name) && /-\d+\.tmp\.(zip|deb|pkg|exe|json|pdf)$/.test(name))
}
const gh = (...args) => execFileSync('gh', args, { encoding: 'utf8', maxBuffer: 32 * 1024 * 1024 })
function api(endpoint, method, data) {
    const output = execFileSync('gh', ['api', endpoint, ...(method ? ['-X', method] : []),
        ...(data ? ['--input', '-'] : [])], { input: data && JSON.stringify(data), encoding: 'utf8' })
    return output && JSON.parse(output)
}

function codeql(repo, sha, branch, request = api, pause = () => Atomics.wait(new Int32Array(new SharedArrayBuffer(4)), 0, 0, 15000)) {
    assert(['master', 'develop'].includes(branch))
    const actions = 'repos/' + repo + '/actions'
    const endpoint = actions + '/workflows/codeql-analysis.yml/runs?event=push&head_sha=' + sha + '&branch=' + branch
    for (;;) {
        const runs = request(endpoint).workflow_runs.filter(run =>
            run.head_sha === sha && run.head_branch === branch && run.event === 'push' &&
            run.head_repository?.full_name === repo)
        const run = runs.sort((a, b) => b.run_number - a.run_number)[0]
        assert(run, 'Missing CodeQL push analysis for ' + branch + ' at ' + sha)
        console.log('CodeQL', run.html_url, run.status, run.conclusion)
        if (run.status !== 'completed') {
            pause()
            continue
        }
        assert.equal(run.conclusion, 'success', 'CodeQL failed for ' + sha)
        const jobs = request(actions + '/runs/' + run.id + '/attempts/' + run.run_attempt + '/jobs').jobs
        assert(jobs.some(job => job.head_sha === sha && job.conclusion === 'success' &&
            job.steps.some(step => step.name === 'Perform CodeQL Analysis' && step.conclusion === 'success')),
            'CodeQL ended without successful analysis for this revision')
        return run.id
    }
}

function github(repo, revision) {
    const base = 'repos/' + repo
    const refs = base + '/git'
    const releases = base + '/releases'
    const assets = releases + '/assets/'
    const all = endpoint => JSON.parse(gh('api', '--paginate', '--slurp', endpoint)).flat()
    const snapshot = () => all(releases + '?per_page=100').find(item => item.tag_name === tag)
    let release = snapshot()
    if (!release) {
        release = api(releases, 'POST', { tag_name: tag, name: tag, draft: true, prerelease: true,
            target_commitish: revision })
    }
    const id = release.id
    const url = releases + '/' + id
    return {
        head: () => api(refs + '/ref/heads/develop').object.sha,
        read() {
            const data = api(url)
            assert.equal(data.tag_name, tag)
            assert.equal(data.id, id)
            const ref = api(refs + '/matching-refs/tags/' + tag).find(item => item.ref === 'refs/tags/' + tag)
            if (ref) assert.equal(ref.object.type, 'commit', 'Expected a lightweight snapshot tag')
            else assert(data.draft, 'Published snapshot tag missing')
            return { commit: ref?.object.sha || null, assets: all(url + '/assets?per_page=100'),
                metadata: { name: data.name, body: data.body, prerelease: data.prerelease, draft: data.draft } }
        },
        journal: id => JSON.parse(gh('api', assets + id, '-H', 'Accept: application/octet-stream')),
        upload(paths) { gh('release', 'upload', tag, '-R', repo, ...paths) },
        rename: (id, name) => api(assets + id, 'PATCH', { name }),
        remove: id => api(assets + id, 'DELETE'),
        metadata: data => api(url, 'PATCH', { ...data, make_latest: 'false' }),
        tag(from, to) {
            if (from === to) return
            assert.equal(this.read().commit, from, 'Snapshot tag changed during publication')
            if (!from) api(refs + '/refs', 'POST', { ref: 'refs/tags/' + tag, sha: to })
            else if (!to) api(refs + '/refs/tags/' + tag, 'DELETE')
            else api(refs + '/refs/tags/' + tag, 'PATCH', { sha: to, force: true })
        }
    }
}

function asset(items, name) {
    const matches = items.filter(item => item.name === name)
    assert.equal(matches.length, 1, 'Missing or duplicate release asset ' + name)
    return matches[0]
}
function sameBytes(actual, expected) {
    return actual && actual.digest === expected.digest && actual.size === expected.size && actual.state === 'uploaded'
}
function verifyFiles(state, expected) {
    for (const file of expected) {
        const actual = asset(state.assets, file.name)
        assert(actual.id === file.id && sameBytes(actual, file), 'Snapshot asset mismatch: ' + file.name)
    }
}

function recover(remote) {
    // A journal is uploaded only after all new bytes are verified. Until
    // then, interruption leaves only unique, unreferenced staging names.
    const state = remote.read()
    const pending = state.assets.find(item => item.name === journal)
    if (pending && pending.state !== 'uploaded') {
        // An interrupted first upload can leave a zero-byte starter. The
        // publisher never begins renaming until it has read back the journal.
        assert(!state.assets.some(item => item.name.startsWith(backup)), 'Missing published journal with live backups')
        remote.remove(pending.id)
    } else if (pending) {
        const { previous, next } = remote.journal(pending.id)
        assert([previous.commit, next.commit].includes(state.commit), 'Snapshot changed outside the publisher')
        // A retry can deliberately publish the same SHA and notes. Identity
        // of *every* staged asset in its final slot disambiguates that case.
        const committed = state.commit === next.commit && state.metadata.body === next.metadata.body &&
            state.metadata.name === next.metadata.name && state.metadata.prerelease && !state.metadata.draft &&
            next.assets.every(file => state.assets.some(item =>
                item.name === file.name && item.id === file.id && sameBytes(item, file)))
        if (committed) {
            verifyFiles(state, next.assets)
            for (const file of previous.assets) {
                const old = state.assets.find(item => item.id === file.id)
                if (!old) continue
                assert.equal(old.name, backup + file.id)
                remote.remove(file.id)
            }
        } else {
            // IDs are stable across renames. Never delete an unrelated
            // upload, even after an ambiguous network failure.
            for (const file of next.assets) {
                const current = state.assets.find(item => item.id === file.id)
                if (!current) continue
                assert(current.name === file.name || current.name === file.stage)
                remote.remove(file.id)
            }
            for (const file of previous.assets) {
                const old = state.assets.find(item => item.id === file.id)
                assert(old && (old.name === file.name || old.name === backup + file.id))
                if (old.name !== file.name) remote.rename(file.id, file.name)
            }
            remote.metadata(previous.metadata)
            remote.tag(state.commit, previous.commit)
            const restored = remote.read()
            assert.deepEqual(restored.metadata, previous.metadata)
            assert.equal(restored.commit, previous.commit)
            verifyFiles(restored, previous.assets)
        }
        remote.remove(pending.id)
    }
    for (const item of remote.read().assets) {
        if (item.name.startsWith(staged)) remote.remove(item.id)
    }
}

function publish(remote, revision, metadata, directory) {
    recover(remote)
    const previous = remote.read()
    const files = fs.readdirSync(directory).sort()
    assert(files.length > 0 && files.every(file => owned.test(file)))
    const work = fs.mkdtempSync(path.join(path.dirname(path.resolve(directory)), 'crexx-snapshot-'))
    const prefix = staged + randomUUID() + '-'
    try {
        assert.equal(remote.head(), revision, 'Develop moved before staging')
        previous.assets = previous.assets.filter(file => files.includes(file.name) || superseded(file.name))
            .map(({ id, name, size, digest }) => ({ id, name, size, digest }))
        const next = { commit: revision, metadata, assets: files.map(name => {
            const source = path.join(directory, name)
            const size = fs.statSync(source).size
            assert(size > 0, 'Empty snapshot asset ' + name)
            const stage = prefix + name
            fs.linkSync(source, path.join(work, stage))
            return { name, size, stage, digest: 'sha256:' + digest(source) }
        }) }
        remote.upload(next.assets.map(file => path.join(work, file.stage)))
        const uploaded = remote.read()
        assert.equal(uploaded.commit, previous.commit)
        verifyFiles(uploaded, previous.assets)
        for (const file of next.assets) {
            const actual = asset(uploaded.assets, file.stage)
            assert(sameBytes(actual, file), 'Staged bytes differ: ' + file.name)
            file.id = actual.id
        }
        const marker = path.join(work, journal)
        fs.writeFileSync(marker, JSON.stringify({ previous, next }))
        remote.upload([marker])
        const record = asset(remote.read().assets, journal)
        assert.equal(record.digest, 'sha256:' + digest(marker))
        assert.equal(remote.head(), revision, 'Develop moved during staging')
        for (const file of previous.assets) remote.rename(file.id, backup + file.id)
        for (const file of next.assets) remote.rename(file.id, file.name)
        verifyFiles(remote.read(), next.assets)
        assert.equal(remote.head(), revision, 'Develop moved during replacement')
        remote.tag(previous.commit, revision)
        remote.metadata(metadata)
        const final = remote.read()
        assert.equal(final.commit, revision)
        assert.deepEqual(final.metadata, metadata)
        verifyFiles(final, next.assets)
        recover(remote)
        console.log('Verified snapshot', revision, files.length, 'assets')
        return previous.commit
    } catch (error) {
        // If the API remains unavailable, the next run resumes recovery.
        try { recover(remote) } catch (recovery) { throw new AggregateError([error, recovery], 'Snapshot recovery pending') }
        throw error
    } finally {
        fs.rmSync(work, { recursive: true })
    }
}

if (require.main === module) {
    const { GITHUB_REPOSITORY: repo, GITHUB_SHA: sha, SNAPSHOT_NAME: name } = process.env
    const [command, arg, notes] = process.argv.slice(2)
    assert(repo && /^[a-f0-9]{40}$/.test(sha))
    if (command === 'check') codeql(repo, sha, arg)
    else {
        assert.equal(command, 'publish')
        assert.equal(process.env.GITHUB_REF, 'refs/heads/develop')
        assert.equal(process.env.GITHUB_EVENT_NAME, 'push')
        const body = fs.readFileSync(notes, 'utf8').trimEnd()
        assert(name && body.includes(sha))
        codeql(repo, sha, 'develop')
        const previous = publish(github(repo, sha), sha, { name, body, prerelease: true, draft: false }, arg)
        if (process.env.GITHUB_OUTPUT && /^[a-f0-9]{40}$/.test(previous)) {
            fs.appendFileSync(process.env.GITHUB_OUTPUT, 'previous=' + previous + '\n')
            console.log('CREXX_QA_ROLLBACK_V1 ' + previous)
        }
    }
}
module.exports = { codeql, publish, recover }

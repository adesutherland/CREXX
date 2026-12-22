'use strict'
const test = require('node:test')
const assert = require('node:assert/strict')
const fs = require('node:fs')
const path = require('node:path')
const { codeql, publish, recover } = require('../publish-snapshot.cjs')
const { temporary, digest } = require('../llama-package.cjs')
const sha = 'a'.repeat(40), previous = 'b'.repeat(40), repo = 'owner/CREXX'
const metadata = {name: 'Build', body: 'Commit ' + sha, prerelease: true, draft: false}
const name = 'CREXX-dev-snapshot-linux-x64.zip'
const files = [name, 'llama.rexx-dev-snapshot-linux-x64-vulkan.zip', 'CREXX-sdk-' + sha + '-windows-x64.zip']
const run = {head_sha: sha, head_branch: 'develop', event: 'push', head_repository: {full_name: repo},
    id: 14, run_number: 6, run_attempt: 2, status: 'completed', conclusion: 'success'}
const job = {head_sha: sha, conclusion: 'success', steps: [{name: 'Perform CodeQL Analysis', conclusion: 'success'}]}

test('CodeQL waits for the matching push and checks its latest attempt', () => {
    let pending = true
    const request = endpoint => {
        if (endpoint.endsWith('/14/attempts/2/jobs')) return {jobs: [job]}
        assert(endpoint.includes('workflows/codeql-analysis.yml/runs?event=push&head_sha=' + sha + '&branch=develop'))
        return {workflow_runs: [pending ? {...run, status: 'in_progress', conclusion: null} : run]}
    }
    assert.equal(codeql(repo, sha, 'develop', request, () => { pending = false }), 14)
    assert.equal(pending, false)
    for (const change of [{head_sha: previous}, {event: 'workflow_dispatch'}, {head_branch: 'master'},
        {head_repository: {full_name:'fork/CREXX'}}, {conclusion: 'cancelled'}, {conclusion: 'failure'}])
        assert.throws(() => codeql(repo, sha, 'develop', () => ({workflow_runs: [{...run, ...change}]})))
    for (const jobs of [[], [{...job, steps: []}], [{...job, conclusion: 'skipped'}], [{...job, head_sha: previous}]])
        assert.throws(() => codeql(repo, sha, 'develop', url => url.endsWith('/jobs') ? {jobs} : {workflow_runs: [run]}))
    assert.throws(() => codeql(repo, sha, 'develop', () => ({workflow_runs: [run, {...run, run_number: 7, conclusion: 'failure'}]})))
})

function mock(extra = []) {
    const old = { id: 1, name, state: 'uploaded', digest: 'sha256:old', size: 3 }
    const state = {commit: previous, metadata: {...metadata, body:'previous'}, assets: [
        old, {...old, id:2, name:'CREXX-dev-snapshot-language-reference.pdf'}, {...old, id:3, name:'user-file'},
        ...extra.map((item, index) => ({...old, id:100 + index, ...item}))]}
    const journals = new Map()
    let id = 4
    return {
        head: () => sha, read: () => structuredClone(state), journal: key => journals.get(key),
        upload(paths) {
            for (const file of paths) {
                const item = { id: id++, name: path.basename(file), size:fs.statSync(file).size,
                    digest:'sha256:' + digest(file), state:'uploaded' }
                if (item.name.endsWith('.json')) journals.set(item.id, JSON.parse(fs.readFileSync(file)))
                state.assets.push(item)
            }
        },
        rename(id, name) {
            assert(!state.assets.some(item => item.name === name))
            state.assets.find(item => item.id === id).name = name
        },
        remove(id) { state.assets = state.assets.filter(item => item.id !== id) },
        tag(from, to) { assert.equal(state.commit, from); state.commit = to },
        metadata(value) { state.metadata = value }
    }
}
function scenario(run, extra) {
    temporary('snapshot-', dir => {
        for (const file of files) fs.writeFileSync(path.join(dir, file), 'new bytes ' + file)
        const host = mock(extra)
        run(host, () => publish(host, sha, metadata, dir))
    })
}
test('successful publication verifies all bytes and preserves unrelated files', () => scenario((host, start) => {
    assert.equal(start(), previous)
    assert.deepEqual(host.read().assets.map(item => item.name).sort(), [...files,'user-file'].sort())
    assert.deepEqual(host.read().metadata, metadata)
    assert.equal(host.read().commit, sha)
}))
test('partial same-commit publication restores the previous IDs and notes', () => scenario((host, start) => {
    start()
    const before = host.read()
    const original = host.rename
    let interrupted = false
    host.rename = (id, to) => {
        original(id, to)
        if (!interrupted && to === name) {
            interrupted = true
            throw Error('interrupted same-SHA publication')
        }
    }
    assert.throws(start, /interrupted same-SHA/)
    assert.deepEqual(host.read(), before)
}))
test('recover a starter journal, retire stale installers and retain historical or unrelated assets', () => {
    const retained = ['CREXX-sdk-' + previous + '-windows-x64.zip', 'CREXX-dev-snapshot-custom.txt',
        'CREXX-dev-snapshot-windows-x64-sign-abc.tmp.zip']
    scenario((host, start) => {
        start()
        assert.deepEqual(host.read().assets.map(item => item.name).sort(), [...files, ...retained, 'user-file'].sort())
    }, [...retained.map(name => ({name})), {name:'crexx-snapshot-transaction.json', state:'starter', size:0},
        {name:'CREXX-dev-snapshot-windows-x64-signed-setup.exe'},
        {name:'llama.rexx-dev-snapshot-windows-x64-vulkan-signed.zip'},
        {name:'CREXX-dev-snapshot-windows-x64-357.tmp.zip'}])
})
for (const failure of ['upload', 'digest', 'moved', 'rename', 'tag', 'offline', 'cleanup']) {
    test('snapshot interruption during ' + failure, () => scenario((host, start) => {
        const before = host.read()
        const original = { ...host }
        if (failure === 'upload') host.upload = paths => { original.upload(paths.slice(0,1)); throw Error('aborted upload') }
        if (failure === 'digest') host.read = () => {
            const result = original.read()
            for (const item of result.assets) if (item.name.startsWith('crexx-snapshot-stage-')) item.digest = 'wrong'
            return result
        }
        if (failure === 'moved') {
            let n = 0
            host.head = () => ++n === 3 ? previous : sha
        }
        if (['rename', 'offline'].includes(failure)) host.rename = (id, to) => {
            original.rename(id, to)
            if (id > 3 && to === name) {
                if (failure === 'offline') host.read = () => { throw Error('offline') }
                throw Error('interrupted')
            }
        }
        if (failure === 'tag') host.tag = (from, to) => {
            original.tag(from, to)
            if (to === sha) throw Error('lost reply')
        }
        if (failure === 'cleanup') host.remove = id => { original.remove(id); throw Error('lost reply') }
        assert.throws(start)
        Object.assign(host, original)
        recover(host)
        if (failure === 'cleanup') {
            assert.equal(host.read().commit, sha)
            assert.deepEqual(host.read().assets.map(item => item.name).sort(), [...files,'user-file'].sort())
        } else assert.deepEqual(host.read(), before)
    }))
}
test('portable jobs accept skipped optional ancestors and require each direct producer', () => {
    const flow = fs.readFileSync(path.join(__dirname, '../../.github/workflows/build.yml'), 'utf8')
    const publishers = ['publish-linux','publish-mac-arm','publish-mac-intel','publish-msvc','publish-mingw']
    for (const [name, producers] of [
        ['portable-proof', ['version', 'core-linux', ...publishers]],
        ['portable-save', ['core-linux', 'portable-proof']]
    ]) {
        const job = flow.split('\n  ' + name + ':\n')[1].split(/\n  [\w-]+:\n/)[0]
        const needs = job.match(/^    needs: \[(.+)\]$/m)[1].split(/,\s*/)
        assert.deepEqual(needs.sort(), [...producers].sort(), name)
        // A plain branch condition inherits success() across skipped GEN-01 jobs.
        // Match the complete conjunction so no failed direct job is admitted.
        const guard = job.match(/^    if: (.*(?:\n      .*)*)/m)[1].replace(/^>-\s*/, '')
        const terms = guard.trim().split(/\s*&&\s*/)
        assert.deepEqual(terms.sort(), ['!cancelled()', "github.event_name == 'push'",
            "github.ref == 'refs/heads/develop'",
            ...producers.map(id => "needs." + id + ".result == 'success'")].sort(), name)
    }
})
test('a push cannot substitute cached bytecode when donor identity is missing', () => {
    const flow = fs.readFileSync(path.join(__dirname, '../../.github/workflows/qa-portable.yml'), 'utf8')
    const preflight = flow.split('      - uses: actions/checkout')[0]
    assert.match(preflight, /if: github.event_name == 'push'/)
    assert.match(flow, /qa-portable-restore\s+if: github.event_name == 'workflow_dispatch' && inputs.digest == ''/)
    const script = preflight.split('run: |')[1]
    const run = (digest, parser) => require('node:child_process').spawnSync('bash', ['-c', script],
        {env: {...process.env, DIGEST: digest, CREXX_QA_DSL_REVISION: parser}}).status
    const digest = 'a'.repeat(64), parser = 'b'.repeat(40)
    assert.equal(run(digest, parser), 0)
    assert.equal(run('', parser), 1)
    assert.equal(run(digest, ''), 1)
    assert.equal(run(parser, digest), 1)
})
test('workflow retains the five publishers and exact-commit gates', () => {
    const flow = fs.readFileSync(path.join(__dirname, '../../.github/workflows/build.yml'), 'utf8')
    const [release, snapshot] = flow.split('\n  release:\n')[1].split('\n  dev-snapshot:\n')
    for (const gate of ['llama','optimizer-parity','portable-proof','publish-linux','publish-mac-arm','publish-mac-intel','publish-msvc','publish-mingw']) {
        assert(snapshot.includes('      - ' + gate + '\n'))
        assert(snapshot.includes('needs.' + gate + ".result == 'success'"))
    }
    assert.match(snapshot, /cancel-in-progress: false/)
    assert.match(release, /publish-snapshot\.cjs check master/)
    assert.match(snapshot, /publish-snapshot\.cjs check develop/)
    assert.doesNotMatch(snapshot, /--force|--clobber/)
})

'use strict'
// Derive a complete signed delivery from one successful Build and one
// immutable set of unsigned sources. Unsigned downloads remain available.
const fs = require('node:fs')
const assert = require('node:assert/strict')
const { join, resolve, parse, basename } = require('node:path')
const { tmpdir } = require('node:os')
const { parseArgs } = require('node:util')
const { json, write, run, digest } = require('./llama-package.cjs')
const { assets, github, sha256 } = require('./windows-release-assets.cjs')
const { extract } = require('./release-archive.cjs')
const paired = require('./sign-windows-packages.cjs')

function captureInputs(api, repo, tag, selected) {
    const info = api.release(repo, tag)
    const core = `CREXX-${tag}-windows-x64.zip`
    const allowed = ['vulkan', 'cuda'].map(backend => `llama.rexx-${tag}-windows-x64-${backend}.zip`)
    let plugins = info.assets.map(item => item.name).filter(name => allowed.includes(name)).sort()
    if (selected && selected !== core) {
        assert(plugins.includes(selected), 'Select an unsigned Windows core or llama ZIP from this snapshot')
        plugins = [selected]
    }
    assert(plugins.length, 'Snapshot has no Windows llama plugin ZIP')
    const state = api.capture(repo, tag, core)
    state.dependencies = plugins.map(name => api.capture(repo, tag, name))
    api.verify(state)
    return state
}
function managerArtifact(client, repo, commit) {
    const name = `llama-manager-${commit}-windows-x64`
    const pages = client.api(`repos/${repo}/actions/artifacts?name=${name}&per_page=100`, '--paginate', '--slurp')
    for (const item of pages.flatMap(page => page.artifacts).sort((a, b) => b.id - a.id)) {
        if (item.name !== name || item.expired || item.workflow_run?.head_sha !== commit) continue
        const build = client.api(`repos/${repo}/actions/runs/${item.workflow_run.id}`)
        if (build.head_sha === commit && build.status === 'completed' && build.conclusion === 'success' &&
            build.path === '.github/workflows/build.yml' && build.repository?.full_name === repo &&
            build.head_repository?.full_name === repo) {
            assert(/^sha256:[0-9a-f]{64}$/.test(item.digest), 'Manager artifact has no GitHub SHA-256 digest')
            return item
        }
    }
    throw Error('No retained manager from a successful matching Build: ' + name)
}
function downloadManager(client, repo, item, work) {
    const archive = join(work, 'manager.zip')
    client.download(`repos/${repo}/actions/artifacts/${item.id}/zip`, archive)
    assert.equal(sha256(archive), item.digest, 'Manager download does not match GitHub SHA-256')
    const destination = join(work, 'manager')
    extract(archive, destination)
    return destination
}
function signSnapshot(api, state, item, work, tools = paired, download = downloadManager) {
    const archives = [state, ...state.dependencies].map((source, i) => {
        assert.equal(basename(source.asset.name), source.asset.name)
        const archive = join(work, source.asset.name)
        api.download(source, archive)
        const { root } = tools.unpack(archive, join(work, 'check-' + i), i ? 'llama-package.json' : 'core-package.json')
        api.verifyPayload(source, root)
        return archive
    })
    const manager = download(github, state.repo, item, work)
    const output = join(work, 'signed')
    api.verify(state)
    tools.signPackages({ core: archives[0], plugin: archives.slice(1), manager, output })
    const record = json(join(output, 'signed-delivery.json'))
    const expected = archives.flatMap(file => [parse(file).name + '-signed.zip', parse(file).name + '-signed-setup.exe']).sort()
    assert.equal(record.commit, state.commit, 'Mismatched signed delivery')
    assert.deepEqual(Object.keys(record.files).sort(), expected, 'Incomplete signed delivery')
    const paths = expected.map(name => join(output, name))
    for (const file of paths) assert.equal(digest(file), record.files[basename(file)], 'Signed output hash mismatch: ' + file)
    api.publish(state, paths)
    console.log('Signed core and llama ZIPs/setups published. Unsigned downloads retained.')
}
function main() {
    const { values: options } = parseArgs({ options: {
        repo: { short: 'R', type: 'string' }, tag: { short: 't', type: 'string', default: 'dev-snapshot' },
        asset: { short: 'a', type: 'string' }, 'work-dir': { type: 'string' },
        'keep-unsigned': { type: 'boolean' }, 'delete-unsigned': { type: 'boolean' },
        'dry-run': { type: 'boolean' }, 'keep-work': { type: 'boolean' }, help: { short: 'h', type: 'boolean' }
    } })
    if (options.help) {
        console.log('Usage: sign-windows-dev-snapshot.sh [-R repo] [-t tag] [-a unsigned-plugin.zip] [--dry-run] [--work-dir directory] [--keep-work] [--keep-unsigned]')
        return
    }
    assert(!options['delete-unsigned'], 'Snapshot signing retains unsigned assets. Omit --delete-unsigned.')
    const repo = options.repo || run('gh', ['repo', 'view', '--json', 'nameWithOwner', '--jq', '.nameWithOwner'],
        { cwd: join(__dirname, '..'), stdio: 'pipe', encoding: 'utf8' }).trim()
    const api = assets()
    const state = captureInputs(api, repo, options.tag, options.asset)
    const item = managerArtifact(github, repo, state.commit)
    for (const source of [state, ...state.dependencies]) console.log('Source:', source.asset.name, '@', source.commit)
    console.log('Manager: artifact', item.id, '/ Build', item.workflow_run.id)
    if (options['dry-run']) {
        console.log('Would sign and publish core and selected plugin ZIPs, payloads, uninstallers and setups.')
        return
    }
    for (const cmd of ['gh', 'jsign', 'osslsigncode', 'makensis', 'unzip', 'zip', 'file', 'cmake']) {
        run('bash', ['-c', 'command -v "$1" >/dev/null', 'check', cmd])
    }
    const provider = process.env.PROVIDER || join(__dirname, 'provider.macos.cfg')
    assert(fs.statSync(provider).isFile(), 'Provider configuration not found: ' + provider)
    const work = options['work-dir'] ? resolve(options['work-dir']) : fs.mkdtempSync(join(tmpdir(), 'crexx-snapshot-sign-'))
    fs.mkdirSync(work, { recursive: true })
    assert.equal(fs.readdirSync(work).length, 0, '--work-dir must be new or empty')
    console.log('Working directory:', work)
    try {
        write(join(work, 'source.json'), state)
        write(join(work, 'manager-source.json'), item)
        signSnapshot(api, state, item, work)
    } finally {
        if (!options['keep-work'] && !options['work-dir']) fs.rmSync(work, { recursive: true })
    }
}
if (require.main === module) main()
module.exports = { captureInputs, managerArtifact, downloadManager, signSnapshot }

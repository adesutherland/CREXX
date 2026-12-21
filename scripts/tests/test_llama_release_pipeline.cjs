'use strict'
const test = require('node:test')
const assert = require('node:assert/strict')
const fs = require('node:fs')
const path = require('node:path')
const { join } = path
const { spawnSync } = require('node:child_process')
const { temporary, digest, json, write, refresh, verifyProvider } = require('../llama-package.cjs')
const { archive, inventory } = require('../release-archive.cjs')
const { packagePlugin, verifyCore, verifyMSVC, addFile } = require('../package-llama-release.cjs')
const { prepare, installer, signatures } = require('../package-llama-installer.cjs')
const { select, coresFor, llamaJobs } = require('../ci-release-matrix.cjs')
const { runner } = require('../../tests/native-inference/release_smoke.cjs')
const repo = join(__dirname, '../..')
const commit = 'a'.repeat(40)
const flow = fs.readFileSync(join(repo, '.github/workflows/build.yml'), 'utf8')
const put = (name, bytes = 'valid') => {
    fs.mkdirSync(path.dirname(name), {recursive:true})
    fs.writeFileSync(name, bytes)
}
function setup(root, {noHelper, noRebuild} = {}) {
    const base = join(root, 'CREXX-windows-x64'), build = join(root, 'build')
    const output = join(root, 'stage'), input = join(root, 'core.zip')
    const identity = {commit, platform:'windows-x64', toolchain:'msvc'}
    put(join(base,'bin/rxbvm.exe'), 'qualified')
    put(join(base,'bin/CRT.dll'))
    if (!noHelper) put(join(base,'bin/crexx-provider-package.exe'), 'qualified helper')
    write(join(base,'core-package.json'), {...identity, component:'core', llama_enabled:false, files:inventory(base)})
    archive(base,input)
    const providers = join(build,'bin/providers')
    const entries = ['cpu','vulkan'].map(backend => {
        const file = join(providers, backend + '.dll')
        put(file, backend)
        return {backend, path:path.basename(file), sha256:digest(file)}
    })
    const common = {version:1, provider:'rxllama', platform:'Windows', arch:'AMD64', engine:'pin'}
    const runtime = join(providers,'rxllama.runtime.json')
    write(runtime, {...common, backends:entries})
    write(join(providers,'rxllama.native.json'), {...common, link_libraries:entries.slice(0,1),
        runtime_files:[...entries,{path:path.basename(runtime), sha256:digest(runtime)}]})
    put(join(build,'bin/rxllama.rxplugin'))
    put(join(build,'bin/CRT.dll'))
    if (!noRebuild) put(join(build,'bin/crexx-provider-package.exe'), 'independent helper')
    put(join(build,'lib/plugins/llama/tests/release-smoke-bootstrap-files.txt'), 'CRT.dll\n')
    put(join(build,'cmake_install.cmake'), 'if(NOT CMAKE_INSTALL_COMPONENT STREQUAL "llama-docs")\nmessage(FATAL_ERROR "wrong component")\nendif()\n')
    const options = {...identity, build, output, 'core-archive':input, backend:'vulkan'}
    packagePlugin({...options,'stage-only':true})
    const plugin = join(output, 'plugin-stage/CREXX-windows-x64')
    return {base, plugin, output, build, options, providers:join(plugin,'bin/providers'),
        finish:() => packagePlugin({...options,'finalize-only':true})}
}
const scenario = (name, check) => test(name, () => temporary('llama fixture ', check))
scenario('qualified core identity and identical shared runtime survive the split', root => {
    const {base, plugin, build} = setup(root)
    verifyCore(base,commit,'windows-x64','msvc')
    assert.throws(() => verifyCore(base,'b'.repeat(40),'windows-x64','msvc'), /identity/)
    assert.throws(() => verifyCore(base,commit,'windows-x64','mingw'), /identity/)
    assert(!fs.existsSync(join(plugin,'bin/CRT.dll')))
    const runtime = join(build,'bin/CRT.dll')
    const list = join(build,'lib/plugins/llama/tests/release-smoke-msvc-runtime-files.txt')
    put(list,runtime)
    verifyMSVC(build,base)
    put(runtime,'changed')
    assert.throws(() => verifyMSVC(build,base), /differs/)
    assert.throws(() => addFile(runtime,'bin/CRT.dll',plugin,base), /replace/)
    fs.unlinkSync(join(base,'bin/CRT.dll'))
    assert.throws(() => verifyMSVC(build,base), /differs/)
    put(join(base,'bin/CRT.dll'))
    put(join(base,'bin/rxbvm.exe'),'changed')
    assert.throws(() => verifyCore(base,commit,'windows-x64','msvc'), /changed/)
})
scenario('renamed or unlisted files cannot be blessed by signing', root => {
    const {providers} = setup(root)
    const manifest = join(providers,'rxllama.native.json'), before = fs.readFileSync(manifest)
    put(join(providers,'extra.dll'))
    refresh(providers)
    assert(!fs.readFileSync(manifest,'utf8').includes('extra.dll'))
    fs.writeFileSync(manifest,before)
    fs.unlinkSync(join(providers,'cpu.dll'))
    assert.throws(() => refresh(providers), /Missing/)
    assert.deepEqual(fs.readFileSync(manifest),before)
})
scenario('signed provider hashes and both extracted archives are verified', root => {
    const {providers, plugin, finish, output, base} = setup(root)
    const binary = join(providers,'vulkan.dll')
    fs.appendFileSync(binary, 'signature')
    assert.throws(finish, /changed/)
    refresh(providers)
    verifyProvider(providers,'vulkan')
    assert.throws(() => verifyProvider(providers,'cpu'), /Unexpected GPU/)
    assert.equal(json(join(providers,'rxllama.runtime.json')).backends[1].sha256,digest(binary))
    const overlap = join(plugin,'bin/rxbvm.exe')
    put(overlap)
    assert.throws(finish, /overlaps/)
    fs.unlinkSync(overlap)
    finish()
    const combined = join(output, 'combined/CREXX-windows-x64')
    assert.equal(fs.readFileSync(join(combined,'bin/crexx-provider-package.exe'),'utf8'),'qualified helper')
    assert(!fs.existsSync(join(plugin,'bin/crexx-provider-package.exe')))
    assert.equal(digest(join(combined,'bin/providers/vulkan.dll')),digest(binary))
    assert.equal(fs.readFileSync(join(combined,'bin/rxbvm.exe'),'utf8'),'qualified')
    prepare(base,plugin,join(root,'prepared'))
    const runtime = join(providers,'rxllama.runtime.json'), info = json(runtime)
    info.backends = info.backends.slice(0,1)
    write(runtime,info)
    refresh(providers)
    verifyProvider(providers,'cpu')
})
scenario('only the retained core can provide the generic helper', root => {
    assert.throws(() => setup(join(root,'missing'),{noHelper:true}), /provider helper/)
    const {finish} = setup(join(root,'no rebuild'),{noRebuild:true})
    finish()
})
scenario('installer requires matching provenance, disjoint ownership and signing mode', root => {
    const {base,plugin,finish} = setup(root)
    finish()
    const data = join(plugin,'llama-package.json'), payload = json(data)
    const work = join(root,'prepared')
    write(data,{...payload,commit:'b'.repeat(40)})
    assert.throws(() => prepare(base,plugin,work),/identity mismatch/)
    put(join(plugin,'bin/rxbvm.exe'))
    write(data,{...payload,files:inventory(plugin,'llama-package.json')})
    assert.throws(() => prepare(base,plugin,work),/overlaps/)
    assert.throws(() => installer({core:base,plugin,output:work,'unsigned-qa':true,'sign-identity':'test'}),/exactly one/)
})
if (process.platform === 'darwin') scenario('Apple-signed payload accepted, ad-hoc signature rejected', root => {
    const signed = join(root,'signed')
    fs.copyFileSync('/bin/ls',signed)
    signatures(root,false)
    assert.equal(spawnSync('codesign',['--force','--sign','-',signed]).status,0)
    assert.throws(() => signatures(root,false))
})
test('provider runner checks real output, status and late diagnostics', async t => {
    const root = fs.mkdtempSync(join(require('node:os').tmpdir(),'provider-'))
    t.after(() => fs.rmSync(root,{recursive:true}))
    const run = runner(root,root,[])
    await run('late',[process.execPath,'-e',"setTimeout(()=>console.log('PASS: done'), 50)"],'PASS: done')
    for (const code of ["console.log('PASS: done');process.exit(47)", "console.log('PASS: done\\nPANIC: crash')", "void 'PASS: done'"])
        await assert.rejects(run('bad',[process.execPath,'-e',code],'PASS: done'))
})

for (const full of [false,true]) {
    const tag = full ? 'v1.2.3' : 'dev-snapshot'
    scenario('complete ' + tag + ' collector, duplicate/missing/empty and optional books', root => {
        const matrix = select('base',full ? 'create':'push', full ? 'refs/tags/'+tag : 'refs/heads/develop')
        const input = join(root,'downloads'), output = join(root,'output')
        const expected = coresFor(matrix).include.map(item => 'CREXX-' + tag + '-' + item.core_platform + '.zip')
        for (const row of matrix.include) expected.push('llama.rexx-' + tag + '-' + row.core_platform + '-' + row.backend + '.zip')
        if (!full) {
            expected.push('CREXX-dev-snapshot-linux-x64.deb','CREXX-dev-snapshot-windows-x64-unsigned-setup.exe',
                'llama.rexx-dev-snapshot-windows-x64-vulkan-unsigned-setup.exe')
            for (const host of ['windows-x64','macos-arm64','macos-x86_64']) expected.push('CREXX-sdk-' + commit + '-' + host + '.zip')
        }
        for (const name of expected) put(join(input,name))
        let counter = 0
        function collect(pass, books = 0) {
            const dest = output + (++counter)
            const result = spawnSync('bash',['scripts/collect-release-assets.sh',input,dest,tag,'true'], {
                env:{...process.env,GITHUB_SHA:commit,GITHUB_OUTPUT:join(root,'outputs')},cwd:repo,encoding:'utf8'})
            assert.equal(result.status,pass ? 0:1,result.stdout + result.stderr)
            if (pass) assert.equal(fs.readdirSync(dest).length,expected.length + books)
        }
        collect(true)
        for (const name of ['language-reference','library-reference','programming-guide'])
            put(join(input,'documents/CREXX-' + tag + '-' + name + '.pdf'))
        collect(true)
        put(join(input,'documents/CREXX-' + tag + '-vm-specification.pdf'))
        collect(true,4)
        const item = full ? expected.find(n => n.includes('cuda')) : expected.at(-1)
        put(join(input,'other',item))
        collect(false)
        fs.unlinkSync(join(input,'other',item))
        put(join(input,item),'')
        collect(false)
        fs.unlinkSync(join(input,item))
        collect(false)
    })
}
test('only selected plugin hosts run and each waits for its own core', () => {
    const jobs = Object.fromEntries([...flow.matchAll(/^  ([a-z][a-z0-9-]+):\n([\s\S]*?)(?=^  [a-z][a-z0-9-]+:\n|$^)/gm)]
        .map(match => match.slice(1)))
    const selected = llamaJobs(select('all','create','refs/tags/v1.0'))
    for (const [host,id] of [['linux-x64','linux'],['macos-arm64','mac-arm'],['macos-x86_64','mac-intel'],['windows-x64','msvc']]) {
        assert(selected[host].include.every(item => item.core_platform === host))
        const block = jobs['llama-' + id]
        assert(block.includes('needs: [version, core-' + id + ']'))
        assert(block.includes("fromJSON(needs.version.outputs.llama_jobs)['" + host + "']"))
    }
    assert(flow.includes('needs.llama.result == \'success\''))
    assert.equal(flow.match(/steps: \*llama_steps/g).length,3)
})
test('plugin aggregate rejects empty, unknown, skipped, failed and mismatched host selections', () => {
    const body = flow.split('\n  llama:\n')[1].split('\n  optimizer-parity:\n')[0].split('run: |\n')[1]
    const selected = llamaJobs(select('linux', 'workflow_dispatch', 'refs/heads/develop'))
    const results = Object.fromEntries(['linux', 'mac-arm', 'mac-intel', 'msvc'].map(id =>
        ['llama-' + id, { result: id === 'linux' ? 'success' : 'skipped' }]))
    function run(matrix, state, expected) {
        const result = spawnSync('bash', ['-c', body], {
            env: { ...process.env, SELECTED: JSON.stringify(matrix), RESULTS: JSON.stringify(state) },
            encoding: 'utf8'
        })
        if (result.error) throw result.error
        assert.equal(result.status === 0, expected, result.stdout + result.stderr)
    }
    run(selected, results, true)
    run({}, results, false)
    run({ ...selected, unknown: selected['linux-x64'] }, results, false)
    run({ 'linux-x64': { include: [] } }, results, false)
    run({ 'linux-x64': { include: [{ core_platform: 'windows-x64' }] } }, results, false)
    for (const result of ['skipped', 'failure', 'cancelled']) run(selected, { ...results, 'llama-linux': { result } }, false)
})

// Keep the actual resolver scripts under test. Both substitute commands are
// local, so the controls require neither a repository token nor Homebrew.
const deep = fs.readFileSync(join(repo, '.github/workflows/deep-build.yml'), 'utf8')
scenario('Homebrew LLVM selection and reuse on both Mac architectures', root => {
    const brew = join(root, 'brew')
    fs.writeFileSync(brew, `#!/bin/sh
set -eu
case "$1" in
  --prefix) echo "$FAKE_BREW/$2" ;;
  install)
    echo "installing $2"
    mkdir -p "$FAKE_BREW/$2/lib/cmake/llvm"
    touch "$FAKE_BREW/$2/lib/cmake/llvm/LLVMConfig.cmake"
    echo "$2" >> "$FAKE_BREW/installed" ;;
  *) exit 2 ;;
esac
`, { mode: 0o755 })
    const invoke = host => spawnSync('bash', [join(__dirname, '../ci-macos-llvm.sh'), host], {
        env: { ...process.env, FAKE_BREW: root, PATH: root + ':' + process.env.PATH }, encoding: 'utf8'
    })
    for (const [host, formula] of [['macos-x86_64', 'llvm@18'], ['macos-arm64', 'llvm']]) {
        for (let i = 0; i < 2; ++i) {
            const result = invoke(host)
            assert.equal(result.status, 0, result.stderr)
            assert.equal(result.stdout.trim(), join(root, formula, 'lib/cmake/llvm'))
        }
    }
    assert(invoke('other').status > 0)
    assert.equal(fs.readFileSync(join(root, 'installed'), 'utf8'), 'llvm@18\nllvm\n')
})
scenario('Deep QA pins explicit refs and rejects failed or malformed develop lookups', root => {
    const script = deep.split('      - name: Resolve the commit to qualify\n')[1]
        .split('      - name:')[0].split('        run: |\n')[1]
    const master = 'refs/heads/master', sha = '1'.repeat(40)
    fs.writeFileSync(join(root, 'gh'), '#!/bin/bash\nprintf "%s\\n" "$*" >> "$FAKE_CALLS"\nprintf "%s\\n" "$FAKE_SHA"\nexit "$FAKE_RC"\n',
        { mode: 0o755 })
    const cases = [['schedule', master, commit, 0, commit], ['workflow_dispatch', master, commit, 0, commit]]
    for (const ref of ['refs/heads/develop', 'refs/heads/temp/candidate', 'refs/tags/v1.0.0'])
        cases.push(['workflow_dispatch', ref, commit, 7, sha])
    for (const [response, status] of [[commit, 1], ['', 0], ['null', 0], ['   ', 0], ['not-a-commit', 0]])
        cases.push(['workflow_dispatch', master, response, status, null])
    for (const [i, [event, ref, response, status, expected]] of cases.entries()) {
        const [output, summary, calls] = ['output', 'summary', 'calls'].map(name => join(root, name + i))
        const env = { ...process.env, PATH: root + ':' + process.env.PATH,
            GITHUB_SHA: sha, GITHUB_REF: ref, GITHUB_EVENT_NAME: event, GITHUB_REPOSITORY: 'example/CREXX',
            GITHUB_OUTPUT: output, GITHUB_STEP_SUMMARY: summary, FAKE_CALLS: calls, FAKE_SHA: response, FAKE_RC: String(status) }
        const result = spawnSync('bash', ['-c', script], { env, encoding: 'utf8' })
        if (!expected) {
            assert(result.status > 0)
            assert(!fs.existsSync(output) && !fs.existsSync(summary))
            continue
        }
        assert.equal(result.status, 0, result.stdout + result.stderr)
        assert.equal(result.stderr, '')
        assert.equal(fs.readFileSync(output, 'utf8'), 'target_sha=' + expected + '\n')
        const text = fs.readFileSync(summary, 'utf8')
        assert(text.includes(ref) && text.includes(expected))
        if (ref === master || event === 'schedule')
            assert.equal(fs.readFileSync(calls, 'utf8'), 'api --method GET repos/example/CREXX/git/ref/heads/develop --jq .object.sha\n')
        else assert(!fs.existsSync(calls))
    }
})
test('Deep job families and independent platform retries cannot certify a full gate', () => {
    const { select: choose } = require('../ci-core-qa-matrix.cjs')
    assert(deep.includes("group: ${{ github.workflow }}-${{ github.ref }}-${{ inputs.job_family || 'all' }}-${{ inputs.platform || 'all' }}"))
    assert(deep.includes("cancel-in-progress: ${{ startsWith(github.ref, 'refs/heads/temp/llama-release-') }}"))
    const manual = (platform, family) => choose(platform, family, 'workflow_dispatch')
    const enabled = data => Object.keys(data).filter(key => data[key] === true)
    for (const family of ['all', 'comprehensive']) {
        const windows = manual('windows', family)
        assert.deepEqual(windows.core_matrix.include.map(row => row.selection), ['windows-mingw', 'windows-msvc'])
        assert.deepEqual(windows.core_matrix.include.map(row => row.toolchain), ['mingw', 'msvc'])
        assert.deepEqual(enabled(windows), ['run_comprehensive'])
    }
    for (const family of ['release', 'books']) {
        assert.deepEqual(enabled(manual('all', family)), ['run_' + family])
        assert.throws(() => manual('windows', family))
    }
    assert(!manual('all', 'comprehensive').full_gate)
    assert.throws(() => manual('all', 'unknown'))
    assert.throws(() => manual('unknown', 'all'))
    const msvc = manual('windows-msvc', 'all')
    assert(!msvc.full_gate)
    assert.deepEqual(msvc.core_matrix.include.map(row => row.toolchain), ['msvc'])
    for (const gate of [manual('all', 'all'), ...['schedule', 'push'].map(event => choose('windows', 'books', event))]) {
        assert.equal(gate.core_matrix.include.length, 5)
        assert.deepEqual(gate.core_matrix.include.filter(row => row.platform === 'windows').map(row => row.toolchain).sort(), ['mingw', 'msvc'])
        assert(Object.values(gate).every(Boolean))
    }
})
test('CUDA is release-only or explicitly selected, and all backends reuse a single CPU core per host', () => {
    const { coreJobs } = require('../ci-release-matrix.cjs')
    for (const ref of ['refs/heads/develop', 'refs/heads/temp/llama-release-combined']) {
        for (const event of ['push', 'pull_request', 'schedule']) {
            const rows = select('all', event, ref).include
            assert.equal(rows.length, 4)
            assert(!rows.some(row => row.cuda))
        }
        for (const lane of ['all','base','cuda','linux','windows','macos-arm64','macos-intel','linux-cuda','windows-cuda']) {
            const matrix = select(lane, 'workflow_dispatch', ref)
            assert.equal(matrix.include.length, ({ all: 6, base: 4, cuda: 2 })[lane] || 1)
            const jobs = coreJobs(matrix)
            assert.deepEqual(new Set(Object.keys(jobs)), new Set(matrix.include.map(row => row.core_platform)))
            for (const [platform, { include }] of Object.entries(jobs)) {
                assert.equal(include.length, 1)
                const [core] = include
                assert.equal(core.core_platform, platform)
                assert.equal(core.artifact_name, 'CREXX-' + platform)
                assert(!core.cuda && !core.cmake_args.includes('CREXX_LLAMA_') && core.toolchain !== 'mingw')
            }
        }
        assert.throws(() => select('unknown', 'workflow_dispatch', ref))
    }
    for (const tag of ['v1.0.0', 'v1.0.0-beta.3']) {
        for (const event of ['create', 'workflow_dispatch']) {
            const rows = select('base', event, 'refs/tags/' + tag).include
            assert.equal(rows.length, 6)
            assert.equal(rows.filter(row => row.cuda).length, 2)
            assert.equal(new Set(rows.map(row => row.artifact_name)).size, 6)
            for (const row of rows) {
                assert(row.backends.split(',').includes('cpu'))
                if (row.id === 'macos-intel') {
                    assert.equal(row.backend, 'cpu')
                    assert.equal(row.backends, 'cpu')
                    assert(row.cmake_args.includes('-DCREXX_LLAMA_METAL=OFF'))
                    assert.equal(row.artifact_name, 'llama.rexx-macos-x86_64-cpu')
                } else assert.equal(row.backends.split(',').length, 2)
                if (row.platform === 'windows') {
                    assert.equal(row.toolchain, 'msvc')
                    assert.equal(row.core_platform, 'windows-x64')
                }
            }
        }
    }
    assert.equal(coresFor(select('all', 'push', 'refs/heads/develop')).include.length, 4)
})
test('Package publishers are isolated by host and profile', () => {
    const profiles = [
        ['linux', 'linux-x64', 'linux-x86_64', 'ubuntu-24.04'],
        ['mac-arm', 'macos-arm64', 'macos-arm64', 'macos-15'],
        ['mac-intel', 'macos-x86_64', 'macos-x86_64', 'macos-15-intel'],
        ['msvc', 'windows-x64', 'windows-msvc', 'windows-2025'],
        ['mingw', 'windows-mingw', 'windows-mingw', 'windows-2025']
    ]
    const parts = flow.split('\njobs:\n')[1].split(/^  ([a-z][-a-z0-9]+):\n/gm)
    const jobs = Object.fromEntries(parts.flatMap((key, i) => i % 2 ? [[key, parts[i + 1]]] : []))
    assert.deepEqual(Object.keys(jobs).filter(name => name.startsWith('publish-')).sort(),
        profiles.map(([id]) => 'publish-' + id).sort())
    for (const [host, platform, profile, runner] of profiles) {
        const core = host === 'mingw' ? 'mingw-core' : 'core-' + host
        const gen = 'generations-' + host, publish = 'publish-' + host
        assert(jobs[gen].includes('profile: ' + profile + '\n') && jobs[gen].includes('runner: ' + runner + '\n'))
        assert(!(jobs[core] + jobs[gen]).includes('packages: write'))
        if (host !== 'mingw') {
            assert(jobs[core].includes('CREXX_QA_PROFILE: ' + profile + '\n'))
            assert(jobs[core].includes("fromJSON(needs.version.outputs.core_jobs)['" + platform + "']"))
            assert(jobs[publish].includes("needs." + core + ".outputs.artifact != ''"))
        }
        for (const text of ['needs: [' + core + ', ' + gen + ']\n', 'PROFILE: ' + profile + '\n',
            "!cancelled() && github.ref == 'refs/heads/develop'", "github.event_name == 'push'", 'needs.' + gen + ".result == 'success'"])
            assert(jobs[publish].includes(text), host + ' missing ' + text)
        assert(!jobs[publish].includes('qa-generations-reuse'))
        for (const gate of [core, publish]) {
            assert(jobs['dev-snapshot'].includes('      - ' + gate + '\n'))
            assert(jobs['dev-snapshot'].includes('needs.' + gate + ".result == 'success'"))
        }
    }
    // Both the archive set and the native action record require attestations.
    assert.equal(flow.match(/uses: actions\/attest-build-provenance@/g).length, 2)
    assert.equal(flow.match(/steps: \*publish_steps/g).length, 4)
    assert.equal(flow.match(/steps: \*core_steps/g).length, 3)
})

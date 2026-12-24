'use strict'
const fs = require('node:fs')
const { join, resolve } = require('node:path')
const assert = require('node:assert/strict')
const { args, write, json, digest } = require('../../scripts/llama-package.cjs')
const { runner, bytecode, coreImports } = require('./release_smoke.cjs')
async function main() {
    const options = args(['build', 'source', 'output'])
    const build = resolve(options.build), source = resolve(options.source), output = resolve(options.output)
    const bin = join(build, 'bin'), tests = join(source, 'tests/native-inference'), imports = join(output, 'core-imports')
    const windows = process.platform === 'win32', ext = windows ? '.exe' : ''
    const env = { ...process.env }
    if (windows) {
        for (const k of Object.keys(env)) if (k.toUpperCase() === 'PATH') delete env[k]
        env.PATH = [join(bin, 'providers'), bin, process.env.PATH].join(';')
    }
    const records = [], execute = runner(output, output, records)
    async function run(label, argv, marker) {
        const started = performance.now()
        try { await execute(label, argv, marker, { env }) }
        finally {
            const entry = records.at(-1)
            if (entry?.label === label) Object.assign(entry, {
                exit: entry.returncode, elapsed_seconds: (performance.now() - started) / 1000, log: join(output, label + '.log')
            })
            write(join(output, 'commands.json'), records)
        }
    }
    const fixture = join(tests, 'fixtures/llama-text.gguf'), hash = json(join(tests, 'fixtures/text-manifest.json')).sha256
    assert.equal(digest(fixture), hash)
    coreImports(bin, imports)
    const vms = fs.readFileSync(join(build, 'lib/plugins/llama/tests/release-smoke-vms.txt'), 'utf8').trim().split(';')
    assert(['rxbvm', 'rxbvm;rxtvm'].includes(vms.join(';')))
    for (const mode of ['noopt','opt']) {
        for (const [name, src] of [['generation', 'common_driver.crexx'], ['embedding', 'common_embedding.crexx'],
            ['missing', 'common_missing.crexx'], ['http', '../../lib/rxfnsg/tests_functional/ts_llm_http_common.crexx']]) {
            const id = name + '-' + mode
            const linked = await bytecode(run, output, bin, imports, resolve(tests, src), mode, id, [], [], null, true)
            for (const vm of vms) {
                const label = id + '-' + vm, command = [join(bin, vm + ext), linked]
                if (name === 'generation') await run(label, [...command, '-a', fixture, hash], 'PASS: native common driver')
                if (name === 'embedding') await run(label, [...command, '-a', fixture, hash, '64', 'mean'], 'PASS: separate common embeddings')
                if (name === 'missing') {
                    await run(label + '-absent', [...command, '-a', join(output, 'absent.rxplugin'), 'provider_unavailable'], 'PASS: application catches')
                    await run(label + '-incompatible', [...command, '-a', join(bin, 'rxfs.rxplugin'), 'provider_incompatible'], 'PASS: application catches')
                }
                if (name === 'http') await run(label, [process.execPath, join(tests, 'http_driver_fixture.cjs'), ...command], 'PASS: all HTTP drivers')
            }
        }
    }
    const helper = join(build, 'lib/plugins/llama/tests/rxllama_model_compatibility' + ext)
    for (const [mode, expected] of [['generation', 'generic generation'], ['embedding', 'generic embedding'], ['negative', 'rejected tokenizer']])
        await run('fixture-bridge-' + mode, [helper, fixture, hash, mode, '64'], 'PASS: ' + expected)
    console.log('PASS: common LLM driver toolchain and optional-provider controls')
}
main().catch(error => { console.error(error); process.exitCode = 1 })

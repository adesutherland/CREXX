// Package and exercise the actual extracted, llama-free release ZIP.
import assert from 'node:assert/strict'
import fs from 'node:fs'
import os from 'node:os'
import {basename, dirname, join, resolve} from 'node:path'
import {fileURLToPath} from 'node:url'
import {archive, digest, extract, inventory} from './release-archive.cjs'
import {argumentsFor, checkBuildRevision, ext, json, runner} from './release-consumer.mjs'

export function verifyCoreInventory(prefix) {
    // This example calls an HTTP service and does not embed a native provider.
    function visit(dir) {
        for (const entry of fs.readdirSync(join(prefix, dir), {withFileTypes: true})) {
            const name = dir + entry.name
            if (/llama/i.test(entry.name) &&
                (name !== 'examples/llm/ollama_generate.crexx' || !entry.isFile()))
                throw Error('llama component leaked into core: ' + name)
            if (/\.gguf$/i.test(entry.name)) throw Error('model leaked into core: ' + name)
            if (entry.isDirectory()) visit(name + '/')
        }
    }
    visit('')
}

function smokeLevelL(bin, source, work, run) {
    const grammar = join(work, 'settings.crexx')
    fs.copyFileSync(join(source, 'langtools/examples/settings/01-basic.crexx'), grammar)
    for (const name of ['settings-reader.crexx', 'settings.txt'])
        fs.copyFileSync(join(source, 'langtools/examples', name), join(work, name))
    const reader = join(work, 'settings-reader.crexx')
    const linked = join(work, 'settings-linked')
    const command = [bin('crexx'), '--program', linked]
    const consumer = [linked, '-a', join(work, 'settings.txt')]
    run('levell-program-build', [...command, reader, grammar])
    for (const vm of ['rxbvm', 'rxtvm']) {
        if (!fs.existsSync(bin(vm))) continue
        const text = run('levell-consumer-' + vm, [bin(vm), ...consumer], 'retries -> 3')
        assert(text.includes('greeting -> "café"') && text.includes('note -> "say ""hello"""'),
            'Installed Level L consumer lost Unicode or quoted text')
    }
    // Exercise the short form and opposite source order in the same prefix.
    const short = join(work, 'settings.rxl')
    fs.writeFileSync(short, fs.readFileSync(grammar, 'utf8').replace('options levell\n', '').replace('options levell\r\n', ''))
    run('levell-short-program', [...command, short, reader])
    run('levell-short-consumer', [bin('rxbvm'), ...consumer], 'retries -> 3')
    const before = digest(linked + '.rxbin')
    fs.writeFileSync(short, 'namespace bad\nunknown declaration\n')
    run('levell-invalid-grammar', [...command, reader, short], 'LL_GRAMMAR', {status: 1})
    assert.equal(digest(linked + '.rxbin'), before, 'Failed grammar build replaced the working program')
    const script = join(work, 'modern.rxs')
    const modern = [bin('rexxscript1'), script]
    fs.writeFileSync(script, "say 1+2*3; say 0.1d+0.2d; say length('café')\n")
    assert(run('rexxscript1-installed', modern).endsWith('7\n0.3\n4\n'))
    fs.writeFileSync(script, "say 'MUST_NOT_RUN'; x=(2+\n")
    assert(!run('rexxscript1-invalid', modern, 'RS_PARSE', {status: 1}).includes('MUST_NOT_RUN\n'))
}

function copyRuntime(prefix, destination) {
    if (ext) for (const dll of fs.readdirSync(join(prefix, 'bin')).filter(name => /\.dll$/i.test(name)))
        fs.copyFileSync(join(prefix, 'bin', dll), join(destination, dll))
}

function smokeProvider(prefix, source, build, work, run) {
    const isolated = join(work, 'package-core')
    fs.cpSync(prefix, isolated, {recursive: true, verbatimSymlinks: true})
    const fixture = join(source, 'tests/rxpa/core-native-package')
    const provider = join(work, 'provider-build')
    run('provider-configure', ['cmake', '-S', fixture, '-B', provider, '-DCREXX_SOURCE=' + source,
        '-DCREXX_GENERATED=' + join(build, 'generated'), '-DCMAKE_BUILD_TYPE=Release'], null, {native: prefix})
    run('provider-build', ['cmake', '--build', provider, '--config', 'Release', '--parallel', '2'],
        null, {native: prefix})
    const dir = join(isolated, 'bin/providers')
    for (const name of fs.readdirSync(join(provider, 'bin/providers'))) {
        const file = join(provider, 'bin/providers', name)
        fs.copyFileSync(file, join(dir, name))
        // Declaration inspection on Windows needs the adjacent DLLs as well.
        fs.copyFileSync(file, join(isolated, 'bin', name))
    }
    const helper = join(isolated, 'bin/crexx-provider-package' + ext)
    run('provider-validation', [process.execPath, join(source, 'tests/native-inference/package_acceptance.mjs'),
        helper, join(dir, 'rxcore_package.native.json')], 'PASS: native manifest identity/hash/traversal/collision/Unicode controls')
    const program = output => [join(isolated, 'bin/crexx' + ext), '--program', output,
        join(fixture, 'consumer.crexx'), '--jobs', '1', '--native']
    const missing = join(work, 'provider-missing-helper/consumer')
    fs.mkdirSync(dirname(missing))
    fs.renameSync(helper, helper + '.held')
    try {
        run('provider-missing-helper', program(missing), 'FAILED: package native project program rc=2',
            {native: isolated, status: 1})
    } finally { fs.renameSync(helper + '.held', helper) }
    const output = join(work, 'provider-native/consumer')
    fs.mkdirSync(dirname(output))
    run('provider-native-build', program(output), 'PUBLISHED: native program', {native: isolated})
    assert(fs.statSync(output + ext).isFile())
    assert(fs.statSync(join(dirname(output), 'rxcore_package.native.json')).isFile())
    const relocated = join(work, 'provider-relocated')
    fs.cpSync(dirname(output), relocated, {recursive: true, dereference: true})
    copyRuntime(prefix, relocated)
    for (const built of [dirname(output), isolated, provider]) fs.rmSync(built, {recursive: true})
    run('provider-relocated', [join(relocated, 'consumer' + ext)], 'core native package value=7')
}

export function smoke(prefix, source, preferred, logs, build) {
    const work = fs.mkdtempSync(join(os.tmpdir(), 'crexx-core-consumer-'))
    const bin = name => join(prefix, 'bin', name + ext)
    const records = []
    const run = runner(work, logs, records, true)
    const started = performance.now()
    let outcome = 'failed'
    try {
        verifyCoreInventory(prefix)
        assert(fs.statSync(bin(preferred)).isFile() && fs.statSync(bin('rxvm')).isFile())
        if (ext) assert.equal(digest(bin('rxvm')), digest(bin(preferred)))
        else assert.equal(fs.readlinkSync(bin('rxvm')), preferred)
        const hello = join(work, 'hello.crexx')
        fs.copyFileSync(join(source, 'examples/hello.crexx'), hello)
        for (const mode of ['opt', 'noopt']) {
            const program = join(work, mode)
            const linked = program + '-linked'
            run(mode + '-compile', [bin('rxc'), '--no-exe-import', ...(mode === 'opt' ? [] : ['-n']),
                '-i', join(prefix, 'bin'), '-o', program, hello])
            run(mode + '-assemble', [bin('rxas'), '-o', program, program])
            run(mode + '-link', [bin('rxlink'), '-o', linked, program, join(prefix, 'bin/library')])
            for (const vm of ['rxvm', 'rxbvm', 'rxtvm']) {
                if (vm === preferred || !fs.existsSync(bin(vm))) continue
                assert(run(mode + '-' + vm, [bin(vm), linked], 'hello CREXX world!').includes('4711'))
            }
        }
        smokeLevelL(bin, source, work, run)

        const relocated = join(work, 'relocated')
        fs.mkdirSync(relocated)
        copyRuntime(prefix, relocated)
        for (const [label, name, file, marker] of [
            ['', 'hello', 'examples/hello.crexx', 'hello CREXX world!'],
            ['classic-', 'stream', 'tests/rxpa/classic_stream_package.rexx', 'PASS: packaged Classic encoded stream'],
            ['console-', 'console', 'lib/plugins/console/tests/test_console.crexx', 'PASS: rxconsole Level B contract']
        ]) {
            const input = join(work, basename(file))
            fs.copyFileSync(join(source, file), input)
            const output = join(work, label + 'native', name)
            fs.mkdirSync(dirname(output))
            run(label + 'native-build', [bin('crexx'), '--program', output, input, '--jobs', '1', '--native'],
                'PUBLISHED: native program', {native: prefix})
            const executable = join(relocated, name + ext)
            fs.copyFileSync(output + ext, executable)
            fs.rmSync(dirname(output), {recursive: true})
            run('relocated-' + label + 'native', [executable], marker)
            if (label === 'classic-')
                assert.deepEqual(fs.readFileSync(join(work, 'classic-stream.bin')), Buffer.from([0x80, 0xe9]))
        }
        smokeProvider(prefix, source, build, work, run)
        outcome = 'passed'
    } finally {
        json(join(logs, 'summary.json'), {outcome, elapsed_seconds: Math.round(performance.now() - started) / 1000,
            commands: records, preferred_vm: preferred, llama_enabled: false, work})
        fs.rmSync(work, {recursive: true})
    }
}

function stage({payload, source, build, output, platform, toolchain}) {
    const name = 'CREXX-' + platform
    if (payload) {
        assert(basename(payload) === name && fs.statSync(join(payload, 'bin')).isDirectory(),
            'Unexpected staged core payload')
    } else {
        payload = join(output, 'stage', name)
        fs.mkdirSync(dirname(payload), {recursive: true})
        fs.mkdirSync(payload)
        const options = {recursive: true, verbatimSymlinks: true}
        fs.cpSync(join(build, 'bin'), join(payload, 'bin'), options)
        fs.cpSync(join(source, 'examples'), join(payload, 'examples'), options)
        fs.cpSync(join(build, 'example-artifacts'), join(payload, 'examples'), options)
        for (const file of ['LICENSE', 'README.md', 'SECURITY.md', 'INSTALL-RUN.md'])
            fs.copyFileSync(join(source, file), join(payload, file))
        for (const file of ['VERSION', 'BUILDINFO'])
            fs.copyFileSync(join(build, 'generated', file), join(payload, file))
        const notices = join(payload, 'share/crexx/licenses/nlohmann-json')
        fs.mkdirSync(notices, {recursive: true})
        for (const file of ['LICENSE', 'provenance.json'])
            fs.copyFileSync(join(source, 'rxpa/vendor/nlohmann', file), join(notices, file))
    }
    if (toolchain === 'msvc') {
        const redist = join(process.env.VCToolsRedistDir, 'x64')
        const dirs = fs.readdirSync(redist).filter(name => /^Microsoft\.VC.*\.CRT$/i.test(name))
        const runtimes = dirs.flatMap(dir => fs.readdirSync(join(redist, dir))
            .filter(name => /\.dll$/i.test(name)).map(name => join(redist, dir, name)))
        assert(runtimes.length, 'MSVC redistributable runtime is missing')
        for (const path of runtimes) fs.copyFileSync(path, join(payload, 'bin', basename(path)))
    }
    return payload
}

function main(args) {
    const {build, source, output, platform, toolchain, commit} = args
    const cache = fs.readFileSync(join(build, 'CMakeCache.txt'), 'utf8')
    assert(/^ENABLE_LLAMA:BOOL=OFF$/m.test(cache), 'core must be configured without llama')
    checkBuildRevision(join(build, 'generated'), commit)
    const payload = stage(args)
    checkBuildRevision(payload, commit)
    const metadata = {schema: 1, component: 'core', commit, platform, toolchain,
        preferred_vm: args['preferred-vm'], llama_enabled: false}
    const files = inventory(payload, 'core-package.json')
    json(join(payload, 'core-package.json'), {...metadata, files})
    const asset = join(output, 'assets', 'CREXX-user-test-' + commit + '-' + platform + '.zip')
    archive(payload, asset)
    const extracted = join(output, 'extracted')
    extract(asset, extracted)
    const installed = join(extracted, basename(payload))
    assert.deepEqual(inventory(installed, 'core-package.json'), files)
    assert.equal(digest(join(installed, 'core-package.json')), digest(join(payload, 'core-package.json')))
    const logs = join(output, 'qa')
    fs.mkdirSync(logs)
    smoke(installed, source, args['preferred-vm'], logs, build)
    json(join(logs, 'archive.json'), {name: basename(asset), bytes: fs.statSync(asset).size,
        sha256: digest(asset), ...metadata})
    console.log('PASS: extracted llama-free core, both optimization modes, applicable VMs and relocated native consumers including Classic encoded streams and console')
}

if (resolve(process.argv[1] || '') === fileURLToPath(import.meta.url)) main(argumentsFor('core'))

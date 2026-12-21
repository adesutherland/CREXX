'use strict'
// RXVM automatic JIT and zero-LLVM native and WebAssembly AOT conformance.
const assert = require('node:assert/strict')
const fs = require('node:fs')
const os = require('node:os')
const { basename, dirname, join, resolve } = require('node:path')
const { spawnSync } = require('node:child_process')
const fixtures = require('./jit_aot_fixtures.cjs')

const windows = process.platform === 'win32', ext = windows ? '.exe' : ''
const isFile = name => fs.statSync(name, {throwIfNoEntry: false})?.isFile() === true
const text = file => fs.readFileSync(file, 'utf8')
const size = file => fs.statSync(file).size
const tools = process.argv.slice(2).map(file => resolve(file))
const [rxas, vm, backend] = tools
const bin = dirname(vm)
const rxforge = tools[3] || join(bin, 'rxforge' + ext)
const rxvme = tools[4] || join(bin, 'rxvme' + ext)
const crexx = tools[5] || join(bin, 'crexx' + ext)
const rxlink = join(bin, 'rxlink' + ext)
const hasArchive = name => isFile(join(bin, name + '.lib')) || isFile(join(bin, 'lib' + name + '.a'))
const hasStdlib = hasArchive('rxstdlib_forge') && isFile(rxvme)
for (const tool of [rxas, vm, backend, rxforge]) assert(isFile(tool), 'Missing tool: ' + tool)
assert.equal(dirname(backend), bin, 'JIT backend must be adjacent to VM')
const base = Object.fromEntries(Object.entries(process.env).filter(([k]) => !k.startsWith('CREXX_RXVM_JIT')))
const work = fs.mkdtempSync(join(os.tmpdir(), 'crexx-jit-forge-'))
const iso = join(work, 'isolated-no-llvm')
const aot = {...base, CREXX_RXVM_JIT_AUTO_STATS: '1'}
const jit = {...aot, CREXX_RXVM_JIT_HOT_THRESHOLD: '1', CREXX_RXVM_JIT_CACHE: join(work, 'jit-cache')}

// Capture both output streams to completion and reject abnormal terminations,
// including cases in which an ordinary nonzero exit is expected.
function command(argv, env = base, cwd = work, status = 0) {
    const result = spawnSync(argv[0], argv.slice(1), {cwd, env, encoding: 'utf8', maxBuffer: Infinity})
    if (result.error) throw result.error
    const stdout = result.stdout.replaceAll('\r\n', '\n'), stderr = result.stderr.replaceAll('\r\n', '\n')
    const code = windows && result.status !== null ? result.status >>> 0 : result.status
    const detail = JSON.stringify(argv) + ' exited ' + (result.signal || code) + '\n' + stdout + '\n' + stderr
    assert(!result.signal && code !== null && (status === 'failure' ? code !== 0 : code === status), detail)
    return {stdout, stderr, detail}
}
function output(argv, expected, env = aot, cwd = iso, status = 0) {
    const result = command(argv, env, cwd, status)
    if (Array.isArray(expected)) {
        const lines = result.stdout ? result.stdout.replace(/\n$/, '').split('\n') : []
        assert.deepEqual(lines, expected, result.detail)
    } else assert.equal(result.stdout, expected, result.detail)
    return result
}
function stats(result, expected = {}, prefix = '[rxvm_jit_auto] ') {
    const line = result.stderr.split('\n').find(s => s.startsWith(prefix))
    assert(line, result.detail)
    const values = Object.fromEntries(line.slice(prefix.length).split(/\s+/).filter(s => s.includes('=')).map(s => s.split('=')))
    for (const [key, expectedValue] of Object.entries(expected)) {
        const value = values[key]
        if (typeof expectedValue === 'function') assert(/^\d+$/.test(value) && expectedValue(Number(value)), key + ': ' + result.detail)
        else assert.equal(value, String(expectedValue), key + ': ' + result.detail)
    }
    return values
}
const positive = n => n > 0
const forgeStats = (result, expected) => stats(result, expected, '[rxforge] ')
function assemble(name, source = join(__dirname, 'rxas', name + '.rxas'), env = aot) {
    const image = join(work, name + '.rxbin')
    command([rxas, '-n', '-o', image, source], env)
    assert(isFile(image), image)
    return image
}
function generated(name, contents, dir = work) {
    const stem = join(dir, name)
    fs.writeFileSync(stem + '.rxas', contents)
    command([rxas, '-n', '-o', stem, stem + '.rxas'])
    assert(isFile(stem + '.rxbin'))
    return stem + '.rxbin'
}
function link(name, modules, dir = work) {
    const image = join(dir, name + '.rxbin')
    command([rxlink, '-o', image, ...modules], aot)
    assert(isFile(image))
    return image
}
function forge(image, name, flags = ['--no-stdlib'], env = aot, dir = iso) {
    const exe = join(dir, name + ext)
    const build = command([rxforge, ...flags, '-o', exe, image], env)
    assert(isFile(exe), build.detail)
    return {exe, build}
}
function both(image, check, needWords = true) {
    const words = []
    for (const stripped of [false, true]) {
        const name = basename(image, '.rxbin') + (stripped ? '_stripped' : '_full')
        const {exe, build} = forge(image, name, ['-O2', ...(stripped ? ['-s'] : []), '--no-stdlib'])
        if (needWords) words.push(Number(forgeStats(build, {snap_code_words: positive}).snap_code_words))
        check(exe, build, stripped)
    }
    return words[0] - words[1]
}
function compare(image, check) {
    check([vm, '--no-jit', '--no-autoload', image, '-a'], false, false)
    return both(image, (exe, build, stripped) => check([exe, '--'], true, stripped))
}

function providers() {
    const parse = 'rxparse.cursor.next', invoke = 'rxinvoke.integer', scalar = '.rxinvoke..scalar'
    for (const [id, symbol, provider, result, args, error] of [
        ['core_parse', parse, 'rxparse', '.int', ''],
        ['core_invoke', invoke, 'rxinvoke', scalar, 'value=.int'],
        ['result_conflict', parse, 'rxparse', '.string', '', 'rxparse does not supply compatible callable rxparse.cursor.next'],
        ['argument_conflict', invoke, 'rxinvoke', scalar, 'value=.string', 'rxinvoke does not supply compatible callable rxinvoke.integer'],
        ['identity_conflict', parse, 'rxinvoke', '.int', '', 'rxinvoke does not supply compatible callable rxparse.cursor.next'],
        ['external', 'other.call', 'absent_test_provider', '.int', '', 'required RXPA provider absent_test_provider']
    ]) {
        const name = 'provider_' + id
        const source = fixtures.provider.replaceAll('{symbol}', symbol).replace('{provider}', provider)
            .replace('{result}', result).replace('{args}', args)
        const image = generated(name, source)
        if (error) {
            const exe = join(work, name + ext)
            const build = command([rxforge, '--no-stdlib', '-o', exe, image], aot, work, 2)
            assert(build.stderr.includes(error) && !fs.existsSync(exe), build.detail)
        } else output([forge(image, name, ['--no-stdlib'], aot, work).exe], ['READY'], aot, work)
    }
}

function processResults() {
    for (const name of ['library_only', 'signed_result']) {
        const image = generated(name, fixtures[name])
        const {exe} = forge(image, name)
        for (const argv of [[vm, '--no-autoload', image], [exe], [exe, '--no-jit']]) {
            if (name === 'library_only') {
                assert.match(output(argv, '', aot, iso, 2).stderr, /main\(\) not found/)
            } else {
                output(argv, '', aot, iso, windows ? 0xffffffff : 255)
                output([...argv, ...(argv[0] === vm ? ['-a'] : []), 'arg'], '', aot, iso, windows ? 0xfffffff9 : 249)
            }
        }
    }
}

function clocks() {
    const image = generated('forge_xtime', fixtures.forge_xtime)
    const {exe} = forge(image, 'forge_xtime')
    const month = new Date().getUTCMonth() + 1
    const east = windows ? 'EST5' : (month >= 4 && month <= 10 ? 'EST5EDT,M3.1.0,M12.1.0' : 'EST5EDT,M9.1.0,M6.1.0')
    // Round the observed interval outwards to the host clock granularity.
    const day = 86400e6
    for (const [TZ, standard, wall] of [['UTC0',0,0],[east,18000,windows ? 18000 : 14400]]) {
        for (const argv of [[vm,'--no-jit','--no-autoload',image],[exe]]) {
            const before = Date.now() * 1000 - (windows ? 20000 : 0)
            const result = command(argv, {...aot, TZ}, iso)
            const after = Date.now() * 1000 + (windows ? 20000 : 999)
            const times = result.stdout.replace(/\n$/, '').split('\n')
            assert(times.length === 3 && times.every(n => /^-?\d+$/.test(n)), result.detail)
            const [utc, zone, local] = times.map(Number)
            assert.equal(zone, standard, result.detail)
            for (const [elapsed, offset] of [[utc,0], [local,wall]]) {
                const distance = ((elapsed - before + offset * 1e6) % day + day) % day
                assert(elapsed >= 0 && elapsed < day && distance <= after - before, result.detail)
            }
        }
    }
}

function nativeProviders() {
    fs.mkdirSync(join(iso, 'entries'))
    fs.writeFileSync(join(iso, 'entries/only.entry'), '')
    for (const [name, expected] of [
        ['forge_native_rxpa', ['160']],
        ['forge_native_rxpa_signal', ['INVALID_ARGUMENTS', 'RXFS.LISTDIR expects a path and exposed array', '6', '2', '2']],
        ['forge_native_rxpa_child', ['complete', '41', 'complete', '42', '2']]
    ]) {
        const image = assemble(name)
        output([vm, '--no-jit', image], expected)
        const hot = output([vm, '--jit', image], expected, jit)
        const native = name === 'forge_native_rxpa'
        if (native) stats(hot, {root_calls: positive, deopts: 0})
        const saved = both(image, exe => {
            const run = output([exe], expected)
            if (native) stats(run, {aot_procs: 4, root_calls: positive, deopts: 0, sync_cold: 0})
            if (name === 'forge_native_rxpa_signal') stats(run, {root_calls: positive})
        }, native)
        // Fixed path plus the counted call and its loop, less two anchors.
        if (native) assert.equal(saved, 26 + 16 + 21 - 2)
    }
}

function helpers() {
    for (const [kind, expected, procedures] of [
        ['replay',['42'],3], ['stem',['42'],3], ['values',['84'],2], ['tables',['27','18','41','-1','23','32'],6]
    ]) {
        const image = assemble('forge_helper_' + kind)
        for (const [mode, env] of [['--no-jit', aot], ['--jit', jit]]) {
            const argv = [vm, mode, '--no-autoload', image]
            const run = output(argv, expected, env)
            if (mode === '--jit' && kind !== 'stem') stats(run, {root_calls: positive, deopts: 0})
            if (kind === 'values') output([...argv, '-a', 'bad'], ['caught conversion'], env)
        }
        const saved = both(image, exe => {
            const run = output([exe], expected)
            stats(run, {aot_procs: procedures, root_calls: positive,
                ...(kind === 'stem' ? {deopts: positive} : {deopts: 0, sync_cold: 0})})
            if (kind === 'values') stats(output([exe, '--', 'bad'], ['caught conversion']), {deopts: positive})
        })
        // Count only removable bodies, leaving anchors and replay instructions.
        if (kind === 'replay') assert.equal(saved, 21 + 9 + 37 - 3 - 14)
        if (kind === 'stem') assert.equal(saved, 0)
        if (kind === 'tables') assert.equal(saved, 30 + 6 + 6 + 10 - 4)
        if (kind === 'values') assert(saved >= 64 + 22 - 1)
    }
}

function coldSignals() {
    // Only the bridge shrinks before SIGNAL. The bounded leaf retains ICHKRNG.
    const bridge = 3 + 2 + 4 + 4 + 2 + 2 - 1
    const signals = [
        ['local',0,['42'],1,0,1], ['guard',0,['73'],2,1,1],
        ['relay',30,['payload','FAILURE','payload'],1,1,0], ['deep',0,['1'],131,0,131]
    ]
    const calls = [['branch',0,['payload','42'],1,0,1], ['call',0,['payload','resumed','64'],1,1,0],
        ['trap',0,['payload','resumed','64'],1,1,0]]
    for (const [image, cases, expected] of [[assemble('forge_cold_signal'), signals, bridge + 1],
        [generated('forge_cold_calls', fixtures.forge_cold_calls), calls, 0]]) {
        const removed = compare(image, (runner, forged, stripped) => {
            for (const [mode, code, wanted, root_calls, deopts, sync_cold] of cases) {
                const result = output([...runner, mode], wanted, aot, iso, code)
                if (mode === 'relay') {
                    const shift = stripped ? bridge : 0
                    const sites = Array.from(result.stderr.matchAll(/at module 1 \([^\n]*\) address (\d+) /g), match => Number(match[1]))
                    assert.match(result.stderr, /PANIC: payload \(SIGNAL OTHER\)/)
                    assert.deepEqual(sites, [145-shift,91-shift,stripped ? 42 : 54,11])
                }
                if (forged) stats(result, {root_calls, deopts, sync_cold})
            }
        })
        assert.equal(removed, expected)
    }
}

function rootEntries() {
    const bounded = 8 * 3 + 4 + 2 + 4 + 4 + 2, outer = 3 + 3 + 2 + 4 + 2 + 2
    for (const [name, cases, removed, deopts] of [
        ['init', [[[], ['12','0','73','1','2'],2]], 20-1,0],
        ['metadata', [[[],['6','return'],1]],0,0],
        ['cold', [[[],['42'],1]],0,1],
        ['omitted', [[[],['15','73','10'],2]],18-1,1],
        ['counted', [
            [[], '36 16 69 59 59 61 28 61 40 66 16 43'.split(' '),5],
            [['short'], '36 16 69 59 31 61 28 33 40 66 17 43'.split(' '),7]
        ], 31 + bounded + outer - 3,1]
    ]) {
        const saved = compare(assemble('forge_root_' + name), (runner, forged, stripped) => {
            for (const [args, wanted, root_calls] of cases) {
                const result = output([...runner, ...args], wanted)
                if (forged) stats(result, {root_calls, deopts, ...(name === 'counted' ? {aot_procs: 10} : {})})
            }
            if (stripped && name === 'init')
                stats(output(runner, cases[0][1], {...aot, CREXX_RXVM_JIT: 'off'}), {root_calls: 2})
        })
        assert.equal(saved, removed, name)
    }
}

function strippedPool() {
    const literal = 'forged string--/'.repeat(2048), source = 'unused source++/'.repeat(2048)
    const binary = Buffer.from(Array.from({length: 32768}, (_, i) => i & 255))
    const template = text(join(__dirname, 'rxas/forge_pool_leaf.rxas.in'))
    const leaf = generated('forge_pool_leaf', template.replace('@TEXT@',literal)
        .replace('@BINARY@',binary.toString('hex')).replace('@SOURCE@',source))
    const shared = link('forge_pool_linked', [assemble('forge_pool_main'), leaf])
    const descriptor = name => assemble(name, join(__dirname, name + '.rxas'))
    for (const [image, wanted] of [
        [shared, ['65539','live fallback text']],
        [descriptor('tests_selector_descriptors'), ['PASS: Descriptor Selector Contracts']],
        [descriptor('tests_breakpoint_address'), ["bp-source: say 'target'",'bp-event: 86','bp-symbol: target','breakpoint-tests-passed','target']]
    ]) {
        output([vm,'--no-jit','--no-autoload',image], wanted, aot, work)
        const pools = [], sizes = []
        both(image, (exe, build) => {
            const result = output([exe], wanted)
            if (image === shared) {
                const facts = forgeStats(build, {modules: 2, cpool_scans: 1, snap_pool_bytes: positive})
                pools.push(Number(facts.snap_pool_bytes))
                sizes.push(size(exe))
                stats(result, {aot_procs: 2, root_calls: positive, deopts: 0, sync_cold: 0})
            }
        }, false)
        if (image === shared) {
            const bytes = literal.length + binary.length + source.length
            assert(pools[0] - pools[1] >= bytes && pools[1] < binary.length, 'Retained pool literals ' + pools)
            assert(sizes[0] - sizes[1] >= bytes, 'Duplicated file payload ' + sizes)
        }
    }
}

function faults(runner, forged, stripped) {
    const safe = output([...runner,'catch','safe'], ['38'])
    if (forged) stats(safe, {root_calls: 1, deopts: 0, sync_cold: 0})
    for (const [kind, signal, value] of [['range','OUT_OF_RANGE','-29'], ['overflow','OVERFLOW_UNDERFLOW','-9223372036854775808']]) {
        for (const [mode, wanted, root_calls, deopts] of [['catch',[signal,value],2,1], ['branch',[kind + ' branch'],130,130]]) {
            const result = output([...runner, mode, kind], wanted)
            if (forged) stats(result, {root_calls, deopts})
        }
        const halt = output([...runner,'halt',kind], '', aot, iso, 'failure')
        assert(halt.stderr.includes('(SIGNAL ' + signal + ')'), halt.detail)
        // Driver and bridge keep one anchor each when stripped. Main retains CALL1.
        const callers = Array.from(halt.stderr.matchAll(/called from:\n\s+at module (\d+) \([^\n]*\) address (\d+) /g),
            match => [Number(match[1]),Number(match[2])])
        assert.deepEqual(callers, [[2,stripped ? 1 : 30],[2,stripped ? 0 : 13],[1,81]], halt.detail)
    }
    const panic = output([...runner,'catch','primitive'], '', aot, iso, 'failure')
    assert.match(panic.stderr, /VM ERROR:/)
    assert.match(panic.stderr, /\(OUT_OF_RANGE\)/)
}

function reachability() {
    const chain = assemble('forge_fault_chain')
    for (const [name, modules] of [
        ['table_alias',[assemble('forge_root_table_alias')]], ['task_roots',[assemble('forge_root_task')]],
        ['dispatch_reach',[assemble('forge_dispatch_reach')]], ['fault_reach',[assemble('forge_fault_signals'), chain]],
        ['fault_resume',[assemble('forge_fault_resume'), chain]]
    ]) {
        const image = link(name, modules)
        if (['table_alias','task_roots'].includes(name)) {
            const dump = command([join(dirname(rxas),'rxdas' + ext),'-p',image], aot, iso).stdout
            if (name === 'task_roots') {
                const bindings = [...dump.matchAll(/BINARY 0x(525854420102[0-9a-fA-F]{148})\b/g)]
                assert.equal(bindings.length, 1)
                assert.notEqual(parseInt(bindings[0][1].slice(-8), 16), 0)
            } else {
                const raw = 'BINARY 0x01000c0001000000010000001800000001000000380000006b'
                assert.equal(dump.split('\n').filter(line => line.endsWith(raw)).length, 1)
            }
        }
        const removed = compare(image, (runner, forged, stripped) => {
            if (name === 'fault_reach') return faults(runner, forged, stripped)
            const wanted = {table_alias:['6','71','56'], task_roots:['6'], fault_resume:['5'], dispatch_reach:['538']}
            const result = output(runner, wanted[name])
            if (forged && name === 'task_roots') stats(result, {aot_procs: 3})
            if (forged && name === 'fault_resume') stats(result, {deopts: 3})
            if (forged && name === 'dispatch_reach') stats(result, {root_calls: 10, sync_cold: 0, deopts: 0})
        })
        if (['table_alias','task_roots'].includes(name)) assert.equal(removed, 18 - 1)
        if (name === 'fault_resume') assert.equal(removed, 0)
        if (name === 'dispatch_reach') assert(removed >= 3 + 3 + 2 + 12 + 2 + 22 - 2)
        if (name === 'fault_reach') assert(removed >= 26 + 11 + 49 - 3 - 4)
    }
}

// Read both GNU and BSD extended member names. Check the actual objects
// with V8, including the imports a linkable object must retain.
function wasmMembers(file) {
    const data = fs.readFileSync(file)
    assert.equal(data.toString('ascii', 0, 8), '!<arch>\n')
    const members = []
    let names
    for (let pos = 8; pos < data.length;) {
        const hdr = data.subarray(pos, pos + 60)
        assert.equal(hdr.toString('ascii', 58), String.fromCharCode(96) + '\n')
        const name = hdr.toString('latin1', 0, 16).trimEnd()
        const length = Number(hdr.toString('ascii', 48, 58).trim())
        assert(Number.isSafeInteger(length) && length >= 0 && pos + 60 + length <= data.length)
        let body = data.subarray(pos + 60, pos + 60 + length)
        pos += 60 + length + (length & 1)
        if (name === '/' || name === '/SYM64/') continue
        if (name === '//') { names = body; continue }
        if (/^\/\d+$/.test(name)) assert(names && Number(name.slice(1)) < names.length)
        if (/^#1\/\d+$/.test(name)) body = body.subarray(Number(name.slice(3)))
        members.push(body)
    }
    return members
}
function wasm(image) {
    const archive = join(bin,'librxstdlib_forge_wasm.a')
    if (!isFile(archive)) return
    const object = join(work,'fixture.wasm.o')
    command([rxforge,'--target=wasm32','--emit-obj','-o',object,image], aot)
    const members = wasmMembers(archive)
    assert.equal(members.length, 7)
    for (const bytes of [fs.readFileSync(object), ...members]) {
        assert.equal(bytes.subarray(0,8).toString('hex'), '0061736d01000000')
        assert(WebAssembly.validate(bytes))
        assert(WebAssembly.Module.imports(new WebAssembly.Module(bytes)).length > 0)
    }
}

const noScans = {cpool_scans: 0, modules_digested: 0}
function standardLibrary() {
    if (!hasStdlib || !isFile(crexx)) return
    const stem = join(work, 'stdlib_forge_app'), src = stem + '.rexx'
    fs.writeFileSync(src, fixtures.standardLibrary)
    command([crexx, '--noexec', src])
    assert(isFile(stem + '.rxbin'))
    const vme = output([rxvme,stem + '.rxbin'], ['FORGE_STDLIB_OK=2142'], aot, work)
    const common = {...noScans, batches: 0, root_calls: n => n >= 250}
    stats(vme, {...common, aot_procs: n => n >= 2000})
    command([crexx, '--forge', '--nokeep', '-l', join(bin,'library.rxbin'), src])
    assert(isFile(stem + ext) && !fs.existsSync(stem + '.rxbin'))
    const exe = join(iso, basename(stem) + ext)
    fs.renameSync(stem + ext, exe)
    stats(output([exe], vme.stdout), {...common, aot_procs: n => 400 <= n && n < 1500})
}

function sharedPool() {
    const dir = join(work, 'shared_pool_8mod')
    fs.mkdirSync(dir)
    const modules = [], decls = [], calls = []
    for (let i = 1; i <= 7; ++i) {
        modules.push(generated('sp_m' + i, fixtures.member.replaceAll('{idx}', String(i)), dir))
        decls.push('sp_fn' + i + '() .expose=sp.fn' + i)
        calls.push('    load r4, 1\n    icopy r5, r2\n    call r3, sp_fn' + i + '(), r4\n    iadd r1, r1, r3')
    }
    const main = generated('sp_root', fixtures.root.replace('{decls}', decls.join('\n')).replace('{calls}', calls.join('\n')), dir)
    const image = link('shared8', [main, ...modules], dir)
    const ref = command([vm,'--no-jit','--no-autoload', image])
    assert.match(ref.stdout, /^SHARED_8MOD_OK=/)
    stats(output([vm,'--jit','--no-autoload',image], ref.stdout, jit, work), noScans)
    if (hasStdlib) stats(output([rxvme,'--no-autoload',image], ref.stdout, aot, work), noScans)
    const {exe, build} = forge(image, 'shared8_forged')
    forgeStats(build, {modules: 8, modules_digested: 8, cpool_scans: 1})
    stats(output([exe], ref.stdout), {...noScans, aot_procs: n => n >= 7, root_calls: 140, batches: 0})
    output([exe,'--autoload'], ref.stdout)
}

function stripCases(image, baseline) {
    // 1300 four-word operations exceed the old 4500-word span budget.
    const cliff = generated('span_cliff', fixtures.span_cliff.replace('{big_body}', Array(1300).fill('    iadd r1, r1, 3').join('\n')))
    const expected = command([vm, '--no-jit', '--no-autoload', cliff]).stdout
    assert(expected.includes('CLIFF_OK=39065'), expected)
    const full = forge(cliff,'span_cliff_forged').exe
    const shape = {aot_procs: n => n >= 2, sync_cold: 5, deopts: 0}
    stats(output([full], expected), shape)
    const help = command([rxforge, '-?']).stdout
    assert(help.includes('-s, --strip') && help.includes('Build & Packaging Options :'), help)
    const stripped = join(iso, 'span_cliff_stripped' + ext)
    command([rxforge,'-O2','-s','--no-stdlib','-o',stripped,'--',cliff], aot)
    assert(size(stripped) < size(full))
    stats(output([stripped,'--','-user-arg'], expected), shape)
    const mixed = forge(image,'fixture_nostdlib_unstripped',['-O2','--no-stdlib']).exe
    const mixedStrip = forge(image,'fixture_nostdlib_stripped',['-O2','--strip','--no-stdlib']).exe
    assert(size(mixedStrip) < size(mixed))
    output([mixedStrip], baseline)
    for (const flags of [['--autoload'],['--no-jit'],['--p','dummy_plugin']])
        assert.match(command([stripped,...flags], base, iso, 2).stderr, /built with --strip/)

    if (isFile(rxlink)) {
        const dir = join(work, 'init_strip_2mod')
        fs.mkdirSync(dir)
        const callee = generated('init_callee', fixtures.init_callee, dir)
        const root = generated('init_root', fixtures.init_root, dir)
        const linked = link('init_linked', [root,callee], dir)
        output([forge(linked,'init_strip_forged',['-O2','-s','--no-stdlib']).exe], ['265'])
    }
    // Interpreted caller (>16384 words) reuses the result of a zero-arg factory.
    const pad = Array(3300).fill('    load r5, 1\n    iadd r4, r4, r5').join('\n')
    const huge = generated('huge_interp_0arg_factory', fixtures.huge_interp_0arg_factory.replace('{huge_pad}', pad))
    const exe = forge(huge, 'huge_interp_0arg_stripped', ['-O2','-s','--no-stdlib']).exe
    stats(output([exe], ['3900']), {root_calls: n => n >= 6, deopts: 0})
}

function packageArguments() {
    const stem = join(work, 'pack_arg_check')
    generated('pack_arg_check', fixtures.pack_arg_check)
    const rxcpack = join(bin, 'rxcpack' + ext)
    const config = name => {
        const file = join(bin, 'crexx_native_' + name)
        return isFile(file) ? text(file).trim() : ''
    }
    const cc = config('compiler').split(/\r?\n/)[0]
    if (!windows && isFile(rxcpack) && cc && config('compiler_style') !== 'MSVC' && isFile(join(bin, 'librxvml.a'))) {
        const generatedC = stem + '_c', exe = join(iso, 'pack_arg_check_exe')
        command([rxcpack, '-o', generatedC, stem])
        const decimals = fs.readdirSync(bin).filter(n => n.endsWith('decimal_manual.a')).sort().map(n => join(bin,n))
        const flags = [config('ldflags'), config('libs')].join(' ').split(/\s+/).filter(Boolean)
        command([cc, generatedC + '.c', '-o', exe, '-L' + bin, '-lrxvml', '-lrxpashim', '-lrxvmplugin', '-lrxvmref',
            '-lrxvmmemory', '-lrxbin', '-lplatform', ...decimals, '-ldecnumber', '-lavl_tree', '-lrxpa', '-lm', ...flags])
        for (const option of ['--a','--'])
            output([exe, '--no-autoload', option, '--flag-for-rexx'], ['1','--flag-for-rexx'], base)
    }
    if (isFile(crexx)) command([crexx,'--no-autoload','--a','--version'])
}

function loaderAndObjects(image) {
    // The compiler must use its own adjacent backend even when the working
    // directory contains a good one. A corrupt library gets a loader error.
    const compiler = join(iso, basename(rxforge))
    fs.copyFileSync(rxforge, compiler)
    assert.match(command([compiler,'-o',join(iso,'should_fail'),image], base, bin, 2).stderr, /rxvm_jit_orc/)
    const bad = join(work, 'isolated-corrupt-backend')
    fs.mkdirSync(bad)
    const corrupt = join(bad, basename(rxforge))
    fs.copyFileSync(rxforge, corrupt)
    fs.writeFileSync(join(bad, basename(backend)), 'not-a-valid-shared-object')
    const result = command([corrupt, '--emit-obj', '-o', join(bad,'bad.o'), image], base, bad, 2)
    assert.match(result.stderr, /(?:dlopen|LoadLibrary)\(/)
    for (const [flag, name] of [['--emit-obj','fixture_native.o'],['--emit-lib','libfixture_native.a']]) {
        const file = join(work, name)
        command([rxforge,flag,'-O1','-o',file,image], aot)
        assert(isFile(file) && size(file) > 0, file)
    }
    const dir = join(work,'default output')
    fs.mkdirSync(dir)
    command([rxforge,'--emit-obj','-O1',image], aot, dir)
    assert(isFile(join(dir,'fixture.o')) && size(join(dir,'fixture.o')) > 0)
    const blocker = join(work,'blocker_file')
    fs.writeFileSync(blocker,'regular-file')
    assert.match(command([rxforge,'--emit-obj','-o',join(blocker,'impossible.o'),image], base, work, 2).stderr,
        /ERROR: rxforge failed writing '/)
}

function main() {
    fs.mkdirSync(jit.CREXX_RXVM_JIT_CACHE)
    const image = generated('fixture', fixtures.baseline.replace('{tag}', 'BASELINE_OK'))
    const stem = join(work, 'fixture')
    const ref = command([vm, '--no-jit', '--no-autoload', stem], {...aot, CREXX_RXVM_JIT:'auto'})
    assert(ref.stdout.includes('BASELINE_OK:') && ref.stdout.includes('CONV_OK:1365'), ref.detail)
    assert(!ref.stderr.includes('[rxvm_jit_auto]'), ref.detail)
    for (const retired of ['--compile-aot','--no-native','--native']) command([vm,retired,stem],base,work,2)
    stats(output([vm,'--jit','--no-autoload',stem], ref.stdout, jit, work),
        {procs: n => n >= 4, root_calls: positive, memo_hits: positive})

    const {exe, build} = forge(image,'fixture_forged',[],aot,work)
    assert(build.stderr.includes('[rxforge]') && !fs.existsSync(stem + '.rxnative'), build.detail)
    fs.mkdirSync(iso)
    const standalone = join(iso, basename(exe))
    fs.renameSync(exe, standalone)
    assert.deepEqual(fs.readdirSync(iso), [basename(standalone)])
    const native = {aot_procs: n => n >= 5, batches: 0}
    stats(output([standalone], ref.stdout), {...native, root_calls: positive})
    providers()
    nativeProviders()
    processResults()
    clocks()
    assert(!output([standalone,'--no-jit'], ref.stdout).stderr.includes('[rxvm_jit_auto]'))
    loaderAndObjects(image)
    if (hasArchive('rxlean_forge')) {
        const lean = forge(image, 'fixture_lean', ['--lean'], base)
        stats(output([lean.exe], ref.stdout), native)
    }
    standardLibrary()
    wasm(image)
    helpers()
    coldSignals()
    rootEntries()
    if (isFile(rxlink)) {
        strippedPool()
        reachability()
        sharedPool()
    }
    stripCases(image, ref.stdout)
    packageArguments()
}

try { main() } finally { fs.rmSync(work, { recursive: true }) }
console.log('RXVM_JIT_AOT_PASS|vm=' + basename(vm))

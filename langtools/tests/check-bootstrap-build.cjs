'use strict';

// Exercise the real Level L declarations with instrumented stand-ins.
// The fixture tests scheduling and invalidation. Separate consumers prove
// real-tool byte identity and execution.
const assert = require('node:assert/strict');
const fs = require('node:fs');
const path = require('node:path');
const {tmpdir} = require('node:os');
const {spawnSync} = require('node:child_process');
const {setTimeout: delay} = require('node:timers/promises');
const {parseArgs} = require('node:util');
const read = file => fs.readFileSync(file, 'utf8');

async function tool(name, argv) {
    const option = key => argv[argv.indexOf(key) + 1];
    const suffix = (file, ext) => path.join(path.dirname(file), path.parse(file).name + ext);
    let output;
    if (name === 'rxtvm') output = path.join(path.dirname(argv[0]), 'llsyntax.generated');
    else if (argv.includes('-o')) output = suffix(option('-o'), name === 'rxc' ? '.rxas' : '.rxbin');
    else if (name === 'rxlink') output = suffix(/^OUTPUT (.+)$/m.exec(read(option('-c')))[1], '.rxbin');
    else output = suffix(argv.at(-1), '.rxbin');
    output = path.resolve(output);
    fs.mkdirSync(path.dirname(output), {recursive: true});
    const lock = output + '.busy';
    fs.mkdirSync(lock); // The exclusive marker detects overlapping producers.
    try {
        fs.appendFileSync(process.env.LL_BUILD_EVENTS, JSON.stringify([name, output]) + '\n');
        await delay(200);
        if (name === 'rxtvm') console.log('generated syntax');
        else fs.writeFileSync(output, name + ': ' + path.basename(output) + '\n');
    } finally { fs.rmdirSync(lock); }
}

async function check(work, args) {
    const source = path.resolve(args.source);
    const src = name => path.join(work, 'source', name);
    const out = name => path.join(work, 'build', name);
    const copy = name => {
        fs.mkdirSync(path.dirname(src(name)), {recursive: true});
        fs.copyFileSync(path.join(source, name), src(name));
    };
    const manifest = read(path.join(source, 'langtools/cmake/generator-inputs.cmake'));
    for (const [, name] of manifest.matchAll(/^  (\S+)$/gm)) copy(name);
    for (const name of ['langtools/CMakeLists.txt', 'langtools/cmake/generate.cmake',
        'langtools/cmake/ensure-generated.cmake', 'langtools/bootstrap/prepare-front.cmake',
        'tools/unicode/LevelL.cmake']) copy(name);
    for (const [name, content] of Object.entries({
        'langtools/rxlang.crexx': 'fixture driver\n',
        'langtools/rexx/llfront.crexx': '/* BEGIN FRONTEND READER */\n/* END FRONTEND READER */\n',
        'langtools/rexx/llgenerate.crexx': 'fixture service @LLGENERATE_SOURCE_STAMP@\n',
        'langtools/bootstrap/seed-reader.inc': 'fixture seed\n',
        'langtools/grammar/levell.levell': 'fixture grammar\n',
        'tools/unicode/gennorm2.levell': 'fixture grammar\n',
    })) {
        fs.mkdirSync(path.dirname(src(name)), {recursive: true});
        fs.writeFileSync(src(name), content);
    }
    const declarations = [];
    const quote = s => "'" + s.replaceAll("'", "'\\''") + "'";
    for (const name of ['rxc', 'rxas', 'rxlink', 'rxtvm']) {
        fs.writeFileSync(src(name), '#!/bin/sh\nexec ' + quote(process.execPath) + ' ' +
            quote(__filename) + ' --tool ' + name + ' "$@"\n', {mode: 0o755});
        declarations.push(`add_executable(${name} IMPORTED GLOBAL)
set_target_properties(${name} PROPERTIES IMPORTED_LOCATION "${src(name)}")`);
    }
    fs.writeFileSync(src('CMakeLists.txt'), `cmake_minimum_required(VERSION 3.24)
project(level_l_build_order NONE)
set(CREXX_LEVEL_L_STANDALONE ON)
include("${source}/cmake/CrexxImportRoots.cmake")
include("${source}/cmake/CrexxQaFixtures.cmake")
file(MAKE_DIRECTORY "\${CMAKE_BINARY_DIR}/bin")
if(NOT EXISTS "\${CMAKE_BINARY_DIR}/bin/library.rxbin")
  file(WRITE "\${CMAKE_BINARY_DIR}/bin/library.rxbin" "base library")
endif()
if(NOT EXISTS "\${CMAKE_BINARY_DIR}/bin/rxfnsl.rxbin")
  file(WRITE "\${CMAKE_BINARY_DIR}/bin/rxfnsl.rxbin" "base Level L")
endif()
add_custom_target(library)
add_custom_target(rxfnsl)
${declarations.join('\n')}
if(TEST_LINKER_PAYLOAD)
  set_property(TARGET rxlink PROPERTY CREXX_PACK_INPUT "\${TEST_LINKER_PAYLOAD}")
endif()
add_subdirectory(langtools)
include(tools/unicode/LevelL.cmake)
add_custom_target(consume ALL)
add_dependencies(consume rxlanglib levell_unicode_lexer)
`);
    const events = path.join(work, 'events.jsonl');
    function run(argv, success = true) {
        const result = spawnSync(args.cmake, argv, {encoding: 'utf8', cwd: work, env: {...process.env, LL_BUILD_EVENTS: events}});
        if (result.error) throw result.error;
        const output = result.stdout + result.stderr;
        assert(result.status !== null && (result.status === 0) === success, output.slice(-4000));
        return output;
    }
    const stages = (calls, name) => calls.filter(([tool, file]) => tool === 'rxc' && path.basename(file) === name)
        .map(([, file]) => path.basename(path.dirname(file))).sort();
    function build(expected) {
        fs.writeFileSync(events, '');
        run(['--build', out(''), '--target', 'consume', '--parallel', '8']);
        const lines = read(events).split('\n').filter(Boolean);
        assert.equal(new Set(lines).size, lines.length, 'duplicate producer invocation');
        const calls = lines.map(line => JSON.parse(line));
        if (expected) assert.deepEqual(stages(calls, 'rxlang.rxas'), expected);
        if (expected?.length === 0) assert.deepEqual(calls, []);
        return calls;
    }
    const config = ['-S', src(''), '-B', out('')];
    run([...config, '-G', 'Unix Makefiles', '-DCMAKE_MAKE_PROGRAM=' + args.make]);
    const all = ['L0', 'L1', 'L2'];
    build(all);
    const identity = out('langtools/bootstrap/source/generator.identity');
    const mtime = () => fs.statSync(identity, {bigint: true}).mtimeNs;
    let stamp = read(identity);
    const initial = mtime();
    build([]);
    assert.equal(read(identity), stamp);
    assert.equal(mtime(), initial);

    const l2 = name => out('langtools/bootstrap/L2/' + name);
    for (const missing of ['rxlang-linked.rxbin', 'llsyntax.rxas']) {
        fs.unlinkSync(l2(missing));
        const calls = build();
        assert(fs.statSync(l2(missing)).isFile());
        assert(calls.some(([tool, file]) => tool === 'rxlink' && file === l2('rxlang-linked.rxbin')));
        if (missing === 'llsyntax.rxas') assert(calls.some(([tool, file]) => tool === 'rxas' && file === l2('llsyntax.rxbin')));
        assert(!calls.some(([tool]) => tool === 'rxc'));
    }
    fs.unlinkSync(out('gennorm2_language.rxas'));
    assert.deepEqual(new Set(build().map(([tool]) => tool)), new Set(['rxtvm', 'rxas']));
    build([]);
    for (const [file, data, driver] of [
        [src('langtools/rxlang.crexx'), 'changed fixture driver\n', true],
        [src('lib/rxfnsl/rexx/llregular.crexx'), '\n/* maintained module identity control */\n', false],
        [out('bin/rxfnsl.rxbin'), 'changed pre-L0 artifact identity\n', false],
    ]) {
        await delay(1050); // Preserve Make's one-second filesystem resolution contract.
        fs.appendFileSync(file, data);
        const calls = build(driver ? all : undefined);
        if (!driver) assert.deepEqual(stages(calls, 'llgenerate.rxas'), all);
        assert.notEqual(read(identity), stamp);
        stamp = read(identity);
    }
    const missing = src('lib/rxfnsl/rexx/omitted_stamp_module.crexx');
    fs.writeFileSync(missing, 'new module must be included explicitly\n');
    assert.match(run(config, false), /stamp closure omits maintained module/);
    fs.unlinkSync(missing);
    build([]);

    const prepared = out('langtools/bootstrap/source/llgenerate.crexx');
    const state = () => [read(prepared), read(identity)];
    function prepare() {
        if (fs.existsSync(prepared)) fs.unlinkSync(prepared);
        run(['--build', out(''), '--target', 'levell_generator_source']);
        return state();
    }
    const launcher = src('rxlink');
    const old = state();
    fs.appendFileSync(launcher, '# different standalone producer\n');
    const fallback = prepare();
    assert(fallback[0] !== old[0] && fallback[1] !== old[1]);
    const payload = src('linker.rxbin');
    fs.writeFileSync(payload, 'first packed linker');
    run([...config, '-DTEST_LINKER_PAYLOAD=' + payload]);
    const base = prepare();
    fs.appendFileSync(launcher, '# same payload, other host CPU\n');
    const host = prepare();
    assert(host[0] === base[0] && host[1] !== base[1]);
    fs.writeFileSync(payload, 'changed packed linker');
    const program = prepare();
    assert(program[0] !== host[0] && program[1] !== host[1]);
}

async function main() {
    if (process.argv[2] === '--tool') return tool(process.argv[3], process.argv.slice(4));
    const options = Object.fromEntries(['source', 'work', 'cmake', 'make'].map(key => [key, {type: 'string'}]));
    const {values} = parseArgs({options});
    const work = fs.mkdtempSync(path.join(tmpdir(), 'crexx-build-order-'));
    try { await check(fs.realpathSync(work), values); } finally { fs.rmSync(work, {recursive: true}); }
    console.log('LEVEL_L_BUILD_ORDER|PASS|clean,missing-l2,changed-input,module,foundation,closure,noops,linker');
}
main().catch(error => { console.error(error); process.exitCode = 1; });

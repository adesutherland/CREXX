'use strict';

// Check the real service shape and CLI. The shim only records arguments,
// then executes the generator. No cache behaviour is implemented here.
const assert = require('node:assert/strict');
const fs = require('node:fs');
const path = require('node:path');
const {tmpdir} = require('node:os');
const {execFile, spawnSync} = require('node:child_process');
const {parseArgs, promisify} = require('node:util');
const {values: args} = parseArgs({options: Object.fromEntries(['bin', 'cmake', 'generator', 'make-program', 'service-rxas']
    .map(key => [key, {type: 'string'}]))});
const tool = path.resolve(args.bin, process.platform === 'win32' ? 'rxlang.exe' : 'rxlang');
const wrapper = path.resolve(__dirname, '../cmake/generate.cmake');
const cmake = args.cmake || 'cmake';
const read = fs.readFileSync;
const write = fs.writeFileSync;
const stamp = file => fs.statSync(file, {bigint: true}).mtimeNs;
const start = performance.now();
let commands = 0;
const BASE = `options levell
namespace reuse_cli
name: token = 1
scan: lexer input utf8
  letter: charset = 'a' to 'z' | U+03BB
  word: rule = letter+ then emit name
  spaces: rule = (' ' | U+000A)+ then skip
parse: parser start root backend lr1
  root: rule = name
`;
const CHANGED = BASE.replace('root: rule = name', 'root: rule = name+');

function run([command, ...argv], success = true) {
    commands++;
    const {status, error, stdout, stderr} = spawnSync(command, argv, {maxBuffer: 64 * 1024 * 1024});
    if (error) throw error;
    const diagnostic = [command, ...argv, stdout.subarray(-2000), stderr.subarray(-2000)].join('\n');
    if (success) assert.equal(status, 0, diagnostic);
    else {
        assert(status !== null && status !== 0 && stdout.length + stderr.length > 0, diagnostic);
        assert(!stdout.includes('.globals=') && !stdout.includes('options levelb'), diagnostic);
    }
    return stdout;
}

function serviceShape(file) {
    const text = read(file, 'utf8').replaceAll('\r\n', '\n');
    const headers = [...text.matchAll(/^(\S+)\(\)\s+\.locals=\d+[^\n]*$/gm)];
    const bodies = Object.fromEntries(headers.map((m, i) => [m[1].replace(/^§+/, ''),
        text.slice(m.index + m[0].length, headers[i+1]?.index)]));
    const exports = new Set([...text.matchAll(/^\S+\(\)[^\n]*\.expose=(llgenerate\.\S+)/gm)].map(m => m[1]));
    const methods = `§factory run status error output lexical reused workersused fail line generate
        definitionimage assemblyclasses compiledassembly quoted sourceoperators contextmask emitdata assembly
        asmoperators asmimport asmload asmcall asmquote servicesource serviceassembly asmclass asmheader
        asmwrap asmdefault`.split(/\s+/);
    assert.deepEqual(exports, new Set(methods.map(method => 'llgenerate.request.' + method)));
    assert(bodies['llgenerate.request.§factory'].includes('"source=.binary,?format=.string,?filename=.string,' +
        '?limits=.lllimits..policy,?rxl=.int,?bytes=.int,?lexical=.binary,?workers=.int,?records=.string"'));
    const executable = name => bodies['llgenerate.lexicalbuffer.' + name].split('\n')
        .map(line => line.trim()).filter(line => line && !/^(?:\.|\/\*|\*)/.test(line));
    const [integer, put, ensure] = ['integer', 'put', 'ensure'].map(executable);
    assert(!integer.concat(put).some(line => /^(?:bappend|concat|concatc)\b/.test(line)));
    const sites = (lines, op) => lines.flatMap((line, index) => op(line) ? [index] : []);
    const writes = sites(integer, line => line.startsWith('bseti32 '));
    assert.equal(writes.length, 1);
    const destination = line => line.split(/\s+/)[1].split(',')[0];
    const dest = destination(integer[writes[0]]);
    const data = /^\.meta "llgenerate\.lexicalbuffer\._data"[^\n]*\.attr (\d+)$/m.exec(text)[1];
    const capacity = /^\.meta "llgenerate\.lexicalbuffer\._capacity"[^\n]*\.attr (\d+)$/m.exec(text)[1];
    const linked = register => 'attrlink ' + register + ',a1,' + data;
    const unlinks = (line, reg) => /^unlinkn? /.test(line) && line.slice(line.indexOf(' ') + 1).split(',').includes(reg);
    assert(integer.slice(0, writes[0]).includes(linked(dest)));
    assert(integer.slice(writes[0] + 1).some(line => unlinks(line, dest)));
    const copies = sites(put, line => line.includes('rxfnsb.bincopy()'));
    assert.equal(copies.length, 1);

    function guardedGrowth(lines) {
        const resizes = sites(lines, line => line.startsWith('bresize '));
        assert.equal(resizes.length, 1);
        const resize = resizes[0];
        const dest = destination(lines[resize]);
        const before = lines.slice(0, resize);
        assert(before.includes(linked(dest)));
        assert(lines.slice(resize + 1).includes('unlink ' + dest));
        assert(before.some(line => /^imult [^,]+,[^,]+,2$/.test(line)));
        let bound, store;
        for (let i = resize + 1; i < lines.length; ++i) {
            const line = lines[i];
            if (line.startsWith('attrseti a1,' + capacity + ',') || (bound && line.startsWith('icopy ' + bound + ','))) {
                store = i;
                break;
            }
            const link = /^attrlink (r[0-9]+),a1,(\d+)$/.exec(line);
            if (link?.[2] === capacity) bound = link[1];
            else if (bound && unlinks(line, bound)) bound = undefined;
        }
        assert.notEqual(store, undefined);
        const exit = lines.slice(store + 1).find(line => /^\S+:$/.test(line));
        assert(exit && before.some(line => /^(?:brf|ble) \S+,/.test(line) && destination(line) === exit.slice(0, -1)),
            'growth resize lacked a false-arm bypass');
    }
    guardedGrowth(ensure);
    for (const [lines, writeAt] of [[integer, writes[0]], [put, copies[0]]]) {
        const calls = sites(lines, line => line.includes('llgenerate.lexicalbuffer.ensure()'));
        const resizes = sites(lines, line => line.startsWith('bresize '));
        assert.equal(calls.length + resizes.length, 1);
        assert((calls[0] ?? resizes[0]) < writeAt);
        if (!calls.length) guardedGrowth(lines);
    }
    console.log('LEXICAL_REUSE_SHAPE|exports=30|linked_integer=1|guarded_growth=1|span_copy=1');
}

async function exercise(work) {
    fs.mkdirSync(work);
    const file = name => path.join(work, name);
    const spec = file('language.rxl'), capsule = file('input capsule.bin');
    write(spec, BASE);
    const original = run([tool, spec, '--rxas']);
    assert.deepEqual(run([tool, spec, '--rxas', '--lexer-out', capsule]), original);
    const saved = read(capsule);
    assert(saved.length);
    write(spec, CHANGED);
    const current = run([tool, spec, '--rxas']);
    assert.deepEqual(run([tool, spec, '--rxas', '--lexer-in', capsule]), current);
    assert.notDeepEqual(current, original, 'parser output was reused wholesale');
    assert.deepEqual(run([tool, spec, '--lexer-in', capsule]), run([tool, spec]));
    assert.deepEqual(read(capsule), saved);
    const invalid = file('invalid.rxl'), absent = file('must remain absent.bin');
    write(invalid, 'not a specification');
    run([tool, invalid, '--rxas', '--lexer-out', absent], false);
    assert(!fs.existsSync(absent));
    run([tool, spec, '--graph', '--lexer-in', capsule], false);
    run([tool, spec, '--lexer-in', capsule, '--lexer-in', capsule], false);
    run([tool, spec, '--lexer-out', absent, '--lexer-out', absent], false);
    for (const stream of ['stdin', 'stdout', 'stderr']) for (const option of ['--lexer-in', '--lexer-out'])
        run([tool, spec, '--rxas', option, stream], false);
    run([tool, spec, '--lexer-in', file('missing.bin')], false);
    run([tool, spec, '--lexer-out', file('missing directory/output.bin')], false);
    const originalSource = read(spec);
    for (const options of [['--lexer-out', spec], ['--lexer-in', spec],
        ['--lexer-in', capsule, '--lexer-out', capsule], ['--lexer-out', capsule]])
        run([tool, spec, '--rxas', ...options], false);
    assert.deepEqual(read(spec), originalSource);
    assert.deepEqual(read(capsule), saved);
    for (const [kind, link] of [['symlink', fs.symlinkSync], ['hardlink', fs.linkSync]]) {
        const alias = file(kind + ' source alias.bin');
        try { link(spec, alias); }
        catch (error) {
            if (!['EACCES', 'EPERM', 'ENOTSUP', 'ENOSYS'].includes(error.code)) throw error;
            console.log('LEXICAL_REUSE_CAPABILITY|' + kind + '=unavailable');
            continue;
        }
        for (const option of ['--lexer-out', '--lexer-in']) run([tool, spec, '--rxas', option, alias], false);
        assert.deepEqual(read(spec), originalSource);
    }
    const oversize = file('oversize.bin');
    write(oversize, '');
    fs.truncateSync(oversize, 67108865);
    assert.deepEqual(run([tool, spec, '--rxas', '--lexer-in', oversize]), current);

    const events = file('arguments.jsonl'), shim = file('generator shim.cjs');
    write(shim, `const argv = process.argv.slice(process.argv[2] === '-a' ? 3 : 2);
require('node:fs').appendFileSync(${JSON.stringify(events)}, JSON.stringify(argv) + '\\n');
const result = require('node:child_process').spawnSync(${JSON.stringify(tool)}, argv, {stdio: 'inherit'});
process.exitCode = result.status ?? 1;
`);
    const output = file('generated.rxas'), cache = output + '.lexer', manifest = cache + '.manifest';
    const wrap = [cmake, '-DLEVEL_L_VM=' + process.execPath, '-DLEVEL_L_BYTECODE=' + shim,
        '-DSPEC=' + spec, '-DOUTPUT=' + output, '-DFORMAT=rxas', '-DREUSE_LEXER=ON', '-P', wrapper];
    const observed = () => fs.existsSync(events) ? read(events, 'utf8').trimEnd().split('\n').map(line => JSON.parse(line)) : [];
    function wrapped(expectIn) {
        const before = observed().length;
        run(wrap);
        const rows = observed();
        assert.equal(rows.length, before + 1);
        assert.equal(rows.at(-1).includes('--lexer-in'), expectIn);
        assert(rows.at(-1).includes('--lexer-out') && read(output).equals(current));
        assert(fs.existsSync(cache) && fs.existsSync(manifest));
    }
    wrapped(false);
    const bytes = read(cache), metadata = read(manifest), cacheTime = stamp(cache);
    fs.utimesSync(output, 1700000000, 1700000000);
    const fixed = 1700000000000000000n;
    wrapped(true);
    assert(read(cache).equals(bytes) && stamp(cache) === cacheTime && read(manifest).equals(metadata));
    assert.equal(stamp(output), fixed);
    fs.appendFileSync(cache, 'corrupt');
    wrapped(false);
    assert(read(cache).equals(bytes));
    write(manifest, 'malformed manifest\n');
    wrapped(false);
    fs.unlinkSync(manifest);
    wrapped(false);
    fs.unlinkSync(cache);
    wrapped(false);
    const old = Number(stamp(shim)) / 1e9;
    fs.appendFileSync(shim, '// same behaviour with a changed image identity\n');
    fs.utimesSync(shim, old, old);
    wrapped(false);
    wrapped(true);
    assert.equal(stamp(output), fixed);
    const state = () => [output, cache, manifest].map(file => read(file));
    const prior = state();
    write(spec, 'not a specification');
    run(wrap, false);
    assert.deepEqual(state(), prior);
    write(spec, CHANGED);
    let before = observed().length;
    const results = await Promise.allSettled([1, 2].map(() => promisify(execFile)(cmake, wrap.slice(1))));
    commands += 2;
    for (const result of results) if (result.status === 'rejected') throw result.reason;
    assert.equal(observed().length, before + 2);
    assert.deepEqual(state(), prior);
    assert(!fs.readdirSync(work).some(name => name.startsWith('generated.rxas.stage-')));

    const project = file('build project'), build = file('build'), product = file('build-generated.rxas');
    fs.mkdirSync(project);
    write(path.join(project, 'CMakeLists.txt'), `cmake_minimum_required(VERSION 3.24)
project(lexical_reuse NONE)
add_custom_command(OUTPUT "\${PRODUCT}"
 COMMAND "\${CMAKE_COMMAND}" "-DLEVEL_L_VM=\${HOST_VM}" "-DLEVEL_L_BYTECODE=\${HOST_IMAGE}"
 "-DSPEC=\${SPEC}" "-DOUTPUT=\${PRODUCT}" -DFORMAT=rxas -DREUSE_LEXER=ON -P "\${WRAPPER}"
 DEPENDS "\${SPEC}" "\${HOST_VM}" "\${HOST_IMAGE}" "\${WRAPPER}" VERBATIM)
add_custom_target(generate ALL DEPENDS "\${PRODUCT}")
`);
    const configure = [cmake, '-S', project, '-B', build, '-DPRODUCT=' + product, '-DSPEC=' + spec,
        '-DHOST_VM=' + process.execPath, '-DHOST_IMAGE=' + shim, '-DWRAPPER=' + wrapper];
    if (args.generator) configure.push('-G', args.generator);
    if (args['make-program']) configure.push('-DCMAKE_MAKE_PROGRAM:FILEPATH=' + args['make-program']);
    run(configure);
    const buildOnce = () => run([cmake, '--build', build, '--parallel', '2']);
    buildOnce();
    before = observed().length;
    const warm = buildOnce();
    if (observed().length !== before) {
        const files = [product, spec, process.execPath, shim, wrapper].map(file =>
            [file, fs.existsSync(file) ? stamp(file).toString() : 'missing']);
        throw Error('unexpected regeneration ' + JSON.stringify({before, after: observed().length,
            generator: args.generator, files}) + '\n' + warm.subarray(-12000));
    }
    fs.unlinkSync(product + '.lexer');
    fs.unlinkSync(product + '.lexer.manifest');
    buildOnce();
    assert.equal(observed().length, before, 'missing optional cache forced a product rebuild');

    const identity = file('prepared.identity');
    write(identity, 'a'.repeat(64) + '\n');
    const setting = '-DGENERATOR_IDENTITY=' + identity;
    run([...wrap.slice(0, -2), setting, '-P', wrapper], false);
    const prepared = [cmake, '-DLEVEL_L=' + tool, ...wrap.slice(3, -2), setting, '-P', wrapper];
    run(prepared);
    const beforeManifest = read(manifest), beforeStamp = stamp(output);
    run(prepared);
    assert(read(manifest).equals(beforeManifest) && stamp(output) === beforeStamp);
    write(identity, 'b'.repeat(64) + '\n');
    run(prepared);
    assert(!read(manifest).equals(beforeManifest));
}

async function main() {
    if (args['service-rxas']) serviceShape(args['service-rxas']);
    const dir = fs.mkdtempSync(path.join(tmpdir(), 'crexx-lexical-reuse-'));
    try { await exercise(path.join(dir, 'paths with spaces')); }
    finally { fs.rmSync(dir, {recursive: true}); }
    console.log('LEXICAL_REUSE_CLI|commands=' + commands + '|failures=0|seconds=' + ((performance.now() - start) / 1000).toFixed(3));
}
main().catch(error => { console.error(error); process.exitCode = 1; });

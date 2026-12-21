'use strict';

// Freeze the checked GEN-01 producer, then bind each product to the actual
// predecessor bytes. Remote inputs must first pass the package exchange.
// Only the original two-build invocation can establish fresh convergence.
const fs = require('node:fs');
const path = require('node:path');
const os = require('node:os');
const {spawn} = require('node:child_process');
const {createInterface} = require('node:readline');
const {parseArgs, isDeepStrictEqual} = require('node:util');
const {once} = require('node:events');
const {compatibility} = require('./qa-seed.cjs');
const {sources, hash} = require('./qa-generation-inputs.cjs');

const ROOT = path.resolve(__dirname, '..');
const DRIVER = 'research/level-l/compilers/levelb-generation';
const EXE = process.platform === 'win32' ? '.exe' : '';
const VM = 'bin/rxbvm' + EXE;
const THREADED = 'bin/rxtvm' + EXE;
const MANIFEST = 'generation.json';
const SEED = [VM, 'bin/library.rxbin', 'bin/rxfs.rxplugin', 'bin/contracts/rxfs.rxbin',
    'lib/rxfnsl/rxas/llrxascatalog.crexx', 'langtools/bootstrap/L2/rxlang-linked.rxbin',
    'langtools/rxas/llrxas-linked.rxbin', 'langtools/rxlink/llrxlink-linked.rxbin',
    'langtools/stage1-levelb/rxc-b-linked.rxbin', DRIVER + '/generation.rxbin', DRIVER + '/generation_sources.rxbin'];
const PRODUCTS = ['library', 'rxfnsl', 'rxfnsl-rxas', 'rxfnsl-analysis', 'rxfnsl-rxas-assemble',
    'rxlang', 'llrxc-b', 'llrxas', 'llrxlink'].map(name => 'products/' + name + '.rxbin');
const UNICODE = 'generated/lludata.crexx';
const stat = file => fs.lstatSync(file, {throwIfNoEntry: false});
const json = obj => JSON.stringify(obj, (_, value) => value && typeof value === 'object' && !Array.isArray(value)
    ? Object.fromEntries(Object.entries(value).sort(([a], [b]) => a < b ? -1 : a > b ? 1 : 0)) : value);
const identity = obj => hash(json(obj));

function seedInputs() {
    const system = process.platform === 'win32' ? 'Windows' : os.type();
    const arch = process.arch === 'x64' ? 'x86_64' : process.arch;
    const profile = process.env.CREXX_QA_PROFILE ||
        (system === 'Windows' ? 'windows-msvc' : (system === 'Darwin' ? 'macos-' : 'linux-') + arch);
    return {schema: 2, host: [system, arch, profile], compatibility: compatibility(profile, 'compiler-g0')};
}

function inventory(prefix, stage, produced = false) {
    if (!stat(prefix)?.isDirectory()) throw Error('missing or linked generation prefix');
    const files = {};
    const members = stage === 'G0' && produced
        ? [...SEED, ...(stat(path.join(prefix, THREADED)) ? [THREADED] : [])]
        : fs.readdirSync(prefix, {recursive: true}).map(rel => rel.split(path.sep).join('/'));
    for (const rel of members) {
        if (produced && stage !== 'G0' && rel !== UNICODE && !rel.startsWith('modules/')
            && !(rel.startsWith('products/') && rel.endsWith('.rxbin'))) continue;
        const file = path.join(prefix, rel);
        const member = stat(file);
        if (member?.isDirectory() || rel === MANIFEST) continue;
        if (!member?.isFile() || !member.size) throw Error('missing, linked or empty member ' + rel);
        const data = fs.readFileSync(file);
        if (rel.endsWith('.rxbin') && data.subarray(0, 8).toString() !== 'cReXx008')
            throw Error('wrong RXBIN version in ' + rel);
        files[rel] = hash(data);
    }
    let expected;
    if (stage === 'G0') {
        expected = [...SEED, ...(files[THREADED] ? [THREADED] : [])];
        for (const vm of [VM, THREADED]) if (files[vm]) fs.accessSync(path.join(prefix, vm), fs.constants.X_OK);
        if (files[THREADED] && files[VM] === files[THREADED]) throw Error('expected distinct VM implementations');
    } else {
        const units = Object.keys(files).filter(name => name.startsWith('modules/') && name.endsWith('.rxas'));
        if (units.length < 200) throw Error('incomplete generation modules');
        expected = [...PRODUCTS, UNICODE, ...units, ...units.map(name => name.slice(0, -5) + '.rxbin')];
    }
    if (!isDeepStrictEqual(Object.keys(files).sort(), expected.sort())) throw Error('wrong ' + stage + ' inventory');
    return files;
}

function checked(prefix, stage, inputs, predecessor) {
    const file = path.join(prefix, MANIFEST);
    if (!stat(file)?.isFile()) throw Error('missing ' + stage + ' manifest');
    const info = JSON.parse(fs.readFileSync(file, 'utf8'));
    if (!isDeepStrictEqual(info, {...inputs, generation: stage, predecessor, files: inventory(prefix, stage)}))
        throw Error('changed ' + stage + ' files, source inputs, profile or predecessor');
    return info;
}

class CacheMiss extends Error {}

function priorPackage(...args) {
    try { return checked(...args); }
    catch (error) { throw new CacheMiss(error.message); }
}

function checkBuild(build) {
    const cache = fs.readFileSync(path.join(build, 'CMakeCache.txt'), 'utf8');
    const expected = {CMAKE_BUILD_TYPE: 'Release', CREXX_ENABLE_JIT: 'OFF', ENABLE_PARSER_MODE: 'OFF', ENABLE_LLAMA: 'OFF'};
    const settings = Object.fromEntries([...cache.matchAll(/^([A-Z_]+):(?:BOOL|STRING)=(.*)$/gm)].map(m => [m[1], m[2]]));
    for (const [name, value] of Object.entries(expected)) if (settings[name] !== value)
        throw Error('generation QA profile requires ' + name + '=' + value);
}

function retain(source, output, stage, inputs, predecessor, count) {
    const files = inventory(source, stage, true);
    if (count !== undefined && count !== Object.keys(files).length) throw Error('driver inventory size mismatch');
    fs.mkdirSync(output);
    for (const name of Object.keys(files)) {
        const target = path.join(output, name);
        fs.mkdirSync(path.dirname(target), {recursive: true});
        fs.copyFileSync(path.join(source, name), target);
    }
    fs.writeFileSync(path.join(output, MANIFEST), json({...inputs, generation: stage, predecessor, files}) + '\n');
    return checked(output, stage, inputs, predecessor);
}

function evidenceCount(lines, stage, level, prior) {
    const replay = prior?.stage === stage;
    const fresh = stage === 'G2' && !prior;
    if (stage === 'G0') {
        if (lines.length !== 2 || !lines[0].startsWith('LEVEL_B_GENERATION_PROBE|library/time|OK|seconds=')
            || lines[1] !== 'LEVEL_B_GENERATION_PROBE|PASS') throw Error('failed to establish G0 probe');
        return;
    }
    const mode = fresh ? '' : (replay ? '_REUSE|' : '_PACKAGE|') + stage;
    const marker = 'LEVEL_B_GENERATION' + mode + '|PASS|files=';
    const result = lines.at(-1);
    if (!result?.startsWith(marker)) throw Error('failed to establish ' + marker);
    const count = Number(result.slice(marker.length).split('|')[0]);
    // One RXAS and one RXBIN per module, one RXBIN per final product
    // and a single generated Unicode source.
    const rxas = (count - PRODUCTS.length - 1) / 2;
    if (!Number.isSafeInteger(rxas) || rxas < 200) throw Error('invalid generation inventory size');
    const counts = '|rxas=' + rxas + '|rxbin=' + (rxas + PRODUCTS.length);
    const expected = [];
    if (stage === 'G1' || !replay) {
        expected.push('LEVEL_B_GENERATION_G1_SMOKE|' + path.basename(VM) + '|PASS');
        if (stage === 'G2') expected.push('LEVEL_B_GENERATION_EQUAL|files=' + count + counts);
    }
    if (stage === 'G2') for (const vm of [VM, THREADED])
        expected.push('LEVEL_B_GENERATION_CONSUMER|' + path.basename(vm) + '|PASS');
    expected.push(marker + count + (fresh ? counts + '|opt_level=' + level + '|forged=0' : ''));
    if (!isDeepStrictEqual(lines, expected)) throw Error('missing or inconsistent comparison or consumer evidence');
    return count;
}

async function runDriver(build, work, stage, level, prior) {
    const vm = path.join(build, VM);
    const args = [path.join(build, DRIVER, 'generation.rxbin'), path.join(build, DRIVER, 'generation_sources.rxbin'),
        path.join(build, 'bin/library.rxbin'), path.join(build, 'bin/rxfs.rxplugin'),
        '-a', '--root', ROOT, '--build', build, '--work', work, '--opt-level', String(level), '--vm', vm];
    const threaded = path.join(build, THREADED);
    if (stat(threaded)?.isFile()) args.push('--vm', threaded);
    else if (stage === 'G2') throw Error('G2 qualification requires both rxbvm and rxtvm');
    if (stage === 'G0') args.push('--probe', 'library/time');
    else if (prior || stage === 'G1') {
        args.push('--package=' + stage);
        if (prior) args.push('--reuse-' + prior.stage.toLowerCase() + '=' + prior.dir);
    }
    const evidence = [];
    const child = spawn(vm, args, {stdio: ['ignore', 'pipe', 'inherit']});
    const output = createInterface({input: child.stdout, crlfDelay: Infinity});
    output.on('line', line => {
        console.log(line);
        if (/^LEVEL_B_GENERATION(?:_(?:PROBE|G1_SMOKE|EQUAL|CONSUMER|PACKAGE|REUSE)\||\|(?:PASS|FAIL)\|)/.test(line))
            evidence.push(line.trimEnd());
    });
    const [code, signal] = await once(child, 'close');
    if (code !== 0) throw Error('driver failed: ' + (signal ?? code));
    return evidenceCount(evidence, stage, level, prior);
}

async function produce({generation: stage, build, fresh, output, reuse, g1, g1Output, level},
                       {driver = runDriver, sourceId = sources, seedId = seedInputs} = {}) {
    if (!['G0', 'G1', 'G2'].includes(stage) || ![0, 1, 2].includes(level)) throw Error('invalid generation or level');
    if (fresh && (stage !== 'G2' || reuse || g1)) throw Error('--fresh requires G2 without prior generations');
    if ((g1 && stage !== 'G2') || (stage === 'G2' && reuse && !g1)) throw Error('invalid G1 predecessor');
    if (g1Output && (stage !== 'G2' || reuse || g1 || path.dirname(g1Output) !== path.dirname(output)))
        throw Error('--g1-output requires a full G1/G2 run under a common parent');
    if (stat(output) || (g1Output && (stat(g1Output) || g1Output === output))) throw Error('outputs must be new directories');
    const frozen = seedId();
    const inputs = {schema: 2, opt_level: level, sources: sourceId(ROOT), host: frozen.host};
    fs.mkdirSync(path.dirname(output), {recursive: true});
    const root = fs.mkdtempSync(path.join(path.dirname(output), 'gen-'));
    const work = path.join(root, 'work');
    const result = path.join(root, 'result');
    const retained = path.join(root, 'first');
    try {
        if (stage === 'G0') {
            const current = reuse && priorPackage(reuse, stage, frozen, null);
            if (!reuse && process.env.CREXX_QA_PROFILE) checkBuild(build);
            const seed = retain(reuse || build, result, stage, frozen, null);
            if (reuse && !isDeepStrictEqual(seed, current)) throw Error('seed changed during replay');
            await driver(result, work, stage, level);
            if (!isDeepStrictEqual(checked(result, stage, frozen, null), seed)) throw Error('seed changed during probe');
        } else {
            const seed = checked(build, 'G0', frozen, null);
            let parent = identity(seed);
            let prior, first, current;
            if (g1) {
                first = checked(g1, 'G1', inputs, parent);
                parent = identity(first);
                prior = {stage: 'G1', dir: g1};
            }
            if (reuse) {
                current = priorPackage(reuse, stage, inputs, parent);
                if (stage === 'G2' && !isDeepStrictEqual(current.files, first.files))
                    throw new CacheMiss('cached G1 and G2 outputs differ');
                prior = {stage, dir: reuse};
            }
            const count = await driver(build, work, stage, level, prior);
            if (stage === 'G2' && !g1) {
                first = retain(path.join(work, 'G1'), retained, 'G1', inputs, parent, count);
                parent = identity(first);
            }
            const info = retain(reuse || path.join(work, stage), result, stage, inputs, parent, count);
            if (reuse && !isDeepStrictEqual(info, current)) throw Error('prior package changed during replay');
            if (g1 && !isDeepStrictEqual(checked(g1, 'G1', inputs, identity(seed)), first))
                throw Error('G1 changed during generation');
            if (stage === 'G2' && !isDeepStrictEqual(info.files, first.files))
                throw Error('retained G1 and G2 outputs differ');
            if (!isDeepStrictEqual(checked(build, 'G0', frozen, null), seed)) throw Error('seed changed during generation');
        }
        if (!isDeepStrictEqual(frozen, seedId()) || inputs.sources !== sourceId(ROOT))
            throw Error('source inputs changed during generation');
        if (g1Output) fs.renameSync(retained, g1Output);
        try { fs.renameSync(result, output); }
        catch (error) {
            if (g1Output) fs.renameSync(g1Output, retained);
            throw error;
        }
    } finally { fs.rmSync(root, {recursive: true}); }
    console.log('GENERATION_READY|' + stage + '|' + (reuse ? 'reused' : 'built'));
}

async function main() {
    const options = Object.fromEntries(['generation', 'build', 'output', 'opt-level', 'reuse', 'g1', 'g1-output']
        .map(key => [key, {type: 'string'}]));
    const {values} = parseArgs({options: {...options, fresh: {type: 'boolean'}}});
    for (const key of ['generation', 'build', 'output']) if (!values[key]) throw Error('missing --' + key);
    const level = values['opt-level'] ?? process.env.CREXX_QA_GENERATION_OPT_LEVEL ?? '1';
    if (!/^[012]$/.test(level)) throw Error('expected --opt-level 0, 1 or 2');
    for (const key of ['build', 'output', 'reuse', 'g1', 'g1-output']) if (key in values) values[key] = path.resolve(values[key]);
    await produce({...values, level: Number(level), g1Output: values['g1-output']});
}

module.exports = {produce, inventory, checked, checkBuild, identity, evidenceCount, CacheMiss, runDriver,
                  SEED, THREADED, VM, MANIFEST, PRODUCTS, UNICODE};
if (require.main === module) main().catch(error => {
    process.exitCode = error instanceof CacheMiss ? 3 : 1;
    console.error(process.exitCode === 3 ? 'generation cache miss:' : 'generation failed:', error.message);
});

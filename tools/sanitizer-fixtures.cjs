'use strict';

// Native files stay out of the ordinary production fixture donor. The seal is
// disposable build state, never a substitute for full producer qualification.
const fs = require('node:fs');
const {delimiter, dirname, extname, isAbsolute, join, relative, resolve, sep} = require('node:path');
const {createHash} = require('node:crypto');
const {isDeepStrictEqual: equal, parseArgs} = require('node:util');
const {execFileSync, spawnSync} = require('node:child_process');
const {digest} = require('../scripts/release-archive.cjs');

const CONFIG = 'qa-fixture-config.json';
const MANIFEST = 'qa-fixtures.json';
const ALLOWED = new Set(['.rxbin', '.rxas', '.crexx', '.rexx', '.c', '.qa-output']);
const hash = text => createHash('sha256').update(text).digest('hex');
const read = path => fs.readFileSync(path, 'utf8');
const lines = path => read(path).split(/\r?\n/).filter(Boolean);
const jsonRead = path => JSON.parse(read(path));
const real = path => fs.realpathSync(path);
const file = path => fs.statSync(path, {throwIfNoEntry: false})?.isFile();
const stat = path => fs.lstatSync(path, {throwIfNoEntry: false});
const contained = (root, path) => root === path || path.startsWith(root + sep);
const flags = (cfg, kind) => ['CMAKE_C_FLAGS', 'CMAKE_CXX_FLAGS'].flatMap(k =>
    [cfg[k], cfg[k + '_' + kind]]).join(' ');
const check = (ok, message) => { if (!ok) throw Error(message); };

function atomic(path, write) {
    const parent = dirname(path);
    fs.mkdirSync(parent, {recursive: true});
    const dir = fs.mkdtempSync(join(parent, '.writing-'));
    try {
        const tmp = join(dir, 'entry');
        write(tmp);
        fs.renameSync(tmp, path);
    } finally { fs.rmSync(dir, {recursive: true}); }
}
function jsonWrite(path, value) {
    atomic(path, file => fs.writeFileSync(file, JSON.stringify(value, null, 2) + '\n'));
}
function tracked(name, docs) {
    return name && (docs || !(name.startsWith('docs/') || /\.(?:md|tex|pdf)$/i.test(name))) &&
        !/\.pyc$/i.test(name) && !name.split('/').includes('__pycache__');
}
function git(root, ...args) {
    return execFileSync('git', ['-C', root, ...args], {encoding: 'utf8', maxBuffer: 64 << 20});
}
function sourceFiles(root, docs = true) {
    const names = new Set([...git(root, 'ls-files', '--cached', '--recurse-submodules', '-z').split('\0'),
        ...git(root, 'ls-files', '--others', '--exclude-standard', '-z').split('\0')]);
    const files = {};
    for (const name of [...names].sort()) {
        const path = join(root, name);
        if (tracked(name, docs) && file(path)) files[name] = digest(path);
    }
    return files;
}
function sourceIdentity(root, docs = true) {
    const id = createHash('sha256');
    const files = sourceFiles(root, docs);
    for (const name of Object.keys(files).sort()) id.update(name + '\0' + files[name] + '\n');
    return id.digest('hex');
}
function dependencyIdentity(config) {
    const root = config.DSLSH_SOURCE_DIR;
    return root ? {DSLSH_SOURCE_DIR: {contents: sourceIdentity(root), commit: git(root, 'rev-parse', 'HEAD').trim()}} : {};
}
function normalizedConfig(build, config) {
    const result = {};
    for (let [key, value] of Object.entries(config)) {
        // The same ordinary donor also serves the separate VM-only builds.
        // Owner selection changes which images are copied, not their format.
        if (['CREXX_QA_FIXTURE_TREE', 'CREXX_QA_OWNERS', 'DSLSH_SOURCE_DIR', 'CREXX_BOOTSTRAP_DIR', 'CREXX_QA_HOST_SHA256'].includes(key))
            continue;
        if (/^CMAKE_(C|CXX|EXE_LINKER|SHARED_LINKER|MODULE_LINKER)_FLAGS/.test(key))
            value = value.split(/\s+/).filter(v => v && !['-fsanitize=address', '-fno-omit-frame-pointer'].includes(v)).join(' ');
        result[key] = value.replaceAll(config.CMAKE_BINARY_DIR || build, '<BUILD>').replaceAll(build, '<BUILD>');
    }
    return result;
}
function identity(build) {
    const cfg = jsonRead(join(build, CONFIG));
    return {source: sourceIdentity(cfg.CMAKE_HOME_DIRECTORY, false), configuration: normalizedConfig(build, cfg),
        dependencies: dependencyIdentity(cfg)};
}
function fixtureFiles(build) {
    return lines(join(build, 'qa-fixture-files.txt'));
}
function walk(root, visit, omit = new Set()) {
    for (const entry of fs.readdirSync(root, {withFileTypes: true})) {
        const path = join(root, entry.name);
        if (entry.isDirectory()) {
            if (!omit.has(entry.name)) walk(path, visit, omit);
        } else visit(path, entry);
    }
}
function bootstrapPrefix(cfg) {
    const root = cfg.CREXX_BOOTSTRAP_DIR;
    if (!root) return null;
    const manifest = join(root, 'bootstrap.manifest');
    check(isAbsolute(root) && stat(manifest)?.isFile() && digest(manifest) === cfg.CREXX_QA_HOST_SHA256,
        'bootstrap manifest changed after configuration');
    // Recreate inventory from the trusted root, never open a path supplied by the manifest.
    const expected = lines(manifest).filter(line => line.startsWith('SHA256='));
    const actual = [];
    walk(root, (path, entry) => {
        check(entry.isFile(), 'bootstrap contains a symlink or non-file');
        if (path !== manifest) actual.push('SHA256=' + digest(path) + '  ' + relative(root, path).replaceAll('\\', '/'));
    });
    check(actual.length && equal(actual.sort(), expected.sort()), 'bootstrap products changed after configuration');
    if (cfg.CREXX_QA_PROVIDER_BYTECODE) {
        const images = ['library', 'rxcexits', 'classlib', 'rxfnsg'].map(name =>
            join(cfg.CREXX_QA_PROVIDER_BYTECODE, 'bin', name + '.rxbin'));
        check(images.every(path => stat(path)?.isFile()) && hash(images.map(digest).join(';')) === cfg.CREXX_QA_PROVIDER_SHA256,
            'provider bytecode changed after configuration');
    }
    return root;
}
function producers(root) {
    const suffix = process.platform === 'win32' ? '.exe' : '';
    return Object.fromEntries(['rxc', 'rxas', 'rxlink'].map(tool => {
        const name = 'bin/' + tool + suffix;
        return [name, digest(join(root, name))];
    }));
}
function checkDonor(build, cfg) {
    check(!cfg.CREXX_QA_FIXTURE_TREE && !fs.existsSync(join(build, '.crexx-external-fixtures-used')),
        'a fixture donor must use its original producers');
    check(!flags(cfg, cfg.CMAKE_BUILD_TYPE?.toUpperCase()).includes('-fsanitize='),
        'fixture donor must be an ordinary, uninstrumented build');
}
function fixturePath(root, name) {
    check(!/[\\:\0]/.test(name) && name.split('/').every(part => part && part !== '.' && part !== '..') &&
        ALLOWED.has(extname(name)), 'unaudited fixture name: ' + name);
    const target = join(root, name);
    for (let parent = target; parent !== root; parent = dirname(parent))
        check(!stat(parent)?.isSymbolicLink(), 'linked fixture path: ' + name);
    return target;
}
function checkOwnerInputs(cfg, artifacts) {
    if (cfg.CREXX_QA_OWNERS !== 'ON' || !cfg.CREXX_QA_PROVIDER_BYTECODE ||
        !Object.keys(artifacts).some(name => name.startsWith('tests/san002_'))) return;
    for (const name of ['library.rxbin', 'rxcexits.rxbin']) {
        const host = digest(join(cfg.CREXX_BOOTSTRAP_DIR, 'bin', name));
        check(host === digest(join(cfg.CREXX_QA_PROVIDER_BYTECODE, 'bin', name)) &&
            host === artifacts['tests/imports/san002/' + name], 'missing or mismatched SAN-002 host input: ' + name);
    }
}
function seal(build, packaged) {
    build = real(build);
    const cfg = jsonRead(join(build, CONFIG));
    checkDonor(build, cfg);
    const artifacts = {};
    for (const name of fixtureFiles(build))
        if (file(join(build, name))) artifacts[name] = digest(fixturePath(build, name));
    const value = {schema: 1, identity: identity(build), artifacts, host: cfg.CREXX_QA_HOST_SHA256 || '',
        producers: producers(bootstrapPrefix(cfg) || build)};
    checkOwnerInputs(cfg, artifacts);
    if (packaged) {
        check(equal(artifacts, packaged.files), 'prepared VM fixtures differ from authenticated package');
        value.fixture_package = packaged.key;
    }
    jsonWrite(join(build, MANIFEST), value);
    console.log('Sealed', Object.keys(artifacts).length, 'ordinary generated fixture files. Native files stay separate.');
}
function donor(build) {
    const folder = jsonRead(join(build, CONFIG)).CREXX_QA_FIXTURE_TREE;
    if (!folder) return {};
    const root = real(folder);
    check(!contained(root, build) && !contained(build, root), 'ordinary donor and instrumented build must be disjoint trees');
    const manifest = jsonRead(join(root, MANIFEST));
    check(manifest.schema === 1, 'unsupported ordinary fixture seal');
    return {root, manifest};
}
function changedGitPaths(root, docs = true) {
    const paths = new Set();
    for (const args of [['diff', '--name-only', '-z', 'HEAD'], ['ls-files', '--others', '--exclude-standard', '-z']]) {
        const result = spawnSync('git', ['-C', root, ...args], {encoding: 'utf8'});
        if (!result.status && !result.error)
            for (const name of result.stdout.split('\0')) if (tracked(name, docs)) paths.add(name);
    }
    return {count: paths.size, paths: [...paths].sort().slice(0, 12), truncated: paths.size > 12};
}
function identityMismatchDetails(build, expected, actual, docs = false) {
    const diff = (a = {}, b = {}) => [...new Set([...Object.keys(a), ...Object.keys(b)])]
        .filter(key => !equal(a[key], b[key])).sort();
    const fields = diff(expected, actual);
    const details = ['components=' + fields.join(',')];
    const cfg = jsonRead(join(build, CONFIG));
    if (fields.includes('source')) details.push('source paths=' + JSON.stringify(changedGitPaths(cfg.CMAKE_HOME_DIRECTORY, docs)));
    if (fields.includes('configuration'))
        details.push('configuration keys=' + diff(expected.configuration, actual.configuration).slice(0, 12).join(','));
    for (const key of diff(expected.dependencies, actual.dependencies).slice(0, 12))
        details.push('dependency ' + key + ' fields=' + diff(expected.dependencies?.[key], actual.dependencies?.[key]).join(',') +
            ' paths=' + JSON.stringify(cfg[key] ? changedGitPaths(cfg[key]) : []));
    return details.join('; ');
}
function validate(build, artifacts = false) {
    build = real(build);
    const {root, manifest} = donor(build);
    if (!root) return;
    const expected = manifest.identity;
    for (const candidate of [root, build]) {
        const actual = identity(candidate);
        if (!equal(expected, actual)) throw Error('ordinary fixture source/configuration/dependency mismatch: ' +
            candidate + '; ' + identityMismatchDetails(candidate, expected, actual));
    }
    const cfg = jsonRead(join(root, CONFIG));
    const native = jsonRead(join(build, CONFIG));
    const host = manifest.host || '';
    check(host === (cfg.CREXX_QA_HOST_SHA256 || '') && (!host || host === native.CREXX_QA_HOST_SHA256),
        'ordinary bootstrap identity changed after sealing');
    const producerRoot = bootstrapPrefix(cfg) || root;
    if (native.CREXX_BOOTSTRAP_DIR !== cfg.CREXX_BOOTSTRAP_DIR) bootstrapPrefix(native);
    check(equal(producers(producerRoot), manifest.producers), 'ordinary fixture producer changed after sealing');
    const seal = digest(join(root, MANIFEST));
    jsonWrite(join(build, '.qa-validated-donor.json'), {seal});
    if (!artifacts) return;
    const covered = new Set();
    const receipts = join(build, '.qa-fixture-owners');
    if (fs.existsSync(receipts)) {
        for (const name of fs.readdirSync(receipts).filter(n => n.endsWith('.json'))) {
            const owner = jsonRead(join(receipts, name));
            check(owner.seal === seal, 'copied fixture owner belongs to a different seal');
            for (const name of owner.files) {
                const path = fixturePath(build, name);
                const source = fixturePath(root, name);
                check(file(path) && file(source) && digest(path) === manifest.artifacts[name] &&
                    digest(source) === manifest.artifacts[name], 'missing or changed copied fixture owner member: ' + name);
                covered.add(name);
            }
        }
    }
    for (const name of fixtureFiles(build))
        check(!fs.existsSync(join(build, name)) || covered.has(name), 'fixture lacks an installed owner: ' + name);
    if (manifest.fixture_package)
        check(['values', 'providers'].every(name => covered.has('langtools/tests/sustained-vm/' + name + '-linked.rxbin')),
            'the runtime panel did not consume both packaged sustained VM fixtures');
}
function copyFiles(build, names) {
    build = real(build);
    const {root, manifest} = donor(build);
    check(root && names.length, 'copy requires an external ordinary fixture tree and --files');
    const paths = names.map(name => fixturePath(build, name));
    const receipt = join(build, '.qa-fixture-owners', hash(JSON.stringify(names)) + '.json');
    try {
        const seal = digest(join(root, MANIFEST));
        check(jsonRead(join(build, '.qa-validated-donor.json')).seal === seal,
            'ordinary fixture seal changed during the build');
        const sources = names.map(name => {
            const path = fixturePath(root, name);
            check(file(path) && digest(path) === manifest.artifacts[name], 'missing, partial or changed ordinary fixture: ' + name);
            return path;
        });
        // An owner publishes the complete checked group or removes all outputs.
        for (const [i, path] of paths.entries()) atomic(path, tmp => fs.copyFileSync(sources[i], tmp));
        jsonWrite(receipt, {seal, files: names});
    } catch (error) {
        for (const path of [receipt, ...paths]) if (stat(path)?.isFile()) fs.unlinkSync(path);
        throw error;
    }
}
function runtimePaths(build, runner, paths) {
    build = real(build);
    const {root} = donor(build);
    if (!root) return;
    const providers = (process.env.CREXX_PROVIDER_PATH || '').split(delimiter);
    for (const name of [runner, ...paths, process.env.CREXX_HOME, ...providers].filter(Boolean)) {
        const path = fs.existsSync(name) ? real(name) : resolve(name);
        check(!contained(root, path), 'runtime VM/provider/image path routes to ordinary donor: ' + path);
        check(contained(build, path), 'runtime VM/provider/image path is outside its instrumented tree: ' + path);
        check(fs.existsSync(path), 'runtime VM/provider/image path is missing: ' + path);
    }
}

function nativeFormat(bytes) {
    const magic = bytes.subarray(0, 4).toString('hex');
    if (['!<arch>\n', '!<thin>\n'].includes(bytes.subarray(0, 8).toString())) return true;
    if (['cafebabe', 'cafebabf'].includes(magic)) return true;
    if (magic === '7f454c46' && bytes.length >= 18)
        return [2, 3].includes(bytes[5] === 1 ? bytes.readUInt16LE(16) : bytes.readUInt16BE(16));
    if (['cffaedfe', 'feedfacf', 'cefaedfe', 'feedface'].includes(magic) && bytes.length >= 16)
        return [2, 6, 8].includes(bytes[0] === 0xfe ? bytes.readUInt32BE(12) : bytes.readUInt32LE(12));
    return false;
}
function nativeFile(path) {
    const fd = fs.openSync(path, 'r');
    try {
        const buf = Buffer.alloc(32);
        return nativeFormat(buf.subarray(0, fs.readSync(fd, buf)));
    } finally { fs.closeSync(fd); }
}
function ownedNativeFiles(build) {
    const outputs = new Set();
    walk(build, (path, entry) => {
        if (!entry.name.startsWith('CMakeDetermineCompilerABI_') && file(path) && nativeFile(path))
            outputs.add(path);
    }, new Set(['CompilerIdC', 'CompilerIdCXX', 'CMakeScratch', 'CMakeTmp', '.git', '__pycache__', 'asan-logs']));
    return outputs;
}
function checkVmProducers(build, objects) {
    const tools = ['rxc', 'rxc-b', 'rxc-c', 'rxc-c-legacy', 'rxc-boot', 'rxas', 'rxas-boot', 'rxlink', 'rxdas', 'crexx'];
    // Catch partial compiler builds even when their final archives and
    // launchers were never linked or were removed before the audit.
    const forbidden = new Set([...tools, 'rxclib', 'rxcc_lib', 'rxaslib', 'rxc_boot_lib',
        'rxc_backend_objects', 'rxc_classic_objects', 'rxc_typed_objects'].map(v => v + '.dir'));
    for (const path of objects)
        check(!path.split(sep).some(part => forbidden.has(part)), 'unexpected producer object in VM-only build: ' + path);
    for (const name of tools)
        check(!fs.existsSync(join(build, 'bin', name)), 'unexpected producer executable in VM-only build: ' + name);
}

// Decode the POSIX words generated by CMake. Never invoke a shell just to
// inspect a compilation database, including entries with quoted paths.
function commandWords(text) {
    const words = [];
    let quote = '', word = '';
    for (let i = 0; i < text.length; ++i) {
        const c = text[i];
        if (c === '\\' && quote !== "'") {
            check(i + 1 < text.length, 'incomplete compile command');
            word += text[++i];
        } else if (quote) {
            if (c === quote) quote = '';
            else word += c;
        } else if (c === '"' || c === "'") quote = c;
        else if (/\s/.test(c)) {
            if (word) words.push(word);
            word = '';
        } else word += c;
    }
    check(!quote, 'unterminated compile command');
    if (word) words.push(word);
    return words;
}

function nativeClosure(build, ifSanitized = false, vmOnly = false, ownerPlan = '') {
    build = real(build);
    const cfg = jsonRead(join(build, CONFIG));
    if (ownerPlan) check(!ifSanitized && !vmOnly && cfg.CREXX_QA_FIXTURE_TREE,
        'owner audit requires a dedicated instrumented consumer');
    if (!flags(cfg, cfg.CMAKE_BUILD_TYPE?.toUpperCase()).includes('-fsanitize=address')) {
        if (ifSanitized) return console.log('Ordinary native build. No sanitizer instrumentation claim.');
        throw Error('native instrumentation verification requires an ASan build');
    }
    check(cfg.ENABLE_LLAMA !== 'ON', 'this closure audit does not qualify the optional native-inference configuration');
    check(['Linux', 'Darwin'].includes(cfg.CMAKE_SYSTEM_NAME), 'native closure audit is qualified only on Linux and Apple');
    bootstrapPrefix(cfg);

    // Symbol evidence cannot establish instrumentation of a provider's own
    // translation units. Include nested first-party SDK consumer builds.
    const databases = new Set([join(build, 'compile_commands.json')]);
    const objects = new Set();
    const products = new Set(lines(join(build, 'qa-native-files.txt')));
    walk(build, (path, entry) => {
        if (entry.name === 'compile_commands.json' && !path.split(sep).includes('_deps')) databases.add(path);
        if (entry.name.endsWith('.rxplugin')) products.add(path);
    });
    for (const db of databases) {
        check(file(db), 'native source instrumentation inventory missing: ' + db);
        for (const entry of jsonRead(db)) {
            const args = entry.arguments || commandWords(entry.command);
            const output = entry.output || (args.includes('-o') && args[args.indexOf('-o') + 1]);
            check(output, 'compile command has no owned object: ' + entry.file);
            const path = resolve(entry.directory, output);
            if (!file(path)) continue;
            check(args.includes('-fsanitize=address') && !args.some(v =>
                /^-fno-sanitize=/.test(v) && v.slice(14).split(',').some(x => ['address', 'all'].includes(x))),
                'first-party/native source lacks effective ASan compile flags: ' + entry.file);
            objects.add(real(path));
        }
    }
    check(objects.size, 'empty native source instrumentation inventory');
    const bin = name => join(build, 'bin', name);
    const required = [];
    if (ownerPlan) {
        // A selective component tree need not contain any VM or other producer.
        // Require its declared products and still audit every built dependency.
        const plan = jsonRead(ownerPlan);
        check(plan.profile === 'owners' && Array.isArray(plan.targets), 'invalid native owner plan');
        const pending = new Set(plan.targets);
        for (const row of lines(join(build, 'qa-build-targets.tsv'))) {
            const [name, kind, path] = row.split('\t');
            if (!pending.delete(name)) continue;
            if (name === 'rxvm' || ['EXECUTABLE', 'STATIC_LIBRARY', 'SHARED_LIBRARY', 'MODULE_LIBRARY'].includes(kind)) {
                check(path && file(path) && contained(build, real(path)), 'missing local native owner product: ' + name);
                required.push(path);
            }
        }
        check(!pending.size && required.length, 'incomplete or empty native owner targets');
    } else {
        required.push(bin('rxvm'), bin('rxbvm'), bin('rxtvm'));
        if (vmOnly) {
            checkVmProducers(build, objects);
            if (cfg.CREXX_QA_LLVM_VERSION) required.push(bin('librxvm_jit_orc.so'));
        } else required.push(...['rxc', 'rxas', 'rxlink', 'crexx'].map(bin));
    }
    for (const path of required) {
        check(file(path), 'missing required instrumented native product: ' + path);
        products.add(path);
    }
    if (!ownerPlan || file(bin('rxvm')))
        check([bin('rxbvm'), bin('rxtvm')].filter(file).map(digest).includes(digest(bin('rxvm'))),
            'product rxvm is not the configured instrumented concrete engine');
    for (const path of ownedNativeFiles(build)) products.add(path);
    for (const name of ['crexx_native_cflags', 'crexx_native_ldflags'])
        check(read(bin(name)).includes('-fsanitize=address'), 'driver native child configuration lacks ASan: ' + name);
    const checked = new Set();
    for (const name of [...products].sort()) {
        if (!file(name)) continue; // Unbuilt opt-in products are unqualified.
        const path = real(name);
        if (checked.has(path) || !nativeFile(path)) continue; // Malformed provider fixtures are intentional.
        const result = spawnSync('nm', ['-a', path], {maxBuffer: 128 << 20});
        check(result.status === 0 && result.stdout.includes('asan_init'),
            'native executable/library/provider lacks ASan instrumentation: ' + path);
        checked.add(path);
    }
    check(checked.size && required.every(path => checked.has(real(path))), 'incomplete native instrumentation audit');
    if (ownerPlan) jsonWrite(join(build, '.qa-owners-native-audit.json'),
        {objects: objects.size, products: checked.size, preparation: digest(ownerPlan),
            required: required.map(path => relative(build, path)).sort()});
    if (vmOnly) jsonWrite(join(build, '.qa-vm-native-audit.json'),
        {objects: objects.size, products: checked.size, producers: [], llvm: cfg.CREXX_QA_LLVM_VERSION || ''});
    console.log('Verified ASan flags for', objects.size, 'built native source objects and symbols in',
        checked.size, 'products/provider copies. Optional unbuilt targets are unqualified.');
}

function checkVmDonor(build) {
    const cfg = jsonRead(join(build, CONFIG));
    checkDonor(build, cfg);
    check(cfg.CMAKE_GENERATOR === 'Ninja' && cfg.CMAKE_BUILD_TYPE === 'Debug' &&
        real(cfg.CMAKE_HOME_DIRECTORY) === resolve(__dirname, '..') && real(cfg.CMAKE_BINARY_DIR) === real(build),
        'RXVM preparation requires an ordinary Ninja Debug build of this checkout');
    return cfg;
}

function stageVm(build, fixtures, output) {
    const cfg = checkVmDonor(build);
    const host = bootstrapPrefix(cfg);
    if (!host || !cfg.CREXX_QA_PROVIDER_BYTECODE)
        return console.log('No matching bootstrap and library prefixes. Preparing VM fixtures from source.');
    const pkg = require('../scripts/qa-fixtures.cjs');
    const {sourceKey} = require('../scripts/qa-package.cjs');
    const expected = {schema: 1, configuration: 'Release', key: sourceKey('fixtures'),
        files: pkg.hashes(fixtures, pkg.files), libraries: pkg.hashes(cfg.CREXX_QA_PROVIDER_BYTECODE, pkg.libraries)};
    check(equal(expected, jsonRead(join(fixtures, 'fixtures.json'))) &&
        ['bin/library.rxbin', 'bin/rxcexits.rxbin'].every(name => expected.files[name] === digest(join(host, name))),
        'incompatible VM fixture package or host libraries');
    fs.mkdirSync(output);
    for (const name of pkg.files) {
        fs.mkdirSync(dirname(join(output, name)), {recursive: true});
        fs.copyFileSync(join(fixtures, name), join(output, name));
    }
    jsonWrite(join(output, CONFIG), cfg);
    fs.writeFileSync(join(output, 'qa-fixture-files.txt'), pkg.files.join('\n') + '\n');
    seal(output, expected);
    console.log('Using verified VM fixture package ' + expected.key);
}

function configureVm(build, output, bootstrap, counts, fixtures) {
    const cfg = checkVmDonor(build);
    const cache = Object.fromEntries([...read(join(build, 'CMakeCache.txt')).matchAll(/^(\w+):[^=\r\n]+=(.*)$/gm)]
        .map(([, k, v]) => [k, v]));
    const args = ['-S', cfg.CMAKE_HOME_DIRECTORY, '-B', output, '-G', 'Ninja'];
    const define = (key, value) => args.push('-D' + key + '=' + value);
    const keys = ['CMAKE_C_COMPILER', 'CMAKE_CXX_COMPILER', 'CMAKE_BUILD_TYPE', 'CREXX_QA_IMPORT',
        'CMAKE_OSX_ARCHITECTURES', 'CMAKE_OSX_DEPLOYMENT_TARGET', 'CMAKE_OSX_SYSROOT', 'CREXX_QA_CTEST_JOBS',
        'CREXX_BUILD_COMMIT', 'CREXX_BUILD_TIMESTAMP', 'CREXX_BUILD_CHANNEL', 'CREXX_BUILD_RESEARCH_COMPILERS',
        'CREXX_FORGE_DEBUG_TOOLS', 'CREXX_VM_HANDLER_PANEL', 'CREXX_LEVEL_G_BUILD_JOBS',
        'CREXX_LEVEL_L_LEXER_WORKERS', 'ENABLE_LLAMA', 'ENABLE_PARSER_MODE', 'ENABLE_GTK', 'ENABLE_ODBC',
        'CREXX_QA_PROVIDER_BYTECODE'];
    if (!counts) keys.push('LLVM_DIR', 'zstd_LIBRARY', 'zstd_INCLUDE_DIR');
    for (const key of keys) {
        const value = cfg[key] ?? cache[key];
        if (value && !value.endsWith('-NOTFOUND')) define(key, value);
    }
    if (cfg.DSLSH_SOURCE_DIR) define('DSLSH_LOCAL_DIR', cfg.DSLSH_SOURCE_DIR);
    for (const key of ['CMAKE_C_FLAGS', 'CMAKE_CXX_FLAGS', 'CMAKE_EXE_LINKER_FLAGS',
        'CMAKE_MODULE_LINKER_FLAGS', 'CMAKE_SHARED_LINKER_FLAGS'])
        define(key, ((cfg[key] || '') + ' -fsanitize=address' +
            (key.endsWith('LINKER_FLAGS') ? '' : ' -fno-omit-frame-pointer')).trim());
    define('CREXX_BOOTSTRAP_DIR', bootstrap);
    define('CREXX_QA_RXVM_ONLY', 'ON');
    define('CREXX_ENABLE_JIT', counts ? 'OFF' : 'ON');
    if (counts) define('CREXX_VM_PROFILING', 'ON');
    else define('CREXX_QA_FIXTURE_TREE', fixtures || build);
    execFileSync('cmake', args, {stdio: 'inherit'});
}

module.exports = {CONFIG, MANIFEST, digest, hash, jsonRead, jsonWrite, normalizedConfig, sourceIdentity, dependencyIdentity,
    bootstrapPrefix, checkDonor, checkOwnerInputs, identity, changedGitPaths, identityMismatchDetails, fixtureFiles, validate, seal, copyFiles,
    runtimePaths, nativeFormat, ownedNativeFiles, checkVmProducers, nativeClosure, checkVmDonor,
    stageVm, configureVm, commandWords, sourceFiles};

function main() {
    const command = process.argv[2];
    const options = Object.fromEntries(['build-dir', 'build-jobs', 'profile', 'output', 'bootstrap', 'fixtures',
        'mode', 'build-leaks', 'runner', 'owner-plan'].map(name => [name, {type: 'string'}]));
    for (const key of ['vm-only', 'artifacts', 'if-sanitized', 'files', 'runtime-paths']) options[key] = {type: 'boolean'};
    const {values: args, positionals} = parseArgs({args: process.argv.slice(3), options, allowPositionals: true});
    const build = real(args['build-dir']);
    const need = (...keys) => check(keys.every(key => args[key]), command + ' requires ' + keys.join(', '));
    if (command === 'validate') validate(build, args.artifacts);
    else if (command === 'seal') seal(build);
    else if (command === 'copy') { need('files'); copyFiles(build, positionals); }
    else if (command === 'runtime') { need('runner'); runtimePaths(build, args.runner, positionals); }
    else if (command === 'native') nativeClosure(build, args['if-sanitized'], args['vm-only'], args['owner-plan']);
    else if (command === 'check-vm-donor') checkVmDonor(build);
    else if (command === 'stage-vm') { need('output', 'fixtures'); stageVm(build, args.fixtures, args.output); }
    else if (command === 'configure-vm') {
        need('output', 'bootstrap', 'mode');
        check(['counts', 'runtime'].includes(args.mode), 'unexpected VM mode');
        configureVm(build, args.output, args.bootstrap, args.mode === 'counts', args.fixtures);
    } else if (command === 'prepare') {
        const profile = args.profile || 'full';
        check(['full', 'daily', 'components'].includes(profile), 'unexpected preparation profile');
        const runner = join(__dirname, 'asan-run.sh');
        const cli = ['--build-dir', build, '--phase', 'build', '--profile', profile, '--build-jobs',
            args['build-jobs'] || '4', '--build-leaks', args['build-leaks'] || 'on', '--no-live-tail'];
        execFileSync(runner, cli, {stdio: 'inherit'});
        if (profile === 'full') execFileSync(runner, [...cli, '--build-target', 'qa-prep'], {stdio: 'inherit'});
        seal(build);
    } else throw Error('unexpected fixture command ' + command);
}
if (require.main === module) {
    try { main(); } catch (error) { console.error('sanitizer-fixtures:', error.message); process.exitCode = 1; }
}

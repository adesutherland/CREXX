'use strict';

// A result qualifies only its precise input, preparation and test membership.
// The two VM trees are complementary. Neither can certify the other.
const fs = require('node:fs');
const os = require('node:os');
const {isDeepStrictEqual: equal, parseArgs} = require('node:util');
const {execFileSync} = require('node:child_process');
const {join, relative, resolve} = require('node:path');
const F = require('./sanitizer-fixtures.cjs');
const {digest, hash, jsonRead, jsonWrite} = F;
const check = (ok, msg) => { if (!ok) throw Error(msg); };
const sorted = entries => [...entries].sort();
const minus = (items, other) => new Set([...items].filter(item => !other.has(item)));
const env = keys => Object.fromEntries(keys.map(k => [k, process.env[k] || '']));
const config = build => jsonRead(join(build, F.CONFIG));
const escape = text => text.replace(/[.*+?^${}()|[\]\\]/g, '\\$&');
const BROAD = new Set(['full', 'weekly', 'native', 'affected']);
const COMPONENT = new Set(['daily', 'components']);
const PROFILES = new Set([...BROAD, ...COMPONENT, 'rxvm', 'owners']);
const policy = jsonRead(join(__dirname, 'sanitizer-memory-tests.json'));
const MEMORY_TESTS = new Set(), MEMORY_REGRESSIONS = policy.regressions, MEMORY_REQUIRED = new Set(policy.required);
check(policy.schema === 1, 'unsupported sanitizer membership policy');
for (const panel of Object.values(policy.panels)) {
    check(panel.boundary && Array.isArray(panel.tests), 'invalid memory sanitizer panels');
    for (const test of panel.tests) {
        check(typeof test === 'string' && test && !MEMORY_TESTS.has(test), 'duplicate/invalid memory sanitizer name');
        MEMORY_TESTS.add(test);
    }
}
check(Object.keys(MEMORY_REGRESSIONS).length && Object.values(MEMORY_REGRESSIONS).every(names =>
    names.length && !minus(names, MEMORY_TESTS).size), 'unmapped memory regression');
check(MEMORY_REQUIRED.size && !minus(MEMORY_REQUIRED, MEMORY_TESTS).size, 'unmapped required memory component');

function parseAffected(value = process.env.CREXX_QA_AFFECTED_TESTS) {
    const names = JSON.parse(value || '[]');
    check(Array.isArray(names) && !names.length, 'the fixed memory panel cannot be expanded by affected selection');
    return names;
}
function decide(event, activated, weekday, requested = 'full') {
    if (event === 'tag') return {profile: 'full', reason: 'version tags retain original broad qualification'};
    if (event === 'manual') return {profile: requested, reason: 'explicit manual scope'};
    check(event === 'schedule' && activated, 'scheduled sanitizer cadence is disabled');
    return {profile: 'daily', reason: 'The fixed component memory suite runs every scheduled day.'};
}
function ctestInventory(args) {
    const definitions = JSON.parse(execFileSync('ctest', ['--show-only=json-v1', ...args], {maxBuffer: 256 << 20}));
    const names = new Set(definitions.tests.map(test => test.name));
    check(names.size === definitions.tests.length, 'duplicate CTest names cannot qualify a profile');
    return [definitions, names];
}
const discovery = build => ctestInventory(['--test-dir', build, '-LE', '^performance-measurement$']);
function included(profile, build, pattern = '') {
    if (BROAD.has(profile)) return pattern;
    const names = profileNames(build, profile, undefined, pattern);
    if (pattern && profile !== 'owners') {
        const [, matched] = ctestInventory(['--test-dir', build, '-R', pattern]);
        for (const name of names) if (!matched.has(name)) names.delete(name);
    }
    check(names.size, 'empty memory sanitizer selection');
    return '^(' + sorted(names).map(escape).join('|') + ')$';
}

const EXECUTION = ['ASAN_OPTIONS', 'LSAN_OPTIONS', 'CREXX_QA_BUILD_LEAKS', 'CREXX_QA_PHASE', 'CREXX_QA_AFFECTED_TESTS'];
const ROUTING = ['PATH', 'CREXX_HOME', 'CREXX_PROVIDER_PATH', 'CREXX_LIBRARY_PATH', 'LD_LIBRARY_PATH',
    'DYLD_LIBRARY_PATH', 'CC', 'CXX', 'CFLAGS', 'CXXFLAGS', 'LDFLAGS'];
const host = () => ({system: os.type(), machine: os.machine(), release: os.release(),
    mac_version: process.platform === 'darwin' ? execFileSync('sw_vers', ['-productVersion'], {encoding: 'utf8'}).trim() : ''});
const preparationMode = cfg => cfg.CREXX_QA_FIXTURE_TREE ? 'external-ordinary-fixtures' :
    cfg.CREXX_BOOTSTRAP_DIR ? 'external-bootstrap' : 'original-producers';
const canonical = value => JSON.stringify(value, (key, v) => v && typeof v === 'object' && !Array.isArray(v) ?
    Object.fromEntries(Object.keys(v).sort().map(name => [name, v[name]])) : v);

function resultIdentity(build) {
    const cfg = config(build);
    const value = {source: F.sourceIdentity(cfg.CMAKE_HOME_DIRECTORY), configuration: cfg,
        dependencies: F.dependencyIdentity(cfg), preparation: preparationMode(cfg),
        execution: env([...EXECUTION, 'ImageVersion', 'ImageOS', 'RUNNER_ARCH', 'RUNNER_OS']), host: host(),
        routing: Object.fromEntries(ROUTING.map(k => [k, hash(process.env[k] || '')]))};
    const native = join(build, 'qa-native-files.txt');
    if (fs.existsSync(native)) {
        check(fs.realpathSync(cfg.CMAKE_BINARY_DIR) === fs.realpathSync(build),
            'native inventory belongs to another build directory');
        value.native_products = {};
        for (const name of fs.readFileSync(native, 'utf8').split(/\r?\n/)) {
            if (name && fs.statSync(name, {throwIfNoEntry: false})?.isFile()) {
                const rel = relative(cfg.CMAKE_BINARY_DIR, name);
                check(!rel.startsWith('..'), 'native inventory outside the build');
                value.native_products[rel] = digest(name);
            }
        }
    }
    if (cfg.CREXX_QA_FIXTURE_TREE) {
        const seal = join(cfg.CREXX_QA_FIXTURE_TREE, F.MANIFEST);
        value.donor_seal = digest(seal);
        value.fixture_package = jsonRead(seal).fixture_package || '';
    }
    return value;
}

function canonicalInput(build, profile, execution = env(EXECUTION), nativeOnly = false, pattern = '') {
    const cfg = config(build);
    const source = cfg.CMAKE_HOME_DIRECTORY;
    const replacements = [[resolve(build), '<BUILD>'], [fs.realpathSync(build), '<BUILD>'],
        [cfg.CMAKE_BINARY_DIR || resolve(build), '<BUILD>'], [source, '<SOURCE>'], [fs.realpathSync(source), '<SOURCE>']];
    for (const [key, label] of [['CREXX_QA_FIXTURE_TREE', '<DONOR>'], ['DSLSH_SOURCE_DIR', '<DSLSH>'],
        ['CREXX_BOOTSTRAP_DIR', '<BOOTSTRAP>'], ['CREXX_QA_PROVIDER_BYTECODE', '<PRODUCT>']]) {
        const path = cfg[key];
        if (path) replacements.push([fs.existsSync(path) ? fs.realpathSync(path) : resolve(path), label], [path, label]);
    }
    if (process.env.RUNNER_TEMP) replacements.push([process.env.RUNNER_TEMP, '<RUNNER_TEMP>']);
    replacements.sort(([a], [b]) => b.length - a.length);
    const normalize = value => replacements.reduce((s, [path, label]) => s.replaceAll(path, label), value);
    const derived = new Set(['CREXX_BUILD_TIMESTAMP', 'CREXX_BUILD_COMMIT', 'CREXX_BUILD_DIRTY', 'CREXX_VERSION',
        'CREXX_VERSION_SEMVER', 'CREXX_VERSION_DISPLAY', 'CREXX_VERSION_BUILD_METADATA_EXTRA',
        'CREXX_QA_FIXTURE_TREE', 'DSLSH_SOURCE_DIR']);
    const configuration = Object.fromEntries(Object.entries(cfg).filter(([k]) => !derived.has(k))
        .map(([k, v]) => [k, normalize(v)]));
    const tools = {node: process.version,
        cmake: execFileSync('cmake', ['--version'], {encoding: 'utf8'}).split(/\r?\n/)[0]};
    for (const key of ['CMAKE_C_COMPILER', 'CMAKE_CXX_COMPILER', 'CMAKE_MAKE_PROGRAM'])
        if (cfg[key]) tools[key] = digest(cfg[key]);
    const value = {schema: 2, configuration, tools, dependencies: F.dependencyIdentity(cfg),
        execution: {...execution, CREXX_QA_AFFECTED_TESTS: JSON.stringify(parseAffected(execution.CREXX_QA_AFFECTED_TESTS))},
        host: {...host(), image_version: process.env.ImageVersion || '', image_os: process.env.ImageOS || ''},
        routing: Object.fromEntries(ROUTING.map(k => [k, normalize(process.env[k] || '')]))};
    if (nativeOnly || BROAD.has(profile)) delete value.execution.CREXX_QA_AFFECTED_TESTS;
    else if (process.env.CREXX_QA_PACKAGE_DIGESTS) value.packages = JSON.parse(process.env.CREXX_QA_PACKAGE_DIGESTS);
    if (!nativeOnly) Object.assign(value, {profile: BROAD.has(profile) ? 'broad' : profile,
        preparation: preparationMode(cfg), source: F.sourceIdentity(source)});
    if (!nativeOnly && profile === 'owners') value.owner_tests = sorted(ownerTests(pattern));
    return hash(canonical(value));
}

function rxvmRuntimeTests() {
    const names = minus(policy.panels.vm.tests, new Set(['rxasintoverflowpositive', 'rxasintoverflownegative']));
    const extra = `program_defaults rxvm_metadata_address_index rxasnumericcontextrestoretests
        rxassignalpushpopmarkertests signal_delivery_ownership-rxbvml rxassignaloriginrelaytests
        signal_instruction_errors-rxbvml signal_instruction_errors-rxvml signal_instruction_errors-faults
        rxasinlineentryresumecall counted_call_snapshot retired_native_payload return_retirement
        rxasbctpsignalcontinuation rxparse_cursor_native_boundary rxparse_cursor_byte_units
        rxvml_utf_boundaries rxvm_rxlean_graceful_caps rxvm_parse_core_rxlean
        rxvml_span_callbacks rxvml_context_output`;
    for (const name of extra.split(/\s+/)) names.add(name);
    for (const vm of ['rxbvm', 'rxtvm']) {
        for (const prefix of ['sustained_vm_values_', 'sustained_vm_providers_', 'rxvm_copy_cow_and_bytecopy_', 'rxvm_parse_core_'])
            names.add(prefix + vm);
        for (const workers of [1, 8]) names.add('rxvm_churn_' + vm + '_w' + workers);
    }
    return names;
}
function dailyPanels() {
    const runtime = rxvmRuntimeTests();
    const setup = 'sanitizer_fixture_integrity';
    return {'rxvm-counts': new Set([setup, 'rxvm_dispatch_coverage']),
        'rxvm-runtime': new Set([setup, ...runtime]), components: minus(MEMORY_TESTS, runtime)};
}
// Only accept the planner's canonical literal alternatives. These name whole
// owner panels before CTest adds setup and cleanup for their fixtures.
function ownerTests(pattern = '') {
    const allowed = dailyPanels().components;
    const tokens = new Set(pattern.slice(2, -2).split('|'));
    const names = new Set([...allowed].filter(name => tokens.has(escape(name))));
    check(names.size && pattern === '^(' + sorted(names).map(escape).join('|') + ')$',
        'owners requires exact anchored component names from qa-owner-asan.cjs');
    const controls = policy.panels.assurance.tests;
    check(names.size > controls.length && controls.every(test => names.has(test)),
        'owners requires assurance controls and a native test panel');
    for (const [id, panel] of Object.entries(policy.panels)) {
        if (id === 'vm') continue; // Remaining non-runtime VM cases belong to the assembler.
        const tests = id === 'assembler' ? [...panel.tests, ...policy.panels.vm.tests] : panel.tests;
        const component = tests.filter(test => allowed.has(test));
        if (component.some(test => names.has(test)))
            check(component.every(test => names.has(test)), 'incomplete owner panel: ' + id);
    }
    return names;
}
function combined(counts, runtime, components) {
    const baseline = (components ?? runtime).identity;
    const llvm = baseline.configuration.CREXX_QA_LLVM_VERSION;
    const host = runtime.identity.configuration.CREXX_QA_HOST_SHA256;
    check(llvm && host && ['', host].includes(baseline.configuration.CREXX_QA_HOST_SHA256),
        'daily assurance needs production LLVM and a matching ordinary bootstrap');
    const panels = dailyPanels();
    const results = {'rxvm-counts': counts, 'rxvm-runtime': runtime};
    if (components) results.components = components;
    const sizes = {}, native_audit = {};
    for (const [name, result] of Object.entries(results)) {
        const expected = panels[name], identity = result.identity, cfg = identity.configuration;
        check(expected.size && result.complete === true && result.scope === name && result.executed === expected.size &&
            equal(result.selected, sorted(expected)), 'incomplete daily sanitizer panel: ' + name);
        for (const key of ['source', 'dependencies', 'host', 'execution', 'routing'])
            check(equal(identity[key], baseline[key]), 'mixed daily sanitizer inputs: ' + name);
        for (const key of ['CREXX_QA_PROVIDER_SHA256', 'CREXX_BUILD_COMMIT', 'CREXX_BUILD_TIMESTAMP',
            'CMAKE_C_COMPILER', 'CMAKE_CXX_COMPILER', 'CMAKE_SYSTEM_PROCESSOR', 'CMAKE_BUILD_TYPE'])
            check(cfg[key] === baseline.configuration[key], 'mixed daily sanitizer configuration: ' + key);
        const counter = name === 'rxvm-counts';
        check(cfg.CREXX_VM_PROFILING === (counter ? 'ON' : 'OFF') &&
            cfg.CREXX_QA_LLVM_VERSION === (counter ? '' : llvm) &&
            (name === 'components' || cfg.CREXX_QA_HOST_SHA256 === host) &&
            identity.preparation === (counter ? 'external-bootstrap' : 'external-ordinary-fixtures'),
            'unexpected daily sanitizer configuration: ' + name);
        sizes[name] = expected.size;
        if (name !== 'components') {
            const audit = result.vm_native_audit;
            check(audit?.objects > 0 && audit.products > 0 && equal(audit.producers, []) &&
                audit.llvm === cfg.CREXX_QA_LLVM_VERSION, 'missing or inconsistent VM-only native audit: ' + name);
            native_audit[name] = audit;
        }
    }
    const receipt = {complete: true, scope: components ? 'daily' : 'vm-only', panels: sizes,
        executed: Object.values(sizes).reduce((a, b) => a + b), fixture_package: runtime.identity.fixture_package || '',
        host_manifest: host, provider_images: baseline.configuration.CREXX_QA_PROVIDER_SHA256 || '', native_audit};
    if (components) Object.assign(receipt, {reusable_input_key: components.reusable_input_key,
        native_configuration_key: components.native_configuration_key});
    return receipt;
}
const combinedDaily = (components, counts, runtime) => combined(counts, runtime, components);
const combinedVm = (counts, runtime) => combined(counts, runtime);

const props = test => Object.fromEntries(test.properties.map(item => [item.name, item.value]));
const list = value => typeof value === 'string' ? value.split(';').filter(Boolean) : value || [];
function profileNames(build, profile, definitions = discovery(build)[0], pattern = '') {
    const properties = new Map(definitions.tests.map(test => [test.name, props(test)]));
    let kept = new Set(properties.keys());
    if (profile === 'daily') kept = new Set([...kept].filter(name => MEMORY_TESTS.has(name)));
    if (profile === 'components') kept = dailyPanels().components;
    if (profile === 'owners') kept = ownerTests(pattern);
    if (profile === 'rxvm') kept = config(build).CREXX_VM_PROFILING === 'ON' ?
        new Set(['rxvm_dispatch_coverage']) : rxvmRuntimeTests();
    const missing = minus(kept, properties);
    check(!missing.size, 'missing ' + (profile === 'rxvm' ? 'RXVM feature' : 'native component') +
        ' checks: ' + sorted(missing).join(', '));
    for (;;) {
        const required = new Set([...kept].flatMap(name => list(properties.get(name).FIXTURES_REQUIRED)));
        const size = kept.size;
        for (const [name, p] of properties)
            if ([...list(p.FIXTURES_SETUP), ...list(p.FIXTURES_CLEANUP)].some(v => required.has(v))) kept.add(name);
        if (size === kept.size) return kept;
    }
}
function preparationPlan(build, profile, pattern = '') {
    check(COMPONENT.has(profile) || profile === 'rxvm' || profile === 'owners',
        'selective preparation is reserved for runtime scopes');
    const [definitions] = discovery(build);
    const selected = profileNames(build, profile, definitions, pattern);
    const targets = new Map();
    for (const line of fs.readFileSync(join(build, 'qa-build-targets.tsv'), 'utf8').split(/\r?\n/).filter(Boolean)) {
        const [name, kind] = line.split('\t');
        check(kind && !targets.has(name), 'invalid or duplicate configured build target: ' + name);
        targets.set(name, kind);
    }
    const required = preparationTargets(profile, definitions, selected, targets, config(build));
    return {profile, selected: sorted(selected), targets: sorted(required), configuration: F.identity(fs.realpathSync(build)),
        ...(profile === 'owners' ? {pattern} : {})};
}
function preparationTargets(profile, definitions, selected, targets, cfg, execution = env(EXECUTION)) {
    check(cfg.CREXX_QA_OWNERS !== 'ON' || profile === 'owners', 'owner-only tree cannot qualify other sanitizer profiles');
    const required = new Set(profile === 'owners' ? [] : ['rxvm', 'rxbvm', 'rxtvm']);
    const donor = profile === 'owners' && cfg.CREXX_QA_OWNERS === 'ON' && cfg.CREXX_BOOTSTRAP_DIR && !cfg.CREXX_QA_FIXTURE_TREE;
    for (const test of definitions.tests) {
        if (!selected.has(test.name)) continue;
        const p = props(test);
        const declared = list((profile === 'rxvm' ? p.CREXX_RXVM_PREP_TARGETS : p.CREXX_DAILY_PREP_TARGETS) ?? p.CREXX_PREP_TARGETS);
        check(declared.length || [true, 1, 'TRUE', 'ON', '1'].includes(p.CREXX_PREP_NONE),
            'selected tests have no declared prerequisite owner: ' + test.name);
        for (const name of declared) {
            // A sealed launcher input is sufficient. Build the instrumented
            // executable only on the receiver, including the two SAN-002 VMs.
            if (donor && policy.panels.vm_regressions.tests.includes(test.name) && ['rxbvm', 'rxtvm'].includes(name)) continue;
            if (donor && ['rxlink', 'rxas', 'rxdas'].includes(name)) required.add('ll' + name + '_bytecode');
            else required.add(name);
        }
    }
    if (COMPONENT.has(profile)) {
        for (const [name, kind] of targets) if (['MODULE_LIBRARY', 'SHARED_LIBRARY'].includes(kind)) required.add(name);
        for (const name of ['rxc', 'rxas', 'rxlink', 'crexx', 'library', 'classlib', 'rxfnsc', 'rxfnsg']) required.add(name);
    } else if (profile === 'owners') {
        check(required.size, 'empty native owner prerequisite plan');
        if (donor) {
            // A host command takes the place of a local producer in the
            // ordinary graph. These panels also use the resulting bytecode
            // inside other native tools on the instrumented side.
            const needs = panel => policy.panels[panel].tests.some(name => selected.has(name));
            const compiler = needs('compiler'), precomp = needs('native_precomp'), providers = needs('providers');
            if (compiler || precomp || providers) required.add('rxc_b_bytecode');
            if (compiler || providers) required.add('rxlanglib');
            if (compiler || precomp) required.add('llrxas_bytecode').add('llrxlink_bytecode');
            if (providers) required.add('classlib_native').add('rexxscript');
        }
        if (execution.CREXX_QA_PHASE === 'full')
            check(cfg.CREXX_QA_FIXTURE_TREE && supported(cfg, execution),
                'owners requires ASan with an ordinary fixture donor and supported leak settings');
        // The ordinary seal hashes all three producers, including for a panel
        // that only needs one. An installed bootstrap already supplies them.
        if (!cfg.CREXX_QA_FIXTURE_TREE && !cfg.CREXX_BOOTSTRAP_DIR)
            for (const name of ['rxc', 'rxas', 'rxlink']) required.add(name);
    } else check(!['rxc', 'rxas', 'rxlink', 'crexx'].some(name => required.has(name)), 'RXVM tests need the installed bootstrap host tools');
    for (const name of required) check(targets.has(name) && !['all', 'ALL', 'qa-prep', 'qa-prep-all'].includes(name),
        'invalid selected prerequisite targets: ' + name);
    check(selected.size, 'empty selected prerequisite plan');
    return required;
}

function checkExecution(tests) {
    const blocked = tests.filter(test => !test.command?.length ||
        test.command.some(arg => /(?:^|[\s=\\/])python(?:\d+(?:\.\d+)*)?(?:\.exe)?(?:\s|$)|\.py(?:\s|$)/i.test(arg)));
    check(!blocked.length, 'unavailable or unsupported sanitizer test commands: ' +
        blocked.map(test => test.name).join(', '));
}
function inventory(build, profile, args, output, preparation, pattern = '') {
    check(config(build).CREXX_QA_OWNERS !== 'ON' || profile === 'owners', 'owner-only tree cannot qualify other sanitizer profiles');
    const [universeDefinitions, universe] = discovery(build);
    const [definitions, selected] = ctestInventory(args);
    check(selected.size, 'empty sanitizer selection');
    if (process.env.CREXX_NATIVE_QA === 'ON' || profile === 'owners') {
        checkExecution(definitions.tests);
        const limited = universeDefinitions.tests.filter(test => Number(props(test).TIMEOUT) > 0);
        check(!limited.length, 'positive CTest deadlines in sanitizer configuration: ' +
            limited.map(test => test.name).join(', '));
    }
    if (profile === 'daily') {
        const missing = minus([...MEMORY_REQUIRED, ...Object.values(MEMORY_REGRESSIONS).flat()], universe);
        check(!missing.size, 'required memory contracts are missing from discovery: ' + sorted(missing).join(', '));
    }
    const prepared = preparation ? jsonRead(preparation) : null;
    if (preparation) check(equal(prepared, preparationPlan(build, profile, pattern)), 'selected prerequisite build does not match current inputs');
    const expected = sorted(profileNames(build, profile, universeDefinitions, pattern));
    if (profile === 'owners') check(prepared && equal(expected, sorted(selected)) && equal(expected, prepared.selected),
        'owner selection does not match the entire prepared panel');
    jsonWrite(output, {profile, universe: sorted(universe), selected: sorted(selected),
        profile_selected: expected,
        affected_tests: COMPONENT.has(profile) ? parseAffected() : [], identity: resultIdentity(build),
        selected_definitions: definitions.tests, daily_preparation: prepared,
        reusable_input_key: canonicalInput(build, profile, undefined, false, pattern),
        native_configuration_key: canonicalInput(build, 'full', undefined, true)});
    console.log(profile, 'selected', selected.size, 'of', universe.size, 'non-measurement CTests');
}

// Consume CTest's JUnit vocabulary. Reject malformed, truncated and unknown
// records instead of treating a matched test name as evidence of execution.
function junitCases(xml) {
    const cases = [];
    const stack = [];
    let current, closed = false;
    function decode(text) {
        return text.replace(/&(amp|lt|gt|quot|apos|#\d+|#x[0-9A-Fa-f]+);/g, (_, item) =>
            item.startsWith('#') ? String.fromCodePoint(Number(item.slice(1).replace(/^x/, '0x'))) :
                {amp: '&', lt: '<', gt: '>', quot: '"', apos: "'"}[item]);
    }
    const tokens = /<\?xml[^>]*\?>|<!\[CDATA\[[\s\S]*?\]\]>|<\/?[\w-]+(?:\s+[^<>]*?)?\/?>|[^<]+/gy;
    let pos = 0, token;
    while ((token = tokens.exec(xml))) {
        pos = tokens.lastIndex;
        const text = token[0];
        if (text.startsWith('<?xml')) { check(stack.length === 0 && !closed, 'unexpected XML declaration'); continue; }
        if (!text.startsWith('<') || text.startsWith('<![CDATA[')) {
            if (current) current.text += text.startsWith('<!') ? text.slice(9, -3) : decode(text);
            else check(!text.trim(), 'unexpected JUnit text');
            continue;
        }
        const [, slash, tag] = /^<(\/?)([\w-]+)/.exec(text);
        if (!slash) {
            const parent = stack.at(-1);
            check(!closed && (!parent ? ['testsuite', 'testsuites'].includes(tag) :
                parent === 'testsuites' ? tag === 'testsuite' :
                parent === 'testsuite' ? ['testcase', 'properties'].includes(tag) :
                parent === 'testcase' ? ['system-out', 'system-err', 'properties'].includes(tag) :
                parent === 'properties' && tag === 'property'),
            'failed or unexecuted tests cannot qualify sanitizer assurance: ' + tag);
            if (tag === 'testcase') {
                const name = text.match(/\sname=(["'])(.*?)\1/)?.[2];
                check(name && !/\bstatus=["'](?:notrun|disabled|skipped)/i.test(text), 'invalid or unexecuted JUnit case');
                current = {name: decode(name), text: ''};
            }
            stack.push(tag);
        }
        if (slash || text.endsWith('/>')) {
            check(stack.pop() === tag, 'mismatched JUnit end tag');
            if (tag === 'testcase') {
                // PASS_REGULAR_EXPRESSION can mask a late process-exit report.
                const diagnostic = /^\s*(?:==[0-9]+==)?(?:(?:ERROR|SUMMARY): (?:AddressSanitizer|LeakSanitizer):|AddressSanitizer:(?:DEADLYSIGNAL| CHECK failed)|LeakSanitizer has encountered a fatal error)/m;
                check(!diagnostic.test(current.text), 'sanitizer diagnostic in CTest output: ' + current.name);
                cases.push(current);
                current = null;
            } else if (current) current.text += '\n';
            if (!stack.length) closed = true;
        }
    }
    check(pos === xml.length && closed && cases.length, 'empty or malformed CTest execution');
    return cases;
}

function supported(cfg, execution) {
    const mode = cfg.CMAKE_BUILD_TYPE?.toUpperCase();
    const flags = ['CMAKE_C_FLAGS', 'CMAKE_CXX_FLAGS'].flatMap(k => [cfg[k], cfg[k + '_' + mode]]).join(' ');
    const options = [execution.ASAN_OPTIONS, execution.LSAN_OPTIONS].join(':').split(':');
    if (!flags.includes('-fsanitize=address') || execution.CREXX_QA_PHASE !== 'full' ||
        options.some(v => /^(?:(halt_on_error|leak_check_at_exit)=(0|false)|exitcode=0|suppressions=.*)$/.test(v))) return false;
    return cfg.CMAKE_SYSTEM_NAME === 'Darwin' || (cfg.CMAKE_SYSTEM_NAME === 'Linux' &&
        execution.ASAN_OPTIONS.split(':').includes('detect_leaks=1') && execution.CREXX_QA_BUILD_LEAKS === 'on' &&
        !options.some(v => /^detect_leaks=/.test(v) && v !== 'detect_leaks=1'));
}

function checkOwnerReceipt(before, names, plan, audit, preparationDigest) {
    check(audit.objects > 0 && audit.products > 0 && audit.required?.length &&
        audit.preparation === preparationDigest, 'missing or inconsistent native owner audit');
    check(supported(before.identity.configuration, before.identity.execution) &&
        before.identity.preparation === 'external-ordinary-fixtures' && equal(before.daily_preparation, plan) &&
        equal(before.profile_selected, plan.selected) && equal(sorted(names), plan.selected),
        'incomplete or unsupported owner qualification');
}

function complete(build, selection, junit, output) {
    const before = jsonRead(selection);
    F.validate(build, true);
    const after = resultIdentity(build);
    const {native_products: products = {}, ...original} = before.identity;
    const {native_products: now = {}, ...inputs} = after;
    if (!equal(original, inputs) || Object.keys(products).some(name => products[name] !== now[name]))
        throw Error('source/configuration/dependency/preparation/native inputs changed during qualification; ' +
            F.identityMismatchDetails(build, before.identity, after, true));
    const cases = junitCases(fs.readFileSync(junit, 'utf8'));
    const names = new Set(cases.map(c => c.name));
    check(cases.length === names.size && equal(sorted(names), sorted(before.selected)),
        'incomplete CTest execution does not match the selected names');
    const cfg = before.identity.configuration, execution = before.identity.execution;
    const valid = supported(cfg, execution), profile = before.profile;
    const component = COMPONENT.has(profile);
    const affected = parseAffected(execution.CREXX_QA_AFFECTED_TESTS);
    const full = equal(sorted(names), sorted(before.universe));
    let scope = full && valid && BROAD.has(profile) && before.identity.preparation === 'original-producers' ?
        'broad' : 'focused';
    if (component) {
        check(equal(before.affected_tests || [], affected), 'affected daily names are not bound to the execution policy');
        const expected = profileNames(build, profile);
        check(equal(new Set(before.profile_selected), expected), 'canonical daily fixture scope changed during qualification');
        if (equal(names, expected) && valid) {
            check(equal(before.daily_preparation, preparationPlan(build, profile)),
                'daily assurance requires the exact completed selected prerequisite build');
            scope = profile;
        }
    }
    if (profile === 'rxvm' && execution.CREXX_QA_PHASE === 'full') {
        check(valid && equal(names, profileNames(build, profile)) && equal(before.daily_preparation, preparationPlan(build, profile)),
            'incomplete or unsupported RXVM feature execution');
        scope = cfg.CREXX_VM_PROFILING === 'ON' ? 'rxvm-counts' : 'rxvm-runtime';
        before.vm_native_audit = jsonRead(join(build, '.qa-vm-native-audit.json'));
        if (scope === 'rxvm-counts') console.log(cases.find(c => c.name === 'rxvm_dispatch_coverage').text.trim());
    }
    if (profile === 'owners') {
        const plan = preparationPlan(build, profile, before.daily_preparation?.pattern);
        const prepared = join(build, '.qa-owners-preparation.json');
        const audit = jsonRead(join(build, '.qa-owners-native-audit.json'));
        check(equal(jsonRead(prepared), plan), 'owner preparation changed during qualification');
        checkOwnerReceipt(before, names, plan, audit, digest(prepared));
        before.owner_native_audit = audit;
        scope = 'owners';
    }
    const key = hash(canonical({profile, identity: after, definitions: before.selected_definitions || []}));
    jsonWrite(output, {...before, identity: after, scope, complete: true, executed: names.size, qualified_input_identity: key});
    console.log('Qualified', scope, 'scope with', names.size, 'executed and', after.preparation);
}

function main() {
    const command = process.argv[2];
    const raw = process.argv.slice(3);
    const extra = raw.includes('--') ? raw.splice(raw.indexOf('--')).slice(1) : [];
    const options = Object.fromEntries(['profile', 'build-dir', 'output', 'selection', 'verify-plan', 'preparation-plan',
        'junit', 'leaks', 'build-leaks', 'event', 'activated', 'weekday', 'regex'].map(k => [k, {type: 'string'}]));
    const {values: args} = parseArgs({args: raw, options});
    const profile = args.profile || 'full', build = args['build-dir'];
    check(PROFILES.has(profile), 'unknown sanitizer profile');
    for (const name of ['leaks', 'build-leaks', 'activated'])
        check([undefined, 'on', 'off'].includes(args[name]), 'invalid ' + name);
    if (command === 'key' || command === 'native-key') {
        const options = (process.env.ASAN_OPTIONS || '').split(':').filter(x => x && !x.startsWith('detect_leaks='));
        const execution = {ASAN_OPTIONS: ['detect_leaks=' + (args.leaks === 'off' ? '0' : '1'), ...options].join(':'),
            LSAN_OPTIONS: process.env.LSAN_OPTIONS || '', CREXX_QA_BUILD_LEAKS: args['build-leaks'] || 'on',
            CREXX_QA_PHASE: 'full', CREXX_QA_AFFECTED_TESTS: JSON.stringify(parseAffected())};
        console.log(canonicalInput(build, profile, execution, command === 'native-key', args.regex));
    } else if (command === 'include') console.log(included(profile, build, args.regex));
    else if (command === 'decide')
        console.log(JSON.stringify(decide(args.event || 'manual', args.activated === 'on', Number(args.weekday || '1'), profile)));
    else if (command === 'prep') {
        const value = preparationPlan(build, profile, args.regex);
        if (args['verify-plan']) check(equal(value, jsonRead(args['verify-plan'])), 'selected preparation inputs changed during build');
        jsonWrite(args.output, value);
        console.log('Selected', value.targets.length, 'targets for', value.selected.length, 'tests');
    } else if (command === 'inventory') inventory(build, profile, extra, args.output, args['preparation-plan'], args.regex);
    else if (command === 'complete') complete(build, args.selection, args.junit, args.output);
    else throw Error('unexpected policy command ' + command);
}
if (require.main === module) {
    try { main(); } catch (error) { console.error('sanitizer-policy:', error.message); process.exitCode = 1; }
}

module.exports = {MEMORY_TESTS, MEMORY_REGRESSIONS, MEMORY_REQUIRED, parseAffected, decide, ctestInventory, included,
    resultIdentity, canonicalInput, rxvmRuntimeTests, dailyPanels, combinedDaily, combinedVm, profileNames, preparationPlan,
    ownerTests, preparationTargets, checkOwnerReceipt, inventory, escape, complete, junitCases, supported, checkExecution};

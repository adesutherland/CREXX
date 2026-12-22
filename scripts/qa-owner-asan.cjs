'use strict';

// Zero-Python owner-only AddressSanitizer / LeakSanitizer planner & runner (Stage M4).
//
// Contract (AGENTS.md & approved M4 design):
// 1. Every existing SAN gate in `tools/sanitizer-memory-tests.json`,
//    `tools/sanitizer-policy.cjs`, and `tools/sanitizer-ci.cjs` is 100% preserved.
// 2. Pure-Rexx B/G/C/L, example, docs, and CI script edits (`requiresNativeAsan: false`)
//    do not trigger an instrumented C/C++ rebuild ("Running native tools on B/L
//    sources alone does not require an instrumented rebuild").
// 3. Native C/C++ edits exercise normal uninstrumented producers ONCE, then
//    instrument ONLY the affected native fault owner(s) via `tools/asan-run.sh`.
//    Compiler, assembler, linker, and disassembler memory checks stop at their
//    own output; VM and provider checks consume ordinary/sealed RXBIN bytecode
//    including `vm-qual-rxbin-v1` (`scripts/qa-vm-suite.cjs`).
// 4. LeakSanitizer (`--build-leaks on --leaks on`) is MANDATORY on Linux; any
//    attempt to pass `leaks=off` on Linux fails closed.

const fs = require('node:fs');
const path = require('node:path');
const {execFileSync} = require('node:child_process');
const {parseArgs} = require('node:util');
const vmSuite = require('./qa-vm-suite.cjs');
const {rxvmRuntimeTests} = require('../tools/sanitizer-policy.cjs');

const ROOT = path.resolve(__dirname, '..');
const MEMORY_POLICY_PATH = path.join(ROOT, 'tools/sanitizer-memory-tests.json');
const ASAN_RUNNER_PATH = path.join(ROOT, 'tools/asan-run.sh');

const escapeRegex = text => text.replace(/[.*+?^${}()|[\]\\]/g, '\\$&');

const OWNER_DEFINITIONS = {
    vm: {
        id: 'vm',
        description: 'RXVM engines (rxbvm/rxtvm), JIT/Forge runtime, and SAA embedding',
        panels: ['vm', 'vm_regressions', 'assurance'],
        useRxvmPhase: true,
        runVmQualSuite: true,
        stopBoundary: 'Executes sealed ordinary RXBIN008 bytecode on instrumented rxbvm/rxtvm (+ JIT/Forge where supported)'
    },
    providers: {
        id: 'providers',
        description: 'RXPA native plugin ABI, bundled C providers, and decimal/UTF bridges',
        panels: ['providers', 'assurance'],
        useRxvmPhase: true,
        runVmQualSuite: true,
        stopBoundary: 'Executes ordinary provider bytecode against instrumented native .rxplugin / static providers'
    },
    compiler: {
        id: 'compiler',
        description: 'Native C compilers (rxc, rxc-boot, rxc-c, rxclib)',
        panels: ['compiler', 'assurance'],
        useRxvmPhase: false,
        runVmQualSuite: false,
        stopBoundary: 'Stops at emitted RXAS / compiler contract output (no downstream instrumented VM)'
    },
    assembler: {
        id: 'assembler',
        description: 'Native C RXAS assembler / bootstrap assembler (rxas-boot / rxaslib)',
        panels: ['assembler', 'assurance'],
        useRxvmPhase: false,
        runVmQualSuite: false,
        stopBoundary: 'Stops at assembled RXBIN output (no downstream instrumented VM)'
    },
    linker: {
        id: 'linker',
        description: 'Native C RXBIN linker / metadata merger',
        panels: ['linker', 'assurance'],
        useRxvmPhase: false,
        runVmQualSuite: false,
        stopBoundary: 'Stops at linked RXBIN output'
    },
    disassembler: {
        id: 'disassembler',
        description: 'Native C RXBIN disassembler',
        panels: ['disassembler', 'assurance'],
        useRxvmPhase: false,
        runVmQualSuite: false,
        stopBoundary: 'Stops at disassembled RXAS output'
    },
    native_precomp: {
        id: 'native_precomp',
        description: 'Native preprocessor / macro lifecycle harness',
        panels: ['native_precomp', 'assurance'],
        useRxvmPhase: false,
        runVmQualSuite: false,
        stopBoundary: 'Stops at preprocessed Rexx source'
    },
    native_support: {
        id: 'native_support',
        description: 'Platform abstraction, binutils RXBIN/metadata libraries, cpacker, and mainframe I/O',
        panels: ['native_support', 'assurance'],
        useRxvmPhase: false,
        runVmQualSuite: false,
        stopBoundary: 'Unit and boundary harnesses over platform/binutils archives'
    }
};

const ALL_OWNER_IDS = Object.keys(OWNER_DEFINITIONS);

const NATIVE_SOURCE_EXT_RE = /\.(?:c|cc|cpp|cxx|h|hh|hpp|inc|re|y|def)$/i;
const PURE_REXX_OR_DOCS_RE = /^(?:docs\/|examples\/|scripts\/|\.github\/|agents\/|performance\/|lib\/(?:rxfnsb\/rexx|rxfnsg|rxfnsc|rxfnsl|classlib)\/|langtools\/.*\.(?:crexx|rexx|rxl)$|.*\.(?:crexx|rexx|rxas|md|rst|tex|txt)$)/i;

function loadMemoryPolicy(policyPath = MEMORY_POLICY_PATH) {
    const data = JSON.parse(fs.readFileSync(policyPath, 'utf8'));
    if (data.schema !== 1 || !data.panels || !data.regressions || !Array.isArray(data.required)) {
        throw Error(`Invalid sanitizer memory policy at ${policyPath}`);
    }
    return data;
}

function detectPlatform(explicit = '') {
    if (explicit) {
        if (!['linux', 'macos'].includes(explicit)) {
            throw Error(`Unsupported sanitizer platform '${explicit}' (expected 'linux' or 'macos')`);
        }
        return explicit;
    }
    if (process.platform === 'darwin') return 'macos';
    if (process.platform === 'linux') return 'linux';
    throw Error(`Maintained ASan/LSan runner requires Linux or macOS (current: ${process.platform})`);
}

function resolveLeakPolicy(platform, {leaks = '', buildLeaks = ''} = {}) {
    const resolvedPlatform = detectPlatform(platform);
    if (resolvedPlatform === 'linux') {
        if (leaks === 'off' || buildLeaks === 'off') {
            throw Error('Refusing to disable LeakSanitizer on Linux: leaks=on and build-leaks=on are mandatory under AGENTS.md');
        }
        return {platform: 'linux', leaks: 'on', buildLeaks: 'on'};
    }
    // macOS AppleClang lacks supported LeakSanitizer; record platform limit explicitly.
    return {
        platform: 'macos',
        leaks: leaks || 'off',
        buildLeaks: buildLeaks || 'off',
        platformLimit: 'AppleClang macOS LSan unsupported; Linux retains mandatory leaks=on'
    };
}

function classifyPathOwners(relPath) {
    const p = relPath.replaceAll('\\', '/').replace(/^\.\//, '');
    if (!p) return [];

    // Sanitizer infrastructure or top-level CMake toolchain flags touch all owners
    if (/^(?:CMakeLists\.txt|cmake\/.*|tools\/(?:asan-run\.sh|sanitizer-.*))$/.test(p)) {
        if (/^cmake\/Crexx(?:PackExecutable|Bootstrap|Qa)/.test(p)) {
            return [];
        }
        return ALL_OWNER_IDS.slice();
    }

    if (/^interpreter\/tests\/vm_qual\//.test(p)) return ['vm'];
    if (PURE_REXX_OR_DOCS_RE.test(p) && !NATIVE_SOURCE_EXT_RE.test(p) && !p.endsWith('CMakeLists.txt')) {
        return [];
    }

    // Shared low-level archives (`platform/`, `binutils/`) link into compiler, assembler, linker, disassembler, VM, and providers
    if (/^(?:platform|binutils)\//.test(p) && (NATIVE_SOURCE_EXT_RE.test(p) || /CMakeLists\.txt$/.test(p))) {
        return ['native_support', 'compiler', 'assembler', 'linker', 'disassembler', 'vm', 'providers'];
    }
    if (/^(?:cpacker|driver|tools\/generate-rxas-catalog\.c)/.test(p)) {
        return ['native_support'];
    }
    if (/^(?:interpreter|crexxsaa)\//.test(p)) {
        if (NATIVE_SOURCE_EXT_RE.test(p) || /CMakeLists\.txt$/.test(p)) return ['vm'];
        return [];
    }
    if (/^lib\/plugins\/precomp\//.test(p)) return ['native_precomp', 'providers', 'vm'];
    if (/^(?:rxpa|lib\/plugins|lib\/rxfnsb\/native|tests\/rxpa|decimal)\//.test(p)) {
        if (NATIVE_SOURCE_EXT_RE.test(p) || /CMakeLists\.txt$/.test(p)) return ['providers', 'vm'];
        return [];
    }
    if (/^(?:compiler|research\/rxc)\//.test(p)) {
        if (NATIVE_SOURCE_EXT_RE.test(p) || /CMakeLists\.txt$/.test(p)) return ['compiler'];
        return [];
    }
    if (/^assembler\//.test(p)) {
        if (NATIVE_SOURCE_EXT_RE.test(p) || /CMakeLists\.txt$/.test(p)) return ['assembler'];
        return [];
    }
    if (/^linker\//.test(p)) {
        if (NATIVE_SOURCE_EXT_RE.test(p) || /CMakeLists\.txt$/.test(p)) return ['linker'];
        return [];
    }
    if (/^disassembler\//.test(p)) {
        if (NATIVE_SOURCE_EXT_RE.test(p) || /CMakeLists\.txt$/.test(p)) return ['disassembler'];
        return [];
    }
    if (/^(?:rxpp|precomp)\//.test(p)) {
        if (NATIVE_SOURCE_EXT_RE.test(p) || /CMakeLists\.txt$/.test(p)) return ['native_precomp'];
        return [];
    }

    // Unknown native owners and target declarations require the full owner set.
    if (NATIVE_SOURCE_EXT_RE.test(p) || p.endsWith('CMakeLists.txt')) {
        return ALL_OWNER_IDS.slice();
    }
    return [];
}

function detectChangedFilesFromGit(root = ROOT, baseRef = '', headRef = 'HEAD', runTool = execFileSync) {
    const args = baseRef
        ? ['-C', root, 'diff', '--name-only', `${baseRef}...${headRef}`]
        : ['-C', root, 'diff', '--name-only', 'HEAD~1', 'HEAD'];
    const out = runTool('git', args, {encoding: 'utf8'}).trim();
    return out ? out.split(/\r?\n/).map(s => s.trim()).filter(Boolean) : [];
}

function planOwnerAsan({
    changedFiles = null,
    explicitOwners = null,
    platform = '',
    leaks = '',
    buildLeaks = '',
    policyPath = MEMORY_POLICY_PATH
} = {}) {
    const policy = loadMemoryPolicy(policyPath);
    const leakPolicy = resolveLeakPolicy(platform, {leaks, buildLeaks});

    const selectedSet = new Set();
    const fileMapping = {};
    if (Array.isArray(explicitOwners) && explicitOwners.length) {
        for (const o of explicitOwners) {
            if (!Object.hasOwn(OWNER_DEFINITIONS, o)) {
                throw Error(`Unknown native sanitizer owner '${o}' (expected one of ${ALL_OWNER_IDS.join(', ')})`);
            }
            selectedSet.add(o);
        }
    } else {
        const files = Array.isArray(changedFiles) ? changedFiles : [];
        for (const f of files) {
            const owners = classifyPathOwners(f);
            fileMapping[f] = owners;
            for (const o of owners) selectedSet.add(o);
        }
    }

    const selectedOwners = ALL_OWNER_IDS.filter(o => selectedSet.has(o));
    const componentPanels = new Set();
    const componentTests = new Set();
    let useRxvmPhase = false;
    let runVmQualSuite = false;

    for (const ownerId of selectedOwners) {
        const def = OWNER_DEFINITIONS[ownerId];
        if (def.useRxvmPhase) useRxvmPhase = true;
        if (def.runVmQualSuite) runVmQualSuite = true;
        for (const panelName of def.panels) {
            // `vm` panel tests run inside `asan-run.sh --phase rxvm`; all other panels run in `components` tree
            if (panelName === 'vm' && def.useRxvmPhase) continue;
            componentPanels.add(panelName);
            for (const t of (policy.panels[panelName]?.tests || [])) {
                componentTests.add(t);
            }
        }
    }

    // Two assembler rejection cases live in the VM inventory but do not execute bytecode.
    if (selectedSet.has('assembler')) {
        componentTests.add('rxasintoverflowpositive');
        componentTests.add('rxasintoverflownegative');
    }
    const vmPanelSet = rxvmRuntimeTests();
    if (useRxvmPhase) for (const test of vmPanelSet) componentTests.delete(test);
    // Only name gates whose complete membership is scheduled.
    const activeSanGates = [];
    for (const [sanId, regTests] of Object.entries(policy.regressions)) {
        const covered = regTests.length && regTests.every(t => componentTests.has(t) || (useRxvmPhase && vmPanelSet.has(t)));
        if (covered) activeSanGates.push(sanId);
    }

    const sortedComponentTests = [...componentTests].sort();
    const componentRegex = sortedComponentTests.length
        ? `^(${sortedComponentTests.map(escapeRegex).join('|')})$`
        : '';

    return {
        schema: 1,
        platform: leakPolicy.platform,
        leaks: leakPolicy.leaks,
        buildLeaks: leakPolicy.buildLeaks,
        platformLimit: leakPolicy.platformLimit || null,
        requiresNativeAsan: selectedOwners.length > 0,
        selectedOwners,
        useRxvmPhase,
        runVmQualSuite,
        componentPanels: [...componentPanels].sort(),
        componentTestCount: sortedComponentTests.length,
        componentTests: sortedComponentTests,
        componentRegex,
        activeSanGates: activeSanGates.sort(),
        preservedPolicyGatesTotal: Object.keys(policy.regressions).length,
        fileMapping
    };
}

// Only the in-process dry-run export can request a digest placeholder. A
// literal placeholder from the CLI must fail the ordinary receipt check.
const pendingExport = Symbol('pending VM suite export');

function buildRunnerCommands(plan, {
    ordinaryDir = 'cmake-build-debug',
    asanDir = 'cmake-build-debugasan',
    vmFixturesDir = '',
    vmSuiteDir = '',
    vmSuiteDigest = '',
    requireVmPackages = false,
    buildJobs = 4,
    testJobs = 8
} = {}) {
    const commands = [];
    if (!plan.requiresNativeAsan) return commands;

    if (plan.useRxvmPhase) {
        const rxvmArgs = [
            ASAN_RUNNER_PATH,
            '--build-dir', ordinaryDir,
            '--phase', 'rxvm',
            '--build-jobs', String(buildJobs),
            '--test-jobs', String(testJobs),
            '--no-live-tail'
        ];
        if (vmFixturesDir) rxvmArgs.push('--vm-fixtures', vmFixturesDir);
        if (!vmSuiteDir || (vmSuiteDigest !== pendingExport && !/^[a-f0-9]{64}$/.test(vmSuiteDigest)))
            throw Error('VM owner requires the sealed suite and expected digest');
        rxvmArgs.push('--vm-suite', vmSuiteDir, '--vm-suite-digest',
            vmSuiteDigest === pendingExport ? '<digest-from-export>' : vmSuiteDigest);
        if (requireVmPackages) rxvmArgs.push('--require-vm-packages');
        commands.push({step: 'rxvm-paired-asan', cmd: 'bash', args: rxvmArgs});
    }

    if (plan.componentTestCount > 0) {
        commands.push({
            step: 'owner-components-asan',
            cmd: 'bash',
            args: [
                ASAN_RUNNER_PATH,
                '--build-dir', asanDir,
                '--phase', 'full',
                '--profile', 'owners',
                '--regex', plan.componentRegex,
                '--build-jobs', String(buildJobs),
                '--test-jobs', String(testJobs),
                '--build-leaks', plan.buildLeaks,
                '--leaks', plan.leaks,
                '--no-live-tail'
            ]
        });
    }

    return commands;
}

function executeOwnerAsan(options = {}) {
    const {
        changedFiles = null,
        explicitOwners = null,
        platform = '',
        leaks = '',
        buildLeaks = '',
        ordinaryDir = path.join(ROOT, 'cmake-build-debug'),
        hostDir = '',
        asanDir = path.join(ROOT, 'cmake-build-debugasan'),
        vmFixturesDir = '',
        vmSuiteDir = '',
        vmSuiteDigest = '',
        exportVmSuiteTo = '',
        requireVmPackages = false,
        buildJobs = 4,
        testJobs = 8,
        dryRun = false,
        runTool = execFileSync
    } = options;

    const plan = planOwnerAsan({changedFiles, explicitOwners, platform, leaks, buildLeaks});
    let effectiveSuiteDir = vmSuiteDir;
    let effectiveDigest = vmSuiteDigest;

    if (plan.requiresNativeAsan && plan.runVmQualSuite && !effectiveSuiteDir && exportVmSuiteTo) {
        if (!dryRun) {
            // Keep imported bootstrap (`hostDir`), fixture donor (`vmFixturesDir`), and ordinary build independent.
            const effectiveProducer = hostDir || ordinaryDir;
            const effectiveDonor = vmFixturesDir || ordinaryDir;
            const sealed = vmSuite.exportSuite({
                producerDir: effectiveProducer,
                donorBuildDir: effectiveDonor,
                outputDir: exportVmSuiteTo,
                verifyAfterExport: true
            });
            effectiveDigest = sealed.digest;
        } else effectiveDigest = pendingExport;
        effectiveSuiteDir = exportVmSuiteTo;
    }

    const commands = buildRunnerCommands(plan, {
        ordinaryDir,
        asanDir,
        vmFixturesDir,
        vmSuiteDir: effectiveSuiteDir,
        vmSuiteDigest: effectiveDigest,
        requireVmPackages,
        buildJobs,
        testJobs
    });

    if (!dryRun) {
        for (const item of commands) {
            runTool(item.cmd, item.args, {cwd: ROOT, stdio: 'inherit'});
        }
    }

    return {
        ok: true,
        dryRun,
        plan,
        commands
    };
}

function main(argv = process.argv.slice(2)) {
    const {values, positionals} = parseArgs({
        args: argv,
        allowPositionals: true,
        options: {
            files: {type: 'string', default: ''},
            'base-ref': {type: 'string', default: ''},
            'head-ref': {type: 'string', default: 'HEAD'},
            owner: {type: 'string', multiple: true},
            platform: {type: 'string', default: ''},
            leaks: {type: 'string', default: ''},
            'build-leaks': {type: 'string', default: ''},
            'ordinary-dir': {type: 'string', default: ''},
            'host-dir': {type: 'string', default: ''},
            'asan-dir': {type: 'string', default: ''},
            'vm-fixtures': {type: 'string', default: ''},
            'vm-suite': {type: 'string', default: ''},
            'vm-suite-digest': {type: 'string', default: ''},
            'export-vm-suite': {type: 'string', default: ''},
            'require-vm-packages': {type: 'boolean', default: false},
            'build-jobs': {type: 'string', default: '4'},
            'test-jobs': {type: 'string', default: '8'},
            'dry-run': {type: 'boolean', default: false}
        }
    });

    const cmd = positionals[0] || 'plan';
    const explicitOwners = values.owner?.length ? values.owner : null;
    const changedFiles = explicitOwners
        ? null
        : values.files
            ? values.files.split(',').map(s => s.trim()).filter(Boolean)
            : detectChangedFilesFromGit(ROOT, values['base-ref'], values['head-ref']);

    if (cmd === 'plan') {
        const plan = planOwnerAsan({
            changedFiles,
            explicitOwners,
            platform: values.platform,
            leaks: values.leaks,
            buildLeaks: values['build-leaks']
        });
        console.error('CREXX_QA_SUMMARY_V1 ' + JSON.stringify({
            kind: 'owner-asan-plan',
            platform: plan.platform,
            leaks: plan.leaks,
            requiresNativeAsan: plan.requiresNativeAsan,
            selectedOwners: plan.selectedOwners,
            componentTestCount: plan.componentTestCount,
            activeSanGates: plan.activeSanGates
        }));
        if (process.env.GITHUB_STEP_SUMMARY) {
            fs.appendFileSync(
                process.env.GITHUB_STEP_SUMMARY,
                `### Owner-Only ASan/LSan Plan (${plan.platform}, leaks=${plan.leaks})\n` +
                `- **Requires native ASan:** \`${plan.requiresNativeAsan}\`\n` +
                `- **Selected owners:** ${plan.selectedOwners.length ? plan.selectedOwners.map(o => `\`${o}\``).join(', ') : '_none (pure-Rexx / docs / CI only)_'}\n` +
                `- **Paired RXVM phase:** \`${plan.useRxvmPhase}\` | **Component memory tests:** \`${plan.componentTestCount}\`\n` +
                `- **Complete SAN gates planned:** ${plan.activeSanGates.length ? plan.activeSanGates.map(g => `\`${g}\``).join(', ') : '_none_'}\n`
            );
        }
        console.log(JSON.stringify(plan, null, 2));
        return;
    }

    if (cmd === 'run') {
        const res = executeOwnerAsan({
            changedFiles,
            explicitOwners,
            platform: values.platform,
            leaks: values.leaks,
            buildLeaks: values['build-leaks'],
            ordinaryDir: values['ordinary-dir'] || path.join(ROOT, 'cmake-build-debug'),
            hostDir: values['host-dir'],
            asanDir: values['asan-dir'] || path.join(ROOT, 'cmake-build-debugasan'),
            vmFixturesDir: values['vm-fixtures'],
            vmSuiteDir: values['vm-suite'],
            vmSuiteDigest: values['vm-suite-digest'],
            exportVmSuiteTo: values['export-vm-suite'],
            requireVmPackages: values['require-vm-packages'],
            buildJobs: Number(values['build-jobs']),
            testJobs: Number(values['test-jobs']),
            dryRun: values['dry-run']
        });
        console.error('CREXX_QA_SUMMARY_V1 ' + JSON.stringify({
            kind: 'owner-asan-run',
            dryRun: res.dryRun,
            platform: res.plan.platform,
            leaks: res.plan.leaks,
            selectedOwners: res.plan.selectedOwners,
            steps: res.commands.map(c => c.step)
        }));
        console.log(JSON.stringify(res, null, 2));
        return;
    }

    throw Error(`Unknown subcommand '${cmd}' (expected 'plan' or 'run')`);
}

module.exports = {
    OWNER_DEFINITIONS,
    ALL_OWNER_IDS,
    loadMemoryPolicy,
    detectPlatform,
    resolveLeakPolicy,
    classifyPathOwners,
    planOwnerAsan,
    buildRunnerCommands,
    executeOwnerAsan,
    main
};

if (require.main === module) {
    try { main(); }
    catch (err) {
        console.error('qa-owner-asan failed:', err.message);
        process.exitCode = 1;
    }
}

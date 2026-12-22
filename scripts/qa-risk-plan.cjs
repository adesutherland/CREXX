'use strict';

// Zero-Python risk-based CI change classifier and matrix selector (Stage M3).
//
// Rollout & recovery contract:
// 1. Risk-based down-selection is OPT-IN by default (`DEFAULT_RISK_SELECTION = false`)
//    pending Build Steward's 1 cold + 1 unchanged + 1 leaf-edit proof (Gate G3).
// 2. Complete later default switch path: either set GitHub Actions repository
//    variable `CREXX_CI_DEFAULT_RISK_SELECTION=true` OR flip
//    `DEFAULT_RISK_SELECTION = true` below.
// 3. 1-flag full-matrix recovery: passing `--legacy-full-matrix` or setting
//    `CREXX_CI_LEGACY_FULL_MATRIX=true` unconditionally restores the full
//    5-host matrix regardless of opt-in or default state.
// 4. Delivery gates (develop pushes, `refs/tags/v*`, `refs/heads/master`, `lane=all`, `lane=cuda`)
//    always execute their full release matrix.

const fs = require('node:fs');
const path = require('node:path');
const {execFileSync} = require('node:child_process');
const {parseArgs} = require('node:util');
const qaPlan = require('./qa-plan.cjs');
const {pinFor} = require('./qa-seed.cjs');

const ROOT = path.resolve(__dirname, '..');
const DEFAULT_RISK_SELECTION = false;
const DEFAULT_PORTABLE_PRODUCER = 'linux-x86_64';

const ALL_CORE_IDS = ['linux-x64', 'macos-arm64', 'macos-x86_64', 'windows-x64', 'windows-mingw'];
const FAST_TRIAD_CORE_IDS = ['linux-x64', 'macos-arm64', 'windows-x64'];
const FOUR_ABI_CORE_IDS = ['linux-x64', 'macos-arm64', 'windows-x64', 'windows-mingw'];

const HARD_INVALIDATOR_RE = /^(?:VERSION|cmake\/CrexxRxasCatalog\.cmake|binutils\/include\/(?:rxbin|rxops|rxcontract|rxsignature)\.h|tools\/(?:generate-rxas-catalog\.c|rxas-catalog-liveness\.h)|rxpa\/(?:crexxpa|contract)\.h|interpreter\/(?:rxvmparse_bindings|rxvminvoke|rxvalue)\.h)$/;
const DOCS_ONLY_RE = /^(?:docs\/.*|.*\.(?:md|rst|pdf|tex|html))$/i;
const IMPORTER_CI_ONLY_RE = /^(?:CMakePresets\.json|scripts\/(?:qa-|steward|crexx-dev|tests\/)|tools\/steward\/)/;
const EXAMPLES_RE = /^examples\//;
const LIBRARIES_RE = /^(?:lib\/(?:rxfnsb|rxfnsg|rxfnsc|classlib|ui)\/|compiler\/exits\/|rexxscript\/|langtools\/compilers\/levelc\/|tools\/build-system\/levelg\/)/;
const VM_BODY_RE = /^interpreter\//;
const NATIVE_PLUGINS_RE = /^(?:lib\/(?:plugins|veclib)\/|rxpa\/|cpacker\/)/;
const COMPILER_C_RE = /^(?:compiler\/(?!exits\/)|cmake\/CrexxClassicUnicode)/;
const TOOLCHAIN_LEVELL_RE = /^(?:langtools\/(?!compilers\/levelc\/)|lib\/rxfnsl\/|assembler\/|linker\/|tools\/unicode\/)/;
const LLAMA_TRIGGER_RE = /^(?:lib\/plugins\/llama\/|\.github\/llama\/|examples\/llm\/|rxpa\/|scripts\/(?:ci-release-matrix|repackage-|sign-|collect-release-assets))/;

function parseBool(val) {
    if (typeof val === 'boolean') return val;
    if (typeof val !== 'string') return false;
    return /^(?:1|true|yes|on)$/i.test(val.trim());
}

function classifyFile(filePath) {
    const norm = filePath.replaceAll('\\', '/').replace(/^\.\//, '');
    if (!norm) return null;
    if (HARD_INVALIDATOR_RE.test(norm)) return 'hard-invalidator';
    if (DOCS_ONLY_RE.test(norm) && !/(?:^|\/)CMakeLists\.txt$/.test(norm)) return 'docs-only';
    if (IMPORTER_CI_ONLY_RE.test(norm)) return 'importer-ci';
    if (EXAMPLES_RE.test(norm)) return 'examples';
    if (LIBRARIES_RE.test(norm)) return 'libraries';
    if (VM_BODY_RE.test(norm)) return 'vm-only';
    if (NATIVE_PLUGINS_RE.test(norm)) return 'native-plugins';
    if (COMPILER_C_RE.test(norm)) return 'compiler-c';
    if (TOOLCHAIN_LEVELL_RE.test(norm)) return 'toolchain-level-l';
    return 'build-and-driver';
}

function detectChangedFiles({
    root = ROOT,
    base = '',
    head = 'HEAD',
    files = null,
    event = process.env.GITHUB_EVENT_NAME || '',
    eventPath = process.env.GITHUB_EVENT_PATH || '',
    runGit = (args) => execFileSync('git', args, {cwd: root, encoding: 'utf8', stdio: 'pipe', maxBuffer: 16 << 20})
} = {}) {
    if (Array.isArray(files)) {
        return [...new Set(files.map(f => String(f).trim().replaceAll('\\', '/')).filter(Boolean))].sort();
    }
    let resolvedBase = base;
    let resolvedHead = head || 'HEAD';
    if (!resolvedBase && eventPath && fs.existsSync(eventPath)) {
        try {
            const payload = JSON.parse(fs.readFileSync(eventPath, 'utf8'));
            if (event === 'pull_request' && payload.pull_request?.base?.sha && payload.pull_request?.head?.sha) {
                resolvedBase = payload.pull_request.base.sha;
                resolvedHead = payload.pull_request.head.sha;
            } else if (event === 'push' && payload.before && !/^0+$/.test(payload.before) && payload.after) {
                resolvedBase = payload.before;
                resolvedHead = payload.after;
            }
        } catch {
            return [];
        }
    }
    try {
        // Only manual selection means the last commit. On a push or PR a
        // missing base must never hide edits earlier in a multi-commit change.
        if (!resolvedBase && ['push', 'pull_request'].includes(event)) return [];
        const from = resolvedBase || `${resolvedHead}^1`;
        // Include deletions as well as destinations when an owner changes.
        const out = runGit(['diff', '--no-renames', '--name-only', '-z', from, resolvedHead, '--']);
        return [...new Set(out.split('\0').filter(Boolean))].sort();
    } catch {
        return [];
    }
}

function computeInvalidatedPackages(changedFiles, {host = 'linux-x86_64', pin = pinFor} = {}) {
    const direct = new Set();
    for (const f of changedFiles) {
        for (const g of qaPlan.groups(f)) {
            if (Object.hasOwn(qaPlan.graph, g) && !pin(host, g)) direct.add(g);
        }
    }
    const invalidated = new Set(direct);
    let added = true;
    while (added) {
        added = false;
        for (const [pkg, deps] of Object.entries(qaPlan.graph)) {
            if (invalidated.has(pkg) || pin(host, pkg)) continue;
            if (deps.some(d => invalidated.has(d))) {
                invalidated.add(pkg);
                added = true;
            }
        }
    }
    const allLayers = qaPlan.kinds(host);
    return {
        direct: [...direct].sort(),
        invalidated: allLayers.filter(k => invalidated.has(k)),
        reused: allLayers.filter(k => !invalidated.has(k))
    };
}

function planRiskSelection({
    changedFiles = [],
    lane = 'base',
    event = 'pull_request',
    ref = 'refs/heads/develop',
    enableRiskSelection = undefined,
    defaultRiskSelection = DEFAULT_RISK_SELECTION,
    legacyFullMatrix = false
} = {}) {
    const normalizedFiles = [...new Set(changedFiles.map(f => f.replaceAll('\\', '/')).filter(Boolean))].sort();
    const categories = new Set();
    for (const f of normalizedFiles) {
        const cat = classifyFile(f);
        if (cat) categories.add(cat);
    }
    const pkgImpact = computeInvalidatedPackages(normalizedFiles);

    // The develop snapshot consumes all five publishers, plugin results,
    // optimizer parity and the portable proof. Keep their full smoke inputs.
    const isDelivery = (event === 'push' && ref === 'refs/heads/develop') ||
        ref.startsWith('refs/tags/v') || ref === 'refs/heads/master' ||
        lane === 'all' || lane === 'cuda' || lane.endsWith('-cuda');
    const isExplicitSingleHostLane = ['linux', 'windows', 'macos-arm64', 'macos-intel'].includes(lane);
    const effectiveOptIn = enableRiskSelection !== undefined ? Boolean(enableRiskSelection) : Boolean(defaultRiskSelection);

    let selectionMode = 'risk-selected';
    let policyReason = '';
    if (legacyFullMatrix) {
        selectionMode = 'legacy-recovery-full-matrix';
        policyReason = '1-flag recovery (`legacy_full_matrix=true`) forced full matrix execution';
    } else if (isDelivery) {
        selectionMode = 'delivery-gate-full-matrix';
        policyReason = `Delivery gate (${ref}, lane=${lane}) requires full platform qualification`;
    } else if (isExplicitSingleHostLane) {
        selectionMode = 'explicit-host-lane';
        policyReason = `Manual single-host lane '${lane}' requested`;
    } else if (!effectiveOptIn) {
        selectionMode = 'opt-in-disabled-full-matrix';
        policyReason = 'Risk selection is off pending Gate G3 proof. Run the full matrix.';
    } else if (!normalizedFiles.length) {
        selectionMode = 'unknown-diff-full-matrix';
        policyReason = 'The diff is empty or unavailable. Run the full matrix.';
    }

    if (selectionMode !== 'risk-selected') {
        const selectedCores = isExplicitSingleHostLane
            ? ALL_CORE_IDS.filter(id =>
                (lane === 'linux' && id === 'linux-x64') ||
                (lane === 'windows' && id === 'windows-x64') ||
                (lane === 'macos-arm64' && id === 'macos-arm64') ||
                (lane === 'macos-intel' && id === 'macos-x86_64'))
            : [...ALL_CORE_IDS];
        return buildDecisionRecord({
            selectionMode,
            policyReason,
            portableProducer: DEFAULT_PORTABLE_PRODUCER,
            changedFiles: normalizedFiles,
            categories: [...categories].sort(),
            pkgImpact,
            selectedCores,
            runDocs: true,
            runOptimizerParity: true,
            runLlama: true,
            runVmAsan: categories.has('vm-only') || categories.has('hard-invalidator'),
            runOwnerAsan: categories.has('vm-only') || categories.has('native-plugins') || categories.has('compiler-c') || categories.has('hard-invalidator'),
            qaTarget: 'qa-smoke',
            defaultSwitchReady: true
        });
    }

    // Risk-selected mode: union requirements across all touched categories
    if (categories.has('hard-invalidator')) {
        return buildDecisionRecord({
            selectionMode: 'risk-selected',
            policyReason: 'ABI, catalogue or version changes require all five hosts.',
            portableProducer: DEFAULT_PORTABLE_PRODUCER,
            changedFiles: normalizedFiles,
            categories: [...categories].sort(),
            pkgImpact,
            selectedCores: [...ALL_CORE_IDS],
            runDocs: true,
            runOptimizerParity: true,
            runLlama: true,
            runVmAsan: true,
            runOwnerAsan: true,
            qaTarget: 'qa-smoke',
            defaultSwitchReady: true
        });
    }

    if (categories.size === 1 && categories.has('docs-only')) {
        return buildDecisionRecord({
            selectionMode: 'risk-selected',
            policyReason: 'Only documentation changed. Run book verification.',
            portableProducer: DEFAULT_PORTABLE_PRODUCER,
            changedFiles: normalizedFiles,
            categories: ['docs-only'],
            pkgImpact,
            selectedCores: [],
            runDocs: true,
            runOptimizerParity: false,
            runLlama: false,
            runVmAsan: false,
            runOwnerAsan: false,
            qaTarget: 'qa-essential',
            defaultSwitchReady: true
        });
    }

    const coreSet = new Set();
    let runDocs = categories.has('docs-only');
    let runOptimizerParity = false;
    let runLlama = normalizedFiles.some(f => LLAMA_TRIGGER_RE.test(f));
    let runVmAsan = false;
    let runOwnerAsan = false;
    let qaTarget = 'qa-essential';

    for (const cat of categories) {
        if (cat === 'importer-ci') {
            FAST_TRIAD_CORE_IDS.forEach(c => coreSet.add(c));
        } else if (cat === 'examples') {
            coreSet.add('linux-x64');
            coreSet.add('macos-arm64');
            if (normalizedFiles.some(f => /^examples\/(?:native|llm|ui)\//.test(f))) {
                coreSet.add('windows-x64');
            }
            qaTarget = 'qa-smoke';
        } else if (cat === 'libraries') {
            FAST_TRIAD_CORE_IDS.forEach(c => coreSet.add(c));
            runDocs = true;
            qaTarget = 'qa-smoke';
        } else if (cat === 'vm-only') {
            FOUR_ABI_CORE_IDS.forEach(c => coreSet.add(c));
            runVmAsan = true;
            runOwnerAsan = true;
            qaTarget = 'qa-smoke';
        } else if (cat === 'native-plugins') {
            FOUR_ABI_CORE_IDS.forEach(c => coreSet.add(c));
            runOwnerAsan = true;
            qaTarget = 'qa-smoke';
        } else if (cat === 'compiler-c') {
            FAST_TRIAD_CORE_IDS.forEach(c => coreSet.add(c));
            runOptimizerParity = true;
            runOwnerAsan = true;
            qaTarget = 'qa-smoke';
        } else if (cat === 'toolchain-level-l') {
            FOUR_ABI_CORE_IDS.forEach(c => coreSet.add(c));
            runOptimizerParity = true;
            qaTarget = 'qa-smoke';
        } else if (cat === 'build-and-driver') {
            ALL_CORE_IDS.forEach(c => coreSet.add(c));
            qaTarget = 'qa-smoke';
        }
    }

    const selectedCores = ALL_CORE_IDS.filter(c => coreSet.has(c));
    return buildDecisionRecord({
        selectionMode: 'risk-selected',
        policyReason: `Risk-selected ${selectedCores.length}/${ALL_CORE_IDS.length} core host(s) for categories [${[...categories].sort().join(', ')}]`,
        portableProducer: DEFAULT_PORTABLE_PRODUCER,
        changedFiles: normalizedFiles,
        categories: [...categories].sort(),
        pkgImpact,
        selectedCores,
        runDocs,
        runOptimizerParity,
        runLlama,
        runVmAsan,
        runOwnerAsan,
        qaTarget,
        defaultSwitchReady: true
    });
}

function buildDecisionRecord({
    selectionMode,
    policyReason,
    portableProducer,
    changedFiles,
    categories,
    pkgImpact,
    selectedCores,
    runDocs,
    runOptimizerParity,
    runLlama,
    runVmAsan,
    runOwnerAsan,
    qaTarget,
    defaultSwitchReady
}) {
    const skippedCores = ALL_CORE_IDS.filter(c => !selectedCores.includes(c));
    return {
        schema: 1,
        selectionMode,
        policyReason,
        defaultRiskSelection: DEFAULT_RISK_SELECTION,
        defaultSwitchPath: 'Set repository variable CREXX_CI_DEFAULT_RISK_SELECTION=true or flip DEFAULT_RISK_SELECTION=true in scripts/qa-risk-plan.cjs; set legacy_full_matrix=true for 1-click full-matrix recovery',
        defaultSwitchReady,
        portableProducer,
        changedFileCount: changedFiles.length,
        changedFiles: changedFiles.slice(0, 50),
        categories,
        packages: pkgImpact,
        selectedCores,
        skippedCores,
        lanes: {
            docs: runDocs,
            optimizerParity: runOptimizerParity,
            llama: runLlama,
            vmAsanPanel: runVmAsan,
            ownerAsan: runOwnerAsan,
            qaTarget
        }
    };
}

function renderMarkdownSummary(plan) {
    const names = values => values.map(value => `\`${value}\``).join(', ') || '_none_';
    const lines = [
        `### cREXX Risk-Based QA Selection (\`${plan.selectionMode}\`)`,
        '',
        plan.policyReason,
        '',
        `The portable producer remains \`${plan.portableProducer}\`.`,
        ...(plan.changedFileCount ? [
            '',
            `| Input assessment for ${plan.changedFileCount} changed files | Groups |`,
            '| --- | --- |',
            `| Change categories | ${names(plan.categories)} |`,
            `| Linux packages invalidated by source changes | ${names(plan.packages.invalidated)} |`,
            `| Linux packages eligible for reuse after verification | ${names(plan.packages.reused)} |`
        ] : []),
        '',
        '| Lane / Host | Decision | QA Tier / Reason |',
        '| --- | --- | --- |'
    ];
    for (const core of ALL_CORE_IDS) {
        const on = plan.selectedCores.includes(core);
        lines.push(`| \`core:${core}\` | **${on ? 'SELECTED' : 'SKIPPED'}** | ${on ? `\`${plan.lanes.qaTarget}\`` : 'Unaffected by changed mechanisms (covered in T3/T4)'} |`);
    }
    const full = plan.selectionMode !== 'risk-selected' || plan.categories.includes('hard-invalidator');
    lines.push(`| \`documents\` (4 Linux book PDFs) | **${plan.lanes.docs ? 'SELECTED' : 'SKIPPED'}** | ${full ? 'Full matrix' : plan.lanes.docs ? 'Documentation or public library change' : 'No documentation or library change'} |`);
    lines.push(`| \`optimizer-parity\` | **${plan.lanes.optimizerParity ? 'SELECTED' : 'SKIPPED'}** | ${full ? 'Full matrix' : plan.lanes.optimizerParity ? 'Compiler or Level L change' : 'No compiler or optimizer change'} |`);
    lines.push(`| \`llama\` plugins | **${plan.lanes.llama ? 'SELECTED' : 'SKIPPED'}** | ${plan.lanes.llama ? 'Plugin/RXPA/delivery lane selected' : 'No llama/RXPA changes'} |`);
    lines.push(`| \`vm-asan-panel\` / \`owner-asan\` | **${plan.lanes.ownerAsan ? 'RECOMMENDED' : 'SKIPPED'}** | ${plan.lanes.vmAsanPanel ? 'VM body changed (run prebuilt vm-qual-rxbin ASan/LSan)' : plan.lanes.ownerAsan ? 'Native owner changed' : 'No native C/C++ fault owner changed'} |`);
    return lines.join('\n') + '\n';
}

function main(argv = process.argv.slice(2)) {
    const {values} = parseArgs({
        args: argv,
        options: {
            base: {type: 'string', default: ''},
            head: {type: 'string', default: 'HEAD'},
            files: {type: 'string', default: ''},
            lane: {type: 'string', default: process.env.CREXX_CANDIDATE_LANE || 'base'},
            event: {type: 'string', default: process.env.GITHUB_EVENT_NAME || 'pull_request'},
            ref: {type: 'string', default: process.env.GITHUB_REF || 'refs/heads/develop'},
            'enable-risk-selection': {type: 'boolean', default: false},
            'legacy-full-matrix': {type: 'boolean', default: false},
            markdown: {type: 'boolean', default: false}
        }
    });

    const envDefault = parseBool(process.env.CREXX_CI_DEFAULT_RISK_SELECTION) || DEFAULT_RISK_SELECTION;
    const envOptIn = process.env.CREXX_CI_RISK_SELECTION !== undefined
        ? parseBool(process.env.CREXX_CI_RISK_SELECTION)
        : undefined;
    const enableRiskSelection = values['enable-risk-selection']
        ? true
        : (envOptIn !== undefined ? envOptIn : envDefault);
    const legacyFullMatrix = values['legacy-full-matrix'] || parseBool(process.env.CREXX_CI_LEGACY_FULL_MATRIX);

    const fileList = values.files
        ? values.files.split(',').map(s => s.trim()).filter(Boolean)
        : detectChangedFiles({base: values.base, head: values.head, event: values.event});

    const plan = planRiskSelection({
        changedFiles: fileList,
        lane: values.lane,
        event: values.event,
        ref: values.ref,
        enableRiskSelection,
        defaultRiskSelection: envDefault,
        legacyFullMatrix
    });

    const md = renderMarkdownSummary(plan);
    if (process.env.GITHUB_STEP_SUMMARY) {
        fs.appendFileSync(process.env.GITHUB_STEP_SUMMARY, md);
    }
    if (process.env.GITHUB_OUTPUT) {
        fs.appendFileSync(process.env.GITHUB_OUTPUT, [
            `selection_mode=${plan.selectionMode}`,
            `selected_cores=${JSON.stringify(plan.selectedCores)}`,
            `run_docs=${plan.lanes.docs}`,
            `run_optimizer_parity=${plan.lanes.optimizerParity}`,
            `run_llama=${plan.lanes.llama}`,
            `run_vm_asan=${plan.lanes.vmAsanPanel}`,
            `qa_target=${plan.lanes.qaTarget}`
        ].join('\n') + '\n');
    }
    console.error('CREXX_QA_SUMMARY_V1 ' + JSON.stringify({
        kind: 'risk-plan',
        selectionMode: plan.selectionMode,
        categories: plan.categories,
        selectedCores: plan.selectedCores,
        skippedCores: plan.skippedCores,
        invalidatedPackages: plan.packages.invalidated,
        lanes: plan.lanes
    }));

    if (values.markdown) process.stdout.write(md);
    else console.log(JSON.stringify(plan, null, 2));
}

module.exports = {
    DEFAULT_RISK_SELECTION,
    DEFAULT_PORTABLE_PRODUCER,
    ALL_CORE_IDS,
    classifyFile,
    detectChangedFiles,
    computeInvalidatedPackages,
    planRiskSelection,
    renderMarkdownSummary,
    main
};

if (require.main === module) {
    try { main(); }
    catch (err) {
        console.error('qa-risk-plan failed:', err.message);
        process.exitCode = 1;
    }
}

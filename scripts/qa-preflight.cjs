'use strict';

// Fast local pre-push and early hosted preflight for Ninja build graphs.
// Verifies configure-time Ninja graph contracts (runtime commands/timeouts,
// exit-enabled compiler library/exit edges, native package source closures,
// and undeclared POST_BUILD side effects) without fabricating execution evidence.
const fs = require('node:fs');
const os = require('node:os');
const path = require('node:path');
const {execFileSync} = require('node:child_process');
const {parseArgs} = require('node:util');
const runtimeAudit = require('./qa-runtime-audit.cjs');
const compilerInputs = require('./qa-compiler-inputs.cjs');
const auditInputs = require('./qa-audit-inputs.cjs');
const {
    graph, nativeRule, sideEffectErrors, bindings,
    slash, isWindowsPath, normPath, joinPath, canonPath, relToBuild,
    unwrapCmd, tokenizeCommand, isNoopHook, toolBase, isOutput
} = require('./qa-actions.cjs');

const ROOT = path.resolve(__dirname, '..');

const REQUIRED_LOCAL_INPUTS = [
    'VERSION',
    'CMakeLists.txt',
    'cmake/CrexxRxasCatalog.cmake',
    'cmake/CrexxBuildStages.cmake',
    'cmake/CrexxQaFixtures.cmake',
    'cmake/CrexxQaPortable.cmake',
    'cmake/CrexxTestModes.cmake',
    'rxpa/RXPluginFunction.cmake',
    'rxpa/CMakeLists.txt',
    'compiler/CMakeLists.txt',
    'compiler/exits/CMakeLists.txt',
    'interpreter/CMakeLists.txt',
    'driver/CMakeLists.txt',
    'third_party/lemon/CMakeLists.txt',
    'third_party/re2c/CMakeLists.txt',
    'third_party/avl_tree/CMakeLists.txt',
    'third_party/utf8/utf.h'
];

function checkPrerequisites(root = ROOT) {
    for (const tool of ['cmake', 'ninja']) {
        try {
            execFileSync(tool, ['--version'], {stdio: ['ignore', 'pipe', 'pipe']});
        } catch {
            throw Error('Preflight requires `' + tool + '` on PATH');
        }
    }
    const missing = REQUIRED_LOCAL_INPUTS.filter(rel =>
        !fs.statSync(path.join(root, rel), {throwIfNoEntry: false})?.isFile());
    if (missing.length) {
        throw Error('Preflight missing required local checkout inputs: ' + missing.join(', '));
    }
}

// Verify both cacheable native rules (full positive allowlist) and non-native
// linker rules (any PRE_BUILD/PRE_LINK/POST_BUILD cmake -E copy/copy_if_different
// into the build tree must declare its destination in BYPRODUCTS / Ninja outputs,
// apart from third_party/lemon's private co-located lempar.c template).
function checkSideEffects(build, g = graph(build)) {
    const errors = [];
    const ci = process.platform === 'win32' || isWindowsPath(slash(build));
    for (const edge of new Set(g.edges.values())) {
        if (nativeRule(edge.rule)) {
            errors.push(...sideEffectErrors(build, edge));
            continue;
        }
        if (!/_(?:EXECUTABLE|MODULE_LIBRARY|SHARED_LIBRARY)_LINKER__/.test(edge.rule)) continue;
        const vars = bindings(edge.raw);
        const mainRel = canonPath(relToBuild(build, edge.main), ci);
        const declared = new Set(edge.outs.map(o => canonPath(relToBuild(build, o), ci)));
        for (const hook of ['PRE_BUILD', 'PRE_LINK', 'POST_BUILD']) {
            const hookText = vars.get(hook);
            if (isNoopHook(hookText)) continue;
            let cwd = normPath(build);
            for (const seg of unwrapCmd(hookText).split(/\s+&&\s+/).map(s => s.trim()).filter(Boolean)) {
                if (isNoopHook(seg)) continue;
                const tokens = tokenizeCommand(seg);
                if (!tokens || !tokens.length) {
                    errors.push('malformed ' + hook + ' command on ' + edge.main);
                    continue;
                }
                if (tokens[0].toLowerCase() === 'cd') {
                    const dirArg = tokens[1]?.toLowerCase() === '/d' ? tokens[2] : tokens[1];
                    if (dirArg && dirArg !== '.') cwd = joinPath(cwd, dirArg);
                    continue;
                }
                if (toolBase(tokens[0]) === 'cmake' && tokens[1] === '-E' &&
                    (tokens[2] === 'copy_if_different' || tokens[2] === 'copy') && tokens.length >= 5) {
                    const dst = relToBuild(build, joinPath(cwd, tokens[tokens.length - 1]));
                    const dstCanon = canonPath(dst, ci);
                    // Lemon is imported only as a complete generator package.
                    // For the source build require the exact private template
                    // copy and the LINK_DEPENDS input that triggers a relink.
                    const source = canonPath(joinPath(cwd, tokens[3]), ci);
                    const isLemonTemplate = dstCanon === 'third_party/lemon/lempar.c' &&
                        /^third_party\/lemon\/lemon(?:\.exe)?$/.test(mainRel) &&
                        tokens.length === 5 && /\/third_party\/lemon\/lempar\.c$/.test(source) &&
                        edge.inputs.some(input => canonPath(joinPath(build, input), ci) === source);
                    if (isOutput(dst) && !isLemonTemplate && !declared.has(dstCanon)) {
                        errors.push('undeclared ' + hook + ' copy output ' + dst + ' on ' + edge.main);
                    }
                }
            }
        }
    }
    if (errors.length) {
        throw Error(errors.length + ' undeclared or unverified build side effects:\n' + errors.join('\n'));
    }
    return errors;
}

function detectHostProfile() {
    if (process.env.CREXX_QA_PROFILE) return process.env.CREXX_QA_PROFILE;
    if (process.platform === 'darwin') return process.arch === 'arm64' ? 'macos-arm64' : 'macos-x86_64';
    if (process.platform === 'win32') return 'windows-msvc';
    return 'linux-x86_64';
}

function auditBuildGraph(build, {
    targets = ['stage-product', 'qa-smoke'],
    skipPackageInputs = false,
    skipRuntimeAudit = false,
    skipCompilerInputs = false,
    host = detectHostProfile()
} = {}) {
    const resolved = path.resolve(build);
    if (!skipRuntimeAudit) runtimeAudit.check(resolved, targets);
    if (!skipCompilerInputs) compilerInputs.check(resolved);
    const g = graph(resolved);
    checkSideEffects(resolved, g);
    if (!skipPackageInputs) {
        auditInputs.audit({build: resolved, host, data: g, sourcesOnly: true});
    }
}

function configureTree(sourceDir, buildDir, extraArgs = []) {
    const args = [
        '-S', sourceDir,
        '-B', buildDir,
        '-G', 'Ninja',
        '-DCMAKE_BUILD_TYPE=Release',
        '-DCREXX_BUILD_RESEARCH_COMPILERS=OFF',
        '-DENABLE_LLAMA=OFF',
        '-DENABLE_PARSER_MODE=OFF',
        '-DCREXX_ENABLE_JIT=OFF',
        '-DCREXX_ALLOW_NETWORK_DOWNLOADS=OFF',
        ...extraArgs
    ];
    execFileSync('cmake', args, {cwd: sourceDir, stdio: 'inherit'});
}

function runFullPreflight({
    root = ROOT,
    skipUnitTests = false,
    portableDir = '',
    portableSha256 = '',
    importDir = '',
    bootstrapDir = ''
} = {}) {
    checkPrerequisites(root);
    const host = detectHostProfile();
    if (!skipUnitTests) {
        execFileSync(process.execPath, [
            '--test',
            path.join(root, 'scripts/tests/test_qa_pipeline.cjs'),
            path.join(root, 'scripts/tests/test_qa_portable.mjs')
        ], {cwd: root, stdio: 'inherit'});
    }
    const scratch = fs.mkdtempSync(path.join(os.tmpdir(), 'crexx-preflight-'));
    try {
        const sourceBuild = path.join(scratch, 'source-build');
        console.log('Preflight [source graph]: configuring fresh Release Ninja graph (graph-only check, no binaries executed)...');
        configureTree(root, sourceBuild);
        auditBuildGraph(sourceBuild, {host, skipPackageInputs: false});

        const hasPortable = Boolean(portableDir && portableSha256);
        const hasImport = Boolean(importDir || bootstrapDir);
        if ((portableDir && !portableSha256) || (!portableDir && portableSha256)) {
            throw Error('Both --portable-dir and --portable-sha256 are required when auditing a portable donor');
        }
        if (hasPortable || hasImport) {
            const importedBuild = path.join(scratch, 'imported-build');
            const extra = [];
            if (hasPortable) {
                extra.push('-DCREXX_QA_PORTABLE_DIR=' + path.resolve(portableDir),
                    '-DCREXX_QA_PORTABLE_SHA256=' + portableSha256);
            }
            if (importDir) extra.push('-DCREXX_QA_IMPORT=' + path.resolve(importDir));
            if (bootstrapDir) extra.push('-DCREXX_BOOTSTRAP_DIR=' + path.resolve(bootstrapDir));
            console.log('Preflight [imported graph]: configuring imported Release Ninja graph (graph-only check)...');
            configureTree(root, importedBuild, extra);
            auditBuildGraph(importedBuild, {host, skipPackageInputs: false});
        } else {
            console.log('Preflight [imported graph]: no attested portable/import directory supplied; imported CMake rules covered by unit fixture regressions.');
        }
        console.log('Preflight PASS: Ninja graph prerequisites, compiler inputs, runtime rules, package source closures, and POST_BUILD side effects verified.');
    } finally {
        fs.rmSync(scratch, {recursive: true});
    }
}

function main() {
    const {values, positionals} = parseArgs({
        allowPositionals: true,
        options: {
            build: {type: 'string'},
            'portable-dir': {type: 'string'},
            'portable-sha256': {type: 'string'},
            'import-dir': {type: 'string'},
            'bootstrap-dir': {type: 'string'},
            'skip-unit-tests': {type: 'boolean'},
            'skip-package-inputs': {type: 'boolean'},
            'skip-runtime-audit': {type: 'boolean'},
            'skip-compiler-inputs': {type: 'boolean'}
        }
    });
    const buildDir = values.build || positionals[0];
    if (buildDir) {
        const targets = positionals.length > (values.build ? 0 : 1)
            ? positionals.slice(values.build ? 0 : 1)
            : ['stage-product', 'qa-smoke'];
        auditBuildGraph(buildDir, {
            targets,
            skipPackageInputs: Boolean(values['skip-package-inputs']),
            skipRuntimeAudit: Boolean(values['skip-runtime-audit']),
            skipCompilerInputs: Boolean(values['skip-compiler-inputs'])
        });
        console.log('Verified Ninja graph preflight (runtime, compiler inputs, and side effects) for', path.resolve(buildDir));
        return;
    }
    runFullPreflight({
        skipUnitTests: Boolean(values['skip-unit-tests']),
        portableDir: values['portable-dir'] || '',
        portableSha256: values['portable-sha256'] || '',
        importDir: values['import-dir'] || '',
        bootstrapDir: values['bootstrap-dir'] || ''
    });
}

if (require.main === module) {
    main();
}

module.exports = {
    checkPrerequisites,
    auditBuildGraph,
    checkSideEffects,
    runFullPreflight
};

'use strict';

const {test} = require('node:test');
const assert = require('node:assert/strict');
const fs = require('node:fs');
const path = require('node:path');
const {execFileSync} = require('node:child_process');
const {create, cleanup} = require('../../tools/qa_workspace.cjs');
const risk = require('../qa-risk-plan.cjs');
const bench = require('../qa-portable-benchmark.cjs');
const matrix = require('../ci-release-matrix.cjs');

test('M3 risk planner defaults to opt-in OFF (full matrix), supports 1-flag legacy recovery, and provides a 1-switch default promotion path', () => {
    assert.equal(risk.DEFAULT_RISK_SELECTION, false, 'risk selection must ship opt-in (off by default) pending Gate G3 proof');
    assert.equal(risk.DEFAULT_PORTABLE_PRODUCER, 'linux-x86_64', 'canonical portable producer must remain linux-x86_64 until compared');

    // 1. Default behavior (enableRiskSelection undefined -> uses DEFAULT_RISK_SELECTION=false): runs full 5-host matrix!
    const defaultOff = risk.planRiskSelection({
        changedFiles: ['docs/README.md'],
        event: 'pull_request',
        ref: 'refs/heads/develop'
    });
    assert.equal(defaultOff.selectionMode, 'opt-in-disabled-full-matrix');
    assert.deepEqual(defaultOff.selectedCores, risk.ALL_CORE_IDS);
    assert.equal(defaultOff.lanes.optimizerParity, true);
    assert.equal(defaultOff.lanes.llama, true);

    // 2. Opt-in enabled (`enableRiskSelection: true`) on docs-only skips all 5 C/Rexx Core builds!
    const docsOptIn = risk.planRiskSelection({
        changedFiles: ['docs/books/crexx_programming_guide/levelb_tutorial.md', 'README.md'],
        event: 'pull_request',
        ref: 'refs/heads/develop',
        enableRiskSelection: true
    });
    assert.equal(docsOptIn.selectionMode, 'risk-selected');
    assert.deepEqual(docsOptIn.selectedCores, []);
    assert.equal(docsOptIn.lanes.docs, true);
    assert.equal(docsOptIn.lanes.optimizerParity, false);
    assert.equal(docsOptIn.lanes.llama, false);
    assert.deepEqual(docsOptIn.packages.invalidated, []);

    // 3. Complete later default switch path (`defaultRiskSelection: true` with no per-run opt-in flag)
    const promotedDefault = risk.planRiskSelection({
        changedFiles: ['lib/rxfnsg/rexx/http.crexx'],
        event: 'pull_request',
        ref: 'refs/heads/develop',
        defaultRiskSelection: true
    });
    assert.equal(promotedDefault.selectionMode, 'risk-selected');
    assert.deepEqual(promotedDefault.selectedCores, ['linux-x64', 'macos-arm64', 'windows-x64']);
    assert.equal(promotedDefault.lanes.optimizerParity, false);
    assert.equal(promotedDefault.lanes.llama, false);
    assert.equal(promotedDefault.lanes.docs, true);

    // 4. 1-flag full-matrix recovery (`legacyFullMatrix: true`) overrides EVEN `defaultRiskSelection: true` and `enableRiskSelection: true`!
    const recovered = risk.planRiskSelection({
        changedFiles: ['docs/README.md'],
        event: 'pull_request',
        ref: 'refs/heads/develop',
        enableRiskSelection: true,
        defaultRiskSelection: true,
        legacyFullMatrix: true
    });
    assert.equal(recovered.selectionMode, 'legacy-recovery-full-matrix');
    assert.deepEqual(recovered.selectedCores, risk.ALL_CORE_IDS);
    assert.equal(recovered.lanes.optimizerParity, true);
    assert.equal(recovered.lanes.llama, true);

    // 5. Delivery gates (`refs/tags/v1.0.0`, `refs/heads/master`) NEVER down-select even when risk selection is enabled!
    for (const ref of ['refs/tags/v1.0.0-beta.4', 'refs/heads/master']) {
        const gate = risk.planRiskSelection({
            changedFiles: ['docs/README.md'],
            event: 'push',
            ref,
            enableRiskSelection: true,
            defaultRiskSelection: true
        });
        assert.equal(gate.selectionMode, 'delivery-gate-full-matrix');
        assert.deepEqual(gate.selectedCores, risk.ALL_CORE_IDS);
    }
});

test('M3 risk planner classifies VM, library, plugin, C compiler, Level L, importer, and hard-invalidator edits accurately', () => {
    // Importer/CI edit invalidates 0 qa-* packages
    const importerPlan = risk.planRiskSelection({
        changedFiles: ['scripts/qa-actions.cjs', 'scripts/steward.cjs', 'CMakePresets.json'],
        enableRiskSelection: true
    });
    assert.deepEqual(importerPlan.packages.invalidated, []);
    assert.equal(importerPlan.lanes.qaTarget, 'qa-essential');
    assert.equal(importerPlan.lanes.optimizerParity, false);

    // VM body edit triggers vmAsanPanel + 4 concrete VM ABI hosts, 0 optimizer-parity
    const vmPlan = risk.planRiskSelection({
        changedFiles: ['interpreter/rxvmintp.c'],
        enableRiskSelection: true
    });
    assert.deepEqual(vmPlan.categories, ['vm-only']);
    assert.deepEqual(vmPlan.selectedCores, ['linux-x64', 'macos-arm64', 'windows-x64', 'windows-mingw']);
    assert.equal(vmPlan.lanes.vmAsanPanel, true);
    assert.equal(vmPlan.lanes.optimizerParity, false);
    assert.equal(vmPlan.packages.invalidated.includes('bootstrap-tools'), false);
    assert.equal(vmPlan.packages.invalidated.includes('foundation'), false);
    assert.equal(vmPlan.packages.invalidated.includes('dependencies'), false);
    const vmWithPinnedBootLib = risk.computeInvalidatedPackages(['interpreter/rxvmintp.c'], {
        pin: (_h, k) => (k === 'bootstrap-tools' || k === 'bootstrap-library') ? {digest: 'sha256:' + 'a'.repeat(64)} : null
    });
    assert.equal(vmWithPinnedBootLib.invalidated.includes('bootstrap-library'), false);

    // Hard invalidator (`binutils/include/rxops.h`) escalates to full 5-host matrix + optimizer-parity + VM ASan
    const hardPlan = risk.planRiskSelection({
        changedFiles: ['binutils/include/rxops.h'],
        enableRiskSelection: true
    });
    assert.deepEqual(hardPlan.selectedCores, risk.ALL_CORE_IDS);
    assert.equal(hardPlan.lanes.optimizerParity, true);
    assert.equal(hardPlan.lanes.vmAsanPanel, true);
    assert.equal(hardPlan.lanes.llama, true);

    // Mixed commit (`docs/` + `compiler/rxcp_ast.c`) unions requirements cleanly
    const mixedPlan = risk.planRiskSelection({
        changedFiles: ['docs/QA.md', 'compiler/rxcp_ast.c'],
        enableRiskSelection: true
    });
    assert.equal(mixedPlan.lanes.docs, true);
    assert.equal(mixedPlan.lanes.optimizerParity, true);
    assert.ok(mixedPlan.selectedCores.includes('linux-x64'));
    assert.match(risk.renderMarkdownSummary(mixedPlan), /cREXX Risk-Based QA Selection/);
});

test('M3 portable producer benchmark records queue, transfer, build, and receipt verification while excluding unrelated platform costs and holding linux-x86_64 default', t => {
    const root = create();
    t.after(() => cleanup(root));

    const exe = process.platform === 'win32' ? '.exe' : '';
    const fakeBuild = path.join(root, 'fake-release-build');
    for (const rel of bench.portableFiles()) {
        const dst = path.join(fakeBuild, rel);
        fs.mkdirSync(path.dirname(dst), {recursive: true});
        const payload = rel.endsWith('.rxbin')
            ? Buffer.concat([Buffer.from('cReXx008'), Buffer.from('portable-bytes:' + rel)])
            : Buffer.from('text-fixture:' + rel + '\n');
        fs.writeFileSync(dst, payload);
    }
    fs.mkdirSync(path.join(fakeBuild, 'bin'), {recursive: true});
    fs.writeFileSync(path.join(fakeBuild, 'bin/rxfs.rxplugin'), 'fake-rxfs-plugin');
    // Distinct rxbvm and rxtvm binaries
    fs.writeFileSync(path.join(fakeBuild, 'bin/rxbvm' + exe), 'rxbvm-binary-bytes');
    fs.writeFileSync(path.join(fakeBuild, 'bin/rxtvm' + exe), 'rxtvm-binary-bytes');

    const mockSpawn = (toolPath, args, opts) => {
        const base = path.basename(toolPath).replace(/\.exe$/i, '');
        if (base === 'llrxascataloggen') {
            fs.writeFileSync(path.join(opts.cwd, args[0]), 'catalogue-v1\n');
            return {status: 0, stdout: Buffer.alloc(0), stderr: Buffer.alloc(0)};
        }
        if (base === 'rxpa-contract') {
            const oIdx = args.indexOf('-o');
            fs.writeFileSync(path.join(opts.cwd, args[oIdx + 1]), Buffer.concat([Buffer.from('cReXx008'), Buffer.from('rxfs-contract')]));
            return {status: 0, stdout: Buffer.alloc(0), stderr: Buffer.alloc(0)};
        }
        if (base === 'rxc') {
            fs.writeFileSync(path.join(opts.cwd, 'consumer.rxas'), '.rxas\n');
            return {status: 0, stdout: Buffer.alloc(0), stderr: Buffer.alloc(0)};
        }
        if (base === 'rxas') {
            fs.writeFileSync(path.join(opts.cwd, 'consumer.rxbin'), Buffer.concat([Buffer.from('cReXx008'), Buffer.from('probe-v1')]));
            return {status: 0, stdout: Buffer.alloc(0), stderr: Buffer.alloc(0)};
        }
        if (base === 'rxlink') {
            fs.writeFileSync(path.join(opts.cwd, 'joined.rxbin'), Buffer.concat([Buffer.from('cReXx008'), Buffer.from('joined-v1')]));
            return {status: 0, stdout: Buffer.alloc(0), stderr: Buffer.alloc(0)};
        }
        if (base === 'rxbvm' || base === 'rxtvm') {
            if (args.includes('test_context_output.rxbin')) {
                return {status: 0, stdout: Buffer.from('SAA_PRIVATE\n'), stderr: Buffer.from('SAA_ERROR_PRIVATE')};
            }
            if (args.includes('test_initializer_lineage.rxbin')) {
                return {status: 0, stdout: Buffer.from('probe'), stderr: Buffer.alloc(0)};
            }
            return {status: 0, stdout: Buffer.from('MIX 0 6 1\n'), stderr: Buffer.alloc(0)};
        }
        throw Error('Unexpected tool ' + base);
    };

    const commit = 'd'.repeat(40);
    const dslTag = 'e'.repeat(40);
    // Ensure build.ninja exists so `produceBenchmark` with `skipBuild: true` skips cmake configure
    fs.writeFileSync(path.join(fakeBuild, 'build.ninja'), '# synthetic\n');

    const linuxReceiptPath = path.join(root, 'receipt-linux.json');
    const macReceiptPath = path.join(root, 'receipt-macos.json');
    const linuxReceipt = bench.produceBenchmark({
        buildDir: fakeBuild,
        outputDir: path.join(root, 'out-linux'),
        receiptPath: linuxReceiptPath,
        profile: 'linux-x86_64',
        commit,
        dslTag,
        queueSeconds: 3,
        seedRestoreSeconds: 8.5,
        llvmSetupSeconds: 45, // Excluded from net comparable core cost!
        skipBuild: true,
        runSpawn: mockSpawn
    });
    linuxReceipt.timings.producerBuildSeconds = 920;

    const macReceipt = bench.produceBenchmark({
        buildDir: fakeBuild,
        outputDir: path.join(root, 'out-macos'),
        receiptPath: macReceiptPath,
        profile: 'macos-arm64',
        commit,
        dslTag,
        seedRestoreSeconds: 7.5,
        llvmSetupSeconds: 31, // Excluded from net comparable core cost!
        skipBuild: true,
        runSpawn: mockSpawn
    });
    macReceipt.timings.producerBuildSeconds = 810;

    // Simulate GitHub Actions API jobs response for macos-arm64 queue calculation + artifact upload/download transfer
    const jobsApiPayload = {
        jobs: [
            {name: 'Benchmark / Portable benchmark macos-arm64', created_at: '2026-12-22T12:00:00Z', started_at: '2026-12-22T12:00:14Z'}
        ]
    };
    const transferTimings = {
        'linux-x86_64': {uploadSeconds: 2.1, downloadSeconds: 1.4, consumerSeconds: 0.75},
        'macos-arm64': {uploadSeconds: 2.5, downloadSeconds: 1.5, consumerSeconds: 0.5}
    };

    const cmp = bench.compareReceipts(linuxReceipt, macReceipt, {transferTimings, jobsApiPayload});
    assert.equal(cmp.defaultHostHeld, 'linux-x86_64');
    assert.equal(cmp.parity.byteIdentical, true);
    assert.equal(cmp.hosts['macos-arm64'].queueSeconds, 14);
    assert.equal(cmp.hosts['linux-x86_64'].transferSeconds, 3.5);
    assert.equal(cmp.hosts['macos-arm64'].transferSeconds, 4);
    // Notice LLVM setup (45s / 31s) is excluded from netComparableSeconds!
    assert.equal(
        cmp.hosts['linux-x86_64'].netComparableSeconds,
        Number((3 + 8.5 + 0 + 920 + linuxReceipt.timings.exportAndVerifySeconds + 3.5 + 0.75).toFixed(3))
    );
    // Delta here is ~99s (< 300s 5-minute threshold), so recommendation retains linux-x86_64!
    assert.equal(cmp.candidateRecommendation, 'retain-linux-x86_64');
    assert.match(bench.renderComparisonMarkdown(cmp), /Same-Input Portable RXBIN Producer Benchmark/);

    assert.throws(() => bench.compareReceipts(linuxReceipt, macReceipt, {transferTimings}), /Missing queue/);
    assert.throws(() => bench.compareReceipts(linuxReceipt, macReceipt, {jobsApiPayload}), /invalid benchmark timing/);
    for (const mismatch of [{seeded: true}, {parser: 'b'.repeat(40)}]) {
        assert.throws(() => bench.compareReceipts(linuxReceipt, {...macReceipt, ...mismatch}), /different parser or seed/);
    }
    const incomplete = structuredClone(macReceipt);
    delete incomplete.payload.files['probe.rxbin'];
    assert.throws(() => bench.compareReceipts(linuxReceipt, incomplete), /Incomplete portable inventory/);
    assert.throws(() => bench.compareReceipts(linuxReceipt, {...macReceipt, targets: ['library']}),
        /Unexpected benchmark producer or targets/);

    // The workflow writes the upload into each receipt and downloads into a separate file.
    const transfer = path.join(root, 'transfer.json');
    const jobs = path.join(root, 'jobs.json');
    const output = path.join(root, 'comparison.json');
    linuxReceipt.timings.uploadTransferSeconds = 2.1;
    macReceipt.timings.uploadTransferSeconds = 2.5;
    fs.writeFileSync(linuxReceiptPath, JSON.stringify(linuxReceipt));
    fs.writeFileSync(macReceiptPath, JSON.stringify(macReceipt));
    fs.writeFileSync(transfer, JSON.stringify({
        'linux-x86_64': {downloadSeconds: 1.4}, 'macos-arm64': {downloadSeconds: 1.5}
    }));
    fs.writeFileSync(jobs, JSON.stringify(jobsApiPayload));
    const checked = [];
    const prove = (dir, build, manifest, profile, admit) => {
        assert.equal(build, fakeBuild);
        assert.equal(profile, 'linux-x86_64');
        assert.equal(admit, true);
        checked.push([dir, manifest.producer]);
    };
    const linuxDir = path.join(root, 'out-linux');
    const macDir = path.join(root, 'out-macos');
    bench.main(['compare', '--linux', linuxReceiptPath, '--macos', macReceiptPath,
        '--commit', commit, '--dsl-tag', dslTag, '--receiver', fakeBuild,
        '--linux-payload', linuxDir, '--macos-payload', macDir,
        '--transfer-json', transfer, '--jobs-json', jobs, '--output', output],
    {prove, summary: ''});
    const written = JSON.parse(fs.readFileSync(output, 'utf8'));
    assert.equal(written.hosts['linux-x86_64'].transferSeconds, 3.5);
    assert.equal(written.hosts['macos-arm64'].transferSeconds, 4);
    assert.deepEqual(checked, [[linuxDir, 'linux-x86_64'], [macDir, 'macos-arm64']]);
    assert.throws(() => bench.consumePayload(macDir, fakeBuild, linuxReceipt, prove), /differs from receipt/);
    fs.appendFileSync(path.join(macDir, 'probe.rxbin'), 'altered');
    assert.throws(() => bench.consumePayload(macDir, fakeBuild, macReceipt, prove), /differs from receipt/);
    assert.equal(checked.length, 2);
});

test('M3 ci-release-matrix computeOutputs preserves default full matrix, honors opt-in risk selection, 1-switch default variable, and 1-flag legacy recovery', () => {
    // 1. Default (opt-in OFF): full 5-host core_jobs + llama_jobs even on docs-only edit
    const defaultOut = matrix.computeOutputs({
        CREXX_CANDIDATE_LANE: 'base',
        GITHUB_EVENT_NAME: 'pull_request',
        GITHUB_REF: 'refs/heads/develop',
        CREXX_CI_CHANGED_FILES: 'docs/README.md'
    });
    assert.equal(defaultOut.selection_mode, 'opt-in-disabled-full-matrix');
    assert.deepEqual(Object.keys(defaultOut.core_jobs).sort(), ['linux-x64', 'macos-arm64', 'macos-x86_64', 'windows-x64']);
    assert.equal(defaultOut.run_mingw, true);
    assert.equal(defaultOut.run_optimizer_parity, true);

    // 2. Opt-in ON (`CREXX_CI_RISK_SELECTION=true`) on docs-only edit skips all 4 core_jobs + mingw + llama + optimizer-parity!
    const docsOut = matrix.computeOutputs({
        CREXX_CANDIDATE_LANE: 'base',
        GITHUB_EVENT_NAME: 'pull_request',
        GITHUB_REF: 'refs/heads/develop',
        CREXX_CI_RISK_SELECTION: 'true',
        CREXX_CI_CHANGED_FILES: 'docs/README.md'
    });
    assert.equal(docsOut.selection_mode, 'risk-selected');
    assert.deepEqual(docsOut.core_jobs, {});
    assert.deepEqual(docsOut.llama_jobs, {});
    assert.equal(docsOut.run_mingw, false);
    assert.equal(docsOut.run_docs, true);
    assert.equal(docsOut.run_optimizer_parity, false);

    // 3. Later 1-switch default promotion (`CREXX_CI_DEFAULT_RISK_SELECTION=true`) activates risk selection automatically
    const defaultPromoted = matrix.computeOutputs({
        CREXX_CANDIDATE_LANE: 'base',
        GITHUB_EVENT_NAME: 'pull_request',
        GITHUB_REF: 'refs/heads/develop',
        CREXX_CI_DEFAULT_RISK_SELECTION: 'true',
        CREXX_CI_CHANGED_FILES: 'examples/hello.rexx'
    });
    assert.equal(defaultPromoted.selection_mode, 'risk-selected');
    assert.deepEqual(Object.keys(defaultPromoted.core_jobs).sort(), ['linux-x64', 'macos-arm64']);
    assert.equal(defaultPromoted.run_mingw, false);
    assert.equal(defaultPromoted.qa_target, 'qa-smoke');

    // 4. 1-flag legacy recovery (`CREXX_CI_LEGACY_FULL_MATRIX=true`) overrides both opt-in and default promotion!
    const recovered = matrix.computeOutputs({
        CREXX_CANDIDATE_LANE: 'base',
        GITHUB_EVENT_NAME: 'pull_request',
        GITHUB_REF: 'refs/heads/develop',
        CREXX_CI_RISK_SELECTION: 'true',
        CREXX_CI_DEFAULT_RISK_SELECTION: 'true',
        CREXX_CI_LEGACY_FULL_MATRIX: 'true',
        CREXX_CI_CHANGED_FILES: 'docs/README.md'
    });
    assert.equal(recovered.selection_mode, 'legacy-recovery-full-matrix');
    assert.deepEqual(Object.keys(recovered.core_jobs).sort(), ['linux-x64', 'macos-arm64', 'macos-x86_64', 'windows-x64']);
    assert.equal(recovered.run_mingw, true);

    const windows = matrix.computeOutputs({CREXX_CANDIDATE_LANE: 'windows',
        GITHUB_EVENT_NAME: 'workflow_dispatch', GITHUB_REF: 'refs/heads/develop',
        CREXX_CI_RISK_SELECTION: 'true', CREXX_CI_CHANGED_FILES: 'README.md'});
    assert.deepEqual(Object.keys(windows.core_jobs), ['windows-x64']);
    assert.equal(windows.run_mingw, false);

    // A develop publication always consumes all five hosts, every base plugin, docs and parity.
    for (const file of ['scripts/crexx-dev.cjs', 'README.md', 'interpreter/rxvmintp.c']) {
        const devPush = matrix.computeOutputs({
            CREXX_CANDIDATE_LANE: 'base',
            GITHUB_EVENT_NAME: 'push',
            GITHUB_REF: 'refs/heads/develop',
            CREXX_CI_DEFAULT_RISK_SELECTION: 'true',
            CREXX_CI_DOWNSELECT_DEVELOP_PUSH: 'true',
            CREXX_CI_CHANGED_FILES: file
        });
        assert.equal(devPush.selection_mode, 'delivery-gate-full-matrix');
        assert.deepEqual(devPush.core_jobs, defaultOut.core_jobs);
        assert.deepEqual(devPush.llama_jobs, defaultOut.llama_jobs);
        assert.equal(devPush.run_mingw, true);
        assert.equal(devPush.run_docs, true);
        assert.equal(devPush.run_optimizer_parity, true);
        assert.equal(devPush.qa_target, 'qa-smoke');
    }
});

test('M3 manual selection compares the checked-out parent and fails closed for an empty or unresolved diff', () => {
    const env = {CREXX_CANDIDATE_LANE: 'base', CREXX_CI_RISK_SELECTION: 'true',
        GITHUB_REF: 'refs/heads/develop', GITHUB_EVENT_NAME: 'workflow_dispatch'};
    assert.deepEqual(risk.detectChangedFiles({event: 'workflow_dispatch', eventPath: '', runGit(args) {
        assert.deepEqual(args, ['diff', '--no-renames', '--name-only', '-z', 'HEAD^1', 'HEAD', '--']);
        return 'docs/QA.md\0compiler/old.c\0';
    }}), ['compiler/old.c', 'docs/QA.md']);
    for (const override of [
        {CREXX_CI_CHANGED_FILES: ''},
        {CREXX_CI_BASE_REF: 'HEAD'},
        {GITHUB_EVENT_NAME: 'pull_request'}
    ]) {
        const out = matrix.computeOutputs({...env, ...override});
        assert.equal(out.selection_mode, 'unknown-diff-full-matrix');
        assert.equal(Object.keys(out.core_jobs).length, 4);
        assert.equal(out.run_mingw, true);
        assert.equal(out.run_optimizer_parity, true);
        assert.equal(out.qa_target, 'qa-smoke');
    }
});

test('M3 actual Git tree diff reaches the Actions entry point and renders the selection summary', t => {
    const repo = path.resolve(__dirname, '../..');
    if (!fs.existsSync(path.join(repo, '.git'))) return t.skip('Source export has no Git objects');
    const root = create();
    t.after(() => cleanup(root));
    // Tree IDs give a stable non-empty comparison even on a shallow or empty merge checkout.
    const [base, head] = execFileSync('git', ['rev-parse', 'HEAD:docs', 'HEAD:cmake'],
        {cwd: repo, encoding: 'utf8'}).trim().split(/\r?\n/);
    const env = {...process.env, GITHUB_EVENT_NAME: 'workflow_dispatch', GITHUB_EVENT_PATH: '',
        GITHUB_REF: 'refs/heads/develop', CREXX_CANDIDATE_LANE: 'base',
        CREXX_CI_BASE_REF: base, CREXX_CI_HEAD_REF: head, CREXX_CI_RISK_SELECTION: 'true',
        CREXX_CI_LEGACY_FULL_MATRIX: 'false', GITHUB_OUTPUT: path.join(root, 'output'),
        GITHUB_STEP_SUMMARY: path.join(root, 'summary')};
    delete env.CREXX_CI_CHANGED_FILES;
    execFileSync(process.execPath, ['scripts/ci-release-matrix.cjs'], {cwd: repo, env});
    assert.match(fs.readFileSync(env.GITHUB_OUTPUT, 'utf8'), /^selection_mode=risk-selected$/m);
    assert.match(fs.readFileSync(env.GITHUB_STEP_SUMMARY, 'utf8'), /build-and-driver/);
});

test('M3 benchmark and activation workflow arguments match the CLI', () => {
    const repoRoot = path.resolve(__dirname, '../..');

    // Audit every long `--flag` passed to `qa-portable-benchmark.cjs` in `.github/workflows/qa-portable-benchmark.yml`
    const wfText = fs.readFileSync(path.join(repoRoot, '.github/workflows/qa-portable-benchmark.yml'), 'utf8');
    const knownFlags = new Set([
        '--build', '--output', '--receipt', '--profile', '--jobs', '--commit',
        '--qa-import', '--dsl-tag', '--disable-parser', '--queue-seconds',
        '--seed-restore-seconds', '--llvm-setup-seconds', '--skip-build',
        '--linux', '--linux-receipt', '--macos', '--macos-receipt',
        '--transfer-json', '--jobs-json', '--llvm-dir', '--receiver', '--linux-payload', '--macos-payload'
    ]);
    for (const block of wfText.split(/\r?\n/)) {
        if (!block.includes('qa-portable-benchmark.cjs') && !block.includes('qa_portable_benchmark.crexx') && !block.includes('args+=') && !block.includes('args=(') && !/^\s*--[a-z-]+/.test(block)) {
            continue;
        }
        for (const m of block.matchAll(/--[a-z][a-z0-9-]*/g)) {
            assert.ok(knownFlags.has(m[0]), `workflow flag ${m[0]} is not recognized by qa-portable-benchmark.cjs`);
        }
    }

    // Verify `build.yml` exposes `qa-portable-benchmark`, `risk_selection`, and `legacy_full_matrix`
    const buildYml = fs.readFileSync(path.join(repoRoot, '.github/workflows/build.yml'), 'utf8');
    assert.match(buildYml, /qa-portable-benchmark/);
    assert.match(buildYml, /risk_selection:/);
    assert.match(buildYml, /legacy_full_matrix:/);
    assert.match(buildYml, /Checkout version file[\s\S]*?fetch-depth: 2\s+ref:/);
    assert.match(buildYml, /required: .*selection_mode == 'risk-selected' && needs\.core-linux\.result == 'skipped'/);
    assert.match(buildYml, /github\.event_name == 'workflow_dispatch' && inputs\.lane == 'base' &&\s+\(needs\.version\.outputs\.selection_mode == 'risk-selected' \|\| needs\.version\.outputs\.selection_mode == 'unknown-diff-full-matrix'/);
    assert.match(wfText, /id: dl_mac\n[\s\S]*?pattern: portable-benchmark-receipt-/);
    assert.match(wfText, /--receiver .*[\s\S]*?--linux-payload .*--macos-payload /);
});

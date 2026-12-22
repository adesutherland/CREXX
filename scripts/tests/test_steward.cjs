'use strict';

const {test} = require('node:test');
const assert = require('node:assert/strict');
const fs = require('node:fs');
const os = require('node:os');
const path = require('node:path');
const {execFileSync} = require('node:child_process');
const steward = require('../steward.cjs');
const seed = require('../qa-seed.cjs');

const REPO = path.resolve(__dirname, '../..');

// Hosted checkouts and exported candidates can have a detached HEAD.
function expectedBranch() {
    return execFileSync('git', ['branch', '--show-current'], {cwd: REPO, encoding: 'utf8'}).trim() || 'HEAD';
}

function withScratch(fn) {
    const dir = fs.mkdtempSync(path.join(os.tmpdir(), 'crexx-steward-test-'));
    try {
        return fn(dir);
    } finally {
        fs.rmSync(dir, {recursive: true});
    }
}

test('real local readbacks: status, worktrees, seeds status and offline release-audit', () => {
    const st = steward.getStatus({root: REPO, offline: true});
    assert.equal(st.branch, expectedBranch());
    assert.match(st.head, /^[0-9a-f]{40}$/);
    assert.equal(st.remote.available, false);
    assert.equal(st.remote.status, 'UNAVAILABLE');
    assert.ok(st.openSanitizerBlockers.some(s => s.id === 'SAN-016' || s.id === 'SAN-017'));
    assert.ok(!st.openSanitizerBlockers.some(s => s.id === 'SAN-015' || s.id === 'SAN-014'));

    const wt = steward.getWorktrees({root: REPO});
    assert.ok(wt.count >= 1);
    assert.ok(wt.worktrees.some(w => path.resolve(w.path) === REPO));

    const seeds = steward.manageSeeds('status', {root: REPO});
    assert.equal(seeds.action, 'status');
    assert.ok(seeds.rows.length >= 5);
    for (const row of seeds.rows) {
        assert.match(row.workingTreeCompatibility, /^[0-9a-f]{64}$/);
    }

    const audit = steward.releaseAudit({target: 'master', root: REPO, offline: true});
    assert.equal(audit.settingsMutated, false);
    assert.equal(audit.verdict, 'NO-GO');
    assert.equal(audit.protection.available, false);
    assert.equal(audit.protection.status, 'UNAVAILABLE');
    assert.ok(audit.blockers.some(b => b.includes('Open sanitizer worklist items')));
    assert.ok(audit.blockers.some(b => b.includes('Live branch-protection check unavailable')));
});

test('worktrees identifies unpushed commits that would be lost before removal', () => {
    const fakeGit = (args, {cwd} = {}) => {
        const cmd = args.join(' ');
        if (cmd === 'worktree list --porcelain') {
            return [
                'worktree /repo/main',
                'HEAD ' + 'a'.repeat(40),
                'branch refs/heads/develop',
                '',
                'worktree /repo/feature-wt',
                'HEAD ' + 'b'.repeat(40),
                'detached'
            ].join('\n');
        }
        if (cmd.startsWith('rev-parse --verify ')) return 'a'.repeat(40);
        if (cmd === 'status --porcelain') return cwd === '/repo/feature-wt' ? ' M compiler/rxc.c' : '';
        if (args[0] === 'log' && args[2] === 'b'.repeat(40)) return 'b1234567 Unpushed local experiment';
        return '';
    };

    const res = steward.getWorktrees({root: '/repo/main', git: fakeGit});
    assert.equal(res.count, 2);
    assert.equal(res.worktrees[0].safeToRemoveCleanly, true);
    assert.equal(res.worktrees[1].wouldLoseCommitsCount, 1);
    assert.deepEqual(res.worktrees[1].wouldLoseCommits, ['b1234567 Unpushed local experiment']);
    assert.equal(res.worktrees[1].safeToRemoveCleanly, false);
});

test('diagnose and verify-run require exact Core jobs, ignore skipped optional jobs, check push gates and prefer push SHA runs', () => {
    const offline = steward.diagnoseRun('99999', {
        gh: () => { throw Error('network unreachable'); }
    });
    assert.equal(offline.ok, false);
    assert.equal(offline.available, false);
    assert.equal(offline.status, 'UNAVAILABLE');

    const sha = '3649312e67c259ff92fe086874790ebd13fe1bd3';
    const makeJob = (id, name, conclusion = 'success') => ({
        id,
        name,
        status: 'completed',
        conclusion,
        created_at: '2026-12-22T10:00:00Z',
        started_at: '2026-12-22T10:00:10Z',
        completed_at: '2026-12-22T10:05:10Z',
        steps: [
            {number: 1, name: 'Checkout', conclusion, started_at: '2026-12-22T10:00:10Z', completed_at: '2026-12-22T10:00:25Z'},
            {number: 2, name: 'Restore verified release inputs', conclusion, started_at: '2026-12-22T10:00:25Z', completed_at: '2026-12-22T10:01:00Z'},
            {number: 3, name: 'Build Release user product', conclusion, started_at: '2026-12-22T10:01:00Z', completed_at: '2026-12-22T10:04:00Z'},
            {number: 4, name: 'Run fast candidate QA', conclusion, started_at: '2026-12-22T10:04:00Z', completed_at: '2026-12-22T10:05:10Z'}
        ]
    });

    function buildMockJobs({omitMsvcCore = false, failBooks = false, skipPortableSave = false} = {}) {
        const profiles = ['linux-x86_64', 'macos-arm64', 'macos-x86_64', 'windows-msvc', 'windows-mingw'];
        let id = 1;
        const jobs = [
            makeJob(id++, 'Determine Version Metadata'),
            ...profiles.map(p => makeJob(id++, 'Opt-in compiler generations on ' + p, 'skipped')),
            makeJob(id++, 'qa-selection', 'skipped'),
            makeJob(id++, '${{ matrix.mode }} ${{ matrix.component }} on ${{ matrix.profile }}', 'skipped'),
            makeJob(id++, 'Comprehensive ${{ matrix.name }}', 'skipped'),
            makeJob(id++, 'Create GitHub Release', 'skipped'),
            makeJob(id++, 'Core linux-x64'),
            makeJob(id++, 'Core macos-arm64'),
            makeJob(id++, 'Core macos-x86_64'),
            ...(omitMsvcCore ? [] : [makeJob(id++, 'Core windows-x64')]),
            makeJob(id++, 'Windows MinGW core quality gate (no binary delivery) / configurations'),
            makeJob(id++, 'Windows MinGW core quality gate (no binary delivery) / Core windows-mingw (mingw)'),
            makeJob(id++, 'Linux Debug Optimizer Parity'),
            makeJob(id++, 'Plugin Windows x64 Vulkan (MSVC)'),
            makeJob(id++, 'Plugin Linux x64 Vulkan'),
            makeJob(id++, 'Plugin macOS arm64 Metal'),
            makeJob(id++, 'Plugin macOS x86_64 CPU'),
            makeJob(id++, 'Verify selected plugin results'),
            ...profiles.map(p => makeJob(id++, 'Verify GitHub Packages on ' + p)),
            ...profiles.map(p => makeJob(id++, 'portable-proof / Relocate Linux bytecode on ' + p)),
            makeJob(id++, 'portable-save', skipPortableSave ? 'skipped' : 'success'),
            makeJob(id++, 'Publish Dev Snapshot'),
            {
                id: id++,
                name: 'Build Linux books / Linux four-book PDFs',
                status: 'completed',
                conclusion: failBooks ? 'failure' : 'success',
                started_at: '2026-12-22T10:05:10Z',
                completed_at: '2026-12-22T10:06:10Z',
                steps: [
                    {number: 1, name: 'Build and validate versioned books', conclusion: failBooks ? 'failure' : 'success', started_at: '2026-12-22T10:05:10Z', completed_at: '2026-12-22T10:06:10Z'}
                ]
            }
        ];
        return jobs;
    }

    function makeMockGh(opts = {}) {
        return endpoint => {
            if (endpoint.includes('workflows/build.yml/runs')) {
                return {
                    workflow_runs: [
                        // Newer manual workflow_dispatch run on the same SHA must NOT mask the canonical push run!
                        {id: 5089, name: 'Build CREXX', head_sha: sha, head_branch: 'develop', event: 'workflow_dispatch', status: 'completed', conclusion: 'failure'},
                        {id: 5001, name: 'Build CREXX', head_sha: sha, head_branch: 'develop', event: 'push', status: 'completed', conclusion: 'success'}
                    ]
                };
            }
            if (endpoint.endsWith('/runs/5001')) {
                return {
                    id: 5001, name: 'Build CREXX', head_sha: sha, head_branch: 'develop',
                    event: 'push', status: 'completed', conclusion: 'success', html_url: 'https://example.invalid/runs/5001'
                };
            }
            if (endpoint.includes('/runs/5001/jobs')) return {jobs: buildMockJobs(opts)};
            if (endpoint.includes('/runs/5001/artifacts')) {
                return {artifacts: opts.failBooks ? [] : [{id: 91, name: 'documentation-release-asset', size_in_bytes: 1048576, expired: false}]};
            }
            if (endpoint.includes('codeql-analysis.yml/runs')) {
                return {workflow_runs: [{id: 7001, status: 'completed', conclusion: 'success'}]};
            }
            throw Error('unexpected endpoint ' + endpoint);
        };
    }

    // 1. Complete green push with skipped optional generation/release jobs passes, and SHA resolution picks push 5001 over newer manual 5089
    const greenBySha = steward.verifyRun(sha, {gh: makeMockGh()});
    assert.equal(greenBySha.run.id, 5001);
    assert.equal(greenBySha.allHostsPassed, true);
    assert.equal(greenBySha.allRequiredGatesPassed, true);
    assert.equal(greenBySha.books.ok, true);
    assert.equal(greenBySha.codeql.passed, true);
    assert.equal(greenBySha.ok, true);

    // 2. Missing Core windows-x64 FAILS even though Plugin Windows x64 Vulkan (MSVC) succeeded!
    const missingMsvc = steward.verifyRun('5001', {gh: makeMockGh({omitMsvcCore: true})});
    assert.equal(missingMsvc.allHostsPassed, false);
    assert.equal(missingMsvc.hostCoverage.find(h => h.profile === 'windows-msvc').passed, false);
    assert.equal(missingMsvc.ok, false);

    // 3. Skipped required push gate (portable-save) FAILS
    const skippedGate = steward.verifyRun('5001', {gh: makeMockGh({skipPortableSave: true})});
    assert.equal(skippedGate.allHostsPassed, true);
    assert.equal(skippedGate.allRequiredGatesPassed, false);
    assert.equal(skippedGate.ok, false);

    // 4. Binary hosts pass while books fail -> binaryBooksDivergence flagged and verdict FAILS
    const booksDiverged = steward.verifyRun('5001', {gh: makeMockGh({failBooks: true})});
    assert.equal(booksDiverged.allHostsPassed, true);
    assert.equal(booksDiverged.books.ok, false);
    assert.equal(booksDiverged.binaryBooksDivergence, true);
    assert.equal(booksDiverged.ok, false);

    const diag = steward.diagnoseRun('5001', {
        gh: makeMockGh({failBooks: true}),
        logText: '2026-12-22T10:00:30Z CREXX_QA_USE_V1 {"profile":"linux-x86_64","publish":false,"used":{}}\n'
    });
    assert.equal(diag.failedJobs.length, 1);
    assert.equal(diag.failedJobs[0].firstFailedStep.name, 'Build and validate versioned books');
    assert.equal(diag.telemetry.uses.length, 1);
});

test('verify-books validates all four %PDF- version-stamped PDFs and rejects corrupt or missing books', () => {
    withScratch(dir => {
        const tag = 'dev-snapshot';
        const ver = 'crexx-1.0.0-beta.3+dev-snapshot.g5703251d345a';
        for (const slug of steward.BOOK_SLUGS) {
            const title = 'CREXX ' + slug.replaceAll('-', ' ');
            const pdf = `%PDF-1.5\n1 0 obj\n<< /Type /Catalog >>\nendobj\nstream\n(${title}) Tj (Build Version: ${ver}) Tj\nendstream\n%%EOF\n`;
            fs.writeFileSync(path.join(dir, `CREXX-${tag}-${slug}.pdf`), pdf);
        }

        // Force fallback stream check (`runTool` throws ENOENT for `gs`) so test is deterministic on hosts with or without Ghostscript.
        const noGs = () => { const e = Error('no gs'); e.code = 'ENOENT'; throw e; };
        const pass = steward.verifyBooks({tag, dir, version: ver, runTool: noGs});
        assert.equal(pass.ok, true);
        assert.equal(pass.books.length, 4);

        // Wrong version stamp fails
        const wrongVer = steward.verifyBooks({tag, dir, version: 'crexx-1.0.0-beta.3+dev-snapshot.g000000000000', runTool: noGs});
        assert.equal(wrongVer.ok, false);

        // Corrupt magic header fails
        fs.writeFileSync(path.join(dir, `CREXX-${tag}-vm-specification.pdf`), 'NOT_A_PDF\n%%EOF\n');
        const badHeader = steward.verifyBooks({tag, dir, runTool: noGs});
        assert.equal(badHeader.ok, false);
        assert.match(badHeader.books.find(b => b.slug === 'vm-specification').reason, /%PDF-/);
    });
});

test('seeds diff is read-only and rollback requires --confirm-reviewed with compatibility match', () => {
    withScratch(dir => {
        const policyFile = path.join(dir, 'approved-seeds.json');
        const backupFile = path.join(dir, 'backup-seeds.json');
        const candFile = path.join(dir, 'seed-candidate.json');
        const compat = seed.compatibility('linux-x86_64', 'bootstrap-tools', REPO);

        const oldRecord = {
            key: '1'.repeat(64),
            digest: 'sha256:' + '2'.repeat(64),
            commit: '3'.repeat(40),
            compatibility: compat
        };
        const newRecord = {
            key: '4'.repeat(64),
            digest: 'sha256:' + '5'.repeat(64),
            commit: '6'.repeat(40),
            compatibility: compat
        };

        fs.writeFileSync(policyFile, JSON.stringify({schema: 1, profiles: {'linux-x86_64': {'bootstrap-tools': newRecord}}}, null, 2) + '\n');
        fs.writeFileSync(backupFile, JSON.stringify({schema: 1, profiles: {'linux-x86_64': {'bootstrap-tools': oldRecord}}}, null, 2) + '\n');
        fs.writeFileSync(candFile, JSON.stringify({
            schema: 1,
            kind: 'bootstrap-tools',
            profile: 'linux-x86_64',
            run: 12345,
            attempt: 1,
            record: oldRecord
        }));

        const beforeBytes = fs.readFileSync(policyFile, 'utf8');
        const diff = steward.manageSeeds('diff', {root: REPO, policyFile, candidateFile: candFile});
        assert.equal(diff.ok, true);
        assert.equal(diff.mutated, false);
        assert.equal(diff.digestChanged, true);
        assert.equal(fs.readFileSync(policyFile, 'utf8'), beforeBytes);

        // Automatic / unconfirmed promote or rollback is refused
        assert.throws(() => steward.manageSeeds('promote', {
            root: REPO, policyFile, profile: 'linux-x86_64', kind: 'bootstrap-tools',
            run: '12345', digest: oldRecord.digest, previous: newRecord.digest, confirmReviewed: false
        }), /--confirm-reviewed/);
        assert.throws(() => steward.manageSeeds('rollback', {
            root: REPO, policyFile, profile: 'linux-x86_64', kind: 'bootstrap-tools',
            toFile: backupFile, previous: newRecord.digest, confirmReviewed: false
        }), /--confirm-reviewed/);
        assert.equal(fs.readFileSync(policyFile, 'utf8'), beforeBytes);

        // Confirmed rollback updates local policy file atomically without Git/network mutation
        const rolled = steward.manageSeeds('rollback', {
            root: REPO, policyFile, profile: 'linux-x86_64', kind: 'bootstrap-tools',
            toFile: backupFile, previous: newRecord.digest, confirmReviewed: true
        });
        assert.equal(rolled.ok, true);
        assert.equal(rolled.restoredDigest, oldRecord.digest);
        assert.equal(rolled.gitOrNetworkPublished, false);
        const updated = JSON.parse(fs.readFileSync(policyFile, 'utf8'));
        assert.equal(updated.profiles['linux-x86_64']['bootstrap-tools'].digest, oldRecord.digest);

        // Strict qa-seed validation rejects invalid identity, duplicate keys, extra fields, malformed target/current policy, and missing files before mutation
        const afterValidRollback = fs.readFileSync(policyFile, 'utf8');
        const badIdentityRecord = {key: '', digest: 'invalid', commit: '', compatibility: compat};
        const badCandidateFile = path.join(dir, 'bad-candidate.json');
        fs.writeFileSync(badCandidateFile, JSON.stringify({
            schema: 1, kind: 'bootstrap-tools', profile: 'linux-x86_64', run: 99, attempt: 1, record: badIdentityRecord
        }));
        assert.throws(() => steward.manageSeeds('diff', {root: REPO, policyFile, candidateFile: badCandidateFile}), /invalid seed identity/);

        const dupCandidateFile = path.join(dir, 'dup-candidate.json');
        fs.writeFileSync(dupCandidateFile, `{"schema":1,"schema":1,"kind":"bootstrap-tools","profile":"linux-x86_64","run":99,"attempt":1,"record":${JSON.stringify(oldRecord)}}`);
        assert.throws(() => steward.manageSeeds('diff', {root: REPO, policyFile, candidateFile: dupCandidateFile}), /ambiguous seed record/);

        const extraFieldCandidate = path.join(dir, 'extra-candidate.json');
        fs.writeFileSync(extraFieldCandidate, JSON.stringify({
            schema: 1, kind: 'bootstrap-tools', profile: 'linux-x86_64', run: 99, attempt: 1, extra: true, record: oldRecord
        }));
        assert.throws(() => steward.manageSeeds('diff', {root: REPO, policyFile, candidateFile: extraFieldCandidate}), /invalid seed candidate/);

        const badBackupFile = path.join(dir, 'bad-backup.json');
        fs.writeFileSync(badBackupFile, JSON.stringify({schema: 1, profiles: {'linux-x86_64': {'bootstrap-tools': badIdentityRecord}}}));
        assert.throws(() => steward.manageSeeds('rollback', {
            root: REPO, policyFile, profile: 'linux-x86_64', kind: 'bootstrap-tools',
            toFile: badBackupFile, previous: oldRecord.digest, confirmReviewed: true
        }), /invalid seed identity/);
        assert.equal(fs.readFileSync(policyFile, 'utf8'), afterValidRollback);

        assert.throws(() => steward.manageSeeds('rollback', {
            root: REPO, policyFile, profile: 'linux-x86_64', kind: 'bootstrap-tools',
            toFile: path.join(dir, 'does-not-exist.json'), previous: oldRecord.digest, confirmReviewed: true
        }), /regular backup seed policy/);
        assert.equal(fs.readFileSync(policyFile, 'utf8'), afterValidRollback);

        // Malformed current policyFile is rejected without overwriting its bytes
        const malformedLive = '{"schema":1,"profiles":{},"profiles":{}}';
        fs.writeFileSync(policyFile, malformedLive);
        assert.throws(() => steward.manageSeeds('status', {root: REPO, policyFile}), /ambiguous seed record/);
        assert.throws(() => steward.manageSeeds('rollback', {
            root: REPO, policyFile, profile: 'linux-x86_64', kind: 'bootstrap-tools',
            toFile: backupFile, previous: 'none', confirmReviewed: true
        }), /ambiguous seed record/);
        assert.equal(fs.readFileSync(policyFile, 'utf8'), malformedLive);
    });
});

test('packages --retention-dry-run delegates read-only to qa-retention and fails on missing rollback record', () => {
    const inv = steward.inspectPackages({retentionDryRun: false});
    assert.equal(inv.ok, true);
    assert.ok(inv.managedFamilies.includes('foundation'));
    assert.ok(inv.protectedFamilies.includes('bootstrap-tools'));

    // Incomplete rollback log marker fails closed without mutating anything
    const headSha = 'a'.repeat(40);
    const badGh = endpoint => {
        if (endpoint.endsWith('git/ref/tags/dev-snapshot')) return {object: {type: 'commit', sha: headSha}};
        if (endpoint.includes('workflows/build.yml/runs')) {
            return {total_count: 1, workflow_runs: [{
                id: 100, run_attempt: 1, status: 'completed', path: '.github/workflows/build.yml',
                head_sha: headSha, head_branch: 'develop', event: 'push'
            }]};
        }
        if (endpoint.includes('/runs/100/jobs')) {
            return {total_count: 1, jobs: [{
                id: 200, run_attempt: 1, status: 'completed',
                steps: [{name: 'Publish dev snapshot release', conclusion: 'success'}]
            }]};
        }
        if (endpoint.endsWith('/jobs/200/logs')) return 'No rollback marker recorded here\n';
        throw Error('unexpected endpoint ' + endpoint);
    };
    const dryFail = steward.inspectPackages({retentionDryRun: true, gh: badGh, now: Date.parse('2026-12-22T12:00:00Z')});
    assert.equal(dryFail.ok, false);
    assert.equal(dryFail.mutated, false);
    assert.equal(dryFail.assertionFailure, true);
    assert.match(dryFail.reason, /rollback/i);
});

test('release-audit flags disabled legacy master branch-protection checks without changing settings', () => {
    const calls = [];
    const mockGh = (endpoint, method = 'GET') => {
        calls.push({endpoint, method});
        if (endpoint.endsWith('/branches/master/protection')) {
            return {
                required_status_checks: {
                    contexts: ['Legacy Ubuntu Build', 'Legacy macOS Build', 'Legacy Windows Build', 'Core linux-x64']
                }
            };
        }
        if (endpoint.endsWith('/rules/branches/master')) return [];
        throw Error('unexpected endpoint ' + endpoint);
    };
    const cleanGit = args => {
        if (args[0] === 'status') return '';
        if (args[0] === 'tag') return 'v1.0.0-beta.1\nv1.0.0-beta.2\nv1.0.0-beta.3';
        return '';
    };

    const audit = steward.releaseAudit({target: 'master', root: REPO, git: cleanGit, gh: mockGh, offline: false});
    assert.equal(audit.settingsMutated, false);
    assert.equal(audit.verdict, 'NO-GO');
    assert.ok(calls.every(c => c.method === 'GET'));
    assert.deepEqual(audit.protection.legacyOrMissingChecks, [
        'Legacy Ubuntu Build',
        'Legacy Windows Build',
        'Legacy macOS Build'
    ]);
});

test('pure-Rexx tools/steward/steward.crexx compiles and runs status --offline --json', t => {
    const binDir = process.env.CREXX_STEWARD_TEST_BIN || path.join(REPO, 'cmake-build-debug/bin');
    const rxc = path.join(binDir, process.platform === 'win32' ? 'rxc.exe' : 'rxc');
    const rxas = path.join(binDir, process.platform === 'win32' ? 'rxas.exe' : 'rxas');
    const rxvm = path.join(binDir, process.platform === 'win32' ? 'rxvm.exe' : 'rxvm');
    const lib = path.join(binDir, 'library.rxbin');
    if (![rxc, rxas, rxvm, lib].every(p => fs.existsSync(p))) {
        t.skip('No local prebuilt rxc/rxas/rxvm in cmake-build-debug/bin');
        return;
    }
    withScratch(work => {
        const outBase = path.join(work, 'steward');
        execFileSync(rxc, ['-i', binDir, '-o', outBase, path.join(REPO, 'tools/steward/steward.crexx')], {stdio: 'pipe'});
        execFileSync(rxas, ['-o', outBase, outBase], {stdio: 'pipe'});
        const helpOut = execFileSync(rxvm, [outBase + '.rxbin', lib, '-a', '--help'], {cwd: REPO, encoding: 'utf8'});
        assert.match(helpOut, /CREXX Build Steward CLI \(Pure-Rexx Level B Entry Point\)/);

        const jsonOut = execFileSync(rxvm, [outBase + '.rxbin', lib, '-a', 'status', '--offline', '--json'], {cwd: REPO, encoding: 'utf8'});
        const parsed = JSON.parse(jsonOut);
        assert.equal(parsed.branch, expectedBranch());
        assert.equal(parsed.remote.status, 'UNAVAILABLE');
    });
});

'use strict';

// Zero-Python, read-only-by-default Operations CLI for the CREXX Build Steward.
// Never mutates Git refs, remote state, GitHub Packages, or branch-protection
// settings. Reviewed local seed selection requires explicit --confirm-reviewed.
const fs = require('node:fs');
const os = require('node:os');
const path = require('node:path');
const zlib = require('node:zlib');
const {execFileSync} = require('node:child_process');
const {parseArgs} = require('node:util');
const plan = require('./qa-plan.cjs');
const seed = require('./qa-seed.cjs');
const preflight = require('./qa-preflight.cjs');
const retention = require('./qa-retention.cjs');

const ROOT = path.resolve(__dirname, '..');
const REPO = 'adesutherland/CREXX';
const BOOK_SLUGS = [
    'language-reference',
    'programming-guide',
    'vm-specification',
    'library-reference'
];
const CORE_HOST_JOBS = [
    {id: 'linux-x86_64', match: name => name === 'Core linux-x64'},
    {id: 'macos-arm64', match: name => name === 'Core macos-arm64'},
    {id: 'macos-x86_64', match: name => name === 'Core macos-x86_64'},
    {id: 'windows-msvc', match: name => name === 'Core windows-x64'},
    {id: 'windows-mingw', match: name => /^Windows MinGW core quality gate \(no binary delivery\) \/ Core windows-mingw\b/.test(name)}
];
const PUSH_REQUIRED_GATES = [
    {id: 'version', label: 'Determine Version Metadata', match: name => name === 'Determine Version Metadata'},
    {id: 'optimizer-parity', label: 'Linux Debug Optimizer Parity', match: name => name === 'Linux Debug Optimizer Parity'},
    {id: 'plugins', label: 'Verify selected plugin results', match: name => name === 'Verify selected plugin results'},
    ...plan.profiles.map(p => ({
        id: 'publish-' + p,
        label: 'Verify GitHub Packages on ' + p,
        match: name => name === 'Verify GitHub Packages on ' + p
    })),
    ...plan.profiles.map(p => ({
        id: 'portable-' + p,
        label: 'portable-proof / Relocate Linux bytecode on ' + p,
        match: name => name === 'portable-proof / Relocate Linux bytecode on ' + p
    })),
    {id: 'portable-save', label: 'portable-save', match: name => name === 'portable-save'},
    {id: 'dev-snapshot', label: 'Publish Dev Snapshot', match: name => name === 'Publish Dev Snapshot'}
];

function defaultGit(args, {cwd = ROOT} = {}) {
    return execFileSync('git', args, {
        cwd,
        encoding: 'utf8',
        stdio: ['ignore', 'pipe', 'pipe'],
        maxBuffer: 64 << 20
    }).trimEnd();
}

function defaultGh(endpoint, method = 'GET') {
    if (method !== 'GET') {
        throw Error('Steward CLI is read-only and refuses non-GET GitHub API method: ' + method);
    }
    const raw = execFileSync('gh', ['api', '--method', 'GET', endpoint], {
        encoding: 'utf8',
        stdio: ['ignore', 'pipe', 'pipe'],
        maxBuffer: 128 << 20
    });
    return endpoint.endsWith('/logs') ? raw : JSON.parse(raw);
}

function unavailableRecord(scope, error) {
    const detail = error instanceof Error ? error.message.split('\n')[0] : String(error);
    return {available: false, status: 'UNAVAILABLE', scope, reason: detail};
}

function parseSanitizerWorklist(text) {
    const items = [];
    const parts = text.split(/^## (SAN-[A-Z0-9-]+)\s*(?:—|-|:)?\s*(.*)$/gm);
    for (let i = 1; i < parts.length; i += 3) {
        const id = parts[i].trim();
        const title = (parts[i + 1] || '').trim();
        const body = (parts[i + 2] || '').split(/^## /m)[0];
        const explicitOpen = /\*\*Open\b/i.test(body) || /Status:\s*\*\*?open\b/i.test(body);
        const explicitClosed = !explicitOpen && (
            /\*\*Closed\b/i.test(body) ||
            /Status:\s*\*\*?closed\b/i.test(body) ||
            new RegExp('\\b' + id + '\\b[^.\\n]*\\b(?:is|are) closed\\b', 'i').test(body)
        );
        items.push({
            id,
            title,
            state: explicitClosed ? 'closed' : 'open'
        });
    }
    return {
        total: items.length,
        open: items.filter(x => x.state === 'open'),
        closedCount: items.filter(x => x.state === 'closed').length,
        items
    };
}

function scanBuildTrees(root) {
    const trees = [];
    for (const entry of fs.readdirSync(root, {withFileTypes: true})) {
        if (!entry.isDirectory()) continue;
        if (!/^(?:cmake-build-|build-)/.test(entry.name)) continue;
        const dir = path.join(root, entry.name);
        const cacheFile = path.join(dir, 'CMakeCache.txt');
        let generator = null;
        let buildType = null;
        let bootstrapDir = null;
        if (fs.statSync(cacheFile, {throwIfNoEntry: false})?.isFile()) {
            const text = fs.readFileSync(cacheFile, 'utf8');
            generator = /^CMAKE_GENERATOR:INTERNAL=(.*)$/m.exec(text)?.[1]?.trim() || null;
            buildType = /^CMAKE_BUILD_TYPE:[^=]*=(.*)$/m.exec(text)?.[1]?.trim() || null;
            bootstrapDir = /^CREXX_BOOTSTRAP_DIR:[^=]*=(.*)$/m.exec(text)?.[1]?.trim() || null;
        }
        trees.push({name: entry.name, path: dir, generator, buildType, bootstrapDir});
    }
    return trees.sort((a, b) => a.name.localeCompare(b.name, 'en'));
}

function parsePorcelainStatus(output) {
    if (!output.trim()) return [];
    return output.split(/\r?\n/).filter(Boolean).map(line => {
        const status = line.slice(0, 2).trim() || 'M';
        let file = line.slice(3).trim();
        const arrow = file.indexOf(' -> ');
        if (arrow >= 0) file = file.slice(arrow + 4);
        if (file.startsWith('"') && file.endsWith('"')) file = file.slice(1, -1);
        const normalized = file.replaceAll('\\', '/');
        const owners = [...plan.groups(normalized)].sort();
        return {status, path: normalized, owners};
    });
}

function getStatus({root = ROOT, git = defaultGit, offline = false} = {}) {
    const branch = git(['rev-parse', '--abbrev-ref', 'HEAD'], {cwd: root}).trim();
    const head = git(['rev-parse', 'HEAD'], {cwd: root}).trim();
    const dirty = parsePorcelainStatus(git(['status', '--porcelain'], {cwd: root}));
    const affectedOwners = [...new Set(dirty.flatMap(d => d.owners))].sort();

    let remote = {available: false, status: 'UNAVAILABLE', scope: 'origin-ls-remote', reason: 'offline mode requested'};
    if (!offline) {
        try {
            const raw = git(['ls-remote', 'origin', 'refs/heads/develop', 'refs/heads/master', 'refs/tags/dev-snapshot'], {cwd: root});
            const refs = {};
            for (const line of raw.split(/\r?\n/).filter(Boolean)) {
                const [sha, ref] = line.trim().split(/\s+/);
                if (sha && ref) refs[ref] = sha;
            }
            remote = {
                available: true,
                status: 'OK',
                refs,
                headMatchesOriginDevelop: refs['refs/heads/develop'] ? refs['refs/heads/develop'] === head : null
            };
        } catch (err) {
            remote = unavailableRecord('origin-ls-remote', err);
        }
    }

    const worklistPath = path.join(root, 'docs/SANITIZER-WORKLIST.md');
    const sanitizer = fs.existsSync(worklistPath)
        ? parseSanitizerWorklist(fs.readFileSync(worklistPath, 'utf8'))
        : {total: 0, open: [], closedCount: 0, items: []};

    return {
        root,
        branch,
        head,
        dirtyCount: dirty.length,
        dirty,
        affectedPackageOwners: affectedOwners,
        remote,
        buildTrees: scanBuildTrees(root),
        openSanitizerBlockers: sanitizer.open,
        closedSanitizerCount: sanitizer.closedCount
    };
}

function getWorktrees({root = ROOT, git = defaultGit} = {}) {
    const raw = git(['worktree', 'list', '--porcelain'], {cwd: root});
    const blocks = raw.trim().split(/\r?\n\r?\n/).filter(Boolean);
    const anchors = [];
    for (const ref of ['refs/remotes/origin/develop', 'refs/remotes/origin/master', 'refs/heads/develop', 'refs/heads/master']) {
        try {
            const sha = git(['rev-parse', '--verify', ref], {cwd: root}).trim();
            if (/^[a-f0-9]{40}$/.test(sha)) anchors.push(ref);
        } catch {
            // Skip absent local/remote anchor ref without mutating repository state.
        }
    }

    const worktrees = blocks.map(block => {
        const info = {path: '', head: '', branch: null, detached: false, bare: false};
        for (const line of block.split(/\r?\n/)) {
            if (line.startsWith('worktree ')) info.path = line.slice(9).trim();
            else if (line.startsWith('HEAD ')) info.head = line.slice(5).trim();
            else if (line.startsWith('branch ')) info.branch = line.slice(7).trim().replace(/^refs\/heads\//, '');
            else if (line === 'detached') info.detached = true;
            else if (line === 'bare') info.bare = true;
        }
        let dirtyCount = 0;
        if (!info.bare && info.path && fs.existsSync(info.path)) {
            try {
                dirtyCount = parsePorcelainStatus(git(['status', '--porcelain'], {cwd: info.path})).length;
            } catch {
                dirtyCount = -1;
            }
        }
        let unanchoredCommits = [];
        if (info.head && anchors.length) {
            try {
                const logOut = git(['log', '--oneline', info.head, '--not', ...anchors], {cwd: root});
                unanchoredCommits = logOut ? logOut.split(/\r?\n/).filter(Boolean) : [];
            } catch {
                unanchoredCommits = [];
            }
        }
        return {
            ...info,
            dirtyCount,
            wouldLoseCommitsCount: unanchoredCommits.length,
            wouldLoseCommits: unanchoredCommits,
            safeToRemoveCleanly: dirtyCount === 0 && unanchoredCommits.length === 0
        };
    });

    return {count: worktrees.length, anchorsUsed: anchors, worktrees};
}

function classifyStepPhase(name) {
    if (/^Set up job$|^Checkout|setup-node|Select MSVC|Install LLVM|gcc-multilib|apt-get|brew/i.test(name)) return 'provision';
    if (/Restore |qa-prepare|qa-native|qa-portable-restore/i.test(name)) return 'restore';
    if (/^Configure|Build |Compile/i.test(name)) return 'build';
    if (/Run .*QA|CTest|Audit |Preflight|Validate |32-bit/i.test(name)) return 'test';
    if (/Stage |Sign|Notarize|Upload|Publish|Save /i.test(name)) return 'package';
    return 'other';
}

function stepSeconds(step) {
    if (!step?.started_at || !step?.completed_at) return 0;
    const ms = Date.parse(step.completed_at) - Date.parse(step.started_at);
    return Number.isFinite(ms) && ms > 0 ? Math.round(ms / 1000) : 0;
}

function resolveWorkflowRun(target, gh, repo = REPO) {
    const query = String(target).trim();
    if (/^\d+$/.test(query)) {
        return gh(`repos/${repo}/actions/runs/${query}`);
    }
    if (/^[a-f0-9]{7,40}$/i.test(query)) {
        const lower = query.toLowerCase();
        const endpoint = lower.length === 40
            ? `repos/${repo}/actions/workflows/build.yml/runs?head_sha=${lower}&per_page=50`
            : `repos/${repo}/actions/workflows/build.yml/runs?per_page=50`;
        const data = gh(endpoint);
        const runs = (data.workflow_runs || []).filter(r => r.head_sha?.toLowerCase().startsWith(lower));
        if (!runs.length) throw Error('No Build CREXX workflow run found for SHA ' + target);
        // Prefer canonical push / tag / PR qualification runs over later manual
        // workflow_dispatch diagnostic or reuse lanes on the same commit.
        const eventRank = e => e === 'push' ? 0 : e === 'create' ? 1 : e === 'pull_request' ? 2 : 3;
        return runs.slice().sort((a, b) => eventRank(a.event) - eventRank(b.event) || b.id - a.id)[0];
    }
    throw Error('Expected numeric workflow run ID or commit SHA, got: ' + target);
}

function parseQaTelemetry(logText = '') {
    const uses = [];
    const summaries = [];
    for (const line of logText.split(/\r?\n/)) {
        const useMatch = line.match(/^(?:[0-9T:.Z-]+ )?CREXX_QA_USE_V1 (\{.*\})$/);
        if (useMatch) {
            try { uses.push(JSON.parse(useMatch[1])); } catch { /* ignore malformed line */ }
        }
        const sumMatch = line.match(/^(?:[0-9T:.Z-]+ )?CREXX_QA_SUMMARY_V1 (\{.*\})$/);
        if (sumMatch) {
            try { summaries.push(JSON.parse(sumMatch[1])); } catch { /* ignore malformed line */ }
        }
    }
    return {uses, summaries};
}

function diagnoseRun(target, {gh = defaultGh, repo = REPO, logText = ''} = {}) {
    let run;
    let jobsData;
    try {
        run = resolveWorkflowRun(target, gh, repo);
        jobsData = gh(`repos/${repo}/actions/runs/${run.id}/jobs?per_page=100`);
    } catch (err) {
        return {ok: false, ...unavailableRecord('github-actions-run', err)};
    }

    const jobs = (jobsData.jobs || []).map(job => {
        const phases = {queue: 0, provision: 0, restore: 0, build: 0, test: 0, package: 0, other: 0};
        if (job.created_at && job.started_at) {
            const q = Date.parse(job.started_at) - Date.parse(job.created_at);
            if (Number.isFinite(q) && q > 0) phases.queue = Math.round(q / 1000);
        }
        const steps = job.steps || [];
        for (const s of steps) {
            phases[classifyStepPhase(s.name || '')] += stepSeconds(s);
        }
        const firstFailedStep = steps.find(s => s.conclusion === 'failure' || s.conclusion === 'timed_out' || s.conclusion === 'cancelled');
        const restoreSkipped = steps.some(s => /Restore verified/i.test(s.name || '') && s.conclusion !== 'success');
        const totalSeconds = job.started_at && job.completed_at
            ? Math.max(0, Math.round((Date.parse(job.completed_at) - Date.parse(job.started_at)) / 1000))
            : Object.values(phases).reduce((a, b) => a + b, 0);
        return {
            id: job.id,
            name: job.name,
            status: job.status,
            conclusion: job.conclusion,
            totalSeconds,
            phases,
            restoreFallbackToSource: restoreSkipped && job.conclusion !== 'skipped',
            firstFailedStep: firstFailedStep ? {number: firstFailedStep.number, name: firstFailedStep.name, conclusion: firstFailedStep.conclusion} : null
        };
    });

    const failedJobs = jobs.filter(j => j.conclusion && !['success', 'skipped', 'neutral'].includes(j.conclusion));
    const slowestJobs = jobs.slice().sort((a, b) => b.totalSeconds - a.totalSeconds).slice(0, 5);
    const telemetry = parseQaTelemetry(logText);

    return {
        ok: failedJobs.length === 0 && run.conclusion === 'success',
        available: true,
        run: {
            id: run.id,
            name: run.name,
            headSha: run.head_sha,
            branch: run.head_branch,
            event: run.event,
            status: run.status,
            conclusion: run.conclusion,
            url: run.html_url || null
        },
        jobCount: jobs.length,
        failedJobs,
        slowestJobs,
        telemetry,
        jobs
    };
}

function inspectPdfFile(filePath, {expectedBookSlug, expectedVersion = '', runTool = execFileSync} = {}) {
    const stat = fs.statSync(filePath, {throwIfNoEntry: false});
    if (!stat?.isFile() || stat.size === 0) {
        return {ok: false, file: filePath, exists: Boolean(stat), size: stat?.size || 0, reason: 'missing or empty PDF'};
    }
    const buf = fs.readFileSync(filePath);
    const head = buf.subarray(0, 8).toString('latin1');
    if (!head.startsWith('%PDF-')) {
        return {ok: false, file: filePath, exists: true, size: stat.size, reason: 'invalid %PDF- magic header'};
    }
    const tail = buf.subarray(Math.max(0, buf.length - 2048)).toString('latin1');
    if (!tail.includes('%%EOF')) {
        return {ok: false, file: filePath, exists: true, size: stat.size, reason: 'missing %%EOF trailer'};
    }
    if (!expectedVersion) {
        return {ok: true, file: filePath, exists: true, size: stat.size, header: head.trim(), versionStamp: 'NOT_REQUESTED'};
    }

    const compactExpectedBook = 'crexx' + expectedBookSlug.replaceAll('-', '').toLowerCase();
    const compactExpectedVersion = ('buildversion:' + expectedVersion).replace(/\s+/g, '').toLowerCase();

    // First try Ghostscript txtwrite (same oracle as scripts/check-doc-pdfs.sh).
    try {
        const gsText = runTool('gs', [
            '-q', '-dBATCH', '-dNOPAUSE', '-dPDFSTOPONERROR', '-dLastPage=1',
            '-sDEVICE=txtwrite', '-sOutputFile=-', filePath
        ], {encoding: 'utf8', stdio: ['ignore', 'pipe', 'pipe']});
        const normalized = gsText.replace(/\s+/g, '').toLowerCase();
        if (!normalized.includes(compactExpectedBook) || !normalized.includes(compactExpectedVersion)) {
            return {ok: false, file: filePath, exists: true, size: stat.size, reason: 'wrong title or Build Version stamp in PDF page 1'};
        }
        return {ok: true, file: filePath, exists: true, size: stat.size, header: head.trim(), versionStamp: 'VERIFIED_GS'};
    } catch (gsErr) {
        if (gsErr && gsErr.status && gsErr.status !== 0 && gsErr.code !== 'ENOENT') {
            return {ok: false, file: filePath, exists: true, size: stat.size, reason: 'Ghostscript rejected PDF: ' + gsErr.message.split('\n')[0]};
        }
    }

    // Fallback without Ghostscript: inspect uncompressed + FlateDecode streams for title and version text.
    let combinedText = buf.toString('latin1');
    const streamRegex = /stream\r?\n([\s\S]*?)\r?\nendstream/g;
    let m;
    while ((m = streamRegex.exec(combinedText)) !== null) {
        try {
            const inflated = zlib.inflateSync(Buffer.from(m[1], 'latin1')).toString('latin1');
            combinedText += '\n' + inflated;
        } catch {
            // Non-Flate stream; skip safely.
        }
    }
    const strippedLiterals = combinedText.replace(/\\[()]/g, '').replace(/[()[\]\s]+/g, '').toLowerCase();
    if (strippedLiterals.includes(compactExpectedBook) && strippedLiterals.includes(compactExpectedVersion)) {
        return {ok: true, file: filePath, exists: true, size: stat.size, header: head.trim(), versionStamp: 'VERIFIED_STREAM'};
    }
    if (strippedLiterals.includes('buildversion:')) {
        return {ok: false, file: filePath, exists: true, size: stat.size, reason: 'wrong title or Build Version stamp in PDF stream'};
    }
    return {
        ok: false,
        file: filePath,
        exists: true,
        size: stat.size,
        versionStamp: 'UNAVAILABLE_NO_GS',
        reason: 'Ghostscript (`gs`) unavailable to extract glyph-encoded Build Version stamp'
    };
}

function verifyBooks({tag = 'dev-snapshot', dir = '', runId = '', version = '', gh = defaultGh, repo = REPO, runTool = execFileSync} = {}) {
    if (dir) {
        const resolvedDir = path.resolve(dir);
        const books = BOOK_SLUGS.map(slug => {
            const name = `CREXX-${tag}-${slug}.pdf`;
            return {
                slug,
                name,
                ...inspectPdfFile(path.join(resolvedDir, name), {expectedBookSlug: slug, expectedVersion: version, runTool})
            };
        });
        return {
            ok: books.every(b => b.ok),
            available: true,
            mode: 'local-directory',
            tag,
            version: version || null,
            books
        };
    }

    if (runId) {
        try {
            const run = resolveWorkflowRun(runId, gh, repo);
            const jobs = (gh(`repos/${repo}/actions/runs/${run.id}/jobs?per_page=100`).jobs) || [];
            const artifacts = (gh(`repos/${repo}/actions/runs/${run.id}/artifacts?per_page=100`).artifacts) || [];
            const bookJob = jobs.find(j => /four-book PDFs|^Build Linux books$/i.test(j.name || ''));
            const docArtifact = artifacts.find(a => a.name === 'documentation-release-asset' && !a.expired);
            const binariesSucceeded = CORE_HOST_JOBS.every(({match}) => {
                const hostJobs = jobs.filter(j => match(j.name || ''));
                return hostJobs.length === 1 && hostJobs[0].status === 'completed' && hostJobs[0].conclusion === 'success';
            });
            const booksReady = Boolean(docArtifact && docArtifact.size_in_bytes > 0 && bookJob &&
                bookJob.status === 'completed' && bookJob.conclusion === 'success');
            return {
                ok: booksReady,
                available: true,
                mode: 'workflow-run',
                runId: run.id,
                headSha: run.head_sha,
                bookJob: bookJob ? {name: bookJob.name, status: bookJob.status, conclusion: bookJob.conclusion} : null,
                artifact: docArtifact ? {id: docArtifact.id, name: docArtifact.name, size: docArtifact.size_in_bytes} : null,
                binaryBooksDivergence: binariesSucceeded && !booksReady
            };
        } catch (err) {
            return {ok: false, ...unavailableRecord('github-run-books', err)};
        }
    }

    try {
        const rel = gh(`repos/${repo}/releases/tags/${tag}`);
        const assets = rel.assets || [];
        const books = BOOK_SLUGS.map(slug => {
            const name = `CREXX-${tag}-${slug}.pdf`;
            const asset = assets.find(a => a.name === name);
            return {
                slug,
                name,
                ok: Boolean(asset && asset.size > 0 && asset.state === 'uploaded'),
                size: asset?.size || 0,
                digest: asset?.digest || null,
                updatedAt: asset?.updated_at || null
            };
        });
        const hasCoreBinaries = assets.some(a => /^CREXX-.*\.(?:zip|pkg|deb|exe)$/.test(a.name));
        const allBooksOk = books.every(b => b.ok);
        return {
            ok: allBooksOk,
            available: true,
            mode: 'github-release',
            tag,
            releaseName: rel.name || tag,
            books,
            binaryBooksDivergence: hasCoreBinaries && !allBooksOk
        };
    } catch (err) {
        return {ok: false, ...unavailableRecord('github-release-books', err)};
    }
}

function verifyRun(target, {gh = defaultGh, repo = REPO} = {}) {
    const diag = diagnoseRun(target, {gh, repo});
    if (!diag.available) return diag;

    const hostCoverage = CORE_HOST_JOBS.map(({id, match}) => {
        const matching = diag.jobs.filter(j => match(j.name || ''));
        const passed = matching.length === 1 &&
            matching[0].status === 'completed' &&
            matching[0].conclusion === 'success';
        return {
            profile: id,
            found: matching.length === 1,
            passed,
            jobs: matching.map(j => ({name: j.name, status: j.status, conclusion: j.conclusion}))
        };
    });

    const isDevelopPush = diag.run.event === 'push' && diag.run.branch === 'develop';
    const requiredGates = (isDevelopPush ? PUSH_REQUIRED_GATES : PUSH_REQUIRED_GATES.slice(0, 3)).map(gate => {
        const matching = diag.jobs.filter(j => gate.match(j.name || ''));
        const passed = matching.length === 1 &&
            matching[0].status === 'completed' &&
            matching[0].conclusion === 'success';
        return {
            id: gate.id,
            label: gate.label,
            found: matching.length === 1,
            passed,
            status: matching[0]?.status || 'missing',
            conclusion: matching[0]?.conclusion || null
        };
    });

    const books = verifyBooks({runId: String(diag.run.id), gh, repo});
    let codeql = {available: false, status: 'UNAVAILABLE', passed: false, reason: 'not queried'};
    try {
        const cqRuns = (gh(`repos/${repo}/actions/workflows/codeql-analysis.yml/runs?head_sha=${diag.run.headSha}&per_page=10`).workflow_runs) || [];
        if (!cqRuns.length) {
            codeql = {available: true, status: 'MISSING', passed: false, reason: 'no CodeQL run found for ' + diag.run.headSha};
        } else {
            const latest = cqRuns.sort((a, b) => b.id - a.id)[0];
            codeql = {
                available: true,
                status: latest.status,
                conclusion: latest.conclusion,
                passed: latest.status === 'completed' && latest.conclusion === 'success',
                runId: latest.id
            };
        }
    } catch (err) {
        codeql = {...unavailableRecord('codeql-runs', err), passed: false};
    }

    const allHostsPassed = hostCoverage.every(h => h.passed);
    const allRequiredGatesPassed = requiredGates.every(g => g.passed);
    const ok = diag.ok && allHostsPassed && allRequiredGatesPassed && books.ok && codeql.passed;
    return {
        ok,
        available: true,
        run: diag.run,
        allHostsPassed,
        hostCoverage,
        allRequiredGatesPassed,
        requiredGates,
        missingOrFailedGates: requiredGates.filter(g => !g.passed),
        books,
        binaryBooksDivergence: allHostsPassed && !books.ok,
        codeql,
        failedJobs: diag.failedJobs
    };
}

function supportedSeedKinds(root = ROOT) {
    return Object.keys(seed.LANES).filter(k =>
        k !== 'compiler-g0' || fs.existsSync(path.join(root, 'research/level-l/compilers/tests/levelb/generation.crexx')));
}

function manageSeeds(action = 'status', options = {}) {
    const {
        root = ROOT,
        policyFile = path.join(root, '.github/qa/approved-seeds.json'),
        profile = '',
        kind = '',
        candidateFile = '',
        toFile = '',
        run = '',
        digest = '',
        previous = '',
        confirmReviewed = false,
        execRun = execFileSync,
        env = process.env
    } = options;

    const kinds = kind ? [kind] : supportedSeedKinds(root);
    const profiles = profile ? [profile] : plan.profiles;
    for (const p of profiles) for (const k of kinds) seed.checkSlot(p, k);
    const currentPolicy = seed.policy(policyFile);

    if (action === 'status') {
        const rows = [];
        for (const p of profiles) {
            for (const k of kinds) {
                let currentCompat = null;
                let compatError = null;
                try {
                    currentCompat = seed.compatibility(p, k, root);
                } catch (err) {
                    compatError = err.message;
                }
                const pin = currentPolicy.profiles?.[p]?.[k] || null;
                rows.push({
                    profile: p,
                    kind: k,
                    status: !pin
                        ? 'UNSELECTED'
                        : (currentCompat && pin.compatibility === currentCompat ? 'PINNED_COMPATIBLE' : 'PINNED_INCOMPATIBLE'),
                    digest: pin?.digest || null,
                    commit: pin?.commit || null,
                    pinnedCompatibility: pin?.compatibility || null,
                    workingTreeCompatibility: currentCompat,
                    error: compatError
                });
            }
        }
        return {ok: rows.every(r => r.status !== 'PINNED_INCOMPATIBLE'), action: 'status', policyFile, rows};
    }

    if (action === 'diff') {
        if (!candidateFile) {
            throw Error('seeds diff requires --candidate-file <seed-candidate.json> (download candidate artifact for offline review first)');
        }
        const cand = seed.validateCandidate(path.resolve(candidateFile));
        const p = cand.profile;
        const k = cand.kind;
        const existing = currentPolicy.profiles?.[p]?.[k] || null;
        const workingCompat = seed.compatibility(p, k, root);
        return {
            ok: cand.record.compatibility === workingCompat,
            action: 'diff',
            mutated: false,
            profile: p,
            kind: k,
            run: cand.run,
            previous: existing,
            candidate: cand.record,
            digestChanged: (existing?.digest || 'none') !== cand.record.digest,
            matchesWorkingTreeCompatibility: cand.record.compatibility === workingCompat
        };
    }

    if (action === 'promote') {
        if (!confirmReviewed) {
            throw Error('Refusing unconfirmed seed promotion: review candidate with `seeds diff` and pass --confirm-reviewed');
        }
        seed.promote({profile, kind, run, digest, previous}, {env, run: execRun, file: policyFile, root});
        return {ok: true, action: 'promote', mutated: true, policyFile, profile, kind, digest, gitOrNetworkPublished: false};
    }

    if (action === 'rollback') {
        if (!confirmReviewed) {
            throw Error('Refusing unconfirmed seed rollback: pass --confirm-reviewed with --to-file, --profile, --kind, and --previous');
        }
        if (!profile || !kind || !toFile || !previous) {
            throw Error('seeds rollback requires --profile, --kind, --to-file, --previous, and --confirm-reviewed');
        }
        const targetRecord = seed.rollback(
            {profile, kind, toFile: path.resolve(toFile), previous},
            {env, file: policyFile, root}
        );
        return {
            ok: true,
            action: 'rollback',
            mutated: true,
            policyFile,
            profile,
            kind,
            restoredDigest: targetRecord.digest,
            gitOrNetworkPublished: false
        };
    }

    throw Error('Expected seeds subcommand: status, diff, promote, or rollback');
}

function inspectPackages({retentionDryRun = false, gh = defaultGh, now = Date.now()} = {}) {
    const allKinds = [...new Set(plan.profiles.flatMap(p => plan.kinds(p)))].sort();
    const managed = [...retention.managed].sort();
    const protectedFamilies = allKinds.filter(k => !retention.managed.has(k));
    if (!retentionDryRun) {
        return {
            ok: true,
            available: true,
            mode: 'inventory-policy',
            managedFamilies: managed,
            protectedFamilies
        };
    }
    try {
        const eligibleCount = retention.preview(gh, now);
        return {
            ok: true,
            available: true,
            mode: 'retention-dry-run',
            mutated: false,
            eligibleVersionCount: eligibleCount,
            managedFamilies: managed,
            protectedFamilies
        };
    } catch (err) {
        return {
            ok: false,
            mutated: false,
            managedFamilies: managed,
            protectedFamilies,
            ...unavailableRecord('qa-retention-dry-run', err),
            assertionFailure: err?.code === 'ERR_ASSERTION'
        };
    }
}

function collectActiveWorkflowCheckNames(root) {
    const wfDir = path.join(root, '.github/workflows');
    const names = new Set();
    if (!fs.existsSync(wfDir)) return names;
    for (const file of fs.readdirSync(wfDir).filter(f => f.endsWith('.yml') || f.endsWith('.yaml'))) {
        const text = fs.readFileSync(path.join(wfDir, file), 'utf8');
        // Disabled legacy workflows have no active push/pull_request triggers or are manual-only;
        // collect explicit `name:` lines from workflows triggered on push or pull_request.
        if (!/^\s*(?:push|pull_request):/m.test(text) && !/^\s*workflow_call:/m.test(text)) continue;
        for (const m of text.matchAll(/^\s*name:\s*['"]?([^'"\r\n#]+?)['"]?\s*$/gm)) {
            const val = m[1].trim();
            if (val && !val.includes('${{')) names.add(val);
        }
    }
    // Dynamic matrix display names produced by ci-release-matrix.cjs on Build CREXX:
    for (const matrixName of [
        'Core linux-x64', 'Core macos-arm64', 'Core macos-x86_64', 'Core windows-x64',
        'Windows MinGW core quality gate (no binary delivery) / Core windows-mingw (mingw)',
        'Linux Debug Optimizer Parity', 'Verify selected plugin results',
        'Determine Version Metadata', 'Build Linux books / Linux four-book PDFs',
        'Build Linux books', 'Analyze (c-cpp)'
    ]) {
        names.add(matrixName);
    }
    return names;
}

function releaseAudit({target = 'master', root = ROOT, git = defaultGit, gh = defaultGh, repo = REPO, offline = false} = {}) {
    const versionFile = fs.readFileSync(path.join(root, 'VERSION'), 'utf8').trim();
    const readme = fs.readFileSync(path.join(root, 'README.md'), 'utf8');
    const installRun = fs.readFileSync(path.join(root, 'INSTALL-RUN.md'), 'utf8');
    const worklist = parseSanitizerWorklist(fs.readFileSync(path.join(root, 'docs/SANITIZER-WORKLIST.md'), 'utf8'));
    const releaseNoteRel = `docs/releases/v${versionFile.split('+')[0]}.md`;
    const releaseNoteExists = fs.existsSync(path.join(root, releaseNoteRel));
    const dirty = parsePorcelainStatus(git(['status', '--porcelain'], {cwd: root}));
    const tags = new Set(git(['tag', '-l'], {cwd: root}).split(/\r?\n/).filter(Boolean));

    const disagreements = [];
    if (target.startsWith('v') && target.slice(1) !== versionFile) {
        disagreements.push(`Target tag ${target} disagrees with VERSION (${versionFile})`);
    }
    if (!readme.includes(versionFile.split('+')[0])) {
        disagreements.push(`README.md does not mention VERSION ${versionFile.split('+')[0]}`);
    }
    if (!installRun.includes(versionFile.split('+')[0])) {
        disagreements.push(`INSTALL-RUN.md does not mention VERSION ${versionFile.split('+')[0]}`);
    }
    if (!releaseNoteExists) {
        disagreements.push(`Missing versioned release notes ${releaseNoteRel}`);
    }
    if (target.startsWith('v') && tags.has(target)) {
        disagreements.push(`Tag ${target} already exists locally`);
    }

    let protection = {
        available: false,
        status: 'UNAVAILABLE',
        scope: 'branch-protection',
        reason: offline ? 'offline mode requested' : 'not queried',
        requiredChecks: [],
        legacyOrMissingChecks: []
    };

    if (!offline) {
        const branchName = target.startsWith('v') ? 'master' : target;
        const requiredChecks = new Set();
        let queried = false;
        let lastError = null;
        try {
            const prot = gh(`repos/${repo}/branches/${branchName}/protection`);
            queried = true;
            for (const ctx of prot?.required_status_checks?.contexts || []) requiredChecks.add(ctx);
            for (const chk of prot?.required_status_checks?.checks || []) if (chk?.context) requiredChecks.add(chk.context);
        } catch (err) {
            lastError = err;
        }
        try {
            const rules = gh(`repos/${repo}/rules/branches/${branchName}`);
            if (Array.isArray(rules)) {
                queried = true;
                for (const rule of rules) {
                    for (const chk of rule?.parameters?.required_status_checks || []) {
                        if (chk?.context) requiredChecks.add(chk.context);
                    }
                }
            }
        } catch (err) {
            lastError ??= err;
        }

        if (!queried) {
            protection = {
                ...unavailableRecord('branch-protection', lastError || 'no protection endpoint readable'),
                requiredChecks: [],
                legacyOrMissingChecks: []
            };
        } else {
            const activeNames = collectActiveWorkflowCheckNames(root);
            const checks = [...requiredChecks].sort();
            const legacyOrMissingChecks = checks.filter(c => !activeNames.has(c));
            protection = {
                available: true,
                status: legacyOrMissingChecks.length === 0 ? 'OK' : 'MISMATCH',
                branch: branchName,
                requiredChecks: checks,
                legacyOrMissingChecks
            };
        }
    }

    const blockers = [...disagreements];
    if (dirty.length) blockers.push(`Working tree has ${dirty.length} uncommitted file(s)`);
    if (worklist.open.length) {
        blockers.push(`Open sanitizer worklist items (${worklist.open.length}): ${worklist.open.map(x => x.id).join(', ')}`);
    }
    if (!protection.available) {
        blockers.push(`Live branch-protection check unavailable (${protection.reason})`);
    } else if (protection.legacyOrMissingChecks.length) {
        blockers.push(`Branch protection requires disabled/legacy check(s): ${protection.legacyOrMissingChecks.join(', ')}`);
    }

    return {
        ok: blockers.length === 0,
        verdict: blockers.length === 0 ? 'GO' : 'NO-GO',
        settingsMutated: false,
        target,
        version: versionFile,
        releaseNotesPath: releaseNoteRel,
        releaseNoteExists,
        dirtyCount: dirty.length,
        openSanitizerItems: worklist.open,
        protection,
        disagreements,
        blockers
    };
}

function formatReport(command, result, asJson) {
    if (asJson) return JSON.stringify(result, null, 2);
    const lines = [`[steward ${command}]`];
    if (command === 'status') {
        lines.push(`Checkout: ${result.root} (${result.branch} @ ${result.head.slice(0, 12)})`);
        lines.push(`Dirty files: ${result.dirtyCount} (affected package owners: ${result.affectedPackageOwners.join(', ') || 'none'})`);
        lines.push(`Origin refs: ${result.remote.available ? 'OK (head==origin/develop: ' + result.remote.headMatchesOriginDevelop + ')' : 'UNAVAILABLE — ' + result.remote.reason}`);
        lines.push(`Open SAN items (${result.openSanitizerBlockers.length}): ${result.openSanitizerBlockers.map(s => s.id).join(', ') || 'none'}`);
        lines.push(`Local build trees (${result.buildTrees.length}): ${result.buildTrees.map(t => t.name).join(', ') || 'none'}`);
    } else if (command === 'worktrees') {
        for (const wt of result.worktrees) {
            lines.push(`- ${wt.path} [${wt.branch || 'detached'} @ ${wt.head.slice(0, 12)}] dirty=${wt.dirtyCount} unanchoredCommits=${wt.wouldLoseCommitsCount}`);
        }
    } else if (command === 'diagnose') {
        if (!result.available) lines.push(`Evidence UNAVAILABLE (${result.scope}): ${result.reason}`);
        else {
            lines.push(`Run ${result.run.id} (${result.run.headSha.slice(0, 12)} on ${result.run.branch}): ${result.run.status}/${result.run.conclusion}`);
            for (const f of result.failedJobs) {
                lines.push(`  FAIL: ${f.name} -> step "${f.firstFailedStep?.name || 'unknown'}" (${f.totalSeconds}s)`);
            }
        }
    } else if (command === 'verify-run') {
        if (!result.available) lines.push(`Evidence UNAVAILABLE (${result.scope}): ${result.reason}`);
        else {
            lines.push(`Run ${result.run.id}: Verdict=${result.ok ? 'PASS' : 'FAIL'} hosts=${result.allHostsPassed} gates=${result.allRequiredGatesPassed} books=${result.books.ok} codeql=${result.codeql.passed} (${result.codeql.status})`);
            if (result.binaryBooksDivergence) lines.push('  WARNING: Core binaries passed while four-book PDFs failed or are missing!');
            for (const h of result.hostCoverage.filter(x => !x.passed)) lines.push(`  HOST FAIL/MISSING: ${h.profile}`);
            for (const g of result.missingOrFailedGates || []) lines.push(`  GATE FAIL/MISSING: ${g.label} (${g.conclusion || g.status})`);
        }
    } else if (command === 'verify-books') {
        if (!result.available) lines.push(`Evidence UNAVAILABLE (${result.scope}): ${result.reason}`);
        else {
            lines.push(`Books (${result.mode}): ${result.ok ? 'PASS' : 'FAIL'}`);
            if (result.binaryBooksDivergence) lines.push('  WARNING: Binary release assets exist while one or more book PDFs are missing!');
            for (const b of result.books || []) lines.push(`  - ${b.name}: ${b.ok ? 'OK' : 'FAIL (' + (b.reason || 'missing') + ')'} (${b.size} bytes)`);
        }
    } else if (command === 'seeds') {
        if (result.action === 'status') {
            for (const r of result.rows) lines.push(`  ${r.profile.padEnd(14)} ${r.kind.padEnd(18)} ${r.status} ${r.digest ? r.digest.slice(0, 19) + '...' : ''}`);
        } else {
            lines.push(JSON.stringify(result, null, 2));
        }
    } else if (command === 'packages') {
        if (!result.available) lines.push(`Evidence UNAVAILABLE (${result.scope}): ${result.reason}`);
        else lines.push(`Mode=${result.mode} managed=${result.managedFamilies.length} protected=${result.protectedFamilies.length}` +
            (result.eligibleVersionCount !== undefined ? ` eligibleForRetirement=${result.eligibleVersionCount}` : ''));
    } else if (command === 'release-audit') {
        lines.push(`Target=${result.target} Version=${result.version} Verdict=${result.verdict}`);
        for (const b of result.blockers) lines.push(`  BLOCKER: ${b}`);
    }
    return lines.join('\n');
}

const USAGE = `Usage: node scripts/steward.cjs <command> [options]

Read-only Steward Operations CLI (never mutates Git refs, packages, or settings):
  status [--offline] [--json]
  worktrees [--json]
  preflight [build-dir] [--skip-unit-tests] [--portable-dir <dir> --portable-sha256 <hex>] [--import-dir <dir>]
  diagnose <run-id|sha> [--json]
  verify-run <run-id|sha> [--json]
  verify-books [<tag>] [--run <id>] [--dir <asset-dir>] [--version <ver>] [--json]
  seeds [status|diff|promote|rollback] [--profile <p>] [--kind <k>] [--candidate-file <f>] [--confirm-reviewed] [--json]
  packages [--retention-dry-run] [--json]
  release-audit [--target master|vX.Y.Z] [--offline] [--json]
`;

function main(argv = process.argv.slice(2)) {
    const command = argv[0];
    if (!command || command === '--help' || command === '-h' || command === 'help') {
        console.log(USAGE.trimEnd());
        return;
    }
    const {values, positionals} = parseArgs({
        args: argv.slice(1),
        allowPositionals: true,
        options: {
            json: {type: 'boolean'},
            offline: {type: 'boolean'},
            'retention-dry-run': {type: 'boolean'},
            'skip-unit-tests': {type: 'boolean'},
            'portable-dir': {type: 'string'},
            'portable-sha256': {type: 'string'},
            'import-dir': {type: 'string'},
            'bootstrap-dir': {type: 'string'},
            dir: {type: 'string'},
            run: {type: 'string'},
            version: {type: 'string'},
            target: {type: 'string'},
            profile: {type: 'string'},
            kind: {type: 'string'},
            'candidate-file': {type: 'string'},
            'to-file': {type: 'string'},
            digest: {type: 'string'},
            previous: {type: 'string'},
            'confirm-reviewed': {type: 'boolean'}
        }
    });

    if (command === 'preflight') {
        if (positionals[0]) {
            preflight.auditBuildGraph(positionals[0]);
        } else {
            preflight.runFullPreflight({
                skipUnitTests: Boolean(values['skip-unit-tests']),
                portableDir: values['portable-dir'] || '',
                portableSha256: values['portable-sha256'] || '',
                importDir: values['import-dir'] || '',
                bootstrapDir: values['bootstrap-dir'] || ''
            });
        }
        return;
    }

    let result;
    if (command === 'status') {
        result = getStatus({offline: Boolean(values.offline)});
    } else if (command === 'worktrees') {
        result = getWorktrees();
    } else if (command === 'diagnose') {
        if (!positionals[0]) throw Error('diagnose requires <run-id|sha>');
        result = diagnoseRun(positionals[0]);
        if (!result.ok) process.exitCode = 1;
    } else if (command === 'verify-run') {
        if (!positionals[0]) throw Error('verify-run requires <run-id|sha>');
        result = verifyRun(positionals[0]);
        if (!result.ok) process.exitCode = 1;
    } else if (command === 'verify-books') {
        result = verifyBooks({
            tag: positionals[0] || 'dev-snapshot',
            dir: values.dir || '',
            runId: values.run || '',
            version: values.version || ''
        });
        if (!result.ok) process.exitCode = 1;
    } else if (command === 'seeds') {
        result = manageSeeds(positionals[0] || 'status', {
            profile: values.profile || '',
            kind: values.kind || '',
            candidateFile: values['candidate-file'] || '',
            toFile: values['to-file'] || '',
            run: values.run || '',
            digest: values.digest || '',
            previous: values.previous || '',
            confirmReviewed: Boolean(values['confirm-reviewed'])
        });
        if (!result.ok) process.exitCode = 1;
    } else if (command === 'packages') {
        result = inspectPackages({retentionDryRun: Boolean(values['retention-dry-run'])});
        if (!result.ok) process.exitCode = 1;
    } else if (command === 'release-audit') {
        result = releaseAudit({
            target: values.target || positionals[0] || 'master',
            offline: Boolean(values.offline)
        });
        if (!result.ok) process.exitCode = 1;
    } else {
        throw Error('Unknown steward subcommand: ' + command + '\n' + USAGE);
    }

    console.log(formatReport(command, result, Boolean(values.json)));
}

if (require.main === module) {
    try {
        main();
    } catch (err) {
        console.error('Steward CLI failed:', err.message);
        process.exitCode = 1;
    }
}

module.exports = {
    BOOK_SLUGS,
    parseSanitizerWorklist,
    getStatus,
    getWorktrees,
    diagnoseRun,
    inspectPdfFile,
    verifyBooks,
    verifyRun,
    manageSeeds,
    inspectPackages,
    releaseAudit
};

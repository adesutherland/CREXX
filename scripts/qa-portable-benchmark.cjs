'use strict';

// Zero-Python same-input portable RXBIN producer benchmark (Stage M3, Decision D2).
// Compares `linux-x86_64` vs `macos-arm64` producing and verifying the exact
// portable Release `.rxbin` cohort (`scripts/qa-portable.mjs`), including
// runner queue, seed restore, producer build, export/verification, artifact
// upload/download transfer, and receipt parity — while explicitly excluding
// unrelated platform costs (code signing, notarization, installers, optional
// native plugins, book PDF LaTeX, and 25-minute broad qa-smoke).
//
// Holds canonical production host selection at `linux-x86_64` (`DEFAULT_PORTABLE_PRODUCER`)
// until Build Steward compares live receipts.

const fs = require('node:fs');
const os = require('node:os');
const path = require('node:path');
const {createHash} = require('node:crypto');
const {execFileSync, spawnSync} = require('node:child_process');
const {parseArgs, isDeepStrictEqual: equal} = require('node:util');
const actions = require('./qa-actions.cjs');
const portable = require('./qa-portable.mjs');

const ROOT = path.resolve(__dirname, '..');
const DEFAULT_PORTABLE_PRODUCER = 'linux-x86_64';
// This threshold only flags a candidate for review. It cannot change the producer.
const MACOS_SWITCH_MARGIN_SECONDS = 300;

const BENCHMARK_PROFILES = new Set(['linux-x86_64', 'macos-arm64']);
const PORTABLE_LIBRARIES = ['library.rxbin', 'classlib.rxbin', 'rxfnsg.rxbin'];
const PORTABLE_EXITS = 'rxcexits.rxbin';
const PORTABLE_FIXTURES = ['test_rxvml_spans.rxbin', 'test_context_output.rxbin', 'test_initializer_lineage.rxbin'];
const PORTABLE_PROBE = 'probe.rxbin';
const PROBE_EXPECTED = 'MIX 0 6 1\n';
const PROBE_SOURCE = `options levelb
import rxfnsb
import data
import rxint
import rxfs
import rxvml_spans
items = .arraylist()
say upper(rxvml_spans..identity('mix')) items.size() rxint..gcd(84, 30) rxfs..isfile('classlib.rxbin')
`;

// Exact Ninja targets required to produce and self-verify the portable RXBIN cohort
// on any 64-bit little-endian Unix/macOS host, with zero installer/signing/plugin bloat.
const PORTABLE_BENCHMARK_TARGETS = [
    'library',
    'compiler_exit_bin',
    'classlib',
    'rxfnsg',
    'test_rxvml_spans_bin',
    'test_context_output_bin',
    'test_initializer_lineage_bin',
    'llrxascataloggen',
    'rxpa-contract',
    'fs',
    'rxc',
    'rxas',
    'rxlink',
    'rxbvm',
    'rxtvm'
];

const EXCLUDED_FIXED_PLATFORM_COSTS = [
    'Apple Developer ID signing, notarization, and .pkg stapling',
    'Debian .deb, Windows NSIS/ZIP, and SDK archive packaging',
    'Optional native plugins (llama, sqlite, vector, gtk)',
    'Linux LaTeX 4-book PDF typesetting',
    'Linux apt-get gcc-multilib mirror download (tracked separately from producer build)',
    '25-minute qa-smoke CTest regression sweep'
];

const sha256 = bytes => createHash('sha256').update(bytes).digest('hex');
const round3 = num => Math.round(num * 1000) / 1000;
const exe = name => process.platform === 'win32' ? name + '.exe' : name;

const portableFiles = portable.files;

function runCheckedTool(buildDir, workDir, tool, args, expectedOut = null, expectedErr = null, runSpawn = spawnSync) {
    const env = {...process.env, CREXX_HOME: workDir};
    for (const k of Object.keys(env)) {
        if (k.startsWith('RXCP_')) delete env[k];
    }
    const res = runSpawn(path.join(buildDir, 'bin', exe(tool)), args, {cwd: workDir, env});
    if (res.error) throw res.error;
    const normBuf = (buf, txt) => buf.equals(Buffer.from(txt)) ||
        (process.platform === 'win32' && buf.equals(Buffer.from(txt.replaceAll('\n', '\r\n'))));
    if (res.status !== 0 ||
        (expectedOut !== null && !normBuf(res.stdout, expectedOut)) ||
        (expectedErr !== null && !normBuf(res.stderr, expectedErr))) {
        throw Error(`${tool} ${args.join(' ')} exited ${res.status}: stdout=${JSON.stringify(res.stdout.toString().slice(0, 300))} stderr=${JSON.stringify(res.stderr.toString().slice(0, 300))}`);
    }
}

function exportAndVerifyBenchmarkPayload(buildDir, outputDir, profile, {commit = '', runSpawn = spawnSync} = {}) {
    if (!BENCHMARK_PROFILES.has(profile)) {
        throw Error(`Unsupported portable benchmark profile ${JSON.stringify(profile)} (expected linux-x86_64 or macos-arm64)`);
    }
    const resolvedBuild = fs.realpathSync(buildDir);
    if (fs.existsSync(outputDir)) {
        throw Error(`Benchmark payload output directory already exists: ${outputDir}`);
    }
    fs.mkdirSync(path.dirname(outputDir), {recursive: true});

    const tmp = fs.mkdtempSync(path.join(os.tmpdir(), 'crexx-port-bench-'));
    try {
        const stageDir = path.join(tmp, 'payload');
        let totalBytes = 0;
        const fileHashes = {};
        for (const rel of portableFiles()) {
            const src = path.join(resolvedBuild, rel);
            const lst = fs.lstatSync(src, {throwIfNoEntry: false});
            if (!lst || !lst.isFile() || lst.isSymbolicLink()) {
                throw Error(`Missing or symlinked portable producer output: ${rel}`);
            }
            const bytes = fs.readFileSync(src);
            if (!bytes.length || (rel.endsWith('.rxbin') && !bytes.subarray(0, 8).equals(Buffer.from('cReXx008')))) {
                throw Error(`Empty or invalid RXBIN008 magic in ${rel}`);
            }
            const dst = path.join(stageDir, rel);
            fs.mkdirSync(path.dirname(dst), {recursive: true});
            fs.writeFileSync(dst, bytes);
            fileHashes[rel] = sha256(bytes);
            totalBytes += bytes.length;
        }

        // Export catalogue & rxfs contracts
        const contractWork = path.join(tmp, 'contracts');
        fs.mkdirSync(contractWork, {recursive: true});
        runCheckedTool(resolvedBuild, contractWork, 'llrxascataloggen', ['catalogue.crexx'], '', '', runSpawn);
        runCheckedTool(resolvedBuild, contractWork, 'rxpa-contract', [
            '--rxbin', '--provider', 'rxfs', path.join(resolvedBuild, 'bin/rxfs.rxplugin'), '-o', 'rxfs.rxbin'
        ], '', '', runSpawn);
        const catalogue = sha256(fs.readFileSync(path.join(contractWork, 'catalogue.crexx')));
        const rxfs = sha256(fs.readFileSync(path.join(contractWork, 'rxfs.rxbin')));

        // Compile probe & verify across BOTH concrete VMs (`rxbvm` and `rxtvm`)
        const verifyWork = path.join(tmp, 'verify');
        fs.mkdirSync(verifyWork, {recursive: true});
        for (const name of [...PORTABLE_LIBRARIES, PORTABLE_EXITS]) {
            fs.copyFileSync(path.join(stageDir, 'bin', name), path.join(verifyWork, name));
        }
        for (const name of PORTABLE_FIXTURES) {
            fs.copyFileSync(path.join(stageDir, 'interpreter', name), path.join(verifyWork, name));
        }
        const pluginPath = path.join(verifyWork, 'rxfs.rxplugin');
        fs.copyFileSync(path.join(resolvedBuild, 'bin/rxfs.rxplugin'), pluginPath);
        fs.writeFileSync(path.join(verifyWork, 'consumer.crexx'), PROBE_SOURCE);
        runCheckedTool(resolvedBuild, verifyWork, 'rxc', ['-n', '--no-exe-import', '-i', '.', '-o', 'consumer', 'consumer.crexx'], '', '', runSpawn);
        runCheckedTool(resolvedBuild, verifyWork, 'rxas', ['-n', '-o', 'consumer', 'consumer'], '', '', runSpawn);
        const probeBytes = fs.readFileSync(path.join(verifyWork, 'consumer.rxbin'));
        fs.writeFileSync(path.join(stageDir, PORTABLE_PROBE), probeBytes);
        fileHashes[PORTABLE_PROBE] = sha256(probeBytes);
        totalBytes += probeBytes.length;

        const runners = ['rxbvm', 'rxtvm'];
        const vmDigests = runners.map(vm => sha256(fs.readFileSync(path.join(resolvedBuild, 'bin', exe(vm)))));
        if (new Set(vmDigests).size !== runners.length) {
            throw Error('Expected distinct concrete rxbvm and rxtvm binaries on benchmark producer');
        }
        for (const vm of runners) {
            runCheckedTool(resolvedBuild, verifyWork, vm, [
                '--no-autoload', 'consumer.rxbin', ...PORTABLE_LIBRARIES, PORTABLE_FIXTURES[0], pluginPath
            ], PROBE_EXPECTED, '', runSpawn);
            runCheckedTool(resolvedBuild, verifyWork, vm, [
                '--no-autoload', PORTABLE_FIXTURES[1], PORTABLE_LIBRARIES[0]
            ], 'SAA_PRIVATE\n', 'SAA_ERROR_PRIVATE', runSpawn);
            runCheckedTool(resolvedBuild, verifyWork, vm, [
                '--no-autoload', PORTABLE_FIXTURES[2]
            ], 'probe', '', runSpawn);
        }
        runCheckedTool(resolvedBuild, verifyWork, 'rxlink', [
            '-o', 'joined', 'consumer.rxbin', ...PORTABLE_LIBRARIES, PORTABLE_FIXTURES[0]
        ], '', '', runSpawn);
        for (const vm of runners) {
            runCheckedTool(resolvedBuild, verifyWork, vm, ['--no-autoload', 'joined.rxbin', pluginPath], PROBE_EXPECTED, '', runSpawn);
        }

        const manifestData = {
            schema: 1,
            benchmark: true,
            producer: profile,
            commit,
            files: Object.fromEntries(Object.entries(fileHashes).sort(([a], [b]) => a.localeCompare(b))),
            catalogue,
            rxfs
        };
        const manifestBytes = Buffer.from(JSON.stringify(manifestData, null, 2) + '\n', 'utf8');
        // Reuse the production inventory and receiver. The benchmark marker
        // and lack of a publication key prevent admission as a published donor.
        fs.writeFileSync(path.join(stageDir, 'portable.json'), manifestBytes);
        const manifestDigest = sha256(manifestBytes);
        fs.cpSync(stageDir, outputDir, {recursive: true});
        return {
            manifestDigest,
            fileCount: Object.keys(fileHashes).length,
            artifactBytes: totalBytes,
            catalogue,
            rxfs,
            files: manifestData.files
        };
    } finally {
        fs.rmSync(tmp, {recursive: true});
    }
}

function produceBenchmark({
    root = ROOT,
    buildDir,
    outputDir,
    receiptPath,
    profile = process.env.CREXX_QA_PROFILE || 'linux-x86_64',
    jobs = 4,
    commit = '',
    qaImportDir = '',
    dslTag = '',
    llvmDir = '',
    disableParser = false,
    jobStartedAtMs = 0,
    queueSeconds = null,
    seedRestoreSeconds = 0,
    llvmSetupSeconds = 0,
    configureArgs = [],
    skipBuild = false,
    runTool = execFileSync,
    runSpawn = spawnSync
} = {}) {
    if (!BENCHMARK_PROFILES.has(profile)) {
        throw Error(`Benchmark requires linux-x86_64 or macos-arm64, got ${profile}`);
    }
    const resolvedCommit = commit || runTool('git', ['-C', root, 'rev-parse', 'HEAD'], {encoding: 'utf8'}).trim();
    const resolvedBuild = path.resolve(buildDir);

    const effectiveConfigureArgs = [...configureArgs];
    if (llvmDir) effectiveConfigureArgs.push('-DCREXX_ENABLE_JIT=ON', '-DLLVM_DIR=' + llvmDir);
    if (qaImportDir) {
        const resolvedImport = path.resolve(qaImportDir);
        if (!fs.existsSync(resolvedImport)) {
            throw Error(`--qa-import directory does not exist: ${resolvedImport}`);
        }
        effectiveConfigureArgs.push(`-DCREXX_QA_IMPORT=${resolvedImport.replaceAll('\\', '/')}`);
    }
    if (disableParser) {
        effectiveConfigureArgs.push('-DENABLE_PARSER_MODE=OFF');
    } else if (dslTag) {
        if (!/^[0-9a-f]{40}$/.test(dslTag)) {
            throw Error(`Expected 40-character parser SHA for --dsl-tag, got ${JSON.stringify(dslTag)}`);
        }
        effectiveConfigureArgs.push('-DENABLE_PARSER_MODE=ON', '-DCREXX_ALLOW_NETWORK_DOWNLOADS=ON',
            '-DDSLSH_PREFER_LOCAL=OFF', `-DDSLSH_GIT_TAG=${dslTag}`);
    }

    if (!skipBuild && fs.existsSync(path.join(resolvedBuild, 'build.ninja')))
        throw Error('Expected a fresh benchmark producer build');
    let configureSeconds = 0;
    if (!fs.existsSync(path.join(resolvedBuild, 'build.ninja'))) {
        const t0 = performance.now();
        runTool('cmake', [
            '-S', root,
            '-B', resolvedBuild,
            '-G', 'Ninja',
            '-DCMAKE_BUILD_TYPE=Release',
            '-DCREXX_BUILD_RESEARCH_COMPILERS=OFF',
            '-DENABLE_LLAMA=OFF',
            `-DCREXX_BUILD_COMMIT=${resolvedCommit}`,
            ...effectiveConfigureArgs
        ], {stdio: 'inherit'});
        configureSeconds = round3((performance.now() - t0) / 1000);
    }

    let producerBuildSeconds = 0;
    const actionCounts = {compiled: 0, archives: 0, links: 0, bytecode: 0, copies: 0, checks: 0};
    if (!skipBuild) {
        const logPath = path.join(resolvedBuild, '.ninja_log');
        const readLog = () => fs.existsSync(logPath)
            ? fs.readFileSync(logPath, 'utf8').trim().split(/\r?\n/).slice(1).map(r => r.split('\t')[3]?.replaceAll('\\', '/')).filter(Boolean)
            : [];
        const before = readLog().length;
        const tBuild = performance.now();
        runTool('ninja', ['-C', resolvedBuild, '-j', String(jobs), ...PORTABLE_BENCHMARK_TARGETS], {stdio: 'inherit'});
        producerBuildSeconds = round3((performance.now() - tBuild) / 1000);
        const after = readLog().slice(before);
        if (fs.existsSync(path.join(resolvedBuild, 'build.ninja'))) {
            const g = actions.graph(resolvedBuild);
            const seen = new Set();
            for (const out of after) {
                const rel = actions.relToBuild(resolvedBuild, path.resolve(resolvedBuild, out));
                const edge = g.edges.get(rel) || g.edges.get(out);
                const key = edge ? edge.main : rel;
                if (seen.has(key)) continue;
                seen.add(key);
                if (edge) actionCounts[actions.classifyEdge(edge, resolvedBuild, g)]++;
            }
        }
    }

    const tExport = performance.now();
    const payload = exportAndVerifyBenchmarkPayload(resolvedBuild, path.resolve(outputDir), profile, {
        commit: resolvedCommit,
        runSpawn
    });
    const exportAndVerifySeconds = round3((performance.now() - tExport) / 1000);

    const receipt = {
        schema: 1,
        kind: 'portable-producer-benchmark-receipt',
        profile,
        commit: resolvedCommit,
        parser: disableParser ? '' : dslTag,
        seeded: Boolean(qaImportDir),
        defaultHostHeld: DEFAULT_PORTABLE_PRODUCER,
        targets: PORTABLE_BENCHMARK_TARGETS,
        excludedFixedPlatformCosts: EXCLUDED_FIXED_PLATFORM_COSTS,
        timings: {
            jobStartedAtUtc: jobStartedAtMs ? new Date(jobStartedAtMs).toISOString() : null,
            queueSeconds: queueSeconds !== null ? round3(queueSeconds) : null,
            seedRestoreSeconds: round3(seedRestoreSeconds),
            llvmSetupSecondsExcludedFromCore: round3(llvmSetupSeconds),
            configureSeconds,
            producerBuildSeconds,
            exportAndVerifySeconds,
            uploadTransferSeconds: null,
            downloadTransferSeconds: null
        },
        actionCounts,
        payload: {
            manifestDigest: payload.manifestDigest,
            fileCount: payload.fileCount,
            artifactBytes: payload.artifactBytes,
            catalogue: payload.catalogue,
            rxfs: payload.rxfs,
            files: payload.files
        }
    };
    if (receiptPath) {
        fs.mkdirSync(path.dirname(path.resolve(receiptPath)), {recursive: true});
        fs.writeFileSync(path.resolve(receiptPath), JSON.stringify(receipt, null, 2) + '\n');
    }
    return receipt;
}

function resolveQueueSeconds(receipt, jobsApiPayload = null) {
    if (typeof receipt.timings?.queueSeconds === 'number') return round3(receipt.timings.queueSeconds);
    if (jobsApiPayload && Array.isArray(jobsApiPayload.jobs)) {
        const match = jobsApiPayload.jobs.find(j =>
            typeof j.name === 'string' && j.name.endsWith('Portable benchmark ' + receipt.profile) &&
            j.created_at && j.started_at);
        if (match) {
            const q = (Date.parse(match.started_at) - Date.parse(match.created_at)) / 1000;
            if (Number.isFinite(q) && q >= 0) return round3(q);
        }
    }
    throw Error('Missing queue time for ' + receipt.profile);
}

function consumePayload(dir, receiver, receipt, prove = portable.prove) {
    const start = performance.now();
    const manifest = path.join(dir, 'portable.json');
    if (!fs.lstatSync(manifest).isFile()) throw Error('Invalid benchmark manifest');
    const bytes = fs.readFileSync(manifest);
    const {files, catalogue, rxfs, manifestDigest} = receipt.payload;
    const expected = {schema: 1, benchmark: true, producer: receipt.profile,
        commit: receipt.commit, files, catalogue, rxfs};
    if (sha256(bytes) !== manifestDigest || !equal(JSON.parse(bytes), expected) ||
        !equal(portable.inventory(dir), files)) throw Error('Downloaded benchmark payload differs from receipt');
    // Both artifacts run on the same receiver with its own native contracts
    // and concrete VMs. No producer executable crosses the host boundary.
    prove(dir, receiver, expected, 'linux-x86_64', true);
    return round3((performance.now() - start) / 1000);
}

function compareReceipts(linuxReceipt, macosReceipt, {
    transferTimings = {},
    jobsApiPayload = null
} = {}) {
    if (linuxReceipt?.profile !== 'linux-x86_64') throw Error('Expected linux-x86_64 receipt');
    if (macosReceipt?.profile !== 'macos-arm64') throw Error('Expected macos-arm64 receipt');
    if (!/^[a-f0-9]{40}$/.test(linuxReceipt.commit) || linuxReceipt.commit !== macosReceipt.commit) {
        throw Error(`Same-input benchmark requires identical commit: Linux=${linuxReceipt.commit} vs macOS=${macosReceipt.commit}`);
    }
    if (linuxReceipt.parser !== macosReceipt.parser || linuxReceipt.seeded !== macosReceipt.seeded)
        throw Error('Benchmark producers used different parser or seed selections');
    const members = [...portableFiles(), PORTABLE_PROBE].sort();
    for (const r of [linuxReceipt, macosReceipt]) {
        if (r.schema !== 1 || r.kind !== 'portable-producer-benchmark-receipt' ||
            typeof r.seeded !== 'boolean' || !equal(r.targets, PORTABLE_BENCHMARK_TARGETS))
            throw Error('Unexpected benchmark producer or targets for ' + r.profile);
        if (!equal(Object.keys(r.payload.files || {}).sort(), members) ||
            r.payload.fileCount !== members.length ||
            ![...Object.values(r.payload.files), r.payload.catalogue, r.payload.rxfs, r.payload.manifestDigest]
                .every(value => typeof value === 'string' && /^[a-f0-9]{64}$/.test(value)))
            throw Error('Incomplete portable inventory for ' + r.profile);
    }

    const linuxFiles = linuxReceipt.payload.files || {};
    const macFiles = macosReceipt.payload.files || {};
    const allNames = [...new Set([...Object.keys(linuxFiles), ...Object.keys(macFiles)])].sort();
    const differingFiles = [];
    let exactMatches = 0;
    for (const name of allNames) {
        if (linuxFiles[name] && linuxFiles[name] === macFiles[name]) exactMatches++;
        else differingFiles.push({file: name, linuxSha256: linuxFiles[name] || null, macosSha256: macFiles[name] || null});
    }
    const catalogueMatch = linuxReceipt.payload.catalogue === macosReceipt.payload.catalogue;
    const rxfsContractMatch = linuxReceipt.payload.rxfs === macosReceipt.payload.rxfs;
    const byteIdentical = differingFiles.length === 0 && catalogueMatch && rxfsContractMatch;

    function summarizeHost(r) {
        const t = r.timings || {};
        const tr = transferTimings[r.profile] || {};
        const queueSeconds = resolveQueueSeconds(r, jobsApiPayload);
        const uploadSeconds = tr.uploadSeconds ?? t.uploadTransferSeconds;
        const downloadSeconds = tr.downloadSeconds ?? t.downloadTransferSeconds;
        const consumerSeconds = tr.consumerSeconds;
        if (![queueSeconds, uploadSeconds, downloadSeconds, consumerSeconds, t.seedRestoreSeconds,
            t.configureSeconds, t.producerBuildSeconds, t.exportAndVerifySeconds]
            .every(v => Number.isFinite(v) && v >= 0)) throw Error('Missing or invalid benchmark timing for ' + r.profile);
        const transferSeconds = round3(uploadSeconds + downloadSeconds);
        const seedRestoreSeconds = round3(t.seedRestoreSeconds || 0);
        const configureSeconds = round3(t.configureSeconds || 0);
        const producerBuildSeconds = round3(t.producerBuildSeconds || 0);
        const exportAndVerifySeconds = round3(t.exportAndVerifySeconds || 0);
        const netComparableSeconds = round3(
            queueSeconds + seedRestoreSeconds + configureSeconds +
            producerBuildSeconds + exportAndVerifySeconds + transferSeconds + consumerSeconds
        );
        return {
            profile: r.profile,
            queueSeconds,
            seedRestoreSeconds,
            configureSeconds,
            producerBuildSeconds,
            exportAndVerifySeconds,
            uploadSeconds,
            downloadSeconds,
            transferSeconds,
            consumerSeconds,
            netComparableSeconds,
            excludedLlvmSetupSeconds: round3(t.llvmSetupSecondsExcludedFromCore || 0),
            artifactBytes: r.payload.artifactBytes,
            actionCounts: r.actionCounts
        };
    }

    const linux = summarizeHost(linuxReceipt);
    const macos = summarizeHost(macosReceipt);
    const linuxMinusMacosSeconds = round3(linux.netComparableSeconds - macos.netComparableSeconds);

    const candidateRecommendation = (byteIdentical && linuxMinusMacosSeconds >= MACOS_SWITCH_MARGIN_SECONDS)
        ? 'consider-macos-arm64-for-steward-review'
        : 'retain-linux-x86_64';

    return {
        schema: 1,
        kind: 'portable-producer-benchmark-comparison',
        commit: linuxReceipt.commit,
        defaultHostHeld: DEFAULT_PORTABLE_PRODUCER,
        switchMarginThresholdSeconds: MACOS_SWITCH_MARGIN_SECONDS,
        candidateRecommendation,
        excludedFixedPlatformCosts: EXCLUDED_FIXED_PLATFORM_COSTS,
        parity: {
            byteIdentical,
            catalogueMatch,
            rxfsContractMatch,
            totalFiles: allNames.length,
            exactByteMatches: exactMatches,
            differingFiles
        },
        hosts: {
            'linux-x86_64': linux,
            'macos-arm64': macos
        },
        deltaSecondsLinuxMinusMacos: linuxMinusMacosSeconds
    };
}

function renderComparisonMarkdown(cmp) {
    const L = cmp.hosts['linux-x86_64'];
    const M = cmp.hosts['macos-arm64'];
    const lines = [
        `### Same-Input Portable RXBIN Producer Benchmark (\`${cmp.commit.slice(0, 12)}\`)`,
        '',
        `- **Default Production Host (Held Unchanged):** \`${cmp.defaultHostHeld}\``,
        `- **Benchmark Recommendation (Threshold \`${cmp.switchMarginThresholdSeconds}s\`):** \`${cmp.candidateRecommendation}\` (\`linux - macos = ${cmp.deltaSecondsLinuxMinusMacos}s\`)`,
        `- **Contract & Payload Parity:** \`catalogue=${cmp.parity.catalogueMatch}\`, \`rxfs=${cmp.parity.rxfsContractMatch}\`, \`byteMatches=${cmp.parity.exactByteMatches}/${cmp.parity.totalFiles}\``,
        '',
        '| Phase (Unrelated Platform Costs Excluded) | `linux-x86_64` | `macos-arm64` |',
        '| --- | ---: | ---: |',
        `| Runner Queue | \`${L.queueSeconds}s\` | \`${M.queueSeconds}s\` |`,
        `| Seed Restore (\`qa-prepare\`) | \`${L.seedRestoreSeconds}s\` | \`${M.seedRestoreSeconds}s\` |`,
        `| CMake Configure | \`${L.configureSeconds}s\` | \`${M.configureSeconds}s\` |`,
        `| Portable Producer Build | \`${L.producerBuildSeconds}s\` | \`${M.producerBuildSeconds}s\` |`,
        `| Export + \`rxbvm\`/\`rxtvm\` Receipt Verify | \`${L.exportAndVerifySeconds}s\` | \`${M.exportAndVerifySeconds}s\` |`,
        `| Artifact Transfer (Upload + Download) | \`${L.transferSeconds}s\` (\`${L.uploadSeconds}s + ${L.downloadSeconds}s\`) | \`${M.transferSeconds}s\` (\`${M.uploadSeconds}s + ${M.downloadSeconds}s\`) |`,
        `| Linux receiver verification | ${L.consumerSeconds}s | ${M.consumerSeconds}s |`,
        `| **Net Comparable End-to-End** | **\`${L.netComparableSeconds}s\`** | **\`${M.netComparableSeconds}s\`** |`,
        `| Payload Bytes | \`${L.artifactBytes}\` B | \`${M.artifactBytes}\` B |`,
        '',
        '> **Excluded unrelated fixed platform costs:** ' + cmp.excludedFixedPlatformCosts.join('; ') + '.'
    ];
    return lines.join('\n') + '\n';
}

function main(argv = process.argv.slice(2), {prove = portable.prove, summary = process.env.GITHUB_STEP_SUMMARY} = {}) {
    const {values, positionals} = parseArgs({
        args: argv,
        allowPositionals: true,
        options: {
            build: {type: 'string', default: ''},
            output: {type: 'string', default: ''},
            receipt: {type: 'string', default: ''},
            profile: {type: 'string', default: process.env.CREXX_QA_PROFILE || 'linux-x86_64'},
            jobs: {type: 'string', default: '4'},
            commit: {type: 'string', default: ''},
            'qa-import': {type: 'string', default: ''},
            'dsl-tag': {type: 'string', default: ''},
            'llvm-dir': {type: 'string'},
            'linux-payload': {type: 'string'},
            'macos-payload': {type: 'string'},
            receiver: {type: 'string'},
            'disable-parser': {type: 'boolean', default: false},
            'queue-seconds': {type: 'string', default: ''},
            'seed-restore-seconds': {type: 'string', default: '0'},
            'llvm-setup-seconds': {type: 'string', default: '0'},
            'skip-build': {type: 'boolean', default: false},
            linux: {type: 'string', default: ''},
            'linux-receipt': {type: 'string', default: ''},
            macos: {type: 'string', default: ''},
            'macos-receipt': {type: 'string', default: ''},
            'transfer-json': {type: 'string', default: ''},
            'jobs-json': {type: 'string', default: ''}
        }
    });

    const cmd = positionals[0];
    if (cmd === 'targets') {
        console.log(PORTABLE_BENCHMARK_TARGETS.join(' '));
        return;
    }
    if (cmd === 'produce') {
        if (!values.build || !values.output) throw Error('produce requires --build <dir> and --output <dir>');
        const receipt = produceBenchmark({
            buildDir: values.build,
            outputDir: values.output,
            receiptPath: values.receipt,
            profile: values.profile,
            jobs: Number(values.jobs || '4'),
            commit: values.commit,
            qaImportDir: values['qa-import'],
            dslTag: values['dsl-tag'],
            llvmDir: values['llvm-dir'],
            disableParser: values['disable-parser'],
            queueSeconds: values['queue-seconds'] !== '' ? Number(values['queue-seconds']) : null,
            seedRestoreSeconds: Number(values['seed-restore-seconds'] || '0'),
            llvmSetupSeconds: Number(values['llvm-setup-seconds'] || '0'),
            skipBuild: values['skip-build']
        });
        console.error('CREXX_QA_SUMMARY_V1 ' + JSON.stringify({
            kind: 'portable-benchmark-produce',
            profile: receipt.profile,
            defaultHostHeld: receipt.defaultHostHeld,
            timings: receipt.timings,
            fileCount: receipt.payload.fileCount,
            artifactBytes: receipt.payload.artifactBytes
        }));
        console.log(JSON.stringify(receipt, null, 2));
        return;
    }
    if (cmd === 'compare') {
        const linuxArg = values.linux || values['linux-receipt'];
        const macosArg = values.macos || values['macos-receipt'];
        if (!linuxArg || !macosArg) throw Error('compare requires --linux <receipt.json> and --macos <receipt.json>');
        const linuxReceipt = JSON.parse(fs.readFileSync(path.resolve(linuxArg), 'utf8'));
        const macosReceipt = JSON.parse(fs.readFileSync(path.resolve(macosArg), 'utf8'));
        const transferTimings = values['transfer-json']
            ? JSON.parse(fs.readFileSync(path.resolve(values['transfer-json']), 'utf8'))
            : {};
        const jobsApiPayload = values['jobs-json']
            ? JSON.parse(fs.readFileSync(path.resolve(values['jobs-json']), 'utf8'))
            : null;
        if (!values.receiver || !values['linux-payload'] || !values['macos-payload'])
            throw Error('Comparison requires both downloaded payloads and a Linux receiver');
        for (const [r, name] of [[linuxReceipt, 'linux'], [macosReceipt, 'macos']]) {
            if (r.commit !== values.commit || r.parser !== values['dsl-tag'] ||
                !transferTimings[r.profile]) throw Error('Unexpected benchmark input for ' + name);
            transferTimings[r.profile].consumerSeconds =
                consumePayload(values[name + '-payload'], values.receiver, r, prove);
        }
        const cmp = compareReceipts(linuxReceipt, macosReceipt, {transferTimings, jobsApiPayload});
        if (values.output) {
            fs.mkdirSync(path.dirname(path.resolve(values.output)), {recursive: true});
            fs.writeFileSync(path.resolve(values.output), JSON.stringify(cmp, null, 2) + '\n');
        }
        const md = renderComparisonMarkdown(cmp);
        if (summary) fs.appendFileSync(summary, md);
        console.error('CREXX_QA_SUMMARY_V1 ' + JSON.stringify({
            kind: 'portable-benchmark-compare',
            commit: cmp.commit,
            defaultHostHeld: cmp.defaultHostHeld,
            recommendation: cmp.candidateRecommendation,
            linuxSeconds: cmp.hosts['linux-x86_64'].netComparableSeconds,
            macosSeconds: cmp.hosts['macos-arm64'].netComparableSeconds,
            byteIdentical: cmp.parity.byteIdentical
        }));
        console.log(JSON.stringify(cmp, null, 2));
        return;
    }
    throw Error('Expected subcommand: targets, produce, or compare');
}

module.exports = {
    DEFAULT_PORTABLE_PRODUCER,
    MACOS_SWITCH_MARGIN_SECONDS,
    PORTABLE_BENCHMARK_TARGETS,
    EXCLUDED_FIXED_PLATFORM_COSTS,
    portableFiles,
    consumePayload,
    exportAndVerifyBenchmarkPayload,
    produceBenchmark,
    compareReceipts,
    renderComparisonMarkdown,
    main
};

if (require.main === module) {
    try { main(); }
    catch (err) {
        console.error('qa-portable-benchmark failed:', err.message);
        process.exitCode = 1;
    }
}

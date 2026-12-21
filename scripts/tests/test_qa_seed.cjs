'use strict';

const {test} = require('node:test');
const assert = require('node:assert/strict');
const crypto = require('node:crypto');
const os = require('node:os');
const fs = require('node:fs');
const path = require('node:path');
const {spawnSync} = require('node:child_process');
const seed = require('../qa-seed.cjs');
const profile = 'linux-x86_64';
const kind = 'bootstrap-tools';
const repo = 'adesutherland/CREXX';
const workflow = '.github/workflows/build.yml';
const digest = 'sha256:' + 'c'.repeat(64);
const key = 'b'.repeat(64);
const commit = 'a'.repeat(40);
const hash = bytes => crypto.createHash('sha256').update(bytes).digest('hex');

function setup(t) {
    const root = fs.mkdtempSync(path.join(os.tmpdir(), 'qa seed '));
    t.after(() => fs.rmSync(root, {recursive: true}));
    const file = path.join(root, 'approved.json');
    const args = {profile, kind, run: 42, digest, previous: 'none'};
    const job = {id: 42, path: workflow, head_branch: 'develop', event: 'workflow_dispatch',
        status: 'completed', conclusion: 'success', head_repository: {full_name: repo}, head_sha: commit, run_attempt: 2};
    const record = {key, digest, commit, compatibility: seed.compatibility(profile, kind)};
    const artifact = {schema: 1, profile, kind, run: 42, attempt: 2, record};
    const run = (tool, argv) => {
        assert.equal(tool, 'gh');
        if (argv[0] === 'api') return JSON.stringify(job);
        assert.deepEqual(argv.slice(0, -1), ['run', 'download', '42', '--repo', repo, '--name',
            'seed-candidate-bootstrap-tools-linux-x86_64', '--dir']);
        fs.writeFileSync(path.join(argv.at(-1), 'seed-candidate.json'), JSON.stringify(artifact));
    };
    return {root, file, args, job, artifact, opts: {env: {}, file, run}};
}

test('explicit per-profile promotion preserves other slots and refuses concurrent or CI changes', t => {
    const {file, args, opts} = setup(t);
    assert.equal(seed.pinFor(profile, kind, opts), null);
    seed.promote(args, opts);
    assert.deepEqual(seed.pinFor(profile, kind, opts), {key, commit, digest});
    assert.equal(seed.pinFor(profile, 'compiler-g0', opts), null);
    assert.equal(seed.pinFor('macos-arm64', kind, opts), null);
    for (const mode of ['candidate', 'source']) {
        const env = {CREXX_QA_SEED_MODE: mode};
        assert.equal(seed.pinFor(profile, kind, {...opts, env}), null);
    }
    const original = fs.readFileSync(file);
    assert.throws(() => seed.promote(args, opts), /changed since review/);
    assert.throws(() => seed.promote(args, {...opts, env: {GITHUB_ACTIONS: 'true'}}), /cannot promote/);
    assert.deepEqual(fs.readFileSync(file), original);
});

test('failed or mismatched candidates cannot replace a working selection', t => {
    const {file, args, opts, job, artifact} = setup(t);
    seed.promote(args, opts);
    args.previous = digest;
    const original = fs.readFileSync(file);
    for (const changes of [{conclusion: 'failure'}, {head_sha: key}, {event: 'push'}, {head_branch: 'master'},
        {path: 'other.yml'}, {run_attempt: 3}, {head_repository: {full_name: 'other/repo'}}]) {
        const prior = {...job};
        Object.assign(job, changes);
        assert.throws(() => seed.promote(args, opts));
        Object.assign(job, prior);
    }
    for (const changes of [{profile: 'windows-msvc'}, {kind: 'compiler-g0'},
        {record: {...artifact.record, digest: 'sha256:' + key}}, {record: {...artifact.record, compatibility: key}}]) {
        const prior = {...artifact};
        Object.assign(artifact, changes);
        assert.throws(() => seed.promote(args, opts));
        Object.assign(artifact, prior);
    }
    assert.deepEqual(fs.readFileSync(file), original);
    assert.equal(seed.pinFor(profile, kind, opts).digest, digest);
});

test('publisher proposes readback only from the exact candidate lane and never selects it', t => {
    const {root, file, artifact} = setup(t);
    const event = path.join(root, 'event');
    const output = path.join(root, 'seed-candidate.json');
    const env = {GITHUB_REPOSITORY: repo, GITHUB_EVENT_NAME: 'workflow_dispatch', GITHUB_REF: 'refs/heads/develop',
        GITHUB_WORKFLOW_REF: repo + '/' + workflow + '@refs/heads/develop', GITHUB_EVENT_PATH: event,
        GITHUB_SHA: commit, GITHUB_RUN_ID: '42', GITHUB_RUN_ATTEMPT: '2', CREXX_QA_SEED_MODE: 'candidate'};
    const run = (tool, argv, options) => {
        assert.equal(tool, process.execPath);
        assert.deepEqual(argv.slice(-2), ['key', kind]);
        assert.equal(options.env.CREXX_QA_PROFILE, profile);
        return key;
    };
    const args = {kind, profile, output, digests: JSON.stringify({[kind]: digest})};
    fs.writeFileSync(event, JSON.stringify({inputs: {lane: 'qa-generations'}}));
    assert.throws(() => seed.candidate(args, {env, run}), /dedicated develop/);
    fs.writeFileSync(event, JSON.stringify({inputs: {lane: 'qa-bootstrap'}}));
    seed.candidate(args, {env, run});
    assert.deepEqual(JSON.parse(fs.readFileSync(output)), artifact);
    assert(!fs.existsSync(file));
});

test('reject ambiguous, malformed or incompatible pin policy', t => {
    const {file, artifact, opts} = setup(t);
    for (const bad of ['{"schema":1,"profiles":{},"profiles":{}}', '{"schema":true,"profiles":{}}',
        '{"schema":1,"profiles":{"unknown":{}}}', ...[{digest: 'latest'}, {compatibility: key}].map(change =>
            JSON.stringify({schema: 1, profiles: {[profile]: {[kind]: {...artifact.record, ...change}}}}))]) {
        fs.writeFileSync(file, bad);
        assert.throws(() => seed.pinFor(profile, kind, opts));
    }
});

test('production compatibility covers the ISA without research sources', t => {
    const {root} = setup(t);
    const source = path.resolve(__dirname, '../..');
    const catalogue = 'cmake/CrexxRxasCatalog.cmake';
    const names = [...fs.readFileSync(path.join(source, catalogue), 'utf8').matchAll(/CMAKE_SOURCE_DIR\}\/([^"]+)"/g)].map(m => m[1]);
    for (const name of [...names, catalogue, 'binutils/include/rxbin.h', 'binutils/include/rxcontract.h',
            'binutils/include/rxsignature.h', 'interpreter/rxvmparse_bindings.h', 'interpreter/rxvminvoke.h',
            'interpreter/rxvmparse_cursor.c', 'interpreter/rxvminvoke.c']) {
        fs.mkdirSync(path.dirname(path.join(root, name)), {recursive: true});
        fs.copyFileSync(path.join(source, name), path.join(root, name));
    }
    assert.equal(seed.compatibility(profile, kind, root), seed.compatibility(profile, kind));
    for (const name of ['binutils/include/rxops.h', 'interpreter/rxvminvoke.c']) {
        fs.appendFileSync(path.join(root, name), 'changed');
        assert.notEqual(seed.compatibility(profile, kind, root), seed.compatibility(profile, kind));
        fs.copyFileSync(path.join(source, name), path.join(root, name));
    }
    assert.throws(() => seed.compatibility(profile, 'compiler-g0', root));
});

test('export and stage only two host tools and reject missing or changed reviewed inputs', t => {
    const {root, opts, args} = setup(t);
    const installed = path.join(root, 'installed');
    const packages = path.join(root, 'packages');
    const output = path.join(root, 'import');
    const header = ['FORMAT=1', 'RXBIN=008'];
    const lines = [...header];
    fs.mkdirSync(path.join(installed, 'bin'), {recursive: true});
    for (const name of ['rxc-boot', 'rxas-boot', 'rxc']) {
        const rel = 'bin/' + name;
        fs.writeFileSync(path.join(installed, rel), name);
        lines.push('SHA256=' + hash(name) + '  ' + rel);
    }
    fs.writeFileSync(path.join(installed, 'bootstrap.manifest'), lines.join('\n') + '\n');
    fs.writeFileSync(path.join(root, 'parser-revision'), commit);
    const run = (tool, argv) => {
        assert.equal(tool, process.execPath);
        assert.deepEqual(argv.slice(1, 3), ['pack', kind]);
        fs.cpSync(argv.at(-1), path.join(packages, kind), {recursive: true});
    };
    seed.exportPair({profile, kind, output: root, installed}, {...opts, run});
    seed.promote(args, opts);
    for (const digests of [{}, {[kind]: key}])
        assert.throws(() => seed.stage({profile, kind, packages, output, digests}, opts), /not restored/);
    const stage = () => seed.stage({profile, kind, packages, output, digests: {[kind]: digest}}, opts);
    const tool = path.join(packages, kind, 'bin/rxc-boot');
    fs.writeFileSync(tool, 'changed');
    assert.throws(stage, /changed seed/);
    assert(!fs.existsSync(path.join(output, kind)));
    fs.writeFileSync(tool, 'rxc-boot');
    stage();
    assert.deepEqual(fs.readdirSync(path.join(output, kind, 'bin')).sort(), ['rxas-boot', 'rxc-boot']);
    assert(!fs.existsSync(path.join(output, 'product')));
});

test('pinned G0 cannot fall back to current source on a cache miss', {skip: !fs.existsSync('/bin/bash')}, t => {
    const {root} = setup(t);
    const scripts = path.join(root, 'scripts');
    fs.mkdirSync(scripts);
    fs.writeFileSync(path.join(scripts, 'qa-seed.cjs'), 'console.log("' + digest + '")');
    fs.writeFileSync(path.join(scripts, 'qa-generations.cjs'), 'process.exitCode=3;');
    fs.writeFileSync(path.join(root, 'cmake'), '#!/bin/sh\ntouch fallback\nexit 7\n', {mode: 0o755});
    for (const [hits, digests] of [['', {}], ['compiler-g0', {'compiler-g0': 'wrong'}], ['compiler-g0', {'compiler-g0': digest}]]) {
        const env = {...process.env, RUNNER_TEMP: root, RUNNER_OS: 'Linux', NODE_EXE: process.execPath,
            HITS: hits, DIGESTS: JSON.stringify(digests), FRESH: 'false', REQUIRE_HITS: 'false',
            GITHUB_STEP_SUMMARY: path.join(root, 'summary'), CREXX_QA_PROFILE: profile, CREXX_QA_SEED_MODE: 'approved',
            PATH: root + path.delimiter + process.env.PATH};
        const result = spawnSync('/bin/bash', [path.resolve(__dirname, '../qa-generations.sh')], {cwd: root, env, encoding: 'utf8'});
        assert.equal(result.status, 1);
        assert.match(result.stdout + result.stderr, /Approved G0/);
        assert(!fs.existsSync(path.join(root, 'fallback')));
    }
});

test('CMake validates the installed executor pair and confines it to stage zero', t => {
    const {root} = setup(t);
    const cmake = path.resolve(__dirname, '../../cmake').split(path.sep).join('/');
    const pair = path.join(root, 'overlay/bootstrap-tools');
    const suffix = process.platform === 'win32' ? '.exe' : '';
    const paths = ['rxc-boot', 'rxas-boot'].map(tool => 'bin/' + tool + suffix);
    const header = ['FORMAT=1', 'HOST_ABI=fixture', 'RXBIN=008', 'JIT=OFF'];
    const records = paths.sort().map(rel => 'SHA256=' + hash(rel) + '  ' + rel);
    fs.mkdirSync(path.join(pair, 'bin'), {recursive:true});
    for (const rel of paths) fs.writeFileSync(path.join(pair, rel), rel, {mode:0o755});
    fs.writeFileSync(path.join(pair, 'bootstrap.manifest'), [...header,...records,''].join('\n'));
    fs.writeFileSync(path.join(root, 'CMakeLists.txt'), `cmake_minimum_required(VERSION 3.24)
project(pair NONE)
set(CMAKE_EXECUTABLE_SUFFIX "${suffix}")
include("${cmake}/CrexxBootstrapManifest.cmake")
include("${cmake}/CrexxToolDependencies.cmake")
function(_crexx_bootstrap_inventory jit)
    set(_bootstrap_header "FORMAT=1" "HOST_ABI=fixture" "RXBIN=008" "JIT=\${jit}" PARENT_SCOPE)
endfunction()
set(CREXX_QA_IMPORT "\${CMAKE_SOURCE_DIR}/overlay")
crexx_import_qa_bootstrap_tools()
add_executable(crexx-host-rxc-boot IMPORTED)
foreach(producer rxc rxas)
    set(CREXX_BOOTSTRAP_PRODUCERS ON)
    crexx_resolve_producer(actual "\${producer}")
    if(NOT actual STREQUAL "crexx-qa-\${producer}-boot")
        message(FATAL_ERROR "wrong stage-0 compiler")
    endif()
    set(CREXX_QA_AUDIT_NATIVE_SOURCES ON)
    crexx_resolve_producer(actual "\${producer}")
    if(NOT actual STREQUAL "\${producer}-boot")
        message(FATAL_ERROR "sanitizer owner masked")
    endif()
    set(CREXX_QA_AUDIT_NATIVE_SOURCES OFF)
    set(CREXX_BOOTSTRAP_PRODUCERS OFF)
    crexx_resolve_producer(actual "\${producer}")
    if(NOT actual STREQUAL producer)
        message(FATAL_ERROR "product compiler masked")
    endif()
endforeach()
`);
    const configure = () => spawnSync('cmake', ['-S', root, '-B', path.join(root,'build'), '-G','Ninja'], {encoding:'utf8'});
    const good = configure();
    assert.equal(good.status,0,good.stdout + good.stderr);
    fs.appendFileSync(path.join(pair,paths[0]),'altered');
    const bad = configure();
    assert.notEqual(bad.status,0);
    assert.match(bad.stderr,/SHA256 mismatch/);
});

// Exercise the actual native package helper with an isolated provider copy.
import assert from 'node:assert/strict'
import {spawnSync} from 'node:child_process'
import fs from 'node:fs'
import os from 'node:os'
import {basename, dirname, join, resolve} from 'node:path'
import {digest} from '../../scripts/release-archive.cjs'

assert.equal(process.argv.length, 4, 'expected package helper and manifest')
const [helper, source] = process.argv.slice(2).map(name => resolve(name))
const root = fs.mkdtempSync(join(os.tmpdir(), 'crexx native package Å '))
try {
    const pkg = join(root, 'package')
    fs.mkdirSync(pkg)
    const original = JSON.parse(fs.readFileSync(source))
    assert(!original.runtime_files.some(e => /clang_rt|^lib(?:a|ub|t)san/.test(e.path)),
        'instrumentation runtime bundled twice')
    for (const {path} of [...original.runtime_files, ...original.link_libraries]) {
        assert.equal(basename(path), path, 'provider files must be siblings')
        fs.copyFileSync(join(dirname(source), path), join(pkg, path))
    }
    const manifest = join(pkg, basename(source))
    const consumer = join(root, 'consumer space Ω', 'program')
    function invoke(data, success, fingerprint = false) {
        fs.writeFileSync(manifest, JSON.stringify(data))
        const args = fingerprint ? ['--fingerprint', manifest] : [manifest, consumer, 'GNU']
        const result = spawnSync(helper, args, {encoding: 'utf8'})
        if (result.error) throw result.error
        assert.equal(result.signal, null)
        assert.equal(result.status === 0, success, result.stdout + result.stderr)
        if (fingerprint && success) assert.equal(result.stdout.trim(), digest(manifest))
        return result.stdout.trim()
    }

    const first = invoke(original, true, true)
    assert(!fs.existsSync(dirname(consumer)), 'fingerprint mutated destination')
    assert.notEqual(invoke({...original, engine: original.engine + '-changed'}, true, true), first)
    const dependency = join(pkg, original.runtime_files[0].path)
    fs.writeFileSync(dependency, 'modified dependency with stale manifest')
    invoke(original, false, true)
    fs.copyFileSync(join(dirname(source), original.runtime_files[0].path), dependency)

    for (const changes of [{version: 999}, {platform: 'OtherOS'}, {arch: 'wrong'},
                            {command: 'must never execute'}]) invoke({...original, ...changes}, false)
    for (const changes of [{path: '../escape'}, {sha256: '0'.repeat(64)}]) {
        const bad = structuredClone(original)
        Object.assign(bad.runtime_files[0], changes)
        invoke(bad, false)
    }
    assert(!fs.existsSync(dirname(consumer)), 'negative controls mutated destination')
    invoke(original, true)
    invoke(original, true) // Idempotent replay.
    for (const entry of original.runtime_files)
        assert.equal(digest(join(dirname(consumer), entry.path)), entry.sha256)
    const collided = join(dirname(consumer), original.runtime_files[0].path)
    fs.writeFileSync(collided, 'application-owned change')
    invoke(original, false)
    assert.equal(fs.readFileSync(collided, 'utf8'), 'application-owned change')
    console.log('PASS: native manifest identity/hash/traversal/collision/Unicode controls')
} finally {
    fs.rmSync(root, {recursive: true})
}

'use strict'
// Shared validation for the optional plugin and its installers.
const assert = require('node:assert/strict')
const fs = require('node:fs')
const path = require('node:path')
const os = require('node:os')
const { parseArgs } = require('node:util')
const { execFileSync } = require('node:child_process')
const { digest, files } = require('./release-archive.cjs')

function args(required, optional = [], switches = []) {
    const options = {}
    for (const key of [...required, ...optional]) options[key] = { type: 'string' }
    for (const key of switches) options[key] = { type: 'boolean' }
    const { values } = parseArgs({options})
    for (const key of required) assert(values[key], 'Missing --' + key)
    return values
}
function run(command, argv, options = {}) {
    return execFileSync(command, argv, { stdio: 'inherit', ...options })
}
function temporary(prefix, action) {
    const root = fs.mkdtempSync(path.join(os.tmpdir(), prefix))
    try { return action(root) } finally { fs.rmSync(root, { recursive: true }) }
}
const json = file => JSON.parse(fs.readFileSync(file, 'utf8'))
const write = (file, data) => fs.writeFileSync(file, JSON.stringify(data, null, 2) + '\n')
const lines = file => fs.readFileSync(file, 'utf8').split(/\r?\n/).filter(Boolean)
function copy(from, to) {
    fs.mkdirSync(path.dirname(to), { recursive: true })
    fs.copyFileSync(from, to)
}
function local(name) {
    assert(name && !/[\r\n\t\\:*?"<>|]/.test(name) &&
        name.split('/').every(part => part && !/[. ]$/.test(part)), 'Unsafe package path: ' + name)
    return name
}
function checkedFile(root, name, expected) {
    const file = path.join(root, local(name))
    assert(fs.existsSync(file) && fs.realpathSync(file).startsWith(fs.realpathSync(root) + path.sep)
        && digest(file) === expected, 'Package file changed or escapes payload: ' + name)
}
function verifyManifest(root, file) {
    const value = json(path.join(root, file))
    const names = new Set()
    for (const [name, expected] of Object.entries(value.files)) {
        assert(!names.has(name.toLowerCase()) && /^[a-f0-9]{64}$/.test(expected),
            'Invalid/duplicate manifest entry: ' + name)
        names.add(name.toLowerCase())
        checkedFile(root, name, expected)
    }
    return value
}
function verifyProvider(root, required) {
    const native = json(path.join(root, 'rxllama.native.json'))
    const runtime = json(path.join(root, 'rxllama.runtime.json'))
    for (const item of [...native.link_libraries, ...native.runtime_files]) checkedFile(root, item.path, item.sha256)
    const backends = runtime.backends.map(item => item.backend)
    if (required === 'cpu') assert(backends.every(name => /^cpu(?:-|$)/.test(name)), 'Unexpected GPU backend')
    for (const name of ['cpu', ...required.split(',')])
        assert(backends.some(value => value === name || value.startsWith(name + '-')), 'Missing packaged backend: ' + name)
    return native
}
function refresh(root) {
    const manifests = fs.readdirSync(root).filter(name => name.endsWith('.native.json'))
    assert(manifests.length, 'No provider manifests')
    for (const name of manifests) {
        const manifest = path.join(root, name)
        const native = json(manifest)
        const runtimePath = path.join(root, local(native.provider + '.runtime.json'))
        const runtime = json(runtimePath)
        for (const key of ['version', 'provider', 'platform', 'arch', 'engine'])
            assert(native[key] !== undefined && runtime[key] === native[key], 'Inconsistent provider identity: ' + key)
        const rehash = item => {
            const file = path.join(root, local(item.path))
            assert(fs.existsSync(file) && path.dirname(fs.realpathSync(file)) === fs.realpathSync(root),
                'Missing/nonlocal declared provider file: ' + item.path)
            item.sha256 = digest(file)
        }
        // Check every path before modifying either declaration.
        ;[...native.link_libraries, ...native.runtime_files, ...runtime.backends].forEach(rehash)
        fs.writeFileSync(runtimePath, JSON.stringify(runtime) + '\n')
        native.runtime_files.forEach(rehash)
        fs.writeFileSync(manifest, JSON.stringify(native) + '\n')
        console.log('Refreshed signed provider:', manifest)
    }
}
module.exports = { args, run, temporary, json, write, lines, copy, local, checkedFile, verifyManifest,
    verifyProvider, refresh, digest, files }

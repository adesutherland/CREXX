'use strict'
// Only for maintainer signing. Validate the complete original file set before
// signing, then refresh the same declarations after signature verification.
const fs = require('node:fs')
const assert = require('node:assert/strict')
const { join, sep } = require('node:path')
const { parseArgs } = require('node:util')
const { digest, json, write, local } = require('./llama-package.cjs')

function update(directory, verify = false) {
    const root = fs.realpathSync(directory)
    const pending = []
    for (const name of ['core-package.json', 'llama-package.json', 'manager.json']) {
        const path = join(root, name)
        if (!fs.existsSync(path)) continue
        const data = json(path)
        for (const key of ['files', 'bootstrap_files']) {
            for (const [relative, expected] of Object.entries(data[key] || {})) {
                const target = join(root, local(relative))
                assert(fs.existsSync(target) && fs.statSync(target).isFile() &&
                    fs.realpathSync(target).startsWith(root + sep), 'Missing/nonlocal package file: ' + relative)
                const actual = digest(target)
                if (verify) assert.equal(actual, expected, 'Package file changed: ' + relative)
                data[key][relative] = actual
            }
        }
        pending.push([path, data])
    }
    if (!verify) for (const [path, data] of pending) write(path, data)
}
if (require.main === module) {
    const { values, positionals } = parseArgs({ options: { verify: { type: 'boolean' } }, allowPositionals: true })
    assert.equal(positionals.length, 1, 'Expected package directory')
    update(positionals[0], values.verify)
}
module.exports = { update }

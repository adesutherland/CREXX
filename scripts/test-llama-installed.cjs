'use strict'
const fs = require('node:fs')
const path = require('node:path')
const os = require('node:os')
const assert = require('node:assert/strict')
const { args, json, copy, digest } = require('./llama-package.cjs')
const { runner, bytecode } = require('../tests/native-inference/release_smoke.cjs')
async function installed(prefix, logs) {
    fs.mkdirSync(logs, { recursive: true })
    const source = path.join(__dirname, '../tests/native-inference')
    const info = json(path.join(source, 'fixtures/manifest.json'))
    const fixture = path.join(source, 'fixtures', info.filename)
    assert.equal(digest(fixture), info.sha256)
    const bin = path.resolve(prefix, 'bin')
    const work = fs.mkdtempSync(path.join(os.tmpdir(), 'llama installed consumer '))
    try {
        const program = path.join(work, 'consumer.crexx')
        copy(path.join(source, 'release_provider_smoke.crexx'), program)
        await bytecode(runner(work, logs, []), work, bin, bin, program, 'opt', '', ['rxvm'],
            [fixture, info.sha256], 'PASS: public llama release provider')
    } finally { fs.rmSync(work, { recursive: true }) }
}
if (require.main === module) {
    const options = args(['prefix', 'logs'])
    installed(options.prefix, options.logs).catch(error => { console.error(error); process.exitCode = 1 })
}
module.exports = { installed }

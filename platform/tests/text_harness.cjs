'use strict'
// Host-only clients. Always retain the raw bytes: the fixture can mix native
// and desktop diagnostics in one stream.
const assert = require('node:assert/strict')
const fs = require('node:fs')
const { spawnSync } = require('node:child_process')
const { resolve, join } = require('node:path')
const { parseArgs } = require('node:util')

function argumentsFor(...names) {
    const options = Object.fromEntries(names.map(name => [name, { type: 'string' }]))
    const { values } = parseArgs({ options })
    return Object.fromEntries(names.map(name => {
        assert(values[name], 'Missing --' + name)
        return [name, resolve(values[name])]
    }))
}

function run(argv, expected = 0, options = {}) {
    const result = spawnSync(argv[0], argv.slice(1), { maxBuffer: Infinity, ...options })
    if (result.error) throw result.error
    const detail = JSON.stringify(argv) + ' rc=' + (result.signal || result.status)
    if (options.log) {
        fs.appendFileSync(options.log, detail + '\n')
        if (result.stdout) fs.appendFileSync(options.log, result.stdout)
        fs.appendFileSync(options.log, result.stderr)
    }
    assert(expected === 'error' ? result.status > 0 : result.status === expected,
        detail + '\n' + (result.stdout || '') + result.stderr)
    return result
}

function fixture(...names) {
    const paths = argumentsFor(...names, 'codec', 'work')
    const { work, codec } = paths
    const log = join(work, 'commands.log')
    fs.mkdirSync(work, { recursive: true })
    fs.writeFileSync(log, '')
    let count = 0
    return {
        paths, log, get count() { return count },
        check(argv, expected, options) {
            ++count
            return run(argv, expected, { cwd: work, log, ...options })
        },
        transform(input, direction = 'encode') {
            return run([codec, direction], 0, { input }).stdout
        }
    }
}
module.exports = { argumentsFor, run, fixture }

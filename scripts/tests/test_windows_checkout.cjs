'use strict'
// Reject tracked names that Git for Windows cannot check out.
const test = require('node:test')
const assert = require('node:assert/strict')
const { execFileSync } = require('node:child_process')
const { resolve } = require('node:path')

const device = /^(CON|PRN|AUX|NUL|COM[1-9¹²³]|LPT[1-9¹²³])(?:\.|$)/i
const invalid = path => path.split('/').some(name =>
    device.test(name) || /[. ]$|[<>:"\\|?*\x00-\x1f]/.test(name))
test('Windows device names, extensions and directory components', () => {
    for (const path of ['nul.txt', 'evidence/NUL.txt', 'con/data', 'aux', 'COM1.log', 'Lpt9.bin',
        'COM¹.txt', 'file.', 'file ', 'a:b', 'a\\b', 'a\x07']) assert(invalid(path), path)
})
test('Portable fixture names are accepted', () => {
    for (const path of ['nul-byte.txt', 'input-nul.txt', 'nullable.levell', 'evidence/café.txt', 'com10.txt']) {
        assert(!invalid(path), path)
    }
})
test('All tracked paths are portable to Windows', () => {
    const paths = execFileSync('git', ['ls-files', '-z'], {
        cwd: resolve(__dirname, '../..'), maxBuffer: Infinity, encoding: 'utf8'
    }).split('\0').filter(Boolean)
    assert(paths.length)
    assert.deepEqual(paths.filter(invalid).sort(), [], 'Rename these Windows-incompatible tracked paths')
})

'use strict'
// Overlap both writers and wait for each exit before checking the stored keys.
const fs = require('node:fs')
const assert = require('node:assert/strict')
const { execFile } = require('node:child_process')
const invoke = require('node:util').promisify(execFile)
async function main() {
    for (const key of ['GLOBALV_HOME','GLOBALV_SESSION']) fs.mkdirSync(process.env[key], {recursive:true})
    const exe = process.argv[2]
    await invoke(exe, ['INIT'])
    const completed = await Promise.allSettled([['ALPHA','one'],['BETA','two']].map(args =>
        invoke(exe, ['SELECT','RACE','SETL', ...args])))
    for (const child of completed) if (child.status === 'rejected') throw child.reason
    const {stdout} = await invoke(exe,['SELECT','RACE','LIST'])
    assert(stdout.includes('ALPHA') && stdout.includes('BETA'), 'Concurrent update lost:\n' + stdout)
    console.log('PASS: GLOBALV concurrent writers preserved both updates')
}
main().catch(error => { console.error(error); process.exitCode = 1 })

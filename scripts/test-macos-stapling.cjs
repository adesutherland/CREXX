'use strict'
// Service-free checks of the actual signing service exit-code policy.
const fs = require('node:fs')
const path = require('node:path')
const assert = require('node:assert/strict')
const { spawnSync } = require('node:child_process')
const { temporary, json, write } = require('./llama-package.cjs')
temporary('crexx-stapling-', work => {
    const pkg = path.join(work, 'installer with spaces.pkg'), state = path.join(work, 'state.json')
    const env = { ...process.env, PATH: work + path.delimiter + process.env.PATH, STAPLING_FIXTURE_STATE: state }
    for (const helper of ['xcrun', 'sleep'])
        fs.writeFileSync(path.join(work, helper), [
            '#!/usr/bin/env node',
            "const fs=require('node:fs'), state=process.env.STAPLING_FIXTURE_STATE",
            "const record=JSON.parse(fs.readFileSync(state, 'utf8')), args=process.argv.slice(2)",
            helper === 'sleep' ? 'record.delays.push(args)' :
                "record.commands.push(args); process.exitCode=record[args[1]].shift(); console.log('fixture diagnostic: '+process.exitCode)",
            'fs.writeFileSync(state,JSON.stringify(record))'
        ].join('\n'), { mode: 0o755 })
    const invoke = (...args) => spawnSync('bash', [path.join(__dirname, 'staple-macos-installer.sh'), ...args], { env, encoding: 'utf8' })
    const exhausted = [68, 68, 68, 68], last = [68, 68, 68, 0]
    for (const [staple, validate, expected, delays] of [
        [[0], [0], 0, []], [[68,68,0], [0], 0, [15,30]], [[65], [], 65, []],
        [[68,65], [], 65, [15]], [exhausted, [], 68, [15,30,45]], [[0], [65], 65, []],
        [[0], [68,0], 0, [15]], [[0], last, 0, [15,30,45]], [[0], exhausted, 68, [15,30,45]],
        [[0], [68,65], 65, [15]], [[68,0], [68,0], 0, [15,15]], [last, last, 0, [15,30,45,15,30,45]]
    ]) {
        write(state, { staple, validate, commands: [], delays: [] })
        const result = invoke(pkg), record = json(state)
        assert.equal(result.status, expected, result.stderr)
        assert.deepEqual(record.commands, [...staple.map(() => ['stapler', 'staple', pkg]), ...validate.map(() => ['stapler', 'validate', pkg])])
        assert.deepEqual(record.delays, delays.map(n => [String(n)]))
        assert.equal(result.stdout, [...staple, ...validate].map(n => 'fixture diagnostic: ' + n + '\n').join(''))
    }
    for (const args of [[], [pkg,pkg]]) {
        write(state, { commands: [], delays: [] })
        const result = invoke(...args)
        assert.equal(result.status, 64)
        assert.match(result.stderr, /Usage:/)
        assert.deepEqual(json(state), { commands: [], delays: [] })
    }
    console.log('PASS: 12 staple and validation scenarios, two invalid argument controls')
})

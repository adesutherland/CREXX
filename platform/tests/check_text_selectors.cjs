'use strict'
const assert = require('node:assert/strict')
const { argumentsFor, run } = require('./text_harness.cjs')
const tools = argumentsFor('rxc', 'rxas', 'rxlink', 'rxdas', 'rxbvm')
for (const [name, tool] of Object.entries(tools)) {
    const result = run([tool, '-E', 'UTF8', '-h'])
    assert(result.stdout.includes('-E encoding'), name + ' help omits the text selector')
    run([tool, '-E', 'not-a-page', '-h'], name === 'rxlink' ? 1 : 2)
}
console.log('PASS: five core CLIs accept UTF8 and reject unsupported pages')

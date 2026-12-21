'use strict'
// Exercise VM signal dispatch through the native console boundary on a host.
const fs = require('node:fs')
const assert = require('node:assert/strict')
const { join } = require('node:path')
const test = require('./text_harness.cjs').fixture('assembler', 'vm')
const { assembler, vm, work } = test.paths

function image(label, operation, caught = false) {
    const stem = join(work, label)
    const code = '.globals=0\nmain() .locals=8\n' +
        (caught ? '    sigbr caught,"UNICODE_ERROR"\n' : '') + operation +
        (caught ? '    ret 91\ncaught:\n    say "caught"\n' : '') + '    ret 0\n'
    fs.writeFileSync(stem + '.rxas', code)
    test.check([assembler, '-o', stem, stem + '.rxas'])
    return stem + '.rxbin'
}

function output(instruction, value) {
    return '    load r1,"stdout"\n    load r2,"w"\n    fopen r3,r1,r2\n' +
        '    load r4,' + value + '\n    ' + instruction + ' r3,r4\n'
}
for (const [name, operation] of Object.entries({
    say: '    say "€"\n', sayx: '    sayx "€"\n',
    fwrite: output('fwrite', '"€"'), fwritecdpt: output('fwritecdpt', '8364')
})) {
    const failure = test.check([vm, image(name, operation)], 9)
    assert(failure.stderr.includes('SIGNAL UNICODE_ERROR'), failure.stderr.toString())
    const caught = test.check([vm, image(name + '-caught', operation, true)])
    assert.deepEqual(test.transform(caught.stdout, 'decode'), Buffer.from('caught\n'))
}
const valid = test.check([vm, image('valid', '    say "Aé"\n' +
    output('fwrite', '"Aé"') + output('fwritecdpt', '233'))])
assert.equal(valid.stderr.length, 0)
assert.deepEqual(valid.stdout, Buffer.from([0xc1, 0x51, 0x0a, 0xc1, 0x51, 0x51]))
const custom = test.check([vm, image('custom', '    say "€"\n')], 0,
    { env: { ...process.env, CREXX_TEST_CUSTOM_SAY: '1' } })
assert.deepEqual(custom.stdout, Buffer.from('€\n'))

// A real read-only descriptor exercises both synchronous and deferred errors.
const sink = join(work, 'readonly-output')
fs.writeFileSync(sink, '')
function ioFailure(binary, unbuffered) {
    const fd = fs.openSync(sink, 'r')
    try {
        const env = { ...process.env }
        delete env.CREXX_TEST_CONSOLE_UNBUFFERED
        if (unbuffered) env.CREXX_TEST_CONSOLE_UNBUFFERED = '1'
        const result = test.check([vm, binary], 15, { env, stdio: ['ignore', fd, 'pipe'] })
        assert(result.stderr.includes('SIGNAL NOTREADY'), result.stderr.toString())
    } finally {
        fs.closeSync(fd)
    }
}
for (const [name, operation] of Object.entries({
    say: '    say "A"\n', fwrite: output('fwrite', '"A"'), fwritecdpt: output('fwritecdpt', '65')
})) ioFailure(image(name + '-io-error', operation), true)
ioFailure(join(work, 'say-io-error.rxbin'), false)
console.log('PASS:', test.count, 'assemble/real-VM checks; terminal/caught console signals, native accents, custom SAY and I/O errors')

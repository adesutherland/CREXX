'use strict'
// Raw IBM1047 libc simulation. This proves the host interface only.
const assert = require('node:assert/strict')
const fs = require('node:fs')
const { join } = require('node:path')
const test = require('./text_harness.cjs').fixture('rxc', 'rxas', 'mock-rxc', 'mock-rxas', 'link', 'vm')
const { work, rxc, rxas, 'mock-rxc': mockRxc, 'mock-rxas': mockRxas, link, vm } = test.paths
const src = join(work, 'source')
fs.mkdirSync(src, { recursive: true })
const opens = join(work, 'opens.log')
fs.writeFileSync(opens, '')

function run(argv, { cwd = src, failure, match, skip = 0, expected = 0 } = {}) {
    const env = { ...process.env, CREXX_TEST_TEXT_LOG: opens, CREXX_TEST_TEXT_SKIP: String(skip) }
    delete env.CREXX_TEST_TEXT_FAILURE
    delete env.CREXX_TEST_TEXT_MATCH
    if (failure) env.CREXX_TEST_TEXT_FAILURE = failure
    if (match) env.CREXX_TEST_TEXT_MATCH = match
    fs.appendFileSync(test.log, JSON.stringify({ failure, match, skip }) + '\n')
    const { stdout, stderr } = test.check(argv, expected, { cwd, env })
    // Entry points use native stdio. Reused desktop libraries can emit host bytes.
    if ([mockRxc, mockRxas].includes(argv[0])) {
        const view = Buffer.from('\n[native diagnostic view]\n')
        const output = Buffer.concat([stdout, view, test.transform(stdout, 'decode'),
            stderr, view, test.transform(stderr, 'decode')])
        fs.appendFileSync(test.log, output)
        return output
    }
    return Buffer.concat([stdout, stderr])
}
function writeSources(encoded) {
    const sources = {
        'main.crexx': 'options levelb\nimport cms_text_provider\nsay greeting()\nreturn 0\n',
        'provider.crexx': 'options levelb\nnamespace cms_text_provider expose greeting\n/* ' +
            'a long comment; [] ^ '.repeat(200) + " */\ngreeting: procedure = .string\nreturn 'café ^ []'\n"
    }
    for (const [name, body] of Object.entries(sources)) {
        fs.writeFileSync(join(src, name), encoded ? test.transform(Buffer.from(body)) : body)
    }
}
for (const mode of [[], ['-n']]) {
    let original
    for (const [label, compiler, assembler, encoding] of [
        ['default', rxc, rxas, []],
        ['utf8', rxc, rxas, ['-E', 'UTF8']],
        ['adapter-utf8', mockRxc, mockRxas, ['-E', 'UTF8']],
        ['converted', mockRxc, mockRxas, ['-E', 'IBM1047']]
    ]) {
        const cwd = join(work, (mode.length ? 'noopt-' : 'opt-') + label)
        fs.mkdirSync(cwd, { recursive: true })
        for (const name of ['program', 'provider', 'linked']) {
            const file = join(cwd, name + '.rxbin')
            if (fs.existsSync(file)) fs.unlinkSync(file)
        }
        const read = name => fs.readFileSync(join(cwd, name))
        const flags = [...mode, ...encoding]
        writeSources(label === 'converted')
        run([compiler, '--no-exe-import', '-x', ...flags, '-i', src, '-o', 'program', join(src, 'main.crexx')], { cwd })
        const assembly = read('program.rxas')
        run([assembler, ...flags, '-o', 'program', 'program.rxas'], { cwd })
        const binary = read('program.rxbin')
        run([compiler, '--no-exe-import', '-x', ...flags, '-o', 'provider', join(src, 'provider.crexx')], { cwd })
        run([assembler, ...flags, '-o', 'provider', 'provider.rxas'], { cwd })
        run([link, '-o', 'linked', 'program.rxbin', 'provider.rxbin'], { cwd })
        const output = run([vm, 'linked.rxbin'], { cwd })
        assert(output.includes('café ^ []'), output.toString())
        const products = [label === 'converted' ? test.transform(assembly, 'decode') : assembly,
            binary, read('provider.rxbin'), read('linked.rxbin'), output]
        if (original) assert.deepEqual(products, original, 'encoding changed compilation products: ' + label)
        else original = products
    }
}
writeSources(true)
const stem = join(work, 'failure')
for (const tool of [rxc, mockRxc, rxas, mockRxas]) {
    for (const options of [[], ['unknown']]) run([tool, '-E', ...options], { expected: 2 })
}
for (const tool of [rxc, rxas]) run([tool, '-E', 'IBM1047'], { expected: 2 })
const compile = [mockRxc, '--no-exe-import', '-x']
const target = ['-o', stem, join(src, 'main.crexx')]
for (const failure of ['read', 'close-read']) {
    const expected = 'error'
    for (const match of ['main.crexx', 'provider.crexx']) {
        assert(run([...compile, ...target], { failure, match, expected }).includes('read input'))
    }
    // First open reads a header, second open imports procedures.
    const diagnostic = run([...compile, ...target], { failure, match: 'provider.crexx', skip: 1, expected })
    assert(diagnostic.includes("Importing Procedures - Can't read input"), diagnostic.toString())
    assert(run([mockRxas, '-o', stem, join(work, 'opt-converted/program.rxas')],
        { failure, match: 'program.rxas', expected }).includes('read input'))
}
for (const failure of ['write', 'close-write', 'convert-write']) {
    const diagnostic = run([...compile, '-d2', ...target], { failure, match: 'failure.rxas', expected: 2 })
    assert(diagnostic.includes('complete assembly output'), diagnostic.toString())
    assert(!diagnostic.includes('Compiler Exiting - Success'), diagnostic.toString())
}
assert(!fs.readFileSync(opens).includes('.rxbin'), 'binary file reached text adapter')
console.log('PASS:', test.count, 'text/import/assembly/execution and failure checks; opt/noopt products identical')

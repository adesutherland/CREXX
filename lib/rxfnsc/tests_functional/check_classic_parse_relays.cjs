'use strict'
// Test all nine unchanged production handlers with real bound provenance,
// a constructed and closed cursor, and caller skip. Only the events are synthetic.
const assert = require('node:assert/strict')
const fs = require('node:fs')
const { join, resolve } = require('node:path')
const { tmpdir } = require('node:os')
const { spawnSync } = require('node:child_process')
const { parseArgs } = require('node:util')
const names = ['CLASSIC_SYNTAX', 'DIVISION_BY_ZERO', 'CONVERSION_ERROR',
    'INVALID_ARGUMENTS', 'OBJECT_NOT_INITIALIZED', 'REFERENCE_INVALID',
    'UNICODE_ERROR', 'OUT_OF_RANGE', 'FAILURE']
const { values: args } = parseArgs({ options: {
    'source-root': { type: 'string' }, 'bin-dir': { type: 'string' },
    mode: { type: 'string' }, vm: { type: 'string', multiple: true }
} })
const vms = args.vm || ['rxbvm', 'rxtvm']
assert(['opt', 'noopt'].includes(args.mode) && vms.every(vm => ['rxbvm', 'rxtvm'].includes(vm)))
const root = resolve(args['source-root']), bin = resolve(args['bin-dir'])
const read = name => fs.readFileSync(join(root, 'lib/rxfnsc', name), 'utf8').replaceAll('\r\n', '\n')
function instrument(source) {
    const start = source.indexOf('  on signal classic_syntax as problem')
    const end = source.indexOf('  end\n  call worker.close()')
    assert(start !== -1 && end > start)
    const handlers = source.slice(start, end)
    function replace(old, replacement) {
        assert.equal(source.split(old).length, 2, 'instrumentation seam changed: ' + old)
        source = source.replace(old, () => replacement)
    }
    replace('namespace rexxclassicparse expose execute', 'namespace rexxclassicparseinjected expose execute')
    replace('  _packet = .binary', '  _test_pool = reference .rexxpool..RexxVariablePool\n  _packet = .binary')
    replace('    bundle = dereference context\n    config_ref = bundle.config()',
        '    bundle = dereference context\n    _test_pool = bundle.pool()\n    config_ref = bundle.config()')
    replace('      call _cursor.close()\n      _live = 0',
        `      call _cursor.close()
      test_pool = dereference _test_pool
      test_count = test_pool.symbolValue('_TEST_CLOSED').asString(1) as .int
      test_count = test_count + 1
      call test_pool.setString('_TEST_CLOSED',test_count as .string)
      _live = 0`)
    replace('      field_start = scan; field_length = text_length - scan',
        `      test_pool = dereference _test_pool
      if target = first + 1 & test_pool.symbolValue('_TEST_PHASE').asString(1) = 'SCAN' then call testRaise()
      field_start = scan; field_length = text_length - scan`)
    replace('        call current_pool.setSymbolValue(_target_name[target],value)',
        `        call current_pool.setSymbolValue(_target_name[target],value)
        if target = first & current_pool.symbolValue('_TEST_PHASE').asString(1) = 'STORE' then call testRaise()`)
    source += `
  -- TEST ONLY: real bound events injected at asserted ownership checkpoints.
  testRaise: method = .void
    pool = dereference _test_pool
    name = pool.symbolValue('_TEST_NAME').asString(1)
    message = 'RXC-LC-26.4: injected ' || name
    select
`
    for (const name of names) source += `      when name = '${name}' then do
        do
          assembler signal "${name}",message
        on signal ${name.toLowerCase()} as original
          call pool.setString('_TEST_RAW_MODULE',original.module() as .string)
          call pool.setString('_TEST_RAW_ADDRESS',original.address() as .string)
          assembler sigraiseat "${name}",message,original
          return
        end
      end
`
    assert(source.includes(handlers), 'production relay handlers were changed by instrumentation')
    return source + '      otherwise nop\n    end\n    return\n'
}
function consumer(builder) {
    const installs = names.map(name => `  assembler sigtrap caught(),"${name}"`).join('\n')
    return `/* TEST ONLY: synthetic errors, unchanged production relay handlers. */
options levelb comments_dash numeric_classic
import rxfnsb
import rexxclassicparseinjected
import rexxclassiccontext
import rexxclassicconfig
import rexxclassicbifs
import rexxactivation
import rexxpool
import rexxvalue

main: procedure = .int expose checks failures handled expected phase active_context
  checks = 0; failures = 0; handled = 0
  activation = .rexxactivation..RexxActivationArguments()
  pool = .rexxpool..RexxVariablePool(1)
  config = .rexxclassicconfig..RexxClassicConfig('UTF8')
  context = .rexxclassiccontext..RexxClassicContext(reference activation,reference pool,reference config)
  active_context = reference context
${installs}
  index = .int; stage = .int; expected = .string; phase = .string; p = .Program
  do stage = 1 to 2
    phase = word('STORE SCAN',stage)
    do index = 1 to 9
      expected = word('${names.join(' ')}',index)
      call pool.setString('_TEST_NAME',expected); call pool.setString('_TEST_PHASE',phase)
      call pool.setString('_TEST_CLOSED','0')
      call pool.setString('EARLY','untouched'); call pool.setString('LATER','untouched')
      p = .Program(); call p.section('EARLY LATER')
      before = handled
      call rexxclassicparseinjected..execute(reference context,.RexxValue('one two'),p.make(0))
      call check(handled = before + 1,'one skipped relay then immediate caller return')
      call check(pool.symbolValue('_TEST_CLOSED').asString(1) == '1','constructed cursor closed before return')
      call check(pool.symbolValue('EARLY').asString(1) == 'one','earlier acknowledged write survives')
      call check(pool.symbolValue('LATER').asString(1) == 'untouched','skip does not resume later write')
      call check(pool.symbolValue('RC').asString(1) == '26' & pool.symbolValue('.MN').asString(1) == '26.4','existing recorder preserves RC and message number')
    end
  end
  call pool.setString('_TEST_PHASE',''); call pool.setString('_TEST_CLOSED','0')
  p = .Program(); call p.section('RECOVERED')
  call rexxclassicparseinjected..execute(reference context,.RexxValue('recovered'),p.make(0))
  call check(pool.symbolValue('RECOVERED').asString(1) == 'recovered' & pool.symbolValue('_TEST_CLOSED').asString(1) == '1','normal execution recovers and closes')
  say 'CLASSIC_PARSE_RELAYS|checks=' || checks || '|failures=' || failures
  return failures

caught: procedure = .string expose checks failures handled expected phase active_context
  arg raw = .runtime_signal_raw
  condition = .runtime_signal(''); call condition.set_raw(raw)
  bundle = dereference active_context; pool = dereference bundle.pool()
  handled = handled + 1
  call check(condition.name() == expected,'named identity')
  target = 1
  if phase = 'SCAN' then target = 2
  suffix = ' [PARSE direct-parse.rexx:17:' || target || ' template=1 item=1 action=target#' || target || ']'
  call check(condition.message() == 'RXC-LC-26.4: injected ' || expected || suffix,'exact original prefix and current target suffix')
  call check(condition.module() as .string == pool.symbolValue('_TEST_RAW_MODULE').asString(1) &,
    condition.address() as .string == pool.symbolValue('_TEST_RAW_ADDRESS').asString(1),'original module and address')
  call check(pos('rexxclassicparseinjected.crexx',condition.file()) > 0,'raw injection source retained')
  call rexxclassic_signal_record(bundle.pool(),bundle.activation(),condition)
  return '__rxsignal_skip'

check: procedure = .void expose checks failures
  arg passed = .int, label = .string
  checks = checks + 1
  if passed then return
  failures = failures + 1; say 'FAIL|' || label
  return

${builder}`
}
function run(tool, ...argv) {
    const executable = join(bin, tool + (process.platform === 'win32' ? '.exe' : ''))
    const result = spawnSync(executable, argv, { cwd: root, maxBuffer: Infinity, encoding: 'utf8' })
    if (result.error) throw result.error
    process.stdout.write(result.stdout)
    process.stderr.write(result.stderr)
    assert.equal(result.status, 0, tool + ' ' + (result.signal || result.status))
    return result.stdout
}
const fixture = read('tests_functional/testRexxClassicParse.crexx').split('\nProgram: class\n')
assert.equal(fixture.length, 2, 'independent packet fixture builder changed')
const started = performance.now()
const work = fs.mkdtempSync(join(tmpdir(), 'crexx-parse-relays-'))
try {
    const injected = join(work, 'rexxclassicparseinjected')
    const client = join(work, 'relayconsumer')
    fs.writeFileSync(injected + '.crexx', instrument(read('RexxClassicParse.crexx')))
    fs.writeFileSync(client + '.crexx', consumer('Program: class\n' + fixture[1]))
    const options = args.mode === 'noopt' ? ['-n'] : []
    for (const path of [injected, client]) {
        run('rxc', '--no-exe-import', ...options, '-i', work, '-i', bin, '-o', path, path + '.crexx')
        run('rxas', ...options, '-o', path, path)
    }
    const image = join(work, 'relay-linked')
    run('rxlink', '-o', image, client, injected, ...['library', 'classlib', 'rxfnsc', 'rxunicode-core'].map(name => join(bin, name)))
    for (const vm of vms) {
        console.log(`CLASSIC_PARSE_RELAYS|mode=${args.mode}|vm=${vm}`)
        // Nine errors in each phase, nine observations per error, then recovery.
        assert.match(run(vm, '--no-autoload', image), /^CLASSIC_PARSE_RELAYS\|checks=163\|failures=0\r?$/m)
    }
} finally {
    fs.rmSync(work, { recursive: true })
}
console.log(`CLASSIC_PARSE_RELAYS|mode=${args.mode}|seconds=${((performance.now() - started) / 1000).toFixed(2)}`)

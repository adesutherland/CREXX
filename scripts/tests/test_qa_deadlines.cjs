// Check the declarations as well as CTest's effective properties. A wrapper
// can stop its own child before CTest ever sees a result.
const {test} = require('node:test')
const assert = require('node:assert/strict')
const fs = require('node:fs')
const path = require('node:path')
const {execFileSync, spawn} = require('node:child_process')
const repo = path.resolve(__dirname, '../..')
// TIMEOUT 0 disables CTest's deadline. On a process or lock it can instead
// mean an immediate failure. Omit the option for these commands.
const cmake = /\b(?:TIMEOUT_AFTER_MATCH|CTEST_TEST_TIMEOUT)\b|\bTIMEOUT\s+(?!0(?:\s|\)|$))\S|\b(?:execute_process|file)\s*\([^)]*\bTIMEOUT\s+0\b/i
// These independent research experiments measure a bounded observation.
// Allow only the named observations, never arbitrary limits in these files.
const observations = new Map([
  ['langtools/rxas/tests/check-fast-scaling.cmake', ['30']],
  ['tools/opt_verify/run-cli.cmake', ['"${LIMIT_SECONDS}"']],
  ['tools/opt_verify/run-scale.cmake', ['2', '12.5', '1']],
  ['tools/opt_verify/run_smt_components.cmake', ['14']]
].map(([file, limits]) => ['research/level-l/toolchain/' + file, limits]))
function ordinaryCommands(file, text) {
  const remaining = [...(observations.get(file) || [])]
  return text.replace(/^\s*#.*$/gm, '').replace(/\bTIMEOUT\s+([^\s)]+)/g, (match, value) => {
    const i = remaining.indexOf(value)
    if (i < 0) return match
    remaining.splice(i, 1)
    return ''
  })
}
const command = /(?:^\s*timeout-minutes\s*:|\btimeout\s+\d|--(?:timeout|max-time|stop-time)(?:[ =]|$)|-TimeoutSec\b|::Timeout=|\.AddSeconds\(|--capture-(?:engine|command)-after)/im
const processLimit = /\b(?:alarm|setitimer|pthread_cond_timedwait|sem_timedwait)\s*\(|\bWaitFor(?:SingleObject\s*\([^,]+,|MultipleObjects\s*\((?:[^,]+,){3})(?!\s*(?:INFINITE|0)\b)\s*\S|\bpoll\s*\([^,]+,[^,]+,\s*[1-9]/
const supervised = new Set([
  'platform/platform_terminal_harness.c', 'tests/rxpa/check_contract_image.c',
  'interpreter/tests/test_rxvml_spans.c', 'interpreter/tests/test_rxspawn_inheritance.c',
  'interpreter/tests/test_persistent_worker_executor.c'
])
const timedScope = /\.taskscope\.(?:collectall|failfast)\([^,\n]+,\s*[1-9]\d*\s*\)/gi
// None of these cases submits work. The compiler rejects reusing a scope
// and the runtime checks empty and closed pools.
const negativeCases = new Map([
  ['compiler/tests/rexx_src/gate_f_scope_reused.crexx', ['.taskscope.failfast(pool, 5000)']],
  ['lib/classlib/tests_functional/testConcurrency.crexx',
    ['.taskscope.collectall(pool, 100)', '.taskscope.collectall(abandoned_pool, 100)']]
])
test('QA has no elapsed cutoff in registration, workflow or supervisor', () => {
  const files = execFileSync('git', ['ls-files', '-z'], {cwd: repo, encoding: 'utf8', maxBuffer: 16 << 20}).split('\0')
  let registrations = 0
  for (const f of files) {
    const source = () => fs.readFileSync(path.join(repo, f), 'utf8')
    if (f.startsWith('third_party/')) continue
    if (/(?:^|\/)CMakeLists\.txt$|\.cmake(?:\.in)?$/.test(f)) {
      registrations++
      assert.doesNotMatch(ordinaryCommands(f, source()), cmake, f)
    } else if (/^(\.github\/.*\.(yml|yaml|ps1|sh)|scripts\/[^/]+\.(ps1|sh)|tools\/.*\.sh)$/.test(f)) {
      assert.doesNotMatch(source().replace(/^\s*#.*$/gm,''), command, f)
    } else if (f === 'tools/build-system/audit/minikube-builder-pod.yaml') {
      assert.doesNotMatch(source(), /activeDeadlineSeconds\s*:/, f)
    } else if (supervised.has(f)) {
      assert.doesNotMatch(source(), processLimit, f)
    } else if (/\.crexx$/i.test(f) && /(?:^|\/)(?:test|[^/]*fixture|gate_|[^/]*smoke)/i.test(f)) {
      const allowed = [...(negativeCases.get(f) || [])]
      for (const call of source().match(timedScope) || []) {
        const index = allowed.indexOf(call)
        assert.ok(index >= 0, f + ' limits ordinary task completion in ' + call)
        allowed.splice(index, 1)
      }
    } else if (/^(?:web\/ui|examples\/ui\/rag-query)\/test-.*\.mjs$/.test(f) ||
               f === 'packages/rexx-diagram/tests/check_exports_browser.cjs') {
      assert.doesNotMatch(source(), /\btimeout:\s*[1-9]|setDefaultTimeout\([1-9]|setTimeout\(\(\)\s*=>\s*reject\b/, f)
    }
  }
  assert.ok(registrations > 0)
  for (const f of supervised) assert.ok(files.includes(f), f)
  for (const example of ['TIMEOUT 10)', 'TIMEOUT \${limit}', 'TIMEOUT_AFTER_MATCH 20 slow',
    'execute_process(COMMAND tool TIMEOUT 0)', 'file(LOCK file TIMEOUT 0)'])
    assert.match(example, cmake)
  assert.match(ordinaryCommands(observations.keys().next().value, 'TIMEOUT 30) TIMEOUT 30)'), cmake)
  for (const example of ['timeout-minutes: 20', 'ctest --timeout 10', 'timeout 20 helper'])
    assert.match(example, command)
  for (const example of ['alarm(20)', 'WaitForSingleObject(child, 20000)',
    'WaitForMultipleObjects(2, events, FALSE, 30000)', 'poll(pfds, 2, 20000)'])
    assert.match(example, processLimit)
})

test('UI helper observes buffered frames, early EOF, malformed output and late failure', async () => {
  const {observeOwner} = await import('../../web/ui/test-frames.mjs')
  const run = code => observeOwner(spawn(process.execPath, ['-e', code]))
  const good = run('console.log(41); console.log(42)')
  assert.equal(await good.next(), 41)
  assert.equal(await good.next(), 42)
  await good.checkExit()
  const early = run('process.exit(0)')
  await assert.rejects(early.next(), /closed before/)
  await early.checkExit()
  const malformed = run('console.log("bad")')
  await assert.rejects(malformed.next(), SyntaxError)
  await malformed.checkExit()
  const late = run('console.log(true); process.exitCode = 7')
  assert.equal(await late.next(), true)
  await assert.rejects(late.checkExit(), /exited with 7/)
  const fragment = run('process.stdout.write(JSON.stringify({type: "closed"}))')
  await assert.rejects(fragment.next(), /Unterminated/)
  await fragment.checkExit()
  for (const output of ['console.log("bad")', 'process.stdout.write("42\\n".repeat(250000))']) {
    const noisy = run('console.log(true); ' + output)
    assert.equal(await noisy.next(), true)
    await assert.rejects(noisy.checkExit(), /Unexpected output/)
  }
})

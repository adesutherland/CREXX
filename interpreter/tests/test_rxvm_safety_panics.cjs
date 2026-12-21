'use strict'
// ISA-SAFETY-PROVE-01. Exercise bounds, handler isolation and overflow on
// every selected engine. A signal from the host cannot prove a VM panic.
const assert = require('node:assert/strict')
const fs = require('node:fs')
const { join, resolve, dirname, basename } = require('node:path')
const { spawnSync } = require('node:child_process')
const os = require('node:os')
const cases = ['bgetu8_oob','bsetu16_oob','pgeti_oob','bfill_oob','attrgeti_oob','attrsetf_oob',
    'attrlink_oob','setattrs_neg','minattrs_neg','ishl_oob','ishr_neg','linkarg_oob','hexchar_oob','linkparent_sigtrap']
const [rxas, vm, backend, forge] = process.argv.slice(2).map(arg => resolve(arg))
if (!vm) {
    console.error('usage: node test_rxvm_safety_panics.cjs RXAS VM [BACKEND [FORGE]]')
    process.exit(2)
}
const ext = process.platform === 'win32' ? '.exe' : ''
const rxforge = forge || join(dirname(vm), 'rxforge' + ext)
const base = Object.fromEntries(Object.entries(process.env).filter(([key]) => !key.startsWith('CREXX_RXVM_JIT')))
const work = fs.mkdtempSync(join(os.tmpdir(),'rxvm_step07_panics_'))
function run(argv, env = base, failure = false) {
    const {status, error, stdout, stderr} = spawnSync(argv[0], argv.slice(1), {env, cwd: work, encoding: 'utf8'})
    if (error) throw error
    const detail = argv.join(' ') + ' exited ' + status + '\n' + stdout + '\n' + stderr
    assert(status !== null && (failure ? status !== 0 : status === 0), detail)
    assert(!/ERROR: (Address|Leak)Sanitizer/.test(detail), detail)
    return {stdout,stderr,detail}
}
try {
    const stem = join(work,'safety_panics')
    run([rxas,'-o',stem,join(__dirname,'rxas/safety_panics.rxas')])
    const runners = [[[vm,'--no-jit','--no-autoload',stem,'-a'],base]]
    if (backend) {
        assert(fs.statSync(backend).isFile())
        runners.push([[vm,'--jit','--no-autoload',stem,'-a'],
            {...base, CREXX_RXVM_JIT_BACKEND: backend, CREXX_RXVM_JIT_HOT_THRESHOLD:'1'}])
        if (forge || fs.existsSync(rxforge)) {
            const exe = join(work, 'safety_panics_forged' + ext)
            run([rxforge,'-o',exe,stem + '.rxbin'])
            assert(fs.statSync(exe).isFile())
            runners.push([[exe],base])
        }
    }
    for (const [command, env] of runners) {
        for (const name of cases) {
            const result = run([...command,name], env, true)
            assert(!/UNREACHABLE|TRAPPED_UNEXPECTEDLY/.test(result.stdout),result.detail)
            assert(/VM ERROR:/.test(result.stdout + result.stderr),result.detail)
        }
        const overflow = run([...command,'overflow_default_halt'],env,true)
        assert(!overflow.stdout.includes('UNREACHABLE_OVERFLOW_DEFAULT'),overflow.detail)
        for (const [name, expected] of [['overflow_sigignore_wrap','OVERFLOW_WRAP_OK'],
            ['linkparent_bpon_ok','BPON_LINKPARENT_OK'], ['linkparent_helper_ok','HELPER_LINKPARENT_OK']]) {
            const result = run([...command,name],env)
            assert(result.stdout.includes(expected),result.detail)
        }
    }
    console.log('RXVM_SAFETY_PANICS_PASS|vm=' + basename(vm) + '|tiers=' + runners.length + '|cases=' + cases.length)
} finally { fs.rmSync(work,{recursive:true}) }

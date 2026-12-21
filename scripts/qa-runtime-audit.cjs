// CTest often omits the command for an as-yet unbuilt native executable.
// Check every registered invocation it does expose plus Ninja's expanded
// commands for this job. CTest itself must reject missing binaries/tests.
const {execFileSync}=require('node:child_process')
const legacy=/(?:^|[\s=;\\/"])(?:python(?:\d+(?:\.\d+)*)?(?:\.exe)?)(?=[\s;"]|$)|\.py(?=[\s;"]|$)/i
// Include generated wrappers. A zero CTest property cannot neutralise a
// deadline passed to a program inside a custom command.
const deadline=/(?:^|[\s;\\/"'])(?:g?timeout(?:\.exe)?["']?(?:\s|$)|--(?:timeout|max-time|stop-time)(?:[=\s"']|$)|-TimeoutSec\b|-D\w*TIMEOUT(?::\w+)?=["']?[1-9])/i
function audit(tests,commands){
  if(!tests.length||!commands.trim())throw Error('empty QA command inventory')
  const blocked=tests.filter(t=>t.command?.some(arg=>legacy.test(arg)||deadline.test(arg))||
    t.properties?.some(p=>p.name==='TIMEOUT_AFTER_MATCH'||(p.name==='TIMEOUT' && Number(p.value)>0)))
  if(blocked.length)throw Error('unsupported command or test deadline: '+blocked.map(t=>t.name).join(', '))
  const line=commands.split(/\r?\n/).findIndex(c=>legacy.test(c))
  if(line!==-1)throw Error('unsupported interpreter at ninja -t commands line '+(line+1))
  const limited=commands.split(/\r?\n/).findIndex(c=>deadline.test(c))
  if(limited!==-1)throw Error('elapsed deadline at ninja -t commands line '+(limited+1))
}
function check(build,targets=['stage-product','qa-smoke']){
  const options={encoding:'utf8',maxBuffer:256<<20}
  const {tests}=JSON.parse(execFileSync('ctest',['--test-dir',build,'--show-only=json-v1'],options))
  const commands=execFileSync('ninja',['-C',build,'-t','commands',...targets],options)
  audit(tests,commands)
  console.log('Checked '+tests.length+' CTest registrations and build commands for '+targets.join(', '))
}
if(require.main===module)check(process.argv[2],process.argv.length>3?process.argv.slice(3):undefined)
module.exports={audit,check}

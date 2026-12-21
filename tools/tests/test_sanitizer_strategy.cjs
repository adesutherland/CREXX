// Exercise the same selectors, producer checks and post-CTest oracle as the runner.
const {test}=require('node:test')
const assert=require('node:assert/strict')
const fs=require('node:fs')
const path=require('node:path')
const P=require('../sanitizer-policy.cjs')
const F=require('../sanitizer-fixtures.cjs')
const {create,cleanup}=require('../qa_workspace.cjs')
const panels=P.dailyPanels()
const vm='rxvm-runtime', count='rxvm-counts'
function panel(scope) {
  const counter=scope===count
  const selected=[...panels[scope]].sort()
  return {scope,selected,executed:selected.length,complete:true,
    identity:{source:'same',host:'same',dependencies:'same',execution:{},routing:{},
      configuration:{CREXX_QA_HOST_SHA256:'ordinary',CREXX_VM_PROFILING:counter?'ON':'OFF',
        CREXX_QA_LLVM_VERSION:counter?'':'18',CREXX_QA_PROVIDER_SHA256:'providers'},
      preparation:counter?'external-bootstrap':'external-ordinary-fixtures'},
    vm_native_audit:{objects:10,products:3,producers:[],llvm:counter?'':'18'}}
}
test('daily is fixed including Sunday, manual scope explicit and release broad',()=>{
  for(let day=0;day<7;day++) assert.equal(P.decide('schedule',true,day).profile,'daily')
  assert.equal(P.decide('tag',true,0,'rxvm').profile,'full')
  assert.equal(P.decide('manual',true,0,'rxvm').profile,'rxvm')
  assert.throws(()=>P.decide('schedule',false,0))
  assert.throws(()=>P.parseAffected('["unrelated"]'))
  assert.throws(()=>P.parseAffected('{}'))
  assert.deepEqual(P.parseAffected('[]'),[])
})
test('dispatch is measured independently and runtime covers every concrete engine and persistent reuse',()=>{
  assert.deepEqual([...panels[count]].sort(),['rxvm_dispatch_coverage','sanitizer_fixture_integrity'])
  for(const engine of ['rxbvm','rxtvm','rxlean']) assert.ok(panels[vm].has('rxvm_parse_core_'+engine))
  for(const engine of ['rxbvm','rxtvm']){
    for(const n of [1,8])assert.ok(panels[vm].has('rxvm_churn_'+engine+'_w'+n))
    assert.ok(panels[vm].has('rxvm_copy_cow_and_bytecopy_'+engine))
  }
  // Fixture integrity runs once per independently prepared build tree.
  for(const name of panels.components)if(name!=='sanitizer_fixture_integrity')assert.ok(!panels[vm].has(name)&&!panels[count].has(name))
  for(const name of [...P.MEMORY_REQUIRED,...Object.values(P.MEMORY_REGRESSIONS).flat()])
    assert.ok(panels.components.has(name)||panels[vm].has(name),name)
  const daily=P.combinedDaily(panel('components'),panel(count),panel(vm))
  assert.equal(daily.executed,panels.components.size+panels[vm].size+panels[count].size)
  assert.equal(P.combinedVm(panel(count),panel(vm)).scope,'vm-only')
})
test('mixed hosts, stale providers, missing cases and hidden rebuilds cannot qualify',()=>{
  for(const bad of [
    p=>p.selected.pop(), p=>p.executed--, p=>p.complete=false, p=>p.identity.host='other',
    p=>p.identity.dependencies='changed', p=>p.identity.source='old',
    p=>p.identity.configuration.CREXX_QA_PROVIDER_SHA256='stale',
    p=>p.identity.configuration.CREXX_VM_PROFILING='ON',p=>p.vm_native_audit.objects=0,
    p=>p.vm_native_audit.producers.push('rxas'),p=>delete p.vm_native_audit
  ]){
    const runtime=panel(vm)
    bad(runtime)
    assert.throws(()=>P.combinedDaily(panel('components'),panel(count),runtime))
  }
})
test('required runtime fixtures close transitively and exclusions cannot narrow the gate',t=>{
  const root=create()
  t.after(()=>cleanup(root))
  F.jsonWrite(path.join(root,F.CONFIG),{CREXX_VM_PROFILING:'OFF'})
  const tests=[...P.rxvmRuntimeTests()].map(name=>({name,properties:[]}))
  const props=(name,value)=>({name,value:[value]})
  tests[0].properties=[props('FIXTURES_REQUIRED','runtime')]
  tests.push({name:'setup',properties:[props('FIXTURES_SETUP','runtime'),props('FIXTURES_REQUIRED','base')]},
    {name:'base',properties:[props('FIXTURES_SETUP','base')]},{name:'last',properties:[props('FIXTURES_CLEANUP','runtime')]},
    {name:'unrelated',properties:[]})
  const selected=P.profileNames(root,'rxvm',{tests})
  assert.ok(['setup','last','base'].every(n=>selected.has(n)))
  assert.ok(!selected.has('unrelated'))
  tests.shift()
  assert.throws(()=>P.profileNames(root,'rxvm',{tests}),/missing/)
  assert.throws(()=>P.profileNames(root,'components',{tests:[]}),/missing/)
})
test('VM-only build rejects transitive compiler or assembly objects and installed producers',t=>{
  const root=create()
  t.after(()=>cleanup(root))
  fs.mkdirSync(path.join(root,'bin'))
  F.checkVmProducers(root,[path.join('interpreter','rxbvm_core_objects.dir','vm.c.o')])
  for(const tool of ['rxc','rxc-boot','rxclib','rxas','rxaslib','rxlink','crexx'])
    assert.throws(()=>F.checkVmProducers(root,[path.join('CMakeFiles',tool+'.dir','driver.c.o')]))
  fs.writeFileSync(path.join(root,'bin','rxas'),'unexpected')
  assert.throws(()=>F.checkVmProducers(root,[]))
  assert.deepEqual(F.commandWords('cc -I"a b" -c src.c'),['cc','-Ia b','-c','src.c'])
  assert.throws(()=>F.commandWords('cc "unclosed'))
})
test('a pass string cannot hide a late sanitizer error, skipped test or crash',()=>{
  const xml=body=>'<testsuite><testcase name="case&amp;1">'+body+'</testcase></testsuite>'
  assert.equal(P.junitCases(xml('<system-out>PASS</system-out>'))[0].name,'case&1')
  for(const bad of ['<failure/>','<skipped/>','<error/>','<system-out>PASS\n==123==ERROR: AddressSanitizer: test</system-out>',
    '<system-err>SUMMARY: LeakSanitizer: leak</system-err>','<system-out>AddressSanitizer:DEADLYSIGNAL</system-out>'])
    assert.throws(()=>P.junitCases(xml(bad)))
  for(const bad of ['','<testsuite/>','<testsuite>','<testsuite><testcase status="notrun" name="x"/></testsuite>'])
    assert.throws(()=>P.junitCases(bad))
})

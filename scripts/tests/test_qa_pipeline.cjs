const {test}=require('node:test')
const assert=require('node:assert/strict')
const fs=require('node:fs')
const path=require('node:path')
const {execFileSync}=require('node:child_process')
const {create,cleanup}=require('../../tools/qa_workspace.cjs')
const {profiles,plan,sourceKey,kinds,hash}=require('../qa-plan.cjs')
const {matrix}=require('../qa-component.cjs')
const {verify}=require('../qa-reuse.cjs')
const {select}=require('../ci-core-qa-matrix.cjs')
const {safe,pack,unpack}=require('../qa-package.cjs')
const {materialize,capture,buildTargets}=require('../qa-actions.cjs')
const missing=require('../../tools/build-system/audit/check-missingdeps.cjs')
const repo=path.resolve(__dirname,'../..')

test('scheduled assurance stays complete and a manual retry is scoped',()=>{
  assert.equal(select('windows','books','schedule').core_matrix.include.length,5)
  assert.ok(select('linux-x64','release','schedule').full_gate)
  const retry=select('windows','comprehensive','workflow_dispatch')
  assert.equal(retry.core_matrix.include.length,2)
  assert.ok(!retry.full_gate&&!retry.run_release&&!retry.run_stress&&!retry.run_books)
  assert.throws(()=>select('windows','books','workflow_dispatch'))
  assert.throws(()=>select('fake','all','workflow_dispatch'))
  missing.selfTest()
})
test('clean foundation excludes every imported package, component selection has no publication side effects',()=>{
  assert.equal(matrix('all','foundation','clean').include.length,5)
  for (const host of profiles) {
    assert.deepEqual(plan(host,'foundation','clean').packages,[])
    assert.deepEqual(plan(host,'foundation','incremental').packages,['dependencies','foundation'])
    assert.deepEqual(plan(host,'foundation','require').targets,['rxbin','platform'])
    assert.ok(plan(host,'product','plan').packages.includes('boot-runtime'))
    assert.ok(!plan(host,'vm','plan').packages.includes('libraries'))
  }
  assert.throws(()=>plan('windows-msvc','fixtures','plan'))
  assert.throws(()=>plan(profiles[0],'all','clean'))
  assert.throws(()=>plan(profiles[0],'vm','unchecked'))
})
test('an independent second run requires every digest and the source commit',()=>{
  let total=0
  for(const host of profiles){
    const commit='f'.repeat(40)
    const digests=Object.fromEntries(kinds(host).map(k=>[k,'sha256:'+hash(k)]))
    const r={host,commit,digests,parser:host.startsWith('windows-')?'disabled':'a'.repeat(40)}
    assert.throws(()=>verify({...r,parser:'develop'},host,commit,digests))
    assert.throws(()=>verify({...r,parser:undefined},host,commit,digests))
    total+=Object.keys(digests).length
    verify(r,host,commit,{...digests})
    assert.throws(()=>verify(r,host,'0'.repeat(40),digests))
    assert.throws(()=>verify(r,host,commit,{...digests,vm:'sha256:'+hash('new')}))
    const {foundation,...partial}=digests
    assert.throws(()=>verify(r,host,commit,partial))
  }
  assert.equal(total,62)
})
test('source, bootstrap pin, generation and consumer edges are independent',()=>{
  const host=profiles[0],env={CREXX_QA_DSL_REVISION:'a'.repeat(40)}
  const approved=(_host,k)=>k==='bootstrap-tools'?{key:hash('approved'),digest:'sha256:'+hash('seed')}:null
  const key=(k,n,pin=()=>null,p=host)=>sourceKey(k,p,n?['100644 blob '+hash('edited')+'\t'+n]:[],env,pin)
  for(const name of ['docs/QA.md','research/level-l/compilers/PLAN.md','examples/hello.rexx','platform/platform_terminal_harness.c'])
    for(const k of kinds(host))assert.equal(key(k,name),key(k),k+' '+name)
  for(const name of ['compiler/boot/rxc.c','driver/main.c','lib/rxfnsg/rexx/data.rexx','interpreter/rxvm.c'])
    assert.equal(key('foundation',name),key('foundation'))
  for(const kind of ['foundation','vm','bootstrap-tools','public-rxc','libraries','product'])
    assert.notEqual(key(kind,'binutils/include/rxbin.h'),key(kind))
  for(const [k,input] of [['foundation','interpreter/rxvmparse_cursor.c'],['vm','assembler/rxas.h'],
    ['dependencies','third_party/re2c/src/test/range/test.h'],['bootstrap','tools/generate-rxas-catalog.c'],
    ['compiler-g0','compiler/rxc.c'],['product','examples/functions/array-formatting/arrayformat.crexx']])
    assert.notEqual(key(k,input),key(k),input)
  assert.notEqual(key('public-rxc','cmake/CrexxClassicUnicode.cmake'),key('public-rxc'))
  assert.notEqual(key('toolchain-g0','compiler/exits/exit.crexx'),key('toolchain-g0'))
  assert.notEqual(key('compiler-g0','tools/generate-rxas-catalog.c'),key('compiler-g0'))
  assert.notEqual(key('boot-runtime','compiler/boot/rxc.c',approved),key('boot-runtime',null,approved))
  assert.equal(key('toolchain-g0','compiler/boot/rxc.c',approved),key('toolchain-g0',null,approved))
  assert.notEqual(key('toolchain-g0','compiler/boot/rxc.c'),key('toolchain-g0'))
  assert.notEqual(key('public-rxc',null),key('public-rxc',null,undefined,profiles[1]))
})
test('archive identities reject corruption, path aliases and traversal',t=>{
  const root=create()
  t.after(()=>cleanup(root))
  for(const bad of ['','../x','./x','a//b','d:/x','foo\\x','bin/con.txt','file.','x/../x'])assert.throws(()=>safe(bad,new Set()))
  const seen=new Set()
  safe('bin/Tool',seen)
  assert.throws(()=>safe('bin/tool',seen))
  const host=process.platform==='darwin'?'macos-'+(process.arch==='arm64'?'arm64':'x86_64'):
    process.platform==='win32'?'windows-msvc':'linux-x86_64'
  const env={...process.env}
  t.after(()=>{process.env=env})
  process.env.CREXX_QA_PROFILE=host
  const src=path.join(root,'src'), archive=path.join(root,'archive')
  fs.mkdirSync(src)
  fs.writeFileSync(path.join(src,'librxbin.a'),'known payload')
  pack('foundation',archive,src)
  unpack('foundation',archive,path.join(root,'first'))
  assert.equal(fs.readFileSync(path.join(root,'first','librxbin.a'),'utf8'),'known payload')
  const damaged=fs.readFileSync(archive)
  damaged[damaged.length-5]^=1
  fs.writeFileSync(archive,damaged)
  const rejected=path.join(root,'rejected')
  assert.throws(()=>unpack('foundation',archive,rejected))
  assert.ok(!fs.existsSync(rejected))
})
test('fresh Ninja replay distinguishes hits, leaf edits, changed implicit headers and corrupt bytes',t=>{
  const root=create(), b=path.join(root,'tree'), cache=path.join(root,'cache')
  t.after(()=>cleanup(root))
  const write=(n,s)=>fs.writeFileSync(path.join(root,n),s)
  write('CMakeLists.txt','cmake_minimum_required(VERSION 3.20)\nproject(t C CXX)\nadd_library(proof STATIC a.c b.c)\n')
  write('a.c','#include "a.h"\nint a(void){return VALUE;}\n')
  write('a.h','#define VALUE 1\n')
  write('b.c','int b(void){return 2;}\n')
  function configure(eol='\n'){
    execFileSync('cmake',['-S',root,'-B',b,'-G','Ninja','-DCMAKE_BUILD_TYPE=Release'])
    // Exercise a Windows-generated Ninja file even when the test runs on Linux.
    const manifest=path.join(b,'build.ninja')
    const source=fs.readFileSync(manifest,'utf8').replace(/\r?\n/g,eol)
    assert.match(source,/^build .*: C_COMPILER__.* \|\| /m)
    fs.writeFileSync(manifest,source)
    const config={}
    for(const m of fs.readFileSync(path.join(b,'CMakeCache.txt'),'utf8').matchAll(/^(CMAKE_(?:C|CXX)_COMPILER):[^=]+=(.*)$/gm))config[m[1]]=m[2]
    fs.writeFileSync(path.join(b,'qa-fixture-config.json'),JSON.stringify(config))
    return materialize(b,path.relative(process.cwd(),cache))
  }
  assert.equal(configure().length,0)
  assert.equal(buildTargets(b,2,['proof']).compiled,2)
  assert.equal(capture(b,cache).length,3)
  fs.renameSync(b,path.join(root,'cold'))
  assert.equal(configure().length,3)
  const warm=buildTargets(b,2,['proof'])
  assert.equal(warm.compiled+warm.archives,0)
  fs.renameSync(b,path.join(root,'warm'))
  assert.equal(configure('\r\n').length,3)
  const windows=buildTargets(b,2,['proof'])
  assert.equal(windows.compiled+windows.archives,0)
  const overlay=fs.readFileSync(path.join(b,'qa-import.ninja'),'utf8')
  assert.doesNotMatch(overlay,/\r\r/)
  assert.match(overlay,/^build .*: phony \|\| cmake_object_order_depends_target_proof\r\n/m)
  fs.renameSync(b,path.join(root,'windows'))
  write('a.h','#define VALUE 4\n')
  assert.equal(configure().length,1)
  const changed=buildTargets(b,2,['proof'])
  assert.equal(changed.compiled,1)
  assert.equal(changed.archives,1)
  fs.renameSync(b,path.join(root,'changed'))
  write('a.h','#define VALUE 1\n')
  write('b.c','int b(void){return 7;}\n')
  assert.equal(configure().length,1)
  fs.renameSync(b,path.join(root,'leaf'))
  for(const id of fs.readdirSync(path.join(cache,'objects')))fs.writeFileSync(path.join(cache,'objects',id),'damaged')
  assert.throws(configure,/invalid cached bytes/)
})
test('all revised jobs and their local actions use native or Node tooling',()=>{
  const workflows=['build','release-core','qa-portable','build-docs','codeql-analysis','deep-build','qa-generations','qa-generation-inputs','sanitizers']
  const files=workflows.map(n=>'.github/workflows/'+n+'.yml')
  for(const n of fs.readdirSync(path.join(repo,'.github/actions')))if(n.startsWith('qa-'))files.push('.github/actions/'+n+'/action.yml')
  for(const f of files){
    const text=fs.readFileSync(path.join(repo,f),'utf8').replace(/^\s*#.*$/gm,'')
    assert.doesNotMatch(text,/\bpython(?:3(?:\.\d+)?)?\b|\.py\b/i,f)
    assert.doesNotMatch(text,/^\s*timeout-minutes:/m,f)
  }
})

test('transitive build commands and test registrations enforce native QA',()=>{
  const {audit}=require('../qa-runtime-audit.cjs')
  const valid=[{name:'run',command:['node','run.cjs']}]
  audit(valid,'ninja -C work')
  assert.throws(()=>audit(valid,'cmake -E env "C:\\bin\\python.exe" demo'))
  assert.throws(()=>audit(valid,'/usr/bin/python3.12 -c test'))
  assert.throws(()=>audit([{name:'legacy',command:['runner','script.py']}],'ninja'))
  assert.throws(()=>audit([{name:'deadline',properties:[{name:'TIMEOUT',value:10}]}],'ninja'))
  assert.throws(()=>audit([{name:'late',properties:[{name:'TIMEOUT_AFTER_MATCH',value:'5;start'}]}],'ninja'))
  assert.throws(()=>audit([{name:'nested',command:['/usr/bin/timeout','15','run']}],'ninja'))
  for(const cmd of ['ctest --timeout 5','cmake -DWORKER_TIMEOUT=50 -P run.cmake','gtimeout 10 child'])
    assert.throws(()=>audit(valid,cmd),/deadline/)
  assert.throws(()=>audit([],'ninja'))
})

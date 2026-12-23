const {test}=require('node:test')
const assert=require('node:assert/strict')
const fs=require('node:fs')
const path=require('node:path')
const {execFileSync}=require('node:child_process')
const {create,cleanup}=require('../../tools/qa_workspace.cjs')
const {profiles,plan,sourceKey,kinds,hash}=require('../qa-plan.cjs')
const {matrix,replayIdentity}=require('../qa-component.cjs')
const {verify}=require('../qa-reuse.cjs')
const {select}=require('../ci-core-qa-matrix.cjs')
const {safe,pack,unpack}=require('../qa-package.cjs')
const {materialize,capture,buildTargets,sideEffectErrors}=require('../qa-actions.cjs')
const {checkSideEffects,checkPrerequisites}=require('../qa-preflight.cjs')
const compilerInputs=require('../qa-compiler-inputs.cjs')
const missing=require('../../tools/build-system/audit/check-missingdeps.cjs')
const repo=path.resolve(__dirname,'../..')

test('VM suite inputs retain focused parity and mixed producer edits expand it',t=>{
  const workflow=fs.readFileSync(path.join(repo,'.github/workflows/build.yml'),'utf8')
  const paths=workflow.split('if ! git diff --quiet "$BASE" HEAD -- ')[1].split('; then')[0]
    .replaceAll("'",'').replaceAll('\\','').trim().split(/\s+/)
  const cwd=create()
  t.after(()=>cleanup(cwd))
  const git=(...args)=>execFileSync('git',args,{cwd,encoding:'utf8'}).trim()
  git('init','-q')
  const base=git('write-tree')
  const add=name=>{
    fs.mkdirSync(path.dirname(path.join(cwd,name)),{recursive:true})
    fs.writeFileSync(path.join(cwd,name),'input\n')
    git('add','--',name)
  }
  add('interpreter/tests/vm_qual/expected.json')
  add('interpreter/tests/vm_qual/case.crexx')
  const suite=git('write-tree')
  const selected=()=>git('diff','--name-only',base,git('write-tree'),'--',...paths)
  assert.equal(selected(),'')
  for(const name of ['interpreter/rxvmintp.c','interpreter/tests/vm_qual/helper.c',
                     'langtools/rxas/pass.crexx','compiler/rxc.c','lib/rxfnsl/parse.crexx']){
    git('read-tree',suite)
    add(name)
    assert.equal(selected(),name)
  }
})

test('exact donors require a successful develop push of the checked out commit',()=>{
  const {sourceRun}=require('../qa-reuse.cjs')
  const sha='1'.repeat(40)
  const run={id:123,head_sha:sha,path:'.github/workflows/build.yml',event:'push',head_branch:'develop',conclusion:'success'}
  assert.equal(sourceRun('latest',sha,endpoint=>{
    assert.equal(endpoint,'workflows/build.yml/runs?event=push&branch=develop&status=success&head_sha='+sha)
    return {workflow_runs:[run]}
  }),'123')
  assert.equal(sourceRun('123',sha,endpoint=>{assert.equal(endpoint,'runs/123');return run}),'123')
  for(const wrong of [{id:122},{head_sha:'2'.repeat(40)},{path:'different.yml'},
      {event:'workflow_dispatch'},{head_branch:'master'},{conclusion:'failure'}])
    assert.throws(()=>sourceRun('123',sha,()=>({...run,...wrong})),/unqualified/)
  assert.throws(()=>sourceRun('latest',sha,()=>({workflow_runs:[]})),/unqualified/)
  assert.throws(()=>sourceRun('123/attempts',sha,()=>assert.fail('unexpected API call')),/source_run/)
})

test('relocating the imported Forge provider preserves both cache keys and provider order',()=>{
  const {canonicalizeCommand}=require('../qa-actions.cjs')
  const {fingerprint,providerArgs}=require('../qa-forge.cjs')
  function keys(root,paths) {
    const ctx={hasCMakeTree:true,bootRoots:[root+'/host'],impRoots:[root],
      buildRoots:['/build'],srcRoots:['/src']}
    const args=['--provider-path',paths,'-o','/build/result.o']
    const line='node /src/scripts/qa-forge.cjs /build '+root+
      ' /build/bin/rxforge --provider-path "'+paths+'" -o /build/result.o'
    return [canonicalizeCommand(ctx,line),fingerprint(args,'/build','host',__filename,root)]
  }
  const expected=keys('/first','/build/bin;/first/host/bin')
  assert.deepEqual(keys('/next','/build/bin;/next/host/bin'),expected)
  assert.match(expected[0],/<BUILD>\/bin;<HOST>\/bin/)
  for(const paths of ['/next/host/bin;/build/bin','/build/bin;/next/host/bin/extra','/build/bin;/other/bin']){
    keys('/next',paths).forEach((key,i)=>assert.notEqual(key,expected[i]))
  }
  assert.deepEqual(providerArgs(['--provider-path','D:/p;C:\\qa\\host\\bin','C:/qa/host/bin'],['C:/qa/host']),
    ['--provider-path','D:/p;<HOST>/bin','C:/qa/host/bin'])
})

test('portable VM admission always executes without counting as generation',()=>{
  const {analyzeCustomEdge}=require('../qa-actions.cjs')
  const sha='a'.repeat(64),stamp='portable-'+sha+'.stamp'
  const command='cmake -E env CREXX_QA_PROFILE=linux-x86_64 node /src/scripts/qa-portable.mjs admit --input /donor --digest '+sha+
    ' --build /tree && cmake -E touch /tree/'+stamp
  const check=(cmd,out=stamp)=>analyzeCustomEdge('/tree',{command:cmd,main:out,outs:[out],inputs:['x']})
  assert.equal(check(command).kind,'checks')
  assert.equal(check(command).cacheable,false)
  for(const changed of [command.replace(' admit ',' verify '),command+' && /tree/bin/rxc -o o x',command.replace(sha,'invalid')])
    assert.equal(check(changed).kind,'bytecode')
  assert.equal(check(command,'other.stamp').kind,'bytecode')
})

test('whole-product proof uses only the attested build identity for this revision and host',()=>{
  const commit='a'.repeat(40),timestamp='20261222T093019Z'
  for(const host of profiles){
    const channel=host==='windows-mingw'?'local':'dev-snapshot'
    const identity={channel,commit,timestamp}
    assert.deepEqual(replayIdentity(identity,commit,host),
      ['-DCREXX_BUILD_CHANNEL='+channel,'-DCREXX_BUILD_TIMESTAMP='+timestamp])
    for(const bad of [undefined,{}, {...identity,channel:'release'}, {...identity,timestamp:'bad'},
        {...identity,commit:'b'.repeat(40)}])
      assert.throws(()=>replayIdentity(bad,commit,host),/build identity/)
  }
})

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
  assert.equal(total,67)
})
test('source, bootstrap pin, generation and consumer edges are independent',()=>{
  const host=profiles[0],env={CREXX_QA_DSL_REVISION:'a'.repeat(40)}
  const approved=(_host,k)=>k==='bootstrap-tools'?{key:hash('approved'),digest:'sha256:'+hash('seed')}:null
  const key=(k,n,pin=()=>null,p=host)=>sourceKey(k,p,n?['100644 blob '+hash('edited')+'\t'+n]:[],env,pin)
  for(const p of profiles)for(const k of kinds(p)) {
    for(const name of ['scripts/qa-actions.cjs','scripts/qa-package-exchange.cjs','scripts/qa-retention.cjs',
      'cmake/tests/scheduling.cmake','.github/workflows/build.yml'])
      assert.equal(key(k,name,undefined,p),key(k,null,undefined,p),p+' '+k+' '+name)
    if(k!=='dependencies')assert.notEqual(key(k,'binutils/CMakeLists.txt',undefined,p),key(k,null,undefined,p))
  }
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
  assert.equal(key('toolchain-g0','compiler/exits/exit.crexx'),key('toolchain-g0'))
  assert.notEqual(key('libraries','compiler/exits/exit.crexx'),key('libraries'))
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
test('Ninja migrates only reviewed captures and reuses actions after a renderer edit',t=>{
  const root=create(), cache=path.join(root,'cache'), compiler=path.join(root,'cc')
  t.after(()=>cleanup(root))
  fs.mkdirSync(path.join(cache,'objects'),{recursive:true})
  fs.writeFileSync(compiler,'compiler')
  const config={CMAKE_C_COMPILER:compiler,CMAKE_CXX_COMPILER:compiler,CMAKE_SYSTEM_NAME:'test'}
  const inputs=[process.env.CREXX_QA_PROFILE||'linux-x86_64',process.arch,Object.entries(config).sort(),
    [hash('compiler'),hash('compiler')],process.env.ImageOS]
  // Independent schema-1 fingerprints of scripts/qa-actions.cjs at 3649312e6.
  const lf='127633fddea9dec4f4cd9f260d8e8a78a8740f9c96a3b79f24c910d39af10cd9'
  const crlf='48fba354f503b79d6fb47445d2adc84c50774cfa7dc2f040b8cc764d1918ab26'
  const output=name=>{
    const sha=hash(name), file=path.join(cache,'objects',sha)
    fs.writeFileSync(file,name)
    return {[name]:{sha,mode:fs.statSync(file).mode&0o777}}
  }
  const actions={
    'a.o':{recipe:hash('cc -c a.c -o a.o'),inputs:['a.c'],headers:['a.h'],
      files:{'a.c':hash('source'),'a.h':hash('header')},outputs:output('a.o')},
    'liba.a':{recipe:hash('ar rcs liba.a a.o'),inputs:['a.o'],headers:[],
      files:{'a.o':hash('a.o')},outputs:output('liba.a')}
  }
  const legacy=script=>({schema:1,toolchain:hash(JSON.stringify([...inputs,script])),actions})
  const ninja=['rule C_COMPILER__a','  command = cc -c $in -o $out',
    'rule C_STATIC_LIBRARY_LINKER__a','  command = ar rcs $out $in','build order: phony',
    'build a.o: C_COMPILER__a a.c || order','  FLAGS =','build liba.a: C_STATIC_LIBRARY_LINKER__a a.o','']
  let count=0
  function replay(db,expected,restore=materialize,system=config.CMAKE_SYSTEM_NAME){
    const build=path.join(root,'build'+count++)
    fs.mkdirSync(build)
    fs.writeFileSync(path.join(cache,'actions.json'),JSON.stringify(db))
    fs.writeFileSync(path.join(build,'qa-fixture-config.json'),JSON.stringify({...config,CMAKE_SYSTEM_NAME:system}))
    fs.writeFileSync(path.join(build,'a.c'),'source')
    fs.writeFileSync(path.join(build,'a.h'),'header')
    fs.writeFileSync(path.join(build,'build.ninja'),ninja.join('\r\n'))
    assert.deepEqual(restore(build,cache),expected)
    for(const name of Object.keys(actions))assert.equal(fs.existsSync(path.join(build,name)),expected.includes(name))
    return build
  }
  const both=Object.keys(actions)
  replay(legacy(lf),both)
  const tree=replay(legacy(crlf),both)
  assert.deepEqual(capture(tree,cache),both)
  const current=JSON.parse(fs.readFileSync(path.join(cache,'actions.json')))
  assert.equal(current.schema,2)
  assert.equal(current.inputPolicy,2)
  assert.equal(current.toolchain,hash(JSON.stringify(inputs)))
  assert.deepEqual(current.actions,actions)

  // Change the actual emitter in a private copy. Verify the alternate output
  // was used, and that rewriting the script did not force a cold build.
  for(const name of ['qa-plan','qa-package','qa-seed'])
    fs.copyFileSync(require.resolve('../'+name+'.cjs'),path.join(root,name+'.cjs'))
  const modulePath=path.join(root,'qa-actions.cjs')
  const original=fs.readFileSync(require.resolve('../qa-actions.cjs'),'utf8')
  fs.writeFileSync(modulePath,original.replace("': phony'", "':  phony'"))
  const edited=replay(current,both,require(modulePath).materialize)
  assert.match(fs.readFileSync(path.join(edited,'qa-import.ninja'),'utf8'),/^build a\.o:  phony \|\| order\r\n/m)
  const result=buildTargets(edited,2,['liba.a'])
  assert.equal(result.compiled+result.archives,0)

  replay(legacy(hash('unknown capture')),[])
  replay({...current,inputPolicy:1},both)
  replay({...current,inputPolicy:99},[])
  replay({...current,schema:3},[])
  for(const db of [legacy(lf),current]){
    replay(db,[],materialize,'different system')
    const incomplete=structuredClone(db)
    incomplete.actions['a.o'].headers=[]
    delete incomplete.actions['a.o'].files['a.h']
    replay(incomplete,[])
    const changed=structuredClone(db)
    changed.actions['a.o'].recipe=hash('different command')
    replay(changed,[])
    const stale=structuredClone(db)
    stale.actions['a.o'].files['a.h']=hash('different header')
    replay(stale,[])
    const missing=structuredClone(db)
    delete missing.actions['a.o'].files['a.c']
    replay(missing,[])
    const badMode=structuredClone(db)
    badMode.actions['a.o'].outputs['a.o'].mode=0o1777
    assert.throws(()=>replay(badMode,[]),/invalid cached mode/)
  }
  fs.writeFileSync(compiler,'updated compiler')
  replay(legacy(crlf),[])
  replay(current,[])
  fs.writeFileSync(compiler,'compiler')
  fs.writeFileSync(path.join(cache,'objects',hash('a.o')),'damaged')
  assert.throws(()=>replay(legacy(lf),[]),/invalid cached bytes/)
})
test('MSVC replay distinguishes valid zero includes from missing or stale compiler records',t=>{
  const root=create(),cache=path.join(root,'cache')
  const oldProfile=process.env.CREXX_QA_PROFILE
  t.after(()=>{
    if(oldProfile===undefined)delete process.env.CREXX_QA_PROFILE
    else process.env.CREXX_QA_PROFILE=oldProfile
    cleanup(root)
  })
  process.env.CREXX_QA_PROFILE='windows-msvc'
  const source='#include <stdint.h>\nint main(void){return 0;}\n'
  // Exercise Ninja's real /showIncludes filter for a system-only launcher.
  fs.writeFileSync(path.join(root,'cl.cjs'),[
    "require('node:fs').copyFileSync(process.argv[2],process.argv[3])",
    "console.log('Note: including file: C:/Program Files/Microsoft Visual Studio/VC/include/stdint.h')"
  ].join('\n'))
  const ninja=[
    'rule C_COMPILER__launcher','  command = node ../cl.cjs $in $out','  deps = msvc',
    'rule C_COMPILER__unknown','  command = cmake -E copy $in $out',
    'build valid.obj: C_COMPILER__launcher launcher.c',
    'build stale.obj: C_COMPILER__launcher launcher.c',
    'build absent.obj: C_COMPILER__unknown launcher.c',''
  ].join('\r\n')
  function tree(name,text=source) {
    const build=path.join(root,name)
    fs.mkdirSync(build)
    fs.writeFileSync(path.join(build,'build.ninja'),ninja)
    fs.writeFileSync(path.join(build,'launcher.c'),text)
    fs.writeFileSync(path.join(build,'qa-fixture-config.json'),JSON.stringify({
      CMAKE_HOME_DIRECTORY:root,CMAKE_C_COMPILER_ID:'MSVC',CMAKE_SYSTEM_NAME:'Windows'
    }))
    return build
  }
  const cold=tree('cold')
  materialize(cold,cache)
  execFileSync('ninja',[],{cwd:cold})
  const stale=path.join(cold,'stale.obj')
  const later=fs.statSync(stale).mtimeMs/1000+10
  fs.utimesSync(stale,later,later)
  const deps=execFileSync('ninja',['-t','deps'],{cwd:cold,encoding:'utf8'})
  assert.match(deps,/valid\.obj: #deps 0, .*\(VALID\)/)
  assert.match(deps,/stale\.obj: #deps 0, .*\(STALE\)/)
  assert.doesNotMatch(deps,/absent\.obj:/)
  assert.deepEqual(capture(cold,cache),['valid.obj'])
  const record=JSON.parse(fs.readFileSync(path.join(cache,'actions.json'))).actions['valid.obj']
  assert.deepEqual(record.inputs,['launcher.c'])
  assert.deepEqual(record.files,{'launcher.c':hash(source)})
  const warm=tree('warm')
  assert.deepEqual(materialize(warm,cache),['valid.obj'])
  assert.equal(buildTargets(warm,1,['valid.obj']).compiled,0)
  assert.deepEqual(capture(warm,cache),['valid.obj'])
  assert.deepEqual(materialize(tree('changed',source+'// changed\n'),cache),[])
  process.env.CREXX_QA_PROFILE='windows-mingw'
  assert.throws(()=>capture(cold,cache),/no native actions captured/)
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

test('exit-enabled compiler rules reject missing library.rxbin edges and pass when wired',t=>{
  const root=create()
  t.after(()=>cleanup(root))
  const donor=path.join(root,'donor'), src=path.join(root,'src')
  fs.mkdirSync(donor,{recursive:true})
  fs.mkdirSync(src,{recursive:true})
  fs.writeFileSync(path.join(donor,'rxcexits.rxbin'),'exit-bundle')
  fs.writeFileSync(path.join(donor,'library.rxbin'),'library-bundle')
  fs.writeFileSync(path.join(src,'tool.c'),'int main(void){return 0;}\n')
  fs.writeFileSync(path.join(src,'consumer.rexx'),'say "ok"\n')

  function writeProject(includeLibraryDep){
    const libDep=includeLibraryDep?'library "${CMAKE_BINARY_DIR}/bin/library.rxbin"':''
    fs.writeFileSync(path.join(src,'CMakeLists.txt'),[
      'cmake_minimum_required(VERSION 3.24)',
      'project(exit_dep_audit C)',
      'set(CMAKE_RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin")',
      'add_executable(rxc tool.c)',
      'add_custom_command(OUTPUT "${CMAKE_BINARY_DIR}/bin/library.rxbin"',
      '  COMMAND "${CMAKE_COMMAND}" -E copy_if_different "${DONOR_DIR}/library.rxbin" "${CMAKE_BINARY_DIR}/bin/library.rxbin"',
      '  DEPENDS "${DONOR_DIR}/library.rxbin" VERBATIM)',
      'add_custom_target(library DEPENDS "${CMAKE_BINARY_DIR}/bin/library.rxbin")',
      'add_custom_command(OUTPUT "${CMAKE_BINARY_DIR}/bin/rxcexits.rxbin"',
      '  COMMAND "${CMAKE_COMMAND}" -E copy_if_different "${DONOR_DIR}/rxcexits.rxbin" "${CMAKE_BINARY_DIR}/bin/rxcexits.rxbin"',
      '  DEPENDS "${DONOR_DIR}/rxcexits.rxbin" '+libDep+' VERBATIM)',
      'add_custom_target(compiler_exit_bin DEPENDS "${CMAKE_BINARY_DIR}/bin/rxcexits.rxbin")',
      'add_custom_command(OUTPUT "${CMAKE_BINARY_DIR}/consumer.rxas"',
      '  COMMAND "$<TARGET_FILE:rxc>" -i "${CMAKE_BINARY_DIR}/bin" -o "${CMAKE_BINARY_DIR}/consumer.rxas" "${CMAKE_CURRENT_SOURCE_DIR}/consumer.rexx"',
      '  DEPENDS rxc compiler_exit_bin "${CMAKE_BINARY_DIR}/bin/rxcexits.rxbin" '+libDep+' "${CMAKE_CURRENT_SOURCE_DIR}/consumer.rexx"',
      '  VERBATIM)',
      'add_custom_target(consumer_all ALL DEPENDS "${CMAKE_BINARY_DIR}/consumer.rxas")'
    ].join('\n')+'\n')
  }

  const badBuild=path.join(root,'bad-build')
  writeProject(false)
  execFileSync('cmake',['-S',src,'-B',badBuild,'-G','Ninja','-DDONOR_DIR='+donor.replaceAll('\\','/')])
  assert.throws(()=>compilerInputs.check(badBuild),/no dependency on library\.rxbin/)

  const goodBuild=path.join(root,'good-build')
  writeProject(true)
  execFileSync('cmake',['-S',src,'-B',goodBuild,'-G','Ninja','-DDONOR_DIR='+donor.replaceAll('\\','/')])
  compilerInputs.check(goodBuild)
  checkPrerequisites(repo)
})

test('the private Lemon template must be a link input and cannot excuse other outputs',()=>{
  const src='/source/third_party/lemon/lempar.c', main='third_party/lemon/lemon'
  const edge={main,outs:[main],inputs:[src],rule:'C_EXECUTABLE_LINKER__lemon_Release',
    raw:'  PRE_LINK = cd /work/third_party/lemon && cmake -E copy '+src+' /work/third_party/lemon/lempar.c'}
  const check=()=>checkSideEffects('/work',{edges:new Map([[main,edge]])})
  check()
  edge.inputs=[]
  assert.throws(check,/undeclared PRE_LINK copy output/)
  edge.inputs=[src]
  edge.raw+='opy'
  assert.throws(check,/undeclared PRE_LINK copy output/)
})

test('all core hosts audit generated rules before native replay and install graph tools before testing',()=>{
  const workflow=fs.readFileSync(path.join(repo,'.github/workflows/build.yml'),'utf8')
  const mingw=fs.readFileSync(path.join(repo,'.github/workflows/release-core.yml'),'utf8')
  const install=workflow.indexOf('apt-get install -y cmake ninja-build')
  assert.ok(install>=0&&install<workflow.indexOf('node --test scripts/tests/test_windows'))
  assert.equal(workflow.match(/scripts\/qa_preflight\.crexx --build /g)?.length,2)
  const audit=mingw.indexOf('scripts/qa_preflight.crexx --build ')
  assert.ok(audit>=0&&audit<mingw.indexOf('scripts/qa_actions.crexx restore '))
})

test('Ninja expands the Windows POST_BUILD cmd chain inside the archive command',t=>{
  const dir=create()
  t.after(()=>cleanup(dir))
  const cmd='C:\\Windows\\system32\\cmd.exe /C '
  const cmake='"C:\\Program Files\\CMake\\bin\\cmake.exe" -E '
  const dest='C:/work/build/bin/providers'
  for(const [ext,archive] of [
    ['lib','C:\\MSVC\\lib.exe /nologo /out:bin\\rx_hash_static.lib sub\\hash.obj'],
    ['a',cmake+'rm -f bin/rx_hash_static.a && C:\\mingw\\bin\\ar.exe qc bin/rx_hash_static.a sub/hash.obj && C:\\mingw\\bin\\ranlib.exe bin/rx_hash_static.a']
  ]){
    const main='bin/rx_hash_static.'+ext,copy='bin/providers/rx_hash.'+ext
    const post=cmd+'"cd /D C:\\work\\build\\sub && '+cmake+'make_directory '+dest+
      ' && '+cmake+'copy_if_different C:/work/build/'+main+' C:/work/build/'+copy+'"'
    const ninja=[
      'rule C_STATIC_LIBRARY_LINKER__hash_Release',
      '  command = '+cmd+'"$PRE_LINK && '+archive+' && $POST_BUILD"',
      'build '+main+' | '+copy+': C_STATIC_LIBRARY_LINKER__hash_Release sub/hash.obj',
      '  PRE_LINK = cd .',
      '  POST_BUILD = '+post,''
    ].join('\r\n')
    fs.writeFileSync(path.join(dir,'build.ninja'),ninja)
    const edge=require('../qa-actions.cjs').graph(dir).edges.get(main)
    assert.ok(edge.command.endsWith(' && '+post+'"'))
    const errors=e=>sideEffectErrors('C:/work/build',e)
    assert.deepEqual(errors(edge),[])
    assert.match(errors({...edge,outs:[main]}).join('\n'),/undeclared POST_BUILD output/)
    assert.ok(errors({...edge,command:edge.command.replace('cd . &&','cd . && unknown-tool &&')}).length)
    assert.ok(errors({...edge,command:edge.command.replace('rx_hash.'+ext,'foreign.'+ext)}).length)
    assert.ok(errors({...edge,command:edge.command.slice(0,-1)}).length)
  }
})

test('side-effect audit fails closed on undeclared copies, Windows cmd hooks and unknown commands',t=>{
  const root=create(), cache=path.join(root,'cache'), compiler=path.join(root,'cc')
  t.after(()=>cleanup(root))
  fs.writeFileSync(compiler,'compiler')
  const config={CMAKE_C_COMPILER:compiler,CMAKE_CXX_COMPILER:compiler,CMAKE_SYSTEM_NAME:'Windows'}

  // Windows cmd.exe /C CRLF static archive edge with an undeclared POST_BUILD copy
  const winEdge={
    outs:['sub/rx_hash_static.lib'],
    inputs:['sub/a.obj'],
    main:'sub/rx_hash_static.lib',
    rule:'C_STATIC_LIBRARY_LINKER___hash_static_Release',
    command:'C:\\Windows\\system32\\cmd.exe /C "cd . && C:\\MSVC\\lib.exe /nologo /out:sub\\rx_hash_static.lib sub\\a.obj && cd /D C:\\work\\build\\sub && "C:\\Program Files\\CMake\\bin\\cmake.exe" -E copy_if_different C:/work/build/sub/rx_hash_static.lib C:/work/build/bin/providers/rx_hash.lib"',
    raw:[
      'build sub/rx_hash_static.lib: C_STATIC_LIBRARY_LINKER___hash_static_Release sub/a.obj',
      '  POST_BUILD = C:\\Windows\\system32\\cmd.exe /C "cd /D C:\\work\\build\\sub && "C:\\Program Files\\CMake\\bin\\cmake.exe" -E copy_if_different C:/work/build/sub/rx_hash_static.lib C:/work/build/bin/providers/rx_hash.lib"'
    ].join('\r\n')
  }
  assert.match(sideEffectErrors('C:/work/build',winEdge).join('\n'),/undeclared POST_BUILD output bin\/providers\/rx_hash\.lib/)

  // When both canonical and compatibility copies are declared in Ninja outputs, sideEffectErrors passes
  const declaredPost='C:\\Windows\\system32\\cmd.exe /C "cd /D C:\\work\\build\\sub && "C:\\Program Files\\CMake\\bin\\cmake.exe" -E make_directory C:/work/build/bin/providers && "C:\\Program Files\\CMake\\bin\\cmake.exe" -E copy_if_different C:/work/build/sub/rx_hash_static.lib C:/work/build/bin/providers/rx_hash.lib && "C:\\Program Files\\CMake\\bin\\cmake.exe" -E copy_if_different C:/work/build/sub/rx_hash_static.lib C:/work/build/bin/providers/rx_hash_static.lib"'
  const declaredWinEdge={
    ...winEdge,
    outs:['sub/rx_hash_static.lib','bin/providers/rx_hash.lib','bin/providers/rx_hash_static.lib'],
    command:'C:\\Windows\\system32\\cmd.exe /C "cd . && C:\\MSVC\\lib.exe /nologo /out:sub\\rx_hash_static.lib sub\\a.obj && cd /D C:\\work\\build\\sub && "C:\\Program Files\\CMake\\bin\\cmake.exe" -E make_directory C:/work/build/bin/providers && "C:\\Program Files\\CMake\\bin\\cmake.exe" -E copy_if_different C:/work/build/sub/rx_hash_static.lib C:/work/build/bin/providers/rx_hash.lib && "C:\\Program Files\\CMake\\bin\\cmake.exe" -E copy_if_different C:/work/build/sub/rx_hash_static.lib C:/work/build/bin/providers/rx_hash_static.lib"',
    raw:[
      'build sub/rx_hash_static.lib | bin/providers/rx_hash.lib bin/providers/rx_hash_static.lib: C_STATIC_LIBRARY_LINKER___hash_static_Release sub/a.obj',
      '  POST_BUILD = '+declaredPost
    ].join('\r\n')
  }
  assert.deepEqual(sideEffectErrors('C:/work/build',declaredWinEdge),[])

  // Unknown POST_BUILD tool and non-noop PRE_LINK fail closed
  const opaqueEdge={
    ...declaredWinEdge,
    raw:[
      'build sub/rx_hash_static.lib: C_STATIC_LIBRARY_LINKER___hash_static_Release sub/a.obj',
      '  PRE_LINK = custom-helper --mutate',
      '  POST_BUILD = custom-script sub/rx_hash_static.lib'
    ].join('\r\n')
  }
  const opaqueErrors=sideEffectErrors('C:/work/build',opaqueEdge).join('\n')
  assert.match(opaqueErrors,/unverified PRE_LINK hook/)
  assert.match(opaqueErrors,/unverified side-effect command custom-script/)

  // Real CMake+Ninja graph with undeclared POST_BUILD copies on static + dynamic targets is refused
  const src=path.join(root,'undeclared-src'), b=path.join(root,'undeclared-build')
  fs.mkdirSync(src,{recursive:true})
  fs.writeFileSync(path.join(src,'p.c'),'int plug(void){return 7;}\n')
  fs.writeFileSync(path.join(src,'CMakeLists.txt'),[
    'cmake_minimum_required(VERSION 3.24)',
    'project(undeclared_side_effect C)',
    'add_library(bad_static STATIC p.c)',
    'add_custom_command(TARGET bad_static POST_BUILD',
    '  COMMAND "${CMAKE_COMMAND}" -E make_directory "${CMAKE_BINARY_DIR}/bin/providers"',
    '  COMMAND "${CMAKE_COMMAND}" -E copy_if_different "$<TARGET_FILE:bad_static>" "${CMAKE_BINARY_DIR}/bin/providers/bad.a"',
    '  VERBATIM)',
    'add_library(bad_dyn MODULE p.c)',
    'add_custom_command(TARGET bad_dyn POST_BUILD',
    '  COMMAND "${CMAKE_COMMAND}" -E make_directory "${CMAKE_BINARY_DIR}/bin/providers"',
    '  COMMAND "${CMAKE_COMMAND}" -E copy_if_different "$<TARGET_FILE:bad_dyn>" "${CMAKE_BINARY_DIR}/bin/providers/bad.rxplugin"',
    '  VERBATIM)'
  ].join('\n')+'\n')
  execFileSync('cmake',['-S',src,'-B',b,'-G','Ninja','-DCMAKE_BUILD_TYPE=Release'])
  assert.throws(()=>checkSideEffects(b),/undeclared POST_BUILD/)
  const realCfg={}
  for(const m of fs.readFileSync(path.join(b,'CMakeCache.txt'),'utf8').matchAll(/^(CMAKE_(?:C|CXX)_COMPILER):[^=]+=(.*)$/gm))realCfg[m[1]]=m[2]
  if(!realCfg.CMAKE_CXX_COMPILER)realCfg.CMAKE_CXX_COMPILER=realCfg.CMAKE_C_COMPILER
  fs.writeFileSync(path.join(b,'qa-fixture-config.json'),JSON.stringify({...config,...realCfg}))
  materialize(b,cache)
  buildTargets(b,2,['bad_static'])
  const captured=capture(b,cache)
  assert.ok(!captured.some(out=>out.endsWith('.a')||out.endsWith('.lib')),'must refuse capturing archive with undeclared POST_BUILD copy')
})

test('RXPluginFunction declares static and dynamic provider copies across Ninja restore and Unix Makefiles',t=>{
  const root=create(), src=path.join(root,'rxpa-src'), cache=path.join(root,'cache')
  t.after(()=>cleanup(root))
  fs.mkdirSync(src,{recursive:true})
  const rxpaCMake=path.join(repo,'rxpa/RXPluginFunction.cmake').replaceAll('\\','/')
  const rxpaInclude=path.join(repo,'rxpa').replaceAll('\\','/')
  fs.writeFileSync(path.join(src,'plug.c'),'int rxpa_dummy_symbol(void){return 42;}\n')
  fs.writeFileSync(path.join(src,'CMakeLists.txt'),[
    'cmake_minimum_required(VERSION 3.24)',
    'project(rxpa_provider_restore C)',
    'add_library(crexx_rxpa_sdk INTERFACE)',
    'target_include_directories(crexx_rxpa_sdk INTERFACE "'+rxpaInclude+'")',
    'include("'+rxpaCMake+'")',
    'add_dynamic_plugin_target(_hash PROVIDER_ID rx_hash NO_CONTRACT plug.c)',
    'add_static_plugin_target(_hash PROVIDER_ID rx_hash plug.c)',
    'add_rxpa_provider_package(_hash PROVIDER_ID rx_hash INSTALL)',
    'add_dynamic_plugin_target(demo NO_CONTRACT plug.c)',
    'add_static_plugin_target(demo plug.c)',
    'add_rxpa_provider_package(demo INSTALL)'
  ].join('\n')+'\n')

  function configureNinja(buildDir){
    execFileSync('cmake',['-S',src,'-B',buildDir,'-G','Ninja','-DCMAKE_BUILD_TYPE=Release'])
    const cfg={}
    for(const m of fs.readFileSync(path.join(buildDir,'CMakeCache.txt'),'utf8').matchAll(/^(CMAKE_(?:C|CXX)_COMPILER):[^=]+=(.*)$/gm))cfg[m[1]]=m[2]
    if(!cfg.CMAKE_CXX_COMPILER)cfg.CMAKE_CXX_COMPILER=cfg.CMAKE_C_COMPILER
    fs.writeFileSync(path.join(buildDir,'qa-fixture-config.json'),JSON.stringify(cfg))
    checkSideEffects(buildDir)
    return materialize(buildDir,cache)
  }

  const b=path.join(root,'tree')
  assert.equal(configureNinja(b).length,0)
  const coldBuild=buildTargets(b,2,['_hash_provider_package','demo_provider_package'])
  assert.ok(coldBuild.compiled>=4&&coldBuild.archives>=2)
  const staticExt=process.platform==='win32'&&fs.existsSync(path.join(b,'bin/providers/rx_hash.lib'))?'.lib':'.a'
  const expectedProviders=[
    'bin/providers/rx_hash.rxplugin',
    'bin/providers/rx_hash'+staticExt,
    'bin/providers/rx_hash_static'+staticExt,
    'bin/providers/rxdemo.rxplugin',
    'bin/providers/rxdemo'+staticExt
  ]
  for(const rel of expectedProviders)assert.ok(fs.existsSync(path.join(b,rel)),'cold missing '+rel)
  const saved=capture(b,cache)
  assert.ok(saved.length>=6)
  fs.renameSync(b,path.join(root,'cold'))

  // Warm restore in a fresh Ninja tree materializes canonical and compatibility provider archives
  assert.equal(configureNinja(b).length,saved.length)
  for(const rel of expectedProviders.filter(p=>!p.endsWith('.rxplugin')))
    assert.ok(fs.existsSync(path.join(b,rel)),'materialize missing '+rel)
  const warmBuild=buildTargets(b,2,['_hash_provider_package','demo_provider_package'])
  assert.equal(warmBuild.compiled,0)
  assert.equal(warmBuild.archives,0)
  for(const rel of expectedProviders)assert.ok(fs.existsSync(path.join(b,rel)),'warm missing '+rel)

  // Disappeared or tampered declared copy on Ninja overlay is rejected
  const lostCopy=path.join(b,'bin/providers/rx_hash'+staticExt)
  const backupBytes=fs.readFileSync(lostCopy)
  fs.unlinkSync(lostCopy)
  assert.throws(()=>buildTargets(b,2,['_hash_provider_package']),/missing imported output bin\/providers\/rx_hash/)
  fs.writeFileSync(lostCopy,Buffer.concat([backupBytes,Buffer.from('corrupt')]))
  assert.throws(()=>buildTargets(b,2,['_hash_provider_package']),/modified imported output bin\/providers\/rx_hash/)
  fs.writeFileSync(lostCopy,backupBytes)
  fs.renameSync(b,path.join(root,'warm'))

  // Incomplete older manifest (1 archive output without provider copies) preserves .o actions and rebuilds archive + copies
  const dbPath=path.join(cache,'actions.json')
  const db=JSON.parse(fs.readFileSync(dbPath,'utf8'))
  for(const [main,action] of Object.entries(db.actions)){
    if(main.endsWith(staticExt)){
      action.outputs={[main]:action.outputs[main]}
    }
  }
  fs.writeFileSync(dbPath,JSON.stringify(db))
  const restoredObjs=configureNinja(b)
  assert.ok(restoredObjs.length>=2&&restoredObjs.some(n=>/\.(?:o|obj)$/.test(n))&&restoredObjs.every(n=>!n.endsWith(staticExt)))
  const migratedBuild=buildTargets(b,2,['_hash_provider_package','demo_provider_package'])
  assert.equal(migratedBuild.compiled,0)
  assert.ok(migratedBuild.archives>=2)
  for(const rel of expectedProviders)assert.ok(fs.existsSync(path.join(b,rel)),'migrated missing '+rel)
  fs.renameSync(b,path.join(root,'migrated'))

  // Unix Makefiles generator restores a moved declared provider copy under parallel build
  if(process.platform!=='win32'){
    let hasMake=true
    try{execFileSync('make',['--version'],{stdio:'ignore'})}catch{hasMake=false}
    if(hasMake){
      const makeDir=path.join(root,'make-build')
      execFileSync('cmake',['-S',src,'-B',makeDir,'-G','Unix Makefiles','-DCMAKE_BUILD_TYPE=Release'])
      execFileSync('cmake',['--build',makeDir,'--parallel','5','--target','_hash_provider_package','demo_provider_package'])
      for(const rel of expectedProviders)assert.ok(fs.existsSync(path.join(makeDir,rel)),'make cold missing '+rel)
      const moved=path.join(makeDir,'bin/providers/rx_hash'+staticExt)
      fs.unlinkSync(moved)
      assert.ok(!fs.existsSync(moved))
      execFileSync('cmake',['--build',makeDir,'--parallel','5','--target','_hash_provider_package'])
      assert.ok(fs.existsSync(moved),'Unix Makefiles must repair missing bin/providers/rx_hash'+staticExt)

      const makeIndiv=path.join(root,'make-individual')
      execFileSync('cmake',['-S',src,'-B',makeIndiv,'-G','Unix Makefiles','-DCMAKE_BUILD_TYPE=Release'])
      execFileSync('cmake',['--build',makeIndiv,'--target','_hash','_hash_static'])
      assert.ok(fs.existsSync(path.join(makeIndiv,'bin/providers/rx_hash.rxplugin')))
      assert.ok(fs.existsSync(path.join(makeIndiv,'bin/providers/rx_hash'+staticExt)))
      assert.ok(fs.existsSync(path.join(makeIndiv,'bin/providers/rx_hash_static'+staticExt)))
    }
  }
})

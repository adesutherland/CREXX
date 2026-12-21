// Exercise graph policies using a real project and its normal toolchain.
const fs=require('node:fs'),p=require('node:path'),assert=require('node:assert/strict')
const {spawnSync}=require('node:child_process')
const args=process.argv.slice(2)
const get=name=>args[args.indexOf('--'+name)+1]
const mode=get('case'),exe=p.resolve(get('rxbuild')),root=args.includes('--source')?p.resolve(get('source')):p.resolve(__dirname,'../../..')
const graphs=p.join(root,'tools/rxbuild/graph')
const build=p.join(root,'.crexx-build')
const graph=p.join(graphs,mode,mode+'.graph.build')
function run(args,status=0,file=graph){
  const r=spawnSync(exe,[file,'--toolchain-dir',p.dirname(exe),...args],{cwd:root,encoding:'utf8',maxBuffer:32<<20})
  if(r.error)throw r.error
  const text=(r.stdout+r.stderr).replaceAll('\\','/')
  assert.equal(r.status,status,text.slice(-3000))
  return text
}
function expect(text,items){for(const q of items)assert(text.includes(q),q+' missing from '+text.slice(-2500))}
function built(text,output){assert(['built ','up to date '].some(s=>text.includes('RXBUILD: '+s+'.crexx-build/'+output)),text)}
if(['missing','blocked'].includes(mode)){
  const tmp=fs.mkdtempSync(p.join(require('node:os').tmpdir(),'rxbuild paths '))
  try{
    const parent=p.join(tmp,'new parent'),out=p.join(parent,'nested output').replaceAll('\\','/'),file=p.join(tmp,'plan.build')
    if(mode==='blocked')fs.writeFileSync(parent,'must survive')
    fs.writeFileSync(file,'COMPILE GRAMMAR OUTPUT_DIR = "'+out+'" SOURCE = "tools/rxbuild/no-such-grammar.levell" OUTPUT = "grammar";\n'+
      'COMPILE READER OUTPUT_DIR = "'+out+'" SOURCE = "missing.crexx" DEPENDS_ON = "grammar" OUTPUT = "reader";\n'+
      'RUN WORK_DIR = "'+out+'" PROGRAM = "reader" STDIN = "";\n')
    const r=spawnSync(exe,[file],{cwd:p.join(root,'tools/rxbuild'),encoding:'utf8'})
    const text=r.stdout+r.stderr
    assert(r.status&&text.length<20000,text.slice(-1500))
    if(mode==='blocked'){
      assert.equal(fs.readFileSync(parent,'utf8'),'must survive')
      expect(text,['RXBUILD: cannot create directory'])
    }else{
      assert(fs.statSync(out).isDirectory())
      assert.equal(p.resolve(/^BUILD GRAMMAR: (.+)$/m.exec(text)[1]),p.join(root,'tools/rxbuild/no-such-grammar.levell'))
    }
  }finally{fs.rmSync(tmp,{recursive:true})}
}else if(mode==='policy'){
  const out=p.join(graphs,'policy/output.dat')
  assert(!fs.existsSync(out),'existing policy output needs review')
  expect(run([]),['state=dry-run','would build','RXBUILD EXPLAIN:','RXBUILD TOOLCHAIN:'])
  assert(!fs.existsSync(out))
  run(['--no-dry-run'])
  assert(fs.statSync(out).isFile())
  fs.unlinkSync(out)
}else if(mode==='complex'){
  expect(run(['--rebuild','--verbose','--explain']),[...['frontend','backend','package'].map(s=>'RXBUILD: built .crexx-build/graph-complex-'+s+'.rxbin'),
    'RXBUILD DEMO: generated program executed','RXBUILD: ran .crexx-build/graph-complex-package.rxbin'])
  expect(run(['--show-graph','package']),['frontend.reader','backend.runtime','build_demo.crexx'])
}else if(mode==='groups'){
  const names=['one','sub/two','three','sub/four']
  expect(run(['--list-targets']),[...names.map(n=>'graph-groups/'+n+'.rxbin'),'@group/::programs'])
  const others=run(['--list-targets','others'])
  expect(others,['sub_one.rxbin'])
  assert.doesNotMatch(others,/sub_two\.rxbin|not_in_scope\.rxbin/)
  expect(run(['--show-graph','programs']),names.map(n=>'sources/'+n+'.crexx'))
  const dry=['--dry-run','--no-clean','--no-rebuild','programs']
  run(dry)
  expect(run(['--verbose',...dry]),['RXBUILD SCHEDULER: workers=6'])
  const actual=run(['--verbose','--jobs','4','programs'])
  expect(actual,['RXBUILD SCHEDULER: workers=4'])
  assert(!actual.includes('RXBUILD SCHEDULER: parallel wave')&&actual.split('RXBUILD: built ').length>=5)
  expect(run(['--show-dependencies','programs']),['graph-groups-rxpp'])
  const list=run(['--list-targets']),result=run(['--verbose','preprocessed'])
  for(const n of names.slice(0,2)){
    const base='graph-groups-rxpp/'+n
    expect(list,[base+'.rxbin']);built(result,base+'.rxbin')
    assert(fs.statSync(p.join(build,base+'.crexx')).isFile())
  }
}else if(mode==='command'){
  built(run(['--verbose','--explain']),'graph-command/output.dat')
  assert.deepEqual(fs.readFileSync(p.join(graphs,'command/source/input.dat')),fs.readFileSync(p.join(build,'graph-command/output.dat')))
  const tmp=fs.mkdtempSync(p.join(build,'graph-command-failure-'))
  try{
    const file=p.join(tmp,'failure.graph.build'),base=tmp.replaceAll('\\','/')
    fs.mkdirSync(p.join(tmp,'inputs'))
    for(const name of ['first.dat','second.dat'])fs.writeFileSync(p.join(tmp,'inputs',name),name+'\n')
    fs.writeFileSync(file,'SOURCES = FILES IN "'+base+'/inputs"\n RECURSIVE\n EXTENSION ".dat";\nRULE run_tool\n ACTION = "COMMAND"\nEND RULE;\n'+
      'BUILD_GROUP "failures"\n RULE = run_tool\n SOURCES = SOURCES\n OUTPUT_DIR = "'+base+'/outputs"\nEND BUILD_GROUP;\nDEFAULT_BUILD = failures;\n')
    expect(run(['--verbose','--jobs','2'],4,file),['RXBUILD: COMMAND requires an executable','RXBUILD SCHEDULER: parallel wave',
      'RXBUILD SCHEDULER: failure task=','target=','first.rxbin',' rc=4'])
  }finally{fs.rmSync(tmp,{recursive:true})}
}else throw Error('unknown case')
console.log('RXBUILD '+mode+' PASS')

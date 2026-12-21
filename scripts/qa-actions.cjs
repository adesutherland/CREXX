// The original generated Ninja file stays untouched. A build-local overlay
// imports only outputs for which all direct and transitive inputs still agree.
// Recipe text comes from Ninja after variable and response-file expansion.
const fs=require('node:fs'),path=require('node:path')
const {execFileSync,spawnSync}=require('node:child_process')
const {hash,profile}=require('./qa-plan.cjs')
const {safe,digest}=require('./qa-package.cjs')
const read=p=>fs.readFileSync(p,'utf8')
const slash=s=>s.replaceAll('\\','/')
function files(line){
  return line.replaceAll('$ ','\0').split(/\s+/).filter(Boolean).filter(s=>!s.startsWith('$')&&s!=='|')
    .map(s=>slash(s.replaceAll('\0',' ').replaceAll('$:',':').replaceAll('$$','$')))
}
function graph(build){
  const ninja=(...args)=>execFileSync('ninja',['-t',...args],{cwd:build,encoding:'utf8',maxBuffer:256<<20})
  const commands=new Map(JSON.parse(ninja('compdb','-x')).map(r=>[slash(r.output),r.command]))
  const headers=new Map()
  let deps
  for(const line of ninja('deps').split(/\r?\n/)){
    const match=line.match(/^(.+): #deps \d+, .* \(VALID\)$/)
    if(match){deps=[];headers.set(slash(match[1]),deps)}
    else if(line.startsWith('    ')&&deps)deps.push(slash(line.trim()))
    else deps=null
  }
  const text=read(path.join(build,'build.ninja'))
  const edges=new Map()
  for(const match of text.matchAll(/^build (.+?): ([^ \r\n]+)([^\r\n]*)(?:\r?\n  [^\r\n]*)*/gm)){
    const outs=files(match[1]),[main]=outs
    if(!main||match[2]==='phony'||match[2]==='RERUN_CMAKE'||!commands.get(main))continue
    const inputs=files(match[3].split('||')[0])
    // The input capture excludes the line terminator. Slicing the raw rule
    // at LF would leave a second CR before the original Windows CRLF.
    const order=match[3].indexOf(' || ')
    const node={outs,inputs,main,recipe:hash(commands.get(main)),rule:match[2],raw:match[0],
      declaration:match[1],orderOnly:order<0?'':match[3].slice(order)}
    for(const out of outs)edges.set(out,node)
  }
  return {edges,headers,text}
}
function storePath(dir,sha){
  if(!/^[0-9a-f]{64}$/.test(sha))throw Error('invalid object id')
  return path.join(dir,'objects',sha)
}
function toolchain(build){
  const config=JSON.parse(read(path.join(build,'qa-fixture-config.json')))
  const tools=Object.entries(config).filter(([k])=>/^CMAKE_(C|CXX)_COMPILER|^CMAKE_(SYSTEM|OSX)|^CREXX_QA_LLVM_VERSION/.test(k)).sort()
  const compilers=[config.CMAKE_C_COMPILER,config.CMAKE_CXX_COMPILER].map(file=>digest(file))
  return hash(JSON.stringify([profile(),process.arch,tools,compilers,process.env.ImageOS,digest(__filename)]))
}
function native(rule){return /^(?:C|CXX|ASM)_(?:COMPILER|STATIC_LIBRARY_LINKER)__/.test(rule)}
function internal(b,p){return slash(path.relative(b,path.resolve(b,p)))}
function isOutput(p){
  return !path.isAbsolute(p)&&!p.startsWith('../')&&!p.includes('/../')&&
    !/(?:^|\/)(?:build\.ninja|\.ninja_.*|CMakeCache.txt|cmake_install.cmake|CTestTestfile.cmake)$/.test(p)
}
function log(build){
  const file=path.join(build,'.ninja_log')
  return fs.existsSync(file)?read(file).trim().split(/\r?\n/).slice(1).map(r=>slash(r.split('\t')[3])):[]
}
function materialize(build,dir){
  dir=path.resolve(dir)
  const g=graph(build), imported={},valid=new Map(), seen=new Set()
  const file=path.join(dir,'actions.json')
  const db=fs.existsSync(file)?JSON.parse(read(file)):null
  const ready=db&&db.schema===1&&db.toolchain===toolchain(build)
  const fileHashes=new Map()
  function matches(input,sha){
    const key=path.resolve(build,input)
    if(!fileHashes.has(key))fileHashes.set(key,fs.statSync(key,{throwIfNoEntry:false})?.isFile()?digest(key):null)
    return sha&&fileHashes.get(key)===sha
  }
  function accept(edge){
    if(valid.has(edge))return valid.get(edge)
    valid.set(edge,false)
    const prior=db.actions[edge.main]
    if(!prior||prior.recipe!==edge.recipe||JSON.stringify(edge.outs)!==JSON.stringify(Object.keys(prior.outputs)))return false
    if(!edge.outs.every(isOutput)||JSON.stringify(prior.inputs)!==JSON.stringify(edge.inputs))return false
    for(const input of [...edge.inputs,...prior.headers]){
      const producer=g.edges.get(internal(build,input))
      if(producer&&producer!==edge){
        if(!accept(producer)||imported[producer.main].outputs[internal(build,input)].sha!==prior.files[input])return false
      }else if(!matches(input,prior.files[input]))return false
    }
    for(const [out,{sha}] of Object.entries(prior.outputs)){
      safe(out,seen)
      if(!matches(storePath(dir,sha),sha))throw Error('invalid cached bytes for '+out)
    }
    for(const [out,{sha,mode}] of Object.entries(prior.outputs)){
      const dst=path.join(build,out)
      if(fs.existsSync(dst))throw Error('expected a fresh build root for '+out)
      fs.mkdirSync(path.dirname(dst),{recursive:true})
      fs.copyFileSync(storePath(dir,sha),dst,fs.constants.COPYFILE_EXCL)
      fs.chmodSync(dst,mode)
    }
    valid.set(edge,true);imported[edge.main]=prior
    return true
  }
  const replace=new Map()
  if(ready)for(const edge of new Set(g.edges.values()))if(accept(edge)){
    // Model verified files as input files. Retain order-only dependencies
    // (including generated headers and runtime providers) for other consumers.
    replace.set(edge.raw,'build '+edge.declaration+': phony'+edge.orderOnly)
  }
  const overlay=g.text.replace(/^build (.+?): ([^ \r\n]+)([^\r\n]*)(?:\r?\n  [^\r\n]*)*/gm,raw=>replace.get(raw)??raw)
  fs.writeFileSync(path.join(build,'qa-import.ninja'),overlay)
  fs.writeFileSync(path.join(build,'qa-import.json'),JSON.stringify({imported,base:hash(g.text)}))
  return Object.keys(imported)
}
function capture(build,dir){
  const g=graph(build),actions={},fingerprints=new Map()
  const imported=JSON.parse(read(path.join(build,'qa-import.json'))).imported
  const executed=new Set(log(build))
  fs.mkdirSync(path.join(dir,'objects'),{recursive:true})
  for(const edge of new Set(g.edges.values())){
    const {main,recipe,outs,inputs,rule}=edge
    if(!native(rule)||!outs.every(isOutput)||(!executed.has(main)&&!imported[main]))continue
    const headers=g.headers.get(main)??imported[main]?.headers??[]
    if(rule.includes('_COMPILER__')&&!headers.length)continue
    const files={},outputs={}
    for(const input of new Set([...inputs,...headers])){
      const file=path.resolve(build,input)
      if(!fs.statSync(file,{throwIfNoEntry:false})?.isFile())continue
      if(!fingerprints.has(file))fingerprints.set(file,digest(file))
      files[input]=fingerprints.get(file)
    }
    if(new Set([...inputs,...headers]).size!==Object.keys(files).length)continue
    for(const out of outs){
      const file=path.join(build,out)
      if(!fs.lstatSync(file,{throwIfNoEntry:false})?.isFile())break
      const sha=digest(file),mode=fs.statSync(file).mode&511
      const target=storePath(dir,sha)
      if(!fs.existsSync(target))fs.copyFileSync(file,target)
      outputs[out]={sha,mode}
    }
    if(outs.length===Object.keys(outputs).length)actions[main]={recipe,inputs,headers,files,outputs}
  }
  if(!Object.keys(actions).length)throw Error('no native actions captured')
  fs.writeFileSync(path.join(dir,'actions.json'),JSON.stringify({schema:1,toolchain:toolchain(build),actions}))
  return Object.keys(actions)
}
function buildTargets(build,jobs,targets){
  const overlay=path.join(build,'qa-import.ninja')
  const meta=JSON.parse(read(path.join(build,'qa-import.json')))
  if(hash(read(path.join(build,'build.ninja')))!==meta.base)throw Error('build graph changed after restore')
  const before=log(build).length, start=Date.now()
  const r=spawnSync('ninja',['-C',build,'-f',overlay,'-j',String(jobs),...targets],{stdio:'inherit'})
  const actual=log(build).slice(before)
  const results={targets,seconds:Math.round((Date.now()-start)/1000),restoredNative:Object.keys(meta.imported).length,
    compiled:actual.filter(v=>/\.(obj|o)$/.test(v)).length,archives:actual.filter(v=>/\.(a|lib)$/.test(v)).length,
    bytecode:actual.filter(v=>/\.rxbin$/.test(v)&&!path.isAbsolute(v)).length}
  if(actual.some(n=>Object.hasOwn(meta.imported,n)))throw Error('imported output rebuilt')
  if(process.env.GITHUB_STEP_SUMMARY)fs.appendFileSync(process.env.GITHUB_STEP_SUMMARY,JSON.stringify(results)+'\n')
  console.log(results)
  if(r.status!==0)throw Error('build failed')
  return results
}
if(require.main===module){
  const [op,b,d,...targets]=process.argv.slice(2)
  if(op==='build')buildTargets(b,d,targets)
  else if(op==='prove'){
    const restored=JSON.parse(read(path.join(b,'qa-import.json'))).imported
    for(const name of ['rxbin','platform']){
      const pattern=new RegExp('(?:^|/)(?:lib)?'+name+'\\.(a|lib)$','i')
      if(!Object.keys(restored).some(n=>pattern.test(n)))throw Error('no authenticated archive for '+name)
    }
    const result=buildTargets(b,d,['rxbin','platform'])
    if(result.compiled||result.archives||result.bytecode)throw Error('foundation rebuilt')
  }
  else if(op==='restore'||op==='save')console.log(op,(op==='restore'?materialize:capture)(b,d).length,'native actions')
  else throw Error('unknown operation')
}
module.exports={materialize,capture,graph,buildTargets}

// The original generated Ninja file stays untouched. A build-local overlay
// imports only outputs for which all direct and transitive inputs still agree
// and every build-hook side effect is positively declared in Ninja outputs.
// Recipe text comes from Ninja after variable and response-file expansion.
const fs=require('node:fs'),path=require('node:path')
const {execFileSync,spawnSync}=require('node:child_process')
const {hash,profile}=require('./qa-plan.cjs')
const {safe,digest}=require('./qa-package.cjs')
const read=p=>fs.readFileSync(p,'utf8')
const slash=s=>s.replaceAll('\\','/')
const isWindowsPath=s=>/^[A-Za-z]:\//.test(s)
const isAbsPath=s=>s.startsWith('/')||isWindowsPath(s)
function normPath(p){
  const s=slash(p)
  if(isWindowsPath(s))return s.slice(0,2)+path.posix.normalize('/'+s.slice(2))
  return path.posix.normalize(s)
}
function joinPath(base,rel){
  const r=slash(rel)
  if(isAbsPath(r))return normPath(r)
  return normPath(slash(base)+'/'+r)
}
function canonPath(p,caseInsensitive=process.platform==='win32'){
  const n=normPath(p)
  return caseInsensitive||isWindowsPath(n)?n.toLowerCase():n
}
function relToBuild(build,target){
  const b=normPath(build).replace(/\/+$/,'')
  const t=isAbsPath(slash(target))?normPath(target):joinPath(b,target)
  const ci=process.platform==='win32'||isWindowsPath(b)||isWindowsPath(t)
  const bc=canonPath(b,ci),tc=canonPath(t,ci)
  if(tc===bc)return '.'
  if(tc.startsWith(bc+'/'))return t.slice(b.length+1)
  return '../'+t
}
function files(line){
  return line.replaceAll('$ ','\0').split(/\s+/).filter(Boolean).filter(s=>!s.startsWith('$')&&s!=='|')
    .map(s=>slash(s.replaceAll('\0',' ').replaceAll('$:',':').replaceAll('$$','$')))
}
function bindings(raw){
  const map=new Map()
  for(const m of raw.matchAll(/^\s{2}([A-Za-z0-9_]+)\s*=\s*(.*)$/gm))
    map.set(m[1],m[2].replace(/\r$/,'').trim())
  return map
}
function unwrapCmd(text){
  const trimmed=text.trim()
  const m=/^(?:"[^"]*cmd(?:\.exe)?"|\S*cmd(?:\.exe)?)\s+\/[cC]\s+"([\s\S]*)"$/.exec(trimmed)
  return m?m[1].trim():trimmed
}
function hasUnsafeShellSyntax(text){
  let quoted=false
  for(let i=0;i<text.length;i++){
    const ch=text[i]
    if(ch==='"'){quoted=!quoted;continue}
    if(quoted)continue
    if(ch==='<'||ch==='>'||ch==='|'||ch===';'||ch==='`'||ch==='\n'||ch==='\r')return true
    if(ch==='$'&&text[i+1]==='(')return true
  }
  return quoted
}
function tokenizeCommand(segment){
  const tokens=[]
  let cur='',quoted=false
  for(let i=0;i<segment.length;i++){
    const ch=segment[i]
    if(ch==='"'){quoted=!quoted;continue}
    if(!quoted&&/\s/.test(ch)){
      if(cur){tokens.push(cur);cur=''}
      continue
    }
    cur+=ch
  }
  if(quoted)return null
  if(cur)tokens.push(cur)
  return tokens
}
function isNoopHook(value){
  return !value||value===':'||/^cd\s+\.$/i.test(value)
}
function toolBase(exe){
  return path.posix.basename(slash(exe)).toLowerCase().replace(/\.exe$/,'')
}
function isOutput(p){
  return !path.isAbsolute(p)&&!isWindowsPath(p)&&p!=='.'&&!p.startsWith('../')&&!p.includes('/../')&&
    !/(?:^|\/)(?:build\.ninja|\.ninja_.*|CMakeCache\.txt|cmake_install\.cmake|CTestTestfile\.cmake)$/.test(p)
}
function isBuildDirectoryTarget(p){
  return p==='.'||isOutput(p)
}
function verifyHookChain(build,edge,hookText,declared,ci,allowArchiver){
  const body=unwrapCmd(hookText)
  if(hasUnsafeShellSyntax(body))return ['unverified shell syntax on '+edge.main]
  const segments=body.split(/\s+&&\s+/).map(s=>s.trim()).filter(Boolean)
  let cwd=normPath(build)
  const errors=[]
  for(const seg of segments){
    if(isNoopHook(seg))continue
    const tokens=tokenizeCommand(seg)
    if(!tokens||!tokens.length){errors.push('malformed command token on '+edge.main);continue}
    const head=tokens[0].toLowerCase()
    if(head==='cd'){
      const dirArg=tokens[1]?.toLowerCase()==='/d'?tokens[2]:tokens[1]
      const expectedLen=tokens[1]?.toLowerCase()==='/d'?3:2
      if(tokens.length!==expectedLen||!dirArg){errors.push('unverified cd hook on '+edge.main);continue}
      if(dirArg!=='.')cwd=joinPath(cwd,dirArg)
      continue
    }
    const base=toolBase(tokens[0])
    if(base==='cmake'){
      if(tokens[1]!=='-E'){errors.push('unverified cmake command on '+edge.main);continue}
      const op=tokens[2]
      if(op==='make_directory'&&tokens.length>=4){
        for(const dir of tokens.slice(3)){
          const rel=relToBuild(build,joinPath(cwd,dir))
          if(!isBuildDirectoryTarget(rel))errors.push('POST_BUILD directory escapes build root: '+rel+' on '+edge.main)
        }
        continue
      }
      if((op==='copy_if_different'||op==='copy')&&tokens.length===5){
        const dst=relToBuild(build,joinPath(cwd,tokens[4]))
        if(!isOutput(dst)||!declared.has(canonPath(dst,ci)))
          errors.push('undeclared POST_BUILD output '+dst+' on '+edge.main)
        continue
      }
      if(allowArchiver&&(op==='rm'||op==='remove')&&tokens.length>=4)continue
      if(allowArchiver&&op==='touch'&&tokens.length>=4){
        for(const target of tokens.slice(3)){
          const rel=relToBuild(build,joinPath(cwd,target))
          if(!declared.has(canonPath(rel,ci)))errors.push('undeclared touch output '+rel+' on '+edge.main)
        }
        continue
      }
      errors.push('unverified cmake -E '+(op||'unknown')+' on '+edge.main)
      continue
    }
    if(allowArchiver&&/^(?:(?:[a-z0-9_.-]+-)?(?:ar|ranlib)|llvm-(?:ar|ranlib)|lib|link)$/.test(base))continue
    errors.push('unverified side-effect command '+base+' on '+edge.main)
  }
  return errors
}
function sideEffectErrors(build,edge){
  const vars=bindings(edge.raw)
  const ci=process.platform==='win32'||isWindowsPath(slash(build))||edge.outs.some(isWindowsPath)
  const declared=new Set(edge.outs.map(o=>canonPath(relToBuild(build,o),ci)))
  const errors=[]
  for(const hook of ['PRE_BUILD','PRE_LINK']){
    if(!isNoopHook(vars.get(hook)))errors.push('unverified '+hook+' hook on '+edge.main)
  }
  const post=vars.get('POST_BUILD')
  if(!isNoopHook(post))errors.push(...verifyHookChain(build,edge,post,declared,ci,false))
  let cmd=edge.command||''
  if(edge.rule.includes('_STATIC_LIBRARY_LINKER__')&&post&&unwrapCmd(post)!==post){
    // CMake wraps both the archive rule and a multi-command POST_BUILD in
    // cmd.exe /C. Ninja substitutes the latter verbatim before the last quote.
    // Flatten only that exact, separately checked suffix. Keep all commands
    // and quotes around executable paths for the expanded rule audit.
    const body=unwrapCmd(cmd)
    if(body.endsWith(' && '+post))cmd=body.slice(0,-post.length)+unwrapCmd(post)
  }
  if(edge.rule.includes('_COMPILER__')){
    const body=unwrapCmd(cmd)
    if(hasUnsafeShellSyntax(body)||/\s+&&\s+/.test(body))
      errors.push('unverified chained compiler command on '+edge.main)
  }else if(edge.rule.includes('_STATIC_LIBRARY_LINKER__')&&cmd){
    // Also verify the expanded rule command itself so rules embedding side
    // effects without a POST_BUILD binding still fail closed.
    errors.push(...verifyHookChain(build,edge,cmd,declared,ci,true))
  }
  return errors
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
    const command=main?commands.get(main):null
    if(!main||match[2]==='phony'||match[2]==='RERUN_CMAKE'||!command)continue
    const inputs=files(match[3].split('||')[0])
    // The input capture excludes the line terminator. Slicing the raw rule
    // at LF would leave a second CR before the original Windows CRLF.
    const order=match[3].indexOf(' || ')
    const node={outs,inputs,main,command,recipe:hash(command),rule:match[2],raw:match[0],
      declaration:match[1],orderOnly:order<0?'':match[3].slice(order)}
    for(const out of outs)edges.set(out,node)
  }
  return {edges,headers,text}
}
function storePath(dir,sha){
  if(!/^[0-9a-f]{64}$/.test(sha))throw Error('invalid object id')
  return path.join(dir,'objects',sha)
}
// Bump when a previous capture cannot prove the required recipe, inputs,
// dependency discovery or output contract. Rendering the overlay is local.
const inputPolicy=1
// Schema 1 included the entire capture script in its toolchain hash.
// Admit only the reviewed 3649312e6 writer (LF and CRLF) under policy 1.
const legacyScripts=[
  '127633fddea9dec4f4cd9f260d8e8a78a8740f9c96a3b79f24c910d39af10cd9',
  '48fba354f503b79d6fb47445d2adc84c50774cfa7dc2f040b8cc764d1918ab26'
]
function toolchainInputs(build){
  const config=JSON.parse(read(path.join(build,'qa-fixture-config.json')))
  const tools=Object.entries(config).filter(([k])=>/^CMAKE_(C|CXX)_COMPILER|^CMAKE_(SYSTEM|OSX)|^CREXX_QA_LLVM_VERSION/.test(k)).sort()
  const compilers=[config.CMAKE_C_COMPILER,config.CMAKE_CXX_COMPILER].map(file=>digest(file))
  return [profile(),process.arch,tools,compilers,process.env.ImageOS]
}
function compatible(build,db){
  if(db.schema===2)return db.inputPolicy===inputPolicy&&db.toolchain===hash(JSON.stringify(toolchainInputs(build)))
  if(db.schema!==1||inputPolicy!==1||Object.hasOwn(db,'inputPolicy'))return false
  const inputs=toolchainInputs(build)
  return legacyScripts.some(script=>db.toolchain===hash(JSON.stringify([...inputs,script])))
}
function nativeRule(rule){
  return /^(?:C|CXX|ASM)_(?:COMPILER|STATIC_LIBRARY_LINKER)__/.test(rule)
}
function native(rule,headers){
  return nativeRule(rule)&&Array.isArray(headers)&&(!rule.includes('_COMPILER__')||headers.length>0)
}
function internal(b,p){return slash(path.relative(b,path.resolve(b,p)))}
function log(build){
  const file=path.join(build,'.ninja_log')
  return fs.existsSync(file)?read(file).trim().split(/\r?\n/).slice(1).map(r=>slash(r.split('\t')[3])):[]
}
function renderOverlay(text,edges,imported){
  const replace=new Map()
  for(const edge of new Set(edges.values())){
    if(Object.hasOwn(imported,edge.main)){
      // Model verified files as input files. Retain order-only dependencies
      // (including generated headers and runtime providers) for other consumers.
      replace.set(edge.raw,'build '+edge.declaration+': phony'+edge.orderOnly)
    }
  }
  return text.replace(/^build (.+?): ([^ \r\n]+)([^\r\n]*)(?:\r?\n  [^\r\n]*)*/gm,raw=>replace.get(raw)??raw)
}
function materialize(build,dir){
  dir=path.resolve(dir)
  const g=graph(build), imported={},valid=new Map(), seen=new Set()
  const file=path.join(dir,'actions.json')
  const db=fs.existsSync(file)?JSON.parse(read(file)):null
  const ready=db&&compatible(build,db)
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
    if(!prior||!native(edge.rule,prior.headers)||prior.recipe!==edge.recipe)return false
    if(sideEffectErrors(build,edge).length>0)return false
    if(JSON.stringify(edge.outs)!==JSON.stringify(Object.keys(prior.outputs)))return false
    if(!edge.outs.every(isOutput)||JSON.stringify(prior.inputs)!==JSON.stringify(edge.inputs))return false
    const inputs=new Set([...edge.inputs,...prior.headers])
    if(inputs.size!==Object.keys(prior.files).length)return false
    for(const input of inputs){
      const producer=g.edges.get(internal(build,input))
      if(producer&&producer!==edge){
        if(!accept(producer)||imported[producer.main].outputs[internal(build,input)].sha!==prior.files[input])return false
      }else if(!matches(input,prior.files[input]))return false
    }
    for(const [out,{sha,mode}] of Object.entries(prior.outputs)){
      safe(out,seen)
      if(!Number.isInteger(mode)||mode<0||mode>0o777)throw Error('invalid cached mode for '+out)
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
  if(ready)for(const edge of new Set(g.edges.values()))accept(edge)
  const overlay=renderOverlay(g.text,g.edges,imported)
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
    const headers=g.headers.get(main)??imported[main]?.headers??[]
    if(!native(rule,headers)||!outs.every(isOutput)||(!executed.has(main)&&!imported[main]))continue
    if(sideEffectErrors(build,edge).length>0)continue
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
  const toolchain=hash(JSON.stringify(toolchainInputs(build)))
  fs.writeFileSync(path.join(dir,'actions.json'),JSON.stringify({schema:2,inputPolicy,toolchain,actions}))
  return Object.keys(actions)
}
function verifyImportedOutputs(build,imported){
  for(const action of Object.values(imported)){
    for(const [out,{sha}] of Object.entries(action.outputs)){
      const file=path.join(build,out)
      if(!fs.lstatSync(file,{throwIfNoEntry:false})?.isFile())
        throw Error('missing imported output '+out)
      if(digest(file)!==sha)
        throw Error('modified imported output '+out)
    }
  }
}
function buildTargets(build,jobs,targets){
  const overlay=path.join(build,'qa-import.ninja')
  const meta=JSON.parse(read(path.join(build,'qa-import.json')))
  if(hash(read(path.join(build,'build.ninja')))!==meta.base)throw Error('build graph changed after restore')
  verifyImportedOutputs(build,meta.imported)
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
  verifyImportedOutputs(build,meta.imported)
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
module.exports={
  materialize,capture,graph,buildTargets,nativeRule,sideEffectErrors,bindings,
  slash,isWindowsPath,isAbsPath,normPath,joinPath,canonPath,relToBuild,
  unwrapCmd,hasUnsafeShellSyntax,tokenizeCommand,isNoopHook,toolBase,isOutput
}

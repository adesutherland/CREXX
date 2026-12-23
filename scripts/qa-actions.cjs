// The original generated Ninja file stays untouched. A build-local overlay
// imports only outputs for which all direct and transitive inputs still agree
// and every build-hook side effect is positively declared in Ninja outputs.
// Recipe text comes from Ninja after variable and response-file expansion.
const fs=require('node:fs'),path=require('node:path')
const {execFileSync,spawnSync}=require('node:child_process')
const {isDeepStrictEqual:equal}=require('node:util')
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
function verifyHookChain(build,edge,hookText,declared,ci,{allowArchiver=false,allowDynamicLinkerHooks=false}={}){
  const body=unwrapCmd(hookText)
  if(hasUnsafeShellSyntax(body))return ['unverified shell syntax on '+edge.main]
  const segments=body.split(/\s+&&\s+/).map(s=>s.trim()).filter(Boolean)
  let cwd=normPath(build)
  const mainRel=canonPath(relToBuild(build,edge.main),ci)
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
      if(tokens[1]==='-E'){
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
        if((allowArchiver||allowDynamicLinkerHooks)&&(op==='rm'||op==='remove')&&tokens.length>=4)continue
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
      errors.push('unverified cmake command on '+edge.main)
      continue
    }
    if(allowDynamicLinkerHooks&&(base==='rxpa-contract'||base==='crexx-host-rxpa-contract')){
      const oIdx=tokens.indexOf('-o')
      if(oIdx>0&&oIdx+1<tokens.length){
        const dst=relToBuild(build,joinPath(cwd,tokens[oIdx+1]))
        if(isOutput(dst)&&declared.has(canonPath(dst,ci)))continue
      }
      errors.push('undeclared rxpa-contract output on '+edge.main)
      continue
    }
    if(allowDynamicLinkerHooks&&/^(?:[a-z0-9_.-]+-)?strip$/.test(base)&&tokens.length>=2){
      const stripped=canonPath(relToBuild(build,joinPath(cwd,tokens[tokens.length-1])),ci)
      if(stripped===mainRel)continue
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
  if(!isNoopHook(post))errors.push(...verifyHookChain(build,edge,post,declared,ci))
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
    errors.push(...verifyHookChain(build,edge,cmd,declared,ci,{allowArchiver:true}))
  }
  return errors
}
const GRAPH_STATE=new WeakMap()
function graphState(g){
  if(!g)return null
  let st=GRAPH_STATE.get(g)
  if(!st){
    st={real:new Map(),phony:new Map(),phonyList:new Map(),analysis:new Map(),dirs:new Map()}
    GRAPH_STATE.set(g,st)
  }
  return st
}
function realPath(target,cache=null){
  const resolved=path.resolve(target)
  if(cache?.has(resolved))return cache.get(resolved)
  const trail=[]
  let cur=resolved
  while(true){
    if(cache?.has(cur)){
      const base=cache.get(cur)
      const out=trail.length?path.join(base,...trail):base
      cache.set(resolved,out)
      return out
    }
    if(fs.existsSync(cur))break
    const parent=path.dirname(cur)
    if(parent===cur)return resolved
    trail.unshift(path.basename(cur))
    cur=parent
  }
  const phys=fs.realpathSync.native(cur)
  if(cache)cache.set(cur,phys)
  const out=trail.length?path.join(phys,...trail):phys
  if(cache)cache.set(resolved,out)
  return out
}
function lemonTemplateOutput(build,edge){
  const vars=bindings(edge.raw)
  const ci=process.platform==='win32'||isWindowsPath(slash(build))||edge.outs.some(isWindowsPath)
  const mainRel=canonPath(relToBuild(build,edge.main),ci)
  if(!/^third_party\/lemon\/lemon(?:\.exe)?$/.test(mainRel))return null
  for(const hook of ['PRE_BUILD','PRE_LINK']){
    const hookText=vars.get(hook)
    if(isNoopHook(hookText))continue
    let cwd=normPath(build),matched=false
    const segs=unwrapCmd(hookText).split(/\s+&&\s+/).map(s=>s.trim()).filter(Boolean)
    for(const seg of segs){
      if(isNoopHook(seg))continue
      const tokens=tokenizeCommand(seg)
      if(!tokens||!tokens.length)return null
      if(tokens[0].toLowerCase()==='cd'){
        const dirArg=tokens[1]?.toLowerCase()==='/d'?tokens[2]:tokens[1]
        if((tokens.length!==(tokens[1]?.toLowerCase()==='/d'?3:2))||!dirArg)return null
        if(dirArg!=='.')cwd=joinPath(cwd,dirArg)
        continue
      }
      if(toolBase(tokens[0])==='cmake'&&tokens[1]==='-E'&&(tokens[2]==='copy'||tokens[2]==='copy_if_different')&&tokens.length===5){
        const dst=relToBuild(build,joinPath(cwd,tokens[4]))
        const src=canonPath(joinPath(cwd,tokens[3]),ci)
        if(canonPath(dst,ci)==='third_party/lemon/lempar.c'&&/\/third_party\/lemon\/lempar\.c$/.test(src)&&
           edge.inputs.some(inp=>canonPath(joinPath(build,inp),ci)===src)){
          matched=true
          continue
        }
      }
      return null
    }
    if(matched)return 'third_party/lemon/lempar.c'
  }
  return null
}
function effectiveEdgeOutputs(build,edge){
  const extra=linkerRule(edge.rule)?lemonTemplateOutput(build,edge):null
  return extra&&!edge.outs.includes(extra)?[...edge.outs,extra]:edge.outs
}
function linkerSideEffectErrors(build,edge){
  const vars=bindings(edge.raw)
  const ci=process.platform==='win32'||isWindowsPath(slash(build))||edge.outs.some(isWindowsPath)
  const declared=new Set(effectiveEdgeOutputs(build,edge).map(o=>canonPath(relToBuild(build,o),ci)))
  const allowLemonPre=Boolean(lemonTemplateOutput(build,edge))
  const errors=[]
  for(const hook of ['PRE_BUILD','PRE_LINK']){
    if(!isNoopHook(vars.get(hook))&&!allowLemonPre)errors.push('unverified '+hook+' hook on '+edge.main)
  }
  const post=vars.get('POST_BUILD')
  if(!isNoopHook(post))errors.push(...verifyHookChain(build,edge,post,declared,ci,{allowDynamicLinkerHooks:true}))
  return errors
}
function graph(build){
  const ninja=(...args)=>execFileSync('ninja',['-t',...args],{cwd:build,encoding:'utf8',maxBuffer:256<<20})
  const commands=new Map(JSON.parse(ninja('compdb','-x')).map(r=>[slash(r.output),r.command]))
  const headers=new Map()
  let deps
  for(const line of ninja('deps').split(/\r?\n/)){
    const match=line.match(/^(.+): #deps (\d+), .* \(VALID\)$/)
    if(match)deps={name:slash(match[1]),count:Number(match[2]),files:[]}
    else if(line.startsWith('    ')&&deps)deps.files.push(slash(line.trim()))
    else deps=null
    if(deps&&deps.files.length===deps.count)headers.set(deps.name,deps.files)
  }
  const text=read(path.join(build,'build.ninja'))
  const edges=new Map(), phonies=new Map()
  for(const match of text.matchAll(/^build (.+?): ([^ \r\n]+)([^\r\n]*)(?:\r?\n  [^\r\n]*)*/gm)){
    const outs=files(match[1]),[main]=outs
    if(!main||match[2]==='RERUN_CMAKE')continue
    if(match[2]==='phony'){
      const targetList=files(match[3].replaceAll('||',' '))
      for(const out of outs)phonies.set(out,targetList)
      continue
    }
    const command=commands.get(main)
    if(!command)continue
    const [explicitPart,orderPart='']=match[3].split('||')
    const inputs=files(explicitPart)
    const orderInputs=files(orderPart)
    // The input capture excludes the line terminator. Slicing the raw rule
    // at LF would leave a second CR before the original Windows CRLF.
    const order=match[3].indexOf(' || ')
    const node={outs,inputs,orderInputs,main,command,recipe:hash(command),rule:match[2],raw:match[0],
      declaration:match[1],orderOnly:order<0?'':match[3].slice(order)}
    for(const out of outs)edges.set(out,node)
  }
  return {edges,phonies,headers,text}
}
function storePath(dir,sha){
  if(!/^[0-9a-f]{64}$/.test(sha))throw Error('invalid object id')
  return path.join(dir,'objects',sha)
}
// Policy 2 extends authenticated action replay to verified dynamic/executable
// linkers and deterministic build-artifact producers while still admitting
// reviewed Policy 1 and Schema 1 compile/archive captures.
const inputPolicy=2
const legacyScripts=[
  '127633fddea9dec4f4cd9f260d8e8a78a8740f9c96a3b79f24c910d39af10cd9',
  '48fba354f503b79d6fb47445d2adc84c50774cfa7dc2f040b8cc764d1918ab26'
]
function toolchainInputs(build){
  const config=JSON.parse(read(path.join(build,'qa-fixture-config.json')))
  const tools=Object.entries(config).filter(([k])=>/^CMAKE_(C|CXX)_COMPILER|^CMAKE_(SYSTEM|OSX)|^CREXX_QA_LLVM_VERSION/.test(k)).sort()
  const compilers=[config.CMAKE_C_COMPILER,config.CMAKE_CXX_COMPILER].filter(Boolean).map(file=>digest(file))
  return [profile(),process.arch,tools,compilers,process.env.ImageOS]
}
function compatibilityError(build,db){
  if(!db)return 'missing actions.json'
  if(db.schema===2){
    if(db.inputPolicy!==inputPolicy&&db.inputPolicy!==1)
      return `unsupported actions.json inputPolicy ${db.inputPolicy} (expected 1 or ${inputPolicy})`
    const curInputs=toolchainInputs(build),curHash=hash(JSON.stringify(curInputs))
    if(db.toolchain!==curHash)
      return `toolchain mismatch (cached=${db.toolchain}, current=${curHash}, profile=${curInputs[0]}, arch=${curInputs[1]}, ImageOS=${curInputs[4]||''})`
    return null
  }
  if(db.schema!==1||Object.hasOwn(db,'inputPolicy'))return `unsupported actions.json schema ${db.schema}`
  const inputs=toolchainInputs(build)
  return legacyScripts.some(script=>db.toolchain===hash(JSON.stringify([...inputs,script])))
    ?null:`legacy schema 1 toolchain mismatch (cached=${db.toolchain})`
}
function compatible(build,db){
  return compatibilityError(build,db)===null
}
function nativeRule(rule){
  return /^(?:C|CXX|ASM|RC)_(?:COMPILER|STATIC_LIBRARY_LINKER)__/.test(rule)
}
function linkerRule(rule){
  return /_(?:EXECUTABLE|SHARED_LIBRARY|MODULE_LIBRARY)_LINKER__/.test(rule)
}

const KNOWN_PRODUCERS=new Set([
  'rxc','rxc-b','rxc-c','rxc-boot','rxc-c-legacy','rxas','rxas-boot','rxlink','rxdas',
  'rxlang','rxcpack','rxforge','rxpp','rxbvm','rxtvm','rxvm','crexx','crexx-import-image',
  'crexx-contract','rxpa-contract','crexx-provider-package','llrxascataloggen','lemon','re2c'
])
const FORBIDDEN_TOOLS=new Set(['ctest','git','gh','oras','curl','wget','python','python3'])

function stripProducerPrefix(name){
  return name.replace(/^crexx-(?:host|qa)-/,'')
}
function isCacheableArtifactPath(p){
  return isOutput(p)&&!/^CMakeFiles\//.test(p)
}
function splitCustomChain(rawText){
  const body=unwrapCmd(rawText||'')
  const segments=[]
  let cur='',quoted=false
  for(let i=0;i<body.length;i++){
    const ch=body[i]
    if(ch==='"'){quoted=!quoted;cur+=ch;continue}
    if(!quoted){
      if(ch==='\n'||ch==='\r'||ch==='`'||ch===';'||ch==='|'||ch==='<')return null
      if(ch==='$'&&body[i+1]==='(')return null
      if(ch==='>'&&body[i+1]==='>')return null
      if(ch==='&'&&body[i+1]==='&'&&(i===0||/\s/.test(body[i-1]))&&/\s/.test(body[i+2]||'')){
        if(cur.trim())segments.push(cur.trim())
        cur=''
        i++
        continue
      }
    }
    cur+=ch
  }
  if(quoted)return null
  if(cur.trim())segments.push(cur.trim())
  const parsed=[]
  for(const rawSeg of segments){
    const seg=unwrapCmd(rawSeg)
    if(isNoopHook(seg))continue
    let mainPart=seg,redirPart=null,q=false
    for(let i=0;i<seg.length;i++){
      const ch=seg[i]
      if(ch==='"'){q=!q;continue}
      if(!q&&ch==='>'){
        if(redirPart!==null)return null
        mainPart=seg.slice(0,i).trim()
        redirPart=seg.slice(i+1).trim()
      }
    }
    if(q)return null
    const tokens=tokenizeCommand(mainPart)
    if(!tokens||!tokens.length)return null
    let redir=null
    if(redirPart!==null){
      const rToks=tokenizeCommand(redirPart)
      if(!rToks||rToks.length!==1)return null
      redir=rToks[0]
    }
    parsed.push({tokens,redir,raw:seg})
  }
  return parsed
}

function forgeCacheHit(tokens,segCwd){
  // tokens: [nodeExe, ...nodeFlags, qaForgeScript, buildDir, importDir, toolExe, ...args]
  const scriptIdx=tokens.findIndex((t,i)=>i>0&&!t.startsWith('-'))
  if(scriptIdx<0||tokens.length<scriptIdx+5)return false
  const buildArg=joinPath(segCwd,tokens[scriptIdx+1])
  const impArg=joinPath(segCwd,tokens[scriptIdx+2])
  const toolExe=joinPath(segCwd,tokens[scriptIdx+3])
  const args=tokens.slice(scriptIdx+4)
  if(!args.includes('-o')||!fs.statSync(toolExe,{throwIfNoEntry:false})?.isFile())return false
  const target=args.find(v=>v.startsWith('--target='))?.slice(9)??
    (args.includes('--target')?args[args.indexOf('--target')+1]:'native')
  const x64=process.arch==='x64'&&!['wasm','wasi','wasm32'].includes(target)
  const cpu=x64?'x86-64':'host'
  const oValIdx=args.indexOf('-o')+1
  const items=[]
  for(let i=0;i<args.length;i++){
    if(i===oValIdx)continue
    const arg=args[i]
    if(arg.endsWith('.rxbin')){
      const rxPath=joinPath(segCwd,arg)
      if(!fs.statSync(rxPath,{throwIfNoEntry:false})?.isFile())return false
      items.push([path.posix.basename(slash(arg)),digest(rxPath)])
    }else{
      items.push(slash(arg).replaceAll(slash(buildArg)+'/','<build>/'))
    }
  }
  const fp=hash(JSON.stringify([cpu,digest(toolExe),...items]))+'.o'
  return fs.statSync(path.join(impArg,'forge','objects',fp),{throwIfNoEntry:false})?.isFile()===true
}

function parseImportDirs(build,command,segCwdBase){
  const sourceDirs=[],buildDirs=[]
  const cmd=(command||'').replaceAll('\\;',';')
  const segments=splitCustomChain(cmd)
  if(!segments)return {sourceDirs,buildDirs}
  let cwd=normPath(segCwdBase||build)
  for(const {tokens} of segments){
    if(tokens[0].toLowerCase()==='cd'){
      const d=tokens[1]?.toLowerCase()==='/d'?tokens[2]:tokens[1]
      if(d&&d!=='.')cwd=joinPath(cwd,d)
      continue
    }
    let segCwd=cwd,inner=tokens
    while(inner.length>=3&&toolBase(inner[0])==='cmake'&&inner[1]==='-E'){
      if(inner[2]==='chdir'&&inner.length>=4){
        if(inner[3]!=='.')segCwd=joinPath(segCwd,inner[3])
        inner=inner.slice(4)
      }else if(inner[2]==='env'){
        let idx=3
        while(idx<inner.length&&(inner[idx].startsWith('--unset=')||/^[A-Za-z_][A-Za-z0-9_]*=/.test(inner[idx])))idx++
        if(inner[idx]==='--')idx++
        inner=inner.slice(idx)
      }else break
    }
    for(let i=1;i<inner.length;i++){
      if(inner[i]==='-i'&&i+1<inner.length){
        for(const part of inner[++i].split(';').filter(Boolean)){
          const abs=joinPath(segCwd,part)
          const rel=relToBuild(build,abs)
          if(isOutput(rel)||rel==='.')buildDirs.push(rel)
          else sourceDirs.push(abs)
        }
      }
    }
  }
  return {sourceDirs:[...new Set(sourceDirs)],buildDirs:[...new Set(buildDirs)]}
}

function analyzeCustomEdge(build,edge,g=null){
  const st=graphState(g)
  if(st&&build){
    const hit=st.analysis.get(edge)
    if(hit)return hit
  }
  const rCache=st?.real||null
  const effectiveBuild=build||'.'
  const ci=process.platform==='win32'||isWindowsPath(slash(effectiveBuild))||(edge.outs||[]).some(isWindowsPath)
  const declaredOuts=new Set((edge.outs||[]).map(o=>canonPath(relToBuild(effectiveBuild,o),ci)))
  const segments=splitCustomChain(edge.command||'')
  if(!segments||!segments.length){
    return {kind:'bytecode',cacheable:false,requiredFiles:[],extraMetaFiles:[],importDirs:{sourceDirs:[],buildDirs:[]}}
  }
  let cwd=normPath(effectiveBuild)
  let hasProducer=false,admission=false,cacheable=Boolean(edge.inputs&&edge.inputs.length)&&edge.outs.every(isCacheableArtifactPath)
  const stagedWrites=new Set()
  const requiredFiles=new Set()
  const extraMetaFiles=new Set()
  const pendingCatTargets=new Set()
  const publishedTargets=new Set()

  const addReq=p=>{
    if(!p)return
    const resolved=joinPath(effectiveBuild,p)
    const rel=relToBuild(effectiveBuild,resolved)
    const c=canonPath(rel,ci)
    if(!stagedWrites.has(c)&&!declaredOuts.has(c))requiredFiles.add(resolved)
  }

  for(const {tokens,redir} of segments){
    if(tokens[0].toLowerCase()==='cd'){
      const isWinD=tokens[1]?.toLowerCase()==='/d'
      const dirArg=isWinD?tokens[2]:tokens[1]
      if(redir||tokens.length!==(isWinD?3:2)||!dirArg){hasProducer=true;cacheable=false;continue}
      if(dirArg!=='.')cwd=joinPath(cwd,dirArg)
      continue
    }
    let segCwd=cwd,inner=tokens
    while(inner.length>=3&&toolBase(inner[0])==='cmake'&&inner[1]==='-E'&&(inner[2]==='chdir'||inner[2]==='env')){
      if(inner[2]==='chdir'){
        if(inner.length<4){inner=[];break}
        if(inner[3]!=='.')segCwd=joinPath(segCwd,inner[3])
        inner=inner.slice(4)
      }else{
        let idx=3
        while(idx<inner.length&&(inner[idx].startsWith('--unset=')||/^[A-Za-z_][A-Za-z0-9_]*=/.test(inner[idx])))idx++
        if(inner[idx]==='--')idx++
        inner=inner.slice(idx)
      }
    }
    if(!inner.length){hasProducer=true;cacheable=false;continue}
    const base=toolBase(inner[0])
    const stripped=stripProducerPrefix(base)
    // This exact admission runs the existing images on the receiving VMs.
    // Run it on every host. The separate "verify" path compiles a consumer.
    if(!redir&&(base==='node'||base==='crexx-qa')&&inner.length===9&&(joinPath(segCwd,inner[1]).endsWith('/scripts/qa-portable.mjs')||joinPath(segCwd,inner[1]).endsWith('/scripts/qa_portable.crexx'))&&
        inner[2]==='admit'&&inner[3]==='--input'&&inner[5]==='--digest'&&
        /^[0-9a-f]{64}$/.test(inner[6])&&inner[7]==='--build'&&
        canonPath(joinPath(segCwd,inner[8]),ci)===canonPath(effectiveBuild,ci)&&
        declaredOuts.size===1&&declaredOuts.has('portable-'+inner[6]+'.stamp')){
      admission=true
      cacheable=false
      continue
    }
    if(FORBIDDEN_TOOLS.has(stripped)||/^python3?\./.test(stripped)||
       inner.some(t=>t==='--install'||t==='--build'||/qa-(?:runtime-audit|compiler-inputs|audit-inputs|preflight|retention|reuse)/.test(t))){
      hasProducer=true;cacheable=false;continue
    }

    if(base==='cmake'){
      if(inner[1]==='-E'){
        const op=inner[2]
        if(op==='cat'){
          hasProducer=true
          if(!redir||inner.length<4){cacheable=false;continue}
          const redirAbs=joinPath(segCwd,redir),redirRel=relToBuild(effectiveBuild,redirAbs),redirCanon=canonPath(redirRel,ci)
          if(!isOutput(redirRel)){cacheable=false;continue}
          for(const opnd of inner.slice(3))addReq(joinPath(segCwd,opnd))
          stagedWrites.add(redirCanon)
          if(!declaredOuts.has(redirCanon))pendingCatTargets.add(redirCanon)
          continue
        }
        if(redir){hasProducer=true;cacheable=false;continue}
        if(op==='make_directory'&&inner.length>=4){
          for(const d of inner.slice(3)){
            if(!isBuildDirectoryTarget(relToBuild(effectiveBuild,joinPath(segCwd,d))))cacheable=false
          }
          continue
        }
        if((op==='copy'||op==='copy_if_different')&&inner.length>=5){
          const dstAbs=joinPath(segCwd,inner[inner.length-1]),dstRel=relToBuild(effectiveBuild,dstAbs)
          if(!isOutput(dstRel)){cacheable=false;continue}
          for(const srcArg of inner.slice(3,-1))addReq(joinPath(segCwd,srcArg))
          stagedWrites.add(canonPath(dstRel,ci))
          continue
        }
        if(op==='touch'&&inner.length>=4){
          for(const t of inner.slice(3)){
            const rel=relToBuild(effectiveBuild,joinPath(segCwd,t))
            if(!isOutput(rel)||!declaredOuts.has(canonPath(rel,ci)))cacheable=false
          }
          continue
        }
        if(op==='compare_files'&&inner.length===5){
          addReq(joinPath(segCwd,inner[3]));addReq(joinPath(segCwd,inner[4]))
          continue
        }
        if(op==='rename'&&inner.length===5){
          const srcRel=relToBuild(effectiveBuild,joinPath(segCwd,inner[3]))
          const dstRel=relToBuild(effectiveBuild,joinPath(segCwd,inner[4]))
          if(!isOutput(srcRel)||!isOutput(dstRel)||!declaredOuts.has(canonPath(dstRel,ci)))cacheable=false
          else stagedWrites.add(canonPath(dstRel,ci))
          continue
        }
        if((op==='rm'||op==='remove')&&inner.length>=4){
          for(const arg of inner.slice(3)){
            if(arg==='-f')continue
            if(arg.startsWith('-'))cacheable=false
            else if(!isOutput(relToBuild(effectiveBuild,joinPath(segCwd,arg))))cacheable=false
          }
          continue
        }
        if(op==='create_symlink'&&inner.length===5){
          cacheable=false
          continue
        }
        if(op==='true'&&inner.length===3)continue
        hasProducer=true;cacheable=false;continue
      }

      // Verify `cmake [-DKEY=VAL ...] -P <script>` against explicit static allowlist
      if(redir){hasProducer=true;cacheable=false;continue}
      const pIdx=inner.indexOf('-P')
      if(pIdx<1||pIdx!==inner.length-2||inner.slice(1,pIdx).some(t=>!t.startsWith('-D'))){
        hasProducer=true;cacheable=false;continue
      }
      const defs={}
      for(const tok of inner.slice(1,pIdx)){
        const eq=tok.indexOf('=')
        if(eq<3){cacheable=false;continue}
        defs[tok.slice(2,eq)]=tok.slice(eq+1)
      }
      const scriptAbs=joinPath(segCwd,inner[pIdx+1])
      const scriptRel=relToBuild(effectiveBuild,scriptAbs)
      // This step always resolves and stages the current SDK DLLs. Never
      // cache the machine-specific paths written into its install inventory.
      if(scriptAbs.endsWith('/interpreter/jit/StageMinGWRuntime.cmake')&&
          defs.backend&&defs.objdump&&defs.llvm_bin&&defs.compiler_bin&&defs.inventory&&
          declaredOuts.has(canonPath(relToBuild(effectiveBuild,joinPath(segCwd,defs.inventory)),ci))){
        cacheable=false
        continue
      }
      if(scriptAbs.endsWith('/cmake/CrexxPublish.cmake')){
        if(!defs.INPUT||!defs.OUTPUT){cacheable=false;continue}
        const inRel=relToBuild(effectiveBuild,joinPath(segCwd,defs.INPUT)),inCanon=canonPath(inRel,ci)
        const outRel=relToBuild(effectiveBuild,joinPath(segCwd,defs.OUTPUT)),outCanon=canonPath(outRel,ci)
        if(!declaredOuts.has(outCanon))cacheable=false
        if(!stagedWrites.has(inCanon))addReq(joinPath(segCwd,defs.INPUT))
        publishedTargets.add(inCanon)
        stagedWrites.add(outCanon)
        extraMetaFiles.add(scriptAbs)
        continue
      }
      if(scriptAbs.endsWith('/compiler/CheckSharedTokens.cmake')){
        if(!defs.SHARED||!defs.GENERATED){cacheable=false;continue}
        addReq(joinPath(segCwd,defs.SHARED))
        const genCanon=canonPath(relToBuild(effectiveBuild,joinPath(segCwd,defs.GENERATED)),ci)
        if(!declaredOuts.has(genCanon)&&!stagedWrites.has(genCanon))cacheable=false
        extraMetaFiles.add(scriptAbs)
        continue
      }
      if(isOutput(scriptRel)&&scriptRel.endsWith('-prune.cmake')){
        if(build){
          const diskScript=path.resolve(build,scriptRel)
          const txt=fs.statSync(diskScript,{throwIfNoEntry:false})?.isFile()?read(diskScript):''
          if(!/^file\(REMOVE \[==\[[^\r\n\]]+\]==\]\)\r?\n?$/.test(txt))cacheable=false
          else extraMetaFiles.add(normPath(diskScript))
        }
        continue
      }
      // Producer CMake scripts
      hasProducer=true
      addReq(scriptAbs)
      if(scriptAbs.endsWith('/langtools/cmake/generate.cmake')){
        if(!defs.SPEC||!defs.OUTPUT||!(defs.LEVEL_L||(defs.LEVEL_L_VM&&defs.LEVEL_L_BYTECODE))){cacheable=false;continue}
        addReq(joinPath(segCwd,defs.SPEC))
        if(defs.LEVEL_L)addReq(joinPath(segCwd,defs.LEVEL_L))
        if(defs.LEVEL_L_VM)addReq(joinPath(segCwd,defs.LEVEL_L_VM))
        if(defs.LEVEL_L_BYTECODE)addReq(joinPath(segCwd,defs.LEVEL_L_BYTECODE))
        if(defs.GENERATOR_IDENTITY)addReq(joinPath(segCwd,defs.GENERATOR_IDENTITY))
        const outRel=relToBuild(effectiveBuild,joinPath(segCwd,defs.OUTPUT))
        if(!isOutput(outRel))cacheable=false
        else stagedWrites.add(canonPath(outRel,ci))
        continue
      }
      if(scriptAbs.endsWith('/langtools/bootstrap/prepare-front.cmake')){
        if(!defs.SOURCE||!defs.OUTPUT){cacheable=false;continue}
        addReq(joinPath(segCwd,defs.SOURCE))
        if(defs.SEED&&!/^(?:OFF|0|FALSE|NO|N)$/i.test(defs.SEED)){
          if(!defs.SEED_SOURCE)cacheable=false
          else addReq(joinPath(segCwd,defs.SEED_SOURCE))
        }
        const outCanon=canonPath(relToBuild(effectiveBuild,joinPath(segCwd,defs.OUTPUT)),ci)
        if(!declaredOuts.has(outCanon))cacheable=false
        stagedWrites.add(outCanon)
        continue
      }
      if(scriptAbs.endsWith('/langtools/cmake/prepare-generator.cmake')){
        const reqKeys=['ROOT','LIBRARY','SDK','COMPILER','ASSEMBLER','LINKER','VM','FLAGS','OUTPUT']
        if(reqKeys.some(k=>!defs[k])){cacheable=false;continue}
        for(const k of ['LIBRARY','SDK','COMPILER','ASSEMBLER','LINKER','VM','FLAGS'])addReq(joinPath(segCwd,defs[k]))
        if(defs.LINKER_PAYLOAD)extraMetaFiles.add(joinPath(segCwd,defs.LINKER_PAYLOAD))
        if(!defs.BYTECODE_ONLY&&defs.RXCPACK)addReq(joinPath(segCwd,defs.RXCPACK))
        const outAbs=joinPath(segCwd,defs.OUTPUT)
        const idAbs=path.posix.dirname(outAbs)+'/generator.identity'
        const outCanon=canonPath(relToBuild(effectiveBuild,outAbs),ci)
        const idCanon=canonPath(relToBuild(effectiveBuild,idAbs),ci)
        if(!declaredOuts.has(outCanon)||!declaredOuts.has(idCanon))cacheable=false
        stagedWrites.add(outCanon);stagedWrites.add(idCanon)
        continue
      }
      if(scriptAbs.endsWith('/lib/ui/contracts/Generate.cmake')){
        if(!defs.CATALOGUE||!defs.OUT){cacheable=false;continue}
        addReq(joinPath(segCwd,defs.CATALOGUE))
        const outDir=joinPath(segCwd,defs.OUT)
        for(const f of ['ui_catalog.crexx','ui-contract.ts','ui-contract.schema.json','CATALOGUE.md']){
          const fCanon=canonPath(relToBuild(effectiveBuild,outDir+'/'+f),ci)
          if(!declaredOuts.has(fCanon))cacheable=false
          stagedWrites.add(fCanon)
        }
        continue
      }
      if(scriptAbs.endsWith('/unicode/generate-properties.cmake')){
        if(!defs.VM||!defs.GENERATOR||!defs.DATA||!defs.OUTPUT){cacheable=false;continue}
        addReq(joinPath(segCwd,defs.VM))
        addReq(joinPath(segCwd,defs.GENERATOR))
        addReq(joinPath(segCwd,defs.DATA)+'/SHA256SUMS')
        const outCanon=canonPath(relToBuild(effectiveBuild,joinPath(segCwd,defs.OUTPUT)),ci)
        if(!declaredOuts.has(outCanon))cacheable=false
        stagedWrites.add(outCanon)
        continue
      }
      if(scriptAbs.endsWith('/preprocessor/stamp_rxpp_build.cmake')){
        if(!defs.RXPP_INPUT||!defs.RXPP_OUTPUT){cacheable=false;continue}
        addReq(joinPath(segCwd,defs.RXPP_INPUT))
        const outCanon=canonPath(relToBuild(effectiveBuild,joinPath(segCwd,defs.RXPP_OUTPUT)),ci)
        stagedWrites.add(outCanon)
        continue
      }
      // All other dynamic or unknown `cmake -P` scripts fail closed!
      cacheable=false
      continue
    }

    if(base==='node'||base==='crexx-qa'){
      if(redir){hasProducer=true;cacheable=false;continue}
      const scriptIdx=inner.findIndex((t,i)=>i>0&&!t.startsWith('-'))
      const scriptAbs=scriptIdx>0?joinPath(segCwd,inner[scriptIdx]):''
      if((scriptAbs.endsWith('/scripts/qa-forge.cjs')||scriptAbs.endsWith('/scripts/qa_forge.crexx'))&&inner.length>=scriptIdx+5){
        if(!(build&&forgeCacheHit(inner,segCwd)))hasProducer=true
        const forgeTool=joinPath(segCwd,inner[scriptIdx+3])
        addReq(forgeTool)
        extraMetaFiles.add(scriptAbs)
        const fArgs=inner.slice(scriptIdx+4)
        for(let i=0;i<fArgs.length;i++){
          const ft=fArgs[i]
          if(ft==='-o'&&i+1<fArgs.length){
            const outRel=relToBuild(effectiveBuild,joinPath(segCwd,fArgs[++i]))
            if(!isOutput(outRel))cacheable=false
            else stagedWrites.add(canonPath(outRel,ci))
            continue
          }
          if((ft==='--target'||ft==='--package-symbol'||ft==='-l'||ft==='--provider-path'||ft==='--cpu'||ft==='--mtriple')&&i+1<fArgs.length){
            i++;continue
          }
          if(ft.startsWith('-'))continue
          addReq(joinPath(segCwd,ft))
        }
        continue
      }
      if(scriptAbs.endsWith('/tools/sanitizer-fixtures.cjs')&&inner.includes('copy')){
        cacheable=false
        continue
      }
      hasProducer=true;cacheable=false;continue
    }

    if(KNOWN_PRODUCERS.has(stripped)){
      hasProducer=true
      if(redir){cacheable=false;continue}
      const exeToken=inner[0]
      if(!exeToken.includes('/')&&!exeToken.includes('\\')){
        cacheable=false;continue
      }
      const toolPath=joinPath(segCwd,exeToken)
      addReq(toolPath)
      extraMetaFiles.add(toolPath)
      const aIdx=stripped==='rxbvm'||stripped==='rxtvm'||stripped==='rxvm'?inner.indexOf('-a'):-1
      const scanLimit=aIdx>0?aIdx:inner.length
      if(aIdx>0){
        for(let j=aIdx+1;j<inner.length;j++){
          if(inner[j]==='-o'&&j+1<inner.length){
            const stemRel=relToBuild(effectiveBuild,joinPath(segCwd,inner[++j]))
            if(isOutput(stemRel)){
              for(const ext of ['','.rxas','.rxbin'])stagedWrites.add(canonPath(stemRel+ext,ci))
            }else cacheable=false
          }
        }
      }
      const stemExts=(stripped==='rxas'||stripped==='rxas-boot')?['.rxas']
        :(stripped==='rxlink'||stripped==='rxcpack')?['.rxbin']:[]
      for(let i=1;i<scanLimit;i++){
        const tok=inner[i]
        if(tok==='-o'&&i+1<scanLimit){
          const stemAbs=joinPath(segCwd,inner[++i]),stemRel=relToBuild(effectiveBuild,stemAbs)
          if(isOutput(stemRel)){
            for(const ext of ['','.rxas','.rxbin','.c','.h','.o','.obj'])
              stagedWrites.add(canonPath(stemRel+ext,ci))
          }else cacheable=false
          continue
        }
        if(tok==='-i'&&i+1<scanLimit){i++;continue}
        if(tok.startsWith('-d')&&stripped==='lemon'){
          const dPath=tok.length>2?tok.slice(2):inner[++i]
          const dRel=relToBuild(effectiveBuild,joinPath(segCwd,dPath||'.'))
          if(!isBuildDirectoryTarget(dRel))cacheable=false
          continue
        }
        if(tok==='-I'&&i+1<scanLimit){
          const val=inner[++i]
          if(stripped==='rxpp')addReq(joinPath(segCwd,val))
          continue
        }
        if(tok==='-c'&&stripped==='rxlink'&&i+1<scanLimit){
          addReq(joinPath(segCwd,inner[++i]))
          continue
        }
        if(tok==='-m'&&stripped==='rxpp'&&i+1<scanLimit){
          addReq(joinPath(segCwd,inner[++i]))
          continue
        }
        if((tok==='--provider'||tok==='--limit'||tok==='--records'||tok==='--lexer-workers'||
            tok==='--package-symbol'||tok==='-l'||tok==='--provider-path'||tok==='--target'||
            tok==='--cpu'||tok==='--mtriple')&&i+1<scanLimit){
          i++;continue
        }
        if(tok.startsWith('-'))continue
        if(stripped==='rxpp'&&tok==='rxprecomp')continue
        const candAbs=joinPath(segCwd,tok)
        const candRel=relToBuild(effectiveBuild,candAbs)
        const candCanon=canonPath(candRel,ci)
        if(stagedWrites.has(candCanon)||declaredOuts.has(candCanon))continue
        if(stemExts.length&&stemExts.some(ext=>stagedWrites.has(candCanon+ext)||declaredOuts.has(candCanon+ext)))continue
        let matchedStem=false
        for(const ext of stemExts){
          const withExt=candAbs+ext,withExtRel=relToBuild(effectiveBuild,withExt)
          if((g&&g.edges.has(withExtRel))||(build&&fs.statSync(path.resolve(build,withExt),{throwIfNoEntry:false})?.isFile())){
            addReq(withExt);matchedStem=true;break
          }
        }
        if(!matchedStem)addReq(candAbs)
      }
      continue
    }

    // Any unknown executable or script at command position is treated as a producer and fails closed for restore!
    hasProducer=true
    cacheable=false
  }

  for(const catOut of pendingCatTargets){
    if(!publishedTargets.has(catOut))cacheable=false
  }

  const importDirs=parseImportDirs(effectiveBuild,edge.command||'',effectiveBuild)

  // Verify every referenced producer/copy input is actually declared in Ninja inputs/orderInputs/import roots!
  if(cacheable&&build){
    const declaredSet=new Set()
    const addDecl=p=>{
      const abs=normPath(path.resolve(build,p))
      declaredSet.add(canonPath(abs,ci))
      declaredSet.add(canonPath(normPath(realPath(abs,rCache)),ci))
      const rel=relToBuild(build,abs)
      if(isOutput(rel)){
        const m=/^tool-inputs\/[^/]+\/([^/]+)\.stamp$/.exec(rel)
        if(m){
          for(const ext of ['','.exe']){
            const toolAbs=normPath(path.resolve(build,'bin/'+m[1]+ext))
            declaredSet.add(canonPath(toolAbs,ci))
            declaredSet.add(canonPath(normPath(realPath(toolAbs,rCache)),ci))
          }
        }
      }
    }
    for(const inp of edge.inputs||[])addDecl(inp)
    for(const ord of edge.orderInputs||[])addDecl(ord)
    if(g){
      for(const ph of resolvePhonyFileClosure(g,edge.orderInputs||[]))addDecl(ph)
    }
    for(const sDir of importDirs.sourceDirs){
      const absDir=path.resolve(build,sDir)
      let entries=st?.dirs.get(absDir)
      if(entries===undefined){
        entries=fs.statSync(absDir,{throwIfNoEntry:false})?.isDirectory()?fs.readdirSync(absDir):null
        if(st)st.dirs.set(absDir,entries)
      }
      if(entries){
        for(const entry of entries)addDecl(path.join(absDir,entry))
      }
    }
    const physBuild=normPath(realPath(build,rCache))
    for(const req of requiredFiles){
      const absReq=normPath(path.resolve(build,req))
      const physReq=normPath(realPath(absReq,rCache))
      if(!declaredSet.has(canonPath(absReq,ci))&&!declaredSet.has(canonPath(physReq,ci))){
        // Configure-time generated build files (e.g. `configure_file` rxpp macros) have no Ninja edge
        // and already reside inside `<BUILD>`; hash them via `extraMetaFiles` while keeping undeclared
        // source-tree files and undeclared Ninja build outputs strictly fail-closed.
        const reqRel=isOutput(relToBuild(physBuild,physReq))?relToBuild(physBuild,physReq):relToBuild(build,absReq)
        if(g&&isOutput(reqRel)&&!g.edges.has(reqRel)&&!g.phonies?.has(reqRel)&&
           fs.statSync(absReq,{throwIfNoEntry:false})?.isFile()){
          extraMetaFiles.add(absReq)
          continue
        }
        cacheable=false
        break
      }
    }
  }

  const res={
    kind:hasProducer?'bytecode':admission?'checks':'copies',
    cacheable,
    requiredFiles:[...requiredFiles],
    extraMetaFiles:[...extraMetaFiles],
    importDirs
  }
  if(st&&build)st.analysis.set(edge,res)
  return res
}

function classifyEdge(edge,build=null,g=null){
  if(!edge)return 'copies'
  if(/^(?:C|CXX|ASM|RC)_COMPILER__/.test(edge.rule))return 'compiled'
  if(/^(?:C|CXX|ASM|RC)_STATIC_LIBRARY_LINKER__/.test(edge.rule))return 'archives'
  if(linkerRule(edge.rule))return 'links'
  if(edge.rule==='CUSTOM_COMMAND')return analyzeCustomEdge(build,edge,g).kind
  return 'copies'
}

function resolvePhonyNode(g,node,memo,active){
  if(memo.has(node))return memo.get(node)
  if(g.edges.has(node)){
    const single=[node]
    memo.set(node,single)
    return single
  }
  if(active.has(node))return []
  const next=g.phonies?.get(node)
  if(!next||!next.length){
    memo.set(node,[])
    return []
  }
  active.add(node)
  const acc=new Set()
  let cyclic=false
  for(const item of next){
    if(active.has(item)){cyclic=true;continue}
    for(const leaf of resolvePhonyNode(g,item,memo,active))acc.add(leaf)
  }
  active.delete(node)
  const arr=[...acc]
  if(!cyclic)memo.set(node,arr)
  return arr
}
function resolvePhonyFileClosure(g,starts){
  if(!starts||!starts.length)return []
  const st=graphState(g)
  const key=starts.length===1?starts[0]:starts.join('\0')
  if(st?.phonyList.has(key))return st.phonyList.get(key)
  const memo=st?.phony||new Map(),active=new Set(),resolved=new Set()
  for(const s of starts){
    for(const leaf of resolvePhonyNode(g,s,memo,active))resolved.add(leaf)
  }
  const out=[...resolved].sort()
  if(st)st.phonyList.set(key,out)
  return out
}

function readCMakeContext(build,g=null){
  const realCache=graphState(g)?.real||new Map()
  const bAbs=normPath(path.resolve(build)).replace(/\/+$/,'')
  const bReal=normPath(realPath(build,realCache)).replace(/\/+$/,'')
  let cfg={},cacheTxt=''
  const cfgPath=path.join(build,'qa-fixture-config.json')
  if(fs.existsSync(cfgPath)){try{cfg=JSON.parse(read(cfgPath))}catch{}}
  const cachePath=path.join(build,'CMakeCache.txt')
  if(fs.existsSync(cachePath)){try{cacheTxt=read(cachePath)}catch{}}
  const cacheVar=name=>{
    const m=new RegExp('^'+name+':[^=]*=(.*)$','m').exec(cacheTxt)
    return m?m[1].trim():''
  }
  const srcRaw=cfg.CMAKE_HOME_DIRECTORY||cacheVar('CMAKE_HOME_DIRECTORY')||''
  const impRaw=cacheVar('CREXX_QA_IMPORT')||''
  const bootRaw=cfg.CREXX_BOOTSTRAP_DIR||cacheVar('CREXX_BOOTSTRAP_DIR')||''
  const cacheFileDir=cacheVar('CMAKE_CACHEFILE_DIR')||''
  const cfgBinDir=cfg.CMAKE_BINARY_DIR||''
  const hasCMakeTree=Boolean(srcRaw||cacheTxt)
  const withDriveCases=p=>isWindowsPath(p)?[p[0].toUpperCase()+p.slice(1),p[0].toLowerCase()+p.slice(1)]:[p]
  const pair=p=>{
    if(!p)return []
    const a=normPath(path.resolve(build,p)).replace(/\/+$/,'')
    const r=normPath(realPath(path.resolve(build,p),realCache)).replace(/\/+$/,'')
    return [...withDriveCases(a),...withDriveCases(r)]
  }
  const srcRoots=[...new Set(pair(srcRaw))].sort((a,b)=>b.length-a.length)
  const impRoots=[...new Set(pair(impRaw))].sort((a,b)=>b.length-a.length)
  const bootRoots=[...new Set(pair(bootRaw))].sort((a,b)=>b.length-a.length)
  const buildRoots=[...new Set([...withDriveCases(bAbs),...withDriveCases(bReal),...pair(cacheFileDir),...pair(cfgBinDir)])].sort((a,b)=>b.length-a.length)
  return {hasCMakeTree,build,bAbs,bReal,buildRoots,srcRoots,impRoots,bootRoots,cfg,g,realCache,
    portable:cacheVar('CREXX_QA_PORTABLE_SHA256'),normCache:new Map()}
}

function startsWithRootPrefix(candidate,prefix){
  if(isWindowsPath(candidate)&&isWindowsPath(prefix)){
    return candidate.toLowerCase().startsWith(prefix.toLowerCase())
  }
  return candidate.startsWith(prefix)
}

function relToContextBuild(ctx,abs,phys){
  for(const candidate of [phys,abs]){
    for(const br of ctx.buildRoots){
      const rel=relToBuild(br,candidate)
      if(isOutput(rel))return rel
    }
  }
  return relToBuild(ctx.bReal,phys)
}

function normalizeKnownGeneratedInput(ctx,key,diskPath){
  if(!ctx.hasCMakeTree||key.startsWith('<SOURCE>/')||(ctx.g&&ctx.g.edges.has(key)))return null
  if(!fs.statSync(diskPath,{throwIfNoEntry:false})?.isFile())return null
  if(key.endsWith('.ctl')){
    const raw=read(diskPath).replaceAll('\r\n','\n')
    const normToken=tok=>{
      const abs=normPath(path.resolve(ctx.build,tok))
      const phys=normPath(realPath(abs,ctx.realCache))
      const rel=relToContextBuild(ctx,abs,phys)
      if(isOutput(rel))return '<BUILD>/'+rel
      for(const sr of ctx.srcRoots){
        if(startsWithRootPrefix(phys,sr+'/')||startsWithRootPrefix(abs,sr+'/')){
          const sub=startsWithRootPrefix(phys,sr+'/')?phys.slice(sr.length+1):abs.slice(sr.length+1)
          return '<SOURCE>/'+sub
        }
      }
      return tok
    }
    const lines=raw.split('\n').map(line=>{
      const m=/^(\s*(?:INPUT|OUTPUT)[ \t]+)(\S.*?)([ \t]*)$/.exec(line)
      if(!m)return line
      return m[1]+normToken(m[2])+m[3]
    })
    return hash('crexx-ctl-v1\n'+lines.join('\n'))
  }
  if(key.endsWith('-prune.cmake')){
    const raw=read(diskPath).replaceAll('\r\n','\n')
    const m=/^file\(REMOVE \[==\[([^\r\n\]]+)\]==\]\)\n?$/.exec(raw)
    if(!m)return null
    const abs=normPath(path.resolve(ctx.build,m[1]))
    const phys=normPath(realPath(abs,ctx.realCache))
    const rel=relToContextBuild(ctx,abs,phys)
    if(!isOutput(rel))return null
    return hash('crexx-prune-v1\nfile(REMOVE [==[<BUILD>/'+rel+']==])\n')
  }
  return null
}

function replacePrefixVariants(text,roots,token){
  let out=text
  for(const r of roots){
    if(!r)continue
    out=out.replaceAll(r+'/',token+'/').replaceAll(r+'"',token+'"').replaceAll(r+"'",token+"'")
      .replaceAll(r+';',token+';').replaceAll(r+' ',token+' ')
    if(out.endsWith(r))out=out.slice(0,-r.length)+token
  }
  return out
}

function canonicalizeCommand(ctx,rawCommand){
  if(!ctx.hasCMakeTree)return rawCommand
  let cmd=slash(rawCommand)
  // Unwrap `node <SOURCE>/scripts/qa-forge.cjs <BUILD> <IMPORT> <rxforge> ...` to `<rxforge> ...`
  const segments=splitCustomChain(cmd)
  if(segments){
    cmd=segments.map(({tokens,redir})=>{
      const base=toolBase(tokens[0])
      let toks=tokens
      if(base==='node'||base==='crexx-qa'){
        const sIdx=tokens.findIndex((t,i)=>i>0&&!t.startsWith('-'))
        if(sIdx>0&&(slash(tokens[sIdx]).endsWith('/scripts/qa-forge.cjs')||slash(tokens[sIdx]).endsWith('/scripts/qa_forge.crexx'))&&tokens.length>=sIdx+5){
          toks=tokens.slice(sIdx+3)
        }
      }
      if(toolBase(toks[0])==='rxforge' && toks.includes('--provider-path'))
        toks=require('./qa-forge.cjs').providerArgs(toks,ctx.bootRoots)
      const rendered=toks.map(t=>/\s/.test(t)?'"'+t+'"':t).join(' ')
      return redir?rendered+' > '+(/\s/.test(redir)?'"'+redir+'"':redir):rendered
    }).join(' && ')
  }
  for(const br of ctx.bootRoots)cmd=cmd.replaceAll(br+'/bin/','<BUILD>/bin/')
  for(const ir of ctx.impRoots){
    cmd=cmd.replaceAll(ir+'/bootstrap-tools/bin/','<BUILD>/bin/')
    cmd=cmd.replaceAll(ir+'/dependencies/bin/lemon','<BUILD>/third_party/lemon/lemon')
    cmd=cmd.replaceAll(ir+'/dependencies/bin/re2c','<BUILD>/third_party/re2c/re2c')
  }
  cmd=replacePrefixVariants(cmd,ctx.buildRoots,'<BUILD>')
  cmd=replacePrefixVariants(cmd,ctx.srcRoots,'<SOURCE>')
  return cmd
}

function normalizeInputEntry(ctx,input){
  if(!ctx.hasCMakeTree)return {key:input,diskPath:path.resolve(ctx.build,input),isBuildLocal:true}
  if(ctx.normCache?.has(input))return ctx.normCache.get(input)
  const compute=()=>{
    const abs=normPath(path.resolve(ctx.build,input))
    const phys=normPath(realPath(abs,ctx.realCache))
    for(const br of ctx.bootRoots){
      if(startsWithRootPrefix(abs,br+'/bin/')||startsWithRootPrefix(phys,br+'/bin/')){
        const sub=(startsWithRootPrefix(abs,br+'/bin/')?abs.slice(br.length+1):phys.slice(br.length+1))
        return {key:sub,diskPath:abs,isBuildLocal:false,isExternalTool:true}
      }
    }
    for(const ir of ctx.impRoots){
      for(const [prefix,mapped] of [
        ['/bootstrap-tools/bin/','bin/'],
        ['/dependencies/bin/lemon','third_party/lemon/lemon'],
        ['/dependencies/bin/re2c','third_party/re2c/re2c']
      ]){
        if(startsWithRootPrefix(abs,ir+prefix)||startsWithRootPrefix(phys,ir+prefix)){
          const tail=startsWithRootPrefix(abs,ir+prefix)?abs.slice((ir+prefix).length):phys.slice((ir+prefix).length)
          return {key:mapped+tail,diskPath:abs,isBuildLocal:false,isExternalTool:true}
        }
      }
    }
    const rel=relToContextBuild(ctx,abs,phys)
    if(isOutput(rel)){
      const m=/^tool-inputs\/[^/]+\/([^/]+)\.stamp$/.exec(rel)
      if(m){
        const ext=(process.platform==='win32'||profile().startsWith('windows-'))?'.exe':''
        const toolRel='bin/'+m[1]+ext
        const inGraph=ctx.g?ctx.g.edges.has(toolRel):fs.existsSync(path.join(ctx.build,toolRel))
        let disk=path.join(ctx.build,toolRel)
        if(!inGraph){
          for(const br of ctx.bootRoots){
            const cand=path.join(br,toolRel)
            if(fs.existsSync(cand)){disk=cand;break}
          }
        }
        const diskNorm=normPath(disk)
        return {key:toolRel,diskPath:disk,isBuildLocal:ctx.buildRoots.some(br=>startsWithRootPrefix(diskNorm,br+'/'))}
      }
      return {key:rel,diskPath:path.join(ctx.build,rel),isBuildLocal:true}
    }
    for(const sr of ctx.srcRoots){
      if(startsWithRootPrefix(phys,sr+'/')||startsWithRootPrefix(abs,sr+'/')){
        const sub=startsWithRootPrefix(phys,sr+'/')?phys.slice(sr.length+1):abs.slice(sr.length+1)
        return {key:'<SOURCE>/'+sub,diskPath:abs,isBuildLocal:false}
      }
    }
    return {key:phys,diskPath:abs,isBuildLocal:false}
  }
  const res=compute()
  if(ctx.normCache)ctx.normCache.set(input,res)
  return res
}

function collectCustomHeaders(ctx,edge,g,analysis){
  // Deterministic headers list:
  // - All files inside source-tree `-i <dir>` roots (`src-import:<key>`)
  // - Any extra static `-P` metadata scripts not in `edge.inputs`
  // - All `.rxbin/.rxas/.crexx/.rexx/.rxplugin` phony dependencies inside build-tree `-i <dir>` roots (`build-import:<rel>`)
  //   OR non-tool phony file dependencies when no `-i` flag is present.
  const sourceEntries=new Set()
  const extraEntries=new Set()
  const buildImportEntries=new Set()
  const {sourceDirs,buildDirs}=analysis.importDirs
  const st=graphState(g)
  for(const sDir of sourceDirs){
    const absDir=path.resolve(ctx.build,sDir)
    let filesInDir=st?.dirs.get('files:'+absDir)
    if(filesInDir===undefined){
      if(fs.statSync(absDir,{throwIfNoEntry:false})?.isDirectory()){
        filesInDir=fs.readdirSync(absDir).sort().filter(entry=>
          /\.(?:crexx|rexx|rxas|rxbin|rxl)$/i.test(entry)&&
          fs.statSync(path.join(absDir,entry),{throwIfNoEntry:false})?.isFile())
      }else filesInDir=null
      if(st)st.dirs.set('files:'+absDir,filesInDir)
    }
    if(filesInDir){
      for(const entry of filesInDir)sourceEntries.add(normalizeInputEntry(ctx,path.join(absDir,entry)).key)
    }
  }
  for(const meta of analysis.extraMetaFiles){
    extraEntries.add(normalizeInputEntry(ctx,meta).key)
  }
  const usesCompiler=/(?:^|[^A-Za-z0-9_-])(?:crexx-(?:host|qa)-)?(?:rxc(?:-b|-c|-boot|-c-legacy)?|crexx)(?:\.exe)?(?=$|[^A-Za-z0-9_-])/i.test(edge.command||'')
  const buildDirSet=new Set([
    ...buildDirs.map(d=>normPath(d).replace(/\/+$/,'')),
    ...(usesCompiler?['bin']:[])
  ])
  if(g){
    for(const ph of resolvePhonyFileClosure(g,edge.orderInputs||[])){
      const dirRel=path.posix.dirname(ph)
      if(buildDirSet.has(dirRel)&&/\.(?:rxbin|rxas|crexx|rexx|rxplugin)$/i.test(ph)){
        buildImportEntries.add(ph)
      }
    }
  }
  const explicitKeys=new Set((edge.inputs||[]).map(i=>normalizeInputEntry(ctx,i).key))
  const outKeys=new Set(edge.outs||[])
  const clean=set=>[...set].filter(k=>!explicitKeys.has(k)&&!outKeys.has(k)).sort()
  return {
    sourceImports:clean(sourceEntries),
    extraMeta:clean(extraEntries),
    buildImports:clean(buildImportEntries)
  }
}

function guaranteedExternalCopySha(ctx,edge,targetRel,fileShaFn){
  // When CMake (`CrexxQaFixtures.cmake`, `lib/rxfnsb/CMakeLists.txt` or `CrexxQaPortable.cmake`)
  // replaces an in-tree producer rule with `cmake -E copy_if_different <importedFile> <target>`,
  // determine the exact SHA-256 of `<targetRel>` directly from `<importedFile>` on disk.
  if(!edge||edge.rule!=='CUSTOM_COMMAND')return null
  const segments=splitCustomChain(edge.command||'')
  if(!segments||!segments.length)return null
  const ci=process.platform==='win32'||isWindowsPath(slash(ctx.build))
  const wantCanon=canonPath(targetRel,ci)
  let cwd=normPath(ctx.build),matchedSrc=null
  for(const {tokens,redir} of segments){
    if(redir)return null
    if(tokens[0].toLowerCase()==='cd'){
      const d=tokens[1]?.toLowerCase()==='/d'?tokens[2]:tokens[1]
      if(d&&d!=='.')cwd=joinPath(cwd,d)
      continue
    }
    if(toolBase(tokens[0])==='cmake'&&tokens[1]==='-E'){
      const op=tokens[2]
      if(op==='make_directory'||op==='touch')continue
      if((op==='copy'||op==='copy_if_different')&&tokens.length===5){
        const srcAbs=joinPath(cwd,tokens[3])
        const dstRel=relToBuild(ctx.build,joinPath(cwd,tokens[4]))
        if(isOutput(relToBuild(ctx.build,srcAbs)))return null
        if(canonPath(dstRel,ci)===wantCanon)matchedSrc=srcAbs
        continue
      }
    }
    return null
  }
  return matchedSrc?fileShaFn(matchedSrc):null
}

function eligibleEdge(build,edge,headers,policyVersion=inputPolicy,g=null){
  if(nativeRule(edge.rule)){
    if(!Array.isArray(headers)||(edge.rule.includes('_COMPILER__')&&headers.length===0))return false
    return sideEffectErrors(build,edge).length===0
  }
  if(policyVersion<2)return false
  if(linkerRule(edge.rule))return Array.isArray(headers)&&linkerSideEffectErrors(build,edge).length===0
  if(edge.rule==='CUSTOM_COMMAND')return Array.isArray(headers)&&analyzeCustomEdge(build,edge,g).cacheable
  return false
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

function resolveDiskPathForKey(ctx,key,edgeInputsMap){
  if(edgeInputsMap.has(key))return edgeInputsMap.get(key)
  if(key.startsWith('<SOURCE>/')&&ctx.srcRoots.length){
    return path.join(ctx.srcRoots[0],key.slice('<SOURCE>/'.length))
  }
  return path.resolve(ctx.build,key)
}

// Retain the exact spelling for the subsequent whole-recipe comparison.
function stagingCmake(command){
  const match=/^cd [^&]+ && ("[^"]+"|[^\s"&]+) -E make_directory /.exec(command)
  return match&&toolBase(match[1].replaceAll('"',''))==='cmake'?match[1]:null
}
function materialize(build,dir){
  dir=path.resolve(dir)
  const g=graph(build),ctx=readCMakeContext(build,g),imported={},valid=new Map(),seen=new Set()
  const file=path.join(dir,'actions.json')
  const db=fs.existsSync(file)?JSON.parse(read(file)):null
  const rejectReason=db?compatibilityError(build,db):null
  if(rejectReason)console.warn('Action cache rejected:',rejectReason)
  const ready=Boolean(db&&!rejectReason)
  const dbPolicy=db?.schema===2?db.inputPolicy:1
  const fileHashes=new Map()
  function fileSha(p){
    const key=path.resolve(build,p)
    if(fileHashes.has(key))return fileHashes.get(key)
    const sha=fs.statSync(key,{throwIfNoEntry:false})?.isFile()?digest(key):null
    if(sha)fileHashes.set(key,sha)
    return sha
  }
  function matches(input,sha){
    return Boolean(sha&&fileSha(input)===sha)
  }
  function materializeFiles(outputs){
    for(const [out,{sha,mode}] of Object.entries(outputs)){
      safe(out,seen)
      if(!Number.isInteger(mode)||mode<0||mode>0o777)throw Error('invalid cached mode for '+out)
      if(!matches(storePath(dir,sha),sha))throw Error('invalid cached bytes for '+out)
    }
    for(const [out,{sha,mode}] of Object.entries(outputs)){
      const dst=path.join(build,out)
      if(fs.existsSync(dst))throw Error('expected a fresh build root for '+out)
      fs.mkdirSync(path.dirname(dst),{recursive:true})
      fs.copyFileSync(storePath(dir,sha),dst,fs.constants.COPYFILE_EXCL)
      fs.chmodSync(dst,mode)
    }
  }
  function inputShaForKey(key,diskPath){
    const normSha=normalizeKnownGeneratedInput(ctx,key,diskPath)
    return normSha??fileSha(diskPath)
  }
  function verifyKeySha(key,expectedSha,edgeInputsMap,selfEdge){
    if(!expectedSha)return false
    const mapped=edgeInputsMap.get(key)
    if(mapped&&!mapped.isBuildLocal){
      return Boolean(inputShaForKey(key,mapped.diskPath)===expectedSha)
    }
    const localRel=key.startsWith('<SOURCE>/')?null:key
    const producer=localRel?g.edges.get(localRel):null
    if(producer&&producer!==selfEdge){
      if(accept(producer)&&imported[producer.main].outputs[localRel]?.sha===expectedSha)return true
      const extCopySha=guaranteedExternalCopySha(ctx,producer,localRel,fileSha)
      if(extCopySha&&extCopySha===expectedSha)return true
      return false
    }
    const disk=mapped?mapped.diskPath:resolveDiskPathForKey(ctx,key,new Map())
    return Boolean(inputShaForKey(key,disk)===expectedSha)
  }

  function tryAdmitSeedContract(edge){
    if(dbPolicy<2||edge.main!=='langtools/seed-contracts/rxfs.rxbin'||!db.seedContracts)return false
    const rec=db.seedContracts[edge.main]
    if(!rec||!equal(edge.outs,['langtools/seed-contracts/rxfs.rxbin']))return false
    const analysis=analyzeCustomEdge(build,edge,g)
    if(!analysis.cacheable)return false
    const edgeMap=new Map()
    for(const inp of edge.inputs){
      const n=normalizeInputEntry(ctx,inp)
      edgeMap.set(n.key,n)
    }
    for(const [toolKey,toolSha] of Object.entries(rec.tools||{})){
      if(!verifyKeySha(toolKey,toolSha,edgeMap,edge))return false
    }
    materializeFiles(rec.outputs)
    valid.set(edge,true)
    imported[edge.main]={recipe:edge.recipe,inputs:edge.inputs,headers:[],files:rec.tools,outputs:rec.outputs}
    return true
  }

  function tryAdmitTopologyAdapted(edge,prior,edgeMap,canonInputs,canonCmd,analysis){
    // Admits ONLY two exact, cryptographically authenticated `CREXX_BOOTSTRAP_DIR` projections:
    // (A) `langtools/bootstrap/source/llgenerate.crexx` where `GeneratorStamp.cmake` passes
    //     `-DLINKER_PAYLOAD=` for `crexx-host-rxlink` instead of `<BUILD>/langtools/rxlink/llrxlink-launcher-pack-gc.rxbin`,
    //     authenticated by byte-for-byte SHA-256 identity of `<BOOT>/bin/rxlink` + all 60+ generator inputs.
    // (B) Stage-0 `langtools/**` `rxfs` seed-contract projection (`bin/rxfs.rxplugin` -> `langtools/seed-contracts/rxfs.rxbin`)
    //     under strict canonical recipe equality and bijective 1-to-1 input/header closure.
    if(!ctx.bootRoots.length)return false

    const hasExeKey=k=>typeof k==='string'&&k.toLowerCase().endsWith('.exe')
    const cmdHasExe=/\.exe(?:[\s"']|$)/i.test(canonCmd)

    if(edge.main==='langtools/bootstrap/source/llgenerate.crexx'){
      const exeSuffix=(cmdHasExe||canonInputs.some(hasExeKey)||(prior.inputs||[]).some(hasExeKey)||Object.keys(prior.files||{}).some(hasExeKey))?'.exe':''
      const linkerKey='bin/rxlink'+exeSuffix
      const payloadRel='langtools/rxlink/llrxlink-launcher-pack-gc.rxbin'
      if(!canonCmd.includes(' -DLINKER_PAYLOAD= '))return false
      const projectedGenCmd=canonCmd.replace(' -DLINKER_PAYLOAD= ',` -DLINKER_PAYLOAD=<BUILD>/${payloadRel} `)
      if(hash(projectedGenCmd)!==prior.recipe)return false
      if(!equal(effectiveEdgeOutputs(build,edge),Object.keys(prior.outputs)))return false
      if(!equal(canonInputs,prior.inputs))return false
      const curHdr=collectCustomHeaders(ctx,edge,g,analysis)
      const curNonPhony=[...new Set([...curHdr.sourceImports,...curHdr.extraMeta])].sort()
      const expectedPriorNonPhony=[...new Set([...curNonPhony,payloadRel])].sort()
      const priorBuildImports=new Set((prior.headers||[]).filter(h=>/\.(?:rxbin|rxas|crexx|rexx|rxplugin)$/i.test(h)&&!h.startsWith('<SOURCE>/')&&h!==payloadRel&&!curHdr.extraMeta.includes(h)))
      const priorNonPhony=(prior.headers||[]).filter(h=>!priorBuildImports.has(h)).sort()
      if(!equal(expectedPriorNonPhony,priorNonPhony))return false
      if(!Object.hasOwn(prior.files,linkerKey)||!Object.hasOwn(prior.files,payloadRel))return false
      for(const k of [...canonInputs,...curNonPhony,...curHdr.buildImports]){
        if(!Object.hasOwn(prior.files,k)||!verifyKeySha(k,prior.files[k],edgeMap,edge))return false
      }
      materializeFiles(prior.outputs)
      valid.set(edge,true);imported[edge.main]=prior
      return true
    }

    if(!edge.main.startsWith('langtools/'))return false
    const seedRec=db.seedContracts?.['langtools/seed-contracts/rxfs.rxbin']
    if(!seedRec)return false
    for(const [toolKey,toolSha] of Object.entries(seedRec.tools||{})){
      const foundInBoot=ctx.bootRoots.map(br=>path.join(br,toolKey)).find(p=>fs.existsSync(p))
      if(!foundInBoot||!matches(foundInBoot,toolSha))return false
    }

    const expectedOuts=effectiveEdgeOutputs(build,edge)
    const fsOutRel=expectedOuts.find(o=>o.startsWith('langtools/')&&o.endsWith('/rxfs.rxbin')&&o!=='langtools/seed-contracts/rxfs.rxbin')
    const fsInRel=!fsOutRel?canonInputs.find(k=>k.startsWith('langtools/')&&k.endsWith('/rxfs.rxbin')&&k!=='langtools/seed-contracts/rxfs.rxbin'):null
    if(!fsOutRel&&!fsInRel)return false

    const importDir=path.posix.dirname(fsOutRel||fsInRel)
    const curFsRel=importDir+'/rxfs.rxbin',priorFsRel=importDir+'/rxfs.rxplugin'

    const isToolKey=k=>/^(?:bin|third_party\/(?:lemon|re2c))\/[^/]+(?:\.exe)?$/.test(k)&&!k.endsWith('.rxbin')&&!k.endsWith('.rxplugin')
    const stripTools=arr=>arr.filter(k=>!isToolKey(k))

    if(fsInRel){
      // Compiler rule consuming `<importDir>/rxfs.rxbin`: require byte-identical canonical command!
      if(hash(canonCmd)!==prior.recipe)return false
      if(!equal(expectedOuts,Object.keys(prior.outputs)))return false
      const mappedInputs=canonInputs.map(k=>k===curFsRel?priorFsRel:k)
      if(!equal(stripTools(mappedInputs),stripTools(prior.inputs)))return false
      const curHdr=collectCustomHeaders(ctx,edge,g,analysis)
      const curMeta=[...new Set([...curHdr.sourceImports,...curHdr.extraMeta])].sort()
      const priorBuildImports=new Set((prior.headers||[]).filter(h=>/\.(?:rxbin|rxas|crexx|rexx|rxplugin)$/i.test(h)&&!h.startsWith('<SOURCE>/')&&!curHdr.extraMeta.includes(h)))
      const priorMeta=(prior.headers||[]).filter(h=>!priorBuildImports.has(h)).sort()
      const curCombined=[...new Set([...mappedInputs,...curMeta])].sort()
      const priorCombined=[...new Set([...prior.inputs,...priorMeta])].sort()
      if(!equal(curCombined,priorCombined))return false
      const requiredNow=new Set([...canonInputs,...curMeta,...curHdr.buildImports])
      for(const k of requiredNow){
        if(k===curFsRel){
          const prod=g.edges.get(k)
          if(!prod||prod===edge||!accept(prod))return false
          continue
        }
        if(!Object.hasOwn(prior.files,k)||!verifyKeySha(k,prior.files[k],edgeMap,edge))return false
      }
      materializeFiles(prior.outputs)
      valid.set(edge,true);imported[edge.main]=prior
      return true
    }

    // Import-root staging rule producing `<importDir>/rxfs.rxbin`:
    // project ONLY `<BUILD>/bin/crexx-import-image <BUILD>/langtools/seed-contracts/rxfs.rxbin <BUILD>/<importDir>/rxfs.rxbin`
    // back to `<CMAKE> -E copy_if_different <BUILD>/bin/rxfs.rxplugin <BUILD>/<importDir>/rxfs.rxplugin` and require exact `prior.recipe` match!
    if(!seedRec.projectedOutput)return false
    const cmakeBin=stagingCmake(canonCmd)
    if(!cmakeBin)return false
    const exeSuffix=(/<BUILD>\/bin\/crexx-import-image\.exe\b/i.test(canonCmd)||cmdHasExe||canonInputs.some(hasExeKey)||(prior.inputs||[]).some(hasExeKey)||Object.keys(seedRec.tools||{}).some(hasExeKey))?'.exe':''
    const targetSeg=`<BUILD>/bin/crexx-import-image${exeSuffix} <BUILD>/langtools/seed-contracts/rxfs.rxbin <BUILD>/${curFsRel}`
    const replSeg=`${cmakeBin} -E copy_if_different <BUILD>/bin/rxfs.rxplugin <BUILD>/${priorFsRel}`
    if(!canonCmd.includes(targetSeg))return false
    const projectedCmd=canonCmd.replace(targetSeg,replSeg)
    if(hash(projectedCmd)!==prior.recipe)return false

    const mappedOuts=expectedOuts.map(o=>o===curFsRel?priorFsRel:o)
    if(!equal(mappedOuts,Object.keys(prior.outputs)))return false

    const projToolKey='bin/crexx-import-image'+exeSuffix
    const foundProj=ctx.bootRoots.map(br=>path.join(br,projToolKey)).find(p=>fs.existsSync(p))
    if(!foundProj||!seedRec.projectorSha||!matches(foundProj,seedRec.projectorSha))return false
    const seedProd=g.edges.get('langtools/seed-contracts/rxfs.rxbin')
    if(!seedProd||!accept(seedProd))return false

    const mappedInputs=[]
    for(const k of canonInputs){
      if(k==='langtools/seed-contracts/rxfs.rxbin'){
        if(!mappedInputs.includes('bin/rxfs.rxplugin'))mappedInputs.push('bin/rxfs.rxplugin')
      }else if(k===projToolKey&&!prior.inputs.includes(projToolKey)){
        continue
      }else mappedInputs.push(k)
    }
    const cleanMapped=[...new Set(stripTools(mappedInputs))].sort()
    const cleanPrior=[...new Set(stripTools(prior.inputs))].sort()
    if(!equal(cleanMapped,cleanPrior))return false
    for(const k of mappedInputs){
      if(k==='bin/rxfs.rxplugin')continue
      if(!Object.hasOwn(prior.files,k)||!verifyKeySha(k,prior.files[k],edgeMap,edge))return false
    }
    const adaptedOutputs={}
    for(const out of expectedOuts){
      adaptedOutputs[out]=out===curFsRel?seedRec.projectedOutput:prior.outputs[out]
    }
    materializeFiles(adaptedOutputs)
    const adaptedRecord={...prior,outputs:adaptedOutputs}
    valid.set(edge,true);imported[edge.main]=adaptedRecord
    return true
  }

  function accept(edge){
    if(valid.has(edge))return valid.get(edge)
    valid.set(edge,false)
    if(tryAdmitSeedContract(edge))return true
    const prior=db.actions[edge.main]
    if(!prior)return false
    if(!eligibleEdge(build,edge,prior.headers,dbPolicy,g))return false
    const expectedOuts=effectiveEdgeOutputs(build,edge)
    if(!expectedOuts.every(isOutput))return false

    // Legacy exact-string path (Schema 1, Policy 1, or non-CMake fixture tests)
    if(!ctx.hasCMakeTree||dbPolicy<2){
      if(prior.recipe!==edge.recipe)return false
      if(JSON.stringify(expectedOuts)!==JSON.stringify(Object.keys(prior.outputs)))return false
      if(JSON.stringify(prior.inputs)!==JSON.stringify(edge.inputs))return false
      const inputs=new Set([...edge.inputs,...prior.headers])
      if(inputs.size!==Object.keys(prior.files).length)return false
      for(const input of inputs){
        const producer=g.edges.get(internal(build,input))
        if(producer&&producer!==edge){
          if(!accept(producer)||imported[producer.main].outputs[internal(build,input)].sha!==prior.files[input])return false
        }else if(!matches(input,prior.files[input]))return false
      }
      materializeFiles(prior.outputs)
      valid.set(edge,true);imported[edge.main]=prior
      return true
    }

    const canonCmd=canonicalizeCommand(ctx,edge.command)
    const canonRecipe=hash(canonCmd)
    const edgeMap=new Map(),canonInputs=[]
    for(const inp of edge.inputs){
      const n=normalizeInputEntry(ctx,inp)
      if(!edgeMap.has(n.key)){edgeMap.set(n.key,n);canonInputs.push(n.key)}
    }
    const analysis=edge.rule==='CUSTOM_COMMAND'?analyzeCustomEdge(build,edge,g):null
    const isToolInputKey=k=>/^(?:bin|third_party\/(?:lemon|re2c))\/[^/]+(?:\.exe)?$/.test(k)&&!k.endsWith('.rxbin')&&!k.endsWith('.rxplugin')
    const stripMovedTools=arr=>arr.filter(k=>!isToolInputKey(k))

    if(edge.rule==='CUSTOM_COMMAND'){
      if(prior.recipe!==canonRecipe&&prior.recipe!==edge.recipe){
        return tryAdmitTopologyAdapted(edge,prior,edgeMap,canonInputs,canonCmd,analysis)
      }
      if(JSON.stringify(expectedOuts)!==JSON.stringify(Object.keys(prior.outputs))){
        return tryAdmitTopologyAdapted(edge,prior,edgeMap,canonInputs,canonCmd,analysis)
      }
      const curHdr=collectCustomHeaders(ctx,edge,g,analysis)
      const curNonPhony=[...new Set([...curHdr.sourceImports,...curHdr.extraMeta])].sort()
      const priorBuildImports=new Set((prior.headers||[]).filter(h=>/\.(?:rxbin|rxas|crexx|rexx|rxplugin)$/i.test(h)&&!h.startsWith('<SOURCE>/')&&!curHdr.extraMeta.includes(h)))
      const priorNonPhony=(prior.headers||[]).filter(h=>!priorBuildImports.has(h)).sort()
      const curCombined=[...new Set([...canonInputs,...curNonPhony])].sort()
      const priorCombined=[...new Set([...prior.inputs,...priorNonPhony])].sort()
      if(!equal(stripMovedTools(canonInputs),stripMovedTools(prior.inputs))||!equal(curCombined,priorCombined)){
        return tryAdmitTopologyAdapted(edge,prior,edgeMap,canonInputs,canonCmd,analysis)
      }
      for(const k of [...curCombined,...curHdr.buildImports]){
        if(!Object.hasOwn(prior.files,k)||!verifyKeySha(k,prior.files[k],edgeMap,edge))return false
      }
    }else{
      if(prior.recipe!==canonRecipe&&prior.recipe!==edge.recipe)return false
      if(JSON.stringify(expectedOuts)!==JSON.stringify(Object.keys(prior.outputs)))return false
      if(JSON.stringify(prior.inputs)!==JSON.stringify(canonInputs)&&JSON.stringify(prior.inputs)!==JSON.stringify(edge.inputs))return false
      const inputs=new Set([...canonInputs,...prior.headers])
      if(inputs.size!==Object.keys(prior.files).length)return false
      for(const k of inputs){
        if(!verifyKeySha(k,prior.files[k],edgeMap,edge))return false
      }
    }

    materializeFiles(prior.outputs)
    valid.set(edge,true);imported[edge.main]=prior
    return true
  }

  if(ready){
    for(const edge of new Set(g.edges.values()))accept(edge)
    if(db.forgeEvidence&&Object.keys(imported).length){
      const forgeDir=path.join(build,'qa-forge')
      fs.mkdirSync(forgeDir,{recursive:true})
      for(const [name,entry] of Object.entries(db.forgeEvidence)){
        safe(name,new Set())
        const dst=path.join(forgeDir,name)
        if(!fs.existsSync(dst)&&matches(storePath(dir,entry.sha),entry.sha)){
          fs.copyFileSync(storePath(dir,entry.sha),dst)
        }
      }
    }
  }
  const overlay=renderOverlay(g.text,g.edges,imported)
  fs.writeFileSync(path.join(build,'qa-import.ninja'),overlay)
  fs.writeFileSync(path.join(build,'qa-import.json'),JSON.stringify({imported,base:hash(g.text),...(rejectReason?{rejectReason}:{})}))
  return Object.keys(imported)
}

function capture(build,dir,selectionFile){
  const g=graph(build),ctx=readCMakeContext(build,g),actions={},fingerprints=new Map()
  const imported=JSON.parse(read(path.join(build,'qa-import.json'))).imported
  const executed=new Set(log(build))
  fs.mkdirSync(path.join(dir,'objects'),{recursive:true})
  const digestOf=file=>{
    const resolved=path.resolve(build,file)
    if(fingerprints.has(resolved))return fingerprints.get(resolved)
    const sha=fs.statSync(resolved,{throwIfNoEntry:false})?.isFile()?digest(resolved):null
    fingerprints.set(resolved,sha)
    return sha
  }
  const storeBlob=file=>{
    const sha=digestOf(file)
    if(!sha)return null
    const mode=fs.statSync(file).mode&511
    const target=storePath(dir,sha)
    if(!fs.existsSync(target))fs.copyFileSync(file,target)
    return {sha,mode}
  }

  for(const edge of new Set(g.edges.values())){
    const {main,outs,inputs,rule}=edge
    const ran=outs.some(o=>executed.has(o))||Boolean(imported[main])
    if(!ran)continue
    const expectedOuts=effectiveEdgeOutputs(build,edge)
    if(!expectedOuts.every(isOutput))continue
    const analysis=rule==='CUSTOM_COMMAND'?analyzeCustomEdge(build,edge,g):null
    let headers
    if(rule==='CUSTOM_COMMAND'){
      const ch=collectCustomHeaders(ctx,edge,g,analysis)
      headers=[...new Set([...ch.sourceImports,...ch.extraMeta,...ch.buildImports])].sort()
    }else{
      // MSVC /showIncludes omits the source and Ninja filters system headers.
      // Normalize a valid zero-include record to the source-inclusive depfile
      // convention. Missing or stale records still cannot authorize a compile.
      let recorded=g.headers.get(main)
      if(recorded?.length===0&&profile()==='windows-msvc'){
        const lang=/^(C|CXX)_COMPILER__/.exec(rule)?.[1]
        if(lang&&ctx.cfg[`CMAKE_${lang}_COMPILER_ID`]==='MSVC'&&/\.(c|cc|cpp|cxx)$/i.test(inputs[0]))
          recorded=[inputs[0]]
      }else if(recorded?.length===0&&/^RC_COMPILER__/.test(rule)&&/\.rc$/i.test(inputs[0]||'')){
        // windres / rc emits `#deps 0 ... (VALID)`; admit only when every
        // quoted resource path in the .rc source is already declared in `inputs`.
        const rcDisk=path.resolve(build,inputs[0])
        if(fs.statSync(rcDisk,{throwIfNoEntry:false})?.isFile()){
          const rcDir=normPath(path.dirname(rcDisk))
          const strippedRc=read(rcDisk).replace(/\/\*[\s\S]*?\*\/|\/\/.*$/gm,'')
          const refs=[...strippedRc.matchAll(/"([^"\r\n]+)"/g)].map(m=>m[1])
          const ci=process.platform==='win32'||isWindowsPath(rcDir)
          const declaredAbs=new Set(inputs.map(i=>canonPath(normPath(path.resolve(build,i)),ci)))
          if(refs.every(ref=>declaredAbs.has(canonPath(joinPath(rcDir,ref),ci))))
            recorded=[inputs[0]]
        }
      }
      const rawHeaders=recorded??imported[main]?.headers??[]
      headers=ctx.hasCMakeTree?[...new Set(rawHeaders.map(h=>normalizeInputEntry(ctx,h).key))].sort():rawHeaders
    }
    if(!eligibleEdge(build,edge,headers,inputPolicy,g))continue

    const recipe=ctx.hasCMakeTree?hash(canonicalizeCommand(ctx,edge.command)):edge.recipe
    const canonInputs=[],inputDiskMap=new Map()
    for(const inp of inputs){
      const n=normalizeInputEntry(ctx,inp)
      if(!inputDiskMap.has(n.key)){inputDiskMap.set(n.key,n.diskPath);canonInputs.push(n.key)}
    }
    const files={},outputs={}
    const allKeys=new Set([...canonInputs,...headers])
    for(const k of allKeys){
      const disk=resolveDiskPathForKey(ctx,k,inputDiskMap)
      const sha=normalizeKnownGeneratedInput(ctx,k,disk)??digestOf(disk)
      if(sha)files[k]=sha
      else if(imported[main]?.files?.[k])files[k]=imported[main].files[k]
    }
    if(allKeys.size!==Object.keys(files).length)continue
    for(const out of expectedOuts){
      const file=path.join(build,out)
      if(!fs.lstatSync(file,{throwIfNoEntry:false})?.isFile())break
      const stored=storeBlob(file)
      if(!stored)break
      outputs[out]=stored
    }
    if(expectedOuts.length===Object.keys(outputs).length){
      actions[main]={recipe,inputs:canonInputs,headers,files,outputs}
    }
  }
  if(!Object.keys(actions).length)throw Error('no native actions captured')

  const payload={schema:2,inputPolicy,toolchain:hash(JSON.stringify(toolchainInputs(build))),actions}

  if(ctx.hasCMakeTree){
    // Replay of the same published build must reproduce crexx_version.h,
    // including the original configure time. Normal builds keep their own ID.
    const config=JSON.parse(read(path.join(build,'qa-fixture-config.json')))
    payload.identity={commit:config.CREXX_BUILD_COMMIT,channel:config.CREXX_BUILD_CHANNEL,
      timestamp:config.CREXX_BUILD_TIMESTAMP}
    if(selectionFile)
      payload.buildInputs=require('./qa-reuse.cjs').buildInputs(profile(),JSON.parse(read(selectionFile)),ctx.portable)
    // Capture transitive source-tree input closures for Stage-0 `rxfs` seed-contract adaptation
    const memo=new Map()
    const sourceClosure=edge=>{
      if(memo.has(edge.main))return memo.get(edge.main)
      const map={}
      memo.set(edge.main,map)
      const rec=actions[edge.main]
      if(!rec)return map
      for(const [k,sha] of Object.entries(rec.files)){
        if(k.startsWith('<SOURCE>/'))map[k]=sha
        else if(g.edges.has(k)&&g.edges.get(k)!==edge)Object.assign(map,sourceClosure(g.edges.get(k)))
      }
      return map
    }
    const closures={}
    for(const main of Object.keys(actions)){
      if(/^langtools\/(?:common\/ll(?:publish|fileoutput)|rxlink\/llrxlink)/.test(main)){
        const edge=g.edges.get(main)
        if(edge)closures[main]=sourceClosure(edge)
      }
    }
    if(Object.keys(closures).length)payload.closures=closures

    // Pre-capture `langtools/seed-contracts/rxfs.rxbin` and its `crexx-import-image` projection
    const exe=(process.platform==='win32'||profile().startsWith('windows-'))?'.exe':''
    const contractToolRel='bin/rxpa-contract'+exe
    const projToolRel='bin/crexx-import-image'+exe
    const fsPluginRel='bin/rxfs.rxplugin'
    const findTool=rel=>fs.existsSync(path.join(build,rel))?path.join(build,rel)
      :ctx.bootRoots.map(br=>path.join(br,rel)).find(p=>fs.existsSync(p))
    const contractTool=findTool(contractToolRel)
    const projTool=findTool(projToolRel)
    const fsPlugin=findTool(fsPluginRel)
    const seedFile=path.join(build,'langtools/seed-contracts/rxfs.rxbin')
    if(contractTool&&fsPlugin){
      const tools={[contractToolRel]:digestOf(contractTool),[fsPluginRel]:digestOf(fsPlugin)}
      const projectorSha=projTool?digestOf(projTool):null
      const tmpOut=path.join(dir,'rxfs-seed-contract.tmp')
      const tmpProj=path.join(dir,'rxfs-seed-projected.tmp')
      try{
        let seedStored=fs.statSync(seedFile,{throwIfNoEntry:false})?.isFile()?storeBlob(seedFile):null
        const seedPathForProj=seedStored?seedFile:tmpOut
        if(!seedStored){
          const res=spawnSync(contractTool,['--rxbin','--provider','rxfs',fsPlugin,'-o',tmpOut],{stdio:'ignore'})
          if(res.status===0&&fs.statSync(tmpOut,{throwIfNoEntry:false})?.isFile()){
            const sha=hash(fs.readFileSync(tmpOut))
            const target=storePath(dir,sha)
            if(!fs.existsSync(target))fs.copyFileSync(tmpOut,target)
            seedStored={sha,mode:420}
          }
        }
        let projectedOutput=null
        if(seedStored&&projTool&&fs.statSync(seedPathForProj,{throwIfNoEntry:false})?.isFile()){
          const pRes=spawnSync(projTool,[seedPathForProj,tmpProj],{stdio:'ignore'})
          if(pRes.status===0&&fs.statSync(tmpProj,{throwIfNoEntry:false})?.isFile()){
            const pSha=hash(fs.readFileSync(tmpProj))
            const pTarget=storePath(dir,pSha)
            if(!fs.existsSync(pTarget))fs.copyFileSync(tmpProj,pTarget)
            projectedOutput={sha:pSha,mode:420}
          }
        }
        if(seedStored){
          payload.seedContracts={'langtools/seed-contracts/rxfs.rxbin':{
            tools,
            ...(projectorSha?{projectorSha}:{}),
            ...(projectedOutput?{projectedOutput}:{}),
            outputs:{'langtools/seed-contracts/rxfs.rxbin':seedStored}
          }}
        }
      }finally{
        if(fs.existsSync(tmpOut))fs.unlinkSync(tmpOut)
        if(fs.existsSync(tmpProj))fs.unlinkSync(tmpProj)
      }
    }

    // Preserve x86-64/host `qa-forge` evidence across cached Forge restores
    const forgeDir=path.join(build,'qa-forge')
    if(fs.statSync(forgeDir,{throwIfNoEntry:false})?.isDirectory()){
      const forgeEvidence={}
      for(const entry of fs.readdirSync(forgeDir).sort()){
        if(!/\.(?:o|json)$/.test(entry))continue
        const full=path.join(forgeDir,entry)
        if(fs.lstatSync(full,{throwIfNoEntry:false})?.isFile()){
          const stored=storeBlob(full)
          if(stored)forgeEvidence[entry]=stored
        }
      }
      if(Object.keys(forgeEvidence).length)payload.forgeEvidence=forgeEvidence
    }
  }

  fs.writeFileSync(path.join(dir,'actions.json'),JSON.stringify(payload))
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
function coldTargetCounts(build,g,targets){
  const counts={compiled:0,archives:0,links:0,bytecode:0,copies:0,checks:0}
  if(targets&&targets.length&&targets.every(t=>g.edges.has(t)||g.phonies.has(t))){
    const seenNodes=new Set(),seenEdges=new Set(),stack=[...targets]
    while(stack.length){
      const cur=stack.pop()
      if(seenNodes.has(cur))continue
      seenNodes.add(cur)
      const ph=g.phonies.get(cur)
      if(ph)for(const x of ph)if(!seenNodes.has(x))stack.push(x)
      const edge=g.edges.get(cur)
      if(edge&&!seenEdges.has(edge)){
        seenEdges.add(edge)
        counts[classifyEdge(edge,build,g)]++
        for(const x of edge.inputs)if(!seenNodes.has(x))stack.push(x)
        for(const x of edge.orderInputs)if(!seenNodes.has(x))stack.push(x)
      }
    }
    return counts
  }
  for(const edge of new Set(g.edges.values()))counts[classifyEdge(edge,build,g)]++
  return counts
}
function buildTargets(build,jobs,targets){
  const overlay=path.join(build,'qa-import.ninja')
  const meta=JSON.parse(read(path.join(build,'qa-import.json')))
  const g=graph(build)
  if(hash(g.text)!==meta.base)throw Error('build graph changed after restore')
  verifyImportedOutputs(build,meta.imported)
  const cold=coldTargetCounts(build,g,targets)
  const before=log(build).length, start=Date.now()
  const r=spawnSync('ninja',['-C',build,'-f',overlay,'-j',String(jobs),...targets],{stdio:'inherit'})
  const actual=log(build).slice(before)
  const executedEdges=new Set(), counts={compiled:0,archives:0,links:0,bytecode:0,copies:0,checks:0}
  for(const out of actual){
    const rel=internal(build,out)
    const edge=g.edges.get(rel)||g.edges.get(out)
    const key=edge?edge.main:rel
    if(executedEdges.has(key))continue
    executedEdges.add(key)
    if(edge)counts[classifyEdge(edge,build,g)]++
    else if(/\.(obj|o)$/.test(rel))counts.compiled++
    else if(/\.(a|lib)$/.test(rel))counts.archives++
    else if(/\.rxbin$/.test(rel))counts.bytecode++
    else counts.copies++
  }
  const results={
    targets,
    seconds:Math.round((Date.now()-start)/1000),
    restoredActions:Object.keys(meta.imported).length,
    restoredNative:Object.keys(meta.imported).filter(k=>nativeRule(g.edges.get(k)?.rule||'')).length,
    cold,
    compiled:counts.compiled,
    archives:counts.archives,
    links:counts.links,
    bytecode:counts.bytecode,
    copies:counts.copies,
    checks:counts.checks
  }
  if(actual.some(n=>Object.hasOwn(meta.imported,internal(build,n))||Object.hasOwn(meta.imported,n)))
    throw Error('imported output rebuilt')
  if(process.env.GITHUB_STEP_SUMMARY)fs.appendFileSync(process.env.GITHUB_STEP_SUMMARY,JSON.stringify(results)+'\n')
  console.log(results)
  if(r.status!==0)throw Error('build failed')
  verifyImportedOutputs(build,meta.imported)
  return results
}
function verifyBuiltConsumers(build,targets){
  const exe=process.platform==='win32'?'.exe':''
  const libExt=process.platform==='win32'&&fs.existsSync(path.join(build,'bin/rxbin.lib'))?'.lib':'.a'
  const mustExist=[]
  if(targets.includes('stage-product')){
    mustExist.push(
      'bin/crexx'+exe,'bin/rxc'+exe,'bin/rxc-b'+exe,'bin/rxc-c'+exe,'bin/rxas'+exe,'bin/rxlink'+exe,'bin/rxbvm'+exe,
      'bin/library.rxbin','bin/rxcexits.rxbin','bin/classlib.rxbin','bin/classlib_native.rxbin',
      'bin/rxfnsg.rxbin','bin/rxfnsc.rxbin','bin/rxfnsl.rxbin',
      'bin/rxid.rxplugin','bin/rx_keyaccess.rxplugin','bin/rxplatform.rxplugin','bin/rxcstream.rxplugin','bin/rxfs.rxplugin',
      'bin/providers/rx_hash.rxplugin','bin/providers/rx_hash'+libExt
    )
  }
  if(targets.includes('stage-optional')){
    mustExist.push('example-artifacts/functions/array-formatting/arrayformatdemo.rxbin')
  }
  for(const plug of ['sqlite','vector']){
    if(targets.includes(plug))mustExist.push('bin/rx'+plug+'.rxplugin','bin/providers/rx'+plug+'.rxplugin')
    if(targets.includes(plug+'_static'))mustExist.push('bin/providers/rx'+plug+libExt)
  }
  for(const rel of mustExist){
    const full=path.join(build,rel)
    const st=fs.statSync(full,{throwIfNoEntry:false})
    if(!st?.isFile()||st.size===0)throw Error('missing or empty verified build output '+rel)
  }
  // Execute real tool and consumer invocations in an isolated temporary directory
  // (matching scripts/qa-installed.cjs:69-74) so neither a receipt nor .ninja_log
  // alone can pass consumer verification, while keeping main separate from the build tree.
  if(targets.includes('stage-product')){
    const os=require('node:os')
    const ctx=readCMakeContext(build)
    const srcRoot=ctx.srcRoots[0]||path.resolve(__dirname,'..')
    const toolsDir=path.resolve(build,'bin')
    const rxc=path.join(toolsDir,'rxc'+exe)
    const rxas=path.join(toolsDir,'rxas'+exe)
    const rxlink=path.join(toolsDir,'rxlink'+exe)
    const vm=fs.existsSync(path.join(toolsDir,'rxvm'+exe))?path.join(toolsDir,'rxvm'+exe):path.join(toolsDir,'rxbvm'+exe)
    const env={...process.env,CREXX_HOME:path.resolve(build),PATH:toolsDir+path.delimiter+(process.env.PATH||'')}
    const work=fs.mkdtempSync(path.join(os.tmpdir(),'crexx-prove-consumer-'))
    const runChecked=(tool,args,expectedOut)=>{
      const res=spawnSync(tool,args,{cwd:work,env,encoding:'utf8'})
      if(res.error)throw res.error
      const out=(res.stdout||'').replaceAll('\r\n','\n')
      const err=(res.stderr||'').replaceAll('\r\n','\n')
      if(res.status!==0||(expectedOut!==undefined&&(out!==expectedOut||err))){
        throw Error(`consumer check failed: ${tool} ${args.join(' ')} (status=${res.status})\n${out}${err}`)
      }
      return out
    }
    try{
      const helpOut=runChecked(rxc,['-h'])
      if(!helpOut.trim())throw Error('empty rxc -h output')
      const demo=path.resolve(build,'example-artifacts/functions/array-formatting/arrayformatdemo.rxbin')
      const exSrc=path.join(srcRoot,'examples/functions/array-formatting/array_formatting_example.crexx')
      const exOut=path.join(srcRoot,'examples/functions/array-formatting/array_formatting_example.out')
      if(targets.includes('stage-optional')&&fs.existsSync(demo)&&fs.existsSync(exSrc)&&fs.existsSync(exOut)){
        runChecked(rxc,['-x','--no-exe-import','-i',toolsDir,'-i',path.dirname(demo),'-o','format',exSrc])
        runChecked(rxas,['-o','format','format'])
        const expected=read(exOut).replaceAll('\r\n','\n')
        runChecked(vm,['format.rxbin',demo,path.join(toolsDir,'library.rxbin')],expected)
      }else{
        fs.writeFileSync(path.join(work,'smoke.crexx'),'options levelb\nsay 6 * 7\n')
        runChecked(rxc,['--no-exe-import','-i',toolsDir,'-o','smoke','smoke.crexx'])
        runChecked(rxas,['-o','smoke','smoke'])
        runChecked(rxlink,['-o','smoke-linked','smoke.rxbin',path.join(toolsDir,'library.rxbin')])
        runChecked(vm,['smoke-linked.rxbin'],'42\n')
      }
    }finally{
      fs.rmSync(work,{recursive:true})
    }
  }
}
function proveReuse(build,jobs,targets=['stage-product','stage-optional','sqlite','sqlite_static','vector','vector_static']){
  const importMeta=JSON.parse(read(path.join(build,'qa-import.json')))
  const restored=importMeta.imported
  for(const name of ['rxbin','platform']){
    const pattern=new RegExp('(?:^|/)(?:lib)?'+name+'\\.(a|lib)$','i')
    if(!Object.keys(restored).some(n=>pattern.test(n)))
      throw Error('no authenticated archive for '+name+(importMeta.rejectReason?' ('+importMeta.rejectReason+')':''))
  }
  const result=buildTargets(build,jobs,targets)
  if(result.compiled||result.archives||result.links||result.bytecode){
    throw Error(`unchanged targets rebuilt producers (compiled=${result.compiled}, archives=${result.archives}, links=${result.links}, bytecode=${result.bytecode})`)
  }
  verifyBuiltConsumers(build,targets)
  return result
}
if(require.main===module){
  const [op,b,d,...targets]=process.argv.slice(2)
  if(op==='build')buildTargets(b,d,targets)
  else if(op==='prove')proveReuse(b,d,targets.length?targets:undefined)
  else if(op==='restore')console.log(op,materialize(b,d).length,'actions')
  else if(op==='save')console.log(op,capture(b,d,targets[0]).length,'actions')
  else throw Error('unknown operation')
}
module.exports={
  inputPolicy,materialize,capture,graph,buildTargets,proveReuse,classifyEdge,analyzeCustomEdge,canonicalizeCommand,
  compatibilityError,compatible,nativeRule,linkerRule,sideEffectErrors,linkerSideEffectErrors,bindings,
  slash,isWindowsPath,isAbsPath,normPath,joinPath,canonPath,relToBuild,
  unwrapCmd,hasUnsafeShellSyntax,tokenizeCommand,isNoopHook,toolBase,isOutput,stagingCmake
}

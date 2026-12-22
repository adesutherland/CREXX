// Only manifest entries can become files. The transport uses a flat ustar
// with numbered blobs, so an archive never gets to choose extraction paths.
const fs = require('node:fs')
const path = require('node:path')
const os = require('node:os')
const z = require('node:zlib')
const {execFileSync} = require('node:child_process')
const {isDeepStrictEqual:equal} = require('node:util')
const {profile,profiles,hash,sourceKey,generations} = require('./qa-plan.cjs')
const {pinFor,compatibility,BOOTSTRAP_LIBRARY_FILES} = require('./qa-seed.cjs')
const read = file => JSON.parse(fs.readFileSync(file))
const digest = file => hash(fs.readFileSync(file))
const assert = (condition, message) => {if(!condition)throw Error(message)}
const platform = (p=profile()) => p.startsWith('macos-')?'Darwin':p.startsWith('windows-')?'Windows':'Linux'
function features() {
  if(profile()!=='macos-arm64')return []
  return execFileSync('/usr/sbin/sysctl',['hw.optional'],{encoding:'utf8'}).split('\n')
    .filter(x=>x.endsWith(': 1')).map(x=>x.split(':')[0]).sort()
}
function host() {
  const p=profile()
  assert(profiles.includes(p) && platform()===os.type().replace('Windows_NT','Windows') &&
    process.arch===(p.endsWith('arm64')?'arm64':'x64'),'incorrect profile')
  if(!process.env.GITHUB_ACTIONS)return
  if(platform()==='Darwin')assert(os.release().split('.')[0]==='24','expected macOS 15')
  if(platform()==='Linux')assert(/^ID=ubuntu$/m.test(fs.readFileSync('/etc/os-release','utf8')) &&
    /^VERSION_ID="24\.04"$/m.test(fs.readFileSync('/etc/os-release','utf8')),'expected Ubuntu 24.04')
  if(platform()==='Windows')assert(os.release().startsWith('10.0.26100'),'expected Windows 2025')
}
function safe(name,seen) {
  assert(typeof name==='string' && !/[\\:\x00-\x1f]/.test(name) && !name.split('/').some(v=>
    !v||/[. ]$/.test(v)||/^(?:con|prn|aux|nul|com[1-9]|lpt[1-9])(?:\.|$)/i.test(v)),'unsafe package member')
  const key=name.normalize('NFC').toLowerCase()
  assert(!seen.has(key),'duplicate package path')
  seen.add(key)
}
const tools = {
  'boot-runtime':['rxc-boot','rxas-boot'],dependencies:['lemon','re2c'], 'bootstrap-tools':['rxc-boot','rxas-boot'],
  'public-rxc':['rxc'],vm:['rxbvm'],bootstrap:['rxforge','rxcpack','llrxascataloggen','crexx-import-image','rxpa-contract','crexx-provider-package'],
  'toolchain-g0':['rxc-b','rxas','rxlink','rxdas','rxlang','crexx-contract'],
  'compiler-g0':['rxbvm'], product:['crexx','rxc-c','llrexx','rxdb','rxbuild','rxpp','rxvme','rxbvme']
}
function validate(kind,dir,files) {
  const p=profile(), ext=p.startsWith('windows-')?'.exe':''
  const names=Object.keys(files)
  const required=[...(tools[kind]||[])]
  if(['compiler-g0','vm'].includes(kind)&&p!=='windows-msvc') required.push('rxtvm')
  for(const tool of required)assert(files['bin/'+tool+ext]?.mode===493,'absent or non-executable '+tool)
  assert(names.length>0,'empty package')
  if(kind==='foundation')assert(names.some(n=>/(?:lib)?rxbin\.(a|lib)$/.test(n)),'rxbin archive missing')
  if(kind==='native')assert(names.some(n=>n.endsWith('.rxplugin')),'providers missing')
  if(kind==='toolchain-g0')assert(files['L1/llsyntax.rxas']?.sha && files['L1/llsyntax.rxas'].sha===files['L2/llsyntax.rxas']?.sha,'Level L convergence')
  if(kind==='libraries')for(const name of ['library','rxcexits','classlib','rxfnsc','rxfnsg','rxfnsl','llctarget','llccompiler','llcdynamic','llrexx','llcbrowser'])
    assert(files['bin/'+name+'.rxbin'],'library missing '+name)
  if(kind==='bootstrap-library'){
    const m=read(path.join(dir,'bootstrap-library.json'))
    assert(m.schema===1 && m.compatibility===compatibility(p,kind),'bootstrap-library interface mismatch')
    for(const req of BOOTSTRAP_LIBRARY_FILES)assert(files[req],'bootstrap-library missing '+req)
    const actual=Object.fromEntries(names.filter(n=>n!=='bootstrap-library.json').map(n=>[n,files[n].sha]))
    assert(equal(actual,m.files),'bad bootstrap-library inventory')
  }
  if(['boot-runtime','bootstrap-tools','public-rxc','vm','bootstrap','toolchain-g0','libraries','product'].includes(kind)){
    const manifestPath=path.join(dir,'host.json')
    if(kind!=='libraries'||fs.existsSync(manifestPath)){
      const manifest=read(manifestPath)
      const h=Object.fromEntries(manifest.header.map(l=>l.split('=')))
      assert(Object.keys(h).length===manifest.header.length && h.FORMAT==='1' && h.HOST_OS===platform() &&
        h.HOST_ARCH.toLowerCase().replace('amd64','x86_64')===(p.endsWith('arm64')?'arm64':'x86_64') &&
        h.HOST_POINTER_BITS==='64' && (h.JIT==='ON'||kind==='bootstrap-tools'&&h.JIT==='OFF'&&(process.env.CREXX_QA_SEED_MODE==='candidate'||pinFor(p,kind))) && /^\d+$/.test(h.RXBIN) &&
        /^[0-9a-f]{64}$/.test(h.CREXX_RXAS_CATALOG_FINGERPRINT) && /^\d+\.\d+\.\d+$/.test(h.CREXX_VERSION_CORE),'bad host manifest')
      const abi=p==='windows-msvc'?'PE-MSVC-LITTLE_ENDIAN':p==='windows-mingw'?'PE-GNU-LITTLE_ENDIAN':
        platform()==='Darwin'?'MachO-LITTLE_ENDIAN-'+h.HOST_ARCH:null
      assert(abi?h.HOST_ABI===abi:/^ELF-.*-LITTLE_ENDIAN$/.test(h.HOST_ABI),'host ABI')
      assert(Object.keys(manifest.files).length>0,'empty host manifest')
      for(const [n,v] of Object.entries(manifest.files))assert(n.startsWith('bin/')&&files[n]?.sha===v,'host digest')
    }
  }
  if(generations.includes(kind)||['dependencies','forge','fixtures'].includes(kind)){
    const gen=generations.includes(kind), file=(gen?'generation':kind)+'.json'
    const m=read(path.join(dir,file))
    if(gen){
      assert(m.schema===2 && m.generation===kind.slice(-2).toUpperCase(),'wrong generation')
      if(kind==='compiler-g0')assert(m.compatibility===compatibility(p,kind)&&m.predecessor===null,'seed interface mismatch')
      else assert(m.opt_level===Number(process.env.CREXX_QA_GENERATION_OPT_LEVEL||1)&&/^[a-f0-9]{64}$/.test(m.predecessor),'generation options')
    }
    const actual=Object.fromEntries(names.filter(n=>![file,'isa.json'].includes(n)).map(n=>[n,files[n].sha]))
    assert(equal(actual,gen||kind==='fixtures'?m.files:m),'bad package inventory')
  }
  if(['forge','product','toolchain-g0'].includes(kind)&&!p.endsWith('arm64')){
    const isa=read(path.join(dir,'isa.json'))
    assert(isa.target==='x86-64','ISA target')
    const expected=kind==='forge'?names.filter(n=>n==='bin/librxstdlib_forge.a'||n.startsWith('objects/')&&files[n].sha!==files['bin/librxstdlib_forge_wasm.a']?.sha):
      (kind==='product'?['llperf','rxvme','rxc-c','llrexx']:tools[kind]).map(t=>'bin/'+t+ext)
    assert(expected.length>0&&expected.every(n=>files[n]&&isa.files[n]===files[n].sha),'missing x86-64 proof')
    for(const [n,s] of Object.entries(isa.files))assert(files[n]?.sha===s,'wrong x86-64 proof')
  }
}
function inventory(dir) {
  const files={}, seen=new Set()
  function scan(rel) {
    const root=path.join(dir,rel)
    for(const entry of fs.readdirSync(root,{withFileTypes:true}).sort((a,b)=>a.name.localeCompare(b.name,'en'))){
      const name=rel+entry.name, src=path.join(dir,name)
      safe(name,seen)
      if(entry.isDirectory()){scan(name+'/');continue}
      assert(entry.isFile()&&name!=='__proto__','unexpected file kind')
      const stat=fs.statSync(src)
      const exe=platform()==='Windows'?name.endsWith('.exe'):stat.mode&64
      files[name]={mode:exe?493:420,sha:digest(src),size:stat.size}
    }
  }
  scan('')
  return files
}
function header(name,size) {
  const block=Buffer.alloc(512)
  const oct=(i,n,len=8)=>block.write(n.toString(8).padStart(len-1,'0')+'\0',i,len,'ascii')
  block.write(name);oct(100,420);oct(108,0);oct(116,0);oct(124,size,12);oct(136,0,12)
  block.fill(32,148,156);block[156]=48;block.write('ustar\0'+'00',257)
  oct(148,block.reduce((a,b)=>a+b,0),7)
  return block
}
function pack(kind,archive,dir) {
  host()
  const files=inventory(dir)
  validate(kind,dir,files)
  const metadata={schema:4,kind,profile:profile(),key:sourceKey(kind),commit:process.env.GITHUB_SHA||
    execFileSync('git',['rev-parse','HEAD'],{encoding:'utf8'}).trim(),features:features(),files}
  const fd=fs.openSync(archive,'wx')
  function add(name,data) {
    const pad=Buffer.alloc((512-data.length%512)%512)
    fs.writeFileSync(fd,z.gzipSync(Buffer.concat([header(name,data.length),data,pad]),{level:3}))
  }
  try{
    add('manifest.json',Buffer.from(JSON.stringify(metadata)))
    let i=0
    for(const name of Object.keys(files))add(String(i++),fs.readFileSync(path.join(dir,name)))
    fs.writeFileSync(fd,z.gzipSync(Buffer.alloc(1024)))
  }finally{fs.closeSync(fd)}
}
function unpack(kind,archive,dir,inspect=false) {
  if(!inspect)host()
  const data=z.gunzipSync(fs.readFileSync(archive),{maxOutputLength:1536*1024*1024})
  let offset=0
  function next(name) {
    const h=data.subarray(offset,offset+512)
    const len=parseInt(h.toString('ascii',124,135),8)
    assert(Number.isSafeInteger(len)&&len>=0&&h.equals(header(name,len)),'invalid tar member')
    offset+=512
    const payload=data.subarray(offset,offset+len)
    offset+=Math.ceil(len/512)*512
    assert(payload.length===len,'truncated file')
    return payload
  }
  const meta=JSON.parse(next('manifest.json')),p=profile(),pin=pinFor(p,kind)
  assert(meta.schema===4&&meta.profile===p&&meta.kind===kind&&meta.key===sourceKey(kind)&&
    /^[0-9a-f]{40}$/.test(meta.commit)&&(!pin||pin.commit===meta.commit),'stale package')
  if(!inspect&&p==='macos-arm64'&&['forge','product','toolchain-g0'].includes(kind)){
    const available=new Set(features())
    assert(meta.features.length>0&&meta.features.every(f=>available.has(f)),'host features differ')
  }
  const tmp=fs.mkdtempSync(path.join(path.dirname(dir),'qa-unpack-'))
  try{
    const seen=new Set()
    let i=0
    for(const [name,entry] of Object.entries(meta.files)){
      safe(name,seen)
      const bytes=next(String(i++))
      assert(bytes.length===entry.size&&hash(bytes)===entry.sha&&[420,493].includes(entry.mode),'invalid file')
      const dest=path.join(tmp,name)
      fs.mkdirSync(path.dirname(dest),{recursive:true})
      fs.writeFileSync(dest,bytes,{mode:entry.mode,flag:'wx'})
    }
    assert(data.subarray(offset).equals(Buffer.alloc(1024)),'extra archive data')
    validate(kind,tmp,meta.files)
    if(!inspect){assert(!fs.existsSync(dir),'destination exists');fs.renameSync(tmp,dir)}
    return meta
  }finally{if(fs.existsSync(tmp))fs.rmSync(tmp,{recursive:true})}
}
if(require.main===module){
  const [op,kind,archive,dir]=process.argv.slice(2)
  if(op==='key')console.log(sourceKey(kind))
  else if(op==='pack')pack(kind,archive,dir)
  else if(['inspect','unpack'].includes(op))unpack(kind,archive,dir,op==='inspect')
  else throw Error('unknown operation')
}
module.exports={pack,unpack,inventory,validate,sourceKey,tools,digest,safe}

module.exports.portable = kind => ['forge','product','toolchain-g0'].includes(kind)&&profile()!=='macos-arm64'
module.exports.isaMembers = (kind,hashes)=>{
  if(!module.exports.portable(kind))return new Set()
  const ext=profile().startsWith('windows-')?'.exe':''
  return new Set(kind==='forge'?Object.keys(hashes).filter(n=>n==='bin/librxstdlib_forge.a'||n.startsWith('objects/')&&hashes[n]!==hashes['bin/librxstdlib_forge_wasm.a']):
    (kind==='product'?['llperf','rxvme','rxc-c','llrexx']:tools[kind]).map(t=>'bin/'+t+ext))
}

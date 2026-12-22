// Pull by immutable digest. A missing tag may be built from source, whereas
// an approved seed must always match its commit, key and registry digest.
const fs=require('node:fs'), path=require('node:path')
const {spawnSync}=require('node:child_process')
const {profiles,graph,generations,kinds,sourceKey}=require('./qa-plan.cjs')
const {pinFor}=require('./qa-seed.cjs')
const {unpack,digest}=require('./qa-package.cjs')
const env=process.env
function command(program,args,{cwd,input,absent=false}={}){
  const local={...env}
  if(program!=='gh')delete local.GH_TOKEN
  const r=spawnSync(program,args,{encoding:'utf8',env:local,cwd,input,maxBuffer:16<<20})
  if(r.status===0)return r.stdout.trim()
  if(absent&&/manifest unknown|name unknown|not found|\b404\b/i.test(r.stderr))return null
  throw Error(program+' '+args[0]+' failed ('+r.status+')')
}
function allowed(list,e=env){
  if(e.GITHUB_REF!=='refs/heads/develop'||e.GITHUB_WORKFLOW_REF!==e.GITHUB_REPOSITORY+'/.github/workflows/build.yml@refs/heads/develop')return false
  if(e.GITHUB_EVENT_NAME==='push')return true
  if(e.GITHUB_EVENT_NAME!=='workflow_dispatch')return false
  const lane=JSON.parse(fs.readFileSync(e.GITHUB_EVENT_PATH)).inputs?.lane
  return lane==='qa-bootstrap'?list.length>0&&list.every(k=>['bootstrap-tools','bootstrap-library'].includes(k)):
    ['qa-generations','qa-generations-fresh'].includes(lane)&&list.every(k=>generations.includes(k))
}
function verify(file,commit){
  const repo=env.GITHUB_REPOSITORY
  command('gh',['attestation','verify',file,'--repo',repo,'--signer-workflow',repo+'/.github/workflows/build.yml',
    '--source-ref','refs/heads/develop',...(commit?['--source-digest',commit]:[])])
}
function exchange(kind,profile,dir,work,publish,used={}){
  const pin=pinFor(profile,kind)
  const repo=env.GITHUB_REPOSITORY
  const image='ghcr.io/'+repo.toLowerCase()+'/qa-'+kind
  const tag=image+':'+profile+'-'+sourceKey(kind)
  const name=kind+'.tar.gz',file=path.join(dir,name)
  fs.mkdirSync(work)
  let id=pin?.digest||command('oras',['resolve',tag],{absent:true})
  let sent=false
  if(!id){
    if(!publish)throw Error('no matching tag')
    if(pin||!fs.existsSync(file))throw Error('no qualified archive')
    verify(file,env.GITHUB_SHA)
    unpack(kind,file,path.join(work,'inspect'),true)
    command('oras',['push',tag,'--annotation','org.opencontainers.image.source='+env.GITHUB_SERVER_URL+'/'+repo,
      '--annotation','org.opencontainers.image.revision='+env.GITHUB_SHA,name+':application/gzip'],{cwd:dir})
    sent=true
    id=command('oras',['resolve',tag])
  }
  if(!/^sha256:[a-f0-9]{64}$/.test(id))throw Error('invalid digest')
  // Even an interrupted verification may have read the version. Protect it.
  used[kind]=id
  command('oras',['pull',image+'@'+id,'--output',work])
  const local=path.join(work,name)
  const candidate=publish&&env.CREXX_QA_SEED_MODE==='candidate'&&['bootstrap-tools','bootstrap-library','compiler-g0'].includes(kind)
  verify(local,(sent||candidate)?env.GITHUB_SHA:pin?.commit)
  if((sent||candidate)&&digest(file)!==digest(local))throw Error('readback differs')
  unpack(kind,local,publish?path.join(work,'check'):path.join(dir,kind),publish)
  return {state:publish?(sent?'published':'unchanged'):'hit',id,tag}
}
function main(){
  const profile=env.CREXX_QA_PROFILE, publish=env.OPERATION==='publish'
  const list=env.KIND==='auto'?kinds(profile):env.KIND.trim().split(/\s+/)
  if(!profiles.includes(profile)||!['publish','restore'].includes(env.OPERATION)||
    new Set(list).size!==list.length||list.some(k=>!Object.hasOwn(graph,k))||publish&&!allowed(list))throw Error('exchange request refused')
  const dir=path.resolve(env.DESTINATION)
  if(!publish)fs.mkdirSync(dir)
  const temp=fs.mkdtempSync(path.join(env.RUNNER_TEMP,'qa-oci-'))
  const used={}
  try{
    env.DOCKER_CONFIG=path.join(temp,'docker')
    fs.mkdirSync(env.DOCKER_CONFIG)
    let parser='disabled'
    if(!(list.every(k=>['bootstrap-tools','bootstrap-library'].includes(k))&&env.CREXX_QA_SEED_MODE==='candidate')&&!profile.startsWith('windows-')&&!list.every(k=>generations.includes(k))){
      parser=publish?fs.readFileSync(path.join(dir,'parser-revision'),'utf8').trim():
        env.REQUESTED_PARSER||env.CREXX_QA_DSL_REVISION||command('git',['ls-remote',
          'https://github.com/adesutherland/DSL-Syntax-Highlighter.git','refs/heads/develop']).split(/\s/)[0]
      if(!/^[0-9a-f]{40}$/.test(parser))throw Error('invalid parser revision')
    }
    env.CREXX_QA_DSL_REVISION=parser
    if(parser!=='disabled')fs.appendFileSync(env.GITHUB_ENV,'CREXX_QA_DSL_REVISION='+parser+'\n')
    let ready=true
    try{command('oras',['login','ghcr.io','-u',env.GITHUB_ACTOR,'--password-stdin'],{input:env.GH_TOKEN})}
    catch(err){if(publish)throw err;ready=false}
    const results={hit:[],unchanged:[],published:[]}, digests={}
    for(const kind of list){
      let message
      try{
        if(!ready)throw Error('registry unavailable')
        const {state,id,tag}=exchange(kind,profile,dir,path.join(temp,kind),publish,used)
        results[state].push(kind)
        digests[kind]=id
        message=state+' '+tag+' at '+id
      }catch(e){
        if(publish||pinFor(profile,kind))throw Error('required '+profile+' '+kind+' failed: '+e.message.split('\n')[0])
        message=profile+' '+kind+' miss ('+(/^(oras |gh |no matching tag|registry unavailable)/.test(e.message)?e.message:'validation failed')+')'
      }
      fs.appendFileSync(env.GITHUB_STEP_SUMMARY,'- '+message+'\n')
      console.log(message)
    }
    const output={status:publish?(results.published.length?'published':'unchanged'):
      results.hit.length===list.length?'hit':results.hit.length?'partial':'miss',
      hits:results.hit.join(' '),path:results.hit.length?dir.replaceAll('\\','/'):'',
      published:results.published.join(' '),unchanged:results.unchanged.join(' '),parser,
      digests:JSON.stringify(digests),seed:(['bootstrap-tools','bootstrap-library'].filter(k=>list.includes(k))
        .map(k=>pinFor(profile,k)?.digest).filter(Boolean).join(' '))||'unselected'}
    for(const [key,value] of Object.entries(output))fs.appendFileSync(env.GITHUB_OUTPUT,key+'='+value+'\n')
  }finally{
    // One record per exchange, including a complete miss. A missing record
    // prevents cleanup. No registry write permission is needed in readers.
    console.log('CREXX_QA_USE_V1 '+JSON.stringify({profile,publish,used}))
    fs.rmSync(temp,{recursive:true})
  }
}
if(require.main===module)main()
module.exports={allowed,exchange}

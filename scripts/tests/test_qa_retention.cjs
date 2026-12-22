'use strict'
const test = require('node:test')
const assert = require('node:assert/strict')
const fs = require('node:fs')
const path = require('node:path')
const {execFileSync} = require('node:child_process')
const {create,cleanup} = require('../../tools/qa_workspace.cjs')
const {profiles,kinds} = require('../qa-plan.cjs')
const {sweep,preview,usage,candidates,exchanges,readers,managed} = require('../qa-retention.cjs')

const repo = 'adesutherland/CREXX', build = '.github/workflows/build.yml'
const env = {GITHUB_REPOSITORY:repo,GITHUB_EVENT_NAME:'push',GITHUB_REF:'refs/heads/develop',QA_PREVIOUS_SNAPSHOT:'b'.repeat(40),
  GITHUB_WORKFLOW_REF:repo+'/'+build+'@refs/heads/develop',GITHUB_SHA:'a'.repeat(40),GITHUB_RUN_ID:'400'}
const day = 86400000, now = Date.UTC(2027,1,1)
const ago = n => new Date(now - n*day).toISOString()
const hex = n => n.toString(16).padStart(64,'0')
const digest = n => 'sha256:'+hex(n)
const host = 'linux-x86_64'
const version = (n,age) => ({id:n,name:digest(n),created_at:ago(age),updated_at:ago(age),
  metadata:{container:{tags:[host+'-'+hex(1000+n)]}}})
const marker = (profile,used,publish=false) => ago(0)+' CREXX_QA_USE_V1 '+JSON.stringify({profile,publish,used})+'\r\n'
const publish = 'Publish missing packages and verify immutable readback'
const publisher = (id,name,step) => ({id,name,steps:[{name:step,conclusion:'success'}],
  status:'completed',completed_at:ago(0),conclusion:'success',run_attempt:1})
const apiPath = 'users/adesutherland/packages/container/crexx%2Fqa-vm/versions/'

test('only old, unambiguous, single host package versions qualify after 14 idle days',()=>{
  const v = version(3,14)
  const select = (candidate,kind='vm') => candidates(kind,[candidate,version(2,2),version(1,1)],now-14*day)
  assert.equal(select(v).length,1)
  assert.equal(select({...v, updated_at:new Date(now-14*day+1).toISOString()}).length,0)
  for (const kind of ['bootstrap-tools','bootstrap-library','compiler-g0','toolchain-g1','toolchain-g2',
    'vm-qual-rxbin','vm-qual-rxbin-v1','unrelated']) {
    assert(!managed.has(kind))
    assert.equal(select(v,kind).length,0)
  }
  for (const tags of [[],['latest'],['other-'+hex(7)],[...v.metadata.container.tags,'manual']])
    assert.equal(select({...v,metadata:{container:{tags}}}).length,0)
  assert.equal(candidates('vm',[version(4,45),version(3,50)],now-14*day).length,0)
  assert.ok(!managed.has('bootstrap-tools'))
})
test('an empty exchange is recorded distinctly from absent or damaged evidence',()=>{
  assert.deepEqual(usage(marker(host,{}),1),[{profile:host,publish:false,used:{}}])
  for(const bad of ['',marker(host,{vm:'bad'}),marker('other',{}),marker(host,{other:digest(1)}),
    marker(host,{vm:[digest(6)]}),marker(host,{})+marker(host,{}),'CREXX_QA_USE_V1 {'])
    assert.throws(()=>usage(bad,1))
})
test('the exchange reports a resolved version even if the registry pull fails', t=>{
  const root=create()
  t.after(()=>cleanup(root))
  const fake=path.join(root,'registry.cjs')
  fs.writeFileSync(fake,`
    require('node:child_process').spawnSync=(program,args)=>{
      if(program!=='oras')throw Error('Unexpected tool')
      if(args[0]==='login')return {status:0,stdout:''}
      if(args[0]==='resolve')return {status:0,stdout:'${digest(43)}'}
      if(args[0]==='pull')return {status:1,stderr:'unavailable'}
      throw Error('Unexpected operation')
    }`)
  const log=execFileSync(process.execPath,['--require',fake,path.resolve(__dirname,'../qa-package-exchange.cjs')],{
    encoding:'utf8',cwd:path.resolve(__dirname,'../..'),
    env:{PATH:process.env.PATH,SystemRoot:process.env.SystemRoot,CREXX_QA_PROFILE:'windows-msvc',
      GITHUB_REPOSITORY:repo,KIND:'vm',OPERATION:'restore',RUNNER_TEMP:root,
      DESTINATION:path.join(root,'restore'),GITHUB_STEP_SUMMARY:path.join(root,'summary'),
      GITHUB_OUTPUT:path.join(root,'output')}})
  assert.match(log,/vm miss/)
  assert.deepEqual(usage(log,1)[0].used,{vm:digest(43)})
})

function scenario() {
  const deleted=[], logs=new Map(), jobs=new Map()
  const run=(id,age)=>({id,head_sha:id===400?env.GITHUB_SHA:'b'.repeat(40),path:build,
    event:'push',head_branch:'develop',status:id===400?'in_progress':'completed',run_attempt:1,updated_at:ago(age)})
  const current=run(400,0),prior=run(100,30),retry=run(200,1)
  // This is a failed older attempt on master against develop using only VM inputs.
  Object.assign(retry,{path:'.github/workflows/sanitizers.yml',head_branch:'master',
    created_at:ago(28),run_attempt:2,conclusion:'failure'})
  for(const run of [current,prior]){
    const list=[publisher(run.id+50,'Publish Dev Snapshot','Publish dev snapshot release')]
    for(const [i,p] of profiles.entries()){
      const id=run.id+i+1
      list.push(publisher(id,'Verify GitHub Packages on '+p,publish))
      const used=Object.fromEntries(kinds(p).map(k=>[k,digest(k==='vm'&&p===host?(run===prior?4:3):id)]))
      logs.set(id,marker(p,used,true))
    }
    jobs.set(run.id,list)
  }
  jobs.set(200,[{...publisher(201,'Memory','Restore compatible VM producers, libraries and sealed images'),
    conclusion:'failure',run_attempt:1},publisher(202,'Other','Other')])
  logs.set(201,marker(host,{vm:digest(5)}))
  const runs=[current,retry,prior]
  const list=[version(1,1),version(2,4),version(3,20),version(4,21),version(5,23),version(6,26)]
  const state={runs,logs,jobs,deleted,live:list[5],head:env.GITHUB_SHA,policies:{}}
  const api=(url,method='GET')=>{
    if(method==='DELETE'){deleted.push(url); return}
    if(url.startsWith('repos/'+repo+'/git/ref/'))return {object:{type:'commit',sha:state.head}}
    if(url.includes('/contents/.github/qa?ref=')){
      const branch=url.split('=')[1]
      return state.policies[branch] ? [{type:'file',name:'approved-seeds.json',sha:branch==='master'?prior.head_sha:current.head_sha}] : []
    }
    if(url.includes('/git/blobs/')){
      const sha=url.split('/').pop()
      const text=state.policies[sha===prior.head_sha?'master':'develop']
      return {sha,encoding:'base64',content:Buffer.from(text).toString('base64')}
    }
    if(url.startsWith('users/adesutherland/packages/container/crexx%2Fqa-')){
      if(url.includes('/versions?'))return url.startsWith(apiPath.slice(0,-1))?list:[]
      if(url.startsWith(apiPath))return state.live
      return {name:decodeURIComponent(url.split('/').pop()),package_type:'container',
        repository:{full_name:state.owner||repo}}
    }
    if(url.includes('/workflows/build.yml/runs?'))return {total_count:1,workflow_runs:[
      url.includes('head_sha='+current.head_sha)?current:prior]}
    if(url.includes('/actions/runs?'))return {total_count:state.total??runs.length,workflow_runs:runs}
    const job=url.match(/runs\/(\d+)\/jobs\?filter=all&/)
    if(job){const rows=jobs.get(+job[1]);return {total_count:rows.length,jobs:rows}}
    const log=url.match(/jobs\/(\d+)\/logs$/)
    if(log)return logs.get(+log[1])
    const attempt=url.match(/runs\/(\d+)\/attempts\/1\/logs$/)
    if(attempt)return jobs.get(+attempt[1]).map(j=>logs.get(j.id)).join('\n')
    throw Error('Unexpected endpoint '+url)
  }
  return Object.assign(state,{api})
}
test('dry run and automatic retirement keep recent reads, the snapshot and its rollback',()=>{
  const s=scenario()
  assert.equal(sweep(s.api,env,now,false),1)
  assert.deepEqual(s.deleted,[])
  assert.equal(sweep(s.api,env,now,true),1)
  assert.deepEqual(s.deleted,[apiPath+'6'])
})
test('local preview reads the actual rollback and can never retire a version',()=>{
  const s=scenario()
  s.runs[0].status='completed'
  const marker='CREXX_QA_ROLLBACK_V1 '+env.QA_PREVIOUS_SNAPSHOT+'\n'
  s.logs.set(450,marker)
  assert.equal(preview(s.api,now),1)
  assert.throws(()=>sweep(s.api,env,now,true),/Unverified caller/)
  for(const log of ['',marker+marker,'CREXX_QA_ROLLBACK_V1 missing']){
    s.logs.set(450,log)
    assert.throws(()=>preview(s.api,now),/rollback reference/)
  }
  assert.deepEqual(s.deleted,[])
})
test('a selected digest on either branch is retained, including changes during selection',()=>{
  const policy=JSON.stringify({schema:1,profiles:{[host]:{library:{digest:digest(6)}}}})
  for(const branch of ['master','develop']){
    const s=scenario()
    s.policies[branch]=policy
    assert.equal(sweep(s.api,env,now,true),0)
    s.policies[branch]='{"schema":2}'
    assert.throws(()=>sweep(s.api,env,now,true),/seed policy/)
    delete s.policies[branch]
    let reads=0
    assert.throws(()=>sweep((url,method)=>{
      if(url.endsWith('/contents/.github/qa?ref='+branch) && ++reads===2) s.policies[branch]=policy
      return s.api(url,method)
    },env,now,true),/Newly pinned/)
    assert.deepEqual(s.deleted,[])
  }
})
test('incomplete evidence, active readers, changed references or identity stop automatic cleanup',()=>{
  for(const change of [
    s=>s.logs.delete(201),s=>s.logs.set(201,'truncated'),s=>s.jobs.get(100).pop(),
    s=>s.runs[1].status='queued',s=>s.head='c'.repeat(40),s=>s.owner='another/repo',
    s=>s.total=1001,s=>s.live=version(7,26),s=>s.live={...s.live,updated_at:ago(0)},
    s=>s.jobs.get(100)[0].steps[0].conclusion='skipped'
  ]){
    const s=scenario()
    change(s)
    assert.throws(()=>sweep(s.api,env,now,true))
    assert.deepEqual(s.deleted,[])
  }
  const s=scenario()
  assert.throws(()=>sweep(s.api,{...env,GITHUB_EVENT_NAME:'pull_request'},now,true))
  assert.deepEqual(s.deleted,[])
})
test('a new reader or rerun between selection and deletion stops the sweep',()=>{
  const s=scenario()
  let inventories=0
  const api=(url,method)=>{
    if(url.includes('/actions/runs?') && ++inventories===2)
      s.runs[1]={...s.runs[1],run_attempt:3,updated_at:ago(0)}
    return s.api(url,method)
  }
  assert.throws(()=>sweep(api,env,now,true),/activity changed/)
  assert.deepEqual(s.deleted,[])
})
test('all local package exchange steps are visible to the usage scan',()=>{
  const directory=path.resolve(__dirname,'../../.github/workflows')
  for(const file of fs.readdirSync(directory).filter(n=>/\.ya?ml$/.test(n))){
    const text=fs.readFileSync(path.join(directory,file),'utf8')
    for(const step of text.split(/^      - /m)){
      const action=step.match(/^(?: +)?uses: (\.\/.github\/actions\/qa-(?:package|prepare))\s*$/m)
      if(!action)continue
      assert(readers.has('.github/workflows/'+file),file)
      const name=step.match(/^name: (.+)$/m)?.[1]||'Run '+action[1]
      assert(exchanges.has(name),file+' '+name)
    }
  }
})

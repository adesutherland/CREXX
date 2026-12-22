// Compare every restored OCI digest to the independent publisher's readback.
// A receipt proves identity. Re-run real tools on a fresh installed prefix too.
const fs=require('node:fs'),path=require('node:path')
const {execFileSync}=require('node:child_process')
const {kinds,profile}=require('./qa-plan.cjs')
const {isDeepStrictEqual:equal}=require('node:util')
// selection.json partitions the inputs seen by this particular producer.
// Validate the partition before attesting it and before replaying its graph.
function buildInputs(host,selection,portable){
  const {reused,built,digests}=selection||{}
  if(!Array.isArray(reused)||!Array.isArray(built)||
      !equal([...reused,...built].sort(),[...kinds(host)].sort())||
      !digests||Array.isArray(digests)||typeof digests!=='object'||
      !equal(Object.keys(digests).sort(),[...reused].sort())||
      Object.values(digests).some(d=>typeof d!=='string'||!/^sha256:[a-f0-9]{64}$/.test(d))||
      typeof portable!=='string'||(portable!==''&&!/^[0-9a-f]{64}$/.test(portable)))
    throw Error('invalid published build inputs')
  return {reused,built,digests,portable}
}
function verify(receipt,host,sha,restored){
  if(host.startsWith('windows-')?receipt.parser!=='disabled':!/^[a-f0-9]{40}$/.test(receipt.parser))
    throw Error('missing or invalid qualified parser revision')
  if(receipt.host!==host||receipt.commit!==sha||!equal(receipt.digests,restored)||
     !equal(Object.keys(restored).sort(),kinds(host).sort())||
     Object.values(restored).some(v=>!/^sha256:[a-f0-9]{64}$/.test(v)))throw Error('missing or changed published outputs')
}
function sourceRun(id,sha,api){
  if(!/^[a-f0-9]{40}$/.test(sha))throw Error('missing source commit')
  let run
  if(id==='latest'){
    const query='event=push&branch=develop&status=success&head_sha='+sha
    run=api('workflows/build.yml/runs?'+query).workflow_runs[0]
  }else{
    if(!/^[1-9]\d*$/.test(id))throw Error('source_run must name the successful develop push')
    run=api('runs/'+id)
  }
  if(!run||!Number.isSafeInteger(run.id)||run.id<1||(id!=='latest'&&String(run.id)!==id)||
     run.head_sha!==sha||run.path!=='.github/workflows/build.yml'||run.event!=='push'||
     run.head_branch!=='develop'||run.conclusion!=='success')throw Error('unqualified source run')
  return String(run.id)
}
function main(){
  const env=process.env, p=profile()
  const manifestDir=env.QA_SOURCE_RUN_DIR||(env.RUNNER_TEMP?path.join(env.RUNNER_TEMP,'qa-source-run'):'.')
  const manifest=path.join(manifestDir,'verified-'+p+'.json')
  const digests=JSON.parse(env.QA_DIGESTS||'{}')
  if(process.argv[2]==='publish'){
    const receipt={host:p,commit:env.GITHUB_SHA,parser:env.CREXX_QA_DSL_REVISION,digests}
    verify(receipt,p,env.GITHUB_SHA,digests)
    fs.mkdirSync(path.dirname(manifest),{recursive:true})
    fs.writeFileSync(manifest,JSON.stringify(receipt))
    return
  }
  // Manual sanitizer dispatches can check out a specific commit on another ref.
  const sha=execFileSync('git',['rev-parse','HEAD'],{encoding:'utf8'}).trim()
  const run=sourceRun(env.SOURCE_RUN,sha,endpoint=>JSON.parse(execFileSync('gh',
    ['api','repos/'+env.GITHUB_REPOSITORY+'/actions/'+endpoint])))
  if(process.argv[2]==='resolve'){
    fs.appendFileSync(env.GITHUB_OUTPUT,'run='+run+'\n')
    return
  }
  const receipt=JSON.parse(fs.readFileSync(manifest))
  if(process.argv[2]==='select'){
    verify(receipt,p,sha,receipt.digests)
    fs.appendFileSync(env.GITHUB_ENV,'CREXX_QA_DSL_REVISION='+receipt.parser+'\n')
    return
  }
  if(sha!==env.GITHUB_SHA)throw Error('replay checkout differs from the requested revision')
  verify(receipt,p,sha,digests)
  if(env.CREXX_QA_DSL_REVISION!==receipt.parser)throw Error('parser changed during restore')
  const product=env.QA_PRODUCT
  const actual=Object.keys(digests)
  if(!product||!fs.existsSync(path.join(product,'bin')))throw Error('product missing')
  const start=Date.now()
  execFileSync(process.execPath,[path.join(__dirname,'qa-installed.cjs'),product],{stdio:'inherit'})
  const summary=p+' reused '+actual.length+' matching package digests from run '+env.SOURCE_RUN+
    '. Installed consumers passed in '+Math.round((Date.now()-start)/1000)+' s. '+actual.join(', ')
  fs.appendFileSync(env.GITHUB_STEP_SUMMARY,summary+'\n')
  console.log(summary)
}
if(require.main===module)main()
module.exports={verify,buildInputs,sourceRun}

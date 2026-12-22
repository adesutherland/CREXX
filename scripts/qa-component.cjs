// Run the selected closure on a fresh runner. This entry point cannot publish.
const path=require('node:path')
const fs=require('node:fs')
const {execFileSync}=require('node:child_process')
const {plan,profiles}=require('./qa-plan.cjs')
const {coreJobs,select}=require('./ci-release-matrix.cjs')
const {materialize,buildTargets}=require('./qa-actions.cjs')
const {buildInputs}=require('./qa-reuse.cjs')

function matrix(host,component,mode){
  const rows=coreJobs(select('base','workflow_dispatch','refs/heads/develop'))
  const include=(host==='all'?profiles:[host]).map(profile=>{
    const request=plan(profile,component,mode)
    const id=({'windows-msvc':'windows-x64','linux-x86_64':'linux-x64'})[profile]||profile
    const row=profile==='windows-mingw'?{toolchain:'mingw',os:'windows-2025',platform:'windows',
      build_jobs:2,cmake_args:'-DCREXX_FORCE_SYSTEM_OPENSSL=ON -DENABLE_PARSER_MODE=OFF'}:rows[id].include[0]
    return {...row,...request,profile,packages:request.packages.join(' ')}
  })
  return {include}
}
function replayIdentity(identity,commit,host){
  const channel=host==='windows-mingw'?'local':'dev-snapshot'
  if(!identity||!(/^[a-f0-9]{40}$/.test(commit))||identity.commit!==commit||
      identity.channel!==channel||!/^\d{8}T\d{6}Z$/.test(identity.timestamp))
    throw Error('missing or mismatched published build identity')
  return ['-DCREXX_BUILD_CHANNEL='+channel,'-DCREXX_BUILD_TIMESTAMP='+identity.timestamp]
}
// qa-prepare and qa-reuse verify the complete installed product first.
// Recreate the producer's exact subset separately, including a source-only
// run. Installed tools can have different bytes (for example ELF RUNPATH).
function replayInputs(env,selection){
  const {reused,portable,digests}=buildInputs(env.CREXX_QA_PROFILE,selection,selection?.portable)
  if(portable&&(!env.PORTABLE_DIR||env.PORTABLE_SHA256!==portable))
    throw Error('missing or changed portable build input')
  const restored=JSON.parse(env.QA_DIGESTS)
  for(const kind of reused){
    if(restored[kind]!==digests[kind])throw Error('missing or changed verified input '+kind)
  }
  const root=path.join(env.RUNNER_TEMP,'qa-replay')
  if(fs.existsSync(root))throw Error('expected a fresh replay directory')
  require('./qa-stage.cjs').compose(env.QA_PACKAGES,root,false,digests,{selected:reused})
  const bootstrap=['host','seed'].map(x=>path.join(root,x)).find(x=>fs.existsSync(path.join(x,'bootstrap.manifest')))
  console.log('Replaying published inputs',reused.join(' ')||'from source','portable',portable||'none')
  return {QA_IMPORT:root,BOOTSTRAP:bootstrap||'',PORTABLE_DIR:portable?env.PORTABLE_DIR:'',PORTABLE_SHA256:portable}
}
function run(env){
  const p=plan(env.CREXX_QA_PROFILE,env.COMPONENT,env.MODE)
  if(p.mode==='plan')throw Error('plan is read-only')
  if(p.mode==='require'){
    const available=new Set((env.HITS||'').split(' '))
    for(const name of p.packages)if(!available.has(name))throw Error('missing '+name)
  }
  const fresh=p.mode==='clean'
  if(!fresh&&p.component==='dependencies'&&(env.HITS||'').split(' ').includes('dependencies')){
    const bin=path.join(env.QA_IMPORT,'dependencies','bin')
    for(const [tool,flag] of [['lemon','-x'],['re2c','--version']])
      execFileSync(path.join(bin,tool+(process.platform==='win32'?'.exe':'')),[flag],{stdio:'inherit'})
    console.log('Validated restored generators without rebuilding')
    return
  }
  const build=path.join(env.RUNNER_TEMP,p.host==='windows-mingw'?'core-build':'build')
  if(fs.existsSync(build))throw Error('expected a fresh build directory')
  const slash=s=>String(s||'').replaceAll('\\','/')
  const nativeDir=env.QA_NATIVE_DIR||(env.RUNNER_TEMP?path.join(env.RUNNER_TEMP,'qa-native'):'qa-native')
  const args=['-G','Ninja','-B',build,'-S','.', '-DCMAKE_BUILD_TYPE=Release','-DENABLE_LLAMA=OFF',
    '-DCREXX_BUILD_RESEARCH_COMPILERS=OFF','-DCREXX_NATIVE_QA=ON','-DCREXX_ALLOW_NETWORK_DOWNLOADS=ON',
    '-DCREXX_BUILD_COMMIT='+env.GITHUB_SHA,'-DCREXX_ENABLE_JIT=ON','-DCMAKE_EXPORT_COMPILE_COMMANDS=ON']
  if(!fresh){
    let inputs=env
    if(env.PROVE==='true'){
      // qa-native verified the manifest attestation and exact source digest.
      const manifest=JSON.parse(fs.readFileSync(path.join(nativeDir,'actions.json'),'utf8'))
      args.push(...replayIdentity(manifest.identity,env.GITHUB_SHA,p.host))
      inputs=replayInputs(env,manifest.buildInputs)
    }
    args.push('-DCREXX_QA_IMPORT='+slash(inputs.QA_IMPORT),'-DCREXX_BOOTSTRAP_DIR='+slash(inputs.BOOTSTRAP||''))
    if(inputs.PORTABLE_DIR&&inputs.PORTABLE_SHA256){
      args.push('-DCREXX_QA_PORTABLE_DIR='+slash(inputs.PORTABLE_DIR),'-DCREXX_QA_PORTABLE_SHA256='+inputs.PORTABLE_SHA256)
    }
  }
  if(env.CREXX_QA_DSL_REVISION && env.CREXX_QA_DSL_REVISION!=='disabled')args.push('-DDSLSH_GIT_TAG='+env.CREXX_QA_DSL_REVISION)
  for(const flags of [env.CREXX_CI_LLVM_CMAKE_ARGS,env.EXTRA_ARGS])
    if(flags)args.push(...flags.trim().split(/\s+/))
  execFileSync('cmake',args,{stdio:'inherit'})
  execFileSync(process.execPath,[path.join(__dirname,'qa-preflight.cjs'),'--build',build,'--skip-package-inputs'],{stdio:'inherit'})
  const restored=materialize(build,fresh?path.join(build,'no-cache'):nativeDir)
  console.log('Admitted cached outputs',restored.length)
  if(env.PROVE==='true'||(p.mode==='require'&&(p.component==='foundation'||p.component==='product'))){
    execFileSync(process.execPath,[path.join(__dirname,'qa-actions.cjs'),'prove',build,env.JOBS,...p.targets],{stdio:'inherit'})
    if(p.component==='product')
      execFileSync(process.execPath,[path.join(__dirname,'qa-audit-inputs.cjs'),build],{stdio:'inherit'})
    return
  }
  buildTargets(build,env.JOBS,p.targets)
}
if(require.main===module){
  const e=process.env
  if(process.argv[2]==='matrix'){
    const value=matrix(e.HOST,e.COMPONENT,e.MODE)
    console.log(JSON.stringify(value,null,2))
    fs.appendFileSync(e.GITHUB_OUTPUT,'matrix='+JSON.stringify(value)+'\n')
    for(const item of value.include)
      fs.appendFileSync(e.GITHUB_STEP_SUMMARY,'- '+item.profile+' '+item.mode+' targets '+item.targets.join(', ')+
        ' and eligible packages '+(item.packages||'none')+'\n')
  }else run(e)
}
module.exports={matrix,run,replayIdentity,replayInputs}

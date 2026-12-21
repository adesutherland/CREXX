// Run the selected closure on a fresh runner. This entry point cannot publish.
const path=require('node:path')
const fs=require('node:fs')
const {execFileSync}=require('node:child_process')
const {plan,profiles}=require('./qa-plan.cjs')
const {coreJobs,select}=require('./ci-release-matrix.cjs')
const {materialize,buildTargets}=require('./qa-actions.cjs')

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
  const args=['-G','Ninja','-B',build,'-S','.', '-DCMAKE_BUILD_TYPE=Release','-DENABLE_LLAMA=OFF',
    '-DCREXX_BUILD_RESEARCH_COMPILERS=OFF','-DCREXX_NATIVE_QA=ON','-DCREXX_ALLOW_NETWORK_DOWNLOADS=ON',
    '-DCREXX_BUILD_COMMIT='+env.GITHUB_SHA,'-DCREXX_ENABLE_JIT=ON','-DCMAKE_EXPORT_COMPILE_COMMANDS=ON']
  if(!fresh)args.push('-DCREXX_QA_IMPORT='+env.QA_IMPORT,'-DCREXX_BOOTSTRAP_DIR='+(env.BOOTSTRAP||''))
  if(env.CREXX_QA_DSL_REVISION && env.CREXX_QA_DSL_REVISION!=='disabled')args.push('-DDSLSH_GIT_TAG='+env.CREXX_QA_DSL_REVISION)
  for(const flags of [env.CREXX_CI_LLVM_CMAKE_ARGS,env.EXTRA_ARGS])
    if(flags)args.push(...flags.trim().split(/\s+/))
  execFileSync('cmake',args,{stdio:'inherit'})
  const restored=materialize(build,fresh?path.join(build,'no-cache'):'qa-native')
  console.log('Admitted native outputs',restored.length)
  if(env.PROVE==='true'||(p.mode==='require'&&p.component==='foundation')){
    execFileSync(process.execPath,[path.join(__dirname,'qa-actions.cjs'),'prove',build,env.JOBS],{stdio:'inherit'})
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
module.exports={matrix,run}

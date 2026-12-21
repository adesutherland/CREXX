const fs = require('node:fs')
function select(lane, event, ref) {
  let include = require('../.github/llama/release-matrix.json').include
  if (['create','workflow_dispatch'].includes(event) && ref.startsWith('refs/tags/v')) lane='all'
  else if (event !== 'workflow_dispatch' || !lane || lane.startsWith('qa-')) lane='base'
  if (lane !== 'all') include=include.filter(r => r.id===lane || (lane==='base' && !r.cuda) || (lane==='cuda' && r.cuda))
  if (!include.length) throw Error('Unknown release lane')
  return {include}
}
function coresFor({include}) {
  const cores = new Map()
  for (const r of include) {
    const p=r.core_platform
    if (cores.has(p)) continue
    const cmake_args = r.toolchain==='msvc' ? '-DCMAKE_C_COMPILER=cl -DCMAKE_CXX_COMPILER=cl -DENABLE_PARSER_MODE=OFF'
      : r.platform==='macos' ? '-DCMAKE_OSX_ARCHITECTURES='+p.slice(6) : ''
    cores.set(p,{...r,artifact_name:'CREXX-'+p,name:'Core '+p,cuda:false,backends:'',cmake_args,
      preferred_vm:r.platform==='linux'?'rxtvm':'rxbvm'})
  }
  return {include:[...cores.values()]}
}
function llamaJobs({include}) {
  const jobs = {}
  for (const r of include) (jobs[r.core_platform] ??= {include:[]}).include.push(r)
  return jobs
}
function coreJobs(matrix) { return llamaJobs(coresFor(matrix)) }
if (require.main===module) {
  const env = process.env
  const matrix=select(env.CREXX_CANDIDATE_LANE,env.GITHUB_EVENT_NAME,env.GITHUB_REF)
  for (const [k,v] of Object.entries({matrix,core_jobs:coreJobs(matrix),llama_jobs:llamaJobs(matrix)}))
    fs.appendFileSync(env.GITHUB_OUTPUT,k+'='+JSON.stringify(v)+'\n')
}
module.exports={select,coresFor,coreJobs,llamaJobs}

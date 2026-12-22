const fs = require('node:fs')
const riskPlan = require('./qa-risk-plan.cjs')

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

function computeOutputs(env = process.env) {
  const lane = env.CREXX_CANDIDATE_LANE
  const event = env.GITHUB_EVENT_NAME || ''
  const ref = env.GITHUB_REF || ''
  const baseMatrix = select(lane, event, ref)

  const legacyFullMatrix = env.CREXX_CI_LEGACY_FULL_MATRIX === 'true'
  const optInRequested = env.CREXX_CI_RISK_SELECTION === 'true'
  const defaultSwitch = env.CREXX_CI_DEFAULT_RISK_SELECTION === 'true'
    ? true
    : riskPlan.DEFAULT_RISK_SELECTION
  const enableRiskSelection = !legacyFullMatrix && (optInRequested || defaultSwitch)

  const changedFiles = enableRiskSelection ? riskPlan.detectChangedFiles({
    files: env.CREXX_CI_CHANGED_FILES?.split(','),
    base: env.CREXX_CI_BASE_REF,
    head: env.CREXX_CI_HEAD_REF,
    event,
    eventPath: env.GITHUB_EVENT_PATH || ''
  }) : []
  const plan = riskPlan.planRiskSelection({
    changedFiles,
    event,
    ref,
    lane: lane || 'base',
    enableRiskSelection,
    legacyFullMatrix
  })

  if (plan.selectionMode !== 'risk-selected') {
    return {
      matrix: baseMatrix,
      core_jobs: coreJobs(baseMatrix),
      llama_jobs: llamaJobs(baseMatrix),
      selection_mode: plan.selectionMode,
      run_docs: true,
      run_optimizer_parity: true,
      run_mingw: plan.selectedCores.includes('windows-mingw'),
      qa_target: 'qa-smoke',
      risk_plan: plan
    }
  }

  const allowedCores = new Set(plan.selectedCores.filter(id => id !== 'windows-mingw'))
  const filteredCoreRows = coresFor(baseMatrix).include.filter(r => allowedCores.has(r.core_platform))
  const filteredLlamaRows = plan.lanes.llama
    ? baseMatrix.include.filter(r => allowedCores.has(r.core_platform))
    : []

  const filteredCoreJobs = {}
  for (const r of filteredCoreRows) (filteredCoreJobs[r.core_platform] ??= {include:[]}).include.push(r)
  const filteredLlamaJobs = {}
  for (const r of filteredLlamaRows) (filteredLlamaJobs[r.core_platform] ??= {include:[]}).include.push(r)

  return {
    matrix: {include: filteredLlamaRows},
    core_jobs: filteredCoreJobs,
    llama_jobs: filteredLlamaJobs,
    selection_mode: plan.selectionMode,
    run_docs: plan.lanes.docs,
    run_optimizer_parity: plan.lanes.optimizerParity,
    run_mingw: plan.selectedCores.includes('windows-mingw'),
    qa_target: plan.lanes.qaTarget,
    risk_plan: plan
  }
}

if (require.main===module) {
  const env = process.env
  const out = computeOutputs(env)
  for (const k of ['matrix', 'core_jobs', 'llama_jobs']) {
    fs.appendFileSync(env.GITHUB_OUTPUT, k+'='+JSON.stringify(out[k])+'\n')
  }
  for (const k of ['selection_mode', 'run_docs', 'run_optimizer_parity', 'run_mingw', 'qa_target']) {
    fs.appendFileSync(env.GITHUB_OUTPUT, k+'='+String(out[k])+'\n')
  }
  if (env.GITHUB_STEP_SUMMARY && (out.selection_mode === 'risk-selected' ||
      out.selection_mode === 'unknown-diff-full-matrix' || out.selection_mode === 'delivery-gate-full-matrix')) {
    fs.appendFileSync(env.GITHUB_STEP_SUMMARY, riskPlan.renderMarkdownSummary(out.risk_plan)+'\n')
  }
}
module.exports={select,coresFor,coreJobs,llamaJobs,computeOutputs}

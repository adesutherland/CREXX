const fs = require('node:fs')
const hosts = require('../.github/qa/core-matrix.json')

function select(platform, family, event) {
  if (event !== 'workflow_dispatch') platform = family = 'all'
  const include = hosts.filter(h => platform === 'all' || h.selection === platform ||
    (platform === 'windows' && h.platform === platform))
  if (!include.length || !['all', 'comprehensive', 'release', 'books'].includes(family))
    throw Error('Unknown platform or job family')
  if (['release', 'books'].includes(family) && platform !== 'all')
    throw Error('Release and books require all platforms')
  const full = platform === 'all' && family === 'all'
  return {core_matrix: {include}, full_gate: full, run_comprehensive: ['all','comprehensive'].includes(family),
    run_release: full || family === 'release', run_books: full || family === 'books', run_stress: full}
}
if (require.main === module) {
  const e = process.env
  const result = select(e.SELECTED_PLATFORM || 'all', e.SELECTED_JOB_FAMILY || 'all', e.GITHUB_EVENT_NAME)
  for (const [name, value] of Object.entries(result))
    fs.appendFileSync(e.GITHUB_OUTPUT, name + '=' + JSON.stringify(value) + '\n')
  fs.appendFileSync(e.GITHUB_STEP_SUMMARY, result.full_gate ? 'Complete core QA gate.\n' : 'Selected retry only.\n')
}
module.exports = {select}

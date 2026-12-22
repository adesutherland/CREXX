// Only the trusted develop publisher can retire QA package versions. No job
// gets registry write access just to report a read. A failed inventory, an
// unaccounted exchange or another active reader stops the sweep.
'use strict'
const assert = require('node:assert/strict')
const {execFileSync} = require('node:child_process')
const fs = require('node:fs')
const os = require('node:os')
const path = require('node:path')
const {profiles, kinds, graph} = require('./qa-plan.cjs')
const repo = 'adesutherland/CREXX'
const actions = 'repos/' + repo + '/actions'
const build = '.github/workflows/build.yml'
const day = 86400000
const readers = new Set([build, ...['deep-build', 'sanitizers', 'qa-generation-inputs',
  'build-docs', 'qa-generations', 'qa-portable', 'qa-portable-benchmark', 'release-core'].map(n => '.github/workflows/'+n+'.yml')])
const publish = 'Publish missing packages and verify immutable readback'
const exchanges = new Set([publish, 'Run ./.github/actions/qa-prepare',
  'Restore verified release inputs', 'Restore verified MinGW inputs',
  'Restore compatible host tools', 'Restore compatible production tools and libraries',
  'Restore normal uninstrumented producers and sealed fixtures',
  'Restore ordinary nightly inputs', 'Restore independently authenticated research inputs',
  'Restore compatible VM producers, libraries and sealed images'])
// New package families stay protected until their recovery path is reviewed.
// In particular, seed tools, bootstrap libraries, generations and VM
// qualification images must survive even if a new planner lists them.
const replaceable = new Set(['dependencies','foundation','boot-runtime','public-rxc',
  'vm','bootstrap','toolchain-g0','libraries','native','forge','product','fixtures','portable-rxbin'])
const managed = new Set(profiles.flatMap(p => kinds(p)).filter(k => replaceable.has(k)))
const digest = /^sha256:[0-9a-f]{64}$/
function time(value) {
  const t = Date.parse(value)
  assert(Number.isFinite(t), 'Missing timestamp')
  return t
}
function number(id) {
  assert(Number.isSafeInteger(id) && id > 0, 'Invalid identifier')
  return id
}
function endpoint(kind) {
  assert(managed.has(kind))
  return 'users/adesutherland/packages/container/crexx%2Fqa-' + kind
}
function linked(pkg, kind) {
  assert.equal(pkg.name, 'crexx/qa-' + kind)
  assert.equal(pkg.package_type, 'container')
  assert.equal(pkg.repository?.full_name, repo, 'Unconfirmed package ownership')
}
function ordinary(kind, version) {
  const tags = version.metadata?.container?.tags
  if (!managed.has(kind) || typeof version.name !== 'string' || !digest.test(version.name) ||
      !Array.isArray(tags) || tags.length !== 1 || typeof tags[0] !== 'string') return
  return profiles.find(p => kinds(p).includes(kind) &&
    new RegExp('^' + p + '-[0-9a-f]{64}$').test(tags[0]))
}
function candidates(kind, versions, cutoff) {
  const seen = new Map(), old = []
  for (const v of versions.slice().sort((a,b) => time(b.created_at) - time(a.created_at))) {
    const host = ordinary(kind, v)
    if (!host) continue
    seen.set(host, (seen.get(host) || 0) + 1)
    // Preserve a recent pair even for partial builds outside either snapshot.
    if (seen.get(host) > 2 && Math.max(time(v.created_at), time(v.updated_at)) <= cutoff)
      old.push({kind, version:v})
  }
  return old
}
function usage(log, expected) {
  const records = []
  for (const line of log.split(/\r?\n/)) {
    const match = line.match(/^(?:[0-9T:.Z-]+ )?CREXX_QA_USE_V1 (.*)$/)
    if (!match) continue
    const {profile, publish, used} = JSON.parse(match[1])
    assert.equal(typeof publish, 'boolean')
    assert(profiles.includes(profile) && used && typeof used === 'object' && !Array.isArray(used))
    for (const [kind, id] of Object.entries(used))
      assert(Object.hasOwn(graph,kind) && typeof id === 'string' && digest.test(id))
    records.push({profile, publish, used})
  }
  assert.equal(records.length, expected, 'Missing or ambiguous QA usage history')
  return records
}
function readRun(jobs, cutoff, getLog, snapshot) {
  const keep = new Set(), complete = new Set(), attempts = new Map()
  for (const job of jobs) {
    if (job.conclusion === 'skipped') continue
    assert(Array.isArray(job.steps), 'Job steps missing')
    const steps = job.steps.filter(s => exchanges.has(s.name) && s.conclusion !== 'skipped')
    if (!steps.length) continue
    assert(job.status === 'completed', 'Package job still active')
    const attempt = number(job.run_attempt)
    if (!attempts.has(attempt)) attempts.set(attempt, [])
    attempts.get(attempt).push({job, steps})
  }
  for (const [attempt, entries] of attempts) {
    if (!snapshot && entries.every(({job}) => time(job.completed_at) < cutoff)) continue
    const steps = entries.flatMap(e => e.steps)
    const log = getLog(attempt, entries.map(e => number(e.job.id)))
    const records = usage(log, steps.length)
    assert.equal(records.filter(r => r.publish).length, steps.filter(s => s.name === publish).length)
    for (const {profile, publish:written, used} of records) {
      for (const id of Object.values(used)) keep.add(id)
      if (written && entries.some(({job,steps}) => job.name === 'Verify GitHub Packages on ' + profile &&
          steps.some(s => s.name === publish && s.conclusion === 'success')) &&
          kinds(profile).every(k => Object.hasOwn(used,k))) complete.add(profile)
    }
  }
  if (snapshot) assert.equal(complete.size, profiles.length, 'Snapshot lacks a full set of publishers')
  return keep
}
// One compressed download per completed attempt. Select just the root job
// transcripts, since the archive can also contain duplicate step logs.
function attemptLog(url) {
  const dir = fs.mkdtempSync(path.join(os.tmpdir(),'crexx-use-'))
  const archive = path.join(dir,'attempt.zip')
  try {
    const fd = fs.openSync(archive,'wx',0o600)
    try { execFileSync('gh',['api',url],{stdio:['ignore',fd,'pipe']}) }
    finally { fs.closeSync(fd) }
    return execFileSync('bash',['-o','pipefail','-c',
      `unzip -p "$1" '[0-9]*.txt' | LC_ALL=C awk '/CREXX_QA_USE_V1 /'`, 'usage',archive],
      {encoding:'utf8',stdio:['ignore','pipe','pipe']})
  } finally {
    fs.rmSync(dir,{recursive:true})
  }
}
function github(endpoint, method = 'GET') {
  if (endpoint.includes('/attempts/') && endpoint.endsWith('/logs')) return attemptLog(endpoint)
  const output = execFileSync('gh', ['api', '--method', method, endpoint],
    {encoding:'utf8', stdio:['ignore','pipe','pipe'], maxBuffer:128 << 20})
  if (method !== 'DELETE') return endpoint.endsWith('/logs') ? output : JSON.parse(output)
}
function list(api, path, field) {
  const result = [], ids = new Set()
  let total
  for (let page=1; ; page++) {
    const data = api(path + (path.includes('?') ? '&' : '?') + 'per_page=100&page=' + page)
    const rows = field ? data[field] : data
    assert(Array.isArray(rows))
    if (field) {
      total ??= data.total_count
      assert.equal(data.total_count, total, 'Inventory changed while reading')
    }
    for (const row of rows) {
      assert(!ids.has(number(row.id)), 'Duplicate inventory entry')
      ids.add(row.id)
      result.push(row)
    }
    if (rows.length < 100) break
  }
  if (field) assert.equal(result.length, total, 'Incomplete inventory')
  if (field === 'workflow_runs') assert(result.length < 1000, 'Workflow search limit reached')
  return result
}
function history(api, now, current) {
  // Old attempts can be rerun for 30 days. Use updated_at for the use
  // window and filter=all for jobs, including failed and cancelled attempts.
  const cutoff = now - 14 * day
  const since = new Date(cutoff - 31 * day).toISOString().slice(0,10)
  const runs = list(api, actions+'/runs?created=%3E%3D'+since, 'workflow_runs')
  const active = runs.filter(r => readers.has(r.path) && r.id !== current && r.status !== 'completed')
  assert.equal(active.length, 0, 'Another package workflow is active')
  return runs.filter(r => readers.has(r.path) && (r.id === current || time(r.updated_at) >= cutoff))
}
function stable(api, env) {
  for (const ref of ['heads/develop', 'tags/dev-snapshot']) {
    const obj = api('repos/'+repo+'/git/ref/'+ref).object
    assert(obj.type === 'commit' && obj.sha === env.GITHUB_SHA, 'Develop or snapshot moved')
  }
}
function protectedSeeds(api) {
  const ids = new Set()
  for (const branch of ['develop','master']) {
    // A directory listing distinguishes an absent policy from an unreadable one.
    const files = api('repos/'+repo+'/contents/.github/qa?ref='+branch)
    assert(Array.isArray(files) && files.length < 1000, 'Incomplete seed directory')
    const file = files.find(f => f.name === 'approved-seeds.json')
    if (!file) continue
    assert(file.type === 'file' && /^[0-9a-f]{40}$/.test(file.sha), 'Unknown seed policy')
    const blob = api('repos/'+repo+'/git/blobs/'+file.sha)
    assert(blob.encoding === 'base64' && blob.sha === file.sha, 'Unverified seed policy')
    const text = Buffer.from(blob.content,'base64').toString('utf8')
    const policy = JSON.parse(text)
    assert(text.replace(/\s/g,'') === JSON.stringify(policy) && policy.schema === 1 &&
      policy.profiles && typeof policy.profiles === 'object' && !Array.isArray(policy.profiles),
      'Invalid seed policy')
    for (const [host,entries] of Object.entries(policy.profiles)) {
      assert(profiles.includes(host) && entries && typeof entries === 'object' &&
        !Array.isArray(entries) && Object.keys(entries).length, 'Unknown seed profile')
      for (const pin of Object.values(entries)) {
        assert(typeof pin?.digest === 'string' && digest.test(pin.digest), 'Invalid seed digest')
        ids.add(pin.digest)
      }
    }
  }
  return ids
}
function preview(api, now) {
  const head = api('repos/'+repo+'/git/ref/tags/dev-snapshot').object
  assert(head.type === 'commit' && /^[a-f0-9]{40}$/.test(head.sha), 'Invalid snapshot')
  const runs = list(api, actions+'/workflows/build.yml/runs?branch=develop&event=push&head_sha='+head.sha,
    'workflow_runs').sort((a,b) => b.id-a.id)
  for (const run of runs) {
    if (run.status !== 'completed' || run.path !== build || run.head_sha !== head.sha ||
      run.head_branch !== 'develop' || run.event !== 'push') continue
    const jobs = list(api, actions+'/runs/'+number(run.id)+'/jobs?filter=all','jobs')
    const publisher = jobs.find(j => j.run_attempt === run.run_attempt &&
      j.steps?.some(s => s.name === 'Publish dev snapshot release' && s.conclusion === 'success'))
    if (!publisher) continue
    const log = api(actions+'/jobs/'+number(publisher.id)+'/logs')
    const markers = [...log.matchAll(/^(?:[0-9T:.Z-]+ )?CREXX_QA_ROLLBACK_V1 ([a-f0-9]{40})\r?$/gm)]
    assert.equal(markers.length, 1, 'Missing or ambiguous rollback reference')
    return sweep(api, {GITHUB_SHA:head.sha,GITHUB_RUN_ID:run.id,QA_PREVIOUS_SNAPSHOT:markers[0][1]}, now, false)
  }
  throw new Error('Missing completed publisher')
}
function sweep(api, env, now, apply) {
  assert(typeof apply === 'boolean')
  if (apply) assert(env.GITHUB_REPOSITORY === repo && env.GITHUB_EVENT_NAME === 'push' &&
    env.GITHUB_REF === 'refs/heads/develop' && env.GITHUB_WORKFLOW_REF === repo+'/'+build+'@refs/heads/develop' &&
    /^[0-9a-f]{40}$/.test(env.GITHUB_SHA), 'Not a CREXX develop publisher')
  const current = number(Number(env.GITHUB_RUN_ID)), cutoff = now - 14 * day
  stable(api, env)
  const old = []
  for (const kind of managed) {
    const path = endpoint(kind)
    linked(api(path), kind)
    old.push(...candidates(kind, list(api, path+'/versions'), cutoff))
  }
  if (!old.length) return 0
  const recent = history(api, now, current)
  const self = recent.find(r => r.id === current)
  assert(self?.path === build && self.head_sha === env.GITHUB_SHA && self.event === 'push' &&
    self.head_branch === 'develop' && (self.status === 'in_progress' ||
    (!apply && self.status === 'completed')), 'Unverified caller')
  // The previous snapshot may predate the window, or its overall workflow
  // may have failed after publication. Use the publisher's actual old tag.
  const previous = env.QA_PREVIOUS_SNAPSHOT
  assert(/^[0-9a-f]{40}$/.test(previous) && previous !== env.GITHUB_SHA, 'No distinct rollback SHA')
  const rollbacks = list(api, actions+'/workflows/build.yml/runs?branch=develop&event=push&head_sha='+previous,
    'workflow_runs').filter(r => r.id < current && r.head_sha === previous && r.path === build)
  assert(rollbacks.length > 0, 'No rollback build')
  for (const prior of rollbacks) if (!recent.some(r => r.id === prior.id)) recent.push(prior)
  const protectedIds = protectedSeeds(api)
  let rollback = false
  for (const run of recent) {
    const jobs = list(api, actions+'/runs/'+number(run.id)+'/jobs?filter=all', 'jobs')
    const published = jobs.some(j => j.steps?.some(s => s.name === 'Publish dev snapshot release' &&
      s.conclusion === 'success'))
    if (run.id === current) assert(published, 'Missing snapshot publication')
    const previousPublication = published && rollbacks.some(r => r.id === run.id)
    if (previousPublication) rollback = true
    const keep = readRun(jobs, cutoff, (attempt,ids) => run.id === current
      ? ids.map(id => api(actions+'/jobs/'+id+'/logs')).join('\n')
      : api(actions+'/runs/'+run.id+'/attempts/'+attempt+'/logs'), run.id === current || previousPublication)
    for (const id of keep) protectedIds.add(id)
  }
  assert(rollback, 'Unverified rollback publication')
  if (!apply) for (const {kind,version:v} of old) {
    if (protectedIds.has(v.name)) console.log('Protected',kind,v.id,v.name)
  }
  // Bound registry writes on large backlogs. Oldest versions go first.
  const targets = old.filter(({version}) => !protectedIds.has(version.name))
    .sort((a,b) => time(a.version.created_at) - time(b.version.created_at)).slice(0,20)
  const fingerprint = rows => rows.filter(r => r.id !== current && time(r.updated_at) >= cutoff)
    .map(r => [r.id,r.run_attempt,r.updated_at]).sort()
  for (const {kind,version:v} of targets) {
    const pkg = endpoint(kind), path = pkg+'/versions/'+number(v.id)
    if (apply) {
      assert.deepEqual(fingerprint(history(api, now, current)), fingerprint(recent), 'Package activity changed')
      stable(api, env)
      assert(!protectedSeeds(api).has(v.name), 'Newly pinned package')
      linked(api(pkg), kind)
      const live = api(path)
      assert(live.id === v.id && live.name === v.name && live.updated_at === v.updated_at &&
        live.created_at === v.created_at && ordinary(kind,live) &&
        live.metadata.container.tags[0] === v.metadata.container.tags[0], 'Package version changed')
      api(path,'DELETE')
    }
    console.log(apply ? 'Retired' : 'Eligible',kind,v.id,v.name)
  }
  return targets.length
}
if (require.main === module) {
  const apply = process.argv[2] === '--apply'
  try {
    assert(process.argv.length === 3 && (apply || process.argv[2] === '--dry-run'),
      'Expected --dry-run or --apply')
    const count = apply ? sweep(github, process.env, Date.now(), true) : preview(github,Date.now())
    console.log('QA package versions selected',count)
  } catch (e) {
    // Registry availability and history gaps must not invalidate a product.
    const reason = e.code === 'ERR_ASSERTION' ? e.message.split('\n')[0] : 'Inventory or history unavailable'
    console.log('::warning::QA cleanup stopped. '+reason)
    if (!apply) process.exitCode = 1
  }
}
module.exports = {sweep, preview, usage, candidates, readRun, managed, readers, exchanges, attemptLog}

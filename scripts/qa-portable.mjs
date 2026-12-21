/**
 * Linux Release RXBIN donor and cross-host admission for production QA.
 * The digest must come from a trusted same-run job output or an attested
 * manifest. This helper never executes a donor native file or CMake fragment.
 */
import {execFileSync, spawnSync} from 'node:child_process'
import {createHash} from 'node:crypto'
import fs from 'node:fs'
import os from 'node:os'
import {dirname, join, resolve} from 'node:path'
import {fileURLToPath} from 'node:url'
import {isDeepStrictEqual, parseArgs} from 'node:util'
import {gMembers} from './qa-fixtures.cjs'
import {pinFor} from './qa-seed.cjs'

const script = fileURLToPath(import.meta.url)
const root = dirname(dirname(script))
const producer = 'linux-x86_64'
const manifest = 'portable.json'
const libraries = ['library.rxbin', 'classlib.rxbin', 'rxfnsg.rxbin']
const exits = 'rxcexits.rxbin'
const spans = 'test_rxvml_spans.rxbin'
const fixtures = [spans, 'test_context_output.rxbin', 'test_initializer_lineage.rxbin']
const probe = 'probe.rxbin'
const expected = 'MIX 0 6 1\n'
// Keep real calls to each library, an imported fixture and the native provider.
const source = `options levelb
import rxfnsb
import data
import rxint
import rxfs
import rxvml_spans
items = .arraylist()
say upper(rxvml_spans..identity('mix')) items.size() rxint..gcd(84, 30) rxfs..isfile('classlib.rxbin')
`

function check(ok, message) {
  if (!ok) throw new Error(message)
}

const sha = bytes => createHash('sha256').update(bytes).digest('hex')
const git = (...args) => execFileSync('git', args, {cwd: root, maxBuffer: 32 * 1024 * 1024})
const revision = () => git('rev-parse', 'HEAD').toString().trim()
const exe = name => process.platform === 'win32' ? name + '.exe' : name

function temporary(parent, action) {
  const work = fs.mkdtempSync(join(parent, 'crexx interchange '))
  try {
    return action(work)
  } finally {
    fs.rmSync(work, {recursive: true})
  }
}

function catalogueInputs() {
  const text = fs.readFileSync(join(root, 'cmake/CrexxRxasCatalog.cmake'), 'utf8')
  const paths = Array.from(text.matchAll(/"\$\{CMAKE_SOURCE_DIR\}\/([^"]+)"/g), m => m[1])
  check(paths.includes('binutils/include/rxops.h'), 'review catalogue inputs')
  return paths
}

export function prepare(base, paths, blob) {
  // Git checkout CRLF must not change the RXI1 fingerprint. Match every byte
  // to the committed blob before touching any catalogue input.
  const writes = new Map()
  for (const name of paths) {
    const path = join(base, name)
    check(fs.lstatSync(path).isFile(), 'linked catalogue input ' + name)
    const raw = fs.readFileSync(path)
    const original = blob(name)
    if (raw.equals(original)) continue
    check(Buffer.from(raw.toString('latin1').replaceAll('\r\n', '\n'), 'latin1').equals(original),
      'unexpected catalogue edit ' + name)
    writes.set(path, original)
  }
  for (const [path, data] of writes) fs.writeFileSync(path, data)
  return writes.size
}

export function sourceKey(tree = git('ls-tree', '-rz', '--full-tree', 'HEAD'), seed = approvedSeed()) {
  const key = createHash('sha256').update('CREXX-portable-v1:linux-x86_64:Release:008')
  key.update(JSON.stringify(seed))
  // VM bodies and native launchers get fresh target proof independently.
  // Include the catalogue owner's headers and provider declaration sources.
  const exact = new Set([...catalogueInputs(), 'VERSION', 'CMakeLists.txt', 'lib/CMakeLists.txt',
    'scripts/qa-portable.mjs', 'scripts/qa-fixtures.cjs', 'tools/generate-rxas-catalog.c', 'tools/rxas-catalog-liveness.h',
    'interpreter/CMakeLists.txt', 'interpreter/tests/test_initializer_lineage.rxas',
    'interpreter/tests/rexx/test_rxvml_spans.crexx', 'interpreter/tests/rexx/test_context_output.crexx'])
  const sources = /^(?:assembler|binutils|compiler|cmake|langtools|platform|rxpa|third_party|lib\/(?:rxfnsb|rxfnsg|rxfnsl|classlib|plugins\/(?:fs|hash|cstream))|tools\/(?:build-system\/levelg|unicode))\//
  const unrelated = /(^|\/)(?:tests?(?:_[^/]+)?|docs?|examples?|perf|benchmarks?)\/|\.(?:md|rst|pdf|html)$|^langtools\/compilers\/levelc\//
  for (const row of tree.toString().split('\0')) {
    const name = row.slice(row.indexOf('\t') + 1)
    if (exact.has(name) || (sources.test(name) && !unrelated.test(name))) key.update('\0' + row)
  }
  return key.digest('hex')
}

function approvedSeed() {
  return pinFor(producer, 'bootstrap-tools')
}

export function files() {
  return [...libraries.concat(exits).map(name => 'bin/' + name),
    ...fixtures.map(name => 'interpreter/' + name), ...gMembers()].sort()
}

export function inventory(dir) {
  check(fs.lstatSync(dir).isDirectory(), 'linked portable directory')
  const required = new Set([...files(), probe])
  const found = {}
  function visit(prefix) {
    for (const entry of fs.readdirSync(join(dir, prefix), {withFileTypes: true})) {
      const name = prefix + entry.name
      if (entry.isDirectory()) {
        visit(name + '/')
        continue
      }
      check(entry.isFile(), 'linked portable member ' + name)
      if (name === manifest) continue
      check(required.delete(name), 'unexpected portable member ' + name)
      const bytes = fs.readFileSync(join(dir, name))
      check(bytes.length && (!name.endsWith('.rxbin') || bytes.subarray(0, 8).equals(Buffer.from('cReXx008'))),
        'empty or incompatible RXBIN ' + name)
      found[name] = sha(bytes)
    }
  }
  visit('')
  check(required.size === 0, 'missing portable members ' + [...required].join(', '))
  return found
}

export function inspect(dir, digest, sameRevision = false) {
  const path = join(dir, manifest)
  check(fs.lstatSync(path).isFile(), 'invalid portable manifest')
  const bytes = fs.readFileSync(path)
  check(sha(bytes) === digest, 'untrusted portable manifest digest')
  const data = JSON.parse(bytes)
  const {commit, rxfs, catalogue} = data
  check(typeof commit === 'string' && /^[a-f0-9]{40}$/.test(commit)
    && (!sameRevision || commit === revision()), 'unexpected portable revision')
  check([rxfs, catalogue].every(id => typeof id === 'string' && /^[a-f0-9]{64}$/.test(id))
    && isDeepStrictEqual(data, {schema: 1, producer, commit, key: sourceKey(), files: inventory(dir), rxfs, catalogue}),
  'incompatible portable source, producer or files')
  return data
}

export function engines(profile, host = process.platform + '-' + process.arch) {
  const profiles = {'linux-x86_64': 'linux-x64', 'macos-arm64': 'darwin-arm64',
    'macos-x86_64': 'darwin-x64', 'windows-msvc': 'win32-x64', 'windows-mingw': 'win32-x64'}
  check(profiles[profile] === host && os.endianness() === 'LE', 'unsupported portable execution host')
  return profile === 'windows-msvc' ? ['rxbvm'] : ['rxbvm', 'rxtvm']
}

function execute(build, work, tool, args, output = '', error = '') {
  const env = {...process.env, CREXX_HOME: work}
  for (const name of Object.keys(env)) if (name.startsWith('RXCP_')) delete env[name]
  const result = spawnSync(join(build, 'bin', exe(tool)), args, {cwd: work, env})
  if (result.error) throw result.error
  const matches = (bytes, text) => bytes.equals(Buffer.from(text))
    || (process.platform === 'win32' && bytes.equals(Buffer.from(text.replaceAll('\n', '\r\n'))))
  check(result.status === 0 && matches(result.stdout, output) && matches(result.stderr, error),
    tool + ' returned ' + result.status + ', output ' + JSON.stringify(result.stdout.toString().slice(0, 400))
    + ', errors ' + JSON.stringify(result.stderr.toString().slice(0, 400)))
}

export function contracts(build, work) {
  execute(build, work, 'llrxascataloggen', ['catalogue.crexx'])
  execute(build, work, 'rxpa-contract', ['--rxbin', '--provider', 'rxfs',
    join(build, 'bin/rxfs.rxplugin'), '-o', 'rxfs.rxbin'])
  return {catalogue: sha(fs.readFileSync(join(work, 'catalogue.crexx'))),
    rxfs: sha(fs.readFileSync(join(work, 'rxfs.rxbin')))}
}

export function relocate(dir, build, work) {
  fs.mkdirSync(work)
  for (const name of [...libraries, exits]) fs.copyFileSync(join(dir, 'bin', name), join(work, name))
  for (const name of fixtures) fs.copyFileSync(join(dir, 'interpreter', name), join(work, name))
  fs.copyFileSync(join(build, 'bin/rxfs.rxplugin'), join(work, 'rxfs.rxplugin'))
}

export function compileProbe(build, work) {
  fs.writeFileSync(join(work, 'consumer.crexx'), source)
  execute(build, work, 'rxc', ['-n', '--no-exe-import', '-i', '.', '-o', 'consumer', 'consumer.crexx'])
  execute(build, work, 'rxas', ['-n', '-o', 'consumer', 'consumer'])
}

/** Admission uses only the receiver's native tools. Full qualification also
 * exercises its public compiler with the donor exits, assembler and linker. */
export function prove(dir, build, data, profile, admit = false) {
  const runners = engines(profile)
  const ids = runners.map(name => sha(fs.readFileSync(join(build, 'bin', exe(name)))))
  check(new Set(ids).size === runners.length, 'expected distinct concrete VMs')
  temporary(os.tmpdir(), tmp => {
    for (const [name, value] of Object.entries(contracts(build, tmp))) {
      check(data[name] === value, 'incompatible ' + name + ' contract')
    }
    const work = join(tmp, 'receiver')
    relocate(dir, build, work)
    const plugin = join(work, 'rxfs.rxplugin')
    fs.copyFileSync(join(dir, probe), join(work, probe))
    for (const vm of runners) {
      execute(build, work, vm, ['--no-autoload', probe, ...libraries, spans, plugin], expected)
      execute(build, work, vm, ['--no-autoload', fixtures[1], libraries[0]], 'SAA_PRIVATE\n', 'SAA_ERROR_PRIVATE')
      execute(build, work, vm, ['--no-autoload', fixtures[2]], 'probe')
    }
    if (!admit) {
      compileProbe(build, work)
      execute(build, work, 'rxlink', ['-o', 'joined', 'consumer.rxbin', ...libraries, spans])
      for (const vm of runners) execute(build, work, vm, ['--no-autoload', 'joined.rxbin', plugin], expected)
    }
  })
  console.log('Portable RXBIN ' + (admit ? 'admission' : 'consumer') + ' passed on ' + profile
    + ' with ' + runners.join(', ') + ' from ' + data.commit + ' (' + Object.keys(data.files).length + ' files)')
}

export function collect(build, output, profile) {
  check(profile === producer, 'Linux x86_64 is the canonical producer')
  engines(profile)
  const config = JSON.parse(fs.readFileSync(join(build, 'qa-fixture-config.json')))
  const flags = ['CMAKE_C_FLAGS', 'CMAKE_CXX_FLAGS', 'CMAKE_C_FLAGS_RELEASE', 'CMAKE_CXX_FLAGS_RELEASE']
  check(config.CMAKE_BUILD_TYPE === 'Release' && config.CMAKE_SYSTEM_NAME === 'Linux'
    && config.CREXX_BUILD_COMMIT === revision() && !config.CREXX_QA_FIXTURE_TREE
    && !flags.some(k => config[k]?.includes('-fsanitize=')), 'ordinary Linux Release at current revision required')
  check(!fs.existsSync(output), 'portable output already exists')
  fs.mkdirSync(dirname(output), {recursive: true})
  return temporary(dirname(output), tmp => {
    const stage = join(tmp, 'new')
    for (const name of files()) {
      const src = join(build, name)
      check(fs.lstatSync(src).isFile() && fs.realpathSync(src) === src, 'linked Linux input ' + name)
      fs.mkdirSync(dirname(join(stage, name)), {recursive: true})
      fs.copyFileSync(src, join(stage, name))
    }
    const work = join(tmp, 'producer')
    relocate(stage, build, work)
    compileProbe(build, work)
    fs.copyFileSync(join(work, 'consumer.rxbin'), join(stage, probe))
    const data = {schema: 1, producer, commit: revision(), key: sourceKey(),
      files: inventory(stage), ...contracts(build, tmp)}
    fs.writeFileSync(join(stage, manifest), JSON.stringify(data) + '\n')
    const digest = sha(fs.readFileSync(join(stage, manifest)))
    prove(stage, build, inspect(stage, digest, true), profile)
    fs.renameSync(stage, output)
    return digest
  })
}

function main() {
  const {positionals: [command, ...extra], values} = parseArgs({allowPositionals: true, options: {
    input: {type: 'string'}, output: {type: 'string'}, build: {type: 'string'},
    digest: {type: 'string'}, 'same-revision': {type: 'boolean'}}})
  const profile = process.env.CREXX_QA_PROFILE
  check(!extra.length, 'unexpected arguments')
  if (command === 'key') {
    console.log(sourceKey())
  } else if (command === 'prepare') {
    check(process.env.GITHUB_ACTIONS === 'true' && process.env.RUNNER_OS === 'Windows',
      'prepare is for Windows Actions checkouts only')
    const count = prepare(root, catalogueInputs(), name => git('show', 'HEAD:' + name))
    console.log('Restored ' + count + ' indexed catalogue inputs')
  } else if (command === 'export') {
    const digest = collect(fs.realpathSync(values.build), resolve(values.output), profile)
    if (process.env.GITHUB_OUTPUT) fs.appendFileSync(process.env.GITHUB_OUTPUT, 'digest=' + digest + '\n')
    console.log('Portable RXBIN manifest ' + digest)
  } else {
    check(['inspect', 'verify', 'admit'].includes(command), 'expected export, inspect, verify, admit, key or prepare')
    const dir = resolve(values.input)
    const data = inspect(dir, values.digest, values['same-revision'])
    if (command === 'inspect') console.log(files().join(';'))
    else prove(dir, resolve(values.build), data, profile, command === 'admit')
  }
}

if (resolve(process.argv[1] || '') === script) {
  try {
    main()
  } catch (error) {
    console.error('Portable RXBIN rejected: ' + error.message)
    process.exitCode = 1
  }
}

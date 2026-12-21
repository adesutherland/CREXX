// One vocabulary for the planner, package publisher and native replay audit.
// A dependency selects a producer. A runtime relationship only schedules a test.
const {execFileSync} = require('node:child_process')
const {createHash} = require('node:crypto')
const fs = require('node:fs')
const {pinFor} = require('./qa-seed.cjs')
const profiles = ['linux-x86_64','macos-arm64','macos-x86_64','windows-msvc','windows-mingw']
const generations = ['compiler-g0','toolchain-g1','toolchain-g2']
const layers = ['dependencies','foundation','boot-runtime','bootstrap-tools','public-rxc','vm','bootstrap',
  'toolchain-g0','libraries','native','forge','product']
const hash = bytes => createHash('sha256').update(bytes).digest('hex')
const profile = () => process.env.CREXX_QA_PROFILE || 'linux-x86_64'
const kinds = (host=profile()) => ['linux-x86_64','macos-arm64'].includes(host)? [...layers,'fixtures'] : layers
const graph = {
  dependencies: [],
  foundation: ['dependencies'],
  'boot-runtime': ['foundation'],
  'bootstrap-tools': ['foundation'],
  vm: ['foundation'],
  'public-rxc': ['foundation','vm'],
  bootstrap: ['foundation','vm'],
  'toolchain-g0': ['bootstrap-tools','bootstrap','public-rxc'],
  libraries: ['toolchain-g0'],
  native: ['foundation','vm'],
  forge: ['libraries','bootstrap'],
  product: ['libraries','native','forge','public-rxc'],
  fixtures: ['libraries'],
  'compiler-g0': ['foundation','boot-runtime','public-rxc'],
  'toolchain-g1': ['compiler-g0'],
  'toolchain-g2': ['toolchain-g1']
}
const targets = {
  dependencies:['lemon','re2c'], foundation:['rxbin','platform'], vm:['rxbvm','rxvm'],
  'public-rxc':['rxc'], 'boot-runtime':['rxc-boot','rxas-boot'], 'bootstrap-tools':['rxc-boot','rxas-boot'],
  bootstrap:['stage-0-boot','rxforge'], 'toolchain-g0':['rxc-b','rxlang','rxas','rxlink'],
  libraries:['rxfnsg','rxfnsc','rxfnsl'], native:['sqlite','sqlite_static','vector','vector_static'],
  forge:['rxstdlib_forge'], product:['stage-product','stage-optional','sqlite','sqlite_static','vector','vector_static'],
  fixtures:['qa-rxvm-inputs']
}
const ownership = [
  ['fixtures',/^(cmake\/CrexxQaFixtures|tools\/sanitizer-fixtures|interpreter\/tests\/(rexx\/(test_(rxvml_spans|context_output|persistent_worker_executor)|sustained_vm_)|test_initializer_lineage|sustained_vm)|tests\/rxpa\/rxpa_objects\.c|langtools\/tests\/CMakeLists)/],
  ['compiler-g0',/^research\/level-l\/compilers\/(CMakeLists|tests\/levelb\/(generation(_sources)?|nested|sdk)\.crexx)|^scripts\/qa-generation/],
  ['dependencies',/^third_party\/(lemon|re2c)\//],
  [null,/^platform\/platform_terminal_harness\.c$/],
  ['foundation',/^interpreter\/(rxvmparse_bindings\.h|rxvminvoke\.h|rxvmparse_cursor\.c|rxvminvoke\.c)$/],
  ['product',/^examples\/(gcd\.crexx|functions\/array-formatting\/(CMakeLists\.txt|.*\.crexx))$/],
  ['product',/^examples\/fortran_iv\/grammar\/fortran4\.levell/],
  [null,/(^|\/)(tests?([._-][^/]*)?|parsingtests|docs?|examples?|pocs|benchmarks?|performance|experiments|fuzz|[.][^/]+)(\/|$)|\.(md|pdf|html|rst)$/i],
  ['dependencies',/^third_party\//],
  ['bootstrap-tools',/^(compiler\/boot|assembler\/boot)\//],
  ['public-rxc',/^cmake\/CrexxClassicUnicode|^lib\/rxfnsb\/unicode\/data\/unicode-.*\/UnicodeData\.txt$/],
  ['toolchain-g0',/^compiler\/exits\/|^lib\/(rxfnsb\/|rxfnsl\/|CMakeLists)|^tools\/unicode\/|^cmake\/Crexx(PackExecutable|ImportRoots|Publish)/],
  ['public-rxc',/^compiler\//],
  ['vm',/^interpreter\//],
  ['foundation',/^(binutils|platform|rxpa|messages)\/|^(VERSION|CMakeLists\.txt)$|^cmake\/Crexx(Version|WindowsUtf8|MSVCRuntime|ToolDependencies|RxasCatalog)|^cmake\/crexx_version/],
  ['bootstrap',/^(assembler|cpacker|linker)\/|^lib\/plugins\/(fs|hash|llama)\//],
  ['forge',/^scripts\/qa-forge|^langtools\/perf\//],
  ['libraries',/^langtools\/compilers\/levelc\/|^lib\/(classlib|rxfnsg|rxfnsc|ui)\/|^rexxscript\/|^tools\/build-system\/levelg\//],
  ['toolchain-g0',/^langtools\/|^tools\/(generate-rxas-catalog|rxas-catalog-liveness)|^lib\/plugins\/cstream/],
  ['native',/^lib\/(plugins|veclib)\//],
  ['product',/^(preprocessor|driver|debugger|tools\/rxbuild)\/|^cmake\/Crexx(Install|Bootstrap)/]
]
function owner(name) { return ownership.find(([,pattern])=>pattern.test(name))?.[0] ?? null }
function groups(name) {
  const group=owner(name), list=new Set(group?[group]:[])
  if(/^scripts\/qa-(stage|package)\.cjs$|^cmake\/CrexxBootstrap[^/]*\.cmake$/.test(name))
    return new Set(layers.concat(['fixtures']))
  if(!group)return list
  if(name==='assembler/rxas.h')list.add('vm')
  if(/^tools\/(generate-rxas-catalog\.c|rxas-catalog-liveness\.h)$/.test(name))list.add('bootstrap')
  if(name.startsWith('assembler/'))list.add('bootstrap-tools')
  if(list.has('bootstrap-tools'))list.add('boot-runtime')
  if(/^lib\/plugins\//.test(name))list.add('native')
  if(/^lib\/plugins\/(console|float|globalv|id|keyaccess|platform|stats|vector|sqlite|cstream)\//.test(name))list.add('libraries')
  if(/^compiler\/(?!boot\/|exits\/).*\.(h|inc)$|^assembler\/.*\.h$/.test(name))list.add('bootstrap-tools')
  if(/^assembler\/|^cmake\/CrexxClassicUnicode|^lib\/rxfnsb\/unicode\/data\/unicode-.*\/UnicodeData\.txt$/.test(name))list.add('public-rxc')
  if(/^assembler\/|^compiler\/(?!boot\/|exits\/)|^cmake\/CrexxClassicUnicode|\/UnicodeData\.txt$/.test(name))list.add('native')
  if(/^interpreter\/|^lib\/plugins\/(fs|hash|cstream)\/|^langtools\/(?!compilers\/levelc)|^lib\/(rxfnsb|rxfnsl)\/|^compiler\/exits\//.test(name))list.add('compiler-g0')
  if(/^tools\/(generate-rxas-catalog\.c|rxas-catalog-liveness\.h)$/.test(name))list.add('compiler-g0')
  if(list.has('compiler-g0')&&!/^interpreter\//.test(name))list.add('toolchain-g1')
  return list
}
function inputs(kind,host=profile(),pin=pinFor) {
  const seen=new Set(), seeds={}
  function add(k) {
    if(seen.has(k))return
    if(!Object.hasOwn(graph,k))throw Error('unknown package '+k)
    const pinned=pin(host,k)
    if(pinned){seeds[k]=pinned.digest;return}
    seen.add(k)
    graph[k].forEach(add)
  }
  add(kind)
  return {seen,seeds}
}
let tree
function sourceKey(kind, host=profile(), rows, env=process.env, pin=pinFor) {
  if(!profiles.includes(host)||!Object.hasOwn(graph,kind))throw Error('unknown target')
  const selected=pin(host,kind)
  if(selected)return selected.key
  const {seen,seeds}=inputs(kind,host,pin)
  const gen=generations.includes(kind)
  const parser=!(kind==='bootstrap-tools'&&env.CREXX_QA_SEED_MODE==='candidate')&&!gen && !host.startsWith('windows-') && (seen.has('bootstrap-tools')||seen.has('boot-runtime')||seen.has('bootstrap')||seen.has('public-rxc')||seen.has('native'))
  if(parser&&!/^[a-f0-9]{40}$/.test(env.CREXX_QA_DSL_REVISION))throw Error('unresolved parser')
  const level=env.CREXX_QA_GENERATION_OPT_LEVEL||'1'
  if(gen && !/^[012]$/.test(level))throw Error('invalid optimization')
  const fields=['crexx-qa-v4',kind,host,seeds,parser?env.CREXX_QA_DSL_REVISION:null,
    gen||kind==='bootstrap-tools'&&env.CREXX_QA_SEED_MODE==='candidate'?'Release-nojit':'Release-jit',gen&&kind!=='compiler-g0'?level:null,
    (seen.has('compiler-g0')||kind==='bootstrap-tools')&&env.CREXX_QA_SEED_MODE==='candidate'?[env.GITHUB_SHA,env.GITHUB_RUN_ID,env.GITHUB_RUN_ATTEMPT]:null]
  const records=rows || (tree??=execFileSync('git',['ls-tree','-rz','--full-tree','HEAD'],
    {encoding:'utf8',maxBuffer:64<<20}).split('\0').filter(Boolean))
  for(const row of records){
    const name=row.slice(row.indexOf('\t')+1)
    if(host.startsWith('windows-')&&name==='assembler/rxas_dsl.c')continue
    if([...groups(name)].some(g=>seen.has(g)))fields.push(row)
  }
  return hash(JSON.stringify(fields))
}
function plan(host,component,mode) {
  if(!profiles.includes(host)||!Object.hasOwn(targets,component)||!['plan','incremental','clean','require'].includes(mode))
    throw Error('unknown profile, component or mode')
  if(component==='fixtures'&&!kinds(host).includes('fixtures'))throw Error('VM fixtures require Linux or Apple Silicon')
  const {seen,seeds}=inputs(component,host,mode==='clean'?()=>null:pinFor)
  // The installed prefix contains the current pair. Its bytes do not form an
  // input to a library generated with an independently pinned pair.
  const packages = new Set([...Object.keys(seeds),...[...seen].reverse()])
  if(seen.has('toolchain-g0'))packages.add('boot-runtime')
  const selected=component==='vm'&&host!=='windows-msvc'?[...targets.vm,'rxtvm']:targets[component]
  return {host,component,mode,targets:selected,seeds,packages:mode==='clean'?[]:[...packages]}
}
if(require.main===module)console.log(JSON.stringify(plan(...process.argv.slice(2)),null,2))
module.exports={graph,ownership,groups,inputs,owner,profiles,kinds,generations,sourceKey,hash,profile,plan,targets}

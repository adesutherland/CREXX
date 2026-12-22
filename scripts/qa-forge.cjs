// Profile-specific cache of the native and WebAssembly outputs. The compiler
// must acknowledge the baseline ISA for every native x86-64 module.
const fs = require('node:fs')
const path = require('node:path')
const {createHash} = require('node:crypto')
const {spawnSync} = require('node:child_process')
const hash = data => createHash('sha256').update(data).digest('hex')
const digest = name => hash(fs.readFileSync(name))

// Preserve the order and identity of each provider directory. Only a
// verified host's exact bin directory moves with the composed prefix.
function providerArgs(args, roots) {
  const bins = new Set(roots.map(root => root.replaceAll('\\','/') + '/bin'))
  return args.map((arg,i) => args[i-1] === '--provider-path'
    ? arg.split(';').map(dir => bins.has(dir.replaceAll('\\','/')) ? '<HOST>/bin' : dir).join(';')
    : arg)
}

function fingerprint(args, build, cpu, tool, imported) {
  const roots = imported ? [path.join(imported,'host')] : []
  const items = providerArgs(args, roots).filter((_, i) => i !== args.indexOf('-o') + 1)
    .map(arg => arg.endsWith('.rxbin') ? [path.basename(arg), digest(arg)]
      : arg.replaceAll('\\','/').replaceAll(build.replaceAll('\\','/') + '/', '<build>/'))
  return hash(JSON.stringify([cpu, digest(tool), ...items]))
}

function run(build, imported, tool, ...args) {
  if (!args.includes('-o')) throw Error('Forge output missing')
  const out = args[args.indexOf('-o') + 1]
  const target = args.find(v => v.startsWith('--target='))?.slice(9) ??
    (args.includes('--target') ? args[args.indexOf('--target') + 1] : 'native')
  const x64 = process.arch === 'x64' && !['wasm','wasi','wasm32'].includes(target)
  const cpu = x64 ? 'x86-64' : 'host'
  const name = fingerprint(args, build, cpu, tool, imported) + '.o'
  const cache = path.join(imported,'forge','objects',name)
  const dir = path.join(build,'qa-forge')
  fs.mkdirSync(dir,{recursive:true})
  const saved = path.join(dir,name)
  if (fs.existsSync(cache)) {
    if (x64) {
      const proof = JSON.parse(fs.readFileSync(path.join(imported,'forge','isa.json')))
      if (proof.target !== cpu || proof.files['objects/'+name] !== digest(cache)) throw Error('Forge ISA mismatch')
    }
    fs.copyFileSync(cache,out)
    console.log('Reused Forge output',path.basename(out))
  } else {
    const env = {...process.env}
    if (x64) env.CREXX_QA_FORGE_CPU = cpu
    const result = spawnSync(tool,args,{env,stdio:['ignore','inherit','pipe'],encoding:'utf8',maxBuffer:64<<20})
    const lines = (result.stderr || '').split(/\r?\n/)
    const evidence = 'CREXX_QA_FORGE_CPU=x86-64'
    process.stderr.write(lines.filter(v=>v !== evidence).join('\n'))
    if (result.status !== 0) throw result.error || Error('Forge failed '+result.status)
    const expected = args.includes('--emit-lib') ? args.filter(v => v.endsWith('.rxbin')).length : 1
    if (x64 && (!expected || lines.filter(v=>v===evidence).length !== expected)) throw Error('Missing x86-64 proof')
  }
  fs.copyFileSync(out,saved+'.'+process.pid)
  fs.renameSync(saved+'.'+process.pid,saved)
  if (x64) fs.writeFileSync(saved+'.json',JSON.stringify({sha256:digest(out),output:path.basename(out)}))
}
if (require.main === module) run(...process.argv.slice(2))
module.exports = {fingerprint,run,providerArgs}

const {execFileSync}=require('node:child_process')
const {existsSync}=require('node:fs')
const {resolve}=require('node:path')
const roots=['docs/qa/', 'performance/evidence/', 'concurrency/evidence/', 'bin/', 'demos/', 'experiments/', 'Utilities/', 'tools/docker_scripts/']
function violations(names) {
  return names.filter(name=>{
    const parts=name.split('/')
    const fixture=parts.includes('tests') && (parts.includes('fixtures')||parts.includes('golden'))
    return roots.some(root=>name.startsWith(root)) || (name.endsWith('.log')&&!name.startsWith('third_party/')&&!fixture)
  }).sort()
}
if(require.main===module){
  const cwd=resolve(__dirname,'..')
  const bad=violations(execFileSync('git',['ls-files','-z'],{cwd,encoding:'utf8',maxBuffer:32<<20})
    .split('\0').filter(p=>p&&existsSync(resolve(cwd,p))))
  if(bad.length) throw Error('Tracked disposable output or retired source owners\n'+bad.join('\n'))
  console.log('Tracked source hygiene passed')
}
module.exports={violations}

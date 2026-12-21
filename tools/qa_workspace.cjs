const fs=require('node:fs')
const path=require('node:path')
const marker='.crexx-qa-workspace.json'
function create(parent=require('node:os').tmpdir()){
  const dir=fs.realpathSync(fs.mkdtempSync(path.join(parent,'crexx-qa-')))
  fs.writeFileSync(path.join(dir,marker),JSON.stringify({version:1,path:dir}),{flag:'wx'})
  return dir
}
function cleanup(directory){
  const dir=path.resolve(directory), id=path.join(dir,marker)
  if(!path.basename(dir).startsWith('crexx-qa-') || fs.lstatSync(dir).isSymbolicLink() ||
    fs.realpathSync(dir)!==dir || !fs.lstatSync(id).isFile())throw Error('Expected original owned QA workspace')
  require('node:assert/strict').deepEqual(JSON.parse(fs.readFileSync(id)),{version:1,path:dir})
  fs.rmSync(dir,{recursive:true})
}
if(require.main===module){
  const [op,arg,parent]=process.argv.slice(2)
  if(op==='create'&&(!arg||arg==='--parent'))console.log(create(parent))
  else if(op==='cleanup'&&arg)cleanup(arg)
  else throw Error('Expected create [--parent path] or cleanup directory')
}
module.exports={create,cleanup}

const {test}=require('node:test')
const assert=require('node:assert/strict')
const fs=require('node:fs')
const path=require('node:path')
const {spawn,spawnSync}=require('node:child_process')
const {once}=require('node:events')
const {create,cleanup}=require('../../tools/qa_workspace.cjs')
const {violations}=require('../check-source-hygiene.cjs')
test('only the original owned path is removable',t=>{
  const parent=create(), dir=create(parent), sibling=path.join(parent,'active-work')
  t.after(()=>cleanup(parent))
  fs.mkdirSync(sibling)
  fs.writeFileSync(path.join(sibling,'keep'),'active')
  assert.throws(()=>cleanup(sibling))
  const alias=path.join(parent,'crexx-qa-link')
  fs.symlinkSync(dir,alias,'junction')
  assert.throws(()=>cleanup(alias))
  fs.unlinkSync(alias)
  const moved=path.join(parent,'crexx-qa-moved')
  fs.renameSync(dir,moved)
  assert.throws(()=>cleanup(moved))
  fs.renameSync(moved,dir)
  cleanup(dir)
  assert.ok(!fs.existsSync(dir))
  assert.equal(fs.readFileSync(path.join(sibling,'keep'),'utf8'),'active')
})
const producer="const dir=require(process.argv[1]).create(process.argv[2]);require('node:fs').writeFileSync(require('node:path').join(dir,'failure.log'),'diagnostic');console.log(dir);"
test('failed and interrupted producers retain diagnostics',async t=>{
  const parent=create()
  t.after(()=>cleanup(parent))
  const args=[require.resolve('../../tools/qa_workspace.cjs'),parent]
  function check(value){
    const dir=String(value).trim()
    assert.equal(fs.readFileSync(path.join(dir,'failure.log'),'utf8'),'diagnostic')
    cleanup(dir)
    assert.ok(!fs.existsSync(dir))
  }
  for(const code of [1,130,143]){
    const result=spawnSync(process.execPath,['-e',producer+'process.exitCode='+code,...args])
    assert.equal(result.status,code)
    check(result.stdout)
  }
  const child=spawn(process.execPath,['-e',producer+'setInterval(()=>{},1000)',...args])
  const exit=once(child,'exit')
  try {
    const [dir]=await once(child.stdout,'data')
    child.kill()
    assert.notEqual((await exit)[0],0)
    check(dir)
  } finally { if(child.exitCode===null&&!child.killed)child.kill() }
})
test('retain upstream logs, fixtures, golden files and permanent inputs',()=>{
  assert.deepEqual(violations(['compiler/tests/golden/diagnostic.log','tests/invalid.rxas','third_party/re2c/test/parser.log',
    'tests/fixtures/invalid.log','tests/native-inference/fixtures/model.gguf','lib/rxfnsb/unicode/data/UnicodeData.txt','docs/books/figure.pdf']),[])
  const bad=['docs/qa/new-run/input.crexx','performance/evidence/new/results.csv','concurrency/evidence/session.md','compiler/build.log']
  assert.deepEqual(violations(bad),bad.sort())
})

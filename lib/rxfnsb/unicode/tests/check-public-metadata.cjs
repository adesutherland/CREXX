// Compare each disassembled inventory to the public contract independently.
const assert = require('node:assert/strict')
const {spawn} = require('node:child_process')
const {createInterface} = require('node:readline')
const [tool,core,levelG] = process.argv.slice(2)
const expected = {
  version:['.string',''],
  encode:['.binary','text=.string,?encoding=.string,?replacement=.binary'],
  decode:['.string','data=.binary,?encoding=.string,?replacement=.string'],
  isdecodable:['.boolean','data=.binary,?encoding=.string'],
  isencodingsupported:['.boolean','encoding=.string'],
  graphemecount:['.int','text=.string'],
  graphemesubstr:['.string','text=.string,start=.int,?length=.int,?pad=.string'],
  graphemepos:['.int','needle=.string,haystack=.string,?start=.int']
}
for(const form of ['nfd','nfc','nfkd','nfkc']){
  expected['to'+form]=['.string','expose text=.string']
  expected['is'+form]=['.boolean','expose text=.string']
}
for(const fn of ['touppercase','tolowercase','tocasefold','tosimplecasefold','toturkiccasefold','toturkicsimplecasefold','graphemereverse'])
  expected[fn]=['.string','text=.string']
async function check(image, classes) {
  const child=spawn(tool,[image],{stdio:['ignore','pipe','inherit']})
  const done=new Promise((resolve,reject)=>child.once('error',reject).once('close',resolve))
  const functions={}, types=[], exports=[]
  for await (const line of createInterface({input:child.stdout,crlfDelay:Infinity})) {
    const exposed=/\.expose=rxunicode\.([^.\s]+)\s*$/.exec(line)
    if(exposed)exports.push(exposed[1].toLowerCase())
    const meta=/^\s*\.meta "rxunicode\.([^." ]+)"="([^"]+)" "([^"]+)" (.*)$/.exec(line)
    if(!meta)continue
    const name=meta[1].toLowerCase()
    if(meta[4].trim()==='.class')types.push(name)
    const call=/^\S+\(\) "((?:\\.|[^"\\])*)"\s*$/.exec(meta[4])
    if(!call)continue
    assert.equal(meta[2].toLowerCase(),'b')
    assert.equal(Object.hasOwn(functions,name),false,'duplicate '+name)
    functions[name]=[meta[3].toLowerCase(),call[1].replaceAll('\\?','?')]
  }
  assert.equal(await done,0)
  assert.deepEqual(types.sort(),classes.sort())
  assert.deepEqual(exports.sort(),Object.keys(expected).sort())
  assert.deepEqual(functions,expected)
}
assert.equal(Object.keys(expected).length,23)
check(core,[]).then(()=>check(levelG,['graphemes','graphemeiterator']))
  .then(()=>console.log('UNICODE_PUBLIC_METADATA|PASS: B23 and G23+2'))
  .catch(e=>{console.error(e);process.exitCode=1})

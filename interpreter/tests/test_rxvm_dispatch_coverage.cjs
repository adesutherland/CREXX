// Retain per-engine positive dispatch evidence, including forms removed by optimization.
const fs=require('node:fs'), path=require('node:path'),os=require('node:os')
const {spawnSync,execFileSync}=require('node:child_process')
const assert=require('node:assert/strict')
function catalogue(text){
  const ops=new Map()
  for(const line of text.split(/\r?\n/).filter(v=>/^\s*X\s*\(/.test(v))){
    const entry=/^\s*X\s*\(\s*(\w+),\s*(\d+),/.exec(line)
    assert(entry&&!ops.has(+entry[2]),'invalid or duplicate opcode '+line)
    ops.set(+entry[2],entry[1])
  }
  assert(ops.size)
  for(let i=0;i<ops.size;i++)assert(ops.has(i),'catalogue gap at '+i)
  return ops
}
function check(engine,ops,hits){
  for(const id of hits)assert(ops.has(id),'unknown dispatch '+id)
  const required=[...ops.keys()].filter(i=>!['INULL','IUNKNOWN','INTERRUPT'].includes(ops.get(i)))
  assert(required.length)
  const missing=required.filter(i=>!hits.has(i)).map(i=>ops.get(i))
  console.log(engine,(required.length-missing.length)+'/'+required.length,'public opcodes dispatched')
  assert.deepEqual(missing,[],'missing '+engine+' dispatch '+missing.join(', '))
}
function profile(vm,report,image,status,expected){
  const r=spawnSync(vm,['--no-jit','--no-autoload','--profile=counts','--profile-output',report,image],
    {input:'check-\n',encoding:'utf8',maxBuffer:32<<20})
  const text=r.stdout+'\n'+r.stderr
  assert(r.status===status&&!/FAIL:|BAD:|PANIC:|AddressSanitizer|LeakSanitizer/.test(text)&&
    (!expected||text.includes(expected)),image+' status '+r.status+' '+text.slice(-1600))
  const rows=fs.readFileSync(report,'utf8').trim().split(/\r?\n/)
  const fields=row=>row.split(/,(?=(?:[^"]*"[^"]*")*[^"]*$)/).map(s=>s.replace(/^"|"$/g,'').replaceAll('""','"'))
  const header=fields(rows.shift()),summary={},hits=[]
  for(const row of rows){
    const values=fields(row), get=name=>values[header.indexOf(name)]
    if(get('section')==='summary')summary[get('name')]=get('value')
    if(get('section')==='instruction'&&Number(get('count'))>0)hits.push(Number(get('id')))
  }
  const required={profile_mode:'counts',result:String(status),invalid_events:'0',counter_overflow:'0',
    vm_mode:path.basename(vm)==='rxbvm'?'rxbvm':'rxvm'}
  for(const [key,value] of Object.entries(required))assert.equal(summary[key],value,key+' '+image)
  assert(hits.length,'no positive counts')
  return hits
}
function run(build,assembler,...cases){
  const ops=catalogue(fs.readFileSync(path.join(__dirname,'../../binutils/include/rxops.h'),'utf8'))
  const images=cases.map(name=>['tests_'+name,0])
  images.push(['test_gate_f_channel_local',0,'PASS: Gate F F1c local channel'],
    [path.join(build,'tests/rxpa/parse_cursor_core.rxbin'),0,'PARSE_CURSOR_CORE_PASS'])
  const dir=fs.mkdtempSync(path.join(os.tmpdir(),'dispatch-'))
  function assemble(src,name){
    const stem=path.join(dir,name)
    execFileSync(assembler,['-n','-o',stem,src],{stdio:'inherit'})
    return stem
  }
  try{
    for(const name of cases){
      const src=path.join(__dirname,'tests_'+name+'.rxas')
      if(fs.existsSync(src))images.push([assemble(src,'raw_'+name),0])
    }
    images.push([assemble(path.join(__dirname,'tests_vm_operand_forms.rxas'),'forms'),0,'check-17\n2.5\nQ\nPASS: VM operand forms'])
    for(const [code,instruction] of [[0,'exit'],[7,'exit 7'],[9,'load r0,9\n    exit r0']]){
      const src=path.join(dir,'exit'+code+'.rxas')
      fs.writeFileSync(src,'.globals=0\nmain() .locals=1\n    '+instruction+'\n    ret 1\n')
      images.push([assemble(src,'exit'+code),code])
    }
    for(const engine of ['rxbvm','rxtvm']){
      const hits=new Set()
      images.forEach((image,i)=>profile(path.join(build,'bin',engine),path.join(dir,engine+i+'.csv'),...image).forEach(n=>hits.add(n)))
      check(engine,ops,hits)
    }
  }finally{fs.rmSync(dir,{recursive:true})}
}
if(require.main===module)run(...process.argv.slice(2))
module.exports={catalogue,check,profile}

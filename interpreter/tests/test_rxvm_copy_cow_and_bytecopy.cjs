// Handwritten scalar and widened targets shared by both concrete VMs.
const assert=require('node:assert/strict')
const path=require('node:path'),fs=require('node:fs'),os=require('node:os')
const {spawnSync}=require('node:child_process')
const bytes=(size,m,k)=>Buffer.from(Array.from({length:size},(_,i)=>(i*m+k)%256))
const hex=b=>b.toString('hex')
const cow=`.globals=0

main() .locals=10
    numsci 18, 1, 1
    call r1, test_hot_binary_cow_jit()
    say r1
    call r2, test_hot_string_attr_stem_cow()
    say r2
    ret 0

/* Hot JIT/AOT kernel: no helper ops inside hot_bin_mutator so rxvm_jit_orc
 * compiles AUTO_OP_BSET (u8/i32/i64), AUTO_OP_PSETI, AUTO_OP_PSETF, and
 * AUTO_OP_BSETF directly to inline native machine code with COW detach diamonds! */
hot_bin_mutator() .locals=10
    load r1, 1
hbm_loop:
    bgt hbm_done, r1, 8
    /* Mutate a1..a4 in place via inline JIT/AOT binary writers while a1..a4
     * initially share backing with caller's r2 original via COW! */
    load r2, 0
    load r3, 255
    bsetu8 a1, r2, r3
    load r2, 8
    load r3, -123456789
    bseti32 a1, r2, r3
    load r2, 16
    load r3, 1234567890123456
    bseti64 a1, r2, r3

    load r2, 1
    load r3, -987654321098765
    pseti a2, r2, r3

    load r2, 2
    load r4, 6.25
    psetf a3, r2, r4

    load r2, 24
    load r4, -13.5
    bsetf64 a4, r2, r4

    inc r1
    br hbm_loop
hbm_done:
    bgetu8 r5, a1, r2
    load r2, 0
    bgetu8 r6, a1, r2
    ret r6

test_hot_binary_cow_jit() .locals=16
    load r2, 0x${hex(bytes(96,37,11))}
    load r1, 1
thb_outer:
    bgt thb_after_hot, r1, 6
    /* Create 4 COW-shared copies of r2 (64 bytes > 32B COW cutoff) */
    copy r3, r2
    bcopy r4, r2
    copy r5, r2
    bcopy r6, r2
    call4 r7, hot_bin_mutator(), r3, r4, r5, r6

    /* Verify r2 is 100% uncorrupted bit-for-bit! */
    bineq r0, r2, 0x${hex(bytes(96,37,11))}
    brf thb_fail_orig, r0

    /* Verify mutated copies detached and hold their distinct written values */
    ieq r0, r7, 255
    brf thb_fail_mut, r0
    load r8, 16
    bgeti64 r9, r3, r8
    ieq r0, r9, 1234567890123456
    brf thb_fail_mut, r0
    load r8, 1
    pgeti r9, r4, r8
    ieq r0, r9, -987654321098765
    brf thb_fail_mut, r0
    load r8, 2
    pgetf r10, r5, r8
    feq r0, r10, 6.25
    brf thb_fail_mut, r0
    load r8, 24
    bgetf64 r10, r6, r8
    feq r0, r10, -13.5
    brf thb_fail_mut, r0

    inc r1
    br thb_outer

thb_after_hot:
    /* Also test helper-backed binary mutators: bupdate, bmove, bmemmove, setbyte, bslice */
    load r11, 0xdeadbeefcafebabe
    copy r3, r2
    load r8, 4
    bupdate r3, r8, r11
    bineq r0, r2, 0x${hex(bytes(96,37,11))}
    brf thb_fail_orig, r0

    bcopy r4, r2
    load r8, 8
    icopy r4, r8
    load r8, 0
    icopy r11, r8
    load r9, 8
    bmove r4, r11, r9
    bineq r0, r2, 0x${hex(bytes(96,37,11))}
    brf thb_fail_orig, r0

    copy r5, r2
    load r8, 0
    icopy r5, r8
    load r8, 16
    load r9, 12
    bmemmove r5, r8, r9
    bineq r0, r2, 0x${hex(bytes(96,37,11))}
    brf thb_fail_orig, r0

    bcopy r6, r2
    load r8, 3
    load r9, 254
    setbyte r6, r8, r9
    bineq r0, r2, 0x${hex(bytes(96,37,11))}
    brf thb_fail_orig, r0

    /* In-place bslice on a COW-shared copy */
    copy r6, r2
    load r8, 4
    load r9, 16
    bslice r6, r6, r8, r9
    blen r12, r6
    ieq r0, r12, 16
    brf thb_fail_mut, r0
    bineq r0, r2, 0x${hex(bytes(96,37,11))}
    brf thb_fail_orig, r0

    ret "COW_BINARY_OK"
thb_fail_orig:
    ret "COW_BINARY_FAIL_ORIG_CORRUPTED"
thb_fail_mut:
    ret "COW_BINARY_FAIL_MUTATION"

test_hot_string_attr_stem_cow() .locals=16
    load r2, "AlphaBetaGammaDelta_0123456789_COW_Shared_String_Payload_XYZ_CacheLine+"
    load r1, 1
ths_loop:
    bgt ths_stem, r1, 6
    /* Copy via copy, scopy, attrsets/attrgets */
    copy r3, r2
    scopy r4, r2
    setattrs r5, 2
    attrsets r5, 1, r2
    attrgets r6, 1, r5

    /* Mutate r3 via append, r4 via strupper, r6 via strlower, r7 via in-place substring */
    load r8, "_TAIL"
    append r3, r8
    strupper r4, r4
    strlower r6, r6
    copy r7, r2
    load r9, 5
    load r10, 12
    substring r7, r7, r9, r10

    /* Original r2 and attribute 1 of r5 must remain completely unchanged! */
    seq r0, r2, "AlphaBetaGammaDelta_0123456789_COW_Shared_String_Payload_XYZ_CacheLine+"
    brf ths_fail_str, r0
    attrgets r11, 1, r5
    seq r0, r11, "AlphaBetaGammaDelta_0123456789_COW_Shared_String_Payload_XYZ_CacheLine+"
    brf ths_fail_str, r0
    seq r0, r7, "BetaGammaDel"
    brf ths_fail_str, r0

    /* stoi null-termination on COW string must not corrupt original */
    load r12, "000000000000000000000000000000000000000000000000000000000000000000012345"
    copy r13, r12
    stoi r13
    ieq r0, r13, 12345
    brf ths_fail_str, r0
    seq r0, r12, "000000000000000000000000000000000000000000000000000000000000000000012345"
    brf ths_fail_str, r0

    inc r1
    br ths_loop

ths_stem:
    /* Native stem COW copy + independent mutation & reset */
    steminit r3
    load r4, "long_cow_stem_key_0123456789_abcdefghijklmnopqrstuvwxyz_cacheline_64+"
    load r5, "long_cow_stem_val_0123456789_abcdefghijklmnopqrstuvwxyz_cacheline_64+"
    stemset r3, r4, r5
    copy r6, r3
    load r7, "mutated_cow_stem_val_9876543210_zyxwvutsrqponmlkjihgfedcba_cache_64+"
    stemset r6, r4, r7
    stemget r8, r3, r4
    seq r0, r8, "long_cow_stem_val_0123456789_abcdefghijklmnopqrstuvwxyz_cacheline_64+"
    brf ths_fail_stem, r0
    stemget r9, r6, r4
    seq r0, r9, "mutated_cow_stem_val_9876543210_zyxwvutsrqponmlkjihgfedcba_cache_64+"
    brf ths_fail_stem, r0
    load r10, "reset_default_0123456789_abcdefghijklmnopqrstuvwxyz_cacheline_64_plus"
    stemreset r6, r10
    stemget r8, r3, r4
    seq r0, r8, "long_cow_stem_val_0123456789_abcdefghijklmnopqrstuvwxyz_cacheline_64+"
    brf ths_fail_stem, r0

    ret "COW_STRING_ATTR_STEM_OK"
ths_fail_str:
    ret "COW_STRING_FAIL"
ths_fail_stem:
    ret "COW_STEM_FAIL"
`
function kernel(name,linked){
  const link=linked?'    link r14, r10\n':''
  return `${name}() .locals=19
    copy r10, a1
    icopy r3, a2
    icopy r16, a3
    load r14, "destination"
    load r1, 873
    icopy r14, r1
    load r1, 9.5
    fcopy r14, r1
    load r4, -44
    load r17, -55
${link}    setattrs r14, 7
    bresize r14, r3
    blen r9, r14
    load r6, 0
    isub r15, r3, 1
${name}_loop:
    igt r12, r6, r15
    brt ${name}_end, r12
    iadd r4, r16, 3
    iadd r4, r4, r6
    bgetu8 r17, r10, r4
    bsetu8 r14, r6, r17
    bctp ${name}_loop, r6
${name}_end:
    attrgeti r1, 1, r10
    attrseti r14, 1, r6
    attrseti r14, 2, r12
    attrseti r14, 3, r4
    attrseti r14, 4, r17
    attrseti r14, 5, r10
    attrsetf r14, 6, r10
    attrsets r14, 6, r10
    attrseti r14, 7, r1
    ret r14
`
}
const extra=`copy_base_only() .locals=9
    null r1
    bresize r1, a2
    load r4, 0
    isub r5, a2, 1
copy_base_only_loop:
    igt r6, r4, r5
    brt copy_base_only_end, r6
    iadd r7, a3, r4
    bgetu8 r8, a1, r7
    bsetu8 r1, r4, r8
    bctp copy_base_only_loop, r4
copy_base_only_end:
    ret r1

copy_direct_idx() .locals=7
    null r1
    bresize r1, a2
    load r3, 0
    isub r4, a2, 1
copy_direct_idx_loop:
    igt r5, r3, r4
    brt copy_direct_idx_end, r5
    bgetu8 r6, a1, r3
    bsetu8 r1, r3, r6
    bctp copy_direct_idx_loop, r3
copy_direct_idx_end:
    ret r1
`
const guards={
  copy_sparrow:`    bne copy_sparrow_loop, r6, 0
    blt copy_sparrow_loop, r3, 256
    blen r12, r10
    isub r12, r12, r3
    isub r12, r12, 3
    blt copy_sparrow_loop, r16, -3
    blt copy_sparrow_loop, r12, r16
    iadd r4, r16, 3
    bgetu8 r17, r10, r4
    bsetu8 r14, r6, r17
    inc r6
copy_sparrow_wide:
    isub r12, r3, r6
    blt copy_sparrow_loop, r12, 9
    iadd r4, r16, 3
    iadd r4, r4, r6
    bgeti64 r17, r10, r4
    bseti64 r14, r6, r17
    iadd r6, r6, 8
    br copy_sparrow_wide
`,
  copy_base_only:`    bne copy_base_only_loop, r4, 0
    blt copy_base_only_loop, a2, 256
    blen r6, a1
    isub r6, r6, a2
    blt copy_base_only_loop, a3, 0
    blt copy_base_only_loop, r6, a3
    bgetu8 r8, a1, a3
    bsetu8 r1, r4, r8
    inc r4
copy_base_only_wide:
    isub r6, a2, r4
    blt copy_base_only_loop, r6, 9
    iadd r7, a3, r4
    bgeti64 r8, a1, r7
    bseti64 r1, r4, r8
    iadd r4, r4, 8
    br copy_base_only_wide
`,
  copy_direct_idx:`    bne copy_direct_idx_loop, r3, 0
    blt copy_direct_idx_loop, a2, 256
    blen r5, a1
    blt copy_direct_idx_loop, r5, a2
    bgetu8 r6, a1, r3
    bsetu8 r1, r3, r6
    inc r3
copy_direct_idx_wide:
    isub r5, a2, r3
    blt copy_direct_idx_loop, r5, 9
    bgeti64 r6, a1, r3
    bseti64 r1, r3, r6
    iadd r3, r3, 8
    br copy_direct_idx_wide
`}

function fixture(foreign,wide) {
  const source=bytes(280,73,131),lines=['.globals=1','']
  if(foreign)lines.push('foreign_entry() .locals=3','    br copy_sparrow_loop','')
  lines.push('main() .locals=16')
  const emit=(...ops)=>lines.push(...ops.map(v=>'    '+v))
  const check=(op,args,fail)=>emit(op+' r0, '+args,'brf '+fail+'_fail, r0')
  const result=expected=>{
    if(expected.length)check('bineq','r13, 0x'+hex(expected),'bytes')
    else{emit('blen r8, r13');check('ieq','r8, 0','bytes')}
  }
  emit('load r5, "source"','load r6, -437','load r7, -4.75','sigcall bounds_response(), "OUT_OF_RANGE"',
    'load g0, 0','load r10, 0x'+hex(source.subarray(0,270)),'load r11, 269','load r12, 5','load r8, -55','bcheckrange r10, r12, r11')
  check('ieq','g0, 1','signals');check('ieq','r8, -55','live')
  const cases=[0,1,8,9,255,256,257,258,264,265,269].map(n=>[n,source,false])
  cases.push([265,source.subarray(0,270),false],[9,source,true])
  for(const [n,src,linked] of cases){
    const start=linked?0:5, data=src.subarray(start,start+n)
    assert.equal(data.length,n)
    emit('load g0, 0','load r10, 0x'+hex(src),'scopy r10, r5','icopy r10, r6','fcopy r10, r7','setattrs r10, 1',
      'attrseti r10, 1, 618','load r11, '+n,'load r12, '+(start-3),'call3 r13, copy_'+(linked?'mirror':'sparrow')+'(), r10, r11, r12')
    result(data)
    check('ieq','g0, 0','signals')
    check('ieq','r13, '+(linked?-437:873),'facets')
    check('seq','r13, "'+(linked?'source':'destination')+'"','facets')
    check('feq','r13, '+(linked?-4.75:9.5),'facets')
    ;[n,1,n?start+n-1:-44,n?data.at(-1):-55,-437].forEach((v,i)=>{
      emit('attrgeti r8, '+(i+1)+', r13');check('ieq','r8, '+v,'live')
    })
    emit('attrgetf r8, 6, r13');check('feq','r8, -4.75','facets')
    emit('attrgets r8, 6, r13');check('seq','r8, "source"','facets')
    emit('attrgeti r8, 7, r13');check('ieq','r8, 618','facets')
  }
  for(const n of [0,7,256,263,264,271]){
    emit('load r10, 0x'+hex(source),'load r11, '+n,'load r12, 5','call3 r13, copy_base_only(), r10, r11, r12')
    result(source.subarray(5,5+n))
    emit('load r10, 0x'+hex(source),'load r11, '+n,'call2 r13, copy_direct_idx(), r10, r11')
    result(source.subarray(0,n))
  }
  emit('say "BYTECOPY_FACETS|PASS"','ret 0')
  for(const msg of ['bytes','signals','facets','live']){
    lines.push(msg+'_fail:');emit('say "BYTECOPY_FACETS|FAIL|'+msg+'"','ret 1')
  }
  lines.push('','bounds_response() .locals=0','    iadd g0, g0, 1','    ret','',kernel('copy_sparrow',false),kernel('copy_mirror',true),extra)
  let src=lines.join('\n')
  if(wide)for(const [name,code] of Object.entries(guards)){
    const label=name+'_loop:'
    assert.equal(src.split(label).length,2)
    src=src.replace(label,code+label)
  }
  return src
}
function shape(dis,frames,mode){
  for(const name of ['copy_sparrow','copy_base_only','copy_direct_idx','copy_mirror']){
    const match=new RegExp('^'+name+'\\(\\)[ \\t]+\\.locals=(\\d+)[^\\n]*\\n([\\s\\S]*?)(?=^\\w+\\(\\)|\\*{5}|(?![\\s\\S]))','m').exec(dis)
    assert(match,name)
    const n=+match[1],body=match[2]
    if(mode==='noopt')frames[name]=n
    assert(n<=frames[name],name+' frame growth')
    const regs=[...body.replace(/\/\*.*?\*\/|\*.*$/gm,'').matchAll(/\br(\d+)\b/g)].map(m=>+m[1])
    assert(regs.length&&Math.max(...regs)<n,name+' frame overflow')
    const ops=body.split('\n').map(l=>l.split('*')[0].replace(/^[^:]*:/,'').trim().split(/\s/)[0].toLowerCase())
    for(const op of ['bgetu8','bsetu8','bctp'])assert(ops.includes(op),name+' missing '+op)
    if(mode==='wide_target'&&name!=='copy_mirror'){
      assert(['igt brt','bgt'].some(tail=>{
        let i=0
        return ('bresize bne blt blen bgetu8 bsetu8 inc bgeti64 bseti64 '+tail+' bgetu8 bsetu8 bctp').split(' ')
          .every(op=>(i=ops.indexOf(op,i)+1)>0)
      }),'missing guarded loop '+name)
    }else assert(!ops.some(op=>op==='bgeti64'||op==='bseti64'),'unsafe widening '+name)
  }
}
function main(rxas,rxdas,vm,backend,forge,...flags){
  const exe=process.platform==='win32'?'.exe':''
  forge ||= path.join(path.dirname(vm),'rxforge'+exe)
  const work=fs.mkdtempSync(path.join(os.tmpdir(),'rxvm-cow-'))
  const env={...process.env,CREXX_RXVM_JIT_BACKEND:backend}
  const cache=path.join(work,'cache')
  fs.mkdirSync(cache)
  function run(tool,args,options={},expected){
    const r=spawnSync(tool,args,{encoding:'utf8',env:{...env,...options},maxBuffer:32<<20})
    if(r.error)throw r.error
    assert.equal(r.status,0,tool+' '+r.stderr)
    assert.doesNotMatch(r.stdout+r.stderr,/AddressSanitizer|LeakSanitizer/)
    const out=r.stdout.replaceAll('\r\n','\n')
    if(expected!==undefined)assert.equal(out,expected)
    const stats=r.stderr.split('\n').find(v=>/^(?:\[rxvm_jit_auto\]|RXVM_JIT_AUTO_STATS) /.test(v))||''
    return {out,stats:Object.fromEntries(stats.trim().split(/\s+/).slice(1).map(v=>v.split('=')))}
  }
  try{
    const frames={}
    for(const [name,src,opts] of [['cow',cow,[]],['noopt',fixture(false,false),['-n']],['opt',fixture(false,false),[]],
      ['opt_foreign',fixture(true,false),[]],['wide_target',fixture(false,true),['-n']]]){
      const stem=path.join(work,name)
      fs.writeFileSync(stem+'.rxas',src)
      run(rxas,[...opts,'-o',stem,stem+'.rxas'])
      if(name!=='cow')shape(run(rxdas,[stem+'.rxbin']).out,frames,name)
      const expected=name==='cow'?'COW_BINARY_OK\nCOW_STRING_ATTR_STEM_OK\n':'BYTECOPY_FACETS|PASS\n'
      run(vm,['--no-jit','--no-autoload',stem],{},expected)
      if(name==='opt_foreign'||name==='noopt')continue
      const auto={CREXX_RXVM_JIT_AUTO_STATS:'1'}
      const jit=run(vm,['--jit','--no-autoload',stem],{...auto,CREXX_RXVM_JIT_HOT_THRESHOLD:'1',CREXX_RXVM_JIT_CACHE:cache},expected)
      const binary=stem+'-forged'+exe
      run(forge,[...flags.filter(f=>f==='--no-stdlib'),'-o',binary,stem+'.rxbin'],auto)
      const aot=run(binary,[],auto,expected)
      if(name==='cow'){
        assert(+jit.stats.root_calls>0&&+jit.stats.procs>=1,'no JIT entry')
        assert(+aot.stats.root_calls>0&&+aot.stats.aot_procs>=1&&+aot.stats.batches===0,'no AOT entry')
      }
    }
  }finally{fs.rmSync(work,{recursive:true})}
  console.log('RXVM_COPY_COW_AND_BYTECOPY_PASS|vm='+path.basename(vm))
}
if(require.main===module)main(...process.argv.slice(2))
module.exports={fixture,shape}

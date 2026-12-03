/* cREXX License (MIT). Independent bounded differential oracle.
 * Processes are launched by the existing ADDRESS argv API, without a shell.
 * Sources are immutable; each invocation receives a fresh private work directory. */
options levelb
import rxfnsb

main: procedure = .int expose root native cache work vm library stage capabilities
  arg argv = .string[]
  if argv[0] < 4 then return usage()
  root = argv[1]; native = argv[2]; cache = argv[3]; work = argv[4]
  vm = native || '/bin/rxbvm'; library = cache || '/imports/library.rxbin'
  stage = cache || '/opt_stage-linked.rxbin'
  result = .int
  calibrate = 0; checkpath = ''; onlycase = ''; capabilities = 'all'
  i = 5
  do while i <= argv[0]
    select argv[i]
      when '--bootstrap' then return bootstrapstub()
      when '--calibrate' then calibrate = 1
      when '--check' then do
        i = i + 1; if i > argv[0] then return usage(); checkpath = argv[i]
      end
      when '--pass' then do
        i = i + 1; if i > argv[0] then return usage(); capabilities = argv[i]
        if capabilities \== 'all' & capabilities \== 'values' & capabilities \== 'control' & capabilities \== 'layout' & capabilities \== 'dead' & capabilities \== 'copies' & capabilities \== 'assign' then return usage()
      end
      when '--case' then do
        i = i + 1; if i > argv[0] then return usage(); onlycase = argv[i]
      end
      when '--bootstrap-tools' then return bootstrapstub()
      when '--profile-build' then return bootstrapstub()
      when '--help' then return usage()
      otherwise return usage()
    end
    i = i + 1
  end
  if checkpath \== '' then return checkrxas(checkpath,'requested')
  if calibrate then do
    result = onecase('operand','rxas',root || '/tools/opt_verify/fixtures/operand.rxas','41' || '0a'x,0,1)
    if result == 3 then do
      say 'CALIBRATION B PASS: optimized operand fault detected; production inputs unchanged'
      return 0
    end
    say 'CALIBRATION B FAIL: seeded operand fault was not detected by structural invariant'
    return 1
  end
  manifest = root || '/tools/opt_verify/fixtures/suite.tsv'
  count = 0; row = .string; fields = .string[]; name = .string; expected = .string
  do while lines(manifest) > 0
    row = linein(manifest)
    if row == '' | left(row,1) == '#' then iterate
    fields = splitfields(row)
    if fields[0] <> 5 then return fail('manifest','fields',row)
    name = fields[1]
    if onlycase \== '' & onlycase \== name then iterate
    expected = fields[4]
    if left(expected,1) == '@' then expected = readbinary(root || '/' || substr(expected,2)) as .string
    else expected = replace_newlines(expected)
    result = onecase(name,fields[2],root || '/' || fields[3],expected,fields[5] as .int,0)
    if result <> 0 then do; call closefile manifest; return result; end
    count = count + 1
  end
  call closefile manifest
  if count == 0 then return fail('manifest','selection','no cases selected')
  say 'DIFF PASS cases=' || count || ' route=rxc(no-opt/opt),rich(none/' || capabilities || '),rxas(-n/default),rxvm'
  return 0

onecase: procedure = .int expose root native cache work vm library stage capabilities
  arg name = .string, kind = .string, source = .string, expected = .string, expectedrc = .int, inject = .int
  before = work || '/' || name || '-noopt'; after = work || '/' || name || '-opt'
  input = .string; dest = .string; command = .string[]; out = .string; err = .string
  status = .int; beforeout = .string; beforeerr = .string; beforerc = .int
  do arm = 1 to 2
    dest = before; if arm = 2 then dest = after
    input = source
    if kind == 'rexx' then do
      call arraydrop command
      command[1] = native || '/bin/rxc'; command[2] = '--no-exe-import'
      command[3] = '-i'; command[4] = cache || '/imports'
      if arm = 1 then command[command[0]+1] = '-n'
      command[command[0]+1] = '-o'; command[command[0]+1] = dest || '-source'
      command[command[0]+1] = source
      status = child(command,out,err)
      if status <> 0 then return fail(name,'compile',out || err)
      input = dest || '-source.rxas'
    end
    call arraydrop command
    command[1] = vm; command[2] = '--no-autoload'; command[3] = '--provider-path'; command[4] = native || '/bin/providers'
    command[5] = stage; command[6] = '-a'; command[7] = input
    command[8] = dest || '.rxas'; command[9] = 'none'; if arm = 2 then command[9] = capabilities
    status = child(command,out,err)
    if status <> 0 then return fail(name,'pass-exit',out || err)
    if arm = 2 then do
      ordinaryreport = out; ordinaryerror = err
      if \accountingreport(ordinaryreport,capabilities) then return fail(name,'instrumentation-accounting','ordinary stage omitted or malformed public status/work/byte report')
      command[5] = cache || '/opt_stage-meter-linked.rxbin'; command[8] = dest || '-meter.rxas'
      status = child(command,out,err)
      if status <> 0 then return fail(name,'instrumented-pass-exit',out || err)
      if out \== ordinaryreport | err \== ordinaryerror then return fail(name,'instrumentation-accounting',out || err)
      ordinarybytes = .binary; meteredbytes = .binary
      if checkedbinarypair(dest || '.rxas',dest || '-meter.rxas',name,'instrumentation-output',ordinarybytes,meteredbytes) <> 0 then return 1
      if capabilities == 'all' & name == 'identities' then do
        if pos('imult ',lower(ordinarybytes as .string)) > 0 then return fail(name,'independent-quality','multiply-by-one remains despite full optimization')
      end
    end
    if arm = 2 & inject then do
      /* Mutation is solely in this fresh output. The ordinary checker must reject it. */
      if corruptoperand(dest || '.rxas') <> 0 then return fail(name,'calibration','no integer conversion to corrupt')
      status = checkrxas(dest || '.rxas',name || '.seeded','LL_TARGET_REGISTER')
      if status <> 3 then return fail(name,'calibration','invalid optimized register escaped validation')
      faultpath = dest || '.rxas'
      address crexx 'rm :faultpath' output out error err
      if rc <> 0 then return fail(name,'calibration-cleanup',err)
      return 3
    end
    call arraydrop command
    command[1] = native || '/bin/rxas'
    if arm = 1 then command[command[0]+1] = '-n'
    command[command[0]+1] = '-o'; command[command[0]+1] = dest
    command[command[0]+1] = dest || '.rxas'
    status = child(command,out,err)
    if status <> 0 then return fail(name,'assemble',out || err)
    call arraydrop command
    command[1] = native || '/bin/rxlink'; command[2] = '-o'; command[3] = dest || '-linked'
    command[4] = dest || '.rxbin'; command[5] = library
    status = child(command,out,err)
    if status <> 0 then return fail(name,'link',out || err)
    call arraydrop command
    command[1] = vm; command[2] = '--no-autoload'; command[3] = '--provider-path'; command[4] = native || '/bin/providers'
    command[5] = dest || '-linked.rxbin'
    status = child(command,out,err)
    if name == 'trace' & err == '' then return fail(name,'stderr/trace','TRACE fixture emitted no stderr; empty traces cannot qualify divergence checks')
    if arm = 1 then do
      beforeout = out; beforeerr = err; beforerc = status
      if status <> expectedrc then return fail(name,'expected-return-code',status as .string)
      if out \== expected then return fail(name,'independent-stdout',out)
    end
    else do
      if status <> beforerc then return fail(name,'return-code',status as .string)
      if out \== beforeout then return fail(name,'stdout',out)
      if err \== beforeerr then return fail(name,'stderr/trace',err)
    end
  end
  say 'DIFF PASS case=' || name || ' stdout=identical rc=' || beforerc || ' stderr/trace=identical'
  return 0

checkrxas: procedure = .int expose native vm stage work
  arg path = .string, name = .string, expecteddiagnostic = ''
  command = .string[]; out = .string; err = .string
  command[1] = vm; command[2] = '--no-autoload'; command[3] = '--provider-path'; command[4] = native || '/bin/providers'
  command[5] = stage; command[6] = '-a'; command[7] = path
  command[8] = work || '/unused.rxas'; command[9] = 'check'
  status = child(command,out,err)
  if status <> 0 then do
    if expecteddiagnostic \== '' & pos(expecteddiagnostic,out || err) > 0 then do
      say 'DIFF FAIL case=' || name || ' invariant=register-bounds diagnostic=' || expecteddiagnostic
      return 3
    end
    return fail(name,'typed-register/label/IR-defuse',out || err)
  end
  return 0

corruptoperand: procedure = .int
  arg path = .string
  rows = .string[]; changed = 0; line = .string; trimmed = .string; position = .int
  do while lines(path) > 0
    line = linein(path); trimmed = strip(line)
    if changed = 0 & left(trimmed,5) == 'itos ' then do
      line = '  itos r999999'; changed = 1
    end
    rows[rows[0]+1] = line
  end
  call closefile path
  if changed = 0 then return 1
  call erasefile path
  do i = 1 to rows[0]
    if lineout(path,rows[i]) <> 0 then return 1
  end
  call closefile path
  return 0

/* Future convergence is deliberately non-executable in these three small
 * diagnostic tools. No runner, preparation, generation or comparison is wired. */
bootstrapstub: procedure = .int
  say 'DIFF UNKNOWN: bootstrap is future work and is not executed by this lightweight tool'
  return 2

/* Presence and positive byte length are part of the output contract. A skipped
 * READBINARY NOTREADY must never turn two missing files into equal empty data. */
checkedbinarypair: procedure = .int
  arg first = .string, second = .string, name = .string, invariant = .string, expose leftbytes = .binary, expose rightbytes = .binary
  do
    captured = .string; errors = .string
    address crexx 'exists :first :second' output captured error errors
    if rc <> 0 then return fail(name,invariant || '.missing',first || ' / ' || second || ' ' || errors)
    leftbytes = readbinary(first); rightbytes = readbinary(second)
    if <blen>(leftbytes) == 0 | <blen>(rightbytes) == 0 then return fail(name,invariant || '.empty',first || ' / ' || second)
    same = .int
    assembler bineq same,leftbytes,rightbytes
    if same == 0 then return fail(name,invariant,'output bytes differ: ' || first || ' / ' || second)
    return 0
  on signal notready as problem
    return fail(name,invariant || '.read',problem.message())
  end
  return 1

/* The ordinary record is independently recognized before comparing the
 * metered record; two absent/partial reports are not accounting equivalence. */
accountingreport: procedure = .int
  arg text = .string, mode = .string
  record = changestr('0a'x,changestr('0d'x,text,' '),' ')
  if words(record) <> 8 then return 0
  if word(record,1) \== 'STRUCTURE' | word(record,2) \== 'PASS' | word(record,3) \== 'input' | word(record,4) \== 'output' then return 0
  if word(record,5) \== 'mode=' || mode then return 0
  state = word(record,6)
  if state \== 'status=changed' & state \== 'status=keep' then return 0
  workfield = word(record,7); bytefield = word(record,8)
  if left(workfield,5) \== 'work=' | left(bytefield,6) \== 'bytes=' then return 0
  workfield = substr(workfield,6); bytefield = substr(bytefield,7)
  if workfield == '' | bytefield == '' then return 0
  return verify(workfield,'0123456789') == 0 & verify(bytefield,'0123456789') == 0

child: procedure = .int
  arg expose command = .string[], expose out = .string, expose err = .string
  out = ''; err = ''
  address crexx 'run :command[]' output out error err
  return rc

splitfields: procedure = .string[]
  arg line = .string
  fields = .string[]; first = 1; at = .int
  do forever
    at = pos('|',line,first)
    if at = 0 then do; fields[fields[0]+1] = substr(line,first); leave; end
    fields[fields[0]+1] = substr(line,first,at-first); first = at + 1
  end
  return fields

replace_newlines: procedure = .string
  arg value = .string
  return changestr('\n',value,'0a'x)

fail: procedure = .int
  arg name = .string, invariant = .string, detail = .string
  say 'DIFF FAIL case=' || name || ' invariant=' || invariant
  if detail \== '' then say detail
  return 1

usage: procedure = .int
  say 'diff_oracle [--case NAME] [--pass GROUP] | --check FILE | --calibrate | --bootstrap'
  say '  --bootstrap is a non-executable future stub; no self-build work is performed.'
  say '  Default: named bounded regression/edge panel, not the entire repository CTest suite.'
  return 2

/* cREXX License (MIT). Checked diagnostic boundary; never mutates a producer. */
options levelb
import rxfnsb
import llir
import llirgraph
import lltarget
import lltargetcleanup
import llrxasinput
import llrxasoutput

main: procedure = .int
  arg argv = .string[]
  if argv[0] <> 3 then do
    say 'Usage: opt_stage input.rxas output.rxas none|all|GROUP|check'
    return 2
  end
  mode = argv[3]
  if mode \== 'none' & mode \== 'all' & mode \== 'check' & mode \== 'values' & mode \== 'control' & mode \== 'layout' & mode \== 'dead' & mode \== 'copies' & mode \== 'assign' then return 2
  reader = .llrxasinput..reader()
  source = readbinary(argv[1])
  parsed = reader.parse(source,basename(argv[1]),'opt_verify:input')
  if parsed.status() <> 0 then return failure('typed-input',parsed.diagnostic())
  original = parsed.result()
  if checkmodel(original,'input') <> 0 then return 1
  if mode == 'check' then do; say 'STRUCTURE PASS ' || argv[1]; return 0; end
  candidate = .lltarget..module; chargedwork = 0; chargedbytes = 0; disposition = 'keep'
  if mode \== 'none' then do
    selected = .string[]
    do p = 1 to original.procedures()
      body = original.procedure(p); selected[selected[0]+1] = body.name()
    end
    changed = lltargetcleanup..cleanup(reference original,selected,1000000000000,1073741824,1000000,,0,'current',mode)
    if changed.status() \== 'changed' & changed.status() \== 'keep' then return failure('cleanup',changed.message())
    candidate = changed.result(); chargedwork = changed.usedwork(); chargedbytes = changed.usedbytes(); disposition = changed.status()
  end
  else candidate = original
  if checkmodel(candidate,'output') <> 0 then return 1
  rendered = llrxasoutput..render(reference candidate)
  if rendered.error() \== '' then return failure('render',rendered.error())
  text = rendered.output().text()
  /* Validate the actual serialization in this same invocation. This retains
   * the post-render boundary without spawning separate check-only VMs. */
  serializedreader = .llrxasinput..reader()
  serialized = serializedreader.parse(text as .binary,basename(argv[1]),'opt_verify:serialized')
  if serialized.status() <> 0 then return failure('serialized-input',serialized.diagnostic())
  serializedmodel = serialized.result()
  if checkmodel(serializedmodel,'serialized-output') <> 0 then return 1
  /* Fresh destination belongs to the caller; writing never changes the input. */
  if writebinary(argv[2],text as .binary) <> rendered.output().bytes() then return failure('output','cannot write destination')
  say 'STRUCTURE PASS input output mode=' || mode || ' status=' || disposition || ' work=' || chargedwork || ' bytes=' || chargedbytes
  return 0

/** Recompute typed IR operand counts from canonical arena rows and compare the
 * independent graph index. Target validation owns RXAS bank/range/signature and
 * label binding; this is not a proof of arbitrary runtime initialization. */
checkmodel: procedure = .int
  arg expose model = .lltarget..module, phase = .string
  if model.valid() = 0 then return failure(phase || '.target',model.error())
  irref = model.ir(); graph = dereference irref
  if graph.error() \== '' then return failure(phase || '.ir',graph.error())
  index = .llirgraph..index(irref)
  if index.status() \== 'ok' then return failure(phase || '.index',index.message())
  storage = dereference graph.storage()
  counts = .int[]; seen = .int[]
  values = storage.count(4); operations = storage.count(3)
  do v = 1 to values; counts[v] = 0; end
  do op = 1 to operations; seen[op] = 0; end
  op = .int; v = .int; next = .int; visits = 0; definition = .int
  do b = 1 to storage.count(2)
    op = storage.get(2,b,2)
    do while op > 0
      if op > operations then return failure(phase || '.ir','operation outside arena')
      if seen[op] then return failure(phase || '.ir','duplicate/cyclic operation chain')
      seen[op] = 1; visits = visits + 1
      do j = 1 to storage.get(3,op,5)
        v = storage.operand(op,j)
        if v < 1 | v > values then return failure(phase || '.defuse','operand value outside arena')
        counts[v] = counts[v] + 1
        if index.uses(v) < counts[v] then return failure(phase || '.defuse','missing use')
        if index.use(v,counts[v]) <> op then return failure(phase || '.defuse','use points at wrong operation')
      end
      next = storage.get(3,op,3); op = next
    end
  end
  if visits <> operations then return failure(phase || '.ir','unreachable arena operation')
  do v = 1 to values
    if counts[v] <> index.uses(v) then return failure(phase || '.defuse','use count mismatch')
    definition = storage.get(4,v,1)
    if definition < 1 | definition > operations then return failure(phase || '.defuse','definition outside arena')
    if index.definition(v) <> definition then return failure(phase || '.defuse','definition mismatch')
  end
  return 0

failure: procedure = .int
  arg invariant = .string, detail = .string
  say 'STRUCTURE FAIL invariant=' || invariant || ' detail=' || detail
  return 1

basename: procedure = .string
  arg path = .string
  do i = length(path) to 1 by -1
    if substr(path,i,1) = '/' | substr(path,i,1) = '\\' then return substr(path,i + 1)
  end
  return path

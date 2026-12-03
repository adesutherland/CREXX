/* cREXX License (MIT). Independent bounded RXAS scalar/opaque SMT oracle. */
options levelb
import rxfnsb

/* This is an admitted-fragment oracle, not an RXAS validator or VALUE proof.
 * See SMT.md for entry conditions and the conservative opaque-suffix contract.
 * No optimizer implementation or captured optimized output supplies the oracle. */
main: procedure = .int expose smt inputs input_seen opaque_ids opaque_count solver_output solver_used
  arg argv = .string[]
  smt = .string[]; inputs = .string[]; input_seen = .stem()
  opaque_ids = .stem(); opaque_count = 0
  beforefile = ''; afterfile = ''; live = ''; selected = 'auto'; smtfile = ''; seen = .stem()
  i = 1; j = .int
  do while i <= argv[0]
    option = argv[i]
    if option == '--help' | option == '-h' then do
      say 'rxas_smt --before before.rxas --after after.rxas [--live-out r0,r1] [--solver z3|cvc5] [--smt2 FILE]'
      say 'Integer-component fragments, forward branches, and conservative opaque suffixes; see tools/opt_verify/SMT.md.'
      return 0
    end
    if option \== '--before' & option \== '--after' & option \== '--live-out' & option \== '--solver' & option \== '--smt2' then return unknown('unknown option: ' || option)
    if seen.get(option) \== '' then return unknown('repeated option: ' || option)
    call seen.set(option,'1')
    if i == argv[0] then return unknown('missing value: ' || option)
    i = i + 1; value = argv[i]
    select option
      when '--before' then beforefile = value
      when '--after' then afterfile = value
      when '--live-out' then live = value
      when '--solver' then selected = value
      when '--smt2' then smtfile = value
      otherwise nop
    end
    i = i + 1
  end
  if beforefile == '' | afterfile == '' then return unknown('--before and --after are required')
  if seen.get('--smt2') \== '' & smtfile == '' then return unknown('empty --smt2 path')
  if smtfile \== '' & (smtfile == beforefile | smtfile == afterfile) then return unknown('--smt2 must not replace an input')
  if selected \== 'auto' & selected \== 'z3' & selected \== 'cvc5' then return unknown('--solver must be z3 or cvc5')
  if seen.get('--live-out') \== '' & live == '' then return unknown('empty --live-out')
  do
    call emit '; RXAS admitted fragment: integer components; no entry alias/reference/native-owner state.'
    call emit '; Opaque suffixes use complete semantic State and shared congruent transitions.'
    call emit '(set-logic QF_UFBV)'
    call emit '(set-option :produce-models true)'
    call emit '(declare-sort State 0)'
    call emit '(declare-fun initial_state () State)'
    call emit '(declare-fun store_component_int (State (_ BitVec 64) (_ BitVec 64)) State)'
    call emit '(declare-fun store_set_int (State (_ BitVec 64) (_ BitVec 64)) State)'
    call emit '(declare-fun read_int (State (_ BitVec 64)) (_ BitVec 64))'
    before = .fragment('before'); after = .fragment('after')
    if \before.load(beforefile) then return unknown('before: ' || before.reason())
    if \after.load(afterfile) then return unknown('after: ' || after.reason())
    if \before.evaluate() then return unknown('before: ' || before.reason())
    if \after.evaluate() then return unknown('after: ' || after.reason())
    outs = .string[]
    if live == '' then do j = 1 to inputs[0]
      outs[j] = inputs[j]
    end
    else do
      outs = arguments(live); outset = .stem()
      if outs[0] == 0 then return unknown('empty --live-out')
      do j = 1 to outs[0]
        name = localreg(outs[j])
        if name == '' then return unknown('invalid --live-out register: ' || outs[j])
        if outset.get(name) \== '' then return unknown('duplicate --live-out register: ' || name)
        call outset.set(name,'1'); outs[j] = name
        call input(name)
      end
    end
    if outs[0] == 0 then return unknown('no observed registers; specify --live-out')
    differences = .string[]; hazards = .string[]
    hazards[1] = before.hazard(); hazards[2] = after.hazard()
    do j = 1 to outs[0]
      differences[j] = '(distinct ' || before.value(outs[j]) || ' ' || after.value(outs[j]) || ')'
    end
    differences[differences[0] + 1] = '(distinct ' || before.returning() || ' ' || after.returning() || ')'
    differences[differences[0] + 1] = '(distinct ' || before.fallthrough() || ' ' || after.fallthrough() || ')'
    hasopaque = before.opaque() | after.opaque()
    if hasopaque then differences[differences[0] + 1] = '(distinct ' || before.state() || ' ' || after.state() || ')'
    safety = '(or ' || arrayjoin(hazards,' ') || ')'
    difference = '(or ' || arrayjoin(differences,' ') || ')'
    if smtfile \== '' then do
      if \savequeries(smtfile,safety,difference) then return unknown('cannot publish --smt2 output')
    end
    do j = 1 to smt[0]; say smt[j]; end
    say '; Safety query: satisfiable means possible failure/undefined behavior, not a value counterexample.'
    say '(push 1)'; say '(assert ' || safety || ')'; say '(check-sat)'; say '(pop 1)'
    status = solve(safety,selected,0)
    if status \== 'unsat' then return unknown('safety not established (' || status || '); possible arithmetic signal or undefined/host-dependent shift')
    say '; Equivalence query: scalar live-outs; opaque fragments additionally compare complete semantic State.'
    say '(assert ' || difference || ')'; say '(check-sat)'
    status = solve(difference,solver_used,0)
    if status == 'unsat' then do
      say '; PROVED EQUIVALENT (admitted fragment; integer live-outs and conservative opaque State)'
      return 0
    end
    if status \== 'sat' then return unknown('solver did not decide equivalence: ' || status)
    say '(get-model)'
    status = solve(difference,solver_used,2)
    if status \== 'sat' | \validmodel() then return unknown('solver model missing or malformed: ' || status)
    modelnotes = .string[]
    do j = 2 to solver_output[0]; modelnotes[modelnotes[0] + 1] = solver_output[j]; end
    do j = 1 to modelnotes[0]; say '; diagnostic model ' || modelnotes[j]; end
    if hasopaque then return unknown('abstract opaque-state difference; no concrete machine counterexample is claimed')
    status = solve(difference,solver_used,1)
    if status \== 'sat' then return unknown('counterexample model unavailable: ' || status)
    concrete = modelvalues()
    if concrete[0] \== inputs[0] then return unknown('solver returned an incomplete or nonconcrete input model')
    say '(get-value (' || inputlist() || '))'
    say '; COUNTEREXAMPLE'
    do j = 1 to concrete[0]; say '; ' || concrete[j]; end
    return 1
  on signal failure,error,division_by_zero,overflow_underflow,conversion_error,invalid_arguments,out_of_range,unicode_error,reference_invalid,object_not_initialized,rxbin_corruption,unknown_instruction,function_not_found,not_implemented,invalid_signal_code,notready,channel_error,task_failure,classic_syntax,classic_condition,other as caught
    return unknown('oracle failure: ' || caught.name() || ': ' || caught.message())
  end
  return 2

emit: procedure = .void expose smt
  arg line = .string
  smt[smt[0] + 1] = line
  return
unknown: procedure = .int
  arg reason = .string
  say '; UNKNOWN: ' || reason
  return 2

/* Symbols use validated decimal register spellings, never source text quoting. */
input: procedure = .string expose inputs input_seen
  arg name = .string
  if input_seen.get(name) == '' then do
    if inputs[0] >= 2048 then call raise 'FAILURE','SMT input-register limit',''
    inputs[inputs[0] + 1] = name
    call input_seen.set(name,'1')
    call emit '(declare-fun input_' || name || ' () (_ BitVec 64))'
  end
  return 'input_' || name
inputlist: procedure = .string expose inputs
  names = .string[]
  do i = 1 to inputs[0]; names[i] = 'input_' || inputs[i]; end
  return arrayjoin(names,' ')

/* External process argv dispatch is the current ADDRESS object protocol.
 * No shell text, temporary files, or Python runtime is involved. */
solve: procedure = .string expose smt solver_output solver_used
  arg predicate = .string, selected = .string, model = .int
  request_lines = .string[]
  do i = 1 to smt[0]; request_lines[i] = smt[i]; end
  request_lines[request_lines[0] + 1] = '(assert ' || predicate || ')'
  request_lines[request_lines[0] + 1] = '(check-sat)'
  if model == 1 then request_lines[request_lines[0] + 1] = '(get-value (' || inputlist() || '))'
  if model == 2 then request_lines[request_lines[0] + 1] = '(get-model)'
  request_lines[request_lines[0] + 1] = '(exit)'
  candidates = .string[]
  if selected == 'auto' then do; candidates[1] = 'z3'; candidates[2] = 'cvc5'; end
  else candidates[1] = selected
  do attempt = 1 to candidates[0]
    launch = .string[]; solver_output = .string[]; errors = .string[]
    call arraydrop solver_output
    call arraydrop errors
    launch[1] = candidates[attempt]
    if candidates[attempt] == 'z3' then do
      launch[2] = '-in'; launch[3] = '-smt2'; launch[4] = '-T:10'
    end
    else do
      launch[2] = '--lang=smt2'; launch[3] = '--produce-models'; launch[4] = '--tlimit=10000'
    end
    address crexx 'run :launch[]' input request_lines output solver_output error errors
    if rc == 0 & errors[0] == 0 & solver_output[0] > 0 then do
      status = strip(solver_output[1])
      if status == 'sat' | status == 'unsat' | status == 'unknown' then do
        if \model & solver_output[0] \== 1 then return 'invalid solver output'
        solver_used = candidates[attempt]
        return status
      end
    end
  end
  return 'solver missing, failed, timed out, or emitted diagnostics'

/* A model response must be one complete parenthesized term after SAT.
 * Concrete register values are separately requested/validated below. */
validmodel: procedure = .int expose solver_output
  if solver_output[0] < 2 then return 0
  chunks = .string[]
  do i = 2 to solver_output[0]; chunks[chunks[0] + 1] = solver_output[i]; end
  text = strip(arrayjoin(chunks,' '))
  if left(text,1) \== '(' | right(text,1) \== ')' | pos('(error',text) > 0 then return 0
  depth = 0
  do at = 1 to length(text)
    ch = substr(text,at,1)
    if ch == '(' then depth = depth + 1
    if ch == ')' then depth = depth - 1
    if depth < 0 then return 0
    if depth == 0 & at < length(text) then return 0
  end
  return depth == 0

/* Require one concrete fixed-width value for every input before reporting SAT.
 * Accept the standard hexadecimal, binary, and (_ bvN 64) value spellings. */
modelvalues: procedure = .string[] expose inputs solver_output
  chunks = .string[]; i = .int; value = .string
  do i = 2 to solver_output[0]; chunks[chunks[0] + 1] = solver_output[i]; end
  text = arrayjoin(chunks,' ')
  text = changestr('(',text,' '); text = changestr(')',text,' ')
  text = changestr('09'x,text,' '); text = changestr('0a'x,text,' ')
  values = .stem(); seen = .stem(); result = .string[]; at = 1
  do while at <= words(text)
    name = word(text,at); at = at + 1
    if left(name,6) \== 'input_' then return result
    reg = substr(name,7)
    if localreg(reg) \== reg | seen.get(reg) \== '' then return result
    value = word(text,at); at = at + 1
    if left(value,2) == '#x' then do
      if length(value) \== 18 | \hasdigits(substr(value,3),'0123456789abcdefABCDEF') then return result
    end
    else if left(value,2) == '#b' then do
      if length(value) \== 66 | \hasdigits(substr(value,3),'01') then return result
    end
    else if value == '_' then do
      decimal = word(text,at); width = word(text,at + 1); at = at + 2
      if left(decimal,2) \== 'bv' | width \== '64' then return result
      number = substr(decimal,3)
      if \decimalok(number,'18446744073709551615') then return result
      value = '(_ ' || decimal || ' 64)'
    end
    else return result
    call values.set(reg,value); call seen.set(reg,'1')
  end
  if seen.size() \== inputs[0] then return result
  do i = 1 to inputs[0]
    value = values.get(inputs[i])
    if value == '' then return result
    result[i] = inputs[i] || ' = ' || value
  end
  return result

/* These parsers bound text before any machine-integer conversion. */
hasdigits: procedure = .int
  arg text = .string, alphabet = .string
  if text == '' then return 0
  do i = 1 to length(text)
    if pos(substr(text,i,1),alphabet) == 0 then return 0
  end
  return 1
decimalok: procedure = .int
  arg text = .string, maximum = .string
  if \hasdigits(text,'0123456789') then return 0
  if length(text) < length(maximum) then return 1
  if length(text) > length(maximum) then return 0
  do i = 1 to length(text)
    a = pos(substr(text,i,1),'0123456789'); b = pos(substr(maximum,i,1),'0123456789')
    if a < b then return 1
    if a > b then return 0
  end
  return 1
localreg: procedure = .string
  arg text = .string
  text = strip(text)
  if left(text,1) \== 'r' then return ''
  number = substr(text,2)
  if \decimalok(number,'9223372036854775807') then return ''
  do while length(number) > 1 & left(number,1) == '0'; number = substr(number,2); end
  return 'r' || number
literal: procedure = .string
  arg text = .string
  negative = left(text,1) == '-'
  number = text
  if negative then number = substr(number,2)
  maximum = '9223372036854775807'
  if negative then maximum = '9223372036854775808'
  if \decimalok(number,maximum) then return ''
  do while length(number) > 1 & left(number,1) == '0'; number = substr(number,2); end
  value = '(_ bv' || number || ' 64)'
  if negative then value = '(bvneg ' || value || ')'
  return value
identifier: procedure = .int
  arg text = .string
  if text == '' then return 0
  if pos(left(text,1),'abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ_') == 0 then return 0
  if right(text,1) == '.' | pos('..',text) > 0 then return 0
  return hasdigits(text,'abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ_0123456789.')
arguments: procedure = .string[]
  arg text = .string
  result = .string[]
  if strip(text) == '' then return result
  start = 1
  do at = 1 to length(text) + 1
    if at > length(text) | substr(text,at,1) == ',' then do
      result[result[0] + 1] = strip(substr(text,start,at - start))
      start = at + 1
    end
  end
  return result

/* One forward topological sweep. Each assignment is guarded with its reach
 * predicate and merges old/new SSA values with ite. Sparse incoming edge lists
 * avoid copying a register map at diamonds or scanning Register x Instruction. */
fragment: class
  _tag = .string; _reason = .string; _comment = .int; _bytes = .int
  _ops = .string[]; _args = .string[]; _lines = .int[]
  _labels = .stem; _values = .stem
  _edgehead = .int[]; _edgenext = .int[]; _edgeexpr = .string[]
  _hazards = .string[]; _returns = .string[]; _returning = .string; _fallthrough = .string
  _state = .string; _suffix = .int
  _line = .int; _guard = .string; _serial = .int
  *: factory
    arg tag = .string
    _tag = tag; _reason = ''; _comment = 0; _bytes = 0
    _labels = .stem(); _values = .stem(); _state = 'initial_state'; _suffix = 0; _serial = 0
    return
  reason: method = .string
    return _reason
  opaque: method = .int
    return _suffix
  state: method = .string
    return _state
  returning: method = .string
    return _returning
  fallthrough: method = .string
    return _fallthrough
  fail: method = .int
    arg reason = .string
    _reason = 'line ' || _line || ': ' || reason
    return 0
  load: method = .int
    arg path = .string
    count = 0
    do forever
      available = lines(path)
      if available < 0 then do; call closefile(path); return fail('cannot read input'); end
      if available == 0 then leave
      _line = _line + 1; text = linein(path); _bytes = _bytes + length(text)
      if length(text) > 4096 | _bytes > 1048576 | _line > 8192 then do
        call closefile(path); return fail('source resource limit')
      end
      text = clean(text)
      if _reason \== '' then do; call closefile(path); return 0; end
      if text == '' then iterate
      if right(text,1) == ':' then do
        label = lower(strip(left(text,length(text) - 1)))
        if \identifier(label) then do; call closefile(path); return fail('unsupported label spelling'); end
        if _labels.get(label) \== '' then do; call closefile(path); return fail('duplicate label'); end
        call _labels.set(label,(count + 1) as .string)
        iterate
      end
      count = count + 1
      if count > 4096 then do; call closefile(path); return fail('instruction resource limit'); end
      opcode = word(text,1)
      _ops[count] = lower(opcode); _args[count] = strip(substr(text,length(opcode) + 1))
      _lines[count] = _line; _edgehead[count] = 0
    end
    call closefile(path)
    if _comment then return fail('unterminated block comment')
    if count == 0 then return fail('empty fragment')
    _edgehead[count + 1] = 0
    return 1
  clean: method = .string
    arg text = .string
    result = ''; quote = ''; at = 1
    do while at <= length(text)
      ch = substr(text,at,1); pair = substr(text,at,2)
      if _comment then do
        if pair == '*/' then do; _comment = _comment - 1; at = at + 2; end
        else if pair == '/*' then do; _comment = _comment + 1; at = at + 2; end
        else at = at + 1
        iterate
      end
      if quote \== '' then do
        assembler append result,ch
        if ch == '\' & at < length(text) then do
          at = at + 1; ch = substr(text,at,1); assembler append result,ch
        end
        else if ch == quote then quote = ''
        at = at + 1; iterate
      end
      if pair == '/*' then do; _comment = 1; ch = ' '; assembler append result,ch; at = at + 2; iterate; end
      if ch == '*' then leave
      if ch == '"' | ch == "'" then quote = ch
      if ch == '09'x then ch = ' '
      assembler append result,ch
      at = at + 1
    end
    if quote \== '' then do; call fail('unterminated quoted text'); return ''; end
    return strip(result)
  edge: method = .void
    arg destination = .int, expression = .string
    edge = _edgeexpr[0] + 1
    _edgeexpr[edge] = expression; _edgenext[edge] = _edgehead[destination]; _edgehead[destination] = edge
    return
  reach: method = .string
    arg row = .int
    parts = .string[]; edge = _edgehead[row]
    do while edge > 0
      parts[parts[0] + 1] = _edgeexpr[edge]; edge = _edgenext[edge]
    end
    if parts[0] == 0 then return 'false'
    if parts[0] == 1 then return parts[1]
    return '(or ' || arrayjoin(parts,' ') || ')'
  read: method = .string
    arg name = .string
    value = _values.get(name)
    if value == '' then do; value = input(name); call _values.set(name,value); end
    return value
  value: method = .string
    arg name = .string
    if _suffix then return '(read_int ' || _state || ' (_ bv' || substr(name,2) || ' 64))'
    return read(name)
  operand: method = .string
    arg text = .string
    name = localreg(text)
    if name \== '' then return read(name)
    return literal(text)
  put: method = .void
    arg name = .string, expression = .string, store = .string
    old = read(name); _serial = _serial + 1
    value = 'v_' || _tag || '_' || _serial
    call emit '(define-fun ' || value || ' () (_ BitVec 64) (ite ' || _guard || ' ' || expression || ' ' || old || '))'
    call _values.set(name,value)
    state = 's_' || _tag || '_' || _serial
    call emit '(define-fun ' || state || ' () State (ite ' || _guard || ' (' || store || ' ' || _state || ' (_ bv' || substr(name,2) || ' 64) ' || expression || ') ' || _state || '))'
    _state = state
    return
  danger: method = .void
    arg expression = .string
    name = 'h_' || _tag || '_' || (_hazards[0] + 1)
    call emit '(define-fun ' || name || ' () Bool (and ' || _guard || ' ' || expression || '))'
    _hazards[_hazards[0] + 1] = name
    return
  hazard: method = .string
    if _hazards[0] == 0 then return 'false'
    return '(or ' || arrayjoin(_hazards,' ') || ')'
  target: method = .int
    arg label = .string, row = .int
    destination = _labels.get(lower(label))
    if destination == '' then do; call fail('unknown branch label: ' || label); return 0; end
    number = destination as .int
    if number <= row then do; call fail('backward/cyclic branch is unsupported'); return 0; end
    return number
  evaluate: method = .int
    zero = '(_ bv0 64)'; one = '(_ bv1 64)'; minint = '#x8000000000000000'; minusone = '#xffffffffffffffff'
    call edge(1,'true')
    do row = 1 to _ops[0]
      _line = _lines[row]; op = _ops[row]; args = arguments(_args[row]); n = args[0]
      _guard = 'p_' || _tag || '_' || row
      call emit '(define-fun ' || _guard || ' () Bool ' || reach(row) || ')'
      if op == 'nop' | op == 'ret' then do
        if n \== 0 then return fail(op || ' operands are unsupported')
        if op == 'nop' then call edge(row + 1,_guard)
        else _returns[_returns[0] + 1] = _guard
        iterate
      end
      if isopaque(op) then do
        if \transport(op,args) then return 0
        call edge(row + 1,'(and ' || _guard || ' ' || 'continue_' || _tag || '_' || row || ')')
        iterate
      end
      if _suffix then return fail('scalar/control instructions after an opaque operation are unsupported')
      if op == 'br' | op == 'brt' | op == 'brf' | op == 'igtbr' | op == 'iltbr' then do
        needed = 1
        if op == 'brt' | op == 'brf' then needed = 2
        if op == 'igtbr' | op == 'iltbr' then needed = 3
        if n \== needed then return fail('wrong branch arity')
        destination = target(args[1],row)
        if destination == 0 then return 0
        if op == 'br' then do; call edge(destination,_guard); iterate; end
        a = localreg(args[2])
        if a == '' then return fail('branch requires local integer register')
        condition = '(distinct ' || read(a) || ' ' || zero || ')'
        if op == 'brf' then condition = '(not ' || condition || ')'
        if needed == 3 then do
          b = localreg(args[3])
          if b == '' then return fail('fused branch requires register sources')
          cmp = 'bvsgt'; if op == 'iltbr' then cmp = 'bvslt'
          condition = '(' || cmp || ' ' || read(a) || ' ' || read(b) || ')'
        end
        choice = 'c_' || _tag || '_' || row
        call emit '(define-fun ' || choice || ' () Bool ' || condition || ')'
        call edge(destination,'(and ' || _guard || ' ' || choice || ')')
        call edge(row + 1,'(and ' || _guard || ' (not ' || choice || '))')
        iterate
      end
      if n == 0 then return fail('unsupported instruction: ' || op)
      dest = localreg(args[1])
      if dest == '' then return fail('destination must be a local register')
      expression = ''; hazard = ''; a = ''; b = ''; fn = ''
      select
        when op == 'load' then do
          if n \== 2 then return fail('load requires two operands')
          expression = literal(args[2])
          if expression == '' then return fail('only integer-literal LOAD is scalar; register LOAD aliases storage')
        end
        when op == 'icopy' then do
          if n \== 2 then return fail('icopy requires two registers')
          srcname = localreg(args[2])
          if srcname == '' then return fail('icopy requires a register source')
          expression = read(srcname)
        end
        when op == 'inc' | op == 'dec' | op == 'itob' | op == 'btoi' then do
          if n \== 1 then return fail('wrong in-place integer arity')
          a = read(dest)
          if op == 'inc' | op == 'dec' then do
            fn = 'bvadd'; boundary = '#x7fffffffffffffff'
            if op == 'dec' then do; fn = 'bvsub'; boundary = minint; end
            expression = '(' || fn || ' ' || a || ' ' || one || ')'
            hazard = '(= ' || a || ' ' || boundary || ')'
          end
          else expression = '(ite (= ' || a || ' ' || zero || ') ' || zero || ' ' || one || ')'
        end
        when op == 'inot' | op == 'not' then do
          if n \== 2 then return fail('wrong unary integer arity')
          a = operand(args[2])
          if a == '' then return fail('invalid unary source')
          if op == 'inot' then expression = '(bvnot ' || a || ')'
          else do
            if localreg(args[2]) == '' then return fail('logical NOT requires register source')
            expression = '(ite (= ' || a || ' ' || zero || ') ' || one || ' ' || zero || ')'
          end
        end
        when op == 'iadd' | op == 'isub' | op == 'imult' | op == 'idiv' | op == 'imod' | op == 'iand' | op == 'ior' | op == 'ixor' | op == 'ishl' | op == 'ishr' | op == 'ieq' | op == 'ine' | op == 'igt' | op == 'igte' | op == 'ilt' | op == 'ilte' | op == 'and' | op == 'or' then do
          if n \== 3 then return fail('binary integer instruction requires three operands')
          leftreg = localreg(args[2]); rightreg = localreg(args[3]); a = operand(args[2]); b = operand(args[3])
          if a == '' | b == '' then return fail('invalid integer source')
          if leftreg == '' & rightreg == '' then return fail('binary instruction has no register source')
          if leftreg == '' & (op == 'iadd' | op == 'imult' | op == 'iand' | op == 'ior' | op == 'ixor' | op == 'ishl' | op == 'ishr' | op == 'ieq' | op == 'ine') then return fail('unsupported literal-left operand form')
          select op
            when 'iadd' then fn = 'bvadd'
            when 'isub' then fn = 'bvsub'
            when 'imult' then fn = 'bvmul'
            when 'idiv' then fn = 'bvsdiv'
            when 'imod' then fn = 'bvsrem'
            when 'iand' then fn = 'bvand'
            when 'ior' then fn = 'bvor'
            when 'ixor' then fn = 'bvxor'
            when 'ishl' then fn = 'bvshl'
            when 'ishr' then fn = 'bvlshr'
            when 'ieq' then fn = '='
            when 'ine' then fn = 'distinct'
            when 'igt' then fn = 'bvsgt'
            when 'igte' then fn = 'bvsge'
            when 'ilt' then fn = 'bvslt'
            when 'ilte' then fn = 'bvsle'
            otherwise nop
          end
          if op == 'and' | op == 'or' then do
            if leftreg == '' | rightreg == '' then return fail('Boolean operation requires register sources')
            expression = '(ite (' || op || ' (distinct ' || a || ' ' || zero || ') (distinct ' || b || ' ' || zero || ')) ' || one || ' ' || zero || ')'
          end
          else do
            expression = '(' || fn || ' ' || a || ' ' || b || ')'
            if op == 'ieq' | op == 'ine' | op == 'igt' | op == 'igte' | op == 'ilt' | op == 'ilte' then expression = '(ite ' || expression || ' ' || one || ' ' || zero || ')'
          end
          if op == 'iadd' | op == 'isub' | op == 'imult' then hazard = '(distinct (' || fn || ' ((_ sign_extend 64) ' || a || ') ((_ sign_extend 64) ' || b || ')) ((_ sign_extend 64) ' || expression || '))'
          if op == 'idiv' | op == 'imod' then hazard = '(or (= ' || b || ' ' || zero || ') (and (= ' || a || ' ' || minint || ') (= ' || b || ' ' || minusone || ')))'
          if op == 'ishl' | op == 'ishr' then do
            hazard = '(or (bvuge ' || b || ' (_ bv64 64)) (bvslt ' || a || ' ' || zero || ')'
            if op == 'ishl' then hazard = hazard || ' (distinct (bvshl ((_ sign_extend 64) ' || a || ') ((_ zero_extend 64) ' || b || ')) ((_ sign_extend 64) ' || expression || '))'
            hazard = hazard || ')'
          end
        end
        otherwise return fail('unsupported instruction: ' || op)
      end
      if hazard \== '' then call danger(hazard)
      store = 'store_set_int'
      if op == 'icopy' | op == 'iadd' | op == 'isub' | op == 'imult' | op == 'inc' | op == 'dec' | op == 'itob' | op == 'btoi' then store = 'store_component_int'
      call put(dest,expression,store)
      call edge(row + 1,_guard)
    end
    returned = 'false'
    if _returns[0] > 0 then returned = '(or ' || arrayjoin(_returns,' ') || ')'
    _returning = 'exit_return_' || _tag; _fallthrough = 'exit_fallthrough_' || _tag
    call emit '(define-fun ' || _returning || ' () Bool ' || returned || ')'
    call emit '(define-fun ' || _fallthrough || ' () Bool ' || reach(_ops[0] + 1) || ')'
    return 1

  /* Full-state UFs deliberately retain failure/continuation and all hidden
   * payload, ownership, environment and callback state. No relation is invented
   * between different opaque opcodes or different pre-states. */
  transport: method = .int
    arg op = .string, args = .string[]
    n = args[0]; name = .string
    if op == 'call' then do
      if n < 1 | n > 2 then return fail('only uncounted CALL forms are admitted')
      targetindex = 1
      if n > 1 then do
        name = localreg(args[1]); if name == '' then return fail('CALL result must be a register')
        args[1] = name; targetindex = 2
      end
      target = lower(args[targetindex]); args[targetindex] = target
      if right(target,2) \== '()' then return fail('CALL requires an ambient named procedure()')
      if \identifier(left(target,length(target) - 2)) then return fail('unsupported CALL procedure spelling')
    end
    else do
      needed = 1
      if op == 'fcopy' | op == 'scopy' | op == 'bcopy' | op == 'dcopy' | op == 'copy' | op == 'acopy' then needed = 2
      if op == 'itof' | op == 'stoi' then do
        if n \== 1 & n \== 2 then return fail('unsupported conversion arity')
      end
      else if n \== needed then return fail('unsupported opaque operation arity')
      do i = 1 to n
        name = localreg(args[i]); if name == '' then return fail('opaque operation requires register operands')
        args[i] = name
      end
    end
    key = op || ' ' || arrayjoin(args,',')
    id = opaqueid(key)
    _suffix = 1; _serial = _serial + 1
    /* The current row is encoded in the already-created reach predicate. */
    rowtext = substr(_guard,length('p_' || _tag || '_') + 1)
    continuation = 'continue_' || _tag || '_' || rowtext
    call emit '(define-fun ' || continuation || ' () Bool (opaque_continues_' || id || ' ' || _state || '))'
    state = 's_' || _tag || '_' || _serial
    call emit '(define-fun ' || state || ' () State (ite ' || _guard || ' (opaque_next_' || id || ' ' || _state || ') ' || _state || '))'
    _state = state
    return 1

isopaque: procedure = .int
  arg op = .string
  return op == 'call' | op == 'itof' | op == 'itos' | op == 'stoi' | op == 'dtoi' | op == 'dtof' | op == 'dtos' | op == 'ftod' | op == 'fcopy' | op == 'scopy' | op == 'bcopy' | op == 'dcopy' | op == 'copy' | op == 'acopy'

opaqueid: procedure = .string expose opaque_ids opaque_count
  arg key = .string
  id = opaque_ids.get(key)
  if id == '' then do
    opaque_count = opaque_count + 1; id = opaque_count as .string; call opaque_ids.set(key,id)
    call emit '(declare-fun opaque_next_' || id || ' (State) State)'
    call emit '(declare-fun opaque_continues_' || id || ' (State) Bool)'
  end
  return id

/* Exclusive sibling creation avoids overwriting another run's scratch file.
 * Rename only after flush/error/close checks; failures remove our own file. */
savequeries: procedure = .int expose smt
  arg destination = .string, safety = .string, difference = .string
  handle = 0; mode = 'wx'; temporary = ''; status = 0; close_status = 0; i = .int; line = .string
  do attempt = 1 to 16
    temporary = destination || '.tmp.' || attempt
    assembler fopen handle,temporary,mode
    if handle <> 0 then leave
  end
  if handle == 0 then return 0
  do
    newline = '0a'x
    do i = 1 to smt[0]
      line = smt[i]
      assembler fwrite handle,line
      assembler fwrite handle,newline
    end
    tail = .string[]
    tail[1] = '(push 1)'; tail[2] = '(assert ' || safety || ')'
    tail[3] = '(check-sat)'; tail[4] = '(pop 1)'
    tail[5] = '(assert ' || difference || ')'; tail[6] = '(check-sat)'
    do i = 1 to tail[0]
      line = tail[i]
      assembler fwrite handle,line
      assembler fwrite handle,newline
    end
    assembler fflush status,handle
    if status == 0 then assembler ferror status,handle
    assembler fclose close_status,handle
    handle = 0
    if status <> 0 | close_status <> 0 then do; call removetemp(temporary); return 0; end
    captured = .string[]; errors = .string[]
    address crexx 'rename :temporary :destination' output captured error errors
    if rc <> 0 | errors[0] <> 0 then do; call removetemp(temporary); return 0; end
    return 1
  on signal failure,error,division_by_zero,overflow_underflow,conversion_error,invalid_arguments,out_of_range,unicode_error,reference_invalid,object_not_initialized,rxbin_corruption,unknown_instruction,function_not_found,not_implemented,invalid_signal_code,notready,channel_error,task_failure,classic_syntax,classic_condition,other
    if handle <> 0 then assembler fclose close_status,handle
    call removetemp(temporary)
  end
  return 0

/* erasefile() is a truncation BIF; CREXX rm owns filesystem unlink. */
removetemp: procedure = .int
  arg temporary = .string
  captured = .string[]; errors = .string[]
  address crexx 'rm :temporary' output captured error errors
  return rc == 0 & errors[0] == 0

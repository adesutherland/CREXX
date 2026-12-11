/* cREXX License (MIT). Independent bounded RXAS fragment equivalence oracle. */
options levelb
import rxfnsb

/* This is an admitted-fragment oracle, not an RXAS validator or VALUE proof.
 * See SMT.md for entry conditions and the conservative opaque-suffix contract.
 * No optimizer implementation or captured optimized output supplies the oracle. */
main: procedure = .int expose smt inputs input_seen opaque_ids opaque_count solver_output solver_used components depthmax witness_names
  arg argv = .string[]
  smt = .string[]; inputs = .string[]; input_seen = .stem()
  opaque_ids = .stem(); opaque_count = 0; components = 0; depthmax = 0; witness_names = .string[]
  beforefile = ''; afterfile = ''; live = ''; selected = 'auto'; smtfile = ''; seen = .stem()
  i = 1; j = .int
  do while i <= argv[0]
    option = argv[i]
    if option == '--help' | option == '-h' then do
      say 'rxas_smt --before before.rxas --after after.rxas [--live-out r0,r1.flags,r2.float,r3.string] [--solver z3|cvc5] [--smt2 FILE]'
      say 'Component projections, forward branches, terminal bounds checks and conservative opaque suffixes; see SMT.md.'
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
    call emit '; RXAS admitted fragment: component projections; initially unaliased owner-free base locals.'
    call emit '; Opaque suffixes use complete semantic State and shared congruent transitions.'
    call emit '(set-logic ALL)'
    call emit '(set-option :produce-models true)'
    call emit '(declare-sort State 0)'
    call emit '(declare-fun initial_state () State)'
    call emit '(declare-fun store_component_int (State (_ BitVec 64) (_ BitVec 64)) State)'
    call emit '(declare-fun store_set_int (State (_ BitVec 64) (_ BitVec 64)) State)'
    call emit '(declare-fun read_int (State (_ BitVec 64)) (_ BitVec 64))'
    before = .fragment('before'); after = .fragment('after')
    if \before.load(beforefile) then return unknown('before: ' || before.reason())
    if \after.load(afterfile) then return unknown('after: ' || after.reason())
    components = pos('.flags',live) > 0 | pos('.float',live) > 0 | pos('.string',live) > 0 | before.extended() | after.extended()
    if components then call componenttheory()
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
        name = projection(outs[j])
        if name == '' then return unknown('invalid --live-out register: ' || outs[j])
        if outset.get(name) \== '' then return unknown('duplicate --live-out register: ' || name)
        call outset.set(name,'1'); outs[j] = name
        call input(word(translate(name,' ','.'),1))
      end
    end
    if outs[0] == 0 then return unknown('no observed registers; specify --live-out')
    differences = .string[]; hazards = .string[]
    hazards[1] = before.hazard(); hazards[2] = after.hazard()
    do j = 1 to outs[0]
      unequal = '(distinct ' || before.value(outs[j]) || ' ' || after.value(outs[j]) || ')'
      differences[j] = '(and (or ' || before.returning() || ' ' || before.fallthrough() || ') ' || unequal || ')'
    end
    if components then do
      differences[differences[0]+1] = '(distinct ' || before.terminal() || ' ' || after.terminal() || ')'
      do j = 1 to inputs[0]
        bindingdiff = '(distinct ' || before.binding(inputs[j]) || ' ' || after.binding(inputs[j]) || ')'
        differences[differences[0]+1] = '(and (or ' || before.returning() || ' ' || before.fallthrough() || ') ' || bindingdiff || ')'
      end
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
    if status \== 'unsat' then return unknown('safety not established (' || status || '); possible operation hazard or unsupported borrow lifetime')
    say '; Equivalence query: projected live-outs, bindings and exits; opaque fragments also compare complete State.'
    say '(assert ' || difference || ')'; say '(check-sat)'
    status = solve(difference,solver_used,0)
    if status == 'unsat' then do
      say '; PROVED EQUIVALENT (admitted fragment, selected live-outs and exits)'
      return 0
    end
    if status \== 'sat' then return unknown('solver did not decide equivalence: ' || status)
    if components & \hasopaque then do
      /* Abstract flag transfers may differ spuriously. Confirm SAT in a
       * realizable UTF-8 input family using exact VM transfers. */
      start = smt[0]+1
      do j = 1 to inputs[0]
        call entrywitness(inputs[j],'(select entry_heap ' || regnum(inputs[j]) || ')',1)
      end
      do j = start to smt[0]; say smt[j]; end
      difference = '(and concrete ' || difference || ')'
      status = solve(difference,solver_used,0)
      if status \== 'sat' then return unknown('abstract difference without a concrete component witness')
      say '(assert concrete)'; say '(check-sat)'
    end
    say '(get-model)'
    status = solve(difference,solver_used,2)
    if status \== 'sat' | \validmodel() then return unknown('solver model missing or malformed: ' || status)
    modelnotes = .string[]
    do j = 2 to solver_output[0]; modelnotes[modelnotes[0] + 1] = solver_output[j]; end
    do j = 1 to modelnotes[0]; say '; diagnostic model ' || modelnotes[j]; end
    if hasopaque then return unknown('abstract opaque-state difference; no concrete machine counterexample is claimed')
    status = solve(difference,solver_used,1)
    if status \== 'sat' then return unknown('counterexample model unavailable: ' || status)
    if components then do
      if \validwitness() then return unknown('incomplete or malformed component witness')
      say '(get-value (' || inputlist() || '))'
      say '; COUNTEREXAMPLE'
      do j = 2 to solver_output[0]; say '; ' || solver_output[j]; end
      return 1
    end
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
input: procedure = .string expose inputs input_seen components witness_names
  arg name = .string
  if input_seen.get(name) == '' then do
    if inputs[0] >= 2048 then call raise 'FAILURE','SMT input-register limit',''
    inputs[inputs[0] + 1] = name
    call input_seen.set(name,'1')
    if \components then call emit '(declare-fun input_' || name || ' () (_ BitVec 64))'
  end
  return 'input_' || name
inputlist: procedure = .string expose inputs components witness_names
  if components then return arrayjoin(witness_names,' ')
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
  if left(text,1) \== '(' | right(text,1) \== ')' | left(text,6) == '(error' then return 0
  depth = 0; quoted = 0; bars = 0
  do line = 2 to solver_output[0]
    row = solver_output[line]
    do at = 1 to length(row)
      ch = substr(row,at,1)
      if quoted then do
        if ch == '"' then do
          if substr(row,at+1,1) == '"' then at = at+1
          else quoted = 0
        end
        iterate
      end
      if bars then do; if ch == '|' then bars = 0; iterate; end
      if ch == ';' then leave
      if ch == '"' then quoted = 1
      else if ch == '|' then bars = 1
      else if ch == '(' then depth = depth+1
      else if ch == ')' then do
        depth = depth-1
        if depth < 0 then return 0
        if depth == 0 & (line < solver_output[0] | strip(substr(row,at+1)) \== '') then return 0
      end
    end
  end
  return depth == 0 & \quoted & \bars

/* Validate every requested model field, including its sort and width. The
 * witness entry string family contains no whitespace or escaped text. */
validwitness: procedure = .int expose solver_output witness_names
  if \validmodel() then return 0
  expected = .stem(); tokens = .string[]; j = .int; k = .int
  do j = 1 to witness_names[0]; call expected.set(witness_names[j],'1'); end
  do j = 2 to solver_output[0]
    row = changestr('(',solver_output[j],' ( '); row = changestr(')',row,' ) ')
    do k = 1 to words(row); tokens[tokens[0]+1] = word(row,k); end
  end
  if tokens[1] \== '(' then return 0
  at = 2; count = 0
  do while at < tokens[0]
    if tokens[at] \== '(' then return 0
    name = tokens[at+1]; token = tokens[at+2]; at = at+3
    if expected.get(name) \== '1' then return 0
    call expected.set(name,'0'); count = count+1
    if right(name,3) == '_vs' then do
      if token \== '""' & token \== '"a"' & token \== '"ab"' then return 0
    end
    else do
      width = 64; hexsize = 18; maximum = '18446744073709551615'
      if right(name,3) == '_vf' then do; width = 32; hexsize = 10; maximum = '4294967295'; end
      select left(token,2)
        when '#x' then do
          if length(token) \== hexsize | \hasdigits(substr(token,3),'0123456789abcdefABCDEF') then return 0
        end
        when '#b' then do
          if length(token) \== 2+width | \hasdigits(substr(token,3),'01') then return 0
        end
        otherwise do
          if token \== '(' | tokens[at] \== '_' | left(tokens[at+1],2) \== 'bv' then return 0
          if \decimalok(substr(tokens[at+1],3),maximum) | tokens[at+2] \== width as .string | tokens[at+3] \== ')' then return 0
          at = at+4
        end
      end
    end
    if tokens[at] \== ')' then return 0
    at = at+1
  end
  return at == tokens[0] & tokens[at] == ')' & count == witness_names[0]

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
  start = 1; quoted = 0
  do at = 1 to length(text) + 1
    ch = substr(text,at,1)
    if quoted & ch == '\' then do; at = at+1; iterate; end
    if ch == '"' then quoted = \quoted
    if at > length(text) | (ch == ',' & \quoted) then do
      result[result[0] + 1] = strip(substr(text,start,at - start))
      start = at + 1
    end
  end
  return result

/* The unqualified register projects its integer, preserving old clients. */
projection: procedure = .string
  arg token = .string
  at = pos('.',token)
  if at == 0 then return localreg(token)
  name = localreg(left(token,at-1)); field = substr(token,at+1)
  if name == '' then return ''
  if field == 'int' then return name
  if field == 'flags' | field == 'float' | field == 'string' then return name || '.' || field
  return ''
modern: procedure = .int expose components
  return components
fieldname: procedure = .string
  arg field = .string
  select field
    when 'int' then return 'vi'
    when 'flags' then return 'vf'
    when 'float' then return 'vd'
    otherwise return 'vs'
  end
  return ''
regnum: procedure = .string
  arg reg = .string
  return '(_ bv' || substr(reg,2) || ' 64)'
componentop: procedure = .int
  arg op = .string
  return op == 'link' | op == 'unlink' | op == 'attrlink' | op == 'attrgeti' | op == 'attrgetf' | op == 'attrgets' | op == 'getattrs' | op == 'copy' | op == 'null' | op == 'setflags' | op == 'brflags' | op == 'fcopy' | op == 'scopy' | op == 'concat' | op == 'sconcat' | op == 'strlen'

/* A location is a bounded path into base locals. Attributes are immutable
 * subtrees of a VALUE; a write reconstructs ancestors and a deep COPY shares
 * mathematical content, never a mutable destination child. */
componenttheory: procedure = .void
  call emit '(define-sort B64 () (_ BitVec 64))'
  call emit '(define-sort B32 () (_ BitVec 32))'
  call emit '(declare-sort Tree 0)'
  call emit '(declare-datatype Val ((val (vi B64) (vf B32) (vd B64) (vs String) (count_of B64) (tree Tree))))'
  call emit '(declare-const empty_tree Tree)'
  call emit '(declare-fun entries (Tree) (Array B64 Val))'
  call emit '(declare-fun tree_for ((Array B64 Val)) Tree)'
  call emit '(define-fun children ((v Val)) (Array B64 Val) (entries (tree v)))'
  call emit '(declare-datatype Loc ((root (register B64)) (child (parent Loc) (index B64))))'
  call emit '(define-sort Heap () (Array B64 Val))'
  call emit '(declare-const entry_heap Heap)'
  call emit '(declare-const concrete Bool)'
  call emit '(define-fun changed_flags ((v Val) (f B32)) Val (val (vi v) f (vd v) (vs v) (count_of v) (tree v)))'
  call emit '(define-fun with_int ((v Val) (i B64) (f B32)) Val (val i f (vd v) (vs v) (count_of v) (tree v)))'
  call emit '(define-fun with_float ((v Val) (d B64) (f B32)) Val (val (vi v) f d (vs v) (count_of v) (tree v)))'
  call emit '(define-fun with_string ((v Val) (s String) (f B32)) Val (val (vi v) f (vd v) s (count_of v) (tree v)))'
  call emit '(define-fun with_child ((v Val) (k B64) (x Val)) Val (val (vi v) (vf v) (vd v) (vs v) (count_of v) (tree_for (store (children v) k x))))'
  call emit '(define-fun null_value () Val (val #x0000000000000000 #x00003c00 #x0000000000000000 "" #x0000000000000000 empty_tree))'
  call emit '(define-fun cell0 ((h Heap) (p Loc)) Val (select h (register p)))'
  call emit '(define-fun write0 ((h Heap) (p Loc) (v Val)) Heap (store h (register p) v))'
  call emit '(define-fun stored0 ((h Heap) (p Loc) (v Val)) Bool true)'
  call emit '(define-fun within0 ((p Loc) (q Loc)) Bool (= p q))'
  call emit '(define-fun band ((old B32) (new B32) (mask B32)) B32 (ite (= (bvand new mask) #x00000000) (bvand old mask) (bvand new mask)))'
  call emit '(define-fun set_flags ((old B32) (new B32)) B32 (ite (= (bvand new #x7fffff00) #x00000000) (bvand old #x0000fcff) (bvor (bvand old #x000000ff) (band old new #x00000300) (band old new #x0000fc00) (band old new #x00ff0000) (band old new #x7f000000))))'
  call emit '(define-fun replace_bits ((old B32) (new B32) (mask B32)) B32 (bvor (bvand old (bvnot mask)) (bvand new mask)))'
  call emit '(declare-fun op_flags (Int Val Val Val) B32)'
  call emit '(define-fun ascii ((s String)) Bool (str.in_re s (re.* (re.range "\u{0}" "\u{7f}"))))'
  call emit '(define-fun cached ((s String) (old B32)) B32 (bvor (bvand old #xfffffffc) (ite (ascii s) #x00003c03 #x00000003)))'
  call emit '(define-fun readable_input ((v Val)) Bool (and ((_ is val) v) (or (= (vs v) "") (= (vs v) "a") (= (vs v) "ab")) (= (bvand (vf v) #x8000fcff) #x00003c03)))'
  call emit '(declare-fun read_float (State B64) B64)'
  call emit '(declare-fun read_flags (State B64) B32)'
  call emit '(declare-fun read_string (State B64) String)'
  return
locationdepth: procedure = .void expose depthmax
  arg level = .int
  do while depthmax < level
    prev = depthmax; depthmax = depthmax+1; n = depthmax
    call emit '(define-fun cell' || n || ' ((h Heap) (p Loc)) Val (ite ((_ is root) p) (cell0 h p) (select (children (cell' || prev || ' h (parent p))) (index p))))'
    call emit '(define-fun write' || n || ' ((h Heap) (p Loc) (v Val)) Heap (ite ((_ is root) p) (write0 h p v) (write' || prev || ' h (parent p) (with_child (cell' || prev || ' h (parent p)) (index p) v))))'
    /* Instantiate read-over-write only for the child arrays this update
     * actually constructs. No universal axiom or recursive value sort. */
    call emit '(define-fun stored' || n || ' ((h Heap) (p Loc) (v Val)) Bool (or ((_ is root) p) (let ((pv (cell' || prev || ' h (parent p)))) (let ((nv (with_child pv (index p) v))) (and (= (children nv) (store (children pv) (index p) v)) (stored' || prev || ' h (parent p) nv))))))'
    call emit '(define-fun within' || n || ' ((p Loc) (q Loc)) Bool (or (= p q) (and ((_ is child) p) (within' || prev || ' (parent p) q))))'
  end
  return
entrywitness: procedure = .void expose witness_names
  arg name = .string, raw = .string, isroot = .int
  v = 'entry_' || name
  call emit '(define-fun ' || v || ' () Val ' || raw || ')'
  parts = 'vi vf vd vs count_of'; sorts = 'B64 B32 B64 String B64'
  do j = 1 to 5
    label = name || '_' || word(parts,j)
    if j == 1 & isroot then label = 'input_' || name
    witness_names[witness_names[0]+1] = label
    call emit '(define-fun ' || label || ' () ' || word(sorts,j) || ' (' || word(parts,j) || ' ' || v || '))'
  end
  if isroot then do
    call emit '(assert (=> concrete (and (readable_input ' || v || ') (bvule (count_of ' || v || ') (_ bv2 64)))))'
    do i = 1 to 2
      call entrywitness(name || '_child' || i,'(select (children ' || v || ') (_ bv' || i || ' 64))',0)
    end
  end
  else call emit '(assert (=> concrete (and (readable_input ' || v || ') (= (count_of ' || v || ') (_ bv0 64)))))'
  return

/* RXAS uses double-quoted strings. Encode each code point numerically to
 * prevent input text or solver escaping from altering the SMT program. */
stringliteral: procedure = .string
  arg text = .string
  if length(text) < 2 | left(text,1) \== '"' | right(text,1) \== '"' then return ''
  result = '"'
  do i = 2 to length(text)-1
    ch = substr(text,i,1)
    if ch == '"' | ch == '\' then return ''
    cp = c2d(ch)
    if cp < 0 | cp > 196607 | (cp >= 55296 & cp <= 57343) then return ''
    result = result || '\u{' || d2x(cp) || '}'
  end
  return result || '"'
floatliteral: procedure = .string
  arg text = .string
  /* Native RXAS floating tokens require a decimal point or an exponent.
   * Keep the supported literal form small; never coerce an arbitrary token. */
  number = text
  if left(number,1) == '-' | left(number,1) == '+' then number = substr(number,2)
  point = pos('.',number)
  if point == 0 then return ''
  digits = left(number,point-1) || substr(number,point+1)
  if \hasdigits(digits,'0123456789') | length(digits) > 32 then return ''
  bits = .binary; call binresize bits,8
  <at..f64>(0) bits = text as .float
  hex = bin2x(bits); big = ''
  do i = 15 to 1 by -2; big = big || substr(hex,i,2); end
  return '#x' || big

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
  _heap = .string; _bindings = .stem; _depths = .stem; _borrowed = .string[]
  _terminal = .string[]; _extended = .int
  _line = .int; _guard = .string; _serial = .int
  *: factory
    arg tag = .string
    _tag = tag; _reason = ''; _comment = 0; _bytes = 0
    _labels = .stem(); _values = .stem(); _state = 'initial_state'; _suffix = 0; _serial = 0
    _heap = 'entry_heap'; _bindings = .stem(); _depths = .stem()
    return
  extended: method = .int
    return _extended
  terminal: method = .string
    if _terminal[0] == 0 then return 'false'
    return '(or ' || arrayjoin(_terminal,' ') || ')'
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
      if componentop(_ops[count]) then _extended = 1
      if _ops[count] == 'load' then do
        parts = arguments(_args[count])
        if parts[0] == 2 then do
          if literal(parts[2]) == '' & localreg(parts[2]) == '' then _extended = 1
        end
      end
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
    if modern() then return '(vi ' || cellvalue(name) || ')'
    value = _values.get(name)
    if value == '' then do; value = input(name); call _values.set(name,value); end
    return value
  value: method = .string
    arg name = .string
    if modern() then do
      parts = translate(name,' ','.'); reg = word(parts,1); field = word(parts,2)
      if field == '' then field = 'int'
      if _suffix then return '(read_' || field || ' ' || _state || ' ' || regnum(reg) || ')'
      return '(' || fieldname(field) || ' ' || cellvalue(reg) || ')'
    end
    if _suffix then return '(read_int ' || _state || ' (_ bv' || substr(name,2) || ' 64))'
    return read(name)
  operand: method = .string
    arg text = .string
    name = localreg(text)
    if name \== '' then return read(name)
    return literal(text)
  put: method = .void
    arg name = .string, expression = .string, store = .string
    if modern() then do
      /* REG_RETURN_INT uses set_int, which preserves flags in the admitted
       * owner-free domain. Use the same setter transfer for literal loads,
       * integer comparisons and bitwise setters; direct component writers
       * leave flags alone. The witness uses the precise VM behaviour. */
      current = cellvalue(name)
      flags = '(vf ' || current || ')'
      if store == 'store_set_int' then flags = componentflags(8,current,'(with_int null_value ' || expression || ' #x00003c00)','null_value','#x000000ff',flags)
      call writecell(name,'(with_int ' || current || ' ' || expression || ' ' || flags || ')')
      return
    end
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
      if isopaque(op) & (_suffix | \modern() | \componentop(op)) then do
        if \transport(op,args) then return 0
        call edge(row + 1,'(and ' || _guard || ' ' || 'continue_' || _tag || '_' || row || ')')
        iterate
      end
      if _suffix then return fail('scalar/control instructions after an opaque operation are unsupported')
      if modern() & (componentop(op) | op == 'load') then do
        if op == 'load' & n == 2 then do
          if literal(args[2]) \== '' then nop
          else do
            if \componentstep(op,args,row) then return 0
            iterate
          end
        end
        else do
          if \componentstep(op,args,row) then return 0
          iterate
        end
      end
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
      if op == 'sigbr' | op == 'sigcatch' then return fail('unsupported local signal handler: ' || op)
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
      if modern() then call trackstate(op,args)
      call put(dest,expression,store)
      call edge(row + 1,_guard)
    end
    returned = 'false'
    if _returns[0] > 0 then returned = '(or ' || arrayjoin(_returns,' ') || ')'
    _returning = 'exit_return_' || _tag; _fallthrough = 'exit_fallthrough_' || _tag
    call emit '(define-fun ' || _returning || ' () Bool ' || returned || ')'
    call emit '(define-fun ' || _fallthrough || ' () Bool ' || reach(_ops[0] + 1) || ')'
    return 1

  binding: method = .string
    arg reg = .string
    loc = _bindings.get(reg)
    if loc == '' then return '(root ' || regnum(reg) || ')'
    return loc
  depth: method = .int
    arg reg = .string
    d = _depths.get(reg)
    if d == '' then return 0
    return d as .int
  cellvalue: method = .string
    arg reg = .string
    call input(reg)
    return '(cell' || depth(reg) || ' ' || _heap || ' ' || binding(reg) || ')'
  writecell: method = .void
    arg reg = .string, v = .string
    call input(reg)
    _serial = _serial+1; out = 'heap_' || _tag || '_' || _serial
    call emit '(define-fun ' || out || ' () Heap (ite ' || _guard || ' (write' || depth(reg) || ' ' || _heap || ' ' || binding(reg) || ' ' || v || ') ' || _heap || '))'
    if depth(reg) > 0 then call emit '(assert (=> ' || _guard || ' (stored' || depth(reg) || ' ' || _heap || ' ' || binding(reg) || ' ' || v || ')))'
    _heap = out
    return
  bind: method = .int
    arg reg = .string, loc = .string, newdepth = .int
    call input(reg)
    /* Structured literal paths, with separate alternatives at CFG joins.
     * Refuse excessive nesting rather than truncate an address. */
    if newdepth > 8 then return fail('attribute binding nesting exceeds eight')
    d = max(depth(reg),newdepth)
    call locationdepth(d)
    _serial = _serial+1; out = 'loc_' || _tag || '_' || _serial
    call emit '(define-fun ' || out || ' () Loc (ite ' || _guard || ' ' || loc || ' ' || binding(reg) || '))'
    if depth(reg) == 0 & d > 0 then _borrowed[_borrowed[0]+1] = reg
    call _bindings.set(reg,out); call _depths.set(reg,d as .string)
    return 1
  checkoverwrite: method = .void
    arg dest = .string, source = .string
    p = binding(dest); enabled = 'true'
    if source \== '' then do
      q = binding(source); enabled = '(distinct ' || p || ' ' || q || ')'
      if depth(source) > 0 | depth(dest) > 0 then call danger('(and ' || enabled || ' (or (within' || depth(source) || ' ' || q || ' ' || p || ') (within' || depth(dest) || ' ' || p || ' ' || q || ')))')
    end
    do j = 1 to _borrowed[0]
      reg = _borrowed[j]; loc = binding(reg)
      call danger('(and ' || enabled || ' (distinct ' || loc || ' ' || p || ') (within' || depth(reg) || ' ' || loc || ' ' || p || '))')
    end
    return
  trackstate: method = .void
    arg op = .string, args = .string[]
    /* Preserve the different full-state effects of a component prefix if
     * an opaque suffix might inspect other VALUE components or bindings. */
    id = opaqueid(op || ' ' || arrayjoin(args,','))
    _serial = _serial+1; out = 'trace_' || _tag || '_' || _serial
    call emit '(define-fun ' || out || ' () State (ite ' || _guard || ' (opaque_next_' || id || ' ' || _state || ') ' || _state || '))'
    _state = out
    return
  terminalbounds: method = .void
    arg object = .string, idx = .string
    _serial = _serial+1; check = 'bounds_' || _tag || '_' || _serial
    call emit '(define-fun ' || check || ' () Bool (and (bvsgt ' || idx || ' (_ bv0 64)) (bvule ' || idx || ' (count_of ' || object || '))))'
    _terminal[_terminal[0]+1] = '(and ' || _guard || ' (not ' || check || '))'
    _guard = '(and ' || _guard || ' ' || check || ')'
    return

  /* Use a catalogue/owner-bounded transfer in the universal check. The
   * concrete query substitutes the known UTF-8 operation on owner-free cells.
   * Each UF receives actual VALUE operands including old flags. */
  componentflags: method = .string
    arg code = .int, old = .string, a = .string, b = .string, mask = .string, exact = .string
    f = '(vf ' || old || ')'
    abstract = '(replace_bits ' || f || ' (op_flags ' || code || ' ' || old || ' ' || a || ' ' || b || ') ' || mask || ')'
    return '(ite concrete ' || exact || ' ' || abstract || ')'
  textsource: method = .string
    arg text = .string
    reg = localreg(text)
    if reg \== '' then return cellvalue(reg)
    quoted = stringliteral(text)
    if quoted == '' then return ''
    return '(with_string null_value ' || quoted || ' (cached ' || quoted || ' #x00000000))'

  componentstep: method = .int
    arg op = .string, args = .string[], row = .int
    mask = .string; lit = .string; obj = .string; idx = .string
    n = args[0]
    if op == 'brflags' then do
      if n \== 3 then return fail('brflags requires a label, local and mask')
      where = target(args[1],row); reg = localreg(args[2]); mask = literal(args[3])
      if where == 0 then return 0
      if reg == '' | mask == '' then return fail('brflags requires local and literal mask')
      test = '(distinct (bvand (vf ' || cellvalue(reg) || ') #x7fffffff ((_ extract 31 0) ' || mask || ')) #x00000000)'
      call edge(where,'(and ' || _guard || ' ' || test || ')')
      call edge(row+1,'(and ' || _guard || ' (not ' || test || '))')
      return 1
    end
    if n == 0 then return fail('component instruction requires a destination')
    dest = localreg(args[1])
    if dest == '' then return fail('component destination requires a local')
    old = cellvalue(dest); flags = '(vf ' || old || ')'
    a = ''; b = ''; src = ''; expr = ''; nextval = ''; exact = ''
    if n >= 2 then src = localreg(args[2])
    if src \== '' then a = cellvalue(src)
    select
      when op == 'setflags' then do
        if n \== 2 then return fail('setflags requires a local and literal mask')
        mask = literal(args[2]); if mask == '' then return fail('setflags requires a literal mask')
        nextval = '(changed_flags ' || old || ' (set_flags ' || flags || ' ((_ extract 31 0) ' || mask || ')))'
      end
      when op == 'link' then do
        if n \== 2 | src == '' then return fail('link requires two locals')
        if \bind(dest,binding(src),depth(src)) then return 0
      end
      when op == 'unlink' then do
        if n \== 1 then return fail('unlink requires one local')
        if \bind(dest,'(root ' || regnum(dest) || ')',0) then return 0
      end
      when op == 'null' then do
        if n \== 1 then return fail('null requires one local')
        call checkoverwrite(dest,''); nextval = 'null_value'
      end
      when op == 'copy' then do
        if n \== 2 | src == '' then return fail('copy requires two locals')
        call checkoverwrite(dest,src); nextval = a
      end
      when op == 'load' then do
        if n \== 2 | src \== '' then return fail('register LOAD aliases storage and is unsupported')
        quoted = stringliteral(args[2])
        if quoted \== '' then do
          lit = textsource(args[2]); exact = '(cached ' || quoted || ' (bvand ' || flags || ' #xffffc3ff))'
          flags = componentflags(1,old,lit,'null_value','#x00003cff',exact)
          nextval = '(with_string ' || old || ' ' || quoted || ' ' || flags || ')'
        end
        else do
          bits = floatliteral(args[2]); if bits == '' then return fail('unsupported LOAD literal')
          lit = '(with_float null_value ' || bits || ' #x00003c00)'
          flags = componentflags(2,old,lit,'null_value','#x000000ff',flags)
          nextval = '(with_float ' || old || ' ' || bits || ' ' || flags || ')'
        end
      end
      when op == 'attrlink' | op == 'attrgeti' | op == 'attrgetf' | op == 'attrgets' then do
        if n \== 3 then return fail('attribute read requires three operands')
        if op == 'attrlink' then do; obj = src; idx = operand(args[3]); end
        else do; obj = localreg(args[3]); idx = operand(args[2]); end
        if obj == '' | idx == '' then return fail('invalid attribute index or object')
        object = cellvalue(obj); call terminalbounds(object,idx)
        if op == 'attrlink' then do
          if \bind(dest,'(child ' || binding(obj) || ' ' || idx || ')',depth(obj)+1) then return 0
        end
        else do
          a = '(select (children ' || object || ') ' || idx || ')'
          if op == 'attrgeti' then nextval = '(with_int ' || old || ' (vi ' || a || ') ' || flags || ')'
          else if op == 'attrgetf' then nextval = '(with_float ' || old || ' (vd ' || a || ') ' || flags || ')'
          else nextval = stringcopy(old,a)
        end
      end
      when op == 'getattrs' then do
        if n \== 2 | src == '' then return fail('getattrs requires two locals')
        nextval = '(with_int ' || old || ' (count_of ' || a || ') ' || flags || ')'
      end
      when op == 'fcopy' | op == 'scopy' then do
        if n \== 2 | src == '' then return fail('typed copy requires two locals')
        if op == 'fcopy' then nextval = '(with_float ' || old || ' (vd ' || a || ') ' || flags || ')'
        else nextval = stringcopy(old,a)
      end
      when op == 'strlen' then do
        if n \== 2 | src == '' then return fail('strlen requires two locals')
        s = '(vs ' || a || ')'; sf = '(vf ' || a || ')'
        needed = '(and (distinct ' || s || ' "") (distinct (bvand ' || sf || ' #x00000003) #x00000003))'
        updated = componentflags(3,a,'null_value','null_value','#x00003cff','(cached ' || s || ' ' || sf || ')')
        call writecell(src,'(changed_flags ' || a || ' (ite ' || needed || ' ' || updated || ' ' || sf || '))')
        old = cellvalue(dest); flags = '(vf ' || old || ')'
        flags = componentflags(4,old,a,'null_value','#x000000ff',flags)
        nextval = '(with_int ' || old || ' ((_ int2bv 64) (str.len ' || s || ')) ' || flags || ')'
      end
      when op == 'concat' | op == 'sconcat' then do
        if n \== 3 then return fail('concatenation requires three operands')
        a = textsource(args[2]); b = textsource(args[3])
        if a == '' | b == '' | (src == '' & localreg(args[3]) == '') then return fail('unsupported concatenation operands')
        space = ''; code = 5
        if op == 'sconcat' then do; space = ' " "'; code = 6; end
        expr = '(str.++ (vs ' || a || ')' || space || ' (vs ' || b || '))'
        /* Concrete witnesses start with valid metrics. If a source has lost
         * its cached count, the VM leaves the result's UTF flags unasserted. */
        /* A Unicode scalar occupies at most four UTF-8 bytes. Discharge
         * the VM's uint32 byte-metric bound before claiming equality. */
        call danger('(> (str.len ' || expr || ') 1073741823)')
        known = '(and (or (= (vs ' || a || ') "") (= (bvand (vf ' || a || ') #x00000003) #x00000003)) (or (= (vs ' || b || ') "") (= (bvand (vf ' || b || ') #x00000003) #x00000003)))'

        exact = '(ite ' || known || ' (cached ' || expr || ' (bvand ' || flags || ' #xffffc3ff)) (bvand ' || flags || ' #xffffc300))'
        flags = componentflags(code,old,a,b,'#x00003cff',exact)
        nextval = '(with_string ' || old || ' ' || expr || ' ' || flags || ')'
      end
      otherwise return fail('unsupported component instruction: ' || op)
    end
    call trackstate(op,args)
    if nextval \== '' then call writecell(dest,nextval)
    call edge(row+1,_guard)
    return 1
  stringcopy: method = .string
    arg old = .string, source = .string
    exact = '(replace_bits (vf ' || old || ') (vf ' || source || ') #x00003c03)'
    /* Both forms use copy_string_component. Equal VALUEs include equal flags,
     * hence the helper's same-cell early return leaves the same projection. */
    f = componentflags(7,old,source,'null_value','#x00003c03',exact)
    return '(ite (= ' || old || ' ' || source || ') ' || old || ' (with_string ' || old || ' (vs ' || source || ') ' || f || '))'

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

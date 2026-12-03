/* cREXX License (MIT). Bounded observations of existing optimizer groups.
 * The native launcher owns per-(group,mode,size) and whole-tool wall caps.
 * No optimizer algorithm is implemented here. */
options levelb
import rxfnsb
import lltarget
import llrxasinput
import llrxasoutput
import lltargetcleanup
import opt_meter
import size_ladder
import scalequadratic

main: procedure = .int
  arg argv = .string[]
  size = .int
  if argv[0] = 1 then do
    if argv[1] == '--calibrate' then return calibrate()
  end
  if argv[0] = 2 then do
    if argv[1] == '--generate' then return generate(argv[2])
    if argv[1] == '--summary' then return summarize(argv[2])
  end
  if argv[0] = 4 then do
    if argv[1] \== '--cell' then return usage()
    if argv[2] \== 'intra' & argv[2] \== 'inter' then return usage()
    if argv[3] == '' | verify(argv[3],'0123456789') <> 0 then return usage()
    size = argv[3] as .int
    if size < 1 | size > 1024 then return usage()
    if passid(argv[4]) < 2 then return usage()
    return cell(argv[2],size,argv[4])
  end
  return usage()

/** One fresh fixture and existing capability group. Parsing and every demanded
 * preparation stage remain inside the child's wall cap. INPUT and RENDER are
 * independent stages; RENDER consumes the validated original parsed module. */
cell: procedure = .int
  arg mode = .string, size = .int, selectedpass = .string
  started = .int; id = .int; i = .int
  id = passid(selectedpass)
  call opt_meter..reset()
  call opt_meter..setprogress(mode || '|' || size || '|' || selectedpass)
  started = time('us') as .int
  source = size_ladder..rxas(mode,size) as .binary
  name = 'scale-' || mode || '-' || size || '.rxas'
  model = .lltarget..module; candidate = .lltarget..module
  selected = .string[]
  do
    call opt_meter..beginpass(8)
    reader = .llrxasinput..reader()
    parsed = reader.parseforoptimisation(source,name,'optverify:' || name,,1000000,1073741824,9223372036854775807)
    call opt_meter..endpass(8)
    if parsed.status() <> 0 then do
      say 'SCALE_INCOMPLETE|' || mode || '|' || size || '|' || selectedpass || '|input|' || parsed.diagnostic()
      return 1
    end
    model = parsed.result()
    if id = 8 then return finishcell(mode,size,id,started)
    if id = 9 then do
      call opt_meter..beginpass(9)
      rendered = llrxasoutput..render(reference model,1073741824,9223372036854775807)
      call opt_meter..endpass(9)
      if rendered.error() \== '' then do
        say 'SCALE_INCOMPLETE|' || mode || '|' || size || '|' || selectedpass || '|' || rendered.error()
        return 1
      end
      return finishcell(mode,size,id,started)
    end
    do i = 1 to model.procedures()
      body = model.procedure(i); selected[selected[0] + 1] = body.name()
    end
    identity = model.identity()
    cleaned = lltargetcleanup..cleanup(reference model,selected,9223372036854775807,1073741824,1000000,,0,'current',selectedpass)
    if cleaned.status() \== 'changed' & cleaned.status() \== 'keep' then do
      say 'SCALE_INCOMPLETE|' || mode || '|' || size || '|' || selectedpass || '|' || cleaned.message()
      return 1
    end
    candidate = cleaned.result()
    if model.identity() <> identity | model.valid() = 0 | candidate.valid() = 0 then do
      say 'SCALE_INCOMPLETE|' || mode || '|' || size || '|' || selectedpass || '|owner validation'
      return 1
    end
    return finishcell(mode,size,id,started)
  on signal as problem
    say 'SCALE_INCOMPLETE|' || mode || '|' || size || '|' || selectedpass || '|' || problem.name() || '|' || problem.message()
    return 1
  end
  return 1

finishcell: procedure = .int
  arg mode = .string, size = .int, pass = .int, started = .int
  i = .int; visits = 0; cputicks = 0; wallus = 0
  if opt_meter..complete(pass) = 0 then do
    say 'SCALE_INCOMPLETE|' || mode || '|' || size || '|' || opt_meter..name(pass) || '|missing or unclosed selected pass'
    return 1
  end
  do i = 1 to 9
    if opt_meter..calls(i) > 0 then do
      if opt_meter..complete(i) = 0 then return 1
    end
    visits = visits + opt_meter..visits(i)
    cputicks = cputicks + opt_meter..cputicks(i); wallus = wallus + opt_meter..wallus(i)
  end
  say 'SCALE_SELECTED|' || mode || '|' || size || '|' || opt_meter..name(pass) || '|visits=' || visits || '|calls=' || opt_meter..calls(pass) || '|cpu_ticks=' || cputicks || '|wall_us=' || wallus
  say 'SCALE_BREAKDOWN|' || mode || '|' || size || '|' || opt_meter..name(pass) || '|selected_visits=' || opt_meter..visits(pass) || '|input_visits=' || opt_meter..visits(8) || '|preparation_visits=' || opt_meter..visits(1) || '|inclusive_visits=' || visits
  elapsed = (time('us') as .int) - started
  if elapsed < 0 then elapsed = elapsed + 86400000000
  say 'SCALE_DONE|' || mode || '|' || size || '|' || opt_meter..name(pass) || '|workload_us=' || elapsed
  return 0

/** The same source-qualified loop insertion supplies this independent N*N
 * control. It never supplies a real optimizer result. */
calibrate: procedure = .int
  ordinal = .int
  sizes = .int[]; values = .int[]
  sizes[1] = 64; sizes[2] = 128; sizes[3] = 256; sizes[4] = 512; sizes[5] = 1024
  do ordinal = 1 to 5
    size = sizes[ordinal]; call opt_meter..reset(); call opt_meter..beginpass(10)
    call scalequadratic..run(size)
    call opt_meter..endpass(10); values[ordinal] = opt_meter..visits(10)
    if values[ordinal] <> size * size + size + 1 | opt_meter..complete(10) = 0 then do; say 'CALIBRATION|FAIL|integer oracle'; return 1; end
  end
  maximum = -999.0; minimum = 999.0
  do ordinal = 1 to 4
    exponent = opt_meter..alpha(values[ordinal],values[ordinal + 1])
    maximum = floatmax(maximum,exponent); minimum = floatmin(minimum,exponent)
  end
  state = 'PASS'; if minimum < 1.9 | maximum > 2.1 then state = 'FAIL'
  say 'Mode|PassName|Ticks(64)|Ticks(128)|Ticks(256)|Ticks(512)|Ticks(1024)|Alpha|Status'
  say 'calibration|true-N-squared|' || values[1] || '|' || values[2] || '|' || values[3] || '|' || values[4] || '|' || values[5] || '|' || strip(floatformat(maximum, ,4)) || '|' || state
  say 'CALIBRATION|units=integer visits|optimizer_work=none|minimum_alpha=' || strip(floatformat(minimum, ,4))
  if state == 'FAIL' then return 1
  return 0

generate: procedure = .int
  arg directory = .string
  if directory == '' then return usage()
  do modeindex = 1 to 2
    mode = 'intra'; if modeindex = 2 then mode = 'inter'
    size = 64
    do ordinal = 1 to 5
      prefix = directory || '/scale-' || mode || '-' || size
      text = size_ladder..rxas(mode,size); written = writebinary(prefix || '.rxas',text as .binary)
      if written < 1 then return 1
      text = size_ladder..bsource(mode,size); written = writebinary(prefix || '.rexx',text as .binary)
      if written < 1 then return 1
      size = size * 2
    end
  end
  say 'SCALE_GENERATE|PASS|modes=intra,inter|sizes=64,128,256,512,1024|formats=B,RXAS'
  return 0

/* Only a complete selected-pass record supplies a table count. Closed-scope
 * prefixes remain labelled context and cannot masquerade as final totals. */
summarize: procedure = .int
  arg path = .string
  i = .int; j = .int; p = .int; modeindex = .int; ordinal = .int
  slot = .int; base = .int; a = .int; b = .int; paircount = .int
  mode = .string; row = .string; pairs = .string; state = .string; text = .string; worktext = .string
  exponent = .float; maximum = .float
  fields = .string[]; sizes = .int[]; counts = .int[]; cpus = .int[]; walls = .int[]
  valid = .int[]; done = .int[]; states = .string[]; phases = .string[]; caps = .int[]; totals = .int[]
  reasons = .string[]; prefixes = .string[]; reports = .string[]; breakdowns = .string[]
  sizes[1] = 64; sizes[2] = 128; sizes[3] = 256; sizes[4] = 512; sizes[5] = 1024
  do i = 1 to 90
    counts[i] = 0; cpus[i] = 0; walls[i] = 0; valid[i] = 0; done[i] = 0; caps[i] = 0; totals[i] = 0
    states[i] = 'STOPPED_AT_CAP'; reasons[i] = 'TOTAL_WALL_CAP'; phases[i] = ''; prefixes[i] = ''
    breakdowns[i] = ''
  end
  failed = 0
  do while lines(path) > 0
    text = linein(path); fields = splitfields(text)
    if fields[0] < 4 then iterate
    modeindex = 0
    if fields[2] == 'intra' then modeindex = 1
    if fields[2] == 'inter' then modeindex = 2
    if modeindex = 0 then iterate
    ordinal = 0
    do i = 1 to 5; if fields[3] == (sizes[i] as .string) then ordinal = i; end
    p = passid(fields[4])
    if ordinal = 0 | p < 2 | p > 9 then iterate
    base = ((modeindex - 1) * 9 + p - 1) * 5; slot = base + ordinal
    if fields[1] == 'SCALE_STEP' then do
      if fields[0] <> 6 then do; call closefile(path); return 2; end
      states[slot] = fields[5]; caps[slot] = fieldnumber(fields[6],'cap_us=')
      if caps[slot] < 0 then do; call closefile(path); return 2; end
      if states[slot] \== 'OK' & states[slot] \== 'CUTOFF' & states[slot] \== 'GLOBAL_CUTOFF' & states[slot] \== 'FAILED' then do; call closefile(path); return 2; end
      if states[slot] == 'FAILED' then failed = 1
      reasons[slot] = 'completed'
      if states[slot] \== 'OK' then do
        reasons[slot] = 'PASS_SIZE_CAP'
        if states[slot] == 'GLOBAL_CUTOFF' then reasons[slot] = 'TOTAL_WALL_CAP'
        if states[slot] == 'FAILED' then reasons[slot] = 'PASS_FAILURE'
        do j = ordinal + 1 to 5; reasons[base + j] = reasons[slot]; end
      end
      iterate
    end
    if fields[1] == 'SCALE_BEGIN' then do
      if fields[0] = 5 then phases[slot] = fields[5]
      iterate
    end
    if fields[1] == 'SCALE_SCOPE' then do
      if fields[0] = 9 then do; prefixes[slot] = text; phases[slot] = ''; end
      iterate
    end
    if fields[1] == 'SCALE_DONE' then do
      if fields[0] <> 5 then do; call closefile(path); return 2; end
      totals[slot] = fieldnumber(fields[5],'workload_us=')
      if totals[slot] < 0 then do; call closefile(path); return 2; end
      done[slot] = 1
      iterate
    end
    if fields[1] == 'SCALE_BREAKDOWN' then do; breakdowns[slot] = text; iterate; end
    if fields[1] \== 'SCALE_SELECTED' then iterate
    if fields[0] <> 8 then do; call closefile(path); return 2; end
    counts[slot] = fieldnumber(fields[5],'visits='); cpus[slot] = fieldnumber(fields[7],'cpu_ticks='); walls[slot] = fieldnumber(fields[8],'wall_us=')
    if counts[slot] < 1 | fieldnumber(fields[6],'calls=') < 1 | cpus[slot] < 0 | walls[slot] < 0 then do; call closefile(path); return 2; end
    valid[slot] = 1
  end
  call closefile(path)
  do i = 1 to 90
    valid[i] = valid[i] & done[i] & (states[i] == 'OK')
  end
  say 'Mode|PassName|Ticks(64)|Ticks(128)|Ticks(256)|Ticks(512)|Ticks(1024)|Alpha|Status'
  do modeindex = 1 to 2
    mode = 'intra'; if modeindex = 2 then mode = 'inter'
    do p = 2 to 9
      base = ((modeindex - 1) * 9 + p - 1) * 5
      row = mode || '|' || opt_meter..name(p); complete = 1
      do ordinal = 1 to 5
        slot = base + ordinal
        if valid[slot] then row = row || '|' || counts[slot]
        else do; row = row || '|' || states[slot]; complete = 0; end
      end
      pairs = ''; maximum = -999.0; paircount = 0
      do ordinal = 1 to 4
        a = base + ordinal; b = a + 1
        if ordinal > 1 then pairs = pairs || ','
        if valid[a] & valid[b] then do
          exponent = opt_meter..alpha(counts[a],counts[b]); maximum = floatmax(maximum,exponent)
          pairs = pairs || strip(floatformat(exponent, ,4)); paircount = paircount + 1
        end
        else pairs = pairs || 'UNRESOLVED'
      end
      if paircount > 0 then do
        state = visitstatus(maximum)
        if complete = 0 then state = 'STOPPED_AT_CAP'
        say row || '|' || strip(floatformat(maximum, ,4)) || '|' || state
      end
      else say row || '|UNRESOLVED|STOPPED_AT_CAP'
      reports[reports[0] + 1] = 'SCALE_PAIRS|' || mode || '|' || opt_meter..name(p) || '|' || pairs
    end
  end
  do i = 1 to reports[0]; say reports[i]; end
  do modeindex = 1 to 2
    mode = 'intra'; if modeindex = 2 then mode = 'inter'
    do p = 2 to 9
      base = ((modeindex - 1) * 9 + p - 1) * 5
      do ordinal = 1 to 5
        slot = base + ordinal
        if states[slot] == 'STOPPED_AT_CAP' then do
          if ordinal = 1 then say 'SCALE_STOP|' || mode || '|' || opt_meter..name(p) || '|reason=' || reasons[slot]
          iterate
        end
        phase = phases[slot]; if phase == '' then phase = 'between-scopes-or-reporting'
        worktext = 'UNRESOLVED'; if done[slot] then worktext = totals[slot] as .string
        say 'SCALE_STEP|' || mode || '|' || sizes[ordinal] || '|pass=' || opt_meter..name(p) || '|status=' || states[slot] || '|reason=' || reasons[slot] || '|cap_us=' || caps[slot] || '|open_phase=' || phase || '|completed_workload_us=' || worktext
        if valid[slot] then do
          say 'SCALE_TIME|' || mode || '|' || sizes[ordinal] || '|pass=' || opt_meter..name(p) || '|instrumented_wall_us=' || walls[slot] || '|cpu_ticks=' || cpus[slot]
          if breakdowns[slot] \== '' then say breakdowns[slot]
        end
        else if prefixes[slot] \== '' then say 'SCALE_PARTIAL_SCOPE|' || substr(prefixes[slot],length('SCALE_SCOPE|') + 1) || '|final_total=no'
      end
    end
  end
  say 'SCALE_UNITS|Ticks=sum exclusive actual primary visits including demanded input and preparation|Alpha=max available completed adjacent ratios|ordinary_time_alpha=UNVERIFIED|cpu_ticks_per_second=' || time('TS')
  say 'SCALE_CONTEXT|isolated existing capability group|demanded preparation included in step cap|render=original validated module|control also enables existing layout dependency'
  say 'SCALE_BOUNDARY|pass_mode_size_cap_seconds=2|whole_tool_cap_seconds=15|unrun=STOPPED_AT_CAP|timeout_is_not_an_exponent'
  if failed then return 1
  return 0

passid: procedure = .int
  arg name = .string
  do i = 2 to 9; if name == opt_meter..name(i) then return i; end
  return 0

visitstatus: procedure = .string
  arg exponent = .float
  if exponent > 1.25 then return 'SUPERLINEAR'
  return 'LINEAR'

fieldnumber: procedure = .int
  arg field = .string, prefix = .string
  if left(field,length(prefix)) \== prefix then return -1
  text = substr(field,length(prefix) + 1)
  if text == '' | length(text) > 18 then return -1
  if verify(text,'0123456789') <> 0 then return -1
  return text as .int

splitfields: procedure = .string[]
  arg line = .string
  fields = .string[]; first = 1; at = .int
  do forever
    at = pos('|',line,first)
    if at = 0 then do; fields[fields[0] + 1] = substr(line,first); leave; end
    fields[fields[0] + 1] = substr(line,first,at - first); first = at + 1
  end
  return fields

usage: procedure = .int
  say 'Usage: scale_probe [--cell intra|inter N input|render|values|control|layout|dead|copies|assign | --calibrate | --generate DIR]'
  say 'The default bounded ladder uses the maintained native launcher; direct no-argument execution is refused.'
  return 2

/* cREXX License (MIT). Integer visits for private optimizer observations.
 * A visit is an entered pass or an iteration of a reviewed primary loop.
 * These counts are deterministic work observations, never elapsed ticks or
 * logical resource fees. Ordinary optimizer sources do not import this module. */
options levelb
namespace opt_meter expose reset setprogress beginpass endpass tick visits calls cputicks wallus complete name alpha reportreal
import rxfnsb

boot: initialiser expose meter_visits meter_calls meter_cputicks meter_wallus meter_closed meter_stack meter_started meter_wallstarted meter_depth meter_progress meter_real
  meter_visits = .int[]; meter_calls = .int[]; meter_cputicks = .int[]; meter_closed = .int[]
  meter_wallus = .int[]; meter_wallstarted = .int[]
  meter_stack = .int[]; meter_started = .int[]; meter_depth = 0; meter_progress = ''
  meter_real = 0
  return

reset: procedure = .void expose meter_visits meter_calls meter_cputicks meter_wallus meter_closed meter_depth meter_progress meter_real
  meter_depth = 0; meter_progress = ''
  meter_real = 0
  do i = 1 to 11
    meter_visits[i] = 0; meter_calls[i] = 0; meter_cputicks[i] = 0; meter_closed[i] = 0
    meter_wallus[i] = 0
  end
  return

setprogress: procedure = .void expose meter_progress meter_real
  arg label = .string, real = 0
  meter_progress = label
  meter_real = real
  return

beginpass: procedure = .void expose meter_visits meter_calls meter_stack meter_started meter_wallstarted meter_depth meter_progress meter_real
  arg pass = .int
  if pass < 1 | pass > 11 then assembler signal 'ERROR','OPT_METER invalid pass'
  meter_depth = meter_depth + 1
  meter_stack[meter_depth] = pass
  meter_started[meter_depth] = time('T') as .int
  meter_wallstarted[meter_depth] = time('us') as .int
  meter_calls[pass] = meter_calls[pass] + 1
  meter_visits[pass] = meter_visits[pass] + 1
  if meter_real then say 'REAL_METER_BEGIN|pass=' || name(pass) || '|started=' || meter_calls[pass]
  else if meter_progress \== '' then say 'SCALE_BEGIN|' || meter_progress || '|' || name(pass)
  return

endpass: procedure = .void expose meter_visits meter_cputicks meter_wallus meter_closed meter_stack meter_started meter_wallstarted meter_depth meter_progress meter_real
  arg pass = .int
  if meter_depth < 1 then assembler signal 'ERROR','OPT_METER empty scope'
  if meter_stack[meter_depth] <> pass then assembler signal 'ERROR','OPT_METER scope mismatch'
  ended = time('T') as .int
  meter_cputicks[pass] = meter_cputicks[pass] + ended - meter_started[meter_depth]
  elapsed = (time('us') as .int) - meter_wallstarted[meter_depth]
  if elapsed < 0 then elapsed = elapsed + 86400000000
  meter_wallus[pass] = meter_wallus[pass] + elapsed
  meter_closed[pass] = meter_closed[pass] + 1
  meter_depth = meter_depth - 1
  /* These are completed-scope prefixes. A later invocation can add more work;
   * only the caller knows when an entire pass/group total is final. */
  if meter_real then call realscope(pass,'prefix')
  else if meter_progress \== '' then say 'SCALE_SCOPE|' || meter_progress || '|' || name(pass) || '|visits=' || meter_visits[pass] || '|calls=' || meter_closed[pass] || '|cpu_ticks=' || meter_cputicks[pass] || '|wall_us=' || meter_wallus[pass]
  return

tick: procedure = .void expose meter_visits meter_stack meter_depth
  if meter_depth > 0 then do
    pass = meter_stack[meter_depth]
    meter_visits[pass] = meter_visits[pass] + 1
  end
  return

visits: procedure = .int expose meter_visits
  arg pass = .int
  return meter_visits[pass]
calls: procedure = .int expose meter_calls
  arg pass = .int
  return meter_calls[pass]
cputicks: procedure = .int expose meter_cputicks
  arg pass = .int
  return meter_cputicks[pass]
wallus: procedure = .int expose meter_wallus
  arg pass = .int
  return meter_wallus[pass]
complete: procedure = .int expose meter_calls meter_closed meter_depth
  arg pass = .int
  return meter_calls[pass] > 0 & meter_calls[pass] = meter_closed[pass] & meter_depth = 0

name: procedure = .string
  arg pass = .int
  select
    when pass = 1 then return 'prepare'
    when pass = 2 then return 'values'
    when pass = 3 then return 'control'
    when pass = 4 then return 'layout'
    when pass = 5 then return 'dead'
    when pass = 6 then return 'copies'
    when pass = 7 then return 'assign'
    when pass = 8 then return 'input'
    when pass = 9 then return 'render'
    when pass = 10 then return 'calibration'
    when pass = 11 then return 'cleanup'
    otherwise return 'unknown'
  end
  return 'unknown'

/** Totals are final only after the full rich operation and its output succeed. */
reportreal: procedure = .int expose meter_calls meter_depth
  if meter_depth <> 0 then return 1
  if meter_calls[8] <> 2 | meter_calls[9] <> 1 | meter_calls[11] <> 1 then return 1
  do pass = 1 to 11
    if pass = 10 then iterate
    if meter_calls[pass] = 0 then call realscope(pass,'not_entered')
    else do
      if complete(pass) = 0 then return 1
      call realscope(pass,'complete')
    end
  end
  return 0

realscope: procedure = .void expose meter_visits meter_calls meter_closed meter_cputicks meter_wallus
  arg pass = .int, state = .string
  say 'REAL_METER_SCOPE|pass=' || name(pass) || '|status=' || state || '|started=' || meter_calls[pass] || '|completed=' || meter_closed[pass] || '|visits=' || meter_visits[pass] || '|cpu_ticks=' || meter_cputicks[pass] || '|wall_us=' || meter_wallus[pass]
  return

/** Binary logarithm of an adjacent positive integer ratio. Forty fractional
 * bits are ample for the displayed four decimal places. No timing or runtime
 * library approximation enters the integer count oracle. */
alpha: procedure = .float
  arg first = .int, second = .int
  if first < 1 | second < 1 then return -999.0
  ratio = .float; result = .float; fraction = .float
  ratio = (second as .float) / (first as .float); result = 0.0; fraction = 0.5
  do while ratio >= 2.0; ratio = ratio / 2.0; result = result + 1.0; end
  do while ratio < 1.0; ratio = ratio * 2.0; result = result - 1.0; end
  do i = 1 to 40
    ratio = ratio * ratio
    if ratio >= 2.0 then do; ratio = ratio / 2.0; result = result + fraction; end
    fraction = fraction / 2.0
  end
  return result

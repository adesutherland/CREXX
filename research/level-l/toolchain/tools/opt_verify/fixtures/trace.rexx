/* Real, deterministic command TRACE through the existing runtime owner.
 * Command events do not depend on compiler-exit source-clause activation. */
options levelb
import rxfnsb

main: procedure = .int
  call _trace_set_output('stderr')
  call _trace_set('COMMAND')
  if _trace_current_mode() \== 'C' then return 1
  captured = .string[]
  call arraydrop captured
  address crexx 'echo trace-check' output captured
  if rc <> 0 | captured[0] <> 1 then return 2
  if captured[1] \== 'trace-check' then return 2
  say 'trace-check'
  if _trace_set_off() \== 1 then return 3
  if _trace_current_mode() \== 'OFF' then return 4
  return 0

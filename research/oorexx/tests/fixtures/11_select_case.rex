/* Conformance 11: SELECT CASE single evaluation, multi-WHEN, custom '=', labeled LEAVE & 7.3 trap */
probe = .CaseProbe~new('two')
select case probe~nextKey
  when 'one'   then hit = 'matched-one'
  when 'two'   then hit = 'matched-two'
  when 'three' then hit = 'matched-three'
  otherwise         hit = 'other'
end
say 'once_eval=' || hit || '|' || probe~calls

say 'multi_when=' || classifyDay('SUN') || '|' || classifyDay('WED') || '|' || classifyDay('HOL')

select case .BandMatcher~new(10, 20)
  when 5  then bandRes = 'low'
  when 15 then bandRes = 'in-band'
  otherwise    bandRes = 'out'
end
say 'custom_eq=' || bandRes

traceStep = 'init'
select label sel case 'go'
  when 'go' then do
    traceStep = 'before-leave'
    leave sel
    traceStep = 'after-leave'
  end
  otherwise traceStep = 'otherwise'
end sel
say 'labeled_select=' || traceStep

say 'no_otherwise=' || trapUnmatchedCase('missing')
exit 0

classifyDay: procedure
  use strict arg d
  select case d
    when 'SAT', 'SUN'                     then return 'weekend'
    when 'MON', 'TUE', 'WED', 'THU', 'FRI' then return 'weekday'
    otherwise                                  return 'other'
  end

trapUnmatchedCase: procedure
  use strict arg key
  signal on syntax name caught
  select case key
    when 'a' then return 'A'
    when 'b' then return 'B'
  end
  return 'UNEXPECTED'
caught:
  co = condition('O')
  return co['CONDITION'] || '|' || co['CODE']

::class CaseProbe
::attribute calls
::attribute key
::method init
  use strict arg k
  self~key = k
  self~calls = 0

::method nextKey
  self~calls += 1
  return self~key

::class BandMatcher
::attribute low
::attribute high
::method init
  use strict arg lo, hi
  self~low = lo
  self~high = hi

::method '='
  use strict arg candidate
  return (candidate >= self~low) & (candidate <= self~high)

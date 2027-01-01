/* Conformance 09: FORWARD (TO/MESSAGE/ARRAY/CLASS/CONTINUE), RAISE & CONDITION('O') */
target = .FormatterTarget~new('target')
front  = .ForwardFacade~new(target, 99)

say 'fwd_tail=' || front~runTail('alpha', 'beta')
say 'fwd_continue=' || front~runContinue
say 'fwd_super=' || front~work
say 'raise_syntax=' || trapRaisedSyntax(front)

quotaLog = ''
call on user quota name onQuota
res = front~softQuota
say 'raise_user_call=' || quotaLog || '|' || res
exit 0

onQuota:
  quotaLog = condition('C') || '|' || condition('D')
  return

trapRaisedSyntax: procedure
  use strict arg obj
  signal on syntax name caught
  return obj~failWithDetails
caught:
  co = condition('O')
  add = co['ADDITIONAL']
  return co['CONDITION'] || '|' || co['CODE'] || '|' || co['RC'] || '|' -
    || co['DESCRIPTION'] || '|' || add~items || '|' || add[1] || '|' || add[2] || '|' || co['PROPAGATED']

::class FormatterTarget
::attribute prefix
::method init
  use strict arg p
  self~prefix = p

::method combine
  use strict arg a, b
  return self~prefix || ':' || a~upper || '+' || b~upper

::class BaseWorker
::attribute seed
::method init
  use strict arg s
  self~seed = s

::method work
  return 'BaseWork(' || self~seed || ')'

::class ForwardFacade subclass BaseWorker
::attribute delegate
::method init
  use strict arg d, s
  self~init:super(s)
  self~delegate = d

::method runTail
  forward to (self~delegate) message 'COMBINE'

::method runContinue
  forward to (self~delegate) message 'COMBINE' array ('x', 'y') continue
  return 'wrapped:[' || result || ']'

::method work
  forward class (super)

::method failWithDetails
  raise syntax 93.900 array ('arg1', 'arg2') description 'bad-input'

::method softQuota
  raise user quota description 'soft-limit' return 'fallback-ok'

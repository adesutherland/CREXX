/* Conformance 05: USE [STRICT] ARG defaults, omissions, ellipsis & >var VariableReference */
say 'defaults=' || calcDefaults(10, , 30)
say 'non_strict=' || looseBind(, 'X')
say 'variadic=' || varArgs('a', 'b', 'c', 99)

counter = 10
ref = >counter
meta1 = ref~isA(.VariableReference) || '|' || ref~name || '|' || ref~value
ref~value = 25
say 'varref_meta=' || meta1 || '|' || counter

left = 'A'
right = 'B'
holder = .CounterHolder~new(100)
holder~bumpViaRef(8)
call swapRefs >left, >right
say 'varref_swap=' || left || '|' || right || '|' || holder~total

e1 = trapMissing()
e2 = trapExtra()
e3 = trapBadRef()
say 'strict_errors=' || e1 || '|' || e2 || '|' || e3
exit 0

calcDefaults: procedure
  use strict arg a, b = 20, c = 5
  return a || '|' || b || '|' || c

looseBind: procedure
  use arg first, second
  return var('FIRST') || '|' || var('SECOND') || '|' || second

varArgs: procedure
  use strict arg x, y, ...
  return x || ':' || y || '|' || arg() || '|' || arg(4)

swapRefs: procedure
  use strict arg >p, >q
  tmp = p
  p = q
  q = tmp
  return

trapMissing: procedure
  signal on syntax name caught
  return calcDefaults()
caught:
  return condition('C')

trapExtra: procedure
  signal on syntax name caught
  return calcDefaults(1, 2, 3, 4)
caught:
  return condition('C')

trapBadRef: procedure
  signal on syntax name caught
  call addInPlace 'not-a-reference', 1
  return 'UNEXPECTED'
caught:
  return condition('C')

::class CounterHolder
::attribute total
::method init
  expose total
  use strict arg total

::method bumpViaRef
  expose total
  use strict arg delta
  call addInPlace >total, delta

::routine addInPlace
  use strict arg >slot, delta
  slot += delta
  return

/* Conformance 04: Per-defining-class EXPOSE & USE LOCAL isolation, Stem sharing vs reset, PRIVATE scope */
box = .ChildBox~new
say 'ovp_states=' || box~baseState || '|' || box~mixState || '|' || box~childState
say 'ovp_stems=' || box~baseMemo || '|' || box~mixMemo || '|' || box~childMemo

idx = 'outer-ok'
sum = box~sumRange(5)
say 'uselocal=' || sum || '|' || idx

/* Stem sharing (a. = b.) vs in-place scalar reset (b. = 0) */
b. = 'init'
a. = b.
b.1 = 'shared-val'
firstRead = a.1
b. = 0
say 'stem_share=' || firstRead || '|' || a.1 || '|' || a.99

peer = .ChildBox~new
say 'priv_peer=' || box~readPeerSecret(peer)
say 'priv_reject=' || trapPrivateCall(box)
exit 0

trapPrivateCall: procedure
  use strict arg target
  signal on syntax name denied
  return target~secretCode
denied:
  co = condition('O')
  return co['CONDITION'] || '/' || co['RC']

::class BaseBox
::method init
  expose state memo.
  state = 'base-init'
  memo.1 = 'B1'

::method baseState
  expose state
  return state

::method baseMemo
  expose memo.
  return memo.1

::class AuditMixin mixinclass BaseBox
::method initMix
  expose state memo.
  state = 'mix-init'
  memo.1 = 'M1'

::method mixState
  expose state
  return state

::method mixMemo
  expose memo.
  return memo.1

::class ChildBox subclass BaseBox inherit AuditMixin
::method init
  expose state memo. accum
  self~init:super
  self~initMix
  state = 'child-init'
  memo.1 = 'C1'
  accum = 0

::method childState
  expose state
  return state

::method childMemo
  expose memo.
  return memo.1

::method sumRange
  use local idx limit
  use strict arg limit
  do idx = 1 to limit
    accum += idx
  end
  return accum

::method secretCode private
  return 'secret-77'

::method readPeerSecret
  use strict arg other
  return other~secretCode

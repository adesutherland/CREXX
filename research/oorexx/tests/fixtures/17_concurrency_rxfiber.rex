/* Conformance 17: Cooperative rxfiber Multi-Activity Concurrency & Parked-Fiber OoHeap GC
 * Exercises:
 *   1. REPLY [expr] early return + pre-REPLY nested self~m + post-REPLY execution + INTERPRET 'reply ...'
 *   2. Duplicate REPLY (99.900), REPLY in internal CALL (99.900), post-REPLY RETURN expr (99.900)
 *   3. GUARDED vs UNGUARDED mutual exclusion, GUARD ON WHEN & GUARD OFF WHEN woken by simple & exposed stem writes
 *   4. Object~start / startWith, Message~start / wait / result / errorCondition, RexxContext~thread
 *   5. .Alarm (fire + attachment + cancel) & .Ticker (periodic fire + cancel)
 *   6. Parked-fiber local-only OoRef (RXFLAG_HEAP_HANDLE) survival across OoHeap GC + cyclic UNINIT drain */

/* 1. REPLY producer/consumer + pre-REPLY self call + post-REPLY tail + dynamic INTERPRET 'reply' */
rw = .ReplyWorker~new(10)
ack = rw~produce(5)
finalTot = rw~waitDone
dack = rw~interpProduce
dtail = rw~waitDyn
say 'reply_ok=' || ack || '|' || finalTot || '|' || dack || '|' || dtail

/* 2. Negative runtime REPLY traps (duplicate REPLY, internal CALL REPLY, post-REPLY RETURN value) */
dupFirst = rw~dupReply
dupCode = rw~waitDupErr
subCode = rw~callSubReply
postFirst = rw~postReturnVal
postCode = rw~waitPostRetErr
say 'reply_neg=' || dupFirst || '|' || dupCode || '|' || subCode || '|' || postFirst || '|' || postCode

/* 3. GUARDED / UNGUARDED & GUARD ON WHEN / GUARD OFF WHEN (simple variable + exposed stem wakes) */
gate = .GuardGate~new
mSimple = gate~start('waitSimple')
mOff = gate~start('waitGuardOff')
mStem = gate~start('waitStem')
peek0 = gate~unguardedState
gate~openSimple
gate~advanceStep(1)
gate~advanceStep(2)
gate~openStem('42')
say 'guard_ok=' || peek0 || '|' || mSimple~result || '|' || mOff~result || '|' || mStem~result || '|' || gate~unguardedState

/* 4. Object~start / startWith, Message~start / wait / result / errorCondition, RexxContext~thread */
calc = .AsyncCalc~new
mainTid = .context~thread
m1 = calc~start('squareWithTid', 6)
m2 = calc~startWith('squareWithTid', .Array~of(7))
parse value m1~result with tid1 ':' sq1
parse value m2~result with tid2 ':' sq2
mBad = .Message~new(calc, 'boom')~~start
mBad~wait
errCond = mBad~errorCondition
reraised = trapMessageResult(mBad)
say 'async_msg=' || (mainTid == 1) || '|' || (tid1 > 1) || '|' || (tid2 > 1) || '|' || (tid1 \== tid2) || '|' || sq1 || '|' || sq2 || '|' || m1~completed || '|' || m1~hasResult || '|' || m1~hasError || '|' || mBad~completed || '|' || mBad~hasError || '|' || mBad~hasResult || '|' || errCond['CODE'] || '|' || reraised

/* 5. .Alarm (fire + cancel) & .Ticker (periodic fire + cancel) */
tb = .TimerBox~new
alFire = .Alarm~new(0.005, .Message~new(tb, 'onAlarm', 'INDIVIDUAL', 'ALARM-PING'), 'att-fire')
alCancel = .Alarm~new(5.0, .Message~new(tb, 'onAlarm', 'INDIVIDUAL', 'NEVER'), 'att-cancel')
alCancel~cancel
alarmVal = tb~waitAlarm
do while alFire~triggered = 0
  nop
end
tk = .Ticker~new(0.004, .Message~new(tb, 'onTick'), 'att-tick')
tcnt = tb~waitTicks(3)
tk~cancel
say 'timers_ok=' || alarmVal || '|' || alFire~triggered || '|' || alFire~cancelled || '|' || alFire~attachment || '|' || alCancel~cancelled || '|' || alCancel~triggered || '|' || alCancel~attachment || '|' || (tcnt >= 3) || '|' || tk~cancelled || '|' || tk~attachment

/* 6. Parked-fiber local-only OoRef (RXFLAG_HEAP_HANDLE) survival across OoHeap GC + cyclic UNINIT */
.local['P1_UNINIT'] = ''
gcb = .GcFiberBox~new
mHold = gcb~start('holdLocalAcrossGc', 'HANDLE-ALIVE-999')
gcb~waitParked
call makeDeadCycle
do i = 1 to 430
  junk = .Array~of(.Object~new, .Object~new, .Object~new, .Object~new)
end
gcb~releaseHolder
survived = mHold~result
say 'fiber_gc_ok=' || survived || '|' || .local['P1_UNINIT']
return

trapMessageResult: procedure
  use strict arg msg
  signal on syntax name caught
  ignored = msg~result
  return 'NO-ERROR'
caught:
  return 'RERAISED-' || condition('O')['CODE']

makeDeadCycle: procedure
  n1 = .CycleFinalizer~new
  n2 = .CycleFinalizer~new
  n1~peer = n2
  n2~peer = n1
  return

::class ReplyWorker
::method init
  expose total done dynTail dynDone dupErr dupDone postRetErr postRetDone
  use strict arg total
  done = 0
  dynTail = ''
  dynDone = 0
  dupErr = ''
  dupDone = 0
  postRetErr = ''
  postRetDone = 0

::method addPre
  expose total
  use strict arg delta
  total += delta

::method produce
  expose total done
  use strict arg postDelta
  self~addPre(2)
  reply 'ACK-' || total
  total += postDelta
  done = 1

::method waitDone
  expose total done
  guard on when done = 1
  return total

::method interpProduce
  expose dynTail dynDone
  interpret 'reply "DYN-ACK"'
  dynTail = 'TAIL-OK'
  dynDone = 1

::method waitDyn
  expose dynTail dynDone
  guard on when dynDone = 1
  return dynTail

::method dupReply
  expose dupErr dupDone
  reply 'FIRST'
  signal on syntax name trapDup
  reply 'SECOND'
  return
trapDup:
  dupErr = condition('O')['CODE']
  dupDone = 1

::method waitDupErr
  expose dupErr dupDone
  guard on when dupDone = 1
  return dupErr

::method callSubReply
  signal on syntax name trapSub
  call innerSub
  return 'UNEXPECTED'
innerSub:
  reply 'BAD'
  return
trapSub:
  return 'SUB-' || condition('O')['CODE']

::method postReturnVal
  expose postRetErr postRetDone
  reply 'EARLY-RET'
  signal on syntax name trapPost
  return 'ILLEGAL-POST-RETURN'
trapPost:
  postRetErr = condition('O')['CODE']
  postRetDone = 1

::method waitPostRetErr
  expose postRetErr postRetDone
  guard on when postRetDone = 1
  return postRetErr

::class GuardGate
::method init
  expose state flag step st.
  state = 'INIT'
  flag = 'CLOSED'
  step = 0
  st. = 'NONE'
  st.ready = 'NO'

::method unguardedState unguarded
  expose state
  return state

::method waitSimple
  expose flag
  guard on when flag == 'OPEN'
  return 'SIMPLE-WOKE'

::method waitGuardOff
  expose step
  guard off when step >= 2
  return 'OFF-WOKE-' || step

::method waitStem
  expose st.
  guard on when st.ready == 'YES'
  return 'STEM-' || st.val

::method openSimple
  expose state flag
  state = 'OPENED'
  flag = 'OPEN'

::method advanceStep
  expose step
  use strict arg s
  step = s

::method openStem
  expose st.
  use strict arg v
  st.val = v
  st.ready = 'YES'

::class AsyncCalc
::method squareWithTid unguarded
  use strict arg n
  tid = .context~thread
  acc = 0
  do i = 1 to n
    acc += n
  end
  return tid || ':' || acc

::method boom unguarded
  raise syntax 93.900 array ('async-failure')

::class TimerBox
::method init
  expose alarmDone alarmPayload ticks
  alarmDone = 0
  alarmPayload = ''
  ticks = 0

::method onAlarm
  expose alarmDone alarmPayload
  use strict arg tag
  alarmPayload = tag
  alarmDone = 1

::method waitAlarm
  expose alarmDone alarmPayload
  guard on when alarmDone = 1
  return alarmPayload

::method onTick
  expose ticks
  ticks += 1

::method waitTicks
  expose ticks
  use strict arg minTicks
  guard on when ticks >= minTicks
  return ticks

::class LocalSecret
::attribute label
::method init
  expose label
  use strict arg label

::class CycleFinalizer
::attribute peer
::method init
  expose peer
  peer = .nil
::method uninit
  .local['P1_UNINIT'] = .local['P1_UNINIT'] || 'U'

::class GcFiberBox
::method init
  expose parked go
  parked = 0
  go = 0

::method holdLocalAcrossGc
  expose parked go
  use strict arg secretText
  /* localOnly is NOT exposed — lives exclusively in this parked fiber's local frame! */
  localOnly = .LocalSecret~new(secretText)
  parked = 1
  guard on when go = 1
  return localOnly~label

::method waitParked
  expose parked
  guard on when parked = 1

::method releaseHolder
  expose go
  go = 1

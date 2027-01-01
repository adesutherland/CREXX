/* Conformance 06: Message/bracket lvalues, single-eval compound +=, cascade ~~ & short-circuit IF c1, c2 */
x = 10
x += 5
y = 17
y //= 7
s = 'A'
s ||= 'B!'
say 'simple=' || x || '|' || y || '|' || s

tracker = .EvalTracker~new
tracker~fetchBox~score += 7
say 'msg_lval=' || tracker~box~score || '|' || tracker~recvHits

arr = .Array~new(4)
arr[2] = 8
arr[tracker~nextIdx] *= 3
mat = .Array~new(3, 3)
mat[2, 3] = 90
mat[2, 3] += 9
say 'brk_lval=' || arr[2] || '|' || tracker~idxHits || '|' || mat[2, 3]

list = .Array~new
list~~append('item1')~~append('item2')~~append('item3')
say 'cascade=' || list~toString('L', ',')

if .false, tracker~recordSide then outcome = 'bad'
else outcome = 'skip'
hitsAfterFalse = tracker~sideHits
if .true, tracker~recordSide then outcome = 'guarded-ok'
say 'short_circuit=' || hitsAfterFalse || '|' || tracker~sideHits || '|' || outcome
exit 0

::class ScoreBox
::attribute score
::method init
  use strict arg initial
  self~score = initial

::class EvalTracker
::attribute box
::attribute recvHits
::attribute idxHits
::attribute sideHits

::method init
  self~box = .ScoreBox~new(40)
  self~recvHits = 0
  self~idxHits = 0
  self~sideHits = 0

::method fetchBox
  self~recvHits += 1
  return self~box

::method nextIdx
  self~idxHits += 1
  return 2

::method recordSide
  self~sideHits += 1
  return .true

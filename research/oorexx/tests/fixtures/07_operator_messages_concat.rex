/* Conformance 07: Distinct '||' vs ' ' operator messages and overloaded arithmetic/comparison */
a = 'a'
b = 'b'
say 'str_ops=' || (a || b) || '|' || (a b) || '|' || a'b'

p1 = .PathToken~new('usr')
p2 = .PathToken~new('local')
p3 = .PathToken~new('bin')
say 'custom_abuttal=' || (p1 || p2 || p3)~text
say 'custom_blank=' || (p1 p2 p3)~text
say 'mixed=' || ((p1 || p2) p3)~text

v1 = .Vec2~new(1, 3)
v2 = .Vec2~new(3, -5)
sum = v1 + v2
neg = -sum
say 'vec_math=' || sum~fmt || '|' || neg~fmt || '|' || (sum = .Vec2~new(4, -2)) || '|' || (sum = v1)
exit 0

::class PathToken
::attribute raw
::method init
  use strict arg r
  self~raw = r

::method '||'
  use strict arg other
  return .PathToken~new(self~raw || '/' || other~raw)

::method ' '
  use strict arg other
  return .PathToken~new(self~raw || ' :: ' || other~raw)

::method text
  return 'Path(' || self~raw || ')'

::class Vec2
::attribute x
::attribute y
::method init
  use strict arg ix, iy
  self~x = ix
  self~y = iy

::method '+'
  use strict arg rhs
  return .Vec2~new(self~x + rhs~x, self~y + rhs~y)

::method '-'
  if arg() == 0 then return .Vec2~new(-self~x, -self~y)
  use strict arg rhs
  return .Vec2~new(self~x - rhs~x, self~y - rhs~y)

::method '='
  use strict arg rhs
  if \rhs~isA(.Vec2) then return .false
  return (self~x = rhs~x) & (self~y = rhs~y)

::method fmt
  return '(' || self~x || ',' || self~y || ')'

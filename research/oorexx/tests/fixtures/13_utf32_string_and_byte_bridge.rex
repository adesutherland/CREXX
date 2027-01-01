/* Conformance 13: UTF-32 .String codepoint indexing, 00..FF byte-ordinal bridge & SYNTAX 23.1 */
s = 'A🙂é東'
say 'utf32_idx=' || s~length || '|' || s[1] || '|' || s[2] || '|' || s[3] || '|' || s[4] -
  || '|' || s~reverse || '|' || s~pos('é')

mb = .MutableBuffer~new('a🙂c')
mb~replaceAt('🚀', 2, 1)
say 'mutbuf=' || mb~length || '|' || mb~string

latinSpecial = 'µÿß'
say 'casing=' || 'café'~upper || '|' || latinSpecial~upper || '|' || latinSpecial~upper~length -
  || '|' || 'ŸΩ'~lower

raw = d2c(0) || d2c(127) || d2c(128) || d2c(255)
xr  = xrange('FC'x, 'FF'x)
say 'ordinals=' || raw~length || '|' || raw~c2x || '|' || c2d(raw[1]) || '|' || c2d(raw[3]) -
  || '|' || c2d(raw[4]) || '|' || bitxor('F00F'x, '0FF0'x)~c2x || '|' || xr~c2x || '|' || xr~length

e1 = trapC2x('🙂')
e2 = trapC2d('€')
e3 = trapBitxor('🙂', 'A')
say 'high_errors=' || e1 || '|' || e2 || '|' || e3
exit 0

trapC2x: procedure
  use strict arg str
  signal on syntax name caught
  return str~c2x
caught:
  co = condition('O')
  return co['CONDITION'] || '/' || co['CODE']

trapC2d: procedure
  use strict arg str
  signal on syntax name caught
  return str~c2d
caught:
  co = condition('O')
  return co['CONDITION'] || '/' || co['CODE']

trapBitxor: procedure
  use strict arg a, b
  signal on syntax name caught
  return bitxor(a, b)
caught:
  co = condition('O')
  return co['CONDITION'] || '/' || co['CODE']

/* Conformance 12: INTERPRET, dynamic Method~new / Routine~new / Package~new & COW setMethod/enhanced */
acc = 0
interpret 'do k = 1 to 10; acc += k; end; tag = "dynamic-tag"'
say 'interpret_local=' || acc || '|' || tag

box = .DynBox~new(100)
box~execScript('val += 42')
say 'interpret_ovp=' || box~read
say 'interpret_ret=' || box~evalReturn('return "returned-" || (val - 65)')

a = .DynBox~new(42)
b = .DynBox~new(42)
enh = .DynBox~enhanced(.Directory~of(('read', 'return 900')), 42)
a~installTriple
afterSet = a~read
siblingRead = b~read
a~removeOverride
afterUnset = a~read
say 'cow_singleton=' || enh~read || '|' || afterSet || '|' || siblingRead || '|' || afterUnset

factSrc = .Array~of('use strict arg n', 'r = 1', 'do i = 2 to n; r *= i; end', 'return r')
factRtn = .Routine~new('fact', factSrc)
say 'dyn_routine=' || factRtn~callWith(.Array~of(5))

pkgSrc = .Array~of( -
  '::class DynGreeter public', -
  '::method init', -
  '  expose who', -
  '  use strict arg who', -
  '::method greet', -
  '  expose who', -
  '  return "DynGreeter:hi-" || who')
pkg = .Package~new('mem_greeter.cls', pkgSrc)
greeterCls = pkg~findClass('DYNGREETER')
say 'dyn_package=' || greeterCls~new('Rexx')~greet

say 'dyn_rtn_reply_reject=' || trapDynamicRoutineReply()
dynWorker = .DynBox~new(50)
dynWorker~installAsyncReply
earlyRes = dynWorker~asyncPing
say 'dyn_method_reply=' || earlyRes || '|' || dynWorker~read
exit 0

trapDynamicRoutineReply: procedure
  signal on syntax name caught
  r = .Routine~new('badAsyncRtn', 'reply 1')
  return 'UNEXPECTED'
caught:
  return condition('C')

::class DynBox
::method init
  expose val
  use strict arg val

::method read
  expose val
  return val

::method execScript
  expose val
  use strict arg src
  interpret src

::method evalReturn
  expose val
  use strict arg src
  interpret src
  return 'fallthrough'

::method installTriple
  self~setMethod('read', .Method~new('read', 'expose val; return val * 3'))

::method installAsyncReply
  self~setMethod('asyncPing', .Method~new('asyncPing', 'expose val; reply "early-" || val; val += 8'))

::method removeOverride
  self~unsetMethod('read')

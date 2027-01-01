/* Conformance 08: UNKNOWN interception, MAKESTRING coercion vs NOSTRING condition */
px = .RecorderProxy~new
px~greeting = 'hello'
px~count = 3
say 'unknown=' || px~greeting || '|' || px~count || '|' || px~ping(10, 20)

slug = .SlugValue~new('clean-room')
say 'makestring=' || ('slug=' || slug) || '|' || length(slug) || '|' || slug~request('STRING')

opaque = .OpaqueHandle~new(1)
say 'opaque_fallback=' || ('val=' || opaque) || '|' || (opaque~request('STRING') == .nil)
say 'nostring_opaque=' || trapNostring(opaque)
say 'nostring_nil=' || trapNostring(.nil) || '|' || .nil~string
exit 0

trapNostring: procedure
  use strict arg obj
  signal on nostring name caught
  return 'UNEXPECTED:' || obj
caught:
  return condition('C')

::class RecorderProxy
::method init
  expose bag
  bag = .StringTable~new

::method unknown
  expose bag
  use strict arg msgName, args
  if msgName~right(1) == '=' then do
    key = msgName~left(msgName~length - 1)
    bag[key] = args[1]
    return
  end
  if args~items == 0 & bag~hasIndex(msgName) then return bag[msgName]
  return 'CALL:' || msgName || '(' || args~toString('L', ',') || ')'

::class SlugValue
::attribute text
::method init
  use strict arg t
  self~text = t

::method makeString
  return self~text

::class OpaqueHandle
::attribute id
::method init
  use strict arg n
  self~id = n

::method string
  return 'Opaque#' || self~id

/*
 * Level O Showcase 01: Classes, Mixins (C3/ooRexx MRO), Cascading ~~, :super & UNKNOWN
 * Clean-room MIT example for research/oorexx/.
 */

doc = .ReportDocument~new('Q4 Summary')
-- Cascading message sends (~~) return the receiver so fluent builders chain cleanly:
doc~~addLine('Revenue: +18%')~~addLine('Margin:  24%')~~tag('finance')~~tag('approved')

say 'Title:   ' doc~title
say 'Lines:   ' doc~lineCount
say 'Tags:    ' doc~tagList
-- Cooperative :super chain walks ReportDocument -> TimestampMixin -> TaggedMixin -> BaseDocument
say 'Audit:   ' doc~auditTrail
-- Explicit :(Class) superclass scope bypasses intermediate mixins directly to BaseDocument
say 'BaseOnly:' doc~auditTrail:(.BaseDocument)

-- Dynamic property facade via UNKNOWN message interception
proxy = .DynamicBag~new
proxy~owner = 'Adrian'
proxy~version = 5
say 'Proxy:   ' proxy~owner 'v' || proxy~version '(hasMissing=' || proxy~missingProp || ')'
exit 0

::class BaseDocument
::attribute title

::method init
  expose lines
  use strict arg initialTitle
  self~title = initialTitle
  lines = .Array~new

::method addLine
  expose lines
  use strict arg text
  lines~append(text)

::method lineCount
  expose lines
  return lines~items

::method auditTrail
  return 'Base(' || self~title || ')'

::class TaggedMixin mixinclass BaseDocument
::method init
  expose tags
  tags = .Array~new
  forward class (super)

::method tag
  expose tags
  use strict arg label
  tags~append(label)

::method tagList
  expose tags
  return tags~toString('L', ',')

::method auditTrail
  return 'Tagged[' || self~tagList || ']->' || self~auditTrail:super

::class TimestampMixin mixinclass BaseDocument
::method auditTrail
  return 'Stamped[2026-12-26]->' || self~auditTrail:super

::class ReportDocument subclass BaseDocument inherit TimestampMixin TaggedMixin
::method auditTrail
  return 'Report(' || self~lineCount || ')->' || self~auditTrail:super

::class DynamicBag
::method init
  expose store
  store = .StringTable~new

::method unknown
  expose store
  use strict arg msgName, args
  if msgName~right(1) == '=' then do
    key = msgName~left(msgName~length - 1)
    store[key] = args[1]
    return
  end
  if store~hasIndex(msgName) then return store[msgName]
  return '<unset>'

/* Companion cyclic package B <-> A for 02_requires_cycle_namespace.rex */
::options noprolog
::requires 'pkg_cycle_a.cls' namespace a

::class NodeB public
::attribute label
::method init
  use strict arg lbl
  self~label = lbl
::method info
  return 'NodeB:' || self~label

::class MixB mixinclass Object public
::method mixTag
  return 'mixB'

::routine leafB public
  use strict arg v
  return 'B-leaf(' || v || ')'

::routine callIntoA public
  use strict arg v
  return 'B->' || a:leafA(v)
